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
 * FX, SEL, ENV, LFO, ARP, SEQ, PLAY, REC and ALGO are left free for the later phases (tuning, usul, song player). */
#include "fastmath.h"
#include "dsp/kvoice.h"

/* ------------------------------------------------------------------------------------- settings --- */
#define SET_MAGIC 0x4B434B31u            /* "KCK1" */
typedef struct {
    uint32_t magic;
    uint8_t inst;                        /* 0..8 */
    int8_t octave;                       /* -3 .. +3 */
    uint8_t morph[KV_NINST];             /* 0..100 per instrument */
    uint8_t knob[KV_NINST][3];           /* K1..K3 per instrument, 0..100 */
    uint8_t rsv[3];
} settings_t;
static settings_t set;
static uint8_t set_dirty;

static void settings_defaults(void)
{
    uint32_t i, k;
    memset(&set, 0, sizeof set);
    set.magic = SET_MAGIC;
    for (i = 0; i < KV_NINST; i++)
        for (k = 0; k < 3u; k++)
            set.knob[i][k] = i < KV_MELODIC ? kv_info(i)->knob[k] : kv_kit()->knob[k];
}

static void settings_load(void)
{
    uint32_t i, k, bad = 0;
    if (plat_store_load(OBJ_SETTINGS, &set, sizeof set) != (int)sizeof set || set.magic != SET_MAGIC)
        bad = 1;
    for (i = 0; !bad && i < KV_NINST; i++) {
        bad |= set.morph[i] > 100u;
        for (k = 0; k < 3u; k++)
            bad |= set.knob[i][k] > 100u;
    }
    if (bad || set.inst >= KV_NINST || set.octave < -3 || set.octave > 3)
        settings_defaults();
}

/* ------------------------------------------------------------------------------------- UI state --- */
enum { SCR_SPLASH, SCR_PLAY, SCR_BROWSE, SCR_MORPH };
enum {                                   /* the regions of the screen shown (dirty bits) */
    D_HEADER = 1u << 0, D_TITLE = 1u << 1, D_MORPH = 1u << 2, D_FOOTER = 1u << 3,
    D_KNOB0 = 1u << 4,                   /* .. 1u << 7 */
    D_ITEM0 = 1u << 8,                   /* pads 0..7 / rows 0..8: .. 1u << 16 */
    D_OBOX = 1u << 20, D_OPCT = 1u << 21, D_OMETER = 1u << 22, D_OCAP = 1u << 23, D_OHEAD = 1u << 24,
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
} ui;

static const char *const BTN_WORD[NB] = {"FX", "SEL", "ENV", "LFO", "EDIT", "GLO", "HOME", "SAVE", "ARP", "SEQ",
                                         "PLAY", "REC", "OCT-", "OCT+"};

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
    if (ui.btn >> B_GLO & 1u) {          /* the diagnostic: load and notes rendered */
        cat(dim, "CPU ");
        num_text(t, (int32_t)plat_cpu_pct(), 0);
        cat(dim, t);
        cat(dim, "%  N ");
        num_text(t, (int32_t)kv_cost(), 0);
        cat(key, t);
        return;
    }
    if (set.inst == KV_KIT) {
        cat(dim, "MORPH ");
        num_text(t, set.morph[KV_KIT], 0);
        cat(key, t);
        cat(key, "%");
        return;
    }
    cat(dim, kv_info(set.inst)->mode == KMODE_MONO ? "MONO  OCT " : "POLY  OCT ");
    t[0] = set.octave < 0 ? '-' : '+';
    t[1] = (char)('0' + (set.octave < 0 ? -set.octave : set.octave));
    t[2] = 0;
    cat(dim, t);
    cat(dim, "  ");
    cat(key, "V ");
    num_text(t, (int32_t)kv_notes(), 0);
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
static void st_kit(void) { st_draw(plat_ms() < ui.msg_until || (ui.btn >> B_GLO & 1u) ? 0 : " - KEYS C-G"); }

/* -------------------------------------------------------------------------------------- screens --- */
static uint32_t play_screen_of(void) { return SCR_PLAY; }

static void enter(uint32_t screen)
{
    ui.screen = (uint8_t)screen;
    lcd_fill(0, 0, 240, 240, K_GROUND);
    stripe();
    ui.dirty = D_ALL;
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
            char t[4];
            ui.hdr_label[0] = 0;
            num_text(t, (int32_t)set.inst + 1, 2);
            cat(ui.hdr_label, t);
            cat(ui.hdr_label, " / 08 MELODIC");
            play_header();
        }
        if (d & D_TITLE)
            play_title();
        if (d & D_MORPH)
            morph_bar(68, set.morph[set.inst]);
        for (i = 0; i < 4u; i++)
            if (d & (D_KNOB0 << i))
                knob_cell(i);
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

/* a key's pitch: 12-TET now; Phase 2's makam grid replaces this (any fine pitch is allowed by kvoice) */
static int32_t key_pitch(int32_t note) { return note * KV_SEMI; }

static float dc_x, dc_y, gain_now;

