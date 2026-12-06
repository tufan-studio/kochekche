/* SPDX-License-Identifier: GPL-3.0-only */
/* Kochekche: the app. Part of fm1-base's unity build (device/unity.c, host/plat_host.c), after the platform: gfx.c's
 * canvas and announce.c are in scope. The voice layer (dsp/kvoice.c) is its own -O2 unit.
 *
 * Controls (Phase 1):
 *   keys            play the instrument; on the kit, C .. G are its eight pads (in either octave)
 *   K1 .. K4        BRIGHT, VIBRATO, ATTACK, MORPH (the kit: TUNE, DECAY, SNAP, MORPH); K4 shows the morph overlay
 *   HOME            the instrument browser; HOME again selects the highlighted row and returns
 *   SELECT, PRESET  the next / previous instrument (in the browser: scroll, as K1)
 *   EDIT            "MORE": the morph overlay, kept up until EDIT again
 *   OCT- / OCT+     octave down / up (-3 .. +3); both together: all notes off
 *   SAVE            store the instrument, octave, morph and knobs of every instrument
 *   GLO (held)      the header shows the render's load and the notes rendered (measuring polyphony)
 *   MASTER          volume (the platform's)
 * Phase 2a, the demo (player.c):
 *   at power-on     the splash stays while the demo plays once, every lane at 50 % Halk / 50 % Orkestra; any
 *                   button or knob ends it (the music stops, the Play screen comes)
 *   PLAY            any screen: open the Demo screen and play (playing: stop); on the Demo screen: play / stop
 *   on the Demo screen: EDIT loop on / off; OCT- / OCT+ tempo -/+ 4 BPM (reset at stop); HOME back to Play (the
 *   demo plays on); K4 morphs the whole ensemble (the keyboard's instrument too); K1..K3 BRIGHT, VIBRATO, ATTACK
 *   on every lane, as offsets from each instrument's own (K1 is the drums' SNAP); the keys play as ever.
 * Phase 3, makam tuning (tuning.c):
 *   keys            white keys: the makam's degrees from the karar (C = the karar); black keys: alternates.
 *                   WESTERN (the list's first entry): every key its own note, 12-TET (no karar, no perde mode)
 *   hold a key + K1 perde mode: that note by commas (+-9), kept per makam until reset; the overlay shows it
 *   SEL (printed; SCL in Felucca) the Makam screen, from Play or Demo. There: K1 / SELECT / PRESET the makam;
 *                   K2 the karar by commas, K3 by perdes; held SEL + K2 / K3: the ahenk (commas / semitones);
 *                   K4 the drone's level; EDIT the tuning (MAKAM / 12-TET / FOLLOW); FX the drone on / off;
 *                   ENV its fifth; LFO its instrument; REC resets the makam's perde edits; SEL or HOME back
 * Phase 4, the usul sequencer (seq.c, on the one clock: clock.c) and Davul-Zurna (docs/UI_SPEC.md 9..11):
 *   SEQ (let go)    the Sequencer screen in / out. There: PLAY play / stop; REC live record (GLO + REC quantize);
 *                   EDIT the focus PLAY / STEP / CHAIN; ENV the track; ALGO its instrument; FX the usul picker;
 *                   LFO clear the track (GLO + LFO the pattern); ARP copy (GLO + ARP paste); SAVE the patterns;
 *                   SELECT the pattern (STEP: the step; CHAIN: the slot); PRESET the tempo (CHAIN: the slot's
 *                   pattern); K1 cycles, K2 aksak feel, K3 variation (STEP: length, velocity, glide; CHAIN: K1 loop);
 *                   K4 MORPH on every part
 *   SEQ held + PLAY Davul-Zurna: keys a zurna, the davul the usul; SELECT usul, PRESET tempo, K1 variation, K2 fill,
 *                   K3 feel, K4 morph, FX the mey drone, PLAY the davul, HOME (or SEQ) out
 * Phase 5, ornaments (orn.c) and the Erkin harmony (harm.c) (docs/UI_SPEC.md 12, 13):
 *   FX (Play)       the Ornament screen: K1 the amount, ENV vary / same; ALGO on Play turns the amount too.
 *                   Sequencer: GLO + K1 the track's amount, GLO + K2 vary / same, STEP focus GLO + K3 the override
 *   ARP (Play)      the Harmony screen: K1 the mode, K2 voices, K3 rate, ENV style, LFO instrument;
 *                   GLO + ARP (not on the sequencer) on / off
 * Phase 6, the Rhapsody (rhap.c) and the accelerando (clock.c) (docs/UI_SPEC.md 14, 15):
 *   GLO + SEQ       the Rhapsody screen: PLAY, SELECT / K1 section, FX jump, ENV loop, LFO next, REC records K4
 *                   into a lane (GLO + REC overdub), ARP latch, GLO + LFO the KOCHEKCHE template, SAVE, EDIT the
 *                   Section screen; GLO + PLAY a cadence, then the stop
 *   GLO + OCT+/-    held while anything plays: faster / slower; let go it holds; a stop resets it
 * Phase 7, the reverb (reverb.c) (docs/UI_SPEC.md 16):
 *   ENV (Play)      the Reverb screen: SELECT / PRESET / ALGO the type, K1 mix, K2 size, K3 tone, LFO the sends;
 *                   GLO + LFO the CPU readout
 * SAVE never writes the flash while something plays (an erase silences the sound): it waits for the stop. */
#include <stddef.h>
#include "fastmath.h"
#include "dsp/kvoice.h"
#include "clock.c"
#include "tuning.c"
#include "orn.c"
#include "player.c"
static void hm_step(uint32_t gp, uint32_t gs, uint32_t len, int cyc);
#include "seq.c"
#include "harm.c"
#include "rhap.c"
#include "reverb.c"
static void harm_setup(void);
static uint32_t orns_mark_v;   /* (tests) */

/* ------------------------------------------------------------------------------------- settings --- */
#define SET_MAGIC1 0x4B434B31u           /* "KCK1": Phases 1..4 (48 bytes) */
#define SET_MAGIC2 0x4B434B32u           /* "KCK2": Phases 5..6 (the sends not yet) */
#define SET_MAGIC 0x4B434B33u            /* "KCK3" */
#define SET_SIZE1 48
typedef struct {
    uint32_t magic;
    uint8_t inst;                        /* 0..8 */
    int8_t octave;                       /* -3 .. +3 */
    uint8_t morph[KV_NINST];             /* 0..100 per instrument */
    uint8_t knob[KV_NINST][3];           /* K1..K3 per instrument, 0..100 */
    uint8_t rsv[3];
    /* KCK2: Phase 5 (ornaments, harmony) and Phase 7 (the reverb) */
    uint8_t orn, orn_rsv;                /* the ornament amount 0..100 (the keys) */
    uint8_t harm, harm_voices, harm_style, harm_rate, harm_inst, harm_last;   /* harm_inst 0: AUTO; 1..8 */
    uint8_t rv_type, rv_mix, rv_size, rv_tone;
    uint8_t rv_send[4];                  /* KCK3: the sequencer's and the demo's tracks: LEAD SECTION BASS PERC 0..100 */
} settings_t;
static settings_t set;
#define SET_SIZE2 60                     /* KCK2's record: up to rv_send (57 bytes), padded to 4 */
typedef char set_size_check[(SET_SIZE1 == 48 && offsetof(settings_t, orn) == 45 && offsetof(settings_t, rv_send) == 57 &&
                             sizeof(settings_t) == 64) ? 1 : -1];
static uint8_t set_dirty, set_save_pending;   /* (SAVE while something plays: at its stop) */

static void settings_sends(void)
{
    static const uint8_t SEND[4] = {55, 70, 30, 45};
    uint32_t i;
    for (i = 0; i < 4u; i++)
        set.rv_send[i] = SEND[i];
}

static void settings_defaults2(void)    /* KCK2's: ornaments off, the harmony off (QUARTAL when turned on) */
{
    set.orn = 0;
    set.harm = 0;
    set.harm_last = 2;                   /* (HM_QUARTAL) */
    set.harm_voices = 3;
    set.harm_style = 0;
    set.harm_rate = 0;
    set.harm_inst = 0;
    set.rv_type = 4;                     /* (AUTO) */
    set.rv_mix = 25;
    set.rv_size = 50;
    set.rv_tone = 50;
    settings_sends();
}

static void settings_defaults(void)
{
    uint32_t i, k;
    memset(&set, 0, sizeof set);
    set.magic = SET_MAGIC;
    for (i = 0; i < KV_NINST; i++)
        for (k = 0; k < 3u; k++)
            set.knob[i][k] = i < KV_MELODIC ? kv_info(i)->knob[k] : kv_kit()->knob[k];
    settings_defaults2();
}

static void settings_load(void)
{
    uint32_t i, k, bad = 0;
    int n = plat_store_load(OBJ_SETTINGS, &set, sizeof set);
    if (n == SET_SIZE1 && set.magic == SET_MAGIC1) {   /* an earlier version's: its own kept, the new ones' defaults */
        set.magic = SET_MAGIC;
        settings_defaults2();
    } else if ((n == SET_SIZE2 || n == (int)sizeof set) && set.magic == SET_MAGIC2) {
        set.magic = SET_MAGIC;
        settings_sends();
    } else if (n != (int)sizeof set || set.magic != SET_MAGIC) {
        bad = 1;
    }
    bad |= set.orn > 100u || set.harm > 4u || set.harm_last > 4u || set.harm_voices < 2u || set.harm_voices > 3u ||
           set.harm_style > 1u || set.harm_rate > 2u || set.harm_inst > 8u || set.rv_type > 4u || set.rv_mix > 100u ||
           set.rv_size > 100u || set.rv_tone > 100u || set.rv_send[0] > 100u || set.rv_send[1] > 100u ||
           set.rv_send[2] > 100u || set.rv_send[3] > 100u;
    for (i = 0; !bad && i < KV_NINST; i++) {
        bad |= set.morph[i] > 100u;
        for (k = 0; k < 3u; k++)
            bad |= set.knob[i][k] > 100u;
    }
    if (bad || set.inst >= KV_NINST || set.octave < -3 || set.octave > 3)
        settings_defaults();
}

/* ------------------------------------------------------------------------------------- UI state --- */
enum { SCR_SPLASH, SCR_PLAY, SCR_BROWSE, SCR_MORPH, SCR_DEMO, SCR_MAKAM, SCR_SEQ, SCR_USUL, SCR_DZ, SCR_ORN,
       SCR_HARM, SCR_RHAP, SCR_SECT, SCR_REVERB };
enum {                                   /* the regions of the screen shown (dirty bits) */
    D_HEADER = 1u << 0, D_TITLE = 1u << 1, D_MORPH = 1u << 2, D_FOOTER = 1u << 3,
    D_KNOB0 = 1u << 4,                   /* .. 1u << 7 */
    D_ITEM0 = 1u << 8,                   /* pads 0..7 / rows 0..8: .. 1u << 16 */
    D_OBOX = 1u << 20, D_OPCT = 1u << 21, D_OMETER = 1u << 22, D_OCAP = 1u << 23, D_OHEAD = 1u << 24,
    D_ACT0 = 1u << 25,                   /* the demo's activity blocks 0..3: .. 1u << 28 */
    D_PROG = 1u << 29,
    D_PERDE = 1u << 30,                  /* Play: the perde overlay. The Makam screen: its rows are D_ITEM0..,
                                          * D_TITLE the karar, D_MORPH the scale strip, D_KNOB0 the drone lines */
    D_ALL = 0x7FFFFFFFu
};
static struct {
    uint8_t screen;                      /* what the panel shows */
    uint8_t sel;                         /* the browser's highlighted row */
    uint8_t pinned;                      /* the morph overlay held up by EDIT */
    uint32_t dirty;
    uint32_t t_boot, ovl_until, msg_until;
    uint32_t pad_flash[KV_PADS];         /* until when a pad shows its hit (0: not) */
    uint32_t pad_hits_seen;
    uint32_t keys, btn;
    char hdr_label[24], msg[24];
    char status_shown[40];               /* the header's status as last drawn */
    uint32_t npk, npk_acc, npk_t;        /* GLO: the most FM notes in the last half second */
    uint32_t npk_all;                    /* the most since the start (the host's tests) */
    int8_t key_semis[32];                /* a held key: semitones from the karar's key, as pressed */
    int8_t last_key;                     /* the key pressed last (perde mode edits it), -1 none */
    uint8_t perde_on;                    /* the perde overlay is up */
    uint32_t perde_until;
    uint8_t sel_held, sel_turned;        /* the Makam screen: SEL held (the ahenk), a knob turned meanwhile */
    uint8_t mk_from;                     /* the screen the Makam screen goes back to */
    uint32_t drone_at;                   /* the drone's notes go on then (0: none pending) */
    /* Phase 5: the keys' ornaments and the harmony */
    uint32_t key_t[32], last_on, last_off, orn_rng;
    uint32_t oct_keys;                   /* keys sounding an octave doubling (KANUN's OCTAVE) */
    int8_t kdeg[32];
    uint8_t kblack[32];
    int8_t mel_key;                      /* the key the harmony follows (-1 none) */
    uint32_t orn_seen, orn_flash_t;
    uint8_t orn_flash, harm_inst_set;
    uint32_t harm_seen;
} ui;

/* the demo screen's own controls (not saved) and what it shows */
static struct {
    uint8_t knob[3];                     /* K1..K3: offsets around 50 for every lane */
    uint8_t morph;                       /* K4: the ensemble's, 0..100 (50 at power-on, as the splash plays it) */
    uint32_t hit_seen[PL_LANES], lit_t[PL_LANES], lit_shown[PL_LANES];
    uint32_t prog_shown;                 /* the progress as last drawn: bar << 16 | beat << 12 | px */
    uint8_t playing_shown, loop_shown;
    uint8_t boot;                        /* the splash's demo: 1 asked, 2 playing, 0 none or over */
} demo = {{50, 50, 50}, 50, {0}, {0}, {0}, 0xFFFFFFFFu, 0, 0, 0};

static void splash_end(void);

/* the sequencer's screens (seq.c): what they show and edit (not saved: the patterns are) */
enum { SF_PLAY, SF_STEP, SF_CHAIN };     /* the Sequencer screen's focus (EDIT cycles it) */
static struct {
    uint8_t view_pat, view_cyc, track, focus, rec, usul_sel, chain_slot;
    uint32_t cursor;                     /* step entry: the step (of the pattern, every cycle) */
    int32_t head;                        /* the step playing in the shown cycle (-1: none) */
    uint8_t morph;                       /* K4 on the sequencer's screens: every part (0: Halk) */
    uint8_t seq_held, seq_used;          /* SEQ held; PLAY pressed meanwhile (Davul-Zurna) */
    uint8_t clip_ok, save_pending;
    uint8_t len, vel;                    /* step entry: the next note's length and velocity */
    uint8_t step_keys;                   /* step entry: keys held (the cursor moves when all are let go) */
    uint8_t mk_back;                     /* the Makam screen came from here */
    /* a held key on these screens */
    uint8_t kvoice[32];                  /* its voice + 1 (0: not one of these) */
    int8_t kdeg[32];
    uint8_t kblack[32], kvel[32], kfrac[32], klive[32];
    uint8_t kps[32];
    uint32_t ktot[32];                   /* sq.steps_total at the press */
    uint32_t hdr_seen, owner_seen, info_seen, rows_seen;
} sqe;
static sq_pat_t sq_clip;
static struct {                          /* Davul-Zurna's screen */
    int32_t head;
    uint32_t stroke_seen, flash_t, flash_lv, flash_shown, info_seen;
    uint8_t harm;                        /* its own harmony mode (off at first) */
} dz = {-1, 0, 0, 0, 0, 0, 0};

/* the Rhapsody and Section screens (rhap.c) */
static struct {
    uint8_t sel;                         /* the section chosen (A..H) */
    uint8_t field, top;                  /* the Section screen's row, its first row shown */
    uint8_t make;                        /* LANE MAKE's choice: 0 ramp up, 1 ramp down, 2 sine, 3 clear */
    uint32_t gen_seen;
    uint8_t was_playing;
    uint8_t mk_saved, drone_saved, have_saved;
    int16_t karar_saved;
    uint32_t k4_t;                       /* K4 last turned (ms) */
    uint32_t shown;                      /* the timeline's state shown (a change: redraw) */
    uint8_t dirty_store, save_pending;
} rhe;

#define DRONE_PART 6u
#define HARM_PART 7u
static const char *const MODE_NAME[TN_NMODE] = {"MAKAM", "12-TET", "FOLLOW"};

static const char *const BTN_WORD[NB] = {"FX", "SEL", "ENV", "LFO", "EDIT", "GLO", "HOME", "SAVE", "ARP", "SEQ",
                                         "PLAY", "REC", "OCT-", "OCT+"};

static void st_draw(const char *tail);
static uint8_t rv_page;                  /* the Reverb screen: 0 the room, 1 the sends */
static void rs_value(char *t, uint32_t f);
#include "ui.c"

