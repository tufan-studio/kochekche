/* SPDX-License-Identifier: GPL-3.0-only */
/* Kochekche: the voice layer (kvoice.h). Compiled on its own at -O2 (fm1.toml o2).
 *
 * The morph, live on sounding notes, in one of two ways per instrument (kinst_t.crossfade):
 *   interpolated: one FM note per voice, played from a patch that is the Halk and Orkestra patches mixed byte by
 *     byte at the morph (envelopes, feedback, pitch envelope: read as each envelope stage begins). The output level
 *     of each operator is morphed continuously: both ends' levels (with velocity and key scaling) are worked out at
 *     the note-on and the voice's level is moved between them every block (fm6_core's per-operator offset). The
 *     pair must share its algorithm and ratios (tools/instruments.py checks), so nothing sweeps inharmonically.
 *   crossfaded: two FM notes per voice, one of each patch, mixed at equal power. Twice the cost.
 * A block here is the engine's: 32 samples (0.73 ms). Values from the main loop are read once a block.
 *
 * Parts (kvoice.h): each has its own instrument, working patches, knobs, morph, mono key stack and voice limit;
 * the voices are one pool, each voice belonging to one part while it sounds. */
/* freestanding on the device (bsp/chip/libc.c has memset and memcpy, no string.h): the compiler's own */
#define memset __builtin_memset
#define memcpy __builtin_memcpy
#include "fm6_tables.h"
#define FELUCCA_CPU2 0
#include "fm6_core.c"
#include "kvoice.h"
#include "instruments.h"

#define BLOCKS_PER_S (FS / FM6_N)        /* 1378 */
#define NQ 64
#define NSTK 16
#define GCAP_MIN 4u                      /* overload never sheds the pool below this */
#define KEYS_PRIO 2u                     /* part 0's priority (kvoice.h: the players' lanes have theirs) */

/* ------------------------------------------------------------------- the queue (main loop -> render) --- */
enum { EV_ON, EV_OFF, EV_PAD, EV_ALLOFF, EV_PART, EV_PARTOFF, EV_RETUNE, EV_ORN };
typedef struct { uint8_t type, id, vel, part; int32_t pitch, aux; } kv_ev_t;
static kv_ev_t evq[NQ];
static volatile uint32_t evq_w, evq_r;

static void post2(uint32_t type, uint32_t part, uint32_t id, int32_t pitch, int32_t aux, uint32_t vel)
{
    uint32_t w = evq_w;
    if (w - evq_r >= NQ)
        return;                          /* full: dropped (64 events within one block: not by hand) */
    evq[w % NQ].type = (uint8_t)type;
    evq[w % NQ].part = (uint8_t)part;
    evq[w % NQ].id = (uint8_t)id;
    evq[w % NQ].vel = (uint8_t)vel;
    evq[w % NQ].pitch = pitch;
    evq[w % NQ].aux = aux;
    __asm__ volatile("" ::: "memory");
    evq_w = w + 1u;
}
static void post(uint32_t type, uint32_t part, uint32_t id, int32_t pitch, uint32_t vel)
{
    post2(type, part, id, pitch, 0, vel);
}

/* ------------------------------------------------------------------------------------- the state --- */
typedef struct {
    fm6_note_t n[2];                     /* [0] the note (interpolated) or the Halk form; [1] the Orkestra form */
    int32_t olh[6], olo[6];              /* interpolated: each end's operator output levels at this note */
    int32_t bh[6], bo[6];                /* each end's operator pitch (fm6_osc_base); the kit: the fixed ones' */
    int32_t pitch, target;               /* sounding pitch, gliding to target (pitch unit) */
    int32_t dtet, dtet_t;                /* its 12-TET twin's distance, gliding with it to dtet_t */
    int32_t rt;                          /* a retune's step, slewed away over a few ms */
    int32_t tune;                        /* the kit: this hit's pitch offset */
    uint32_t age, t;                     /* allocation order; blocks since the note began */
    uint32_t vph;                        /* vibrato phase (Q32) */
    uint8_t on, id, down, pad, note[2], vel, part;
    struct {                             /* an ornament's script (kv_orn) and where it is */
        kv_orn_t o;
        uint8_t on, si, vib;
        uint16_t left, len;
        int32_t cur, curd, to, tod, coef, ov;
        uint32_t ph;
    } s;
} kv_voice_t;

typedef struct {
    uint8_t used, inst, voices, prio, flags;
    uint8_t fading, pend;                /* a new assignment waits: this block fades the part out, then it */
    uint32_t pend_cfg;
    uint32_t cap;                        /* voices it may own (its limit) */
    volatile int32_t morph_target;       /* 0..1000, from the main loop */
    volatile int32_t knob[3];
    volatile int32_t gain_q12;
    volatile uint8_t tmode;              /* KV_TUNE_* */
    volatile int32_t send_q12;           /* the reverb send */
    int32_t tw;                          /* the tuning blend now, Q15 (0: as given, 32768: 12-TET) */
    int32_t morph_q15, bright_now;
    int32_t built_attack, built_decay, built_morph;
    union {                              /* the working patches: a melodic instrument's or the kit's */
        struct { uint8_t h[FP_SIZE], o[FP_SIZE], m[FP_SIZE]; } mel;
        struct { uint8_t h[KV_PADS][FP_SIZE], o[KV_PADS][FP_SIZE]; } kit;
    } w;
    uint8_t stk_id[NSTK], stk_vel[NSTK]; /* mono: the keys held, the last on top */
    int32_t stk_pitch[NSTK], stk_dtet[NSTK];
    uint32_t nstk;
    int32_t mono;                        /* mono: its voice (index), -1 none */
    uint8_t id_rr;                       /* (unused by the layer: free for a player) */
} kv_part_t;

static kv_voice_t vc[KV_VOICES];
static kv_part_t pt[KV_PARTS];
static uint32_t age_next;
static uint32_t gcap = KV_VOICES;        /* the pool's size now (lowered on overload) */
static uint32_t overloads, cost;
static volatile uint32_t sounding, cost_peak, part_live[KV_PARTS];
volatile int32_t kv_morph_mod;
volatile int32_t kv_morph_force = -1;
static void (*clock_fn)(void);
static volatile uint32_t orns;
#define NORQ 16
static kv_orn_t orq[NORQ];               /* kv_orn's scripts on their way to the render */
static uint32_t orq_w;