void app_render(int32_t *lr, uint32_t n, uint32_t master_q12)
{
    static float buf[APP_BLOCK];
    uint32_t pkt, i;
    int port;
    float g = (float)master_q12 / 4096.0f;
    while (plat_midi_in(&pkt, &port))    /* MIDI in: notes on the current instrument */
        kv_midi((pkt >> 8) & 0xFFu, (pkt >> 16) & 0x7Fu, pkt >> 24);
    kv_render(buf, n);
    for (i = 0; i < n; i++) {
        float x = buf[i], y;
        dc_y = x - dc_x + 0.9993f * dc_y;          /* DC blocker (~5 Hz): FM feedback can leave an offset */
        dc_x = x;
        gain_now += (g - gain_now) * 0.004f;       /* MASTER, glided: no step at a block's edge */
        y = dc_y * gain_now;
        y = y > 1.5f ? 1.0f : y < -1.5f ? -1.0f : y - (4.0f / 27.0f) * y * y * y;   /* soft clip */
        lr[2 * i] = lr[2 * i + 1] = (int32_t)(y * 8388000.0f);
    }
}

void app_overload(void) { kv_overload(); }

void app_panic(void)
{
    kv_all_off();
}

void app_init(void)
{
    settings_load();
    kv_init();
    apply_instrument();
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
static void knob_turn(uint32_t k, int32_t e)
{
    int32_t step = e > 1 || e < -1 ? e * 2 : e;     /* a fast turn goes further */
    uint8_t *v = k == 3u ? &set.morph[set.inst] : &set.knob[set.inst][k];
    int32_t nv = clamp((int32_t)*v + step, 0, 100);
    if (nv == *v)
        return;
    *v = (uint8_t)nv;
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

static void button(uint32_t b)
{
    switch (b) {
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
    case B_SAVE:
        if (plat_store_save(OBJ_SETTINGS, &set, sizeof set) == 0) {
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
        if ((keys & bit) && !(ui.keys & bit)) {
            uint32_t vel = touch_vel(k);
            if (set.inst == KV_KIT) {
                static const int8_t PAD_OF[12] = {0, 1, 2, 3, 4, 5, 6, 7, -1, -1, -1, -1};
                int32_t p = PAD_OF[note % 12];
                if (p >= 0) {
                    kv_pad((uint32_t)p, vel);
                    ui.pad_flash[p] = now + 80u;
                    ui.dirty |= D_ITEM0 << p;
                }
            } else {
                kv_note_on(k, key_pitch(note + 12 * set.octave), vel);
            }
        } else if (!(keys & bit) && (ui.keys & bit) && set.inst != KV_KIT) {   /* pads are one-shots */
            kv_note_off(k);
        }
    }
    for (k = 0; k < NB; k++)
        if ((btn >> k & 1u) && !(ui.btn >> k & 1u)) {
            ui.btn = btn;                /* (both octave buttons: seen together) */
            button(k);
        }
    if ((btn ^ ui.btn) >> B_GLO & 1u)
        ui.dirty |= D_HEADER;
    ui.keys = keys;
    ui.btn = btn;
    for (k = 0; k < NE; k++) {
        if ((e = plat_enc((int)k)) == 0)
            continue;
        if (ui.screen == SCR_SPLASH)
            continue;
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
        if (set.inst == KV_KIT)
            for (k = 0; k < NKEYS; k++)
                if ((53u + k) % 12u < 8u)
                    pads |= 1u << k;
        if (ui.screen == SCR_BROWSE)
            lit |= 1u << B_HOME;
        if (ui.screen == SCR_MORPH && ui.pinned)
            lit |= 1u << B_EDIT;
        if (set.octave < 0)
            lit |= 1u << B_OCTDN;
        if (set.octave > 0)
            lit |= 1u << B_OCTUP;
        if (set_dirty)
            lit |= 1u << B_SAVE;
        plat_lights(lit | btn, keys, 0, pads, 1);
    }
}

void app_input_only(void) { input(); }

void app_ui_init(void)
{
    touch_on(1);
    ui.t_boot = plat_ms();
    ui.screen = SCR_SPLASH;              /* app_splash drew it; it stays 1.5 s */
    ui.sel = set.inst;
}

void app_frame(void)
{
    uint32_t now = plat_ms(), i;
    char dim[32], key[24], st[56];
    input();
    if (ui.screen == SCR_SPLASH) {
        if (now - ui.t_boot >= 1500u)
            enter(SCR_PLAY);
        return;
    }
    if (ui.screen == SCR_MORPH && !ui.pinned && now >= ui.ovl_until)
        enter(SCR_PLAY);
    for (i = 0; i < KV_PADS; i++)        /* a pad's flash ends */
        if (ui.pad_flash[i] && now >= ui.pad_flash[i]) {
            ui.pad_flash[i] = 0;
            ui.dirty |= D_ITEM0 << i;
        }
    if (ui.msg_until && now >= ui.msg_until) {
        ui.msg_until = 0;
        ui.dirty |= D_HEADER;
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
    else
        return 0;
    return 1;
}
#endif
