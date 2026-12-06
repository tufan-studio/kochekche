/* SPDX-License-Identifier: GPL-3.0-only */
/* Kochekche: the rhapsody, the ritardando and the morph lanes (Phase 6). Part of app.c's unity build, after seq.c.
 *
 * A rhapsody is up to eight sections, A..H, played in order over the sequencer: each section a chain of up to four
 * sources (a pattern, or an usul's preset with no notes) played `reps` times; its tempo from bpm0 to bpm1 (linear or
 * exponential, smooth: every 32 samples); its morph from m0 to m1, or a morph lane; its makam and karar (written at
 * the boundary, so the first note of the section is in it; the main loop follows: the drone and the held keys glide);
 * its ornament amount and harmony mode; how it goes into the next: CUT, FILL (its last cycle the usul's fill), BREAK
 * (a silent cycle, a zil on its one), RAMP (its last cycle's tempo glides to the next section's). The built-in
 * KOCHEKCHE (rh_template): Semai 6/8 at 70, then Aksak 110 -> 130, Devr-i hindi 140, Aksak 150 -> 190, Aksak 200 ->
 * 230, the morph from Halk to Orkestra across it; usul presets and a drone: it plays with nothing to put in.
 *
 * The morph lanes: four, each 48 points a cycle, up to 16 cycles; its length the pattern's, the section's or its
 * own (N cycles). K4 recorded on the clock (REC: overwritten; DUB: only where K4 moves), looped, cleared, or made
 * (ramp up, ramp down, sine). A lane plays in a section (its LANE) or with the sequencer (SEQ LANE). The automated
 * morph goes to every part (kvoice.c kv_morph_force); K4 turned takes over (OVERRIDE): with LATCH off it gives back
 * 1.5 s after K4 rests, with LATCH on it keeps it until the stop.
 *
 * Two sides, as the sequencer: the main loop edits and asks (rh.req_*), the audio side plays (rh_tick, the hooks
 * seq.c calls). One store object: OBJ_RHAP. */

#define RH_NSEC 8
#define RH_NLANE 4
#define RH_LPTS 48                       /* a lane's points a cycle */
#define RH_LMAXC 16                      /* its cycles at most */
#define RH_SRC_USUL 0x80u                /* a source: pattern + 1, or 0x80 | usul (its preset) */
#define RH_KEEP 0xFFu                    /* makam / ornament / harmony: as they are */
#define RH_KARAR_KEEP (-128)
#define RH_MAGIC 0x4B524831u             /* "KRH1" */
#define RH_EMPTY 0xFFu                   /* a lane point never recorded */
enum { RT_CUT, RT_FILL, RT_BREAK, RT_RAMP, RT_N };
enum { LL_PATTERN, LL_SECTION, LL_FREE, LL_N };
enum { LS_OFF, LS_PLAY, LS_REC, LS_DUB };
#define RF_EXP 1u                        /* a section's flags: its tempo curve exponential */
#define RF_DRONE 2u                      /* the drone on through it */
static const char *const RT_NAME[RT_N] = {"CUT", "FILL", "BREAK", "RAMP"};
static const char *const LL_NAME[LL_N] = {"PATTERN", "SECTION", "FREE"};
static const char *const RH_LETTER[RH_NSEC] = {"A", "B", "C", "D", "E", "F", "G", "H"};

typedef struct {
    uint8_t on;
    uint8_t src[4];                      /* 0: the chain's end */
    uint8_t reps;                        /* 1..16 */
    uint16_t bpm0, bpm1;                 /* the base note's BPM, 40..300 */
    uint8_t m0, m1;                      /* the morph 0..100 */
    uint8_t lane;                        /* 0: m0 -> m1; 1..4: that lane */
    uint8_t makam;                       /* RH_KEEP or 0..9 */
    int8_t karar;                        /* commas from the makam's own, RH_KARAR_KEEP: as it is */
    uint8_t orn, harm;                   /* RH_KEEP or 0..100 / HM_* */
    uint8_t trans, flags;
    uint8_t rvs;                         /* the reverb's sends through it: 0 as set, 1..101: 0..100 % */
    uint8_t rsv[2];
} rh_sec_t;