/* the header's status text and the colour of its key value, worked out once a frame */
static void status_text(char *dim, char *key)
{
    char t[12];
    dim[0] = key[0] = 0;
    if (plat_ms() < ui.msg_until) {
        cat(key, ui.msg);
        return;
    }
    if (ui.btn >> B_GLO & 1u) {          /* the diagnostic: load and the most FM notes rendered (0.5 s) */
        cat(dim, "CPU ");
        num_text(t, (int32_t)plat_cpu_pct(), 0);
        cat(dim, t);
        cat(dim, "%  N ");
        num_text(t, (int32_t)ui.npk, 0);
        cat(key, t);
        return;
    }
    if (ui.screen == SCR_DEMO) {         /* key: the tempo; dim: BPM, the nudge, the meter */
        const ksong_t *s = pl_song();
        if (!s) {
            cat(dim, "NO SONG");
            return;
        }
        num_text(t, (int32_t)(pl_bpm() + 50u) / 100, 0);
        cat(key, t);
        cat(dim, " BPM");
        if (pl.nudge) {
            cat(dim, pl.nudge > 0 ? " +" : " ");
            num_text(t, pl.nudge / 100, 0);
            cat(dim, t);
        }
        cat(dim, "  ");
        num_text(t, pl.playing ? pl.num : s->num, 0);
        cat(dim, t);
        cat(dim, "/");
        num_text(t, pl.playing ? pl.den : s->den, 0);
        cat(dim, t);
        return;
    }
    if (ui.screen == SCR_MAKAM) {        /* the tuning mode */
        cat(key, MODE_NAME[tn.mode % TN_NMODE]);
        return;
    }
    if (set.inst == KV_KIT) {
        cat(dim, "MORPH ");
        num_text(t, set.morph[KV_KIT], 0);
        cat(key, t);
        cat(key, "%");
        return;
    }
    cat(dim, "OCT ");                    /* (MONO / POLY: the browser says it; the makam needs the room) */
    t[0] = set.octave < 0 ? '-' : '+';
    t[1] = (char)('0' + (set.octave < 0 ? -set.octave : set.octave));
    t[2] = 0;
    cat(dim, t);
    cat(dim, "  ");
    cat(key, "V ");
    num_text(t, (int32_t)kv_part_notes(0), 0);
    cat(key, t);
    cat(key, "/");
    num_text(t, (int32_t)kv_capacity(), 0);
    cat(key, t);
}


static void st_draw(const char *tail)    /* the status, right-aligned: dim part, key part, then tail (dim) */
{
    char dim[32], key[24];
    int32_t x;
    status_text(dim, key);
    x = 232 - kw(&VT16, dim) - kw(&VT16, key) - (tail ? kw(&VT16, tail) : 0);
    x = kt(x, 6, &VT16, dim, K_DIM);
    x = kt(x, 6, &VT16, key, K_TEXT);
    if (tail)
        kt(x, 6, &VT16, tail, K_DIM);
}
static void st_play(void) { st_draw(0); }
static void st_makam(void) { st_draw(0); }
static void seq_header(void);
static void st_kit(void) { st_draw(plat_ms() < ui.msg_until || (ui.btn >> B_GLO & 1u) ? 0 : " - KEYS C-G"); }
static void st_demo(void)                /* the tempo first (key colour), then BPM and the meter */
{
    char dim[32], key[24];
    int32_t x;
    if (plat_ms() < ui.msg_until || (ui.btn >> B_GLO & 1u) || !pl_song()) {
        st_draw(0);
        return;
    }
    status_text(dim, key);
    x = 232 - kw(&VT16, key) - kw(&VT16, dim);
    x = kt(x, 6, &VT16, key, K_TEXT);
    kt(x, 6, &VT16, dim, K_DIM);
}

/* -------------------------------------------------------------------------------------- screens --- */
static uint32_t play_screen_of(void) { return SCR_PLAY; }

static void enter(uint32_t screen)
{
    ui.screen = (uint8_t)screen;
    lcd_fill(0, 0, 240, 240, K_GROUND);
    stripe();
    ui.dirty = D_ALL;
}

/* the progress as it plays (stopped: the top): bar, beat and the bar's pixels, packed to see a change */
static uint32_t demo_prog_now(uint32_t *tick, uint32_t *len, uint32_t *bar, uint32_t *beat)
{
    const ksong_t *s = pl_song();
    uint32_t t = pl.playing ? pl.tick : 0u, l = s ? s->length : 1u, ppq = s ? s->ppq : 480u;
    uint32_t num = pl.playing ? pl.num : s ? s->num : 4u, den = pl.playing ? pl.den : s ? s->den : 4u;
    uint32_t beat_t = ppq * 4u / (den ? den : 4u), bar_t = beat_t * (num ? num : 4u);
    *tick = t;
    *len = l;
    *bar = t / bar_t + 1u;
    *beat = t % bar_t / beat_t + 1u;
    return *bar << 16 | *beat << 12 | t * 222u / l | (uint32_t)pl.playing << 31 |
           (uint32_t)pl.loop << 30;
}

static void demo_prog_draw(void)
{
    uint32_t t, l, b, bt;
    demo.prog_shown = demo_prog_now(&t, &l, &b, &bt);
    demo_prog(t, l, b, bt);
}

static void draw_dirty(void)
{
    uint32_t d = ui.dirty, i;
    ui.dirty = 0;
    switch (ui.screen) {
    case SCR_PLAY:
        if (set.inst == KV_KIT) {
            if (d & D_HEADER)
                kit_header();
            for (i = 0; i < KV_PADS; i++)
                if (d & (D_ITEM0 << i))
                    kit_pad(i);
            if (d & D_FOOTER)
                kit_footer();
            break;
        }
        if (d & D_HEADER) {
            char t[16];
            ui.hdr_label[0] = 0;
            cat(ui.hdr_label, TN_MAKAMS[tn.makam].name);
            cat(ui.hdr_label, " - ");
            tn_karar_name(t);
            cat(ui.hdr_label, t);
            {                            /* room for the status: a long karar name is cut */
                uint32_t n = 0;
                while (ui.hdr_label[n])
                    n++;
                play_badges();
                if (kw(&PX8, ui.hdr_label) > 140 - badges_w()) {   /* badges: the makam alone, cut if need be */
                    n = 0;
                    ui.hdr_label[0] = 0;
                    cat(ui.hdr_label, TN_MAKAMS[tn.makam].name);
                    while (ui.hdr_label[n])
                        n++;
                }
                while (n > 3u && kw(&PX8, ui.hdr_label) > 140 - badges_w())
                    ui.hdr_label[--n] = 0;
                hdr_badge = 0;
                hdr_badges[0] = hdr_badges[1] = 0;
            }
            play_header();
        }
        if (d & D_TITLE)
            play_title();
        if (d & D_MORPH)
            morph_bar(68, set.morph[set.inst]);
        if (ui.perde_on) {
            if (d & D_PERDE)
                perde_box();
        } else {
            for (i = 0; i < 4u; i++)
                if (d & (D_KNOB0 << i))
                    knob_cell(i);
        }
        if (d & D_FOOTER)
            play_footer();
        break;
    case SCR_BROWSE:
        if (d & D_HEADER)
            header("INSTRUMENTS", st_browse);
        for (i = 0; i < KV_NINST; i++)
            if (d & (D_ITEM0 << i))
                browse_row(i);
        if (d & D_FOOTER)
            browse_footer();
        break;
    case SCR_DEMO: {
        const ksong_t *s = pl_song();
        if (d & D_HEADER) {
            ui.hdr_label[0] = 0;
            cat(ui.hdr_label, "DEMO");
            if (s) {
                cat(ui.hdr_label, " - ");
                cat(ui.hdr_label, s->name);
            }
            demo_header();
        }
        for (i = 0; i < 4u; i++) {
            if (d & (D_ITEM0 << i))
                demo_row(i);
            if (d & (D_ACT0 << i))
                demo_act(i, demo.lit_shown[i]);
        }
        if (d & D_MORPH)
            morph_bar(DEMO_MORPH_Y, demo.morph);
        if (d & D_PROG)
            demo_prog_draw();
        if (d & D_FOOTER)
            demo_footer();
        break;
    }
    case SCR_MAKAM:
        if (d & D_HEADER)
            header("MAKAM", st_makam);
        for (i = 0; i < TN_NMAKAM; i++)
            if (d & (D_ITEM0 << i))
                makam_row(i);
        if (d & D_TITLE)
            makam_karar();
        if (d & D_MORPH)
            makam_strip();
        if (d & D_KNOB0)
            makam_info();
        if (d & D_FOOTER)
            makam_footer();
        break;
    case SCR_REVERB:
        if (d & D_HEADER)
            header("REVERB - YANKI", st_makam);
        for (i = 0; i < RV_N; i++)
            if (d & (D_ITEM0 << i))
                rv_row(i);
        if (d & D_PROG)
            rv_picture();
        for (i = 0; i < 4u; i++)
            if (d & (D_KNOB0 << i))
                rv_cell(i);
        if (d & D_FOOTER)
            rv_footer();
        break;
    case SCR_RHAP:
        if (d & D_HEADER)
            rh_header();
        if (d & D_PROG)
            rh_timeline();
        if (d & D_ITEM0)
            rh_info();
        if (d & D_FOOTER)
            rh_footer();
        break;
    case SCR_SECT:
        if (d & D_HEADER)
            rs_header();
        for (i = 0; i < 9u; i++)
            if (d & (D_ITEM0 << i))
                rs_row(i);
        if (d & D_FOOTER)
            rs_footer();
        break;
    case SCR_ORN:
        if (d & D_HEADER)
            header("ORNAMENT - SUSLEME", st_makam);
        if (d & D_TITLE)
            play_title();
        if (d & D_KNOB0)
            orn_gauge();
        if (d & (D_ITEM0 | D_ITEM0 << 1 | D_ITEM0 << 2 | D_ACT0))
            orn_sets();
        if (d & D_FOOTER)
            orn_footer();
        break;
    case SCR_HARM:
        if (d & D_HEADER)
            header("ERKIN HARMONY", st_makam);
        for (i = 0; i < HM_NMODE; i++)
            if (d & (D_ITEM0 << i))
                harm_row(i);
        if (d & D_KNOB0)
            harm_info();
        if (d & D_MORPH)
            harm_strip();
        if (d & D_FOOTER)
            harm_footer();
        break;
    case SCR_SEQ:
        if (d & D_HEADER)
            seq_header();
        if (d & D_PROG)
            seq_playhead();
        for (i = 0; i < SQ_NTR; i++)
            if (d & (D_ITEM0 << i))
                seq_row(i);
        if (d & D_TITLE)
            seq_info();
        if (d & D_FOOTER)
            seq_footer();
        break;
    case SCR_USUL:
        if (d & D_HEADER)
            header("USUL", st_play);
        for (i = 0; i < SQ_NUSUL; i++)
            if (d & (D_ITEM0 << i))
                usul_row(i);
        if (d & D_FOOTER)
            usul_footer();
        break;
    case SCR_DZ:
        if (d & D_HEADER) {
            hdr_badge = tn.drone ? "MEY" : 0;
            header("DAVUL-ZURNA", st_seq);
            hdr_badge = 0;
        }
        if (d & D_TITLE)
            dz_names();
        if (d & (D_TITLE | D_ACT0))
            dz_flash(dz.flash_shown);
        if (d & D_MORPH)
            dz_usul();
        if (d & D_KNOB0)
            dz_info();
        if (d & D_FOOTER)
            dz_footer();
        break;
    case SCR_MORPH:
        if (d & D_OHEAD)
            ovl_header();
        if (d & D_OBOX)
            ovl_boxes();
        if (d & D_OPCT)
            ovl_pct();
        if (d & D_OMETER)
            ovl_meter();
        if (d & D_OCAP)
            ovl_caption();
        break;
    }
}

/* ------------------------------------------------------------------------------------ the sound --- */
static void apply_instrument(void)       /* the voice layer follows set.inst and its knobs */
{
    uint32_t k;
    kv_select(set.inst);
    for (k = 0; k < 3u; k++)
        kv_set_knob(k, set.knob[set.inst][k]);
    kv_set_morph(set.morph[set.inst] * 10);
}

static void choose(uint32_t inst)
{
    if (inst == set.inst)
        return;
    set.inst = (uint8_t)inst;
    set_dirty = 1;
    apply_instrument();
}

/* the demo's knobs on its lanes: each instrument's own values moved by the knob's distance from 50; the morph on
 * every lane, and on the keyboard while the Demo screen is up */
static void demo_apply(void)
{
    const ksong_t *s = pl_song();
    uint32_t i, k;
    for (i = 0; s && i < s->nlanes && i < PL_LANES; i++) {
        uint32_t part = PL_PART0 + i, inst = s->lane[i].inst;
        if (inst == KV_KIT) {
            kv_part_knob(part, 0, 50);
            kv_part_knob(part, 1, kv_kit()->knob[1]);
            kv_part_knob(part, 2, (int32_t)kv_kit()->knob[2] + demo.knob[0] - 50);   /* K1: SNAP */
        } else {
            for (k = 0; k < 3u; k++)
                kv_part_knob(part, k, (int32_t)kv_info(inst)->knob[k] + demo.knob[k] - 50);
        }
        kv_part_morph(part, demo.morph * 10);
    }
    if (ui.screen == SCR_DEMO)
        kv_set_morph(demo.morph * 10);
}

static void demo_open(void)
{
    ui.pinned = 0;
    enter(SCR_DEMO);
    demo_apply();
}

static void demo_close(void)             /* back to Play: the keyboard's instrument has its own morph again */
{
    enter(SCR_PLAY);
    kv_set_morph(set.morph[set.inst] * 10);
}

/* ------------------------------------------------------------------------------------ the tuning --- */
/* the parts' tuning modes: the keyboard and the drone as set; the demo stays 12-TET unless MAKAM (its score is
 * equal-tempered: MAKAM puts its notes on the nearest AEU perdes) */
static void tuning_modes(void)
{
    uint32_t p;
    kv_part_tuning(0, tn.mode);
    kv_part_tuning(DRONE_PART, tn.mode);
    for (p = PL_PART0; p < PL_PART0 + PL_LANES; p++)   /* the sequencer's parts: degrees, as the keys */
        kv_part_tuning(p, ck.owner != CK_DEMO && p <= 3u ? tn.mode
                          : tn.mode == TN_MAKAM ? KV_TUNE_MAKAM : KV_TUNE_TET);
    if (ui.screen == SCR_DZ)
        kv_part_tuning(0, TN_MAKAM);     /* Davul-Zurna's zurna: the makam's own */
    kv_part_tuning(HARM_PART, ui.screen == SCR_DZ ? TN_MAKAM : tn.mode);   /* the harmony: as its melody */
}

static void drone_retune(void)
{
    uint32_t i;
    if (!tn.drone)
        return;
    for (i = 0; i < 2u; i++) {
        tn_pitch_t tp = tn_drone((int)i);
        kv_retune(DRONE_PART, i, tp.pitch, tp.dtet);
    }
}

static int32_t drone_morph(void)
{
    if (ui.screen == SCR_DEMO)
        return demo.morph * 10;
    if (ui.screen == SCR_SEQ || ui.screen == SCR_USUL || ui.screen == SCR_DZ)
        return sqe.morph * 10;
    return set.morph[set.inst] * 10;
}

/* the drone (re)started: its part now, its notes a moment later (a part being reassigned fades out first) */
static void drone_apply(void)
{
    uint32_t k;
    if (!tn.drone) {
        kv_part_free(DRONE_PART);
        ui.drone_at = 0;
        return;
    }
    kv_part(DRONE_PART, tn.drone_inst % KV_MELODIC, 2, 1, KVP_RAW_PITCH);   /* priority 1: after the harmony */
    for (k = 0; k < 3u; k++)
        kv_part_knob(DRONE_PART, k, kv_info(tn.drone_inst % KV_MELODIC)->knob[k]);
    kv_part_knob(DRONE_PART, 1, 0);      /* no vibrato: a drone holds still */
    kv_part_gain(DRONE_PART, tn.drone_lvl * 41);
    kv_part_morph(DRONE_PART, drone_morph());
    ui.drone_at = plat_ms() + 20u;
    if (!ui.drone_at)
        ui.drone_at = 1;
}

static void drone_notes(void)
{
    uint32_t i;
    for (i = 0; i < 2u; i++) {
        tn_pitch_t tp = tn_drone((int)i);
        if (i == 0u || tn.drone5)
            kv_part_note_on(DRONE_PART, i, tp.pitch, tp.dtet, 90);
        else
            kv_part_note_off(DRONE_PART, i);
    }
}

/* the held keys follow a change of makam, karar, ahenk or perde (glided, kvoice.c: no click); the drone too */
static void tuning_changed(void)
{
    uint32_t k;
    if (set.inst != KV_KIT)
        for (k = 0; k < NKEYS; k++)
            if (ui.keys >> k & 1u) {
                tn_pitch_t tp = tn_key(ui.key_semis[k]);
                kv_retune(0, k, tp.pitch, tp.dtet);
            }
    drone_retune();
    ck_post(CM_RETUNE, 0, 0, 0, 0);      /* the harmony's held chord too */
    ui.dirty |= D_HEADER | D_TITLE | D_MORPH | D_KNOB0 | (ui.perde_on ? D_PERDE : 0u);
}

static float dc_x, dc_y, gain_now;
static volatile struct { uint32_t rv, all, blocks, frames; } rv_cost;   /* (GLO + LFO on the Reverb screen) */

void app_render(int32_t *lr, uint32_t n, uint32_t master_q12)
{
    static float buf[APP_BLOCK], wet[APP_BLOCK], rl[APP_BLOCK], rr[APP_BLOCK];
    uint32_t pkt, i, t_all = plat_ticks24(), t_rv;
    int port;
    float g = (float)master_q12 / 4096.0f;
    while (plat_midi_in(&pkt, &port)) {  /* MIDI in: notes on the current instrument; the clock (clock.c) */
        uint32_t st = (pkt >> 8) & 0xFFu;
        if (st >= 0xF8u)
            ck_midi_in(st);
        else
            kv_midi(st, (pkt >> 16) & 0x7Fu, pkt >> 24);
    }
    if (rv.type != RV_OFF) {             /* the sends into wet (kvoice.c), the reverb's return in stereo */
        kv_render_fx(buf, wet, n);
    } else {
        kv_render(buf, n);
        for (i = 0; i < n; i++)
            wet[i] = 0.0f;
    }
    for (i = 0; i < n; i++) {
        float x = buf[i];
        dc_y = x - dc_x + 0.9993f * dc_y;          /* DC blocker (~5 Hz): FM feedback can leave an offset */
        dc_x = x;
        rl[i] = rr[i] = dc_y;
    }
    t_rv = plat_ticks24();
    if (!rv_rested() || rv.type != RV_OFF)
        rv_process(wet, rl, rr, n);
    t_rv = plat_ticks24() - t_rv;
    for (i = 0; i < n; i++) {
        float yl, yr;
        gain_now += (g - gain_now) * 0.004f;       /* MASTER, glided: no step at a block's edge */
        yl = rl[i] * gain_now;
        yr = rr[i] * gain_now;
        yl = yl > 1.5f ? 1.0f : yl < -1.5f ? -1.0f : yl - (4.0f / 27.0f) * yl * yl * yl;   /* soft clip */
        yr = yr > 1.5f ? 1.0f : yr < -1.5f ? -1.0f : yr - (4.0f / 27.0f) * yr * yr * yr;
        lr[2 * i] = (int32_t)(yl * 8388000.0f);
        lr[2 * i + 1] = (int32_t)(yr * 8388000.0f);
    }
    rv_cost.rv += t_rv;                  /* the cost (24 MHz ticks), summed for the diagnostic */
    rv_cost.all += plat_ticks24() - t_all;
    rv_cost.blocks++;
    rv_cost.frames += n;
}

