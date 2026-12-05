/* SPDX-License-Identifier: GPL-3.0-only */
/* Kochekche: the usul sequencer (Phase 4). Part of app.c's unity build, after clock.c and tuning.c.
 *
 * The grid is the usul's (tools/usuls.py: app/gen/usuls.h): one step a base note, in groups of 2 and 3; a 3-group is
 * the long beat, and the aksak feel shortens it (0: strict 3:2 .. 100: the long beat 2.5 short ones). A pattern is
 * 1..4 cycles of its usul, its tempo (BPM of the base note), its feel and variation, a percussion track (the usul's
 * preset until edited: copy on edit) and four melodic voices: LEAD, SECTION (two), BASS. A melodic note is a makam
 * degree (+ its alternate, + commas) through the tuning layer, so a change of makam re-voices every pattern.
 *
 * Two sides, as the demo player: the main loop edits the patterns and asks (sq_start, sq_stop, sq.want_pat, ...);
 * the audio side (sq_clock, on the one clock: clock.c) plays. A pattern's fields are read at each cycle's start:
 * usul, tempo, feel and pattern changes land on the next cycle. Notes are written length last (0: no note), so the
 * player never reads half a note.
 *
 * Parts: LEAD 1, SECTION 2 (two voices), BASS 3, PERC 4 (the kit); the demo uses the same parts when it plays.
 * Pattern 16 is Davul-Zurna's own: the davul alone, the usul's preset. */
#include "gen/usuls.h"

#define SQ_NPAT 16
#define SQ_DZ 16                         /* Davul-Zurna's pattern */
#define SQ_MAXCYC 4
#define SQ_MAXSTEPS (SQ_MAXCYC * SQ_USTEPS)
#define SQ_PPB 480u                      /* ticks a base note */
enum { TR_PERC, TR_LEAD, TR_SECTION, TR_BASS, SQ_NTR };
enum { V_LEAD, V_SEC1, V_SEC2, V_BASS, SQ_NV };
#define SQ_PART(tr) ((tr) == TR_PERC ? 4u : (uint32_t)(tr))   /* LEAD 1, SECTION 2, BASS 3, PERC 4 */
#define SQ_BPM_MIN 40
#define SQ_BPM_MAX 300                   /* (a 16th-based usul: twice: the brief's 40..300 counted in 8ths) */
#define SQ_FEEL_DEF 40
#define SQ_NOFF 24
#define SQ_NLATE 16
#define SQ_MAGIC 0x4B535131u             /* "KSQ1" */

/* a melodic note: degree from the karar (octaves in it: 7 a degree), its length in steps (0: none), velocity |
 * glide << 7, comma (-9..9, 5 bits) | alternate << 5, the start's delay in 128ths of its step (live, unquantized) */
typedef struct { int8_t deg; uint8_t len, velg, cb, nudge; } sq_note_t;

typedef struct {
    uint8_t usul, cycles, var, feel;     /* feel 0..100 */
    uint16_t bpm;                        /* the base note's BPM */
    uint8_t drum, custom;                /* SQ_DARBUKA / SQ_DAVUL; the perc track edited (else the preset plays) */
    uint8_t inst[3];                     /* LEAD, SECTION, BASS: instruments 0..7 */
    uint8_t rsv[5];
    uint8_t perc[SQ_MAXSTEPS][2];        /* pad + 1 (0: none) on the step, then on its half */
    uint8_t pvel[SQ_MAXSTEPS];           /* the step's velocity (its half: 3/4 of it) */
    sq_note_t note[SQ_NV][SQ_MAXSTEPS];
} sq_pat_t;

typedef struct {
    uint32_t magic;
    uint8_t chain[SQ_NPAT];              /* pattern + 1 (0: the end) */
    uint8_t loop, quant, cur, rsv;       /* loop the chain (or the pattern); quantize live recording; the pattern */
} sq_glob_t;

static sq_pat_t sq_pats[SQ_NPAT + 1];
static sq_glob_t sq_g;