typedef struct {
    uint8_t len, ncyc, rsv[2];           /* LL_*; LL_FREE's cycles 1..16 */
    uint8_t v[RH_LMAXC * RH_LPTS];       /* 0..100, RH_EMPTY */
} rh_lane_t;

typedef struct {
    uint32_t magic;
    rh_sec_t sec[RH_NSEC];
    rh_lane_t lane[RH_NLANE];
    uint8_t seq_lane, latch, acc_exp, cadence;   /* the sequencer's lane (0 none); LATCH; the curve; the cadence */
} rh_store_t;
typedef char rh_fits_check[(sizeof(rh_store_t) <= PLAT_STORE_MAX) ? 1 : -1];

static rh_store_t rh_s PLAT_POOL;

static struct {
    /* the main loop's asks */
    volatile uint8_t req_play, loop_sec, next_req;
    volatile int8_t jump;                /* a section to go to at the cycle's end (-1 none) */
    volatile uint8_t override;           /* K4 has the morph (the lane / section gives it back when 0) */
    volatile uint8_t rec_lane, rec_mode; /* the lane recording (0 none), LS_REC / LS_DUB */
    volatile uint8_t k4;                 /* the live K4 0..100 */
    volatile uint8_t k4_moving;          /* K4 turned in the last 0.3 s (DUB writes then) */
    /* the audio side */
    volatile uint8_t playing;
    uint8_t sec, ci, rep, brk, last;     /* the section, its chain's source, its repeat; a break cycle; its last */
    uint32_t cyc_in, cycles;             /* cycles played of the section; its length */
    uint32_t free_cyc;                   /* cycles since the start (FREE lanes) */
    float bpm_cyc0;                      /* the tempo at the last cycle's start (RAMP) */
    float rit;                           /* the ritardando's factor (1 none) */
    uint8_t rit_on, cadence_due;
    /* readouts */
    volatile uint8_t cur_sec, cur_brk;
    volatile uint32_t frac;              /* how far into the section 0..1000 */
    volatile int32_t auto_m;             /* the automated morph 0..1000 (-1 none) */
    volatile uint32_t bpm100;            /* the rhapsody's tempo now (before the accelerando) */
    volatile int8_t ramp;                /* the tempo moving: +1 up, -1 down */
    volatile uint32_t gen;               /* a section started (the main loop: makam, drone, harmony) */
    volatile uint32_t sections, breaks, fills;
    volatile int32_t lane_val[RH_NLANE]; /* each lane's value now (-1 empty) */
    volatile uint32_t rec_pts;           /* points written */
    float jerk_prev, jerk_max;           /* the tempo's steps (tests: a ramp is smooth) */
    uint8_t jerk_skip;                   /* blocks not measured: a boundary's jump is the music's (CUT, BREAK) */
    uint32_t bpm_prev;
} rh = {.jump = -1, .auto_m = -1, .rit = 1.0f};

/* ---------------------------------------------------------------------------------- the template --- */
static void rh_sec_default(rh_sec_t *c)
{
    memset(c, 0, sizeof *c);
    c->reps = 1;
    c->bpm0 = c->bpm1 = 120;
    c->makam = RH_KEEP;
    c->karar = RH_KARAR_KEEP;
    c->orn = RH_KEEP;
    c->harm = RH_KEEP;
}

static void rh_set(uint32_t i, uint32_t usul, uint32_t reps, uint32_t b0, uint32_t b1, uint32_t m0, uint32_t m1,
                   uint32_t trans, uint32_t orn)
{
    rh_sec_t *c = &rh_s.sec[i];
    rh_sec_default(c);
    c->on = 1;
    c->src[0] = (uint8_t)(RH_SRC_USUL | usul);
    c->reps = (uint8_t)reps;
    c->bpm0 = (uint16_t)b0;
    c->bpm1 = (uint16_t)b1;
    c->m0 = (uint8_t)m0;
    c->m1 = (uint8_t)m1;
    c->trans = (uint8_t)trans;
    c->orn = (uint8_t)orn;
    c->flags = RF_DRONE;
}

/* KOCHEKCHE, after Erkin's rhapsody: slow and Halk, then faster, the orchestra coming in (usuls.py: 6 SEMAI,
 * 0 AKSAK, 3 DEVRI HINDI) */