void app_overload(void) { kv_overload(); }

void app_panic(void)
{
    kv_all_off();
}

void app_init(void)
{
    settings_load();
    tn_defaults();
    ui.last_key = -1;
    kv_init();
    pl_init();
    sq_init();
    sq_load();
    rh_load();
    sqe.head = -1;
    sqe.len = 1;
    sqe.owner_seen = 0xFFu;
    ui.mel_key = -1;
    ui.orn_rng = 0x2545F491u;
    harm_setup();
    tuning_modes();
    apply_instrument();
    demo_apply();
}

void app_say(const char *a, const char *b)
{
    uint32_t i;
    for (i = 0; i < 23u && a && a[i]; i++)
        ui.msg[i] = a[i];
    ui.msg[i] = 0;
    if (b && b[0] && i < 22u) {
        ui.msg[i++] = ' ';
        ui.msg[i] = 0;
        cat(ui.msg, b);
    }
    ui.msg_until = plat_ms() + 1000u;
    ui.dirty |= D_HEADER;
    if (ann_on())
        ann_say(ui.msg, 0, ANN_NOW);
}

/* ------------------------------------------------------------------------------------------ input --- */
static void demo_knob(uint32_t k, int32_t e)
{
    /* (no pointer chosen between demo.morph and demo.knob[k]: morph sits right after knob[2], so the device's compiler
     * took &knob[3] for it, a write past the array, and dropped the store: K4 did nothing on the device) */
    int32_t step = e > 1 || e < -1 ? e * 2 : e;
    int32_t old = k == 3u ? demo.morph : demo.knob[k % 3u];
    int32_t nv = clamp(old + step, 0, 100);
    if (nv == old)
        return;
    if (k == 3u)
        demo.morph = (uint8_t)nv;
    else
        demo.knob[k % 3u] = (uint8_t)nv;
    demo_apply();
    if (k == 3u) {
        ui.dirty |= D_MORPH;
    } else {                             /* no gauges here: the value in the header */
        char t[12];
        num_text(t, nv, 0);
        app_say(KNOB_NAME[0][k], t);
    }
}

static void knob_turn(uint32_t k, int32_t e)
{
    int32_t step = e > 1 || e < -1 ? e * 2 : e;     /* a fast turn goes further */
    int32_t old = k == 3u ? set.morph[set.inst] : set.knob[set.inst][k % 3u];   /* (as demo_knob: no pointer) */
    int32_t nv = clamp(old + step, 0, 100);
    if (nv == old)
        return;
    if (k == 3u)
        set.morph[set.inst] = (uint8_t)nv;
    else
        set.knob[set.inst][k % 3u] = (uint8_t)nv;
    set_dirty = 1;
    if (k == 3u) {
        kv_set_morph(nv * 10);
        if (ui.screen != SCR_MORPH && ui.screen != SCR_SPLASH)
            enter(SCR_MORPH);
        ui.ovl_until = plat_ms() + 1000u;
        ui.dirty |= D_OBOX | D_OPCT | D_OMETER | D_MORPH | D_KNOB0 << 3 | (set.inst == KV_KIT ? D_HEADER : 0);
    } else {
        kv_set_knob(k, nv);
        ui.dirty |= D_KNOB0 << k;
        if (set.inst == KV_KIT) {                    /* the kit has no gauges: its value in the header */
            char t[12];
            int32_t shown = k == 0u ? (nv - 50) * 12 / 50 : nv;
            num_text(t, shown, 0);
            if (k == 0u && shown > 0) {
                char p[12] = "+";
                cat(p, t);
                app_say(KNOB_NAME[1][k], p);
            } else {
                app_say(KNOB_NAME[1][k], t);
            }
        }
    }
}

/* ---- the Makam screen ---- */
static void makam_open(void)
{
    ui.mk_from = ui.screen == SCR_DEMO || ui.screen == SCR_SEQ || ui.screen == SCR_DZ ? ui.screen : SCR_PLAY;
    ui.pinned = 0;
    enter(SCR_MAKAM);
}

static void makam_close(void)
{
    if (ui.mk_from == SCR_DEMO)
        demo_open();
    else if (ui.mk_from == SCR_SEQ || ui.mk_from == SCR_DZ)
        enter(ui.mk_from);
    else
        enter(SCR_PLAY);
}

static void makam_select(int32_t d)
{
    int32_t m = clamp((int32_t)tn.makam + d, 0, TN_NMAKAM - 1);
    if (m == tn.makam)
        return;
    ui.dirty |= D_ITEM0 << tn.makam | D_ITEM0 << m;
    tn.makam = (uint8_t)m;
    tn.karar = 0;                        /* each makam on its own karar first */
    tuning_changed();
}

static void karar_move(int32_t e, int by_perde)
{
    int32_t k = tn.karar;
    if (tn_western()) {                  /* no karar: the ahenk transposes */
        app_say("KARAR", "MAKAM ONLY");
        return;
    }
    if (by_perde) {                      /* to the next perde up or down */
        int32_t pos = tn_karar_pos(), i, best = pos;
        for (i = 0; i < TN_NPERDE; i++) {
            int32_t q = TN_PERDES[i].pos;
            if (e > 0 ? q > pos && (best == pos || q < best) : q < pos && (best == pos || q > best))
                best = q;
        }
        k += best - pos;
    } else {
        k += e;
    }
    k = clamp(k, -TN_KARAR_MAX, TN_KARAR_MAX);
    if (k == tn.karar)
        return;
    tn.karar = (int16_t)k;
    tuning_changed();
}

static void ahenk_move(int32_t e, int semis)
{
    if (semis)
        tn.ahenk_s = (int8_t)clamp(tn.ahenk_s + e, -TN_AHENK_S_MAX, TN_AHENK_S_MAX);
    else
        tn.ahenk_c = (int16_t)clamp(tn.ahenk_c + e, -TN_AHENK_C_MAX, TN_AHENK_C_MAX);
    tuning_changed();
}

static void makam_knob(uint32_t k, int32_t e)
{
    if (ui.sel_held)
        ui.sel_turned = 1;
    if (k == EN_K1 || k == EN_SELECT || k == EN_PRESET) {
        makam_select(e > 0 ? 1 : -1);
    } else if (k == EN_K2 || k == EN_K3) {
        if (ui.sel_held)
            ahenk_move(e > 0 ? 1 : -1, k == EN_K3);
        else
            karar_move(e > 0 ? (k == EN_K2 && e > 1 ? 2 : 1) : (k == EN_K2 && e < -1 ? -2 : -1), k == EN_K3);
    } else if (k == EN_K4) {
        int32_t v = clamp((int32_t)tn.drone_lvl + (e > 1 || e < -1 ? e * 2 : e), 0, 100);
        char t[12];
        tn.drone_lvl = (uint8_t)v;
        kv_part_gain(DRONE_PART, v * 41);
        num_text(t, v, 0);
        app_say("DRONE", t);
        ui.dirty |= D_KNOB0;
    }
}

static void makam_button(uint32_t b)
{
    switch (b) {
    case B_HOME:
        makam_close();
        break;
    case B_EDIT:
        tn.mode = (uint8_t)((tn.mode + 1u) % TN_NMODE);
        tuning_modes();
        app_say("TUNING", MODE_NAME[tn.mode]);
        break;
    case B_FX:
        tn.drone = !tn.drone;
        drone_apply();
        ui.dirty |= D_KNOB0;
        break;
    case B_ENV:
        tn.drone5 = !tn.drone5;
        if (tn.drone)
            drone_notes();
        ui.dirty |= D_KNOB0;
        break;
    case B_LFO:
        tn.drone_inst = (uint8_t)((tn.drone_inst + 1u) % KV_MELODIC);
        if (tn.drone)
            drone_apply();
        ui.dirty |= D_KNOB0;
        break;
    case B_REC:
        memset(tn.edit[tn.makam], 0, sizeof tn.edit[tn.makam]);
        tuning_changed();
        app_say("PERDE", "RESET");
        break;
    default:
        break;
    }
}

/* ---- perde mode: a held key + K1 ---- */
static void perde_turn(int32_t e)
{
    int32_t deg, v;
    int black;
    int8_t *ed;
    tn_key_degree(ui.key_semis[ui.last_key], &deg, &black);
    ed = tn_edit_of(deg, black);
    v = clamp(*ed + (e > 0 ? 1 : -1), -TN_EDIT_MAX, TN_EDIT_MAX);
    ui.perde_until = plat_ms() + 1500u;
    if (!ui.perde_on) {
        ui.perde_on = 1;
        ui.dirty |= D_PERDE;
    }
    if (v == *ed)
        return;
    *ed = (int8_t)v;
    tuning_changed();
}

static void perde_end(void)
{
    ui.perde_on = 0;
    ui.perde_until = 0;
    ui.dirty |= D_KNOB0 | D_KNOB0 << 1 | D_KNOB0 << 2 | D_KNOB0 << 3;
}

static void browse_move(int32_t d)
{
    int32_t s = clamp((int32_t)ui.sel + d, 0, KV_NINST - 1);
    if (s == ui.sel)
        return;
    ui.dirty |= D_ITEM0 << ui.sel | D_ITEM0 << s;
    ui.sel = (uint8_t)s;
    choose((uint32_t)s);                             /* the keys audition the highlighted instrument */
}

static void instrument_step(int32_t d)
{
    int32_t s = ((int32_t)set.inst + d % KV_NINST + KV_NINST) % KV_NINST;
    choose((uint32_t)s);
    ui.sel = (uint8_t)s;
    enter(SCR_PLAY);
}

/* ---- the sequencer's screens (seq.c; UI_SPEC.md 9..11) ---- */

#define SEQ_ROWS (D_ITEM0 | D_ITEM0 << 1 | D_ITEM0 << 2 | D_ITEM0 << 3)
static const int8_t PAD_OF_KEY[12] = {0, 1, 2, 3, 4, 5, 6, 7, -1, -1, -1, -1};

static sq_pat_t *seq_pat(void) { return &sq_pats[sqe.view_pat]; }
static int seq_screen(void) { return ui.screen == SCR_SEQ || ui.screen == SCR_USUL || ui.screen == SCR_DZ; }

/* the knobs and morph of the sequencer's parts (K4 on its screens: every part, the keys' too) */
static void seq_apply(void)
{
    const sq_pat_t *p = &sq_pats[sq.playing ? sq.pat : sqe.view_pat];
    uint32_t i, k;
    for (i = 0; i < 3u; i++) {
        for (k = 0; k < 3u; k++)
            kv_part_knob(i + 1u, k, kv_info(p->inst[i] % KV_MELODIC)->knob[k]);
        kv_part_morph(i + 1u, sqe.morph * 10);
    }
    for (k = 0; k < 3u; k++)
        kv_part_knob(SQ_PART(TR_PERC), k, kv_kit()->knob[k]);
    kv_part_morph(SQ_PART(TR_PERC), sqe.morph * 10);
    if (ui.screen == SCR_DZ)
        kv_set_morph(sqe.morph * 10);
}

/* the pattern's parts set from here when nothing plays them (the keys audition the tracks) */
static void seq_parts(void)
{
    if (!sq.playing && ck.owner != CK_DEMO) {
        sq_parts_main(seq_pat());
        seq_apply();
    }
}

static void seq_label(char *out, int32_t avail)   /* "USUL - AKSAK 9/8 2+2+2+3", shortened to fit */
{
    const sq_usul_t *u = &SQ_USULS[(ui.screen == SCR_DZ ? &sq_pats[SQ_DZ] : seq_pat())->usul];
    char t[8], g[12];
    uint32_t i;
    g[0] = 0;
    for (i = 0; i < u->ngroups; i++) {
        char d[3] = {'+', (char)('0' + u->groups[i]), 0};
        cat(g, i ? d : d + 1);
    }
    out[0] = 0;
    cat(out, "USUL - ");
    cat(out, u->name);
    cat(out, " ");
    num_text(t, u->num, 0);
    cat(out, t);
    cat(out, "/");
    num_text(t, u->den, 0);
    cat(out, t);
    if (kw(&PX8, out) + kw(&PX8, " ") + kw(&PX8, g) <= avail) {
        cat(out, " ");
        cat(out, g);
    } else if (kw(&PX8, out) > avail) {
        for (i = 0; out[i + 7u]; i++)    /* without "USUL - " */
            out[i] = out[i + 7u];
        out[i] = 0;
    }
}

static void seq_status(char *key, char *dim)   /* the tempo (key colour), then BPM and the pattern */
{
    const sq_pat_t *p = ui.screen == SCR_DZ ? &sq_pats[SQ_DZ] : seq_pat();
    uint32_t bpm = sq.playing && (ui.screen == SCR_DZ ? sq.pat == SQ_DZ : sq.pat == sqe.view_pat)
                       ? (sq.bpm_shown + 50u) / 100u : p->bpm;
    char t[8];
    num_text(key, (int32_t)bpm, 0);
    dim[0] = 0;
    cat(dim, " BPM");
    if (ui.screen != SCR_DZ) {
        cat(dim, "  P");
        num_text(t, sqe.view_pat + 1, 2);
        cat(dim, t);
    }
}

static void st_seq(void)
{
    char key[8], dim[16];
    int32_t x;
    if (plat_ms() < ui.msg_until || ((ui.btn >> B_GLO & 1u) && !ck.acc_dir)) {
        st_draw(0);
        return;
    }
    seq_status(key, dim);
    x = 232 - kw(&VT16, key) - kw(&VT16, dim);
    if (sq.playing && (ck.acc_dir || rh.ramp))   /* the tempo moving: its arrow */
        tempo_arrow(x - 13, 7, (ck.acc_dir ? ck.acc_dir : rh.ramp) > 0 ? 1 : -1, K_ORKESTRA);
    x = kt(x, 6, &VT16, key, K_TEXT);
    kt(x, 6, &VT16, dim, K_DIM);
}

static void seq_header(void)
{
    char key[8], dim[16];
    seq_status(key, dim);
    seq_label(ui.hdr_label, 232 - kw(&VT16, key) - kw(&VT16, dim) - 16);
    header(ui.hdr_label, st_seq);
}

static void seq_open(void)
{
    if (pl.playing || pl.req_start)      /* one transport: the demo gives way */
        pl_stop();
    ui.pinned = 0;
    if (sqe.view_pat >= SQ_NPAT)
        sqe.view_pat = 0;
    enter(SCR_SEQ);
    seq_parts();
}

static void seq_close(void)              /* back to Play (the sequencer plays on) */
{
    sqe.rec = 0;
    enter(SCR_PLAY);
    kv_set_morph(set.morph[set.inst] * 10);
}

static void seq_edited(uint32_t pat)
{
    sq_touch(pat);
    ui.dirty |= SEQ_ROWS | D_TITLE;
}

static uint32_t seq_voice_of(uint32_t tr) { return tr == TR_LEAD ? V_LEAD : tr == TR_BASS ? V_BASS : V_SEC1; }

static void seq_view_pattern(int32_t d)
{
    int32_t n = clamp((int32_t)sqe.view_pat + d, 0, SQ_NPAT - 1);
    if (n == sqe.view_pat)
        return;
    sqe.view_pat = (uint8_t)n;
    sqe.view_cyc = 0;
    sqe.cursor = 0;
    if (!sq.chain_on)
        sq.want_pat = (uint8_t)n;        /* playing: from the cycle's end */
    seq_parts();
    ui.dirty |= D_ALL;
}