static const uint8_t SQ_DEF_INST[3] = {0, 1, 6};   /* ZURNA, KAVAL, MEY */
static const uint8_t PAD_DARBUKA[6] = {0, 2, 3, 4, 6, 5};   /* stroke -> pad: -, D DUM, T TEK, K KA, Z ZIL, F DEF */
static const uint8_t PAD_DAVUL[6] = {0, 0, 1, 1, 6, 5};     /*                 -, D DAVUL, T/K CHIRPI, Z, F */

static void sq_pat_default(sq_pat_t *p, uint32_t usul)
{
    memset(p, 0, sizeof *p);
    p->usul = (uint8_t)(usul % SQ_NUSUL);
    p->cycles = 1;
    p->feel = SQ_FEEL_DEF;
    p->bpm = SQ_USULS[p->usul].bpm;
    p->drum = SQ_USULS[p->usul].drum;
    memcpy(p->inst, SQ_DEF_INST, 3);
}

static uint32_t sq_bpm_max(const sq_pat_t *p) { return SQ_USULS[p->usul].den == 16u ? SQ_BPM_MAX * 2u : SQ_BPM_MAX; }

/* ------------------------------------------------------------------------------- the engine (audio) --- */
static struct {
    volatile uint8_t req_start, req_stop, playing;
    volatile uint8_t want_pat;           /* the main loop's pattern (SQ_DZ: Davul-Zurna), taken at a cycle's end */
    volatile uint8_t chain_on;           /* play the chain */
    volatile uint8_t fill_req;           /* a fill on the next cycle */
    volatile uint8_t skip[1 + SQ_NV];    /* live recording: a step (+1) not to fire once (it was just played by hand) */
    uint8_t pat, cyc, chain_i, fill_now, n;
    uint8_t inst_now[3], usul_now, var_now, drum_now, custom_now;   /* the cycle's (taken at its start) */
    uint32_t start[SQ_USTEPS + 1];       /* the cycle's steps, ticks from its start (the aksak feel in them) */
    uint64_t pos, step;                  /* ticks into the cycle, Q32; a clock call's */
    uint32_t step_bpm, st, abs_base;     /* the next step to fire; the cycle's start in absolute ticks */
    struct { uint32_t t; uint8_t part, id; } off[SQ_NOFF];
    uint32_t noff;
    struct { uint32_t t; uint8_t part, pad, vel, kind, id; int32_t pitch, dtet; } late[SQ_NLATE];
    uint32_t nlate;
    uint8_t idn;
    /* readouts */
    volatile uint8_t cur_pat, cur_cyc, cur_n;
    volatile uint32_t cur_ps, cur_frac;  /* the step playing (in the pattern), and how far into it (0..255) */
    volatile uint32_t steps_total, cycles_total, strokes, notes;
    volatile uint32_t bpm_shown;         /* BPM x 100 as it plays */
    volatile uint8_t last_stroke;        /* the last stroke's strength (Davul-Zurna's flash): 2 strong, 1 soft */
    volatile uint32_t stroke_seq;
    volatile int32_t last_pitch[4];      /* the last note's pitch on each melodic part (tests: the re-voicing) */
    /* timing check (host tests): the grid's step starts against the samples played */
    uint32_t samples;
    int32_t late_min, late_max;
    uint8_t tcheck;                      /* the tempo has not moved since the start: the check holds */
} sq;

static void sq_grid(const sq_pat_t *p)    /* the cycle's step starts, the long beats shortened by the feel */
{
    const sq_usul_t *u = &SQ_USULS[p->usul];
    uint32_t g, k, i = 0, t = 0;
    for (g = 0; g < u->ngroups; g++) {
        uint32_t gs = u->groups[g], len = gs * SQ_PPB;
        if (gs == 3u)
            len -= SQ_PPB * p->feel / 200u;      /* feel 100: 2.5 base notes */
        for (k = 0; k < gs; k++) {
            sq.start[i++] = t + len * k / gs;
        }
        t += len;
    }
    sq.n = (uint8_t)i;
    sq.start[i] = t;
}

static uint32_t sq_steplen(uint32_t s) { return sq.start[s % sq.n + 1u] - sq.start[s % sq.n]; }

static uint32_t sq_span(uint32_t s, uint32_t len)
{
    uint32_t t = 0, k;
    for (k = 0; k < len; k++)
        t += sq_steplen(s + k);
    return t;
}