static void rh_template(void)
{
    uint32_t i;
    for (i = 0; i < RH_NSEC; i++)
        rh_sec_default(&rh_s.sec[i]);
    rh_set(0, 6, 4, 70, 70, 0, 0, RT_BREAK, RH_KEEP);
    rh_set(1, 0, 6, 110, 130, 0, 30, RT_RAMP, RH_KEEP);
    rh_set(2, 3, 8, 140, 140, 30, 60, RT_FILL, RH_KEEP);
    rh_set(3, 0, 8, 150, 190, 60, 85, RT_RAMP, RH_KEEP);
    rh_set(4, 0, 8, 200, 230, 100, 100, RT_CUT, RH_KEEP);
    rh_s.sec[3].flags |= RF_EXP;
}

static void rh_defaults(void)
{
    uint32_t i;
    memset(&rh_s, 0, sizeof rh_s);
    rh_s.magic = RH_MAGIC;
    for (i = 0; i < RH_NLANE; i++) {
        rh_s.lane[i].len = LL_PATTERN;
        rh_s.lane[i].ncyc = 4;
        memset(rh_s.lane[i].v, RH_EMPTY, sizeof rh_s.lane[i].v);
    }
    rh_s.latch = 0;
    rh_s.acc_exp = 1;
    rh_s.cadence = 1;
    rh_template();
}

static int rh_ok(void)
{
    uint32_t i;
    if (rh_s.magic != RH_MAGIC || rh_s.seq_lane > RH_NLANE)
        return 0;
    for (i = 0; i < RH_NSEC; i++) {
        const rh_sec_t *c = &rh_s.sec[i];
        if (c->rvs > 101u || c->reps < 1u || c->reps > 16u || c->bpm0 < SQ_BPM_MIN || c->bpm0 > SQ_BPM_MAX || c->bpm1 < SQ_BPM_MIN ||
            c->bpm1 > SQ_BPM_MAX || c->m0 > 100u || c->m1 > 100u || c->lane > RH_NLANE || c->trans >= RT_N ||
            (c->makam != RH_KEEP && c->makam >= TN_NMAKAM) || (c->orn != RH_KEEP && c->orn > 100u) ||
            (c->harm != RH_KEEP && c->harm >= HM_NMODE))
            return 0;
        {
            uint32_t k;
            for (k = 0; k < 4u; k++)     /* a source: 0 (the end), a pattern + 1, or 0x80 | an usul */
                if (c->src[k] & RH_SRC_USUL ? (c->src[k] & 0x7Fu) >= SQ_NUSUL : c->src[k] > SQ_NPAT)
                    return 0;
        }
    }
    for (i = 0; i < RH_NLANE; i++)
        if (rh_s.lane[i].len >= LL_N || !rh_s.lane[i].ncyc || rh_s.lane[i].ncyc > RH_LMAXC)
            return 0;
    return 1;
}

static void rh_load(void)
{
    if (plat_store_load(OBJ_RHAP, &rh_s, sizeof rh_s) != (int)sizeof rh_s || !rh_ok())
        rh_defaults();
}

static int rh_save(void) { return plat_store_save(OBJ_RHAP, &rh_s, sizeof rh_s); }

/* a section's source as a pattern: a pattern of the 16, or the scratch pattern made the usul's preset */
static uint32_t rh_src_pat(uint32_t src, uint32_t bpm)
{
    if (src & RH_SRC_USUL) {
        sq_pat_t *p = &sq_pats[SQ_RH];
        uint32_t u = (src & 0x7Fu) % SQ_NUSUL;
        if (p->usul != u || !p->cycles) {
            sq_pat_default(p, u);
            p->drum = SQ_USULS[u].drum;
        }
        p->bpm = (uint16_t)bpm;
        return SQ_RH;
    }
    return (src - 1u) % SQ_NPAT;
}

static uint32_t rh_chain_len(const rh_sec_t *c)   /* its sources */
{
    uint32_t n = 0;
    while (n < 4u && c->src[n])
        n++;
    return n ? n : 1u;
}

static uint32_t rh_src_cycles(uint32_t src)
{
    if (!src || (src & RH_SRC_USUL))
        return 1u;
    return sq_pats[(src - 1u) % SQ_NPAT].cycles;
}

