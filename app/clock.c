/* SPDX-License-Identifier: GPL-3.0-only */
/* Kochekche: the one clock (Phase 4). Every player runs on it: the voice layer calls ck_tick at each 32-sample step
 * (kv_set_clock), which runs the demo player (player.c) and the sequencer (seq.c), then the MIDI clock. One transport:
 * one player owns it at a time (ck_take: the other stops); the tempo -> step math is shared (ck_step_q32); the MIDI
 * clock out follows whichever plays, in quarter notes (24 a quarter), with Start and Stop; a MIDI clock coming in
 * gives its tempo (ck.ext_qbpm100, from the 24 clocks of each quarter) and its Start / Stop (the sequencer follows them:
 * seq.c). Part of app.c's unity build, before player.c and seq.c. */

enum { CK_NONE, CK_DEMO, CK_SEQ };
#define CK_STEP 32u                      /* samples a clock call (the engine's block) */
#define CK_FS 44100u

static struct {
    volatile uint8_t owner;              /* who plays now (render side) */
    volatile uint32_t qbpm100;           /* its tempo in quarter notes, BPM x 100 (the MIDI clock's) */
    uint32_t mbpm;                       /* the MIDI clock's step at this tempo .. */
    uint64_t minc, mph;                  /* .. and its phase, Q32 of a clock pulse */
    uint8_t mstart, mstop;               /* Start / Stop to send */
    volatile uint8_t midi_out;           /* the clock out on (default on) */
    volatile uint32_t sent;              /* clock pulses sent (tests) */
    /* in */
    volatile uint32_t ext_qbpm100;       /* an incoming clock's tempo (0: none for 0.5 s) */
    uint32_t ext_n, ext_t0, ext_last;    /* pulses since the mark, the mark's time, the last's (plat_ticks24) */
    volatile uint8_t ext_start, ext_stop;   /* Start / Stop came in (the main loop takes them) */
    uint32_t samples;                    /* since power-on, the render's own time (ext timeout) */
    uint32_t ext_seen;                   /* samples at the last pulse */
    /* the accelerando (Phase 6): every player's tempo times acc; held: it moves, let go: it holds; a stop: 1 */
    volatile int8_t acc_dir;             /* the main loop's: +1 faster, -1 slower, 0 hold */
    volatile uint8_t acc_exp;            /* the shape: 0 linear (+0.15 a second), 1 exponential (x 2^(0.25 a second)) */
    volatile float acc;                  /* 1.0: as written */
} ck = {.owner = CK_NONE, .midi_out = 1, .acc = 1.0f};

/* a tempo (BPM x 100) through the accelerando, held in lo..hi */
static uint32_t ck_tempo(uint32_t bpm100, uint32_t lo, uint32_t hi)
{
    float b = (float)bpm100 * ck.acc;
    return b < (float)lo ? lo : b > (float)hi ? hi : (uint32_t)b;
}

/* n / d without the compiler's 64-bit divide (the device links no libgcc): shift and subtract, only on a change */
static uint64_t ck_udiv64(uint64_t n, uint32_t d)
{
    uint64_t q = 0, r = 0;
    int i;
    for (i = 63; i >= 0; i--) {
        r = r << 1 | (n >> i & 1u);
        if (r >= d) {
            r -= d;
            q |= 1ull << i;
        }
    }
    return q;
}

/* ticks a clock call, Q32: bpm100 beats a minute of ppb ticks each */
static uint64_t ck_step_q32(uint32_t bpm100, uint32_t ppb)
{
    return ck_udiv64((uint64_t)(CK_STEP * bpm100 * ppb) << 32, 100u * 60u * CK_FS);
}

static void pl_end(void);
static void sq_end(void);
static void pl_clock(void);
static void sq_clock(void);
static void hm_tick(void);
static void hm_melody(uint32_t src, int32_t deg, int black);
static void hm_melody_off(uint32_t src);
static void hm_retune(void);

/* the main loop's messages to the audio side (one writer, one reader): the keys' melody for the harmony, a kit hit
 * to come (a flam's) */
enum { CM_MEL_ON, CM_MEL_OFF, CM_HIT, CM_RETUNE };
typedef struct { uint8_t type, a, b, c; int32_t d; } ck_msg_t;
#define CK_NQ 32
static ck_msg_t ck_q[CK_NQ];
static void rh_tick(void);
static volatile uint32_t ck_qw, ck_qr;
static void ck_post(uint32_t type, uint32_t a, uint32_t b, uint32_t c, int32_t d)
{
    uint32_t w = ck_qw;
    if (w - ck_qr >= CK_NQ)
        return;
    ck_q[w % CK_NQ].type = (uint8_t)type;
    ck_q[w % CK_NQ].a = (uint8_t)a;
    ck_q[w % CK_NQ].b = (uint8_t)b;
    ck_q[w % CK_NQ].c = (uint8_t)c;
    ck_q[w % CK_NQ].d = d;
    __asm__ volatile("" ::: "memory");
    ck_qw = w + 1u;
}

/* kit hits to come (flams, rolls): audio side */
#define CK_NHIT 16
static struct { uint32_t t; uint8_t part, pad, vel; } ck_hit[CK_NHIT];
static uint32_t ck_nhit;