static const int16_t SQ_GAIN[4] = {3600, 2600, 3300, 3700};   /* LEAD, SECTION, BASS, PERC: Q12 */

static void sq_parts_r(const sq_pat_t *p)  /* the parts as the pattern wants them (render side) */
{
    uint32_t i;
    for (i = 0; i < 3u; i++) {
        kv_r_part(i + 1u, p->inst[i] % KV_MELODIC, i == 1u ? 2u : 1u, i == 0u ? 5u : i == 2u ? 4u : 1u,
                  KVP_RAW_PITCH);
        kv_part_gain(i + 1u, SQ_GAIN[i]);
        kv_part_tuning(i + 1u, tn.mode);   /* degrees of the makam: as the keyboard */
        sq.inst_now[i] = p->inst[i];
    }
    kv_r_part(SQ_PART(TR_PERC), KV_KIT, 4, 3, KVP_PAD_RETRIG);
    kv_part_gain(SQ_PART(TR_PERC), SQ_GAIN[3]);
}

static void sq_release(void)
{
    uint32_t i;
    for (i = 0; i < sq.noff; i++)
        kv_r_note_off(sq.off[i].part, sq.off[i].id);
    sq.noff = 0;
    sq.nlate = 0;
    for (i = 1; i <= 3u; i++)
        kv_r_part_off(i);
}

static void sq_cycle_begin(void)         /* a cycle starts: what the main loop changed lands here */
{
    const sq_pat_t *p;
    uint32_t i;
    if (sq.want_pat != sq.pat && !sq.chain_on) {
        sq.pat = sq.want_pat;
        sq.cyc = 0;
    }
    p = &sq_pats[sq.pat];
    for (i = 0; i < 3u; i++)
        if (p->inst[i] != sq.inst_now[i]) {
            sq_parts_r(p);
            break;
        }
    sq_grid(p);
    sq.usul_now = p->usul;
    sq.var_now = p->var;
    sq.drum_now = p->drum;
    sq.custom_now = p->custom;
    if (!sq.cyc)
        for (i = 0; i <= SQ_NV; i++)
            sq.skip[i] = 0;
    sq.fill_now = sq.fill_req;
    sq.fill_req = 0;
    sq.st = 0;
    sq.cur_pat = sq.pat;
    sq.cur_cyc = sq.cyc;
    sq.cur_n = sq.n;
}

static void sq_end(void)
{
    sq_release();
    sq.playing = 0;
    sq.pos = 0;
    ck_release(CK_SEQ);
}

static void sq_begin(void)
{
    sq.pat = sq.want_pat;
    sq.chain_i = 0;
    if (sq.chain_on && sq_g.chain[0])
        sq.pat = (uint8_t)(sq_g.chain[0] - 1u);
    else
        sq.chain_on = 0;
    sq.cyc = 0;
    ck_take(CK_SEQ);
    sq_parts_r(&sq_pats[sq.pat]);
    sq.pos = 0;
    sq.abs_base = 0;
    sq.step_bpm = 0;
    sq.noff = sq.nlate = 0;
    sq.samples = 0;
    sq.late_min = 0x7FFFFFFF;
    sq.late_max = -0x7FFFFFFF;
    sq.tcheck = 1;
    sq_cycle_begin();
    sq.playing = 1;
}

static void sq_late(uint32_t t, uint32_t kind, uint32_t part, uint32_t pad, uint32_t vel, uint32_t id, tn_pitch_t tp)
{
    if (sq.nlate >= SQ_NLATE)
        return;
    sq.late[sq.nlate].t = t;
    sq.late[sq.nlate].kind = (uint8_t)kind;
    sq.late[sq.nlate].part = (uint8_t)part;
    sq.late[sq.nlate].pad = (uint8_t)pad;
    sq.late[sq.nlate].vel = (uint8_t)vel;
    sq.late[sq.nlate].id = (uint8_t)id;
    sq.late[sq.nlate].pitch = tp.pitch;
    sq.late[sq.nlate].dtet = tp.dtet;
    sq.nlate++;
}

