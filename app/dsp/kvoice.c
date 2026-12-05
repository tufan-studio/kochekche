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
 * A block here is the engine's: 32 samples (0.73 ms). Values from the main loop are read once a block. */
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

/* ------------------------------------------------------------------- the queue (main loop -> render) --- */
enum { EV_ON, EV_OFF, EV_PAD, EV_ALLOFF, EV_SELECT };
typedef struct { uint8_t type, id, vel, rsv; int32_t pitch; } kv_ev_t;
static kv_ev_t evq[NQ];
static volatile uint32_t evq_w, evq_r;

static void post(uint32_t type, uint32_t id, int32_t pitch, uint32_t vel)
{
    uint32_t w = evq_w;
    if (w - evq_r >= NQ)
        return;                          /* full: dropped (64 events within one block: not by hand) */
    evq[w % NQ].type = (uint8_t)type;
    evq[w % NQ].id = (uint8_t)id;
    evq[w % NQ].vel = (uint8_t)vel;
    evq[w % NQ].pitch = pitch;
    __asm__ volatile("" ::: "memory");
    evq_w = w + 1u;
}

/* ------------------------------------------------------------------------------------- the state --- */
typedef struct {
    fm6_note_t n[2];                     /* [0] the note (interpolated) or the Halk form; [1] the Orkestra form */
    int32_t olh[6], olo[6];              /* interpolated: each end's operator output levels at this note */
    int32_t bh[6], bo[6];                /* each end's operator pitch (fm6_osc_base); the kit: the fixed ones' */
    int32_t pitch, target;               /* sounding pitch, gliding to target (pitch unit) */
    uint32_t age, t;                     /* allocation order; blocks since the note began */
    uint32_t vph;                        /* vibrato phase (Q32) */
    uint8_t on, id, down, pad, note[2], vel, rsv;
} kv_voice_t;

static kv_voice_t vc[KV_VOICES];
static uint32_t cur = 0;                 /* the instrument (render side) */
static uint32_t age_next;
static uint32_t cap, overloads, cost;
static volatile uint32_t sounding;

static uint8_t wh[FP_SIZE], wo[FP_SIZE], wm[FP_SIZE];      /* working patches: the current instrument */
static uint8_t dh[KV_PADS][FP_SIZE], dor[KV_PADS][FP_SIZE];/* the kit's */
static int32_t built_attack = -1000, built_decay = -1000, built_morph = -1;

static volatile int32_t morph_target;    /* 0..1000, from the main loop */
volatile int32_t kv_morph_mod;
static int32_t morph_q15;                /* smoothed, Q15 */
static volatile int32_t knob[3] = {50, 50, 50};
static int32_t bright_now;               /* smoothed BRIGHT / SNAP offset (Q24 log2) */
static uint8_t fading;                   /* a select waits: this block fades out, then the switch */
static uint32_t fade_to;

/* mono: the keys held, the last on top */
#define NSTK 16
static uint8_t stk_id[NSTK], stk_vel[NSTK];
static int32_t stk_pitch[NSTK];
static uint32_t nstk;

/* ------------------------------------------------------------------------------- the table's views --- */
const kinst_t *kv_info(uint32_t i) { return &KINST[i % KV_MELODIC]; }
const kpad_t *kv_pad_info(uint32_t p) { return &KPAD[p % KV_PADS]; }
const kkit_t *kv_kit(void) { return &KKIT; }
uint32_t kv_notes(void) { return sounding; }
uint32_t kv_capacity(void) { return cap; }
uint32_t kv_overloads(void) { return overloads; }
uint32_t kv_cost(void) { return cost; }
int32_t kv_morph_now(void) { return (morph_q15 * KV_MORPH_MAX + 16384) >> 15; }

static uint32_t inst_voices(uint32_t i) { return i == KV_KIT ? KKIT.voices : KINST[i].voices; }
static int is_xfade(void) { return cur == KV_KIT || KINST[cur].crossfade; }

