/* SPDX-License-Identifier: GPL-3.0-only */
/* Kochekche: the reverb (Phase 7). Part of app.c's unity build. Called from app_render on the wet send (kvoice.c
 * kv_render_fx: each part's send), it gives a stereo return.
 *
 * At half the rate (22.05 kHz: the wet input averaged in pairs, the return interpolated back): a pre-delay, two
 * allpass diffusers, a four-line feedback delay network (a Hadamard matrix, a low-pass in each line: the highs die
 * first) and, for ACIK HAVA, a slapback line with two taps. The lines are float in the pool RAM (39 KB: int16
 * lines left the quiet tails a few steps above zero, where they stopped decaying).
 *   ACIK HAVA  open air: little diffuse reverb (0.35..0.85 s), two slapback echoes 60..160 / 110..200 ms; SIZE is
 *              the distance (the echoes later, the reverb longer).
 *   SALON      a hall: 1.8..2.5 s measured (nominal 2.0..2.8: the damping shortens it), soft highs, dense.
 *   RADYO      an 80s plate / room: short (0.5..1.4 s), bright, dense from the start.
 *   AUTO       ACIK HAVA at Halk, SALON at Orkestra: every parameter glides with the sounding morph.
 * TONE: the damping (dark .. bright). The parameters glide (~60 ms); a type with other line lengths (RADYO) fades
 * the return out and in. Tails ring out: the stop, a section's or a makam's change do not touch it. With no input
 * and its tail under -100 dB the network is not run (no cost at rest). */

enum { RV_OFF, RV_ACIK, RV_SALON, RV_RADYO, RV_AUTO, RV_N };
static const char *const RV_NAME[RV_N] = {"OFF", "ACIK HAVA", "SALON", "RADYO", "AUTO"};
static const char *const RV_BADGE[RV_N] = {"OFF", "ACIK", "SALN", "RADY", "AUTO"};

#define RV_FS2 22050.0f
#define RV_MAXL 1100                     /* a network line's longest (50 ms) */
#define RV_ECHO 4500                     /* the slapback line (204 ms) */
#define RV_PRE 700                       /* the pre-delay (31 ms) */
#define RV_AP0 113
#define RV_AP1 79
static const uint16_t RV_LEN_HALL[4] = {653, 823, 907, 1031};    /* 29.6 .. 46.8 ms, mutually prime */
static const uint16_t RV_LEN_PLATE[4] = {163, 241, 307, 383};    /* 7.4 .. 17.4 ms */

static float rv_line[4][RV_MAXL] PLAT_POOL;
static float rv_echo[RV_ECHO] PLAT_POOL;
static float rv_pre[RV_PRE] PLAT_POOL;
static float rv_ap0[RV_AP0] PLAT_POOL, rv_ap1[RV_AP1] PLAT_POOL;

typedef struct {
    float rt60, diff, damp_hz, level, pre_ms, e1, e2, t1_ms, t2_ms;
} rv_par_t;

static struct {
    /* the main loop's */
    volatile uint8_t type, mix, size, tone;   /* RV_*, 0..100 */
    volatile int32_t morph;              /* 0..1000: AUTO's */
    /* the audio side's */
    rv_par_t p;                          /* glided */
    const uint16_t *len;
    uint8_t len_plate, fade_dir;         /* lines being changed: the return fading out (1), then in */
    float fade;
    uint32_t w, ew, pw, a0, a1;          /* write positions */
    float lp[4], in_lp, last_l, last_r;
    float g[4], dcoef;
    uint32_t idle;                       /* blocks with nothing in and nothing left */
    float mix_now;                       /* the return's level, glided (OFF: to 0, the tail let go smoothly) */
    /* readouts */
    volatile uint32_t blocks_run, blocks_idle;
    volatile float peak;
} rv = {.type = RV_AUTO, .mix = 25, .size = 50, .tone = 50, .len = RV_LEN_HALL, .fade = 1.0f};

static float rv_lerp(float a, float b, float t) { return a + (b - a) * t; }