/* the transport: who now plays (the other stops at once); the MIDI clock starts over */
static void ck_take(uint32_t who)
{
    if (ck.owner != CK_NONE && ck.owner != who) {
        if (ck.owner == CK_DEMO)
            pl_end();
        else
            sq_end();
    }
    ck.owner = (uint8_t)who;
    ck.mstart = 1;
    ck.mph = 0xFFFFFFFFull;              /* (the first pulse with the Start) */
}

static void ck_release(uint32_t who)
{
    if (ck.owner == who) {
        ck.owner = CK_NONE;
        ck.mstop = 1;
        ck.acc = 1.0f;                   /* the tempo as written again */
    }
}

static void ck_send(uint32_t status)
{
    if (ck.midi_out)
        plat_midi_send(0x0Fu | status << 8, TO_USB | TO_BLE);
}

static void ck_midi(void)
{
    if (ck.mstop) {
        ck.mstop = 0;
        ck_send(0xFCu);
    }
    if (ck.owner == CK_NONE || !ck.qbpm100)
        return;
    if (ck.mstart) {
        ck.mstart = 0;
        ck_send(0xFAu);
    }
    if (ck.qbpm100 != ck.mbpm) {         /* pulses a clock call, Q32: 24 a quarter */
        ck.minc = ck_step_q32(ck.qbpm100, 24u);
        ck.mbpm = ck.qbpm100;
    }
    ck.mph += ck.minc;
    while (ck.mph >= 1ull << 32) {
        ck.mph -= 1ull << 32;
        ck_send(0xF8u);
        ck.sent++;
    }
}

/* a real-time message in (the render's MIDI read): the clock's tempo, Start and Stop */
static void ck_midi_in(uint32_t status)
{
    if (status == 0xF8u) {
        uint32_t t = plat_midi_in_t24();
        if (!ck.ext_n || ck.samples - ck.ext_seen > CK_FS / 2u) {
            ck.ext_n = 0;
            ck.ext_t0 = t;
        } else if (ck.ext_n % 24u == 0u) {   /* a quarter: its tempo (plat_ticks24: 24 MHz) */
            uint32_t dt = t - ck.ext_t0;
            if (dt)
                ck.ext_qbpm100 = (uint32_t)(1.44e11f / (float)dt);   /* 100 x 60 s x 24 MHz / dt */
            ck.ext_t0 = t;
            ck.ext_n = 0;
        }
        ck.ext_n++;
        ck.ext_seen = ck.samples;
    } else if (status == 0xFAu || status == 0xFBu) {
        ck.ext_start = 1;
    } else if (status == 0xFCu) {
        ck.ext_stop = 1;
    }
}

static void ck_r_hit(uint32_t delay, uint32_t part, uint32_t pad, uint32_t vel)   /* delay: samples */
{
    if (ck_nhit >= CK_NHIT)
        return;
    ck_hit[ck_nhit].t = ck.samples + delay;
    ck_hit[ck_nhit].part = (uint8_t)part;
    ck_hit[ck_nhit].pad = (uint8_t)pad;
    ck_hit[ck_nhit].vel = (uint8_t)vel;
    ck_nhit++;
}

/* the voice layer's step hook: the main loop's messages, every player, the harmony, then the MIDI clock */
static void ck_tick(void)
{
    uint32_t i;
    ck.samples += CK_STEP;
    while (ck_qr != ck_qw) {
        ck_msg_t m = ck_q[ck_qr % CK_NQ];
        __asm__ volatile("" ::: "memory");
        ck_qr++;
        if (m.type == CM_MEL_ON)
            hm_melody(0, m.d, m.a);
        else if (m.type == CM_MEL_OFF)
            hm_melody_off(0);
        else if (m.type == CM_HIT)
            ck_r_hit((uint32_t)m.d, m.a, m.b, m.c);
        else if (m.type == CM_RETUNE)
            hm_retune();
    }
    for (i = 0; i < ck_nhit;)
        if ((int32_t)(ck.samples - ck_hit[i].t) >= 0) {
            kv_r_pad(ck_hit[i].part, ck_hit[i].pad, ck_hit[i].vel, 0);
            ck_hit[i] = ck_hit[--ck_nhit];
        } else {
            i++;
        }
    if (ck.ext_qbpm100 && ck.samples - ck.ext_seen > CK_FS / 2u)
        ck.ext_qbpm100 = 0;              /* the clock in stopped */
    if (ck.acc_dir && ck.owner != CK_NONE) {   /* the accelerando: a smooth ramp, every block (32 samples) */
        float dt = (float)CK_STEP / (float)CK_FS, a = ck.acc;
        if (ck.acc_exp)
            a *= fm_exp2f((ck.acc_dir > 0 ? 0.25f : -0.25f) * dt);
        else
            a += (ck.acc_dir > 0 ? 0.15f : -0.15f) * dt;
        ck.acc = a < 0.25f ? 0.25f : a > 4.0f ? 4.0f : a;
    }
    pl_clock();
    sq_clock();
    rh_tick();
    hm_tick();
    ck_midi();
}