static void sq_stroke(uint32_t pad, uint32_t vel)
{
    kv_r_pad(SQ_PART(TR_PERC), pad, vel, 0);
    sq.strokes++;
    sq.last_stroke = vel >= 100u ? 2 : 1;
    sq.stroke_seq++;
}

static int sq_off_add(uint32_t t, uint32_t part, uint32_t id)
{
    if (sq.noff >= SQ_NOFF)
        return 0;
    sq.off[sq.noff].t = t;
    sq.off[sq.noff].part = (uint8_t)part;
    sq.off[sq.noff].id = (uint8_t)id;
    sq.noff++;
    return 1;
}

static void sq_note_on(uint32_t part, uint32_t id, tn_pitch_t tp, uint32_t vel, uint32_t off_t)
{
    if (!sq_off_add(off_t, part, id))
        return;                          /* (the table full: no note rather than a stuck one) */
    kv_r_note_on_t(part, id, tp.pitch, tp.dtet, vel);
    sq.notes++;
}

static void sq_fire(uint32_t s)          /* step s of the cycle */
{
    const sq_pat_t *p = &sq_pats[sq.pat];
    const sq_usul_t *u = &SQ_USULS[sq.usul_now];
    uint32_t ps = sq.cyc * sq.n + s, t0 = sq.abs_base + sq.start[s], half = t0 + sq_steplen(s) / 2u, v;
    tn_pitch_t none = {0, 0};
#ifdef PLAT_HOST
    if (sq.tcheck) {                     /* the step's exact time, in samples, against now */
        int32_t late = (int32_t)((int64_t)sq.samples -
                                 (int64_t)(((uint64_t)t0 * 6000u * CK_FS + sq.step_bpm * SQ_PPB / 2u) /
                                           ((uint64_t)sq.step_bpm * SQ_PPB)));
        if (late < sq.late_min)
            sq.late_min = late;
        if (late > sq.late_max)
            sq.late_max = late;
    }
#endif
    if (sq.skip[0] == ps + 1u) {         /* played by hand just now (live recording) */
        sq.skip[0] = 0;
    } else if (!sq.custom_now || sq.fill_now) {   /* the usul's own: base, a variation, or the fill */
        const uint8_t *st = u->pat[sq.fill_now ? 3u : sq.var_now % 3u][s];
        const uint8_t *map = sq.drum_now == SQ_DAVUL ? PAD_DAVUL : PAD_DARBUKA;
        uint32_t k;
        for (k = 0; k < 2u; k++) {
            uint32_t sk = st[k] & 7u, strong = st[k] >> 3 & 1u, vel;
            if (!sk || sk > 5u)
                continue;
            vel = strong ? 112u : (sq.drum_now == SQ_DAVUL && sk == 3u ? 56u : 72u);
            if (k == 0u)
                sq_stroke(map[sk], vel);
            else
                sq_late(half, 1, 0, map[sk], vel, 0, none);
        }
    } else {
        if (p->perc[ps][0])
            sq_stroke(p->perc[ps][0] - 1u, p->pvel[ps] ? p->pvel[ps] : 100u);
        if (p->perc[ps][1])
            sq_late(half, 1, 0, p->perc[ps][1] - 1u, (p->pvel[ps] ? p->pvel[ps] : 100u) * 3u / 4u, 0, none);
    }
    for (v = 0; v < SQ_NV; v++) {        /* the melodic voices */
        const sq_note_t *nt = &p->note[v][ps];
        uint32_t len = nt->len, part = v == V_LEAD ? 1u : v == V_BASS ? 3u : 2u, id, t_on, off_t;
        int32_t comma;
        tn_pitch_t tp;
        if (!len)
            continue;
        if (sq.skip[1u + v] == ps + 1u) {
            sq.skip[1u + v] = 0;
            continue;
        }
        comma = (int32_t)(nt->cb & 31u);
        comma = comma > 15 ? comma - 32 : comma;
        tp = tn_cell(nt->deg, nt->cb >> 5 & 1u, comma);
        id = (uint32_t)(v << 5) | (sq.idn++ & 31u);
        t_on = t0 + sq_steplen(s) * nt->nudge / 128u;
        off_t = t0 + sq_span(s, len) - 1u;
        if (nt->velg >> 7)               /* glide: held into the next note (a mono part slides) */
            off_t += sq_steplen(s + len) / 4u;
        sq.last_pitch[part] = tp.pitch;
        if (t_on == t0)
            sq_note_on(part, id, tp, nt->velg & 127u, off_t);
        else if (sq.nlate < SQ_NLATE && sq_off_add(off_t, part, id))   /* unquantized: on a little later */
            sq_late(t_on, 2, part, 0, nt->velg & 127u, id, tp);
    }
}