/* ------------------------------------------------------------------------------- the table's views --- */
const kinst_t *kv_info(uint32_t i) { return &KINST[i % KV_MELODIC]; }
const kpad_t *kv_pad_info(uint32_t p) { return &KPAD[p % KV_PADS]; }
const kkit_t *kv_kit(void) { return &KKIT; }
uint32_t kv_notes(void) { return sounding; }
uint32_t kv_part_notes(uint32_t p) { return p < KV_PARTS ? part_live[p] : 0u; }
uint32_t kv_capacity(void) { return pt[0].cap < gcap ? pt[0].cap : gcap; }
uint32_t kv_overloads(void) { return overloads; }
uint32_t kv_cost(void) { return cost; }
uint32_t kv_cost_peak(void)
{
    uint32_t c = cost_peak;
    cost_peak = 0;
    return c;
}
int32_t kv_morph_now(void) { return (pt[0].morph_q15 * KV_MORPH_MAX + 16384) >> 15; }
int32_t kv_tune_blend(uint32_t p) { return p < KV_PARTS ? pt[p].tw : 0; }
int32_t kv_part_morph_now(uint32_t p) { return p < KV_PARTS ? (pt[p].morph_q15 * KV_MORPH_MAX + 16384) >> 15 : 0; }
uint32_t kv_orns(void) { return orns; }

static uint32_t inst_voices(uint32_t i) { return i == KV_KIT ? KKIT.voices : KINST[i].voices; }
static int is_kit(const kv_part_t *P) { return P->inst == KV_KIT; }
static int is_mono(const kv_part_t *P)
{
    return !is_kit(P) && KINST[P->inst].mode == KMODE_MONO && P->voices == 1u;
}
static uint32_t cfg(uint32_t inst, uint32_t voices, uint32_t prio, uint32_t flags)
{
    return (inst & 0xFFu) | (voices & 0xFFu) << 8 | (prio & 0xFFu) << 16 | (flags & 0xFFu) << 24;
}

/* ------------------------------------------------------------------------------- control side --- */
static void part_reset(kv_part_t *P)
{
    uint32_t k;
    memset(P, 0, sizeof *P);
    P->mono = -1;
    P->gain_q12 = 4096;
    for (k = 0; k < 3u; k++)
        P->knob[k] = 50;
    P->built_attack = P->built_decay = -1000;
    P->built_morph = -1;
}

static void build(kv_part_t *P);

static void apply(kv_part_t *P, uint32_t c)  /* render side: the part becomes c */
{
    P->used = 1;
    P->inst = (uint8_t)((c & 0xFFu) % KV_NINST);
    P->voices = (uint8_t)(c >> 8);
    if (!P->voices)
        P->voices = (uint8_t)inst_voices(P->inst);
    if (P->voices > KV_VOICES)
        P->voices = KV_VOICES;
    P->cap = P->voices;
    P->prio = (uint8_t)(c >> 16);
    P->flags = (uint8_t)(c >> 24);
    P->nstk = 0;
    P->mono = -1;
    P->built_attack = P->built_decay = -1000;
    P->built_morph = -1;
    gcap = KV_VOICES;                    /* a new assignment: the pool whole again */
    build(P);
}

void kv_init(void)
{
    uint32_t p;
    memset(vc, 0, sizeof vc);
    for (p = 0; p < KV_PARTS; p++)
        part_reset(&pt[p]);
    apply(&pt[0], cfg(0, 0, KEYS_PRIO, 0));
    gcap = KV_VOICES;
}
void kv_part(uint32_t part, uint32_t inst, uint32_t voices, uint32_t prio, uint32_t flags)
{
    if (part < KV_PARTS)
        post(EV_PART, part, 0, (int32_t)cfg(inst, voices, prio, flags), 0);
}
void kv_part_free(uint32_t part) { post(EV_PARTOFF, part, 0, 0, 0); }
void kv_part_morph(uint32_t part, int32_t m)
{
    if (part < KV_PARTS)
        pt[part].morph_target = m < 0 ? 0 : m > KV_MORPH_MAX ? KV_MORPH_MAX : m;
}
void kv_part_knob(uint32_t part, uint32_t k, int32_t v)
{
    if (part < KV_PARTS && k < 3u)
        pt[part].knob[k] = v < 0 ? 0 : v > 100 ? 100 : v;
}
void kv_part_gain(uint32_t part, int32_t q12)
{
    if (part < KV_PARTS)
        pt[part].gain_q12 = q12;
}
void kv_part_send(uint32_t part, int32_t q12)
{
    if (part < KV_PARTS)
        pt[part].send_q12 = q12 < 0 ? 0 : q12 > 4096 ? 4096 : q12;
}
void kv_orn(uint32_t part, uint32_t id, const kv_orn_t *o)
{
    uint32_t w = orq_w++ % NORQ;
    orq[w] = *o;
    post(EV_ORN, part, id, (int32_t)w, 0);
}
void kv_select(uint32_t inst) { post(EV_PART, 0, 0, (int32_t)cfg(inst % KV_NINST, 0, KEYS_PRIO, 0), 0); }
void kv_note_on(uint32_t id, int32_t pitch, uint32_t vel) { post(EV_ON, 0, id, pitch, vel ? vel : 1u); }
void kv_note_on_t(uint32_t id, int32_t pitch, int32_t dtet, uint32_t vel)
{
    post2(EV_ON, 0, id, pitch, dtet, vel ? vel : 1u);
}
void kv_retune(uint32_t part, uint32_t id, int32_t pitch, int32_t dtet)
{
    if (part < KV_PARTS)
        post2(EV_RETUNE, part, id, pitch, dtet, 0);
}
void kv_part_note_on(uint32_t part, uint32_t id, int32_t pitch, int32_t dtet, uint32_t vel)
{
    if (part < KV_PARTS)
        post2(EV_ON, part, id, pitch, dtet, vel ? vel : 1u);
}
void kv_part_note_off(uint32_t part, uint32_t id)
{
    if (part < KV_PARTS)
        post(EV_OFF, part, id, 0, 0);
}
void kv_part_pad(uint32_t part, uint32_t pad, uint32_t vel)
{
    if (part < KV_PARTS)
        post(EV_PAD, part, pad % KV_PADS, 0, vel ? vel : 1u);
}
void kv_part_tuning(uint32_t part, uint32_t mode)
{
    if (part < KV_PARTS)
        pt[part].tmode = (uint8_t)(mode > KV_TUNE_FOLLOW ? KV_TUNE_MAKAM : mode);
}
void kv_note_off(uint32_t id) { post(EV_OFF, 0, id, 0, 0); }
void kv_pad(uint32_t pad, uint32_t vel) { post(EV_PAD, 0, pad % KV_PADS, 0, vel ? vel : 1u); }
void kv_all_off(void) { post(EV_ALLOFF, 0, 0, 0, 0); }
void kv_set_morph(int32_t m) { kv_part_morph(0, m); }
void kv_set_knob(uint32_t k, int32_t v) { kv_part_knob(0, k, v); }
void kv_set_clock(void (*fn)(void)) { clock_fn = fn; }

