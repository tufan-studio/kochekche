/* SPDX-License-Identifier: GPL-3.0-only */
/* Kochekche: the demo player. Plays a song of the table (ksong.h) through the voice layer, each lane as its own part
 * (parts 1.. : kvoice.h), on the one clock (clock.c: ck_tick calls pl_clock at every 32-sample step, 0.73 ms), so a
 * note lands within one step of its time; it shares the transport with the sequencer (starting one stops the other)
 * and drives the MIDI clock out while it plays. Part of app.c's unity build.
 *
 * The main loop asks (pl_start, pl_stop, pl_nudge, pl_loop) and reads (pl.tick, pl.hits, ...); the audio side does
 * the rest, so the song's parts, notes and offs are only ever touched there. The first piece of the song player:
 * a later one adds a song list and its own screen on the same clock. */
#include "ksong.h"

#define PL_PART0 1u                      /* lane i plays on part PL_PART0 + i */
#define PL_LANES 5u
#define PL_NOFF 48u                      /* notes held at once (their offs pending) */
#define PL_BPM_MIN 4000                  /* the nudge's range, BPM x 100 */
#define PL_BPM_MAX 30000
#define PL_FS CK_FS

static struct {
    /* the audio side's */
    const ksong_t *s;
    uint32_t rd;                         /* the next event's offset in s->ev */
    uint32_t next;                       /* its tick; valid if has_next */
    uint8_t has_next, playing_r;
    uint64_t pos;                        /* ticks, Q32 (a Q16 step drifts ~3 samples a 12 s loop) */
    uint64_t step;                       /* ticks a clock call, Q32, at step_bpm */
    uint32_t step_bpm;
    uint32_t bpm100;                     /* the song's tempo now (its tempo events) */
    struct { uint32_t tick; uint8_t part, id; } off[PL_NOFF];
    uint32_t noff;
    uint8_t idn[PL_LANES];
    /* the main loop's requests */
    volatile uint8_t req_start, req_stop, loop;
    volatile uint8_t orn_on;             /* ornaments on the LEAD lane (off by default) */
    volatile uint8_t orn_amt;
    uint32_t orn_rng, lead_off_tick;
    volatile int32_t nudge;              /* BPM x 100, added to the song's tempo */
    volatile uint32_t song;
    /* readouts */
    volatile uint8_t playing;
    volatile uint32_t tick, loops, notes_played;
    volatile uint32_t hits[PL_LANES];    /* counts per lane: the screen's activity */
    volatile uint8_t num, den;
    volatile uint32_t bpm_shown;         /* BPM x 100 as it plays (nudge included) */
    /* the timing check (first pass, steady tempo): how late a note lands after its exact sample, in samples */
    uint64_t samples;                    /* since the start */
    volatile int32_t late_min, late_max;
    uint8_t timing_ok;
} pl;

static uint32_t pl_varint(const uint8_t *e, uint32_t *rd)
{
    uint32_t v = 0, b;
    do {
        b = e[(*rd)++];
        v = v << 7 | (b & 0x7Fu);
    } while (b & 0x80u);
    return v;
}

static void pl_read_next(void)           /* the next event's time; its body stays to be read at pl_fire */
{
    if (pl.rd >= pl.s->ev_len) {
        pl.has_next = 0;
        return;
    }
    pl.next += pl_varint(pl.s->ev, &pl.rd);
    pl.has_next = 1;
}

static void pl_rewind(void)
{
    pl.rd = 0;
    pl.next = 0;
    pl.bpm100 = pl.s->bpm100;
    pl.num = pl.s->num;
    pl.den = pl.s->den;
    pl_read_next();
}

static void pl_release_all(void)         /* every held note off, the drums ring on */
{
    uint32_t i;
    for (i = 0; i < pl.noff; i++)
        kv_r_note_off(pl.off[i].part, pl.off[i].id);
    pl.noff = 0;
    for (i = 0; pl.s && i < pl.s->nlanes; i++)
        kv_r_part_off(PL_PART0 + i);
}