/* the audio clock: every 32-sample step */
static void sq_clock(void)
{
    uint32_t now, i, bpm;
    const sq_pat_t *p;
    if (sq.req_stop) {
        sq.req_stop = 0;
        if (sq.playing)
            sq_end();
    }
    if (sq.req_start) {
        sq.req_start = 0;
        if (!sq.playing)
            sq_begin();
    }
    if (!sq.playing)
        return;
    p = &sq_pats[sq.pat];
    now = sq.abs_base + (uint32_t)(sq.pos >> 32);
    for (i = 0; i < sq.noff;)            /* the offs due (before the ons: a repeated note) */
        if ((int32_t)(now - sq.off[i].t) >= 0) {
            kv_r_note_off(sq.off[i].part, sq.off[i].id);
            sq.off[i] = sq.off[--sq.noff];
        } else {
            i++;
        }
    for (i = 0; i < sq.nlate;)           /* the half-step strokes and the late (unquantized) notes */
        if ((int32_t)(now - sq.late[i].t) >= 0) {
            if (sq.late[i].kind == 1u) {
                sq_stroke(sq.late[i].pad, sq.late[i].vel);
            } else {
                tn_pitch_t tp;
                tp.pitch = sq.late[i].pitch;
                tp.dtet = sq.late[i].dtet;
                kv_r_note_on_t(sq.late[i].part, sq.late[i].id, tp.pitch, tp.dtet, sq.late[i].vel);
                sq.notes++;
            }
            sq.late[i] = sq.late[--sq.nlate];
        } else {
            i++;
        }
    while (sq.st < sq.n && sq.abs_base + sq.start[sq.st] <= now) {
        sq_fire(sq.st);
        sq.steps_total++;
        sq.st++;
    }
    bpm = ck.ext_qbpm100 ? ck.ext_qbpm100 * SQ_USULS[sq.usul_now].den / 4u : p->bpm * 100u;   /* a clock in leads */
    bpm = bpm < SQ_BPM_MIN * 100u ? SQ_BPM_MIN * 100u : bpm > sq_bpm_max(p) * 100u ? sq_bpm_max(p) * 100u : bpm;
    sq.bpm_shown = bpm;
    if (bpm != sq.step_bpm) {
        if (sq.step_bpm)
            sq.tcheck = 0;
        sq.step = ck_step_q32(bpm, SQ_PPB);
        sq.step_bpm = bpm;
    }
    ck.qbpm100 = bpm * 4u / SQ_USULS[sq.usul_now].den;   /* the MIDI clock: quarters */
    sq.pos += sq.step;
    sq.samples += CK_STEP;
    {                                    /* where it is, for the screen and live recording */
        uint32_t t = (uint32_t)(sq.pos >> 32), s = sq.st ? sq.st - 1u : 0u, l = sq_steplen(s);
        sq.cur_ps = sq.cyc * sq.n + s;
        sq.cur_frac = l ? (t - sq.start[s]) * 256u / l : 0u;
        if (sq.cur_frac > 255u)
            sq.cur_frac = 255u;
    }
    if ((uint32_t)(sq.pos >> 32) >= sq.start[sq.n]) {   /* the cycle's end */
        sq.abs_base += sq.start[sq.n];
        sq.pos -= (uint64_t)sq.start[sq.n] << 32;
        sq.cycles_total++;
        if (++sq.cyc >= p->cycles) {     /* the pattern's end: the chain's next, or again */
            sq.cyc = 0;
            if (sq.chain_on) {
                uint32_t ni = sq.chain_i + 1u;
                if (ni >= SQ_NPAT || !sq_g.chain[ni]) {
                    if (!sq_g.loop) {
                        sq_end();
                        return;
                    }
                    ni = 0;
                }
                sq.chain_i = (uint8_t)ni;
                sq.pat = (uint8_t)(sq_g.chain[ni] - 1u);
            } else if (!sq_g.loop && sq.want_pat == sq.pat && sq.pat != SQ_DZ) {
                sq_end();
                return;
            }
        }
        sq_cycle_begin();
    }
}