/* ---------------------------------------------------------------------------------- the patches --- */
static int32_t clamp99(int32_t v) { return v < 0 ? 0 : v > 99 ? 99 : v; }

/* the working copies: the table's patch with the knobs' edits. attack: added to every operator's R1 (a faster
 * attack); decay: added to R2..R4 (the kit's DECAY: faster) */
static void work(uint8_t *w, const uint8_t *p, int32_t attack, int32_t decay)
{
    uint32_t k;
    memcpy(w, p, FP_SIZE);
    for (k = 0; k < 6u; k++) {
        uint8_t *op = w + k * FP_OP;
        op[FP_R1] = (uint8_t)clamp99(op[FP_R1] + attack);
        op[FP_R1 + 1] = (uint8_t)clamp99(op[FP_R1 + 1] + decay);
        op[FP_R1 + 2] = (uint8_t)clamp99(op[FP_R1 + 2] + decay);
        op[FP_R1 + 3] = (uint8_t)clamp99(op[FP_R1 + 3] + decay);
    }
}

/* the interpolated patch: every value mixed at m (Q15); the algorithm and the operators' modes are the pair's */
static void mix_patch(uint8_t *w, const uint8_t *a, const uint8_t *b, int32_t m)
{
    uint32_t i;
    for (i = 0; i < FP_NAME; i++)
        w[i] = (uint8_t)((a[i] * (32768 - m) + b[i] * m + 16384) >> 15);
    for (i = 0; i < 6u; i++)
        w[i * FP_OP + FP_MODE] = a[i * FP_OP + FP_MODE];
    w[FP_ALG] = a[FP_ALG];
}

static void build(kv_part_t *P)
{
    int32_t attack, decay;
    if (is_kit(P)) {
        uint32_t p;
        decay = (50 - P->knob[1]) * 3 / 5;           /* DECAY 100: rates 30 slower (longer) */
        if (decay != P->built_decay) {
            for (p = 0; p < KV_PADS; p++) {
                work(P->w.kit.h[p], KPAD[p].h, 0, decay);
                work(P->w.kit.o[p], KPAD[p].o, 0, decay);
            }
            P->built_decay = decay;
        }
        return;
    }
    attack = (50 - P->knob[2]) * 4 / 5;              /* ATTACK 100: rates 40 slower (a slow swell) */
    if (attack != P->built_attack) {
        work(P->w.mel.h, KINST[P->inst].h, attack, 0);
        work(P->w.mel.o, KINST[P->inst].o, attack, 0);
        P->built_attack = attack;
        P->built_morph = -1;
    }
    if (!KINST[P->inst].crossfade && P->morph_q15 != P->built_morph) {
        mix_patch(P->w.mel.m, P->w.mel.h, P->w.mel.o, P->morph_q15);
        P->built_morph = P->morph_q15;
    }
}

/* an operator's output level at a note (fm6_note_init's), microsteps */
static int32_t op_level(const uint8_t *p, uint32_t k, int32_t note, int32_t vel)
{
    const uint8_t *op = p + k * FP_OP;
    int32_t ol = fm6_scaleout(op[FP_OL]) + fm6_scale_level(note, op);
    ol = (ol > 127 ? 127 : ol) << 5;
    ol += fm6_scale_vel(vel, op[FP_KVS]);
    return ol < 0 ? 0 : ol;
}

/* --------------------------------------------------------------------------------- the voices --- */
static int32_t note_of(int32_t pitch)
{
    int32_t n = (pitch + KV_SEMI / 2) / KV_SEMI;
    return n < 0 ? 0 : n > 127 ? 127 : n;
}

static void voice_start(kv_voice_t *v, uint32_t p, uint32_t id, int32_t pitch, int32_t dtet, uint32_t vel, int fresh)
{
    kv_part_t *P = &pt[p];
    uint32_t k;
    int32_t note = note_of(pitch);
    fresh = fresh || !v->on || v->part != p;
    v->part = (uint8_t)p;
    v->id = (uint8_t)id;
    v->vel = (uint8_t)vel;
    v->pitch = v->target = pitch;
    v->dtet = v->dtet_t = dtet;
    v->rt = 0;
    v->tune = 0;
    v->age = ++age_next;
    v->t = 0;
    v->vph = 0;
    v->s.on = 0;
    v->s.cur = v->s.curd = v->s.to = v->s.tod = v->s.ov = 0;
    v->down = 1;
    v->note[0] = v->note[1] = (uint8_t)note;
    if (KINST[P->inst].crossfade) {
        fm6_note_init(&v->n[0], P->w.mel.h, note, (int32_t)vel, fresh);
        fm6_note_init(&v->n[1], P->w.mel.o, note, (int32_t)vel, fresh);
    } else {
        fm6_note_init(&v->n[0], P->w.mel.m, note, (int32_t)vel, fresh);
        for (k = 0; k < 6u; k++) {
            v->olh[k] = op_level(P->w.mel.h, k, note, (int32_t)vel);
            v->olo[k] = op_level(P->w.mel.o, k, note, (int32_t)vel);
            v->bh[k] = fm6_osc_base(P->w.mel.h + k * FP_OP, note, 0);
            v->bo[k] = fm6_osc_base(P->w.mel.o + k * FP_OP, note, 0);
        }
    }
    v->on = 1;
}