/* ------------------------------------------------------------------------------- control side --- */
void kv_init(void)
{
    memset(vc, 0, sizeof vc);
    cur = 0;
    cap = inst_voices(0);
    nstk = 0;
    morph_target = 0;
    morph_q15 = 0;
    built_attack = built_decay = -1000;
    built_morph = -1;
}
void kv_select(uint32_t inst) { post(EV_SELECT, inst % KV_NINST, 0, 0); }
void kv_note_on(uint32_t id, int32_t pitch, uint32_t vel) { post(EV_ON, id, pitch, vel ? vel : 1u); }
void kv_note_off(uint32_t id) { post(EV_OFF, id, 0, 0); }
void kv_pad(uint32_t pad, uint32_t vel) { post(EV_PAD, pad % KV_PADS, 0, vel ? vel : 1u); }
void kv_all_off(void) { post(EV_ALLOFF, 0, 0, 0); }
void kv_set_morph(int32_t m) { morph_target = m < 0 ? 0 : m > KV_MORPH_MAX ? KV_MORPH_MAX : m; }
void kv_set_knob(uint32_t k, int32_t v)
{
    if (k < 3u)
        knob[k] = v < 0 ? 0 : v > 100 ? 100 : v;
}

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

static void build(void)
{
    int32_t attack = 0, decay = 0;
    if (cur == KV_KIT) {
        uint32_t p;
        decay = (50 - knob[1]) * 3 / 5;              /* DECAY 100: rates 30 slower (longer) */
        if (decay != built_decay) {
            for (p = 0; p < KV_PADS; p++) {
                work(dh[p], KPAD[p].h, 0, decay);
                work(dor[p], KPAD[p].o, 0, decay);
            }
            built_decay = decay;
        }
        return;
    }
    attack = (50 - knob[2]) * 4 / 5;                 /* ATTACK 100: rates 40 slower (a slow swell) */
    if (attack != built_attack) {
        work(wh, KINST[cur].h, attack, 0);
        work(wo, KINST[cur].o, attack, 0);
        built_attack = attack;
        built_morph = -1;
    }
    if (!KINST[cur].crossfade && morph_q15 != built_morph) {
        mix_patch(wm, wh, wo, morph_q15);
        built_morph = morph_q15;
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

static void voice_start(kv_voice_t *v, uint32_t id, int32_t pitch, uint32_t vel, int fresh)
{
    uint32_t k;
    int32_t note = note_of(pitch);
    v->id = (uint8_t)id;
    v->vel = (uint8_t)vel;
    v->pitch = v->target = pitch;
    v->age = ++age_next;
    v->t = 0;
    v->vph = 0;
    v->down = 1;
    v->note[0] = v->note[1] = (uint8_t)note;
    if (KINST[cur].crossfade) {
        fm6_note_init(&v->n[0], wh, note, (int32_t)vel, fresh || !v->on);
        fm6_note_init(&v->n[1], wo, note, (int32_t)vel, fresh || !v->on);
    } else {
        fm6_note_init(&v->n[0], wm, note, (int32_t)vel, fresh || !v->on);
        for (k = 0; k < 6u; k++) {
            v->olh[k] = op_level(wh, k, note, (int32_t)vel);
            v->olo[k] = op_level(wo, k, note, (int32_t)vel);
            v->bh[k] = fm6_osc_base(wh + k * FP_OP, note, 0);
            v->bo[k] = fm6_osc_base(wo + k * FP_OP, note, 0);
        }
    }
    v->on = 1;
}

static void voice_key_up(kv_voice_t *v)
{
    if (!v->down)
        return;
    v->down = 0;
    if (cur == KV_KIT)
        return;                          /* drums ring out */
    if (KINST[cur].crossfade) {
        fm6_note_key(&v->n[0], wh, 0);
        fm6_note_key(&v->n[1], wo, 0);
    } else {
        fm6_note_key(&v->n[0], wm, 0);
    }
}

/* a free voice, else the oldest released one, else the oldest */
static kv_voice_t *voice_alloc(void)
{
    kv_voice_t *best = 0;
    uint32_t i, n = cap ? cap : 1u;
    for (i = 0; i < n; i++)
        if (!vc[i].on)
            return &vc[i];
    for (i = 0; i < n; i++)
        if (!vc[i].down && (!best || vc[i].age < best->age))
            best = &vc[i];
    if (best)
        return best;
    for (i = 0; i < n; i++)
        if (!best || vc[i].age < best->age)
            best = &vc[i];
    return best;
}

static void stk_remove(uint32_t id)
{
    uint32_t i, j;
    for (i = j = 0; i < nstk; i++)
        if (stk_id[i] != id) {
            stk_id[j] = stk_id[i];
            stk_vel[j] = stk_vel[i];
            stk_pitch[j] = stk_pitch[i];
            j++;
        }
    nstk = j;
}

static void on_note(uint32_t id, int32_t pitch, uint32_t vel)
{
    const kinst_t *in = &KINST[cur];
    kv_voice_t *v;
    uint32_t i;
    pitch += in->transpose * KV_SEMI;
    if (in->mode == KMODE_MONO) {
        v = &vc[0];
        stk_remove(id);
        if (nstk == NSTK)
            stk_remove(stk_id[0]);
        stk_id[nstk] = (uint8_t)id;
        stk_vel[nstk] = (uint8_t)vel;
        stk_pitch[nstk++] = pitch;
        if (v->on && v->down) {          /* legato: no new attack, the pitch glides */
            v->id = (uint8_t)id;
            v->target = pitch;
            return;
        }
        voice_start(v, id, pitch, vel, !v->on);
        return;
    }
    for (i = 0; i < cap; i++)            /* the same key again: its voice */
        if (vc[i].on && vc[i].id == id) {
            voice_start(&vc[i], id, pitch, vel, 0);
            return;
        }
    v = voice_alloc();
    voice_start(v, id, pitch, vel, !v->on);
}

static void off_note(uint32_t id)
{
    uint32_t i;
    if (cur == KV_KIT)
        return;
    if (KINST[cur].mode == KMODE_MONO) {
        kv_voice_t *v = &vc[0];
        stk_remove(id);
        if (!v->on || !v->down || v->id != id)
            return;
        if (nstk) {                      /* back to the key still held: legato */
            v->id = stk_id[nstk - 1u];
            v->target = stk_pitch[nstk - 1u];
        } else {
            voice_key_up(v);
        }
        return;
    }
    for (i = 0; i < KV_VOICES; i++)
        if (vc[i].on && vc[i].down && vc[i].id == id)
            voice_key_up(&vc[i]);
}

static void on_pad(uint32_t pad, uint32_t vel)
{
    kv_voice_t *v = voice_alloc();
    const kpad_t *p = &KPAD[pad];
    uint32_t k;
    int fresh = !v->on;
    v->id = (uint8_t)pad;
    v->pad = (uint8_t)pad;
    v->vel = (uint8_t)vel;
    v->pitch = v->target = 0;
    v->age = ++age_next;
    v->t = 0;
    v->down = 1;
    v->note[0] = p->note[0];
    v->note[1] = p->note[1];
    fm6_note_init(&v->n[0], dh[pad], p->note[0], (int32_t)vel, fresh);
    fm6_note_init(&v->n[1], dor[pad], p->note[1], (int32_t)vel, fresh);
    for (k = 0; k < 6u; k++) {           /* the fixed operators' own pitch (TUNE moves it) */
        v->bh[k] = v->n[0].base[k];
        v->bo[k] = v->n[1].base[k];
    }
    v->on = 1;
}

static void all_off(void)
{
    uint32_t i;
    for (i = 0; i < KV_VOICES; i++)
        voice_key_up(&vc[i]);
    nstk = 0;
}

static void kill_all(void)
{
    uint32_t i;
    for (i = 0; i < KV_VOICES; i++)
        vc[i].on = 0;
    nstk = 0;
}

static void select_now(uint32_t inst)
{
    kill_all();
    cur = inst;
    cap = inst_voices(inst);
    built_attack = built_decay = -1000;
    built_morph = -1;
    build();
}

static void handle(const kv_ev_t *e)
{
    switch (e->type) {
    case EV_ON:
        if (cur != KV_KIT && !fading)
            on_note(e->id, e->pitch, e->vel);
        break;
    case EV_OFF:
        off_note(e->id);
        break;
    case EV_PAD:
        if (cur == KV_KIT && !fading)
            on_pad(e->id, e->vel);
        break;
    case EV_ALLOFF:
        all_off();
        break;
    case EV_SELECT:
        fading = 1;
        fade_to = e->id;
        break;
    }
}

void kv_midi(uint32_t status, uint32_t d1, uint32_t d2)
{
    kv_ev_t e;
    uint32_t s = status & 0xF0u;
    if (s == 0x90u && d2) {
        if (cur == KV_KIT) {
            static const int8_t PAD_OF[12] = {0, 1, 2, 3, 4, 5, 6, 7, -1, -1, -1, -1};   /* C .. G */
            if (PAD_OF[d1 % 12u] < 0)
                return;
            e.type = EV_PAD;
            e.id = (uint8_t)PAD_OF[d1 % 12u];
        } else {
            e.type = EV_ON;
            e.id = (uint8_t)(d1 | 0x80u);            /* MIDI's ids apart from the panel's keys */
        }
        e.pitch = (int32_t)(d1 & 0x7Fu) * KV_SEMI;   /* 12-TET; the tuning layer comes here (Phase 2) */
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

void kv_overload(void)
{
    overloads++;
    if (cap > 2u) {                      /* shed the oldest voice for good (until the instrument changes) */
        uint32_t i, last = cap - 1u;
        cap--;
        for (i = 0; i < KV_VOICES; i++)
            if (i >= cap)
                vc[i].on = 0;
        (void)last;
    }
}

/* ------------------------------------------------------------------------------------ rendering --- */
/* sine of a Q32 phase, Q15 */
static inline int32_t sin32(uint32_t ph) { return SINE[ph >> 22]; }

static int32_t glide_coef(void)          /* Q15, per block: 0 = instant */
{
    const kinst_t *in = &KINST[cur];
    int32_t g = (in->glide[0] * (32768 - morph_q15) + in->glide[1] * morph_q15) >> 15;
    int32_t tau;                         /* blocks: g 99 -> 0.6 s */
    if (g <= 0)
        return 0;
    tau = (int32_t)((int64_t)g * g * (BLOCKS_PER_S * 6 / 10) / (99 * 99));
    return tau < 1 ? 0 : 32768 / (tau + 1);
}

static int32_t vibrato(kv_voice_t *v)    /* the pitch offset now (pitch unit) */
{
    const kinst_t *in = &KINST[cur];
    uint32_t delay = (uint32_t)in->vib_delay * BLOCKS_PER_S / 100u, ramp = BLOCKS_PER_S * 3u / 10u;
    int32_t depth = knob[1] * 4 * KV_CENT / 10, d;      /* VIBRATO 100: +-40 cents */
    v->vph += (uint32_t)(((uint64_t)in->vib_rate << 32) * FM6_N / (10u * FS));
    if (!depth || v->t < delay)
        return 0;
    d = v->t - delay >= ramp ? depth : (int32_t)((int64_t)depth * (v->t - delay) / ramp);
    return (int32_t)(((int64_t)d * sin32(v->vph)) >> 15);
}

/* one voice over one block, added into acc (Q24 x gain) */
static int32_t bufa[FM6_N], bufb[FM6_N];
static const int32_t ZERO6[6] = {0, 0, 0, 0, 0, 0};

static void render_voice(kv_voice_t *v, float *acc, float gain, int32_t gco)
{
    int32_t lvl[6], lvl_o[6], logf, i, k;
    uint32_t alg, car;
    int has_a, has_b;
    if (cur == KV_KIT) {
        const uint8_t *ph = dh[v->pad], *po = dor[v->pad];
        int32_t tune = (knob[0] - 50) * 12 * KV_SEMI / 50;          /* TUNE: +-12 semitones */
        int32_t gh = SINE[256 - (morph_q15 >> 7)], go = SINE[morph_q15 >> 7];   /* equal power */
        uint32_t ca = fm6_carriers(ph[FP_ALG]), cb = fm6_carriers(po[FP_ALG]);
        for (k = 0; k < 6; k++) {
            lvl[k] = (ca >> k) & 1u ? 0 : bright_now;               /* SNAP: the modulators */
            lvl_o[k] = (cb >> k) & 1u ? 0 : bright_now;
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
        v->pitch += (int32_t)(((int64_t)(v->target - v->pitch) * gco) >> 15);
    else
        v->pitch = v->target;
    logf = FM6_LOGF0 + v->pitch + vibrato(v);
    if (KINST[cur].crossfade) {
        int32_t gh = SINE[256 - (morph_q15 >> 7)], go = SINE[morph_q15 >> 7];
        uint32_t ca = fm6_carriers(wh[FP_ALG]), cb = fm6_carriers(wo[FP_ALG]);
        for (k = 0; k < 6; k++) {
            lvl[k] = (ca >> k) & 1u ? 0 : bright_now;
            lvl_o[k] = (cb >> k) & 1u ? 0 : bright_now;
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
    alg = wm[FP_ALG];
    car = fm6_carriers(alg);
    for (k = 0; k < 6; k++) {            /* the morph's output levels, and BRIGHT on the modulators */
        int32_t ol = v->olh[k] + (int32_t)(((int64_t)(v->olo[k] - v->olh[k]) * morph_q15) >> 15);
        lvl[k] = (ol - v->n[0].env[k].outlevel) * 65536 + ((car >> k) & 1u ? 0 : bright_now);
        v->n[0].base[k] = v->bh[k] + (int32_t)(((int64_t)(v->bo[k] - v->bh[k]) * morph_q15) >> 15);
    }
    cost += 1u;
    if (fm6_note_compute(&v->n[0], wm, bufa, 1 << 23, 0, logf, alg, wm[FP_FB], ZERO6, lvl))
        for (i = 0; i < FM6_N; i++)
            acc[i] += (float)bufa[i] * gain;
    if (fm6_note_done(&v->n[0], wm, alg))
        v->on = 0;
}

void kv_render(float *out, uint32_t n)
{
    uint32_t off, i;
    for (off = 0; off + FM6_N <= n; off += FM6_N) {
        float *acc = out + off;
        int32_t m, b, gco = 0;
        float gain, fade = 1.0f;
        uint32_t live = 0;
        while (evq_r != evq_w) {         /* the main loop's events */
            kv_ev_t e = evq[evq_r % NQ];
            __asm__ volatile("" ::: "memory");
            evq_r++;
            handle(&e);
        }
        m = morph_target + kv_morph_mod; /* the morph, smoothed (~15 ms) */
        m = m < 0 ? 0 : m > KV_MORPH_MAX ? KV_MORPH_MAX : m;
        m = m * 32768 / KV_MORPH_MAX;
        if (m - morph_q15 > -20 && m - morph_q15 < 20)
            morph_q15 = m;                               /* (arrived: exactly at the ends, 0 and 100 %) */
        else
            morph_q15 += (m - morph_q15) / 20;
        b = cur == KV_KIT ? (knob[2] - 50) * (1 << 24) / 50                   /* SNAP: +-6 dB */
                          : (knob[0] - 50) * 3 * (1 << 23) / 50;               /* BRIGHT: +-9 dB */
        bright_now += (b - bright_now) / 16;
        build();
        for (i = 0; i < FM6_N; i++)
            acc[i] = 0.0f;
        cost = 0;
        if (cur != KV_KIT)
            gco = glide_coef();
        gain = 0.25f / 16777216.0f * (cur == KV_KIT ? 1.0f : (float)KINST[cur].gain * (1.0f / 4096.0f));
        for (i = 0; i < KV_VOICES; i++)
            if (vc[i].on) {
                render_voice(&vc[i], acc, gain, gco);
                vc[i].t++;
                live++;
            }
        if (fading) {                    /* the old instrument fades over this block, then goes */
            for (i = 0; i < FM6_N; i++) {
                acc[i] *= fade;
                fade -= 1.0f / FM6_N;
            }
            fading = 0;
            select_now(fade_to);
            live = 0;
        }
        sounding = live;
    }
}