static uint32_t rh_sec_cycles(const rh_sec_t *c)   /* its length in cycles */
{
    uint32_t i, n = 0, len = rh_chain_len(c);
    for (i = 0; i < len; i++)
        n += rh_src_cycles(c->src[i]);
    return n * c->reps;
}

static int32_t rh_next_sec(int32_t from)  /* the next used section after from (-1: none) */
{
    int32_t i;
    for (i = from + 1; i < RH_NSEC; i++)
        if (rh_s.sec[i].on)
            return i;
    return -1;
}

static int rh_any(void) { return rh_next_sec(-1) >= 0; }

/* --------------------------------------------------------------------------------- the audio side --- */
static uint32_t rh_sec_bpm100(const rh_sec_t *c, float f)   /* its tempo at f (0..1 of it) */
{
    float a = (float)c->bpm0, b = (float)c->bpm1, v;
    f = f < 0.0f ? 0.0f : f > 1.0f ? 1.0f : f;
    if ((c->flags & RF_EXP) && a != b)
        v = a * fm_exp2f(f * fm_log2f(b / a));
    else
        v = a + (b - a) * f;
    return (uint32_t)(v * 100.0f);
}

static void rh_sec_start(uint32_t i)     /* (at a cycle boundary) */
{
    const rh_sec_t *c = &rh_s.sec[i];
    rh.sec = (uint8_t)i;
    rh.ci = 0;
    rh.rep = 0;
    rh.cyc_in = 0;
    rh.brk = 0;
    rh.cycles = rh_sec_cycles(c);
    sq.pat = (uint8_t)rh_src_pat(c->src[0], c->bpm0);
    sq.cyc = 0;
    if (c->makam != RH_KEEP && c->makam < TN_NMAKAM) {   /* the makam: before the section's first note */
        tn.makam = c->makam;
        tn.karar = 0;
    }
    if (c->karar != RH_KARAR_KEEP)
        tn.karar = c->karar;
    rh.cur_sec = (uint8_t)i;
    rh.jerk_skip = 3;
    rh.sections++;
    rh.gen++;
}

static void rh_begin(void)               /* sq_begin's: the first section (or the one jumped to) */
{
    int32_t first = rh.jump >= 0 && rh_s.sec[rh.jump].on ? rh.jump : rh_next_sec(-1);
    rh.jump = -1;
    rh.req_play = 0;
    if (first < 0) {
        rh_want = 0;
        return;
    }
    rh.playing = 1;
    rh.free_cyc = 0;
    rh.rit = 1.0f;
    rh.rit_on = 0;
    rh.cadence_due = 0;
    rh.jerk_max = 0.0f;
    rh.bpm_prev = 0;
    sq.chain_on = 0;
    rh_sec_start((uint32_t)first);
    rh.bpm_cyc0 = (float)rh_sec_bpm100(&rh_s.sec[first], 0.0f);
}

/* the sequencer's cycle ended: the next cycle's pattern; 0: the rhapsody's end */
static int rh_cycle_end(void)
{
    const rh_sec_t *c = &rh_s.sec[rh.sec];
    int32_t nx;
    rh.free_cyc++;
    if (rh.rit_on) {                     /* the ritardando's cycle is over: the cadence, the end */
        rh.cadence_due = 1;
        return 0;
    }
    if (rh.brk) {                        /* the break's silent cycle over: the next section */
        rh.brk = 0;
        rh.cur_brk = 0;
        nx = rh.jump >= 0 ? rh.jump : rh_next_sec(rh.sec);
        rh.jump = -1;
        if (nx < 0)
            return 0;
        rh_sec_start((uint32_t)nx);
        return 1;
    }
    rh.cyc_in++;
    if (++sq.cyc >= sq_pats[sq.pat].cycles) {   /* the source's end: the chain's next */
        sq.cyc = 0;
        if (++rh.ci >= rh_chain_len(c)) {
            rh.ci = 0;
            rh.rep++;
        }
        sq.pat = (uint8_t)rh_src_pat(c->src[rh.ci] ? c->src[rh.ci] : c->src[0], c->bpm0);
    }
    if (rh.cyc_in >= rh.cycles || rh.next_req || rh.jump >= 0) {   /* the section's end */
        int jumped = rh.jump >= 0 || rh.next_req;
        rh.next_req = 0;
        if (rh.loop_sec && !jumped) {
            rh_sec_start(rh.sec);
            return 1;
        }
        nx = rh.jump >= 0 ? rh.jump : rh_next_sec(rh.sec);
        if (c->trans == RT_BREAK && !jumped) {   /* a silent cycle first (the next pattern's grid) */
            rh.brk = 1;
            rh.cur_brk = 1;
            rh.jerk_skip = 3;
            rh.breaks++;
            sq.cyc = 0;
            if (nx >= 0)
                sq.pat = (uint8_t)rh_src_pat(rh_s.sec[nx].src[0], rh_s.sec[nx].bpm0);
            return 1;
        }
        rh.jump = -1;
        if (nx < 0) {
            if (rh_s.cadence) {           /* the last cycle again, slowing to the cadence */
                rh.rit_on = 1;
                sq.cyc = 0;
                return 1;
            }
            return 0;
        }
        rh_sec_start((uint32_t)nx);
        return 1;
    }
    if (rh.cyc_in + 1u == rh.cycles && c->trans == RT_FILL && !rh.loop_sec) {   /* its last cycle: the fill */
        sq.fill_req = 1;
        rh.fills++;
    }
    return 1;
}