static void voice_key_up(kv_voice_t *v)
{
    kv_part_t *P = &pt[v->part];
    if (!v->down)
        return;
    v->down = 0;
    if (is_kit(P))
        return;                          /* drums ring out */
    if (KINST[P->inst].crossfade) {
        fm6_note_key(&v->n[0], P->w.mel.h, 0);
        fm6_note_key(&v->n[1], P->w.mel.o, 0);
    } else {
        fm6_note_key(&v->n[0], P->w.mel.m, 0);
    }
}

/* a voice for part p: a free one while the part is under its limit and the pool has room; else one of a part of
 * lower priority (released before held, oldest first); else the part's own (released before held, oldest). */
static kv_voice_t *voice_alloc(uint32_t p)
{
    kv_part_t *P = &pt[p];
    kv_voice_t *free_v = 0, *best = 0, *v;
    uint32_t i, own = 0, live = 0;
    for (i = 0; i < KV_VOICES; i++) {
        v = &vc[i];
        if (!v->on) {
            if (!free_v)
                free_v = v;
        } else {
            live++;
            own += v->part == p;
        }
    }
    if (own < P->cap) {
        if (free_v && live < gcap)
            return free_v;
        for (i = 0; i < KV_VOICES; i++) {         /* the pool is short: from a part that matters less */
            v = &vc[i];
            if (v->on && v->part != p && pt[v->part].prio < P->prio &&
                (!best || pt[v->part].prio < pt[best->part].prio ||
                 (pt[v->part].prio == pt[best->part].prio &&
                  (v->down < best->down || (v->down == best->down && v->age < best->age)))))
                best = v;
        }
        if (best) {
            best->on = 0;
            return best;
        }
    }
    for (i = 0; i < KV_VOICES; i++) {
        v = &vc[i];
        if (v->on && v->part == p && (!best || v->down < best->down || (v->down == best->down && v->age < best->age)))
            best = v;
    }
    return best;                         /* 0: none (a part of no voices in a full pool): the note is dropped */
}

static void stk_remove(kv_part_t *P, uint32_t id)
{
    uint32_t i, j;
    for (i = j = 0; i < P->nstk; i++)
        if (P->stk_id[i] != id) {
            P->stk_id[j] = P->stk_id[i];
            P->stk_vel[j] = P->stk_vel[i];
            P->stk_pitch[j] = P->stk_pitch[i];
            j++;
        }
    P->nstk = j;
}

static kv_voice_t *mono_voice(kv_part_t *P, uint32_t p)
{
    if (P->mono >= 0 && vc[P->mono].on && vc[P->mono].part == p)
        return &vc[P->mono];
    return 0;
}

static void on_note(uint32_t p, uint32_t id, int32_t pitch, int32_t dtet, uint32_t vel)
{
    kv_part_t *P = &pt[p];
    kv_voice_t *v;
    uint32_t i;
    if (!P->used || is_kit(P) || P->fading)
        return;
    if (!(P->flags & KVP_RAW_PITCH))
        pitch += KINST[P->inst].transpose * KV_SEMI;
    if (is_mono(P)) {
        stk_remove(P, id);
        if (P->nstk == NSTK)
            stk_remove(P, P->stk_id[0]);
        P->stk_id[P->nstk] = (uint8_t)id;
        P->stk_vel[P->nstk] = (uint8_t)vel;
        P->stk_dtet[P->nstk] = dtet;
        P->stk_pitch[P->nstk++] = pitch;
        v = mono_voice(P, p);
        if (v && v->down) {              /* legato: no new attack, the pitch glides */
            v->id = (uint8_t)id;
            v->target = pitch;
            v->dtet_t = dtet;
            return;
        }
        if (!v)
            v = voice_alloc(p);
        if (!v)
            return;
        P->mono = (int32_t)(v - vc);
        voice_start(v, p, id, pitch, dtet, vel, 0);
        return;
    }
    for (i = 0; i < KV_VOICES; i++)      /* the same key again: its voice */
        if (vc[i].on && vc[i].part == p && vc[i].id == id) {
            voice_start(&vc[i], p, id, pitch, dtet, vel, 0);
            return;
        }
    v = voice_alloc(p);
    if (v)
        voice_start(v, p, id, pitch, dtet, vel, 0);
}

static int32_t mulq15(int32_t a, int32_t b);

/* a sounding note to a new pitch (the makam, the karar, a perde edit): at once, the step slewed away (v->rt) */
static void retune(uint32_t p, uint32_t id, int32_t pitch, int32_t dtet)
{
    kv_part_t *P = &pt[p];
    uint32_t i;
    if (!P->used || is_kit(P))
        return;
    if (!(P->flags & KVP_RAW_PITCH))
        pitch += KINST[P->inst].transpose * KV_SEMI;
    for (i = 0; i < P->nstk; i++)        /* mono: the key held under another keeps its new pitch */
        if (P->stk_id[i] == id) {
            P->stk_pitch[i] = pitch;
            P->stk_dtet[i] = dtet;
        }
    for (i = 0; i < KV_VOICES; i++) {
        kv_voice_t *v = &vc[i];
        int32_t was;
        if (!v->on || v->part != p || v->id != id)
            continue;
        was = v->pitch + mulq15(v->dtet, P->tw);
        v->pitch = v->target = pitch;
        v->dtet = v->dtet_t = dtet;
        v->rt += was - (v->pitch + mulq15(v->dtet, P->tw));
    }
}