/* ---------------------------------------------------------------------------- the main loop's side --- */
static void sq_start(void)
{
    sq.req_stop = 0;
    sq.req_start = 1;
}
static void sq_stop(void)
{
    sq.req_start = 0;
    sq.req_stop = 1;
}

static void sq_init(void)
{
    uint32_t i;
    for (i = 0; i <= SQ_NPAT; i++)       /* pattern N: usul N to start with (every usul one turn away) */
        sq_pat_default(&sq_pats[i], i == SQ_DZ ? 0u : i % SQ_NUSUL);
    memset(&sq_g, 0, sizeof sq_g);
    sq_g.magic = SQ_MAGIC;
    sq_g.loop = 1;
    sq_g.quant = 1;
    sq_pats[SQ_DZ].drum = SQ_DAVUL;
}

/* the parts set from the main loop (the seq screen: its keys audition the tracks; nothing plays) */
static void sq_parts_main(const sq_pat_t *p)
{
    uint32_t i;
    for (i = 0; i < 3u; i++) {
        kv_part(i + 1u, p->inst[i] % KV_MELODIC, i == 1u ? 2u : 1u, i == 0u ? 5u : i == 2u ? 4u : 1u,
                KVP_RAW_PITCH);
        kv_part_gain(i + 1u, SQ_GAIN[i]);
        kv_part_tuning(i + 1u, tn.mode);
        sq.inst_now[i] = p->inst[i];
    }
    kv_part(SQ_PART(TR_PERC), KV_KIT, 4, 3, KVP_PAD_RETRIG);
    kv_part_gain(SQ_PART(TR_PERC), SQ_GAIN[3]);
}

/* a pattern's percussion made its own (copy on edit): the preset's strokes, as pads, on its every cycle */
static void sq_perc_own(sq_pat_t *p)
{
    const sq_usul_t *u = &SQ_USULS[p->usul];
    const uint8_t *map = p->drum == SQ_DAVUL ? PAD_DAVUL : PAD_DARBUKA;
    uint32_t s, k;
    if (p->custom)
        return;
    memset(p->perc, 0, sizeof p->perc);
    for (s = 0; s < SQ_MAXSTEPS; s++) {
        const uint8_t *st = u->pat[p->var % 3u][s % u->num];
        for (k = 0; k < 2u; k++) {
            uint32_t sk = st[k] & 7u;
            if (sk && sk <= 5u) {
                p->perc[s][k] = (uint8_t)(map[sk] + 1u);
                if (k == 0u)
                    p->pvel[s] = (uint8_t)(st[k] >> 3 & 1u ? 112u : 72u);
            }
        }
    }
    p->custom = 1;
}

static uint32_t sq_steps_of(const sq_pat_t *p) { return SQ_USULS[p->usul].num * p->cycles; }

static int sq_pat_used(const sq_pat_t *p)
{
    uint32_t v, s;
    if (p->custom)
        return 1;
    for (v = 0; v < SQ_NV; v++)
        for (s = 0; s < SQ_MAXSTEPS; s++)
            if (p->note[v][s].len)
                return 1;
    return 0;
}

/* a note written, its length last (the player reads len first) */
static void sq_put(sq_note_t *n, int32_t deg, int black, int32_t comma, uint32_t len, uint32_t vel, int glide,
                   uint32_t nudge)
{
    n->len = 0;
    __asm__ volatile("" ::: "memory");
    n->deg = (int8_t)deg;
    n->cb = (uint8_t)(((uint32_t)comma & 31u) | (black ? 32u : 0u));
    n->velg = (uint8_t)((vel & 127u) | (glide ? 128u : 0u));
    n->nudge = (uint8_t)nudge;
    __asm__ volatile("" ::: "memory");
    n->len = (uint8_t)len;
}