/* a key on the Sequencer screen: plays the track; records (live while playing, or at the step) */
static void seq_key(uint32_t k, int down, uint32_t vel)
{
    sq_pat_t *p = seq_pat();
    uint32_t tr = sqe.track, steps = sq_steps_of(p), id = 0x80u | k;
    int live = sqe.rec && sq.playing && sq.pat == sqe.view_pat && sqe.focus == SF_PLAY;
    int32_t note = 53 + (int32_t)k;
    if (tr == TR_PERC) {
        int32_t pad = PAD_OF_KEY[note % 12];
        uint32_t ps, slot = 0;
        if (!down || pad < 0)
            return;
        kv_part_pad(SQ_PART(TR_PERC), (uint32_t)pad, vel);
        if (sqe.focus == SF_STEP) {
            ps = sqe.cursor;
        } else if (live) {
            uint32_t f = sq.cur_frac;
            ps = sq.cur_ps;
            if (sq_g.quant ? f >= 128u : f >= 192u) {
                ps = (ps + 1u) % steps;
                sq.skip[0] = (uint8_t)(ps + 1u);   /* (heard now: not again from the step just ahead) */
            } else if (!sq_g.quant && f >= 64u) {
                slot = 1;                /* unquantized: on the step's half */
            }
        } else {
            return;
        }
        sq_perc_own(p);
        if (slot) {
            p->perc[ps][1] = (uint8_t)(pad + 1);
            if (!p->pvel[ps])
                p->pvel[ps] = (uint8_t)vel;
        } else {
            p->perc[ps][0] = (uint8_t)(pad + 1);
            p->pvel[ps] = (uint8_t)vel;
        }
        if (sqe.focus == SF_STEP) {
            sqe.cursor = (sqe.cursor + 1u) % steps;
            sqe.view_cyc = (uint8_t)(sqe.cursor / SQ_USULS[p->usul].num);
        }
        seq_edited(sqe.view_pat);
        return;
    }
    if (down) {
        int32_t deg, semis = note - 60 + 12 * set.octave;
        int black;
        uint32_t v = seq_voice_of(tr), j;
        tn_pitch_t tp;
        if (tr == TR_SECTION)            /* SECTION: the 2nd key held is its 2nd voice */
            for (j = 0; j < 32u; j++)
                if (sqe.kvoice[j] == V_SEC1 + 1u)
                    v = V_SEC2;
        tn_key_degree(semis, &deg, &black);
        tp = tn_cell(deg, black, 0);
        kv_part_note_on(SQ_PART(tr), id, tp.pitch, tp.dtet, vel);
        sqe.kvoice[k] = (uint8_t)(v + 1u);
        sqe.kdeg[k] = (int8_t)deg;
        sqe.kblack[k] = (uint8_t)black;
        sqe.kvel[k] = (uint8_t)vel;
        sqe.klive[k] = (uint8_t)live;
        if (live) {
            sqe.kps[k] = (uint8_t)sq.cur_ps;
            sqe.kfrac[k] = (uint8_t)sq.cur_frac;
            sqe.ktot[k] = sq.steps_total;
        }
        if (sqe.focus == SF_STEP) {
            sq_put(&p->note[v][sqe.cursor], deg, black, 0, sqe.len, vel, 0, 0);
            sqe.step_keys++;
            seq_edited(sqe.view_pat);
        }
        return;
    }
    if (!sqe.kvoice[k])
        return;
    {
        uint32_t v = sqe.kvoice[k] - 1u;
        kv_part_note_off(SQ_PART(tr), id);
        sqe.kvoice[k] = 0;
        if (sqe.focus == SF_STEP && sqe.step_keys) {
            if (!--sqe.step_keys) {      /* all let go: the next step */
                sqe.cursor = (sqe.cursor + sqe.len) % steps;
                sqe.view_cyc = (uint8_t)(sqe.cursor / SQ_USULS[p->usul].num);
                ui.dirty |= SEQ_ROWS | D_TITLE;
            }
        } else if (sqe.klive[k] && sq.playing) {   /* live: written now, its length as held */
            uint32_t ps = sqe.kps[k], f0 = sqe.kfrac[k], nudge = 0, len;
            int32_t held = (int32_t)((sq.steps_total - sqe.ktot[k]) * 256u + sq.cur_frac) - (int32_t)f0;
            if (sq_g.quant) {
                if (f0 >= 128u) {
                    ps = (ps + 1u) % steps;
                    sq.skip[1u + v] = (uint8_t)(ps + 1u);
                }
            } else {
                nudge = f0 / 2u;
            }
            len = (uint32_t)((held + 128) / 256);
            len = len < 1u ? 1u : len > steps ? steps : len;
            sq_put(&p->note[v][ps], sqe.kdeg[k], sqe.kblack[k], 0, len, sqe.kvel[k], 0, nudge);
            seq_edited(sqe.view_pat);
        }
    }
}

/* step entry's knobs on the note at the cursor: K1 length, K2 velocity, K3 glide (the PERC track: velocity, double) */
static void seq_step_knob(uint32_t k, int32_t e)
{
    sq_pat_t *p = seq_pat();
    uint32_t c = sqe.cursor, steps = sq_steps_of(p), v, n;
    char t[12];
    if (sqe.track == TR_PERC) {
        if (!p->custom || !p->perc[c][0])
            return;
        if (k == 1u) {
            p->pvel[c] = (uint8_t)clamp(p->pvel[c] + e * 4, 1, 127);
            num_text(t, p->pvel[c], 0);
            app_say("VELOCITY", t);
        } else if (k == 2u) {
            p->perc[c][1] = e > 0 ? p->perc[c][0] : 0;
            app_say("DOUBLE", e > 0 ? "ON" : "OFF");
        }
        seq_edited(sqe.view_pat);
        return;
    }
    for (n = 0, v = seq_voice_of(sqe.track); v <= (sqe.track == TR_SECTION ? V_SEC2 : seq_voice_of(sqe.track)); v++) {
        sq_note_t *nt = &p->note[v][c];
        if (!nt->len)
            continue;
        n++;
        if (k == 0u) {
            nt->len = (uint8_t)clamp(nt->len + (e > 0 ? 1 : -1), 1, (int32_t)steps);
            sqe.len = nt->len;
        } else if (k == 1u) {
            nt->velg = (uint8_t)((nt->velg & 128u) | (uint32_t)clamp((nt->velg & 127) + e * 4, 1, 127));
        } else {
            nt->velg = (uint8_t)((nt->velg & 127u) | (e > 0 ? 128u : 0u));
        }
    }
    if (!n && k == 0u) {                 /* no note: the next one's length */
        sqe.len = (uint8_t)clamp(sqe.len + (e > 0 ? 1 : -1), 1, (int32_t)steps);
        num_text(t, sqe.len, 0);
        app_say("LENGTH", t);
    }
    seq_edited(sqe.view_pat);
}

static void seq_knob(uint32_t k, int32_t e)
{
    sq_pat_t *p = seq_pat();
    int32_t d = e > 0 ? 1 : -1, fast = e > 1 || e < -1;
    char t[12];
    if ((ui.btn >> B_GLO & 1u) && k >= EN_K1 && k <= EN_K3) {   /* GLO + K1..K3: the ornaments */
        if (k == EN_K1) {                /* the track's amount */
            uint32_t oi = SQ_ORN_IDX(sqe.track);
            p->orn[oi] = (uint8_t)clamp(p->orn[oi] + (fast ? e * 2 : e), 0, 100);
            num_text(t, p->orn[oi], 0);
            app_say("TRACK ORNAMENT", t);
        } else if (k == EN_K2) {         /* each loop: vary, or the same */
            p->oflags = (uint8_t)((p->oflags & ~1u) | (d > 0 ? 1u : 0u));
            app_say("ORNAMENTS", p->oflags & 1u ? "SAME" : "VARY");
        } else if (sqe.focus == SF_STEP && sqe.track != TR_PERC) {   /* the step's: AUTO NONE FORCE or a type */
            uint32_t c = sqe.cursor, v, n = 0, ov = 0;
            for (v = seq_voice_of(sqe.track); v <= (sqe.track == TR_SECTION ? V_SEC2 : seq_voice_of(sqe.track)); v++) {
                sq_note_t *nt = &p->note[v][c];
                if (!nt->len)
                    continue;
                ov = (uint32_t)clamp((int32_t)SQ_OV(nt) + d, 0, OV_TYPE0 + OV_NTYPE - 1);
                nt->cb = (uint8_t)((nt->cb & 0x3Fu) | (ov & 3u) << 6);
                nt->nudge = (uint8_t)((nt->nudge & 127u) | (ov >> 2 & 1u) << 7);
                n++;
            }
            if (n)
                app_say("STEP ORNAMENT", OV_NAME[ov]);
        }
        seq_edited(sqe.view_pat);
        ui.dirty |= D_TITLE;
        return;
    }
    if (k == EN_K4) {                    /* the morph: every part, live */
        int32_t nv = clamp(sqe.morph + (fast ? e * 2 : e), 0, 100);
        sqe.morph = (uint8_t)nv;
        seq_apply();
        num_text(t, nv, 0);
        app_say("MORPH", t);
        return;
    }
    if (sqe.focus == SF_STEP) {
        if (k == EN_SELECT) {
            uint32_t steps = sq_steps_of(p);
            sqe.cursor = (sqe.cursor + steps + (uint32_t)d) % steps;
            sqe.view_cyc = (uint8_t)(sqe.cursor / SQ_USULS[p->usul].num);
            ui.dirty |= SEQ_ROWS | D_TITLE;
        } else if (k == EN_PRESET) {
            seq_view_pattern(d);
        } else if (k >= EN_K1 && k <= EN_K3) {
            seq_step_knob(k - EN_K1, d);
        } else if (k == EN_ALGO) {
            sqe.track = (uint8_t)((sqe.track + SQ_NTR + (uint32_t)d) % SQ_NTR);
            ui.dirty |= SEQ_ROWS | D_TITLE;
        }
        return;
    }
    if (sqe.focus == SF_CHAIN) {
        if (k == EN_SELECT) {
            sqe.chain_slot = (uint8_t)clamp(sqe.chain_slot + d, 0, SQ_NPAT - 1);
        } else if (k == EN_PRESET) {
            sq_g.chain[sqe.chain_slot] = (uint8_t)clamp(sq_g.chain[sqe.chain_slot] + d, 0, SQ_NPAT);
            sq_dirty |= 1u;
        } else if (k == EN_K1) {
            sq_g.loop = d > 0;
            sq_dirty |= 1u;
        }
        ui.dirty |= D_TITLE;
        return;
    }
    switch (k) {
    case EN_SELECT:
        seq_view_pattern(d);
        break;
    case EN_PRESET:                      /* the tempo (from the cycle's end: the clock reads it there) */
        p->bpm = (uint16_t)clamp(p->bpm + (fast ? e * 2 : d), SQ_BPM_MIN, (int32_t)sq_bpm_max(p));
        sq_touch(sqe.view_pat);
        ui.dirty |= D_HEADER;
        break;
    case EN_ALGO:                        /* the track's instrument (PERC: darbuka / davul) */
        if (sqe.track == TR_PERC) {
            p->drum = d > 0 ? SQ_DAVUL : SQ_DARBUKA;
            p->custom = 0;
        } else {
            p->inst[sqe.track - 1u] = (uint8_t)((p->inst[sqe.track - 1u] + KV_MELODIC + (uint32_t)d) % KV_MELODIC);
        }
        seq_parts();
        seq_edited(sqe.view_pat);
        break;
    case EN_K1:
        p->cycles = (uint8_t)clamp(p->cycles + d, 1, SQ_MAXCYC);
        num_text(t, p->cycles, 0);
        app_say("CYCLES", t);
        if (sqe.view_cyc >= p->cycles)
            sqe.view_cyc = 0;
        seq_edited(sqe.view_pat);
        break;
    case EN_K2:                          /* the aksak feel: the long beat's length */
        p->feel = (uint8_t)clamp(p->feel + (fast ? e * 2 : d), 0, 100);
        num_text(t, p->feel, 0);
        app_say("AKSAK FEEL", t);
        seq_edited(sqe.view_pat);
        ui.dirty |= D_PROG;
        break;
    case EN_K3:
        p->var = (uint8_t)clamp(p->var + d, 0, 2);
        app_say("VARIATION", p->var ? (p->var == 1u ? "1" : "2") : "BASE");
        seq_edited(sqe.view_pat);
        break;
    default:
        break;
    }
}

static void seq_play(void)
{
    if (sq.playing || sq.req_start) {
        sq_stop();
    } else {
        sq.chain_on = sqe.focus == SF_CHAIN && sq_g.chain[0];
        sq.want_pat = sqe.view_pat;
        sq_start();
    }
    ui.dirty |= D_FOOTER | D_HEADER;
}

static void seq_button(uint32_t b)
{
    sq_pat_t *p = seq_pat();
    int glo = ui.btn >> B_GLO & 1u;
    uint32_t v;
    switch (b) {
    case B_HOME:
        seq_close();
        break;
    case B_PLAY:
        seq_play();
        break;
    case B_EDIT:
        sqe.focus = (uint8_t)((sqe.focus + 1u) % 3u);
        if (sqe.focus == SF_STEP) {
            sqe.rec = 0;
            sqe.cursor = sqe.view_cyc * SQ_USULS[p->usul].num;
            if (!sqe.len)
                sqe.len = 1;
        }
        ui.dirty |= SEQ_ROWS | D_TITLE | D_FOOTER;
        break;
    case B_ENV:
        sqe.track = (uint8_t)((sqe.track + 1u) % SQ_NTR);
        ui.dirty |= SEQ_ROWS | D_TITLE;
        break;
    case B_REC:
        if (sqe.focus == SF_STEP) {      /* the step's note deleted */
            if (sqe.track == TR_PERC) {
                sq_perc_own(p);
                p->perc[sqe.cursor][0] = p->perc[sqe.cursor][1] = 0;
            } else {
                for (v = seq_voice_of(sqe.track); v <= (sqe.track == TR_SECTION ? V_SEC2 : seq_voice_of(sqe.track)); v++)
                    p->note[v][sqe.cursor].len = 0;
            }
            seq_edited(sqe.view_pat);
        } else if (sqe.focus == SF_CHAIN) {   /* the slot deleted, the rest moved up */
            for (v = sqe.chain_slot; v + 1u < SQ_NPAT; v++)
                sq_g.chain[v] = sq_g.chain[v + 1u];
            sq_g.chain[SQ_NPAT - 1] = 0;
            sq_dirty |= 1u;
            ui.dirty |= D_TITLE;
        } else if (glo) {
            sq_g.quant = !sq_g.quant;
            sq_dirty |= 1u;
            app_say("QUANTIZE", sq_g.quant ? "ON" : "OFF");
            ui.dirty |= D_TITLE;
        } else {
            sqe.rec = !sqe.rec;
            ui.dirty |= D_TITLE;
        }
        break;
    case B_FX:
        sqe.usul_sel = p->usul;
        enter(SCR_USUL);
        break;
    case B_LFO:
        if (glo) {                       /* the pattern cleared (its usul, tempo, instruments kept) */
            for (v = 0; v < SQ_NV; v++)
                sq_clear_voice(p, v);
            p->custom = 0;
            app_say("PATTERN", "CLEARED");
        } else if (sqe.track == TR_PERC) {   /* strokes cleared; cleared already: the usul's preset again */
            uint32_t s, any = 0;
            for (s = 0; s < SQ_MAXSTEPS; s++)
                any |= p->perc[s][0] | p->perc[s][1];
            if (p->custom && !any) {
                p->custom = 0;
                app_say("PERC", "USUL PRESET");
            } else {
                memset(p->perc, 0, sizeof p->perc);
                p->custom = 1;
                app_say("PERC", "CLEARED");
            }
        } else {
            sq_clear_voice(p, seq_voice_of(sqe.track));
            if (sqe.track == TR_SECTION)
                sq_clear_voice(p, V_SEC2);
            app_say("TRACK", "CLEARED");
        }
        seq_edited(sqe.view_pat);
        break;
    case B_ARP:
        if (glo) {                       /* paste */
            if (sqe.clip_ok) {
                sq_copy(p, &sq_clip);
                seq_parts();
                seq_edited(sqe.view_pat);
                ui.dirty |= D_ALL;
                app_say("PASTED", "");
            }
        } else {
            char t[8] = "P";
            sq_clip = *p;
            sqe.clip_ok = 1;
            num_text(t + 1, sqe.view_pat + 1, 2);
            app_say("COPIED", t);
        }
        break;
    case B_SAVE:
        if (sq.playing || pl.playing) {  /* (an erase silences the sound: at the stop) */
            sqe.save_pending = 1;
            app_say("SAVE", "AT STOP");
        } else {
            sq_dirty |= 1u;
            if (sq_save() == 0)
                app_say("SAVED", "PATTERNS");
            else
                app_say("SAVE", "FAILED");
        }
        break;
    default:
        break;
    }
}

/* ---- the usul picker ---- */
static void usul_button(uint32_t b)
{
    sq_pat_t *p = seq_pat();
    if (b == B_FX) {                     /* chosen: from the cycle's end; the percussion the usul's preset */
        if (p->usul != sqe.usul_sel) {
            p->usul = sqe.usul_sel;
            p->custom = 0;
            p->bpm = SQ_USULS[p->usul].bpm;
            p->drum = SQ_USULS[p->usul].drum;
            sqe.cursor = 0;
            sqe.view_cyc = 0;
            sq_touch(sqe.view_pat);
        }
        enter(SCR_SEQ);
    } else if (b == B_HOME) {
        enter(SCR_SEQ);
    } else if (b == B_PLAY) {
        seq_play();
    }
}

static void usul_knob(uint32_t k, int32_t e)
{
    int32_t n;
    if (k != EN_K1 && k != EN_SELECT && k != EN_PRESET)
        return;
    n = clamp((int32_t)sqe.usul_sel + (e > 0 ? 1 : -1), 0, SQ_NUSUL - 1);
    if (n == sqe.usul_sel)
        return;
    ui.dirty |= D_ITEM0 << sqe.usul_sel | D_ITEM0 << n;
    sqe.usul_sel = (uint8_t)n;
}

/* ---- Davul-Zurna: the keys a zurna (Halk, makam tuning), the davul the usul (pattern 17, its own) ---- */
static void dz_open(void)
{
    uint32_t k;
    if (pl.playing || pl.req_start)
        pl_stop();
    sqe.rec = 0;
    sqe.morph = 0;                       /* Halk */
    kv_select(0);                        /* ZURNA */
    for (k = 0; k < 3u; k++)
        kv_set_knob(k, kv_info(0)->knob[k]);
    kv_set_morph(0);
    kv_part_tuning(0, TN_MAKAM);
    sq_pats[SQ_DZ].drum = SQ_DAVUL;
    sq_pats[SQ_DZ].custom = 0;
    sq.chain_on = 0;
    sq.want_pat = SQ_DZ;
    if (!sq.playing)
        sq_start();
    enter(SCR_DZ);
    seq_apply();
}

static void dz_close(void)
{
    if (sq.pat == SQ_DZ || sq.want_pat == SQ_DZ)
        sq_stop();
    sq.want_pat = sqe.view_pat;
    apply_instrument();
    kv_set_morph(set.morph[set.inst] * 10);
    tuning_modes();
    enter(SCR_PLAY);
}

static void dz_button(uint32_t b)
{
    switch (b) {
    case B_HOME:
        dz_close();
        break;
    case B_PLAY:
        if (sq.playing && sq.pat == SQ_DZ) {
            sq_stop();
        } else {
            sq.chain_on = 0;
            sq.want_pat = SQ_DZ;
            sq_start();
        }
        break;
    case B_FX:                           /* the mey drone on the karar */
        tn.drone_inst = 6;
        tn.drone = !tn.drone;
        drone_apply();
        break;
    default:
        break;
    }
    ui.dirty |= D_KNOB0;
}