/* an ornament's script onto the part's sounding note id (a mono part: its voice, if it plays that key) */
static void orn_start(uint32_t p, uint32_t id, const kv_orn_t *o)
{
    uint32_t i;
    if (p >= KV_PARTS || !pt[p].used || is_kit(&pt[p]) || !o->n)
        return;
    for (i = 0; i < KV_VOICES; i++) {
        kv_voice_t *v = &vc[i];
        if (!v->on || v->part != p || v->id != id)
            continue;
        v->s.o = *o;
        v->s.on = 1;
        v->s.si = 0;
        v->s.left = 0;
        orns++;
    }
}
void kv_r_orn(uint32_t part, uint32_t id, const kv_orn_t *o) { orn_start(part, id & 0xFFu, o); }
void kv_r_retune(uint32_t part, uint32_t id, int32_t pitch, int32_t dtet)
{
    if (part < KV_PARTS)
        retune(part, id & 0xFFu, pitch, dtet);
}

int32_t kv_sounding_pitch(uint32_t p, uint32_t id)
{
    uint32_t i;
    for (i = 0; p < KV_PARTS && i < KV_VOICES; i++)
        if (vc[i].on && vc[i].part == p && vc[i].id == id && vc[i].down)
            return vc[i].pitch + mulq15(vc[i].dtet, pt[p].tw) + vc[i].rt + vc[i].s.cur + mulq15(vc[i].s.curd, pt[p].tw);
    return 0;
}

static void off_note(uint32_t p, uint32_t id)
{
    kv_part_t *P = &pt[p];
    uint32_t i;
    if (!P->used || is_kit(P))
        return;
    if (is_mono(P)) {
        kv_voice_t *v = mono_voice(P, p);
        stk_remove(P, id);
        if (!v || !v->down || v->id != id)
            return;
        if (P->nstk) {                   /* back to the key still held: legato */
            v->id = P->stk_id[P->nstk - 1u];
            v->target = P->stk_pitch[P->nstk - 1u];
            v->dtet_t = P->stk_dtet[P->nstk - 1u];
        } else {
            voice_key_up(v);
        }
        return;
    }
    for (i = 0; i < KV_VOICES; i++)
        if (vc[i].on && vc[i].part == p && vc[i].down && vc[i].id == id)
            voice_key_up(&vc[i]);
}

static void on_pad(uint32_t p, uint32_t pad, uint32_t vel, int32_t tune)
{
    kv_part_t *P = &pt[p];
    const kpad_t *pd = &KPAD[pad];
    kv_voice_t *v = 0;
    uint32_t i, k, same = 0;
    int fresh;
    if (!P->used || !is_kit(P) || P->fading)
        return;
    if (P->flags & KVP_PAD_RETRIG) {     /* one drum: at most two of its hits ring, the oldest restarts */
        kv_voice_t *old = 0;
        for (i = 0; i < KV_VOICES; i++)
            if (vc[i].on && vc[i].part == p && vc[i].pad == pad) {
                same++;
                if (!old || vc[i].age < old->age)
                    old = &vc[i];
            }
        if (same >= 2u)
            v = old;
    }
    if (!v)
        v = voice_alloc(p);
    if (!v)
        return;
    fresh = !v->on || v->part != p;
    v->part = (uint8_t)p;
    v->id = (uint8_t)pad;
    v->pad = (uint8_t)pad;
    v->vel = (uint8_t)vel;
    v->pitch = v->target = 0;
    v->dtet = v->dtet_t = v->rt = 0;
    v->tune = tune;
    v->age = ++age_next;
    v->t = 0;
    v->down = 1;
    v->note[0] = pd->note[0];
    v->note[1] = pd->note[1];
    fm6_note_init(&v->n[0], P->w.kit.h[pad], pd->note[0], (int32_t)vel, fresh);
    fm6_note_init(&v->n[1], P->w.kit.o[pad], pd->note[1], (int32_t)vel, fresh);
    for (k = 0; k < 6u; k++) {           /* the fixed operators' own pitch (TUNE moves it) */
        v->bh[k] = v->n[0].base[k];
        v->bo[k] = v->n[1].base[k];
    }
    v->on = 1;
}

static void part_off(uint32_t p)
{
    uint32_t i;
    for (i = 0; i < KV_VOICES; i++)
        if (vc[i].on && vc[i].part == p)
            voice_key_up(&vc[i]);
    pt[p].nstk = 0;
}

static void all_off(void)
{
    uint32_t p;
    for (p = 0; p < KV_PARTS; p++)
        part_off(p);
}

static void handle(const kv_ev_t *e)
{
    uint32_t p = e->part < KV_PARTS ? e->part : 0u;
    switch (e->type) {
    case EV_ON:
        on_note(p, e->id, e->pitch, e->aux, e->vel);
        break;
    case EV_RETUNE:
        retune(p, e->id, e->pitch, e->aux);
        break;
    case EV_ORN:
        orn_start(p, e->id, &orq[(uint32_t)e->pitch % NORQ]);
        break;
    case EV_OFF:
        off_note(p, e->id);
        break;
    case EV_PAD:
        on_pad(p, e->id, e->vel, 0);
        break;
    case EV_ALLOFF:
        all_off();
        break;
    case EV_PARTOFF:
        part_off(p);
        break;
    case EV_PART:
        if (part_live[p] || pt[p].fading) {   /* sounding: fade them out over a block, then the new one */
            pt[p].fading = 1;
            pt[p].pend = 1;
            pt[p].pend_cfg = (uint32_t)e->pitch;
        } else {
            apply(&pt[p], (uint32_t)e->pitch);
        }
        break;
    }
}