static int rh_mute(void) { return rh.playing && rh.brk; }
static int rh_cadence_due(void)
{
    int d = rh.cadence_due;
    rh.cadence_due = 0;
    return d;
}

/* the tempo now (BPM x 100, before the accelerando): the section's curve, a RAMP's glide into the next */
static uint32_t rh_bpm(float cyc_frac)
{
    const rh_sec_t *c = &rh_s.sec[rh.sec];
    float f = rh.cycles ? ((float)rh.cyc_in + cyc_frac) / (float)rh.cycles : 0.0f, v;
    int32_t nx;
    if (rh.brk) {                        /* the break: the next section's first tempo already */
        nx = rh_next_sec(rh.sec);
        return nx >= 0 ? (uint32_t)rh_s.sec[nx].bpm0 * 100u : (uint32_t)c->bpm1 * 100u;
    }
    v = (float)rh_sec_bpm100(c, f);
    if (c->trans == RT_RAMP && rh.cyc_in + 1u >= rh.cycles && !rh.loop_sec &&
        (nx = rh_next_sec(rh.sec)) >= 0) {   /* the last cycle: from where it is to the next's start */
        float from = (float)rh_sec_bpm100(c, (float)rh.cyc_in / (float)rh.cycles);
        v = from + ((float)rh_s.sec[nx].bpm0 * 100.0f - from) * cyc_frac;
    }
    rh.frac = (uint32_t)(f * 1000.0f);
    return (uint32_t)v;
}

/* the sequencer's tempo with the rhapsody and the ritardando in it (cyc_frac: 0..1 of the cycle) */
static uint32_t rh_tempo(uint32_t base100, float cyc_frac)
{
    float b = rh.playing ? (float)rh_bpm(cyc_frac) : (float)base100;
    if (rh.playing)
        rh.bpm100 = (uint32_t)b;
    if (rh.rit_on || sq.rit_req) {       /* the ritardando: to 60% across the cycle, gently at first */
        float r = 1.0f - 0.4f * cyc_frac * cyc_frac;
        rh.rit = r;
        b *= r;
    } else {
        rh.rit = 1.0f;
    }
    return (uint32_t)b;
}

/* a lane's place: its cycle (0..) and the point in it */
static int32_t rh_lane_at(uint32_t ln, float cyc_frac)
{
    const rh_lane_t *l = &rh_s.lane[ln];
    uint32_t len, idx, pt;
    int32_t a, b;
    float x, w;
    if (l->len == LL_SECTION && rh.playing) {
        len = rh.cycles;
        idx = rh.cyc_in;
    } else if (l->len == LL_FREE) {
        len = l->ncyc;
        idx = rh.playing ? rh.free_cyc : sq.cycles_total;
    } else {
        len = sq_pats[sq.pat].cycles;
        idx = sq.cyc;
    }
    if (len > RH_LMAXC)
        len = RH_LMAXC;
    if (!len)
        len = 1;
    x = ((float)(idx % len) + cyc_frac) * RH_LPTS;
    pt = (uint32_t)x;
    w = x - (float)pt;
    a = l->v[pt % (len * RH_LPTS)];
    b = l->v[(pt + 1u) % (len * RH_LPTS)];
    if (a == RH_EMPTY)
        return -1;
    if (b == RH_EMPTY)
        b = a;
    return (int32_t)(((float)a + (float)(b - a) * w) * 10.0f);
}