static void pl_fire(void)                /* the event at pl.rd (its delta read) */
{
    const ksong_t *s = pl.s;
    const uint8_t *e = s->ev;
    uint32_t b = e[pl.rd++], src = b & 15u;
    if (src == KSONG_CONTROL) {
        uint32_t ty = e[pl.rd++];
        if (ty == 1u) {
            pl.bpm100 = pl_varint(e, &pl.rd);
        } else {
            pl.num = e[pl.rd++];
            pl.den = e[pl.rd++];
        }
        return;
    }
    {
        uint32_t pitch = e[pl.rd++], vel = e[pl.rd++], dur;
        const ksong_src_t *sr = &s->src[src < s->nsrc ? src : 0u];
        uint32_t lane = sr->lane, part = PL_PART0 + lane;
        if (b >> 4 & 1u)
            pl.rd++;                     /* a fine-pitch byte (the makam grid: not played yet) */
        dur = pl_varint(e, &pl.rd);
        if (sr->pad != KSONG_NOPAD) {
            int32_t tune = sr->pitched ? ((int32_t)pitch - (int32_t)kv_pad_info(sr->pad)->note[1]) * KV_SEMI : 0;
            kv_r_pad(part, sr->pad, vel, tune);
        } else {
            uint32_t id, k;
            tn_pitch_t tp;
            if (pl.noff >= PL_NOFF)
                return;                  /* (more held at once than the table: not in a song we made) */
            tp = tn_midi((int32_t)pitch);  /* 12-TET as written; its makam twin for MAKAM mode */
            id = pl.idn[lane]++ & 0x7Fu;
            kv_r_note_on_t(part, id, tp.pitch, tp.dtet, vel);
            if (lane == 0u && pl.orn_on) {   /* the LEAD's ornaments: a grace on the note, the note after it */
                uint32_t ctx = pl.next - pl.lead_off_tick > s->ppq / 2u ? OC_START
                               : dur >= s->ppq ? OC_LONG : dur < s->ppq / 4u ? OC_FAST : OC_NORMAL;
                uint32_t type = or_pick(s->lane[0].inst, kv_part_morph_now(part), pl.orn_amt, ctx, 0, &pl.orn_rng);
                kv_orn_t o;
                if (type != OR_NONE && or_build_midi(type, (int32_t)pitch, &o))
                    kv_r_orn(part, id, &o);
                pl.lead_off_tick = pl.next + dur;
            }
            k = pl.noff++;
            pl.off[k].tick = pl.next + dur;
            pl.off[k].part = (uint8_t)part;
            pl.off[k].id = (uint8_t)id;
        }
        pl.hits[lane]++;
        pl.notes_played++;
#ifdef PLAT_HOST
        if (pl.timing_ok && !pl.loops && !pl.nudge && pl.bpm100 == s->bpm100 && ck.acc == 1.0f) {
            int32_t late = (int32_t)((int64_t)pl.samples -
                                     (int64_t)(((uint64_t)pl.next * 6000u * PL_FS + s->bpm100 * s->ppq / 2u) /
                                               ((uint64_t)s->bpm100 * s->ppq)));
            if (late < pl.late_min)
                pl.late_min = late;
            if (late > pl.late_max)
                pl.late_max = late;
        }
#endif
    }
}

static void pl_begin(void)
{
    uint32_t i;
    const ksong_t *s;
    if (!KSONG_N)
        return;
    s = pl.s = &KSONGS[pl.song % (KSONG_N ? KSONG_N : 1u)];
    for (i = 0; i < s->nlanes && i < PL_LANES; i++) {
        const ksong_lane_t *ln = &s->lane[i];
        kv_r_part(PL_PART0 + i, ln->inst, ln->voices, ln->prio,
                  KVP_RAW_PITCH | (ln->inst == KV_KIT ? KVP_PAD_RETRIG : 0u));
        kv_part_gain(PL_PART0 + i, ln->gain_q12);
    }
    pl.noff = 0;
    pl.pos = 0;
    pl.samples = 0;
    pl.step_bpm = 0;
    pl.loops = 0;
    pl.late_min = 0x7FFFFFFF;
    pl.late_max = -0x7FFFFFFF;
    pl.timing_ok = 1;
    pl_rewind();
    ck_take(CK_DEMO);
    pl.playing_r = 1;
    pl.playing = 1;
}