/* the render side's own calls (the clock hook) */
void kv_r_note_on(uint32_t part, uint32_t id, int32_t pitch, uint32_t vel)
{
    if (part < KV_PARTS)
        on_note(part, id & 0xFFu, pitch, 0, vel ? vel : 1u);
}
void kv_r_note_on_t(uint32_t part, uint32_t id, int32_t pitch, int32_t dtet, uint32_t vel)
{
    if (part < KV_PARTS)
        on_note(part, id & 0xFFu, pitch, dtet, vel ? vel : 1u);
}
void kv_r_note_off(uint32_t part, uint32_t id)
{
    if (part < KV_PARTS)
        off_note(part, id & 0xFFu);
}
void kv_r_pad(uint32_t part, uint32_t pad, uint32_t vel, int32_t tune)
{
    if (part < KV_PARTS)
        on_pad(part, pad % KV_PADS, vel ? vel : 1u, tune);
}
void kv_r_part(uint32_t part, uint32_t inst, uint32_t voices, uint32_t prio, uint32_t flags)
{
    kv_ev_t e;
    if (part >= KV_PARTS)
        return;
    e.type = EV_PART;
    e.part = (uint8_t)part;
    e.id = e.vel = 0;
    e.aux = 0;
    e.pitch = (int32_t)cfg(inst, voices, prio, flags);
    handle(&e);
}
void kv_r_part_off(uint32_t part)
{
    if (part < KV_PARTS)
        part_off(part);
}

void kv_midi(uint32_t status, uint32_t d1, uint32_t d2)
{
    kv_ev_t e;
    uint32_t s = status & 0xF0u;
    e.part = 0;
    e.aux = 0;
    if (s == 0x90u && d2) {
        if (is_kit(&pt[0])) {
            static const int8_t PAD_OF[12] = {0, 1, 2, 3, 4, 5, 6, 7, -1, -1, -1, -1};   /* C .. G */
            if (PAD_OF[d1 % 12u] < 0)
                return;
            e.type = EV_PAD;
            e.id = (uint8_t)PAD_OF[d1 % 12u];
        } else {
            e.type = EV_ON;
            e.id = (uint8_t)(d1 | 0x80u);            /* MIDI's ids apart from the panel's keys */
        }
        e.pitch = (int32_t)(d1 & 0x7Fu) * KV_SEMI;   /* 12-TET; the tuning layer comes here */
        e.vel = (uint8_t)d2;
        handle(&e);
    } else if (s == 0x80u || s == 0x90u) {
        e.type = EV_OFF;
        e.id = (uint8_t)(d1 | 0x80u);
        handle(&e);
    } else if (s == 0xB0u && (d1 == 123u || d1 == 120u)) {
        e.type = EV_ALLOFF;
        handle(&e);
    }
}

/* the render took too long: the oldest voice of the part that matters least goes, and the pool shrinks to what is
 * left (not below GCAP_MIN), until a part is assigned again */
void kv_overload(void)
{
    kv_voice_t *best = 0;
    uint32_t i, live = 0;
    overloads++;
    for (i = 0; i < KV_VOICES; i++) {
        kv_voice_t *v = &vc[i];
        if (!v->on)
            continue;
        live++;
        if (!best || pt[v->part].prio < pt[best->part].prio ||
            (pt[v->part].prio == pt[best->part].prio && v->age < best->age))
            best = v;
    }
    if (best && live > GCAP_MIN) {
        best->on = 0;
        gcap = live - 1u;
    }
}

/* ------------------------------------------------------------------------------------ rendering --- */
/* a * b >> 15 with the 64-bit product out of line: on the FM-1 a 32x32->64 multiply inlined beside 16-bit loads now
 * and then leaves a register a bit off (felucca-bsp docs/CPU.md; build.py checks for it). Called a few times per
 * voice per block, not per sample. */
static __attribute__((noinline)) int32_t mulq15(int32_t a, int32_t b)
{
    return (int32_t)(((int64_t)a * b) >> 15);
}

/* sine of a Q32 phase, Q15 */
static inline int32_t sin32(uint32_t ph) { return SINE[ph >> 22]; }

static int32_t glide_coef(const kv_part_t *P)   /* Q15, per block: 0 = instant */
{
    const kinst_t *in = &KINST[P->inst];
    int32_t g = (in->glide[0] * (32768 - P->morph_q15) + in->glide[1] * P->morph_q15) >> 15;
    int32_t tau;                         /* blocks: g 99 -> 0.6 s */
    if (g <= 0)
        return 0;
    tau = (int32_t)((int64_t)g * g * (BLOCKS_PER_S * 6 / 10) / (99 * 99));
    return tau < 1 ? 0 : 32768 / (tau + 1);
}

static int32_t vibrato(const kv_part_t *P, kv_voice_t *v)   /* the pitch offset now (pitch unit) */
{
    const kinst_t *in = &KINST[P->inst];
    uint32_t delay = (uint32_t)in->vib_delay * BLOCKS_PER_S / 100u, ramp = BLOCKS_PER_S * 3u / 10u;
    int32_t depth = P->knob[1] * 4 * KV_CENT / 10, d;   /* VIBRATO 100: +-40 cents */
    v->vph += (uint32_t)(((uint64_t)in->vib_rate << 32) * FM6_N / (10u * FS));
    if (!depth || v->t < delay)
        return 0;
    d = v->t - delay >= ramp ? depth : depth / (int32_t)ramp * (int32_t)(v->t - delay);
    return mulq15(d, sin32(v->vph));
}