/* ---- storage: four objects of four patterns, and the chain (SAVE on the seq screen) ---- */
#define SQ_PER_OBJ 4u
typedef char sq_fits_check[(SQ_PER_OBJ * sizeof(sq_pat_t) <= PLAT_STORE_MAX) ? 1 : -1];

static int sq_pat_ok(const sq_pat_t *p)
{
    return p->usul < SQ_NUSUL && p->cycles && p->cycles <= SQ_MAXCYC && p->feel <= 100u && p->var <= 2u &&
           p->drum <= SQ_DAVUL && p->bpm >= SQ_BPM_MIN && p->bpm <= sq_bpm_max(p);
}

static void sq_load(void)                /* (at power-on, before anything plays: loaded in place) */
{
    uint32_t o, i;
    sq_glob_t g;
    if (plat_store_load(OBJ_SEQ, &g, sizeof g) == (int)sizeof g && g.magic == SQ_MAGIC)
        sq_g = g;
    for (o = 0; o < SQ_NPAT / SQ_PER_OBJ; o++) {
        sq_pat_t *p = &sq_pats[o * SQ_PER_OBJ];
        if (plat_store_load(OBJ_PAT0 + o, p, SQ_PER_OBJ * sizeof(sq_pat_t)) != (int)(SQ_PER_OBJ * sizeof(sq_pat_t)))
            for (i = 0; i < SQ_PER_OBJ; i++)
                sq_pat_default(&p[i], (o * SQ_PER_OBJ + i) % SQ_NUSUL);
        for (i = 0; i < SQ_PER_OBJ; i++)
            if (!sq_pat_ok(&p[i]))
                sq_pat_default(&p[i], (o * SQ_PER_OBJ + i) % SQ_NUSUL);
    }
    for (i = 0; i < SQ_NPAT; i++)
        if (sq_g.chain[i] > SQ_NPAT)
            sq_g.chain[i] = 0;
    if (sq_g.cur >= SQ_NPAT)
        sq_g.cur = 0;
}

static uint8_t sq_dirty;                 /* the store objects to write: bit 0 the chain, 1.. a group of 4 patterns */
static void sq_touch(uint32_t pat) { sq_dirty |= (uint8_t)(pat < SQ_NPAT ? 2u << (pat / SQ_PER_OBJ) : 0u); }

static int sq_save(void)                 /* what changed (a sector's erase silences 8..17 ms: not while playing) */
{
    uint32_t o;
    int rc = 0;
    if (sq_dirty & 1u)
        rc = plat_store_save(OBJ_SEQ, &sq_g, sizeof sq_g);
    for (o = 0; rc == 0 && o < SQ_NPAT / SQ_PER_OBJ; o++)
        if (sq_dirty >> (o + 1u) & 1u)
            rc = plat_store_save(OBJ_PAT0 + o, &sq_pats[o * SQ_PER_OBJ], SQ_PER_OBJ * sizeof(sq_pat_t));
    if (rc == 0)
        sq_dirty = 0;
    return rc;
}

/* a pattern copied over another that may be playing: no note is read half written (lengths last) */
static void sq_copy(sq_pat_t *d, const sq_pat_t *src)
{
    uint32_t v, s;
    for (v = 0; v < SQ_NV; v++)
        for (s = 0; s < SQ_MAXSTEPS; s++)
            d->note[v][s].len = 0;
    __asm__ volatile("" ::: "memory");
    memcpy(d, src, sizeof *d - sizeof d->note);
    for (v = 0; v < SQ_NV; v++)
        for (s = 0; s < SQ_MAXSTEPS; s++) {
            sq_note_t n = src->note[v][s];
            uint8_t len = n.len;
            n.len = 0;
            d->note[v][s] = n;
            __asm__ volatile("" ::: "memory");
            d->note[v][s].len = len;
        }
}

static void sq_clear_voice(sq_pat_t *p, uint32_t v)
{
    uint32_t s;
    for (s = 0; s < SQ_MAXSTEPS; s++)
        p->note[v][s].len = 0;
}