static void rv_target(rv_par_t *t, uint32_t type, float size, float tone, float morph)
{
    rv_par_t a, s;
    a.rt60 = 0.35f + 0.5f * size;        /* ACIK HAVA */
    a.diff = 0.25f;
    a.damp_hz = 2500.0f + 4000.0f * tone;
    a.level = 0.35f;
    a.pre_ms = 10.0f + 20.0f * size;
    a.e1 = 0.45f;
    a.e2 = 0.28f;
    a.t1_ms = 60.0f + 100.0f * size;
    a.t2_ms = 110.0f + 90.0f * size;
    s.rt60 = 2.0f + 0.8f * size;         /* SALON (measured, the damping in: 1.75 .. 2.45 s; tools/rt60.py) */
    s.diff = 0.65f;
    s.damp_hz = 1800.0f + 3500.0f * tone;
    s.level = 1.0f;
    s.pre_ms = 12.0f + 18.0f * size;
    s.e1 = s.e2 = 0.0f;
    s.t1_ms = a.t1_ms;
    s.t2_ms = a.t2_ms;
    if (type == RV_ACIK) {
        *t = a;
    } else if (type == RV_SALON) {
        *t = s;
    } else if (type == RV_RADYO) {
        t->rt60 = 0.5f + 0.9f * size;
        t->diff = 0.72f;
        t->damp_hz = 4000.0f + 6000.0f * tone;
        t->level = 0.9f;
        t->pre_ms = 0.5f;
        t->e1 = t->e2 = 0.0f;
        t->t1_ms = a.t1_ms;
        t->t2_ms = a.t2_ms;
    } else {                             /* AUTO: between them by the morph */
        t->rt60 = rv_lerp(a.rt60, s.rt60, morph);
        t->diff = rv_lerp(a.diff, s.diff, morph);
        t->damp_hz = rv_lerp(a.damp_hz, s.damp_hz, morph);
        t->level = rv_lerp(a.level, s.level, morph);
        t->pre_ms = rv_lerp(a.pre_ms, s.pre_ms, morph);
        t->e1 = a.e1 * (1.0f - morph);
        t->e2 = a.e2 * (1.0f - morph);
        t->t1_ms = a.t1_ms;
        t->t2_ms = a.t2_ms;
    }
}

static void rv_clear(void)
{
    memset(rv_line, 0, sizeof rv_line);
    memset(rv_echo, 0, sizeof rv_echo);
    memset(rv_pre, 0, sizeof rv_pre);
    memset(rv_ap0, 0, sizeof rv_ap0);
    memset(rv_ap1, 0, sizeof rv_ap1);
    rv.lp[0] = rv.lp[1] = rv.lp[2] = rv.lp[3] = rv.in_lp = rv.last_l = rv.last_r = 0.0f;
}

static float rv_s16(float x)             /* (held in +-4: a runaway cannot blow up) */
{
    return x > 4.0f ? 4.0f : x < -4.0f ? -4.0f : x;
}

static int rv_active(void) { return rv.type != RV_OFF && rv.mix; }
static int rv_rested(void) { return rv.idle > 1200u || (rv.type == RV_OFF && rv.mix_now < 0.001f); }