/* the ornament's script, a block on: the next segment when one ends, the slide to its target, a vibrato swell */
static void orn_step(kv_part_t *P, kv_voice_t *v)
{
    if (v->s.on && !v->s.left) {
        if (v->s.si >= v->s.o.n || v->s.si >= KO_NSEG) {
            v->s.on = 0;                 /* done: back to the note itself */
            v->s.to = v->s.tod = 0;
            v->s.coef = 32768 / 9;
            v->s.vib = 0;
        } else {
            const kv_oseg_t *g = &v->s.o.seg[v->s.si++];
            uint32_t t = g->tgt < KO_NSLOT ? g->tgt : 0u;
            v->s.to = t ? v->s.o.m[t] : 0;
            v->s.tod = t ? v->s.o.d[t] : 0;
            v->s.coef = g->slew ? 32768 / (g->slew * 4 + 1) : 32768;
            v->s.left = v->s.len = (uint16_t)(g->dur * 4u ? g->dur * 4u : 1u);
            v->s.vib = (g->fl & KO_VIB) != 0;
            if ((g->fl & KO_RETRIG) && v->down) {   /* a new attack, the script kept */
                uint32_t k;
                const uint8_t *w = KINST[P->inst].crossfade ? P->w.mel.h : P->w.mel.m;
                fm6_note_init(&v->n[0], w, v->note[0], (int32_t)v->vel, 0);
                if (KINST[P->inst].crossfade)
                    fm6_note_init(&v->n[1], P->w.mel.o, v->note[1], (int32_t)v->vel, 0);
                for (k = 0; k < 6u && !KINST[P->inst].crossfade; k++)
                    v->n[0].base[k] = v->bh[k];
            }
        }
    }
    if (v->s.left)
        v->s.left--;
    if (v->s.coef >= 32768) {
        v->s.cur = v->s.to;
        v->s.curd = v->s.tod;
    } else {
        int32_t dc = v->s.to - v->s.cur, dd = v->s.tod - v->s.curd;
        v->s.cur = dc > -64 && dc < 64 ? v->s.to : v->s.cur + mulq15(dc, v->s.coef);
        v->s.curd = dd > -64 && dd < 64 ? v->s.tod : v->s.curd + mulq15(dd, v->s.coef);
    }
    if (v->s.vib && v->s.len) {          /* up to +-35 cents at 6 Hz, growing over the segment */
        int32_t depth = 35 * KV_CENT / v->s.len * (int32_t)(v->s.len - v->s.left);
        v->s.ph += (uint32_t)(((uint64_t)60u << 32) * FM6_N / (10u * FS));
        v->s.ov = mulq15(depth, sin32(v->s.ph));
    } else {
        v->s.ov = 0;
    }
}

/* one voice over one block, added into acc (Q24 x gain) */
static int32_t bufa[FM6_N], bufb[FM6_N];
static const int32_t ZERO6[6] = {0, 0, 0, 0, 0, 0};

static void render_voice(kv_voice_t *v, float *acc, float gain, int32_t gco)
{
    kv_part_t *P = &pt[v->part];
    int32_t lvl[6], lvl_o[6], logf, i, k, mq = P->morph_q15;
    uint32_t alg, car;
    int has_a, has_b;
    if (is_kit(P)) {
        const uint8_t *ph = P->w.kit.h[v->pad], *po = P->w.kit.o[v->pad];
        int32_t tune = (P->knob[0] - 50) * 12 * KV_SEMI / 50 + v->tune;   /* TUNE: +-12 semitones */
        int32_t gh = SINE[256 - (mq >> 7)], go = SINE[mq >> 7];        /* equal power */
        uint32_t ca = fm6_carriers(ph[FP_ALG]), cb = fm6_carriers(po[FP_ALG]);
        for (k = 0; k < 6; k++) {
            lvl[k] = (ca >> k) & 1u ? 0 : P->bright_now;                /* SNAP: the modulators */
            lvl_o[k] = (cb >> k) & 1u ? 0 : P->bright_now;
            if ((v->n[0].fixed >> k) & 1u)
                v->n[0].base[k] = v->bh[k] + tune;
            if ((v->n[1].fixed >> k) & 1u)
                v->n[1].base[k] = v->bo[k] + tune;
        }
        /* both sides run whatever the morph, so their envelopes stay in step: a side skipped at one end of the
         * morph would otherwise start its hit late, when K4 moves (a bell waking seconds after its pad) */
        has_a = fm6_note_compute(&v->n[0], ph, bufa, 1 << 23, 0, FM6_LOGF0 + v->note[0] * KV_SEMI + tune,
                                 ph[FP_ALG], ph[FP_FB], ZERO6, lvl);
        has_b = fm6_note_compute(&v->n[1], po, bufb, 1 << 23, 0, FM6_LOGF0 + v->note[1] * KV_SEMI + tune,
                                 po[FP_ALG], po[FP_FB], ZERO6, lvl_o);
        cost += 2u;
        {
            float fa = gain * (float)gh * (1.0f / 32768.0f) * (float)KPAD[v->pad].gain * (1.0f / 4096.0f);
            float fb = gain * (float)go * (1.0f / 32768.0f) * (float)KPAD[v->pad].gain * (1.0f / 4096.0f);
            for (i = 0; i < FM6_N; i++)
                acc[i] += (has_a ? (float)bufa[i] * fa : 0.0f) + (has_b ? (float)bufb[i] * fb : 0.0f);
        }
        if (fm6_note_done(&v->n[0], ph, ph[FP_ALG]) && fm6_note_done(&v->n[1], po, po[FP_ALG]))
            v->on = 0;
        return;
    }
    if (gco && v->pitch != v->target)
        v->pitch += mulq15(v->target - v->pitch, gco);
    else
        v->pitch = v->target;
    if (gco && v->dtet != v->dtet_t)     /* the 12-TET twin glides along */
        v->dtet += mulq15(v->dtet_t - v->dtet, gco);
    else
        v->dtet = v->dtet_t;
    v->rt = v->rt > -8 && v->rt < 8 ? 0 : v->rt - (v->rt >> 2);   /* a retune's step: gone in ~12 ms, no click */
    if (v->s.on || v->s.cur || v->s.curd || v->s.ov)
        orn_step(P, v);
    logf = FM6_LOGF0 + v->pitch + (v->dtet ? mulq15(v->dtet, P->tw) : 0) + v->rt + vibrato(P, v) + v->s.cur +
           (v->s.curd ? mulq15(v->s.curd, P->tw) : 0) + v->s.ov;
    if (KINST[P->inst].crossfade) {
        const uint8_t *wh = P->w.mel.h, *wo = P->w.mel.o;
        int32_t gh = SINE[256 - (mq >> 7)], go = SINE[mq >> 7];
        uint32_t ca = fm6_carriers(wh[FP_ALG]), cb = fm6_carriers(wo[FP_ALG]);
        for (k = 0; k < 6; k++) {
            lvl[k] = (ca >> k) & 1u ? 0 : P->bright_now;
            lvl_o[k] = (cb >> k) & 1u ? 0 : P->bright_now;
        }
        has_a = fm6_note_compute(&v->n[0], wh, bufa, 1 << 23, 0, logf, wh[FP_ALG], wh[FP_FB], ZERO6, lvl);
        has_b = fm6_note_compute(&v->n[1], wo, bufb, 1 << 23, 0, logf, wo[FP_ALG], wo[FP_FB], ZERO6, lvl_o);
        cost += 2u;
        {
            float fa = gain * (float)gh * (1.0f / 32768.0f), fb = gain * (float)go * (1.0f / 32768.0f);
            for (i = 0; i < FM6_N; i++)
                acc[i] += (has_a ? (float)bufa[i] * fa : 0.0f) + (has_b ? (float)bufb[i] * fb : 0.0f);
        }
        if (fm6_note_done(&v->n[0], wh, wh[FP_ALG]) && fm6_note_done(&v->n[1], wo, wo[FP_ALG]))
            v->on = 0;
        return;
    }
    alg = P->w.mel.m[FP_ALG];
    car = fm6_carriers(alg);
    for (k = 0; k < 6; k++) {            /* the morph's output levels, and BRIGHT on the modulators */
        int32_t ol = v->olh[k] + mulq15(v->olo[k] - v->olh[k], mq);
        lvl[k] = (ol - v->n[0].env[k].outlevel) * 65536 + ((car >> k) & 1u ? 0 : P->bright_now);
        v->n[0].base[k] = v->bh[k] + mulq15(v->bo[k] - v->bh[k], mq);
    }
    cost += 1u;
    if (fm6_note_compute(&v->n[0], P->w.mel.m, bufa, 1 << 23, 0, logf, alg, P->w.mel.m[FP_FB], ZERO6, lvl))
        for (i = 0; i < FM6_N; i++)
            acc[i] += (float)bufa[i] * gain;
    if (fm6_note_done(&v->n[0], P->w.mel.m, alg))
        v->on = 0;
}