static void rh_lane_write(uint32_t ln, float cyc_frac, uint32_t v)
{
    rh_lane_t *l = &rh_s.lane[ln];
    uint32_t len, idx;
    if (l->len == LL_SECTION && rh.playing) {
        len = rh.cycles;
        idx = rh.cyc_in;
    } else if (l->len == LL_FREE) {
        len = l->ncyc;
        idx = rh.playing ? rh.free_cyc : sq.cycles_total;
    } else {
        len = sq_pats[sq.pat].cycles;
        idx = sq.cyc;
    }
    if (len > RH_LMAXC)
        len = RH_LMAXC;
    if (!len)
        len = 1;
    l->v[((idx % len) * RH_LPTS + (uint32_t)(cyc_frac * RH_LPTS)) % (len * RH_LPTS)] = (uint8_t)v;
    rh.rec_pts++;
}

/* the audio clock (after the sequencer): the automated morph, the lanes recording, the readouts */
static void rh_tick(void)
{
    float cf = 0.0f;
    int32_t m = -1;
    uint32_t i, lane = 0;
    if (!sq.playing) {
        if (rh.playing) {                /* the rhapsody ended (or stopped) */
            rh.playing = 0;
            rh.cur_brk = 0;
            rh.gen++;
        }
        rh.ramp = 0;
        rh.auto_m = -1;
        kv_morph_force = -1;
        for (i = 0; i < RH_NLANE; i++)
            rh.lane_val[i] = -1;
        return;
    }
    if (sq.n)
        cf = (float)(uint32_t)(sq.pos >> 32) / (float)sq.start[sq.n];
    cf = cf < 0.0f ? 0.0f : cf > 0.999f ? 0.999f : cf;
    for (i = 0; i < RH_NLANE; i++)
        rh.lane_val[i] = rh_lane_at(i, cf);
    if (rh.playing) {
        const rh_sec_t *c = &rh_s.sec[rh.sec];
        if (c->lane) {
            lane = c->lane;
            m = rh.lane_val[c->lane - 1u];
        } else {
            float f = rh.cycles ? ((float)rh.cyc_in + cf) / (float)rh.cycles : 0.0f;
            int32_t nx;
            f = f > 1.0f ? 1.0f : f;
            m = (int32_t)(((float)c->m0 + (float)(c->m1 - c->m0) * f) * 10.0f);
            if (rh.brk && (nx = rh_next_sec(rh.sec)) >= 0)
                m = rh_s.sec[nx].m0 * 10;
        }
        {                                /* the tempo's direction (the arrows) and its steps (smoothness) */
            uint32_t b = sq.step_bpm;
            float d = rh.bpm_prev ? (float)b - (float)rh.bpm_prev : 0.0f;
            rh.ramp = (int8_t)(rh.rit < 1.0f ? -1 : c->bpm1 > c->bpm0 || (c->trans == RT_RAMP && rh.cyc_in + 1u >= rh.cycles)
                                                       ? (d >= 0.0f ? 1 : -1)
                                                       : c->bpm1 < c->bpm0 ? -1 : 0);
            if (rh.jerk_skip) {
                rh.jerk_skip--;
            } else if (rh.bpm_prev && !rh.brk) {
                float j = d - rh.jerk_prev;
                j = j < 0.0f ? -j : j;
                if (j > rh.jerk_max)
                    rh.jerk_max = j;
            }
            rh.jerk_prev = d;
            rh.bpm_prev = b;
        }
    } else if (rh_s.seq_lane && sq.pat != SQ_DZ) {   /* the sequencer's own lane */
        lane = rh_s.seq_lane;
        m = rh.lane_val[rh_s.seq_lane - 1u];
    } else {
        rh.ramp = (int8_t)(sq.rit_req ? -1 : 0);
    }
    if (rh.rec_lane && rh.rec_lane <= RH_NLANE && (rh.rec_mode == LS_REC || rh.k4_moving)) {
        rh_lane_write(rh.rec_lane - 1u, cf, rh.k4);
        if (rh.rec_lane == lane)
            m = -1;                      /* (recording: K4 itself plays) */
    }
    rh.auto_m = m;
    kv_morph_force = m >= 0 && !rh.override ? m : -1;
}