static void dz_knob(uint32_t k, int32_t e)
{
    sq_pat_t *p = &sq_pats[SQ_DZ];
    int32_t d = e > 0 ? 1 : -1;
    switch (k) {
    case EN_SELECT:                      /* the usul: from the cycle's end, at its own tempo */
        p->usul = (uint8_t)((p->usul + SQ_NUSUL + (uint32_t)d) % SQ_NUSUL);
        p->bpm = SQ_USULS[p->usul].bpm;
        p->custom = 0;
        ui.dirty |= D_HEADER | D_MORPH;
        break;
    case EN_PRESET:
        p->bpm = (uint16_t)clamp(p->bpm + (e > 1 || e < -1 ? e * 2 : d), SQ_BPM_MIN, (int32_t)sq_bpm_max(p));
        ui.dirty |= D_HEADER;
        break;
    case EN_K1:
        p->var = (uint8_t)clamp(p->var + d, 0, 2);
        break;
    case EN_K2:                          /* a fill on the next cycle */
        sq.fill_req = 1;
        break;
    case EN_K3: {
        char t[8];
        p->feel = (uint8_t)clamp(p->feel + (e > 1 || e < -1 ? e * 2 : d), 0, 100);
        num_text(t, p->feel, 0);
        app_say("AKSAK FEEL", t);
        ui.dirty |= D_MORPH;
        break;
    }
    case EN_K4: {
        char t[8];
        sqe.morph = (uint8_t)clamp(sqe.morph + (e > 1 || e < -1 ? e * 2 : e), 0, 100);
        seq_apply();
        num_text(t, sqe.morph, 0);
        app_say("MORPH", t);
        break;
    }
    default:
        break;
    }
    ui.dirty |= D_KNOB0;
}

/* the main loop's watch on the sequencer: the playhead, the flash, the transport's owner, a deferred save, the
 * MIDI clock's Start / Stop */
static void seq_frame(uint32_t now)
{
    uint32_t h;
    if (ck.owner != sqe.owner_seen) {    /* the parts changed hands: their knobs, morph and tuning */
        sqe.owner_seen = ck.owner;
        tuning_modes();
        if (ck.owner == CK_SEQ)
            seq_apply();
        else if (ck.owner == CK_DEMO)
            demo_apply();
        ui.dirty |= D_FOOTER | D_HEADER | D_KNOB0;
    }
    if (ck.ext_start) {
        ck.ext_start = 0;
        if (!sq.playing) {
            sq.want_pat = ui.screen == SCR_DZ ? SQ_DZ : sqe.view_pat;
            sq.chain_on = 0;
            sq_start();
        }
    }
    if (ck.ext_stop) {
        ck.ext_stop = 0;
        if (sq.playing)
            sq_stop();
    }
    if (set_save_pending && !sq.playing && !pl.playing && !sq.req_start && !pl.req_start) {
        set_save_pending = 0;
        if (plat_store_save(OBJ_SETTINGS, &set, sizeof set) == 0) {
            set_dirty = 0;
            app_say("SAVED", "");
        } else {
            app_say("SAVE", "FAILED");
        }
    }
    if (sqe.save_pending && !sq.playing && !pl.playing) {
        sqe.save_pending = 0;
        sq_dirty |= 1u;
        if (sq_save() == 0)
            app_say("SAVED", "PATTERNS");
        else
            app_say("SAVE", "FAILED");
    }
    if (ui.screen == SCR_SEQ) {
        const sq_pat_t *p = seq_pat();
        uint32_t n = SQ_USULS[p->usul].num;
        int32_t head = -1;
        if (sq.playing && sq.pat == sqe.view_pat) {
            uint32_t ps = sq.cur_ps;
            if (sqe.focus != SF_STEP && ps / n != sqe.view_cyc && ps / n < p->cycles) {
                sqe.view_cyc = (uint8_t)(ps / n);   /* the grid follows the playing cycle */
                ui.dirty |= SEQ_ROWS | D_TITLE;
            }
            if (ps / n == sqe.view_cyc)
                head = (int32_t)(ps % n);
        } else if (sq.playing && sq.chain_on && sqe.focus == SF_PLAY && sq.pat != sqe.view_pat && sq.pat < SQ_NPAT) {
            sqe.view_pat = sq.pat;           /* the chain: the grid shows what plays */
            ui.dirty |= D_ALL;
        }
        if (head != sqe.head) {
            sqe.head = head;
            ui.dirty |= D_PROG;
        }
        h = (sq.playing ? sq.bpm_shown : p->bpm * 100u) << 8 | sqe.view_pat << 1 | sq.playing;
        if (h != sqe.hdr_seen) {
            sqe.hdr_seen = h;
            ui.dirty |= D_HEADER | D_FOOTER;
        }
    } else if (ui.screen == SCR_DZ) {
        const sq_pat_t *p = &sq_pats[SQ_DZ];
        int32_t head = sq.playing && sq.pat == SQ_DZ ? (int32_t)(sq.cur_ps % SQ_USULS[sq.usul_now].num) : -1;
        uint32_t lv;
        if (head != dz.head) {
            dz.head = head;
            ui.dirty |= D_MORPH;
        }
        if (sq.stroke_seq != dz.stroke_seen) {
            dz.stroke_seen = sq.stroke_seq;
            if (sq.playing && sq.pat == SQ_DZ) {
                dz.flash_t = now;
                dz.flash_lv = sq.last_stroke == 2u ? 255u : 150u;
            }
        }
        lv = dz.flash_t && now - dz.flash_t < 120u ? dz.flash_lv - dz.flash_lv * (now - dz.flash_t) / 120u : 0u;
        if (lv / 32u != dz.flash_shown / 32u) {
            dz.flash_shown = lv;
            ui.dirty |= D_ACT0;
        }
        h = (sq.playing ? sq.bpm_shown : p->bpm * 100u) << 8 | p->var << 5 | (sq.fill_req | sq.fill_now) << 4 |
            tn.drone << 3 | (sq.playing && sq.pat == SQ_DZ) << 2;
        if (h != dz.info_seen) {
            dz.info_seen = h;
            ui.dirty |= D_KNOB0 | D_HEADER;
        }
    }
}

/* ---- Phase 5: the keys' ornaments, the harmony (orn.c, harm.c) ---- */
static int32_t screen_morph(void)       /* the K4 of the screen up now, 0..1000 */
{
    if (ui.screen == SCR_DEMO)
        return demo.morph * 10;
    if (ui.screen == SCR_SEQ || ui.screen == SCR_USUL || ui.screen == SCR_DZ)
        return sqe.morph * 10;
    return set.morph[set.inst] * 10;
}

static uint32_t harm_inst(void) { return set.harm_inst ? set.harm_inst - 1u : 4u; }   /* AUTO: KANUN (its
                                                      * Orkestra side is ARP + CHELESTA: K4 crossfades it) */
static void harm_setup(void)             /* the harmony's part: its instrument, priority 0 (gives voices up first) */
{
    uint32_t k, inst = harm_inst();
    kv_part(HARM_PART, inst, 4, 0, KVP_RAW_PITCH);
    for (k = 0; k < 3u; k++)
        kv_part_knob(HARM_PART, k, kv_info(inst)->knob[k]);
    kv_part_knob(HARM_PART, 1, 10);      /* (little vibrato: it accompanies) */
    kv_part_gain(HARM_PART, 2600);
    kv_part_tuning(HARM_PART, tn.mode);
    hm_inst_now = (uint8_t)inst;
    ui.harm_inst_set = set.harm_inst;
}

static void harm_frame(void)             /* the harmony's settings and morph, as the screen up wants them */
{
    const sq_pat_t *p = seq_pat();
    int32_t m = sq.playing && !ui.keys ? sqe.morph * 10 : screen_morph();
    hm.mode = ui.screen == SCR_DZ ? dz.harm : set.harm;
    if (rh.playing && rh_s.sec[rh.cur_sec].harm != RH_KEEP)   /* the rhapsody's section */
        hm.mode = rh_s.sec[rh.cur_sec].harm % HM_NMODE;
    hm.voices = set.harm_voices;
    hm.style = set.harm_style;
    hm.rate = set.harm_rate;
    hm.morph = kv_morph_force >= 0 ? kv_morph_force : m;
    hm.free_usul = p->usul;
    hm.free_feel = p->feel;
    hm.free_bpm = p->bpm;
    kv_part_morph(HARM_PART, m);
    if (ui.harm_inst_set != set.harm_inst)
        harm_setup();
}

static uint32_t keys_inst(void) { return ui.screen == SCR_DZ ? 0u : set.inst; }

/* a key down (a melodic instrument): its ornament (by where it falls in the phrase), the harmony's melody */
static void live_key_on(uint32_t k, int32_t semis, uint32_t now)
{
    int32_t deg;
    int black;
    uint32_t ctx, type;
    tn_key_degree(semis, &deg, &black);
    ui.kdeg[k] = (int8_t)deg;
    ui.kblack[k] = (uint8_t)black;
    ctx = !(ui.keys & ~(1u << k)) && now - ui.last_off >= 400u ? OC_START : now - ui.last_on < 140u ? OC_FAST
                                                                                                    : OC_NORMAL;
    ui.last_on = now;
    ui.key_t[k] = now;
    if (set.orn_rsv && ctx == OC_START)  /* SAME: every phrase from the same seed (its notes give the same) */
        ui.orn_rng = 0x2545F491u;
    type = or_pick(keys_inst(), kv_morph_now(), set.orn, ctx, 0, &ui.orn_rng);
    if (type == OR_OCTAVE) {             /* a second note an octave up */
        tn_pitch_t tp = tn_cell(deg + 7, black, 0);
        kv_note_on_t(0x40u | k, tp.pitch, tp.dtet, 70);
        ui.oct_keys |= 1u << k;
    } else if (type != OR_NONE) {
        kv_orn_t o;
        if (or_build(type, deg, black, 0, 0, &o))
            kv_orn(0, k, &o);
    }
    ui.mel_key = (int8_t)k;
    ck_post(CM_MEL_ON, (uint32_t)black, 0, 0, deg);
}

/* a key up: an end ornament (a fall) on a long note at a phrase's end; the harmony follows the key still held */
static void live_key_off(uint32_t k, uint32_t keys_now, uint32_t now)
{
    uint32_t held = now - ui.key_t[k], type, j;
    if (!keys_now || kv_info(keys_inst())->mode == KMODE_POLY) {
        type = or_pick(keys_inst(), kv_morph_now(), set.orn, !keys_now && held >= 350u ? OC_END_PHRASE : OC_END, 0,
                       &ui.orn_rng);
        if (type != OR_NONE) {
            kv_orn_t o;
            if (or_build(type, ui.kdeg[k], ui.kblack[k], 0, 0, &o))
                kv_orn(0, k, &o);
        }
    }
    if (ui.oct_keys >> k & 1u) {
        kv_note_off(0x40u | k);
        ui.oct_keys &= ~(1u << k);
    }
    if (!keys_now) {
        ui.last_off = now;
        ui.mel_key = -1;
        ck_post(CM_MEL_OFF, 0, 0, 0, 0);
    } else if (ui.mel_key == (int8_t)k) {   /* the melody back to the key held last */
        uint32_t best = 0;
        for (j = 0; j < NKEYS; j++)
            if ((keys_now >> j & 1u) && ui.key_t[j] >= best) {
                best = ui.key_t[j];
                ui.mel_key = (int8_t)j;
            }
        ck_post(CM_MEL_ON, ui.kblack[ui.mel_key], 0, 0, ui.kdeg[ui.mel_key]);
    }
}

/* a kit pad by hand: its ornament (a flam: the grace now, the stroke 15 ms on; a roll: three soft hits after) */
static void live_pad(uint32_t pad, uint32_t vel)
{
    uint32_t type = or_pick(KV_KIT, kv_morph_now(), set.orn, vel >= 100u ? OC_LONG : OC_NORMAL, 0, &ui.orn_rng);
    if (type == OR_FLAM) {
        kv_pad(pad, vel * 2u / 5u);
        ck_post(CM_HIT, 0, pad, vel, (int32_t)(CK_FS * 15u / 1000u));
    } else {
        kv_pad(pad, vel);
        if (type == OR_ROLL) {
            uint32_t k;
            for (k = 1; k <= 3u; k++)
                ck_post(CM_HIT, 0, pad, vel * (5u - k) / 10u, (int32_t)(CK_FS * 45u * k / 1000u));
        }
    }
}

/* K4 on the Ornament and Harmony screens: the keys' morph, no overlay */
static void morph_k4(int32_t e)
{
    int32_t nv = clamp(set.morph[set.inst] + (e > 1 || e < -1 ? e * 2 : e), 0, 100);
    char t[8];
    if (nv == set.morph[set.inst])
        return;
    set.morph[set.inst] = (uint8_t)nv;
    set_dirty = 1;
    kv_set_morph(nv * 10);
    num_text(t, nv, 0);
    app_say("MORPH", t);
    ui.dirty |= D_ITEM0 | D_TITLE;
}

static void harm_mode_set(uint32_t m)    /* (remembers the last mode not OFF: GLO + ARP comes back to it) */
{
    set.harm = (uint8_t)m;
    if (m)
        set.harm_last = (uint8_t)m;
    set_dirty = 1;
}

/* ---- the Ornament screen (FX on Play) ---- */
static void orn_button(uint32_t b)
{
    if (b == B_FX || b == B_HOME) {
        enter(SCR_PLAY);
    } else if (b == B_ENV) {
        set.orn_rsv ^= 1u;               /* the keys: VARY / SAME (a fixed seed on every phrase) */
        set_dirty = 1;
        ui.dirty |= D_ITEM0 << 2;
    }
}

static void orn_knob(uint32_t k, int32_t e)
{
    if (k == EN_K1 || k == EN_SELECT || k == EN_ALGO) {
        int32_t nv = clamp(set.orn + (e > 1 || e < -1 ? e * 2 : e), 0, 100);
        if (nv != set.orn) {
            set.orn = (uint8_t)nv;
            set_dirty = 1;
            ui.dirty |= D_KNOB0 | D_HEADER | D_ITEM0;
        }
    } else if (k == EN_K4) {
        morph_k4(e);
    }
}

/* ---- the Harmony screen (ARP on Play) ---- */
static void harm_button(uint32_t b)
{
    switch (b) {
    case B_ARP:
    case B_HOME:
        enter(SCR_PLAY);
        break;
    case B_ENV:
        set.harm_style = (uint8_t)((set.harm_style + 1u) % HS_N);
        set_dirty = 1;
        break;
    case B_LFO:                          /* the instrument: AUTO, then each */
        set.harm_inst = (uint8_t)((set.harm_inst + 1u) % (KV_MELODIC + 1u));
        set_dirty = 1;
        break;
    default:
        break;
    }
    ui.dirty |= D_KNOB0 | D_HEADER;
}

static void harm_knob(uint32_t k, int32_t e)
{
    int32_t d = e > 0 ? 1 : -1;
    if (k == EN_K1 || k == EN_SELECT || k == EN_PRESET) {
        int32_t m = clamp((int32_t)set.harm + d, 0, HM_NMODE - 1);
        if (m != set.harm) {
            ui.dirty |= D_ITEM0 << set.harm | D_ITEM0 << m | D_HEADER;
            harm_mode_set((uint32_t)m);
        }
    } else if (k == EN_K2) {
        set.harm_voices = d > 0 ? 3 : 2;
        set_dirty = 1;
    } else if (k == EN_K3) {
        set.harm_rate = (uint8_t)clamp((int32_t)set.harm_rate + d, 0, HR_N - 1);
        set_dirty = 1;
    } else if (k == EN_K4) {
        morph_k4(e);
    }
    ui.dirty |= D_KNOB0;
}

/* GLO + ARP: the harmony on / off (Play: its last mode; Davul-Zurna: its own, off at first) */
static void harm_toggle(void)
{
    if (ui.screen == SCR_DZ) {
        dz.harm = dz.harm ? 0 : set.harm_last ? set.harm_last : 2;
        app_say("HARM", HM_NAME[dz.harm]);
    } else {
        harm_mode_set(set.harm ? 0u : set.harm_last ? set.harm_last : 2u);
        app_say("HARM", HM_NAME[set.harm]);
    }
}

/* ---- Phase 6: the rhapsody, the accelerando, the morph lanes (rhap.c; UI_SPEC.md 14..15) ---- */


static int32_t rh_k4_now(void)           /* the K4 of the screen up, 0..100 */
{
    if (ui.screen == SCR_SEQ || ui.screen == SCR_USUL || ui.screen == SCR_DZ || ui.screen == SCR_RHAP ||
        ui.screen == SCR_SECT)
        return sqe.morph;
    return screen_morph() / 10;
}

static void rh_open(void)
{
    rhe.sel = sq.playing && rh.playing ? rh.cur_sec : rhe.sel;
    sq_parts_main(seq_pat());
    seq_apply();
    enter(SCR_RHAP);
}

static void rh_play(int with_rit)
{
    if (sq.playing || sq.req_start) {
        if (with_rit && sq.playing) {    /* GLO + PLAY: this cycle slows, then the cadence */
            if (rh.playing)
                rh.rit_on = 1;
            else
                sq.rit_req = 1;
            app_say("RITARDANDO", "");
        } else {
            sq_stop();
        }
    } else if (rh_any()) {
        rh_want = 1;
        rh.jump = -1;
        sq.chain_on = 0;
        sq_start();
    } else {
        app_say("RHAPSODY", "EMPTY");
    }
    ui.dirty |= D_FOOTER | D_HEADER | D_PROG;
}

/* the main loop's follow-up of the rhapsody: a section's makam (the drone and the held keys glide), its drone, its
 * ornaments and harmony; at the end the makam and the drone as they were */