void kv_render(float *out, uint32_t n) { kv_render_fx(out, 0, n); }

void kv_render_fx(float *out, float *wet_out, uint32_t n)
{
    static float fbuf[FM6_N];
    uint32_t off, i, p;
    for (off = 0; off + FM6_N <= n; off += FM6_N) {
        float *acc = out + off, *wet = wet_out ? wet_out + off : 0;
        float gain[KV_PARTS], send[KV_PARTS];
        int32_t gco[KV_PARTS];
        uint32_t live = 0, plive[KV_PARTS] = {0};
        while (evq_r != evq_w) {         /* the main loop's events */
            kv_ev_t e = evq[evq_r % NQ];
            __asm__ volatile("" ::: "memory");
            evq_r++;
            handle(&e);
        }
        if (clock_fn)                    /* the players: their notes land on this step */
            clock_fn();
        for (p = 0; p < KV_PARTS; p++) {
            kv_part_t *P = &pt[p];
            int32_t m, b;
            gain[p] = 0.0f;
            gco[p] = 0;
            if (!P->used)
                continue;
            m = (kv_morph_force >= 0 ? kv_morph_force : P->morph_target) + kv_morph_mod;   /* smoothed (~15 ms) */
            m = m < 0 ? 0 : m > KV_MORPH_MAX ? KV_MORPH_MAX : m;
            m = m * 32768 / KV_MORPH_MAX;
            if (m - P->morph_q15 > -20 && m - P->morph_q15 < 20)
                P->morph_q15 = m;                        /* (arrived: exactly at the ends, 0 and 100 %) */
            else
                P->morph_q15 += (m - P->morph_q15) / 20;
            b = is_kit(P) ? (P->knob[2] - 50) * (1 << 24) / 50           /* SNAP: +-6 dB */
                          : (P->knob[0] - 50) * 3 * (1 << 23) / 50;      /* BRIGHT: +-9 dB */
            P->bright_now += (b - P->bright_now) / 16;
            b = P->tmode == KV_TUNE_TET ? 32768 : P->tmode == KV_TUNE_FOLLOW ? P->morph_q15 : 0;
            if (b - P->tw > -16 && b - P->tw < 16)        /* the tuning blend, smoothed (~6 ms) */
                P->tw = b;
            else
                P->tw += (b - P->tw) / 8;
            build(P);
            if (!is_kit(P))
                gco[p] = glide_coef(P);
            gain[p] = 0.25f / 16777216.0f * (float)P->gain_q12 * (1.0f / 4096.0f) *
                      (is_kit(P) ? 1.0f : (float)KINST[P->inst].gain * (1.0f / 4096.0f));
            send[p] = (float)P->send_q12 * (1.0f / 4096.0f);
        }
        for (i = 0; i < FM6_N; i++)
            acc[i] = 0.0f;
        if (wet)
            for (i = 0; i < FM6_N; i++)
                wet[i] = 0.0f;
        cost = 0;
        for (i = 0; i < KV_VOICES; i++) {
            kv_voice_t *v = &vc[i];
            if (!v->on)
                continue;
            p = v->part;
            if (pt[p].fading || (wet && send[p] > 0.0f)) {   /* fading out over this block; or sent to the reverb */
                uint32_t j;
                float fade = 1.0f, step = pt[p].fading ? 1.0f / FM6_N : 0.0f, s = wet ? send[p] : 0.0f;
                for (j = 0; j < FM6_N; j++)
                    fbuf[j] = 0.0f;
                render_voice(v, fbuf, gain[p], gco[p]);
                for (j = 0; j < FM6_N; j++) {
                    float x = fbuf[j] * fade;
                    acc[j] += x;
                    if (s > 0.0f)
                        wet[j] += x * s;
                    fade -= step;
                }
            } else {
                render_voice(v, acc, gain[p], gco[p]);
            }
            v->t++;
            if (v->on) {
                live++;
                plive[p]++;
            }
        }
        for (p = 0; p < KV_PARTS; p++) {
            if (pt[p].fading) {          /* faded: its voices go, its new assignment comes */
                for (i = 0; i < KV_VOICES; i++)
                    if (vc[i].part == p)
                        vc[i].on = 0;
                live -= plive[p];
                plive[p] = 0;
                pt[p].fading = 0;
                if (pt[p].pend) {
                    pt[p].pend = 0;
                    apply(&pt[p], pt[p].pend_cfg);
                }
            }
            part_live[p] = plive[p];
        }
        if (cost > cost_peak)
            cost_peak = cost;
        sounding = live;
    }
}