/* the block: wet (the sends, mono, n frames at 44.1 kHz) in; the return added to l and r */
static void rv_process(const float *wet, float *l, float *r, uint32_t n)
{
    rv_par_t t, *p = &rv.p;
    float size = rv.size * 0.01f, tone = rv.tone * 0.01f, morph = rv.morph * 0.001f, mix, pk_in = 0.0f, pk = 0.0f;
    uint32_t i, k, plate = rv.type == RV_RADYO;
    morph = morph < 0.0f ? 0.0f : morph > 1.0f ? 1.0f : morph;
    rv_target(&t, rv.type == RV_OFF ? RV_AUTO : rv.type, size, tone, morph);
    if (plate != rv.len_plate && !rv.fade_dir)
        rv.fade_dir = 1;                 /* other lines: out first */
    {                                    /* glide (~60 ms: a block is 2.9 ms) */
        const float c = 0.05f;
        p->rt60 += (t.rt60 - p->rt60) * c;
        p->diff += (t.diff - p->diff) * c;
        p->damp_hz += (t.damp_hz - p->damp_hz) * c;
        p->level += (t.level - p->level) * c;
        p->pre_ms += (t.pre_ms - p->pre_ms) * c;
        p->e1 += (t.e1 - p->e1) * c;
        p->e2 += (t.e2 - p->e2) * c;
        p->t1_ms += (t.t1_ms - p->t1_ms) * 0.02f;
        p->t2_ms += (t.t2_ms - p->t2_ms) * 0.02f;
    }
    if (rv.fade_dir == 1) {
        rv.fade -= 0.1f;
        if (rv.fade <= 0.0f) {           /* silent: the lines changed */
            rv.fade = 0.0f;
            rv.fade_dir = 2;
            rv.len_plate = (uint8_t)plate;
            rv.len = plate ? RV_LEN_PLATE : RV_LEN_HALL;
            rv_clear();
        }
    } else if (rv.fade_dir == 2) {
        rv.fade += 0.1f;
        if (rv.fade >= 1.0f) {
            rv.fade = 1.0f;
            rv.fade_dir = 0;
        }
    }
    for (k = 0; k < 4u; k++)             /* each line's loss for the decay time: 10^(-3 len / (rt60 fs)) */
        rv.g[k] = fm_exp2f(-3.321928f * 3.0f * (float)rv.len[k] / (p->rt60 * RV_FS2));
    rv.dcoef = 1.0f - fm_expf(-6.2831853f * p->damp_hz / RV_FS2);
    rv.mix_now += ((rv.type == RV_OFF ? 0.0f : (float)rv.mix * 0.01f) - rv.mix_now) * 0.05f;
    mix = rv.mix_now * p->level * rv.fade;
    for (i = 0; i < n; i++) {
        float a = wet[i] < 0.0f ? -wet[i] : wet[i];
        pk_in = a > pk_in ? a : pk_in;
    }
    if (pk_in < 1e-6f && rv.idle > 1200u) {   /* nothing in, the tail gone (~3.5 s): rest */
        rv.blocks_idle++;
        return;
    }
    rv.blocks_run++;
    {
        uint32_t pre = (uint32_t)(p->pre_ms * RV_FS2 * 0.001f), t1 = (uint32_t)(p->t1_ms * RV_FS2 * 0.001f),
                 t2 = (uint32_t)(p->t2_ms * RV_FS2 * 0.001f);
        float diff = p->diff, e1 = p->e1, e2 = p->e2, dc = rv.dcoef;
        pre = pre < 1u ? 1u : pre >= RV_PRE ? RV_PRE - 1u : pre;
        t1 = t1 >= RV_ECHO ? RV_ECHO - 1u : t1;
        t2 = t2 >= RV_ECHO ? RV_ECHO - 1u : t2;
        for (i = 0; i + 1u < n; i += 2u) {
            float x = 0.5f * (wet[i] + wet[i + 1u]), y[4], h[4], ol, orr, d, v, a;
            rv.in_lp += (x - rv.in_lp) * 0.6f;   /* (a little less aliasing in the halving) */
            x = rv.in_lp;
            rv_pre[rv.pw] = rv_s16(x);           /* the pre-delay */
            d = rv_pre[(rv.pw + RV_PRE - pre) % RV_PRE];
            rv.pw = (rv.pw + 1u) % RV_PRE;
            rv_echo[rv.ew] = rv_s16(x);          /* the slapback line (the dry sends, before the diffusion) */
            v = rv_ap0[rv.a0];                   /* two allpasses (w = x + g w[-D], y = w[-D] - g w): the diffusion */
            a = d + v * diff;
            rv_ap0[rv.a0] = rv_s16(a);
            d = v - a * diff;
            rv.a0 = (rv.a0 + 1u) % RV_AP0;
            v = rv_ap1[rv.a1];
            a = d + v * diff;
            rv_ap1[rv.a1] = rv_s16(a);
            d = v - a * diff;
            rv.a1 = (rv.a1 + 1u) % RV_AP1;
            for (k = 0; k < 4u; k++) {           /* the network: read, damp, lose */
                uint32_t L = rv.len[k];
                float s = rv_line[k][(rv.w + RV_MAXL - L) % RV_MAXL];
                rv.lp[k] += (s - rv.lp[k]) * dc;
                y[k] = rv.lp[k] * rv.g[k];
            }
            h[0] = 0.5f * (y[0] + y[1] + y[2] + y[3]);   /* Hadamard */
            h[1] = 0.5f * (y[0] - y[1] + y[2] - y[3]);
            h[2] = 0.5f * (y[0] + y[1] - y[2] - y[3]);
            h[3] = 0.5f * (y[0] - y[1] - y[2] + y[3]);
            rv_line[0][rv.w] = rv_s16(h[0] + d);
            rv_line[1][rv.w] = rv_s16(h[1] + d * 0.9f);
            rv_line[2][rv.w] = rv_s16(h[2] - d * 0.8f);
            rv_line[3][rv.w] = rv_s16(h[3] + d * 0.7f);
            rv.w = (rv.w + 1u) % RV_MAXL;
            ol = 0.6f * (y[0] + y[2]);
            orr = 0.6f * (y[1] - y[3]);
            if (e1 > 0.001f || e2 > 0.001f) {    /* the slapbacks: the first left of centre, the second right */
                float s1 = rv_echo[(rv.ew + RV_ECHO - t1) % RV_ECHO];
                float s2 = rv_echo[(rv.ew + RV_ECHO - t2) % RV_ECHO];
                ol += (s1 * e1 * 0.8f + s2 * e2 * 0.4f) / (p->level > 0.05f ? p->level : 0.05f);
                orr += (s1 * e1 * 0.4f + s2 * e2 * 0.8f) / (p->level > 0.05f ? p->level : 0.05f);
            }
            rv.ew = (rv.ew + 1u) % RV_ECHO;
            ol *= mix;
            orr *= mix;
            l[i] += 0.5f * (rv.last_l + ol);     /* back to 44.1 kHz: the half-way sample interpolated */
            r[i] += 0.5f * (rv.last_r + orr);
            l[i + 1u] += ol;
            r[i + 1u] += orr;
            rv.last_l = ol;
            rv.last_r = orr;
            a = ol < 0.0f ? -ol : ol;
            pk = a > pk ? a : pk;
        }
    }
    rv.peak = pk;
    rv.idle = pk_in < 1e-6f && pk < 1e-5f ? rv.idle + 1u : 0u;
}