static void rh_frame(uint32_t now)
{
    if (rh.gen != rhe.gen_seen) {
        rhe.gen_seen = rh.gen;
        if (rh.playing) {
            const rh_sec_t *c = &rh_s.sec[rh.cur_sec];
            if (!rhe.have_saved) {
                rhe.have_saved = 1;
                rhe.mk_saved = tn.makam;
                rhe.karar_saved = tn.karar;
                rhe.drone_saved = tn.drone;
            }
            tuning_changed();            /* (rhap.c wrote the makam at the boundary) */
            if (!!(c->flags & RF_DRONE) != !!tn.drone) {
                tn.drone = (c->flags & RF_DRONE) ? 1u : rhe.drone_saved;
                drone_apply();
            }
            sq.orn_force = c->orn == RH_KEEP ? -1 : (int16_t)c->orn;
            if (ui.screen == SCR_RHAP)
                rhe.sel = rh.cur_sec;
        } else {
            sq.orn_force = -1;
            if (rhe.have_saved) {        /* the rhapsody over: the makam and drone as before it */
                rhe.have_saved = 0;
                tn.makam = rhe.mk_saved;
                tn.karar = rhe.karar_saved;
                tuning_changed();
                if (tn.drone != rhe.drone_saved) {
                    tn.drone = rhe.drone_saved;
                    drone_apply();
                }
            }
        }
        ui.dirty |= D_ALL & ~D_FOOTER;
    }
    /* K4 and the automation: turned, it takes over (LATCH off: given back 1.5 s after it rests) */
    rh.k4 = (uint8_t)rh_k4_now();
    rh.k4_moving = now - rhe.k4_t < 300u;
    if (rh.override && (!sq.playing || (!rh_s.latch && now - rhe.k4_t > 1500u))) {
        rh.override = 0;
        ui.dirty |= D_MORPH | D_HEADER;
    }
    if (rh.rec_lane && !sq.playing)      /* recording ends with the stop */
        rh.rec_lane = 0;
    if (rhe.save_pending && !sq.playing && !sq.req_start) {   /* SAVE asked while it played: now */
        int rc = rh_save();
        rhe.save_pending = 0;
        if (rc == 0)
            rhe.dirty_store = 0;
        app_say(rc == 0 ? "SAVED" : "SAVE", rc == 0 ? "RHAPSODY" : "FAILED");
    }
    /* the accelerando: GLO + OCT+ held faster, GLO + OCT- held slower; let go: it holds */
    ck.acc_exp = rh_s.acc_exp;
    {
        int8_t dir = 0;
        if ((ui.btn >> B_GLO & 1u) && ck.owner != CK_NONE) {
            if (ui.btn >> B_OCTUP & 1u)
                dir = 1;
            else if (ui.btn >> B_OCTDN & 1u)
                dir = -1;
        }
        if (dir != ck.acc_dir)
            ui.dirty |= D_HEADER;
        ck.acc_dir = dir;
    }
    if ((ui.screen == SCR_SEQ || ui.screen == SCR_DZ) && sq.playing && (ck.acc_dir || rh.ramp) &&
        (now / 250u) != ((now - 20u) / 250u))
        ui.dirty |= D_HEADER;            /* the tempo moving: shown as it goes */
    if (ui.screen == SCR_RHAP) {         /* the timeline: the playhead, the section, the tempo */
        uint32_t h = (rh.frac / 8u) * 7u + rh.cur_sec * 131u + rh.playing * 977u + rh.cur_brk * 3u +
                     (uint32_t)rh.loop_sec * 5u + (uint32_t)rh.next_req * 11u + (uint32_t)(rh.jump + 1) * 13u +
                     rh.rec_lane * 17u + rh.override * 19u;
        if (h != rhe.shown) {
            rhe.shown = h;
            ui.dirty |= D_PROG | D_ITEM0;
        }
        if (sq.playing && (now / 250u) != ((now - 20u) / 250u))
            ui.dirty |= D_HEADER;
    }
}

static void rh_k4_turned(uint32_t now)   /* K4 moved: the live value takes the morph over the automation */
{
    rhe.k4_t = now;
    if (rh.auto_m >= 0 && !rh.override) {
        rh.override = 1;
        ui.dirty |= D_HEADER | D_MORPH;
    }
}


/* ---- the Rhapsody screen ---- */
static void rh_button(uint32_t b)
{
    int glo = ui.btn >> B_GLO & 1u;
    switch (b) {
    case B_HOME:
        seq_open();
        break;
    case B_PLAY:
        rh_play(glo);
        break;
    case B_FX:                           /* jump: to the chosen section (playing: at the cycle's end) */
        if (!rh_s.sec[rhe.sel].on) {
            app_say("SECTION", "EMPTY");
        } else if (sq.playing && rh.playing) {
            rh.jump = (int8_t)rhe.sel;
            app_say("JUMP TO", RH_LETTER[rhe.sel]);
        } else {
            rh.jump = (int8_t)rhe.sel;
            rh_want = 1;
            sq.chain_on = 0;
            sq_start();
        }
        break;
    case B_ENV:
        rh.loop_sec = !rh.loop_sec;
        app_say("LOOP SECTION", rh.loop_sec ? "ON" : "OFF");
        break;
    case B_LFO:
        if (glo) {                       /* the KOCHEKCHE template (the stop first) */
            if (sq.playing) {
                app_say("STOP", "FIRST");
            } else {
                rh_template();
                rhe.dirty_store = 1;
                app_say("TEMPLATE", "KOCHEKCHE");
                ui.dirty |= D_ALL;
            }
        } else if (rh.playing) {
            rh.next_req = 1;
            app_say("NEXT", "AT CYCLE END");
        }
        break;
    case B_EDIT:
        rhe.field = 0;
        rhe.top = 0;
        enter(SCR_SECT);
        break;
    case B_REC:                          /* the section's lane (none: lane 1, given to it): REC / GLO DUB / stop */
        if (rh.rec_lane) {
            rh.rec_lane = 0;
            rhe.dirty_store = 1;
            app_say("LANE", "RECORDED");
        } else {
            rh_sec_t *c = &rh_s.sec[rhe.sel];
            if (!c->lane) {
                c->lane = 1;
                rhe.dirty_store = 1;
            }
            rh.rec_mode = glo ? LS_DUB : LS_REC;
            rh.rec_lane = c->lane;
            app_say(glo ? "OVERDUB" : "RECORD", "LANE K4");
            if (!sq.playing)
                rh_play(0);
        }
        break;
    case B_ARP:
        rh_s.latch = !rh_s.latch;
        rhe.dirty_store = 1;
        app_say("LATCH", rh_s.latch ? "ON" : "OFF");
        break;
    case B_SAVE:
        if (sq.playing) {
            rhe.save_pending = 1;        /* (an erase silences the sound: at the stop) */
            app_say("SAVE", "AT STOP");
        } else {
            int rc = rh_save();
            app_say(rc == 0 ? "SAVED" : "SAVE", rc == 0 ? "RHAPSODY" : "FAILED");
            rhe.dirty_store = 0;
        }
        break;
    default:
        break;
    }
    ui.dirty |= D_PROG | D_ITEM0 | D_FOOTER;
}

static void rh_knob(uint32_t k, int32_t e)
{
    int32_t d = e > 0 ? 1 : -1;
    if (k == EN_SELECT || k == EN_K1) {
        rhe.sel = (uint8_t)clamp(rhe.sel + d, 0, RH_NSEC - 1);
        ui.dirty |= D_PROG | D_ITEM0;
    } else if (k == EN_K4) {
        seq_knob(k, e);
    }
}



static void rs_value(char *t, uint32_t f)
{
    const rh_sec_t *c = &rh_s.sec[rhe.sel];
    const rh_lane_t *l = &rh_s.lane[(c->lane ? c->lane : 1u) - 1u];
    t[0] = 0;
    switch (f) {
    case RS_ON: cat(t, c->on ? "PLAYS" : "OFF"); break;
    case RS_SRC1: case RS_SRC2: case RS_SRC3: case RS_SRC4: rs_src_text(t, c->src[f - RS_SRC1]); break;
    case RS_REPS: num_text(t, c->reps, 0); cat(t, c->reps > 1u ? " TIMES" : " TIME"); break;
    case RS_BPM0: num_text(t, c->bpm0, 0); break;
    case RS_BPM1: num_text(t, c->bpm1, 0); break;
    case RS_CURVE: cat(t, c->flags & RF_EXP ? "EXPONENTIAL" : "LINEAR"); break;
    case RS_M0: num_text(t, c->m0, 0); break;
    case RS_M1: num_text(t, c->m1, 0); break;
    case RS_LANE: if (c->lane) { cat(t, "LANE "); num_text(t + 5, c->lane, 0); } else cat(t, "NONE"); break;
    case RS_LLEN: cat(t, LL_NAME[l->len % LL_N]); break;
    case RS_LCYC: num_text(t, l->ncyc, 0); break;
    case RS_LMAKE: cat(t, RS_MAKE[rhe.make % 4u]); cat(t, " (FX)"); break;
    case RS_MAKAM: cat(t, c->makam == RH_KEEP ? "AS IT IS" : TN_MAKAMS[c->makam % TN_NMAKAM].name); break;
    case RS_KARAR:
        if (c->karar == RH_KARAR_KEEP) {
            cat(t, "AS IT IS");
        } else {
            char n[8];
            num_text(n, c->karar < 0 ? -c->karar : c->karar, 0);
            cat(t, c->karar < 0 ? "-" : c->karar ? "+" : "");
            cat(t, n);
            cat(t, " KOMA");
        }
        break;
    case RS_ORN: if (c->orn == RH_KEEP) cat(t, "PATTERN'S"); else num_text(t, c->orn, 0); break;
    case RS_HARM: cat(t, c->harm == RH_KEEP ? "AS SET" : HM_NAME[c->harm % HM_NMODE]); break;
    case RS_DRONE: cat(t, c->flags & RF_DRONE ? "ON" : "AS SET"); break;
    case RS_REVERB:
        if (!c->rvs) {
            cat(t, "AS SET");
        } else {
            num_text(t, c->rvs - 1, 0);
            cat(t, "% SENDS");
        }
        break;
    case RS_TRANS: cat(t, RT_NAME[c->trans % RT_N]); break;
    case RS_SEQLANE: if (rh_s.seq_lane) { cat(t, "LANE "); num_text(t + 5, rh_s.seq_lane, 0); } else cat(t, "NONE"); break;
    case RS_ACC: cat(t, rh_s.acc_exp ? "EXPONENTIAL" : "LINEAR"); break;
    case RS_CAD: cat(t, rh_s.cadence ? "RIT + CADENCE" : "OFF"); break;
    case RS_LATCH: cat(t, rh_s.latch ? "ON" : "OFF"); break;
    default: break;
    }
}

static uint32_t rs_src_step(uint32_t src, int32_t d)   /* --, P01..P16, then the usuls' presets */
{
    int32_t i = !src ? 0 : (src & RH_SRC_USUL) ? (int32_t)(src & 0x7Fu) + 17 : (int32_t)src;
    i = clamp(i + d, 0, 16 + SQ_NUSUL);
    return !i ? 0u : i <= 16 ? (uint32_t)i : RH_SRC_USUL | (uint32_t)(i - 17);
}

static void rs_change(int32_t e)
{
    rh_sec_t *c = &rh_s.sec[rhe.sel];
    rh_lane_t *l = &rh_s.lane[(c->lane ? c->lane : 1u) - 1u];
    int32_t d = e > 0 ? 1 : -1, fast = e > 1 || e < -1 ? e * 2 : e;
    switch (rhe.field) {
    case RS_ON:
        c->on = d > 0;
        if (c->on && !c->src[0])
            c->src[0] = RH_SRC_USUL;     /* (an empty section: AKSAK's preset to start) */
        break;
    case RS_SRC1: case RS_SRC2: case RS_SRC3: case RS_SRC4:
        c->src[rhe.field - RS_SRC1] = (uint8_t)rs_src_step(c->src[rhe.field - RS_SRC1], d);
        if (rhe.field == RS_SRC1 && !c->src[0])
            c->src[0] = 1;               /* (the first is never the end) */
        break;
    case RS_REPS: c->reps = (uint8_t)clamp(c->reps + d, 1, 16); break;
    case RS_BPM0: c->bpm0 = (uint16_t)clamp(c->bpm0 + fast, SQ_BPM_MIN, SQ_BPM_MAX); break;
    case RS_BPM1: c->bpm1 = (uint16_t)clamp(c->bpm1 + fast, SQ_BPM_MIN, SQ_BPM_MAX); break;
    case RS_CURVE: c->flags = (uint8_t)(d > 0 ? c->flags | RF_EXP : c->flags & ~RF_EXP); break;
    case RS_M0: c->m0 = (uint8_t)clamp(c->m0 + fast, 0, 100); break;
    case RS_M1: c->m1 = (uint8_t)clamp(c->m1 + fast, 0, 100); break;
    case RS_LANE: c->lane = (uint8_t)clamp(c->lane + d, 0, RH_NLANE); break;
    case RS_LLEN: l->len = (uint8_t)clamp(l->len + d, 0, LL_N - 1); break;
    case RS_LCYC: l->ncyc = (uint8_t)clamp(l->ncyc + d, 1, RH_LMAXC); break;
    case RS_LMAKE: rhe.make = (uint8_t)clamp(rhe.make + d, 0, 3); break;
    case RS_MAKAM: c->makam = (uint8_t)(c->makam == RH_KEEP ? (d > 0 ? 0 : RH_KEEP)
                                        : c->makam + d < 0 ? RH_KEEP : clamp(c->makam + d, 0, TN_NMAKAM - 1)); break;
    case RS_KARAR: c->karar = (int8_t)(c->karar == RH_KARAR_KEEP ? (d > 0 ? 0 : RH_KARAR_KEEP)
                                       : c->karar + d < -TN_KARAR_MAX ? RH_KARAR_KEEP
                                                                      : clamp(c->karar + d, -TN_KARAR_MAX, TN_KARAR_MAX)); break;
    case RS_ORN: c->orn = (uint8_t)(c->orn == RH_KEEP ? (d > 0 ? 0 : RH_KEEP)
                                    : c->orn + fast < 0 ? RH_KEEP : clamp(c->orn + fast, 0, 100)); break;
    case RS_HARM: c->harm = (uint8_t)(c->harm == RH_KEEP ? (d > 0 ? 0 : RH_KEEP)
                                      : (int32_t)c->harm + d < 0 ? RH_KEEP : clamp(c->harm + d, 0, HM_NMODE - 1)); break;
    case RS_DRONE: c->flags = (uint8_t)(d > 0 ? c->flags | RF_DRONE : c->flags & ~RF_DRONE); break;
    case RS_REVERB: c->rvs = (uint8_t)clamp(c->rvs + fast, 0, 101); break;
    case RS_TRANS: c->trans = (uint8_t)clamp(c->trans + d, 0, RT_N - 1); break;
    case RS_SEQLANE: rh_s.seq_lane = (uint8_t)clamp(rh_s.seq_lane + d, 0, RH_NLANE); break;
    case RS_ACC: rh_s.acc_exp = d > 0; break;
    case RS_CAD: rh_s.cadence = d > 0; break;
    case RS_LATCH: rh_s.latch = d > 0; break;
    default: break;
    }
    rhe.dirty_store = 1;
}

static void rs_button(uint32_t b)
{
    if (b == B_EDIT || b == B_HOME) {
        enter(SCR_RHAP);
    } else if (b == B_FX && rhe.field == RS_LMAKE) {   /* the lane made (or cleared) */
        rh_sec_t *c = &rh_s.sec[rhe.sel];
        uint32_t ln = (c->lane ? c->lane : 1u) - 1u;
        if (!c->lane)
            c->lane = 1;
        if (rhe.make == 3u)
            rh_lane_clear(ln);
        else
            rh_lane_shape(ln, rhe.make, sq_pats[(c->src[0] & RH_SRC_USUL) ? SQ_RH : (c->src[0] - 1u) % SQ_NPAT].cycles);
        rhe.dirty_store = 1;
        app_say("LANE", RS_MAKE[rhe.make % 4u]);
        ui.dirty |= D_ALL & ~D_FOOTER;
    } else if (b == B_PLAY) {
        rh_play(ui.btn >> B_GLO & 1u);
    } else if (b == B_SAVE) {
        rh_button(B_SAVE);
    }
}

static void rs_knob(uint32_t k, int32_t e)
{
    int32_t d = e > 0 ? 1 : -1;
    if (k == EN_SELECT) {
        uint32_t old = rhe.field;
        rhe.field = (uint8_t)clamp(rhe.field + d, 0, RS_N - 1);
        if (rhe.field < rhe.top)
            rhe.top = rhe.field;
        if (rhe.field >= rhe.top + 9u)
            rhe.top = (uint8_t)(rhe.field - 8u);
        (void)old;
        ui.dirty |= D_ALL & ~(D_FOOTER | D_HEADER);
    } else if (k == EN_K1 || k == EN_PRESET) {
        rs_change(e);
        ui.dirty |= D_ALL & ~(D_FOOTER | D_HEADER);
    } else if (k == EN_ALGO) {
        rhe.sel = (uint8_t)clamp(rhe.sel + d, 0, RH_NSEC - 1);
        ui.dirty |= D_ALL & ~D_FOOTER;
    } else if (k == EN_K4) {
        seq_knob(k, e);
    }
}


/* ---- Phase 7: the reverb (reverb.c; UI_SPEC.md 16) ---- */

/* the reverb's settings and every part's send, as now (the rhapsody's section scales the tracks') */
static void rv_frame(void)
{
    uint32_t k, sc = 100;
    rv.type = set.rv_type;
    rv.mix = set.rv_mix;
    rv.size = set.rv_size;
    rv.tone = set.rv_tone;
    rv.morph = kv_morph_force >= 0 ? kv_morph_force
               : sq.playing && !ui.keys ? sqe.morph * 10
                                        : screen_morph();
    if (rh.playing && rh_s.sec[rh.cur_sec].rvs)
        sc = rh_s.sec[rh.cur_sec].rvs - 1u;
    kv_part_send(0, 4096);               /* the keys: all of them */
    for (k = 0; k < 4u; k++)             /* LEAD SECTION BASS PERC: the sequencer's tracks, the demo's lanes */
        kv_part_send(k + 1u, (int32_t)(set.rv_send[k] * sc * 4096u / 10000u));
    kv_part_send(5, 2800);
    kv_part_send(DRONE_PART, 2600);
    kv_part_send(HARM_PART, 3300);
}

