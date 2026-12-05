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
} ck = {CK_NONE, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0};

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

/* the voice layer's step hook: every player, then the MIDI clock */
static void ck_tick(void)
{
    ck.samples += CK_STEP;
    if (ck.ext_qbpm100 && ck.samples - ck.ext_seen > CK_FS / 2u)
        ck.ext_qbpm100 = 0;              /* the clock in stopped */
    pl_clock();
    sq_clock();
    ck_midi();
}