static void pl_end(void)
{
    pl_release_all();
    pl.playing_r = 0;
    pl.playing = 0;
    pl.pos = 0;
    pl.tick = 0;
    ck_release(CK_DEMO);
}

/* the audio clock: every 32-sample step */
static void pl_clock(void)
{
    uint32_t now, i, bpm;
    if (pl.req_stop) {
        pl.req_stop = 0;
        if (pl.playing_r)
            pl_end();
    }
    if (pl.req_start) {
        pl.req_start = 0;
        if (!pl.playing_r)
            pl_begin();
    }
    if (!pl.playing_r)
        return;
    now = (uint32_t)(pl.pos >> 32);
    for (i = 0; i < pl.noff;)            /* the offs due (before the ons of the same tick: a repeated note) */
        if (pl.off[i].tick <= now) {
            kv_r_note_off(pl.off[i].part, pl.off[i].id);
            pl.off[i] = pl.off[--pl.noff];
        } else {
            i++;
        }
    while (pl.has_next && pl.next <= now) {
        pl_fire();
        pl_read_next();
    }
    bpm = pl.bpm100 + (uint32_t)pl.nudge;
    bpm = ck_tempo(bpm < PL_BPM_MIN ? PL_BPM_MIN : bpm > PL_BPM_MAX ? PL_BPM_MAX : bpm, PL_BPM_MIN, PL_BPM_MAX);
    pl.bpm_shown = bpm;
    if (bpm != pl.step_bpm) {            /* ticks a step: 32 samples x (BPM / 60) x ppq / 44100, Q32 */
        pl.step = ck_step_q32(bpm, pl.s->ppq);
        pl.step_bpm = bpm;
    }
    ck.qbpm100 = bpm;                    /* the MIDI clock's tempo (a song's beat: the quarter) */
    pl.pos += pl.step;
    pl.samples += CK_STEP;
    if ((uint32_t)(pl.pos >> 32) >= pl.s->length) {
        pl_release_all();                /* the loop's end: every note off, then from the top */
        if (pl.loop) {
            pl.pos -= (uint64_t)pl.s->length << 32;
            pl_rewind();
            pl.loops++;
        } else {
            pl_end();
            return;
        }
    }
    pl.tick = (uint32_t)(pl.pos >> 32);
}

/* ---- the main loop's side ---- */
static void pl_init(void)
{
    pl.loop = 1;
    kv_set_clock(ck_tick);
}
static void pl_start(void) { pl.req_start = 1; }
static void pl_stop(void)
{
    pl.req_start = 0;                    /* (a start not taken yet: not after the stop either) */
    pl.req_stop = 1;
    pl.nudge = 0;                        /* the tempo nudge goes with the stop */
}
static const ksong_t *pl_song(void) { return KSONG_N ? &KSONGS[pl.song % (KSONG_N ? KSONG_N : 1u)] : 0; }
static void pl_nudge(int32_t d)
{
    const ksong_t *s = pl_song();
    int32_t base = s ? (int32_t)s->bpm100 : 12000, n = pl.nudge + d;
    if (base + n < PL_BPM_MIN)
        n = PL_BPM_MIN - base;
    if (base + n > PL_BPM_MAX)
        n = PL_BPM_MAX - base;
    pl.nudge = n;
}
static uint32_t pl_bpm(void)             /* BPM x 100, as it plays or would start */
{
    const ksong_t *s = pl_song();
    return pl.playing ? pl.bpm_shown : s ? s->bpm100 + (uint32_t)pl.nudge : 0u;
}