static void rv_cpu_say(void)             /* the reverb's share of the CPU, and the whole render's, since the last */
{
    char a[24], t[8];
    float avail = (float)rv_cost.frames * (24.0e6f / 44100.0f);
    uint32_t p_rv = avail > 0.0f ? (uint32_t)((float)rv_cost.rv * 1000.0f / avail) : 0u;
    uint32_t p_all = avail > 0.0f ? (uint32_t)((float)rv_cost.all * 1000.0f / avail) : 0u;
    a[0] = 0;
    num_text(t, (int32_t)(p_rv / 10u), 0);
    cat(a, t);
    cat(a, ".");
    num_text(t, (int32_t)(p_rv % 10u), 0);
    cat(a, t);
    cat(a, "% ALL ");
    num_text(t, (int32_t)(p_all / 10u), 0);
    cat(a, t);
    cat(a, "%");
    app_say("RV CPU", a);
    rv_cost.rv = rv_cost.all = rv_cost.blocks = rv_cost.frames = 0;
}

static void rv_button(uint32_t b)
{
    if (b == B_ENV || b == B_HOME) {
        enter(SCR_PLAY);
    } else if (b == B_LFO && (ui.btn >> B_GLO & 1u)) {
        rv_cpu_say();
    } else if (b == B_LFO) {
        rv_page ^= 1u;
        ui.dirty |= D_ALL;
    }
}

static void rv_knob(uint32_t k, int32_t e)
{
    int32_t d = e > 0 ? 1 : -1, f = e > 1 || e < -1 ? e * 2 : e;
    uint8_t *v = 0;
    if (k == EN_SELECT || k == EN_PRESET || k == EN_ALGO) {
        int32_t t = clamp((int32_t)set.rv_type + d, 0, RV_N - 1);
        if (t != set.rv_type) {
            ui.dirty |= D_ITEM0 << set.rv_type | D_ITEM0 << t | D_PROG | D_HEADER | D_KNOB0 << 1 | D_FOOTER;
            set.rv_type = (uint8_t)t;
        }
    } else if (rv_page && k >= EN_K1 && k <= EN_K4) {
        v = &set.rv_send[k - EN_K1];
    } else if (k == EN_K1) {
        v = &set.rv_mix;
    } else if (k == EN_K2) {
        v = &set.rv_size;
    } else if (k == EN_K3) {
        v = &set.rv_tone;
    } else if (k == EN_K4) {
        morph_k4(e);
        ui.dirty |= D_PROG;
    }
    if (v) {
        *v = (uint8_t)clamp(*v + f, 0, 100);
        ui.dirty |= D_KNOB0 << (k - EN_K1) | D_PROG;
    }
    set_dirty = 1;
}

static void button(uint32_t b)
{
    if (b == B_SEQ) {                    /* acts when let go (held + PLAY: Davul-Zurna; GLO + SEQ: the Rhapsody) */
        sqe.seq_held = 1;
        sqe.seq_used = 0;
        if (ui.btn >> B_GLO & 1u) {
            sqe.seq_used = 1;
            if (ui.screen == SCR_RHAP || ui.screen == SCR_SECT)
                seq_open();
            else
                rh_open();
        }
        return;
    }
    if (b == B_PLAY && sqe.seq_held) {   /* SEQ + PLAY: Davul-Zurna on / off */
        sqe.seq_used = 1;
        if (ui.screen == SCR_DZ)
            dz_close();
        else
            dz_open();
        return;
    }
    if ((b == B_OCTUP || b == B_OCTDN) && (ui.btn >> B_GLO & 1u) && ck.owner != CK_NONE)
        return;                          /* GLO + OCT held: the accelerando (rh_frame) */
    if (ui.screen == SCR_RHAP && b != B_GLO && b != B_SEL) {
        rh_button(b);
        return;
    }
    if (ui.screen == SCR_SECT && b != B_GLO && b != B_SEL) {
        rs_button(b);
        return;
    }
    if (b == B_ARP && (ui.btn >> B_GLO & 1u) && ui.screen != SCR_SEQ && ui.screen != SCR_USUL) {
        harm_toggle();                   /* GLO + ARP: the harmony on / off */
        ui.dirty |= D_HEADER | D_KNOB0 | D_ITEM0 | D_ITEM0 << 1 | D_ITEM0 << 2 | D_ITEM0 << 3 | D_ITEM0 << 4;
        return;
    }
    if (ui.screen == SCR_REVERB && b != B_OCTDN && b != B_OCTUP && b != B_GLO && b != B_SAVE && b != B_PLAY) {
        rv_button(b);
        return;
    }
    if (ui.screen == SCR_ORN && b != B_OCTDN && b != B_OCTUP && b != B_GLO && b != B_SAVE && b != B_PLAY) {
        orn_button(b);
        return;
    }
    if (ui.screen == SCR_HARM && b != B_OCTDN && b != B_OCTUP && b != B_GLO && b != B_SAVE && b != B_PLAY) {
        harm_button(b);
        return;
    }
    if (ui.screen == SCR_SEQ && b != B_OCTDN && b != B_OCTUP && b != B_SEL && b != B_GLO) {
        seq_button(b);
        return;
    }
    if (ui.screen == SCR_USUL) {
        usul_button(b);
        return;
    }
    if (ui.screen == SCR_DZ && b != B_OCTDN && b != B_OCTUP && b != B_SEL && b != B_GLO && b != B_SAVE) {
        dz_button(b);
        return;
    }
    if (ui.screen == SCR_DEMO && b != B_PLAY && b != B_SAVE &&
        !((b == B_OCTDN || b == B_OCTUP) && (ui.btn & (1u << B_OCTDN)) && (ui.btn & (1u << B_OCTUP)))) {
        switch (b) {                     /* the Demo screen's own */
        case B_HOME:
            demo_close();
            break;
        case B_EDIT:
            pl.loop = !pl.loop;
            break;
        case B_OCTDN:
        case B_OCTUP:
            pl_nudge(b == B_OCTUP ? 400 : -400);
            ui.dirty |= D_HEADER;
            break;
        case B_SEL:
            makam_open();
            break;
        default:
            break;
        }
        return;
    }
    if (ui.screen == SCR_MAKAM && b != B_PLAY && b != B_SAVE && b != B_OCTDN && b != B_OCTUP && b != B_GLO) {
        if (b == B_SEL) {                /* SEL: back when let go without a knob turned (held: the ahenk) */
            ui.sel_held = 1;
            ui.sel_turned = 0;
        } else {
            makam_button(b);
        }
        return;
    }
    switch (b) {
    case B_FX:                           /* Play: the Ornament screen */
        if (ui.screen == SCR_PLAY || ui.screen == SCR_MORPH)
            enter(SCR_ORN);
        break;
    case B_ARP:                          /* Play: the Harmony screen */
        if (ui.screen == SCR_PLAY || ui.screen == SCR_MORPH)
            enter(SCR_HARM);
        break;
    case B_ENV:                          /* Play: the Reverb screen */
        if (ui.screen == SCR_PLAY || ui.screen == SCR_MORPH)
            enter(SCR_REVERB);
        break;
    case B_SEL:
        makam_open();
        break;
    case B_PLAY:
        if (sq.playing && ui.screen != SCR_DEMO) {   /* the sequencer playing: PLAY stops it */
            sq_stop();
        } else if (ui.screen == SCR_DEMO) {
            if (pl.playing || pl.req_start)
                pl_stop();
            else if (KSONG_N)
                pl_start();
        } else if (pl.playing) {
            pl_stop();
        } else {
            demo_open();
            if (KSONG_N)
                pl_start();
        }
        ui.dirty |= D_HEADER;
        break;
    case B_HOME:
        if (ui.screen == SCR_BROWSE) {
            enter(SCR_PLAY);
        } else {
            ui.sel = set.inst;
            ui.pinned = 0;
            enter(SCR_BROWSE);
        }
        break;
    case B_EDIT:
        if (ui.screen == SCR_MORPH) {
            ui.pinned = 0;
            enter(SCR_PLAY);
        } else if (ui.screen == SCR_PLAY) {
            ui.pinned = 1;
            enter(SCR_MORPH);
        }
        break;
    case B_OCTDN:
    case B_OCTUP:
        if ((ui.btn & (1u << B_OCTDN)) && (ui.btn & (1u << B_OCTUP))) {
            kv_all_off();
            app_say("ALL NOTES", "OFF");
            break;
        }
        if (set.inst == KV_KIT)
            break;
        set.octave = (int8_t)clamp(set.octave + (b == B_OCTUP ? 1 : -1), -3, 3);
        set_dirty = 1;
        ui.dirty |= D_HEADER;
        break;
    case B_SAVE:                         /* (an erase silences the sound for a moment: never while it plays) */
        if (sq.playing || pl.playing) {
            set_save_pending = 1;
            app_say("SAVE", "AT STOP");
        } else if (plat_store_save(OBJ_SETTINGS, &set, sizeof set) == 0) {
            set_dirty = 0;
            app_say("SAVED", "");
        } else {
            app_say("SAVE", "FAILED");
        }
        break;
    default:
        break;
    }
}

static void input(void)
{
    uint32_t keys, btn = plat_buttons(), k, now = plat_ms();
    int32_t e;
    touch_poll();
    keys = touch_keys();
    for (k = 0; k < NKEYS; k++) {        /* key 0 is F3 (MIDI 53) */
        uint32_t bit = 1u << k;
        int32_t note = 53 + (int32_t)k;
        if ((ui.screen == SCR_SEQ || ui.screen == SCR_USUL) && ((keys ^ ui.keys) & bit)) {
            seq_key(k, (keys & bit) != 0u, (keys & bit) ? touch_vel(k) : 0u);   /* the track's sound */
        } else if ((keys & bit) && !(ui.keys & bit)) {
            uint32_t vel = touch_vel(k);
            if (set.inst == KV_KIT && ui.screen != SCR_DZ) {
                static const int8_t PAD_OF[12] = {0, 1, 2, 3, 4, 5, 6, 7, -1, -1, -1, -1};
                int32_t p = PAD_OF[note % 12];
                if (p >= 0) {
                    live_pad((uint32_t)p, vel);
                    ui.pad_flash[p] = now + 80u;
                    ui.dirty |= D_ITEM0 << p;
                }
            } else {                     /* the makam's degree for this key (tuning.c) */
                int32_t semis = note - 60 + 12 * set.octave;
                tn_pitch_t tp = tn_key(semis);
                ui.key_semis[k] = (int8_t)semis;
                ui.last_key = (int8_t)k;
                kv_note_on_t(k, tp.pitch, tp.dtet, vel);
                live_key_on(k, semis, now);
            }
        } else if (!(keys & bit) && (ui.keys & bit) && (set.inst != KV_KIT || ui.screen == SCR_DZ)) {   /* pads are one-shots */
            live_key_off(k, keys, now);
            kv_note_off(k);
        }
    }
    for (k = 0; k < NB; k++)
        if ((btn >> k & 1u) && !(ui.btn >> k & 1u)) {
            ui.btn = btn;                /* (both octave buttons: seen together) */
            if (ui.screen == SCR_SPLASH) /* the splash: a button only ends it */
                splash_end();
            else
                button(k);
        }
    if ((btn ^ ui.btn) >> B_GLO & 1u)
        ui.dirty |= D_HEADER;
    if (!(btn >> B_SEQ & 1u) && sqe.seq_held) {   /* SEQ let go without PLAY: the Sequencer screen in / out */
        sqe.seq_held = 0;
        if (!sqe.seq_used && ui.screen != SCR_SPLASH) {
            if (ui.screen == SCR_SEQ || ui.screen == SCR_USUL)
                seq_close();
            else if (ui.screen == SCR_RHAP || ui.screen == SCR_SECT)
                seq_open();
            else if (ui.screen == SCR_DZ)
                dz_close();
            else
                seq_open();
        }
    }
    if (!(btn >> B_SEL & 1u) && ui.sel_held) {   /* SEL let go on the Makam screen */
        ui.sel_held = 0;
        if (!ui.sel_turned && ui.screen == SCR_MAKAM)
            makam_close();
    }
    if (ui.last_key >= 0 && !(keys >> ui.last_key & 1u)) {   /* the key let go: perde mode ends */
        ui.last_key = -1;
        for (k = 0; k < NKEYS; k++)      /* (another still held: it becomes the one) */
            if (keys >> k & 1u)
                ui.last_key = (int8_t)k;
        if (ui.last_key < 0 && ui.perde_on)
            perde_end();
    }
    ui.keys = keys;
    ui.btn = btn;
    for (k = 0; k < NE; k++) {
        if ((e = plat_enc((int)k)) == 0)
            continue;
        if (ui.screen == SCR_SPLASH) {   /* a knob too */
            splash_end();
            continue;
        }
        if (k == EN_K4)
            rh_k4_turned(now);
        if (ui.screen == SCR_RHAP) {
            rh_knob(k, e);
            continue;
        }
        if (ui.screen == SCR_SECT) {
            rs_knob(k, e);
            continue;
        }
        if (ui.screen == SCR_SEQ) {
            seq_knob(k, e);
            continue;
        }
        if (ui.screen == SCR_USUL) {
            usul_knob(k, e);
            continue;
        }
        if (ui.screen == SCR_DZ) {
            dz_knob(k, e);
            continue;
        }
        if (ui.screen == SCR_ORN) {
            orn_knob(k, e);
            continue;
        }
        if (ui.screen == SCR_REVERB) {
            rv_knob(k, e);
            continue;
        }
        if (ui.screen == SCR_HARM) {
            harm_knob(k, e);
            continue;
        }
        if (ui.screen == SCR_DEMO) {
            if (k >= EN_K1 && k <= EN_K4)
                demo_knob(k - EN_K1, e);
            else if (k == EN_ALGO) {     /* the LEAD's ornaments on / off */
                pl.orn_on = e > 0;
                pl.orn_amt = set.orn ? set.orn : 40u;
                app_say("LEAD ORNAMENTS", pl.orn_on ? "ON" : "OFF");
            }
            continue;
        }
        if ((ui.screen == SCR_PLAY || ui.screen == SCR_MORPH) && k == EN_ALGO) {   /* the ornament amount */
            int32_t nv = clamp(set.orn + (e > 1 || e < -1 ? e * 2 : e), 0, 100);
            char t[8];
            set.orn = (uint8_t)nv;
            set_dirty = 1;
            num_text(t, nv, 0);
            app_say("ORNAMENT", t);
            continue;
        }
        if (ui.screen == SCR_MAKAM) {
            makam_knob(k, e);
            continue;
        }
        if (ui.screen == SCR_PLAY && k == EN_K1 && ui.last_key >= 0 && set.inst != KV_KIT && !tn_western()) {
            perde_turn(e);               /* a key held: K1 moves its perde */
            continue;
        }
        if (ui.screen == SCR_BROWSE && (k == EN_K1 || k == EN_SELECT || k == EN_PRESET)) {
            browse_move(e > 0 ? 1 : -1);
        } else if (k >= EN_K1 && k <= EN_K4) {
            if (ui.screen == SCR_BROWSE && k != EN_K4)
                continue;
            knob_turn(k - EN_K1, e);
        } else if (k == EN_SELECT || k == EN_PRESET) {
            instrument_step(e > 0 ? 1 : -1);
        }
    }
    {                                    /* the lights: held keys; on the kit, its pads' keys dim */
        uint32_t pads = 0, lit = 0;
        if (set.inst == KV_KIT && !seq_screen())
            for (k = 0; k < NKEYS; k++)
                if ((53u + k) % 12u < 8u)
                    pads |= 1u << k;
        if (ui.screen == SCR_BROWSE)
            lit |= 1u << B_HOME;
        if (ui.screen == SCR_MAKAM) {
            lit |= 1u << B_SEL;
            if (tn.drone)
                lit |= 1u << B_FX;
            if (tn.drone5)
                lit |= 1u << B_ENV;
        }
        if (ui.screen == SCR_MORPH && ui.pinned)
            lit |= 1u << B_EDIT;
        if (set.octave < 0)
            lit |= 1u << B_OCTDN;
        if (set.octave > 0)
            lit |= 1u << B_OCTUP;
        if (set_dirty || ((ui.screen == SCR_RHAP || ui.screen == SCR_SECT) && rhe.dirty_store))
            lit |= 1u << B_SAVE;
        if (pl.playing || sq.playing)
            lit |= 1u << B_PLAY;
        if (seq_screen())
            lit |= 1u << B_SEQ;
        if (ui.screen == SCR_SEQ) {
            if (sqe.rec)
                lit |= 1u << B_REC;
            if (sqe.focus != SF_PLAY)
                lit |= 1u << B_EDIT;
            if (sq_dirty)
                lit |= 1u << B_SAVE;
        }
        if (ui.screen == SCR_DZ && tn.drone)
            lit |= 1u << B_FX;
        if (ui.screen == SCR_DEMO) {     /* here OCT is the tempo, EDIT the loop: their lights say so */
            lit &= ~(1u << B_OCTDN | 1u << B_OCTUP);
            if (pl.nudge < 0)
                lit |= 1u << B_OCTDN;
            if (pl.nudge > 0)
                lit |= 1u << B_OCTUP;
            if (pl.loop)
                lit |= 1u << B_EDIT;
        }
        plat_lights(lit | btn, keys, 0, pads, 1);
    }
}

void app_input_only(void) { input(); }

void app_redraw(void)                    /* (the stripe is no region: drawn with the rest) */
{
    if (ui.screen != SCR_SPLASH)
        enter(ui.screen);
}

void app_ui_init(void)
{
    touch_on(1);
    ui.t_boot = plat_ms();
    ui.screen = SCR_SPLASH;              /* app_splash drew it; it stays 1.5 s, or while the demo plays */
    ui.sel = set.inst;
    if (KSONG_N) {                       /* the demo once, half Halk, half Orkestra (demo.morph's 50) */
        demo_apply();
        pl.loop = 0;
        pl_start();
        demo.boot = 1;
    }
}

static void splash_end(void)             /* the splash's demo over or cut short: the Play screen */
{
    if (demo.boot) {
        pl_stop();
        demo.boot = 0;
    }
    pl.loop = 1;
    enter(SCR_PLAY);
}