/* ------------------------------------------------------------------------------ the main loop's side --- */
/* a lane made: 0 ramp up, 1 ramp down, 2 sine (one swell), over its length (PATTERN: pat_cycles) */
static void rh_lane_shape(uint32_t ln, uint32_t shape, uint32_t pat_cycles)
{
    rh_lane_t *l = &rh_s.lane[ln];
    uint32_t n = (l->len == LL_FREE ? l->ncyc : pat_cycles ? pat_cycles : 1u) * RH_LPTS, i;
    if (l->len == LL_SECTION) {          /* the longest section using it, else all 16 */
        uint32_t s, best = 0;
        for (s = 0; s < RH_NSEC; s++)
            if (rh_s.sec[s].on && rh_s.sec[s].lane == ln + 1u && rh_sec_cycles(&rh_s.sec[s]) > best)
                best = rh_sec_cycles(&rh_s.sec[s]);
        n = (best ? (best > RH_LMAXC ? RH_LMAXC : best) : RH_LMAXC) * RH_LPTS;
    }
    for (i = 0; i < RH_LMAXC * RH_LPTS; i++) {
        float x = (float)(i % n) / (float)(n > 1u ? n - 1u : 1u);
        float v = shape == 0u ? x : shape == 1u ? 1.0f - x : 0.5f - 0.5f * fm_cosf(6.2831853f * x);
        l->v[i] = (uint8_t)(v * 100.0f + 0.5f);
    }
}

static void rh_lane_clear(uint32_t ln) { memset(rh_s.lane[ln].v, RH_EMPTY, sizeof rh_s.lane[ln].v); }

static int rh_lane_used(uint32_t ln)
{
    uint32_t i;
    for (i = 0; i < RH_LMAXC * RH_LPTS; i++)
        if (rh_s.lane[ln].v[i] != RH_EMPTY)
            return 1;
    return 0;
}

static uint32_t rh_total_cycles(void)
{
    uint32_t i, n = 0;
    for (i = 0; i < RH_NSEC; i++)
        if (rh_s.sec[i].on)
            n += rh_sec_cycles(&rh_s.sec[i]) + (rh_s.sec[i].trans == RT_BREAK ? 1u : 0u);
    return n;
}

static int rh_auto_on(void) { return rh.auto_m >= 0 && !rh.override; }

/* ---- the Section screen: its fields, then the global ones ---- */
enum { RS_ON, RS_SRC1, RS_SRC2, RS_SRC3, RS_SRC4, RS_REPS, RS_BPM0, RS_BPM1, RS_CURVE, RS_M0, RS_M1, RS_LANE,
       RS_LLEN, RS_LCYC, RS_LMAKE, RS_MAKAM, RS_KARAR, RS_ORN, RS_HARM, RS_DRONE, RS_REVERB, RS_TRANS, RS_SEQLANE, RS_ACC,
       RS_CAD, RS_LATCH, RS_N };
static const char *const RS_NAME[RS_N] = {"SECTION", "SOURCE 1", "SOURCE 2", "SOURCE 3", "SOURCE 4", "REPEATS",
                                          "TEMPO START", "TEMPO END", "TEMPO CURVE", "MORPH START", "MORPH END",
                                          "MORPH LANE", "LANE LENGTH", "LANE CYCLES", "LANE MAKE", "MAKAM", "KARAR",
                                          "ORNAMENT", "HARMONY", "DRONE", "REVERB", "TRANSITION", "SEQ LANE",
                                          "ACCEL CURVE",
                                          "CADENCE", "LATCH"};
static const char *const RS_MAKE[4] = {"RAMP UP", "RAMP DOWN", "SINE", "CLEAR"};

static void cat(char *d, const char *s);
static void num_text(char *b, int32_t v, int digits);
static void rs_src_text(char *t, uint32_t src)
{
    t[0] = 0;
    if (!src) {
        cat(t, "--");
    } else if (src & RH_SRC_USUL) {
        cat(t, SQ_USULS[(src & 0x7Fu) % SQ_NUSUL].name);
    } else {
        cat(t, "P");
        num_text(t + 1, (int32_t)src, 2);
    }
}