void app_frame(void)
{
    uint32_t now = plat_ms(), i;
    char dim[32], key[24], st[56];
    input();
    if (ui.screen == SCR_SPLASH) {
        if (demo.boot == 1u && pl.playing)
            demo.boot = 2;               /* (started: from here its end ends the splash) */
        if (demo.boot == 2u && !pl.playing) {
            demo.boot = 0;
            splash_end();
        } else if (!demo.boot && now - ui.t_boot >= 1500u) {
            splash_end();
        }
        return;
    }
    seq_frame(now);
    rh_frame(now);
    harm_frame();
    rv_frame();
    if (ui.screen == SCR_ORN && or_count != ui.orn_seen) {   /* an ornament played: its name lights */
        ui.orn_seen = or_count;
        ui.orn_flash = 1;
        ui.orn_flash_t = now;
        ui.dirty |= D_ACT0;
    } else if (ui.orn_flash && now - ui.orn_flash_t >= 250u) {
        ui.orn_flash = 0;
        ui.dirty |= D_ACT0;
    }
    if (ui.screen == SCR_HARM) {         /* the live strip: when the chord or the melody moves */
        uint32_t h = hm.changes * 131u + (uint32_t)hm.show_mel * 7u + hm.show_mel_on * 3u + hm.show_n + hm.colour_kept;
        if (h != ui.harm_seen) {
            ui.harm_seen = h;
            ui.dirty |= D_MORPH;
        }
    }
    if (ui.screen == SCR_MORPH && !ui.pinned && now >= ui.ovl_until)
        enter(SCR_PLAY);
    if (ui.perde_on && (now >= ui.perde_until || ui.screen != SCR_PLAY))
        perde_end();
    if (ui.drone_at && now >= ui.drone_at) {
        ui.drone_at = 0;
        drone_notes();
    }
    if (tn.drone)                        /* the drone's morph: the keyboard's (FOLLOW tunes it with K4) */
        kv_part_morph(DRONE_PART, drone_morph());
    for (i = 0; i < KV_PADS; i++)        /* a pad's flash ends */
        if (ui.pad_flash[i] && now >= ui.pad_flash[i]) {
            ui.pad_flash[i] = 0;
            ui.dirty |= D_ITEM0 << i;
        }
    if (ui.msg_until && now >= ui.msg_until) {
        ui.msg_until = 0;
        ui.dirty |= D_HEADER;
    }
    {                                    /* GLO's N: the most FM notes over the last half second */
        uint32_t c = kv_cost_peak();
        if (c > ui.npk_acc)
            ui.npk_acc = c;
        if (c > ui.npk_all)
            ui.npk_all = c;
        if (now >= ui.npk_t) {
            ui.npk = ui.npk_acc;
            ui.npk_acc = 0;
            ui.npk_t = now + 500u;
        }
    }
    if (ui.screen == SCR_DEMO) {         /* the lanes' activity (lit at a note, gone in 150 ms), the progress */
        uint32_t t, l, b, bt, pr;
        for (i = 0; i < PL_LANES && i < 4u; i++) {
            uint32_t h = pl.hits[i], lv, age;
            if (h != demo.hit_seen[i]) {
                demo.hit_seen[i] = h;
                demo.lit_t[i] = now;
            }
            age = now - demo.lit_t[i];
            lv = demo.lit_t[i] && age < 150u ? 255u - age * 255u / 150u : 0u;
            if (lv != demo.lit_shown[i]) {
                demo.lit_shown[i] = lv;
                ui.dirty |= D_ACT0 << i;
            }
        }
        pr = demo_prog_now(&t, &l, &b, &bt);
        if (pr != demo.prog_shown)
            ui.dirty |= D_PROG;
        if (pl.playing != demo.playing_shown) {
            demo.playing_shown = pl.playing;
            ui.dirty |= D_FOOTER;
        }
    }
    status_text(dim, key);               /* the header's status changed (voices, load): redraw it */
    st[0] = 0;
    cat(st, dim);
    cat(st, "|");
    cat(st, key);
    if (!k_streq(st, ui.status_shown)) {
        memcpy(ui.status_shown, st, sizeof ui.status_shown);
        ui.status_shown[sizeof ui.status_shown - 1u] = 0;
        ui.dirty |= D_HEADER;
    }
    if (ui.dirty)
        draw_dirty();
}

#ifdef PLAT_HOST
#include <string.h>
#include <stdlib.h>
int app_expect(const char *what, int *got)
{
    if (!strcmp(what, "inst"))
        *got = set.inst;
    else if (!strcmp(what, "octave"))
        *got = set.octave;
    else if (!strcmp(what, "morph"))
        *got = set.morph[set.inst];
    else if (!strcmp(what, "screen"))
        *got = ui.screen;
    else if (!strcmp(what, "notes"))
        *got = (int)kv_notes();
    else if (!strcmp(what, "cost"))
        *got = (int)kv_cost();
    else if (!strcmp(what, "overloads"))
        *got = (int)kv_overloads();
    else if (!strcmp(what, "morph_now"))
        *got = kv_morph_now();
    else if (!strcmp(what, "demo_morph"))
        *got = demo.morph;
    else if (!strcmp(what, "playing"))
        *got = pl.playing;
    else if (!strcmp(what, "tick"))
        *got = (int)pl.tick;
    else if (!strcmp(what, "loops"))
        *got = (int)pl.loops;
    else if (!strcmp(what, "played"))
        *got = (int)pl.notes_played;
    else if (!strcmp(what, "bpm"))
        *got = (int)pl_bpm();
    else if (!strcmp(what, "loop"))
        *got = pl.loop;
    else if (!strcmp(what, "save_pending"))   /* the settings' SAVE waiting for the stop */
        *got = set_save_pending;
    else if (!strcmp(what, "set_dirty"))
        *got = set_dirty;
    else if (!strcmp(what, "late_min"))  /* the first pass's notes: samples after their exact time */
        *got = pl.late_min;
    else if (!strcmp(what, "late_max"))
        *got = pl.late_max;
    else if (!strcmp(what, "cost_max"))   /* the most FM notes in one step since the start */
        *got = (int)ui.npk_all;
    else if (!strcmp(what, "timing_ok"))  /* every note of the first pass within one engine step of its time */
        *got = pl.late_min >= 0 && pl.late_max < 32 && pl.late_max >= pl.late_min;
    else if (!strcmp(what, "keys_notes"))
        *got = (int)kv_part_notes(0);
    else if (!strcmp(what, "makam"))
        *got = tn.makam;
    else if (!strcmp(what, "karar"))      /* the karar, commas from Rast */
        *got = tn_karar_pos();
    else if (!strcmp(what, "tmode"))
        *got = tn.mode;
    else if (!strcmp(what, "drone"))
        *got = tn.drone;
    else if (!strcmp(what, "drone_notes"))
        *got = (int)kv_part_notes(DRONE_PART);
    else if (!strcmp(what, "blend0"))     /* the keyboard's tuning blend: 0 makam .. 32768 12-TET */
        *got = kv_tune_blend(0);
    else if (!strncmp(what, "lane_blend", 10))   /* lane_blendN: the demo lane N's tuning blend */
        *got = kv_tune_blend(PL_PART0 + (uint32_t)atoi(what + 10));
    else if (!strcmp(what, "perde_on"))
        *got = ui.perde_on;
    else if (!strcmp(what, "edits"))
        *got = (int)tn_edits();
    else if (!strncmp(what, "kp", 2))     /* kpK: key K's pitch as it sounds, cents x 10 from MIDI 0 */
        *got = (int)(((int64_t)kv_sounding_pitch(0, (uint32_t)atoi(what + 2)) * 12000) >> 24);
    else if (!strncmp(what, "dp", 2))     /* dpN: the drone's note N (0 karar, 1 fifth), as kpK */
        *got = (int)(((int64_t)kv_sounding_pitch(DRONE_PART, (uint32_t)atoi(what + 2)) * 12000) >> 24);
    else if (!strcmp(what, "sq_playing"))
        *got = sq.playing;
    else if (!strcmp(what, "sq_pat"))     /* the pattern playing, 1.. (17: Davul-Zurna's) */
        *got = sq.cur_pat + 1;
    else if (!strcmp(what, "sq_steps"))
        *got = (int)sq.steps_total;
    else if (!strcmp(what, "sq_cycles"))
        *got = (int)sq.cycles_total;
    else if (!strcmp(what, "sq_strokes"))
        *got = (int)sq.strokes;
    else if (!strcmp(what, "sq_notes"))
        *got = (int)sq.notes;
    else if (!strcmp(what, "sq_usul"))    /* the usul playing (the cycle's) */
        *got = sq.usul_now;
    else if (!strcmp(what, "sq_var"))
        *got = sq.var_now;
    else if (!strcmp(what, "sq_bpm"))     /* x 100 */
        *got = (int)sq.bpm_shown;
    else if (!strcmp(what, "sq_late_min"))
        *got = sq.late_min;
    else if (!strcmp(what, "sq_late_max"))
        *got = sq.late_max;
    else if (!strcmp(what, "sq_timing_ok"))   /* every step since the start within one engine step of its time */
        *got = sq.tcheck && sq.late_min >= 0 && sq.late_max <= 32 && sq.steps_total > 0;
    else if (!strncmp(what, "sq_grid", 7))   /* sq_gridN: the cycle's step N's start, ticks (480 a base note) */
        *got = (int)sq.start[atoi(what + 7) % (SQ_USTEPS + 1)];
    else if (!strcmp(what, "sq_n"))
        *got = sq.n;
    else if (!strncmp(what, "sqp", 3))    /* sqpN: the last note's pitch on part N, cents x 10 from MIDI 0 */
        *got = (int)(((int64_t)sq.last_pitch[atoi(what + 3) & 3] * 12000) >> 24);
    else if (!strcmp(what, "owner"))
        *got = ck.owner;
    else if (!strcmp(what, "mclk"))       /* MIDI clock pulses sent */
        *got = (int)ck.sent;
    else if (!strcmp(what, "seq_pat"))
        *got = sqe.view_pat + 1;
    else if (!strcmp(what, "seq_usul"))
        *got = seq_pat()->usul;
    else if (!strcmp(what, "seq_bpm"))
        *got = seq_pat()->bpm;
    else if (!strcmp(what, "seq_track"))
        *got = sqe.track;
    else if (!strcmp(what, "seq_focus"))
        *got = sqe.focus;
    else if (!strcmp(what, "seq_cursor"))
        *got = (int)sqe.cursor;
    else if (!strcmp(what, "seq_rec"))
        *got = sqe.rec;
    else if (!strcmp(what, "seq_custom"))
        *got = seq_pat()->custom;
    else if (!strcmp(what, "seq_feel"))
        *got = seq_pat()->feel;
    else if (!strncmp(what, "seq_len", 7) || !strncmp(what, "seq_deg", 7) || !strncmp(what, "seq_vel", 7) ||
             !strncmp(what, "seq_gl", 6) || !strncmp(what, "seq_nudge", 9)) {
        /* seq_lenV_S, seq_degV_S, seq_velV_S, seq_glV_S, seq_nudgeV_S: voice V's note at step S of the shown pattern */
        const char *a = what + (what[4] == 'g' ? 6 : what[4] == 'n' ? 9 : 7);
        uint32_t v = (uint32_t)atoi(a) % SQ_NV, st;
        const sq_note_t *nt;
        a = strchr(a, '_');
        st = a ? (uint32_t)atoi(a + 1) % SQ_MAXSTEPS : 0u;
        nt = &seq_pat()->note[v][st];
        *got = what[4] == 'l' ? nt->len : what[4] == 'd' ? nt->deg : what[4] == 'v' ? (nt->velg & 127)
               : what[4] == 'g' ? nt->velg >> 7 : nt->nudge;
    } else if (!strncmp(what, "seq_perc", 8)) {   /* seq_percS: the pad + 1 at step S (0: none) */
        *got = seq_pat()->perc[atoi(what + 8) % SQ_MAXSTEPS][0];
    } else if (!strcmp(what, "chain0"))
        *got = sq_g.chain[0];
    else if (!strcmp(what, "chain1"))
        *got = sq_g.chain[1];
    else if (!strcmp(what, "dz_usul"))
        *got = sq_pats[SQ_DZ].usul;
    else if (!strcmp(what, "dz_bpm"))
        *got = sq_pats[SQ_DZ].bpm;
    else if (!strcmp(what, "fill"))
        *got = sq.fill_now;
    else if (!strcmp(what, "orns"))       /* ornament scripts started on notes (the voice layer) */
        *got = (int)kv_orns();
    else if (!strcmp(what, "rv_cost")) {  /* the reverb's time over the whole render's, x 1000, since the last ask */
        *got = rv_cost.all ? (int)((float)rv_cost.rv * 1000.0f / (float)rv_cost.all) : 0;
        rv_cost.rv = rv_cost.all = rv_cost.blocks = rv_cost.frames = 0;
    } else if (!strcmp(what, "rv_type"))
        *got = set.rv_type;
    else if (!strcmp(what, "rv_run"))     /* reverb blocks processed / rested */
        *got = (int)rv.blocks_run;
    else if (!strcmp(what, "rv_idle"))
        *got = (int)rv.blocks_idle;
    else if (!strcmp(what, "rv_peak"))    /* the return's peak in the last block x 1e6 */
        *got = (int)(rv.peak * 1e6f);
    else if (!strcmp(what, "rv_rt"))      /* the decay time now (ms, glided) */
        *got = (int)(rv.p.rt60 * 1000.0f);
    else if (!strcmp(what, "rv_e1"))      /* the first slapback's level x 1000 */
        *got = (int)(rv.p.e1 * 1000.0f);
    else if (!strcmp(what, "rh_playing"))
        *got = rh.playing;
    else if (!strcmp(what, "rh_sec"))     /* the section playing, 0 = A */
        *got = rh.cur_sec;
    else if (!strcmp(what, "rh_valid"))  /* what is in the rhapsody's store now would load back (rh_ok) */
        *got = rh_ok();
    else if (!strcmp(what, "rh_sections"))
        *got = (int)rh.sections;
    else if (!strcmp(what, "rh_breaks"))
        *got = (int)rh.breaks;
    else if (!strcmp(what, "rh_fills"))
        *got = (int)rh.fills;
    else if (!strcmp(what, "rh_bpm"))     /* the tempo now, BPM x 100 (the sequencer's: all in) */
        *got = (int)sq.step_bpm;
    else if (!strcmp(what, "rh_jerk"))    /* the tempo's largest change of step (BPM x 100 a block): smoothness */
        *got = (int)(rh.jerk_max * 100.0f);
    else if (!strcmp(what, "rh_auto"))    /* the automated morph 0..1000 (-1 none) */
        *got = rh.auto_m;
    else if (!strcmp(what, "morph_force"))
        *got = kv_morph_force;
    else if (!strcmp(what, "rh_override"))
        *got = rh.override;
    else if (!strcmp(what, "rh_rec_pts"))
        *got = (int)rh.rec_pts;
    else if (!strncmp(what, "rh_lane", 7)) /* rh_laneN: lane N's value now */
        *got = rh.lane_val[atoi(what + 7) % RH_NLANE];
    else if (!strcmp(what, "rh_mute"))
        *got = rh.cur_brk;
    else if (!strcmp(what, "acc"))        /* the accelerando x 1000 */
        *got = (int)(ck.acc * 1000.0f);
    else if (!strcmp(what, "makam_now"))
        *got = tn.makam;
    else if (!strcmp(what, "drone"))
        *got = tn.drone;
    else if (!strcmp(what, "sq_strokes"))
        *got = (int)sq.strokes;
    else if (!strcmp(what, "orns_mark")) {   /* orns_since counts from here */
        orns_mark_v = kv_orns();
        *got = 0;
    } else if (!strcmp(what, "orns_since"))
        *got = (int)(kv_orns() - orns_mark_v);
    else if (!strcmp(what, "or_count"))   /* ornaments chosen (any side) */
        *got = (int)or_count;
    else if (!strcmp(what, "harm_notes")) /* voices sounding on the harmony's part */
        *got = (int)kv_part_notes(HARM_PART);
    else if (!strcmp(what, "hm_n"))
        *got = hm.show_n;
    else if (!strncmp(what, "hm_ch", 5))  /* hm_chN: the chord's voice N, a degree from the karar */
        *got = hm.ch[atoi(what + 5) % HM_MAXV];
    else if (!strcmp(what, "hm_changes"))
        *got = (int)hm.changes;
    else if (!strcmp(what, "hm_kept"))    /* colour notes passed over */
        *got = (int)hm.colour_kept;
    else if (!strcmp(what, "hm_mel"))
        *got = hm.mdeg;
    else if (!strcmp(what, "hm_ok")) {    /* every harmony note sounds a degree of the makam (its tn_cell pitch, to a
                                           * cent), all of them under the melody */
        uint32_t i;
        int ok = hm.nch > 0;
        for (i = 0; i < hm.nch && ok; i++) {
            int32_t want = tn_cell(hm.ch[i], 0, 0).pitch, got_p;
            if (!hm.sid[i])
                continue;
            got_p = kv_sounding_pitch(HARM_PART, hm.sid[i]);
            if (kv_tune_blend(HARM_PART) == 0)
                ok = got_p > want - KV_CENT && got_p < want + KV_CENT;
            ok = ok && (hm.ch[i] < hm.mdeg || hm.mode == HM_DRONE5 || (hm.mode == HM_AUTO && hm.ch[i] <= hm.mdeg));
        }
        *got = ok;
    } else if (!strcmp(what, "hm_struct")) {   /* the chord has the karar or the guchlu in it */
        uint32_t i;
        int ok = 0;
        for (i = 0; i < hm.nch; i++)
            ok |= hm_struct(hm.ch[i]);
        *got = ok;
    } else if (!strcmp(what, "hm_steps"))
        *got = (int)hm.steps;
    else if (!strcmp(what, "hm_notes"))
        *got = (int)hm.notes;
    else if (!strcmp(what, "set_orn"))
        *got = set.orn;
    else if (!strcmp(what, "set_harm"))
        *got = set.harm;
    else if (!strcmp(what, "part0_inst"))  /* (Davul-Zurna: the keys' zurna) */
        *got = (int)kv_part_notes(0);
    else
        return 0;
    return 1;
}
#endif
