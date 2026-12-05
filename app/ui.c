/* SPDX-License-Identifier: GPL-3.0-only */
/* Kochekche: the screens (docs/UI_SPEC.md), drawn on the FM-1's 240 x 240 RGB565 display.
 *
 * The mockups are 480 x 270; the display is square. Horizontal measures are halved; the vertical ones are spread
 * over the taller screen (about 0.85 to 0.9 of the mockup), keeping the order and hierarchy of every screen.
 * Borders are 1 px; the selection outline and a hit pad's border stay 2 px, as they carry state.
 * Fonts: Silkscreen (pixel caps) at 8 / 16 / 24 / 32 px, VT323 at 16 / 20 px and condensed (app/gen/kfont.h).
 *
 * Each screen is a set of regions. A region is drawn whole into the canvas and sent to the panel; only regions
 * marked dirty are drawn, from the main loop. The audio runs in its interrupt and never waits for the screen.
 * Part of app.c's unity build: the platform's canvas (gfx.c: cv_*, lcd_*) and app.c's state are in scope. */
#include "gen/kfont.h"
#include "gen/kui.h"

/* ------------------------------------------------------------------------------- colour tokens --- */
#define K_GROUND RGB(0x2A, 0x1A, 0x0E)
#define K_PANEL RGB(0x3D, 0x27, 0x15)
#define K_LINE RGB(0x6B, 0x46, 0x26)
#define K_SELECTED RGB(0x4B, 0x30, 0x1A)
#define K_TEXT RGB(0xF3, 0xE3, 0xB5)
#define K_DIM RGB(0xC9, 0xA4, 0x6A)
#define K_HALK RGB(0xF5, 0x84, 0x3F)
#define K_ORKESTRA RGB(0xF2, 0xB6, 0x32)
#define K_STRIPE_BROWN RGB(0x8B, 0x4A, 0x1F)

/* --------------------------------------------------------------------------------- primitives --- */
static uint16_t mix565(uint16_t a, uint16_t b, uint32_t t)   /* a .. b at t/255 */
{
    uint32_t r = ((a >> 11) * (255u - t) + (b >> 11) * t + 127u) / 255u;
    uint32_t g = (((a >> 5) & 63u) * (255u - t) + ((b >> 5) & 63u) * t + 127u) / 255u;
    uint32_t bl = ((a & 31u) * (255u - t) + (b & 31u) * t + 127u) / 255u;
    return (uint16_t)(r << 11 | g << 5 | bl);
}

/* the gradient halk -> orkestra at t/255, worked out in 8-bit colour as the spec gives it */
static uint16_t grad(uint32_t t)
{
    uint32_t r = (0xF5u * (255u - t) + 0xF2u * t + 127u) / 255u;
    uint32_t g = (0x84u * (255u - t) + 0xB6u * t + 127u) / 255u;
    uint32_t b = (0x3Fu * (255u - t) + 0x32u * t + 127u) / 255u;
    return RGB(r, g, b);
}

/* a pixel of colour c, alpha al (0..15), over what the canvas holds */
static void kpx(int32_t x, int32_t y, uint16_t c, uint32_t al)
{
    uint16_t *p;
    if (!al)
        return;
    y += cv_oy;
    if ((uint32_t)x >= cv_w || y < cv_y0 || y >= cv_y1)
        return;
    p = &cv_px[(uint32_t)y * cv_w + (uint32_t)x];
    *p = swap16(al >= 15u ? c : mix565(swap16(*p), c, al * 17u));
}

static int32_t kw(const kfont_t *f, const char *s)                /* text width */
{
    int32_t w = 0;
    for (; *s; s++)
        if ((uint8_t)*s >= f->first && (uint8_t)*s <= f->last)
            w += f->g[(uint8_t)*s - f->first].adv;
    return w;
}

/* text with its capitals' top at y; returns the pen's x after it */
static int32_t kt(int32_t x, int32_t y, const kfont_t *f, const char *s, uint16_t c)
{
    int32_t top = y - (f->asc - f->cap);
    for (; *s; s++) {
        const kglyph_t *g;
        const uint8_t *d;
        uint32_t gx, gy, rb;
        if ((uint8_t)*s < f->first || (uint8_t)*s > f->last)
            continue;
        g = &f->g[(uint8_t)*s - f->first];
        d = f->d + g->off;
        rb = (g->w + 1u) >> 1;
        for (gy = 0; gy < g->h; gy++)
            for (gx = 0; gx < g->w; gx++) {
                uint32_t b = d[gy * rb + (gx >> 1)];
                kpx(x + g->x + (int32_t)gx, top + g->y + (int32_t)gy, c, gx & 1u ? b & 15u : b >> 4);
            }
        x += g->adv;
    }
    return x;
}
static void kt_r(int32_t xr, int32_t y, const kfont_t *f, const char *s, uint16_t c) { kt(xr - kw(f, s), y, f, s, c); }
static void kt_c(int32_t xc, int32_t y, const kfont_t *f, const char *s, uint16_t c) { kt(xc - kw(f, s) / 2, y, f, s, c); }

/* the values face that fits w: VT20 / VT16, else condensed */
static const kfont_t *fit(const char *s, int32_t w, int big)
{
    if (big && kw(&VT20, s) <= w)
        return &VT20;
    return kw(&VT16, s) <= w ? &VT16 : &VTC;
}

static void outline(int32_t x, int32_t y, int32_t w, int32_t h, int32_t t, uint16_t c)
{
    cv_rect(x, y, w, t, c);
    cv_rect(x, y + h - t, w, t, c);
    cv_rect(x, y, t, h, c);
    cv_rect(x + w - t, y, t, h, c);
}

static void box(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t fill, uint16_t border, int32_t t)
{
    cv_rect(x, y, w, h, fill);
    outline(x, y, w, h, t, border);
}

/* the knob gauge (UI_SPEC.md): the 270 degree arc, idle in line colour, the value in col; the value's number in it */
static void gauge(int32_t x, int32_t y, int32_t v, uint16_t col, const char *num)
{
    uint32_t i, thr = (uint32_t)(v < 0 ? 0 : v > 100 ? 100 : v) * 256u / 100u;
    for (i = 0; i < KG_SIZE * KG_SIZE; i++) {
        uint32_t e = KG_LUT[i], cov = e & 15u;
        if (cov)
            kpx(x + (int32_t)(i % KG_SIZE), y + (int32_t)(i / KG_SIZE), (e >> 4) < thr ? col : K_LINE, cov);
    }
    kt_c(x + KG_SIZE / 2, y + KG_SIZE / 2 - 5, &VT16, num, K_TEXT);
}

/* the 8-point star: two squares, one turned 45 degrees, and a small square in the middle (UI_SPEC.md logo mark) */
static void logo(int32_t cx, int32_t cy, int32_t side)
{
    int32_t h = side / 2, d = side * 707 / 1000;           /* the turned square's half-diagonal */
    int32_t k;
    outline(cx - h, cy - h, side, side, 1, K_HALK);
    for (k = 0; k < 2; k++) {                               /* (2 px thick: a 1 px diagonal looks thin) */
        cv_line(cx, cy - d - k, cx + d + k, cy, K_ORKESTRA);
        cv_line(cx + d + k, cy, cx, cy + d + k, K_ORKESTRA);
        cv_line(cx, cy + d + k, cx - d - k, cy, K_ORKESTRA);
        cv_line(cx - d - k, cy, cx, cy - d - k, K_ORKESTRA);
    }
    cv_rect(cx - 2, cy - 2, 5, 5, K_TEXT);
}

static void stripe(void)                 /* the 80s TV stripe, the top 6 px of every screen */
{
    lcd_fill(0, 0, 240, 2, K_ORKESTRA);
    lcd_fill(0, 2, 240, 2, K_HALK);
    lcd_fill(0, 4, 240, 2, K_STRIPE_BROWN);
}

/* the few string helpers the UI needs (the device has no string.h) */
static const char *k_strchr(const char *s, char c)
{
    for (; *s; s++)
        if (*s == c)
            return s;
    return 0;
}
static int k_streq(const char *a, const char *b)
{
    while (*a && *a == *b)
        a++, b++;
    return *a == *b;
}

static void num_text(char *b, int32_t v, int digits)     /* v as text, zero-padded to digits */
{
    char t[12];
    int n = 0, neg = v < 0;
    uint32_t u = (uint32_t)(neg ? -v : v);
    do
        t[n++] = (char)('0' + u % 10u);
    while ((u /= 10u) && n < 11);
    while (n < digits)
        t[n++] = '0';
    if (neg)
        *b++ = '-';
    while (n)
        *b++ = t[--n];
    *b = 0;
}

static void cat(char *d, const char *s)
{
    while (*d)
        d++;
    while (*s)
        *d++ = *s++;
    *d = 0;
}

/* ----------------------------------------------------------------------------- shared regions --- */
#define HDR_Y 6
#define HDR_H 22
#define FTR_Y 218

/* the header bar: label (pixel caps, dim) left, then hdr_badge if set (a small outlined tag: DRONE); the status
 * right, drawn by status() into the canvas */
static const char *hdr_badge;

static void header(const char *label, void (*status)(void))
{
    int32_t x;
    cv_begin(240, HDR_H, K_PANEL);
    cv_rect(0, HDR_H - 1, 240, 1, K_LINE);
    x = kt(8, 8, &PX8, label, K_DIM);
    if (hdr_badge) {
        int32_t w = kw(&PX8, hdr_badge) + 7;
        box(x + 5, 4, w, 13, K_SELECTED, K_ORKESTRA, 1);
        kt(x + 9, 8, &PX8, hdr_badge, K_ORKESTRA);
    }
    if (status)
        status();
    cv_blit(0, HDR_Y);
}

/* the footer hints, spread evenly */
static void footer(const char *const *hint, uint32_t n)
{
    int32_t total = 0, x = 8, gap;
    uint32_t i;
    const kfont_t *f = &VT16;
    for (i = 0; i < n; i++)
        total += kw(f, hint[i]);
    if (total > 224 - 6 * (int32_t)(n - 1)) {
        f = &VTC;
        for (total = 0, i = 0; i < n; i++)
            total += kw(f, hint[i]);
    }
    gap = n > 1 ? (224 - total) / (int32_t)(n - 1) : 0;
    cv_begin(240, 240 - FTR_Y, K_GROUND);
    cv_rect(0, 0, 240, 1, K_LINE);
    for (i = 0; i < n; i++) {
        kt(x, 7, f, hint[i], K_DIM);
        x += kw(f, hint[i]) + gap;
    }
    cv_blit(0, FTR_Y);
}

/* --------------------------------------------------------------------------------- the splash --- */
void app_splash(void)
{
    static const char LINE[] = "1943 - for Ulvi Cemal Erkin";
    int32_t w, x;
    lcd_fill(0, 0, 240, 240, K_GROUND);
    stripe();
    cv_begin(240, 136, K_GROUND);                           /* rows 30 .. 165 */
    logo(120, 30, 22);
    kt_c(120, 62, &PX24, "KOCHEKCHE", K_TEXT);
    w = kw(&VT16, "HALK") + 8 + 44 + 8 + kw(&VT16, "ORKESTRA");
    x = kt(120 - w / 2, 96, &VT16, "HALK", K_HALK) + 8;
    {
        int32_t i;
        for (i = 0; i < 44; i++)
            cv_rect(x + i, 100, 1, 3, grad((uint32_t)i * 255u / 43u));
    }
    kt(x + 52, 96, &VT16, "ORKESTRA", K_ORKESTRA);
    kt_c(120, 118, &VT16, LINE, K_DIM);
    cv_blit(0, 30);
    lcd_fill(0, 192, 240, 4, K_ORKESTRA);                   /* the wide stripe, ~30 px above the bottom */
    lcd_fill(0, 199, 240, 4, K_HALK);
    lcd_fill(0, 206, 240, 4, K_STRIPE_BROWN);
    cv_begin(40, 16, K_GROUND);
    kt_r(36, 3, &VT16, APP_VERSION_SHOWN, K_DIM);
    cv_blit(200, 220);
}

/* ------------------------------------------------------------------------------- the Play screen --- */
static void st_play(void);

static void play_header(void)
{
    hdr_badge = tn.drone ? "DRONE" : 0;
    header(ui.hdr_label, st_play);
    hdr_badge = 0;
}

static void play_title(void)
{
    const kinst_t *in = kv_info(set.inst);
    char ork[24] = "/ ";
    int32_t x;
    const kfont_t *f;
    cat(ork, in->ork);
    cv_begin(240, 26, K_GROUND);
    x = kt(8, 6, &PX16, in->halk, K_HALK) + 6;
    f = kw(&VT20, ork) <= 232 - x ? &VT20 : kw(&VT16, ork) <= 232 - x ? &VT16 : &VTC;
    kt(x, 6 + 10 - f->cap, f, ork, K_ORKESTRA);                   /* on the title's baseline */
    cv_blit(0, 34);
}

/* the morph bar: HALK [track] ORKESTRA nn% */
static void morph_bar(int32_t y, int32_t m)
{
    char t[8];
    int32_t x0, x1, w, fw, i;
    cv_begin(240, 24, K_GROUND);
    x0 = kt(8, 7, &VT16, "HALK", K_HALK) + 6;
    num_text(t, m, 0);
    cat(t, "%");
    kt_r(232, 7, &VT16, t, K_TEXT);
    x1 = 232 - kw(&VT16, "100%") - 6 - kw(&VT16, "ORKESTRA") - 6;
    kt(x1 + 6, 7, &VT16, "ORKESTRA", K_ORKESTRA);
    w = x1 - x0;
    box(x0, 7, w, 10, K_PANEL, K_LINE, 1);
    fw = (w - 2) * m / 100;
    for (i = 0; i < fw; i++)
        cv_rect(x0 + 1 + i, 8, 1, 8, grad((uint32_t)i * 255u / (uint32_t)(fw > 1 ? fw - 1 : 1)));   /* across the fill */
    cv_rect(x0 + 1 + fw - 1, 2, 2, 20, K_TEXT);                  /* the marker, overhanging the track */
    cv_blit(0, y);
}

static const char *const KNOB_NAME[2][4] = {{"BRIGHT", "VIBRATO", "ATTACK", "MORPH"},
                                            {"TUNE", "DECAY", "SNAP", "MORPH"}};

static void knob_cell(uint32_t k)
{
    char t[8], id[4] = "K1";
    int32_t v = k == 3u ? set.morph[set.inst] : set.knob[set.inst][k];
    cv_begin(54, 98, K_GROUND);
    box(0, 0, 54, 98, K_PANEL, K_LINE, 1);
    num_text(t, v, 0);
    gauge((54 - KG_SIZE) / 2, 10, v, k == 3u ? K_ORKESTRA : K_TEXT, t);
    id[1] = (char)('1' + k);
    kt_c(27, 56, &PX8, id, K_DIM);
    kt_c(27, 72, fit(KNOB_NAME[set.inst == KV_KIT][k], 50, 0), KNOB_NAME[set.inst == KV_KIT][k], K_TEXT);
    cv_blit(6 + k * 58u, 100);
}

static void play_footer(void)
{
    static const char *const H[] = {"HOME: BROWSE", "EDIT: MORE", "SEL: MAKAM", "OCT -/+"};
    footer(H, 4);
}

/* ------------------------------------------------------------------------------ the kit screen --- */
static void st_kit(void);

static void kit_header(void) { header("09 KIT", st_kit); }

/* a drum's name in the pad, centred, wrapped at its space when it is too wide */
static int32_t pad_name(int32_t cx, int32_t y, int32_t w, const char *s, uint16_t c)
{
    char a[16], *sp;
    uint32_t i;
    if (kw(&VT16, s) <= w || !k_strchr(s, ' ')) {
        kt_c(cx, y, kw(&VT16, s) <= w ? &VT16 : &VTC, s, c);
        return y + 13;
    }
    for (i = 0; s[i] && i < sizeof a - 1u; i++)
        a[i] = s[i];
    a[i] = 0;
    sp = (char *)k_strchr(a, ' ');
    *sp = 0;
    kt_c(cx, y, fit(a, w, 0), a, c);
    kt_c(cx, y + 12, fit(sp + 1, w, 0), sp + 1, c);
    return y + 25;
}

static void kit_pad(uint32_t p)
{
    const kpad_t *pd = kv_pad_info(p);
    int hit = ui.pad_flash[p] != 0;
    int32_t y;
    cv_begin(55, 86, K_GROUND);
    box(0, 0, 55, 86, hit ? K_SELECTED : K_PANEL, hit ? K_TEXT : K_LINE, hit ? 2 : 1);
    kt(6, 7, &PX8, pd->key, K_DIM);
    y = pad_name(28, 26, 49, pd->halk, K_HALK);
    pad_name(28, y + 6, 49, pd->ork, K_ORKESTRA);
    cv_blit(4 + (p % 4u) * 59u, p < 4u ? 34u : 126u);
}

static void kit_footer(void)
{
    static const char *const H[] = {"K1: TUNE", "K2: DECAY", "K3: SNAP", "K4: MORPH"};
    footer(H, 4);
}

/* -------------------------------------------------------------------------------- the browser --- */
static void st_browse(void)
{
    int32_t x = 232 - kw(&VT16, "HALK / ORKESTRA");
    x = kt(x, 6, &VT16, "HALK", K_HALK);
    x = kt(x, 6, &VT16, " / ", K_DIM);
    kt(x, 6, &VT16, "ORKESTRA", K_ORKESTRA);
}

static void browse_row(uint32_t i)
{
    char t[4];
    int sel = i == ui.sel;
    const char *h = i < KV_MELODIC ? kv_info(i)->halk : kv_kit()->halk;
    const char *o = i < KV_MELODIC ? kv_info(i)->ork : kv_kit()->ork;
    const char *tag = i < KV_MELODIC ? (kv_info(i)->mode == KMODE_MONO ? "MONO" : "POLY") : "DRUM";
    cv_begin(240, 20, K_GROUND);
    if (sel)
        box(4, 0, 232, 20, K_SELECTED, K_TEXT, 2);
    num_text(t, (int32_t)i + 1, 2);
    kt(10, 5, &VT16, t, K_DIM);
    kt(30, 5, &VT16, h, K_HALK);
    kt(94, 5, &VT16, o, K_ORKESTRA);
    kt_r(229, 5, &VT16, tag, K_DIM);
    cv_blit(0, 32 + i * 20u);
}

static void browse_footer(void)
{
    static const char *const H[] = {"K1: SCROLL", "KEY: AUDITION", "HOME: SELECT"};
    footer(H, 3);
}

/* --------------------------------------------------------------------------- the morph overlay --- */
static const char *ovl_name(int ork)
{
    if (set.inst == KV_KIT)
        return ork ? kv_kit()->ork : kv_kit()->halk;
    return ork ? kv_info(set.inst)->ork : kv_info(set.inst)->halk;
}

static void ovl_header(void)
{
    int xf = set.inst == KV_KIT || kv_info(set.inst)->crossfade;
    cv_begin(240, 20, K_GROUND);
    kt(10, 7, &PX8, "K4 MORPH", K_DIM);
    kt_r(230, 5, &VT16, xf ? "CROSSFADE: ON" : "CROSSFADE: OFF", K_DIM);
    cv_blit(0, 8);
}

/* the two names; each box as bright as its end of the morph (Halk 100 -> 40 %, Orkestra 40 -> 100 %) */
static void ovl_boxes(void)
{
    int32_t m = set.morph[set.inst], k;
    cv_begin(240, 64, K_GROUND);
    for (k = 0; k < 2; k++) {
        uint32_t op = (uint32_t)(k ? 102 + m * 153 / 100 : 255 - m * 153 / 100);   /* 0.4 .. 1 of 255 */
        uint16_t edge = mix565(K_GROUND, k ? K_ORKESTRA : K_HALK, op), txt = mix565(K_GROUND, K_TEXT, op);
        int32_t x = k ? 123 : 10;
        const char *nm = ovl_name(k);
        const kfont_t *f = fit(nm, 95, 1);
        outline(x, 0, 107, 64, 1, edge);
        if (k) {
            kt_r(x + 101, 9, &PX8, "ORKESTRA", edge);
            kt_r(x + 101, 30, f, nm, txt);
        } else {
            kt(x + 6, 9, &PX8, "HALK", edge);
            kt(x + 6, 30, f, nm, txt);
        }
    }
    cv_blit(0, 36);
}

static void ovl_pct(void)
{
    char t[8];
    int32_t w;
    num_text(t, set.morph[set.inst], 0);
    w = kw(&PX32, t) + 4 + kw(&VT20, "%");
    cv_begin(240, 24, K_GROUND);
    kt(kt(120 - w / 2, 2, &PX32, t, K_TEXT) + 4, 11, &VT20, "%", K_DIM);
    cv_blit(0, 114);
}

static void ovl_meter(void)
{
    int32_t m = set.morph[set.inst], i;
    cv_begin(240, 24, K_GROUND);
    for (i = 0; i < 20; i++) {
        int on = (2 * i + 1) * 100 <= m * 40;                 /* the segment's middle at or below the morph */
        cv_rect(11 + i * 11, 0, 9, 24, on ? grad((uint32_t)i * 255u / 19u) : K_SELECTED);
    }
    cv_blit(0, 150);
}

static void ovl_caption(void)
{
    const char *const *cap = set.inst == KV_KIT ? kv_kit()->cap : kv_info(set.inst)->cap;
    char a[24] = "0 ", b[24] = "50 ", c[24] = "100 ";
    cat(a, cap[0]);
    cat(b, cap[1]);
    cat(c, cap[2]);
    cv_begin(240, 18, K_GROUND);
    kt(11, 4, &VT16, a, K_DIM);
    kt_c(120, 4, &VT16, b, K_DIM);
    kt_r(229, 4, &VT16, c, K_DIM);
    cv_blit(0, 188);
}

/* ------------------------------------------------------------------------------ the demo screen --- */
/* UI_SPEC.md 6: stripe; header DEMO - ULVI | 160 BPM  4/4; four lane rows (lane, Halk, Orkestra, activity);
 * the morph bar; the song's progress with BAR nn:b; footer hints. */
#define DEMO_ROW_Y(i) (34 + (int32_t)(i) * 22)
#define DEMO_MORPH_Y 128
#define DEMO_PROG_Y 160

static void st_demo(void);

static void demo_header(void) { header(ui.hdr_label, st_demo); }

static void demo_row(uint32_t i)         /* the lane's names; its activity block is its own region */
{
    const ksong_t *s = pl_song();
    cv_begin(212, 20, K_GROUND);
    if (s && i < s->nlanes) {
        const ksong_lane_t *ln = &s->lane[i];
        const char *h = ln->inst < KV_MELODIC ? kv_info(ln->inst)->halk : kv_kit()->halk;
        const char *o = ln->inst < KV_MELODIC ? kv_info(ln->inst)->ork : kv_kit()->ork;
        kt(10, 5, &VT16, ln->name, K_DIM);
        kt(62, 5, &VT16, h, K_HALK);
        kt(114, 5, fit(o, 96, 0), o, K_ORKESTRA);
    } else if (!s && i == 1u) {
        kt_c(120, 5, &PX16, "NO SONG", K_TEXT);
    } else if (!s && i == 2u) {
        kt_c(120, 5, &VT16, "run tools/midi2song.py", K_DIM);
    }
    cv_blit(0, DEMO_ROW_Y(i));
}

static void demo_act(uint32_t i, uint32_t level)   /* the lane's activity: text colour at a note, fading */
{
    const ksong_t *s = pl_song();
    cv_begin(16, 20, K_GROUND);
    if (s && i < s->nlanes)
        box(2, 4, 12, 12, mix565(K_PANEL, K_TEXT, level), K_LINE, 1);
    cv_blit(214, DEMO_ROW_Y(i));
}

static void demo_prog(uint32_t tick, uint32_t length, uint32_t bar, uint32_t beat)
{
    char t[12];
    int32_t w = length ? (int32_t)(tick * 222u / length) : 0, x;      /* (a song under 19 M ticks) */
    cv_begin(240, 30, K_GROUND);
    box(8, 0, 224, 5, K_PANEL, K_LINE, 1);
    if (w > 0)
        cv_rect(9, 1, w, 3, K_TEXT);
    x = kt(8, 16, &PX8, "BAR", K_DIM) + 5;
    num_text(t, (int32_t)bar, 2);
    cat(t, ":");
    {
        char b[4];
        num_text(b, (int32_t)beat, 0);
        cat(t, b);
    }
    kt(x, 14, &VT16, t, K_TEXT);
    kt_c(120, 14, &VT16, pl.playing ? "PLAYING" : "STOPPED", pl.playing ? K_TEXT : K_DIM);
    kt_r(232, 14, &VT16, pl.loop ? "LOOP ON" : "LOOP OFF", K_DIM);
    cv_blit(0, DEMO_PROG_Y);
}

static void demo_footer(void)
{
    static const char *const H[] = {"PLAY: START", "EDIT: LOOP", "OCT: TEMPO", "HOME: BACK"};
    static const char *const S[] = {"PLAY: STOP", "EDIT: LOOP", "OCT: TEMPO", "HOME: BACK"};
    footer(pl.playing ? S : H, 4);
}

/* ----------------------------------------------------------------------------- the perde overlay --- */
/* UI_SPEC.md 8: over the knob cells while a key is held and K1 turns: the perde's name, its move in commas, and a
 * ruler of -9 .. +9 ticks with the marker */
static void perde_box(void)
{
    char name[16], t[12];
    int32_t deg, ed, x, i, cx;
    int black;
    if (ui.last_key < 0) {
        cv_begin(240, 98, K_GROUND);
        cv_blit(0, 100);
        return;
    }
    tn_key_degree(ui.key_semis[ui.last_key], &deg, &black);
    ed = *tn_edit_of(deg, black);
    tn_perde_name(tn_pos(deg, black) - ed, name);
    cv_begin(240, 98, K_GROUND);
    box(6, 0, 228, 98, K_PANEL, K_LINE, 1);
    kt(14, 9, &PX8, "PERDE", K_DIM);
    kt(14, 24, fit(name, 120, 1), name, K_TEXT);
    num_text(t, ed < 0 ? -ed : ed, 0);
    x = 226 - kw(&VT16, " KOMA");
    kt(x, 27, &VT16, " KOMA", K_DIM);
    {
        char v[14];
        v[0] = ed > 0 ? '+' : ed < 0 ? '-' : 0;
        v[1] = 0;
        cat(v, t);
        kt_r(x, 21, &PX16, v, ed ? K_ORKESTRA : K_TEXT);
    }
    for (i = -TN_EDIT_MAX; i <= TN_EDIT_MAX; i++) {           /* the ruler: 0 tallest, the bakiye (4) and 9 taller */
        int32_t a = i < 0 ? -i : i, h = a == 0 ? 16 : a == 4 || a == 9 ? 11 : 7;
        cx = 120 + i * 11;
        cv_rect(cx, 74 - h, 1, h, a == 0 ? K_TEXT : K_LINE);
    }
    cx = 120 + ed * 11;
    cv_rect(cx - 1, 52, 3, 24, K_ORKESTRA);                    /* the marker */
    kt_c(120 - 99, 80, &VTC, "-9", K_DIM);
    kt_c(120, 80, &VTC, "0", K_DIM);
    kt_c(120 + 99, 80, &VTC, "+9", K_DIM);
    cv_blit(0, 100);
}

/* --------------------------------------------------------------------------------- the Makam screen --- */
/* UI_SPEC.md 7: stripe; header MAKAM | the tuning mode; the makams as list rows on the left; on the right the karar,
 * the scale strip (the degrees from the karar as blocks spaced by their commas, the steps under them), the ahenk,
 * the drone and the perde edits; footer hints */
#define MK_X 100                         /* the right column */
static void st_makam(void);

static void makam_row(uint32_t i)
{
    char t[4];
    int sel = i == tn.makam;
    cv_begin(MK_X - 2, 18, K_GROUND);                          /* (10 rows of 18 px: 32 .. 212) */
    if (sel)
        box(4, 0, MK_X - 8, 18, K_SELECTED, K_TEXT, 2);
    num_text(t, (int32_t)i + 1, 2);
    kt(10, 4, &VT16, t, K_DIM);
    kt(30, 4, &VT16, TN_MAKAMS[i].name, sel ? K_TEXT : K_DIM);
    cv_blit(0, 32 + i * 18u);
}

static void makam_karar(void)
{
    char t[16];
    cv_begin(240 - MK_X, 44, K_GROUND);
    kt(6, 6, &PX8, tn_western() ? "KEYS" : "KARAR", K_DIM);
    if (tn_western()) {
        kt(6, 20, &VT20, "AS WRITTEN", K_HALK);
        cv_blit(MK_X, 32);
        return;
    }
    tn_karar_name(t);
    kt(6, 20, fit(t, 128, 1), t, K_HALK);
    cv_blit(MK_X, 32);
}

static void makam_strip(void)
{
    int32_t d, k0 = tn_pos(0, 0), x0 = 8, span = 120, prev = 0;
    cv_begin(240 - MK_X, 48, K_GROUND);
    kt(6, 2, &PX8, "STEPS", K_DIM);
    cv_rect(x0, 25, span + 4, 1, K_LINE);                      /* the track */
    if (tn_western()) {                  /* twelve equal semitones */
        for (d = 0; d <= 12; d++)
            cv_rect(x0 + 2 + d * span / 12 - 2, 18, 5, 15, d == 0 || d == 12 ? K_HALK : K_TEXT);
        kt_c(x0 + 2 + span / 2, 38, &VTC, "12 EQUAL SEMITONES", K_DIM);
        cv_blit(MK_X, 78);
        return;
    }
    for (d = 0; d <= 7; d++) {
        int32_t c = tn_pos(d, 0) - k0, x = x0 + 2 + c * span / 53;
        uint16_t col = d == 0 || d == 7 ? K_HALK : *tn_edit_of(d, 0) ? K_ORKESTRA : K_TEXT;
        cv_rect(x - 2, 18, 5, 15, col);
        if (d) {                         /* the step, under the gap */
            char t[4];
            num_text(t, c - (tn_pos(d - 1, 0) - k0), 0);
            kt_c((x + prev) / 2 + 1, 38, &VTC, t, K_DIM);
        }
        prev = x;
    }
    cv_blit(MK_X, 78);
}

static void makam_info(void)
{
    char t[24], n[8];
    int32_t y;
    cv_begin(240 - MK_X, 88, K_GROUND);
    kt(6, 4, &VT16, "AHENK", K_DIM);
    t[0] = 0;
    if (!tn.ahenk_c && !tn.ahenk_s) {
        cat(t, "0");
    } else {
        if (tn.ahenk_c) {
            num_text(n, tn.ahenk_c, 0);
            cat(t, tn.ahenk_c > 0 ? "+" : "");
            cat(t, n);
            cat(t, " KOMA ");
        }
        if (tn.ahenk_s) {
            num_text(n, tn.ahenk_s, 0);
            cat(t, tn.ahenk_s > 0 ? "+" : "");
            cat(t, n);
            cat(t, " ST");
        }
    }
    kt_r(132, 4, fit(t, 80, 0), t, K_TEXT);
    y = 26;
    kt(6, y, &VT16, "DRONE", K_DIM);
    if (tn.drone) {
        t[0] = 0;
        cat(t, kv_info(tn.drone_inst % KV_MELODIC)->halk);
        cat(t, tn.drone5 ? " +5 " : " ");
        num_text(n, tn.drone_lvl, 0);
        cat(t, n);
        cat(t, "%");
        kt_r(132, y, fit(t, 80, 0), t, K_ORKESTRA);
    } else {
        kt_r(132, y, &VT16, "OFF", K_DIM);
    }
    y = 48;
    kt(6, y, &VT16, "PERDE", K_DIM);
    if (tn_western()) {
        kt_r(132, y, &VT16, "12-TET", K_DIM);
    } else if (tn_edits()) {
        num_text(t, (int32_t)tn_edits(), 0);
        cat(t, " EDITED");
        kt_r(132, y, &VT16, t, K_ORKESTRA);
    } else {
        kt_r(132, y, &VT16, "AS AEU", K_DIM);
    }
    cv_blit(MK_X, 128);
}

static void makam_footer(void)
{
    static const char *const H[] = {"K1: MAKAM", "K2/3: KARAR", "FX: DRONE", "SEL: BACK"};
    footer(H, 4);
}

/* ---------------------------------------------------------------------------- the Sequencer screen --- */
/* UI_SPEC.md 9: stripe; header USUL - AKSAK 9/8 2+2+2+3 | 240 BPM  P01; the playhead strip; four track rows (the
 * track's instrument, halk and orkestra, then the cycle's steps grouped by the usul: a gap between groups, a long
 * beat's steps wider as they sound); two info lines; footer hints by focus */
#define SQ_GRID_X 58
#define SQ_GRID_W 178
#define SQ_ROW_Y(tr) (40 + (int32_t)(tr) * 32)
#define SQ_INFO_Y 170
static void st_seq(void);

/* the x of step s (0..n) in the shown cycle: its time, groups apart */
static int32_t sq_cell_x(const sq_pat_t *p, uint32_t s)
{
    const sq_usul_t *u = &SQ_USULS[p->usul];
    uint32_t g, i = 0, t = 0, gap = 0, gs, k, len, total = 0;
    int32_t w;
    for (g = 0; g < u->ngroups; g++) {
        gs = u->groups[g];
        total += gs == 3u ? gs * SQ_PPB - SQ_PPB * p->feel / 200u : gs * SQ_PPB;
    }
    w = SQ_GRID_W - 6 * (int32_t)(u->ngroups - 1u);
    for (g = 0; g < u->ngroups; g++) {
        gs = u->groups[g];
        len = gs == 3u ? gs * SQ_PPB - SQ_PPB * p->feel / 200u : gs * SQ_PPB;
        for (k = 0; k < gs; k++, i++)
            if (i == s)
                return SQ_GRID_X + (int32_t)gap + (int32_t)((t + len * k / gs) * (uint32_t)w / total);
        t += len;
        gap += 6u;
    }
    return SQ_GRID_X + SQ_GRID_W + 6;
}

static void kt_clip(int32_t x, int32_t y, const kfont_t *f, const char *s, uint16_t c, int32_t w)
{                                        /* the text, cut to w pixels */
    char t[24];
    int n = 0;
    while (s[n] && n < 23) {
        t[n] = s[n];
        n++;
    }
    t[n] = 0;
    while (n > 1 && kw(f, t) > w)
        t[--n] = 0;
    kt(x, y, f, t, c);
}

static const char PAD_LETTER[KV_PADS] = {'D', 'T', 'D', 'T', 'K', 'F', 'Z', 'Z'};

static void sq_deg_text(char *t, int32_t deg, int black)   /* 1..7 from the karar, ' above, , below; # alternate */
{
    int32_t o = deg >= 0 ? deg / 7 : -((6 - deg) / 7), d = deg - o * 7;
    int n = 0;
    t[n++] = (char)('1' + d);
    if (black)
        t[n++] = '#';
    while (o > 0 && n < 5) {
        t[n++] = '\'';
        o--;
    }
    while (o < 0 && n < 5) {
        t[n++] = ',';
        o++;
    }
    t[n] = 0;
}

static void seq_row(uint32_t tr)
{
    const sq_pat_t *p = &sq_pats[sqe.view_pat];
    const sq_usul_t *u = &SQ_USULS[p->usul];
    uint32_t s, n = u->num, cyc = sqe.view_cyc, voice;
    int32_t y0 = 0, h = 28;
    cv_begin(240, 30, K_GROUND);
    if (tr == sqe.track)
        cv_rect(0, 2, 3, 26, K_HALK);                          /* the track being recorded / edited */
    if (tr == TR_PERC) {
        kt(6, 4, &VT16, p->drum == SQ_DAVUL ? "DAVUL" : "DARBUKA", K_HALK);
        kt(6, 17, &VTC, p->custom ? "PERKUSYON" : "USUL", K_ORKESTRA);
    } else {
        const kinst_t *in = kv_info(p->inst[tr - 1u] % KV_MELODIC);
        kt_clip(6, 4, &VT16, in->halk, K_HALK, SQ_GRID_X - 12);
        kt_clip(6, 17, &VTC, in->ork, K_ORKESTRA, SQ_GRID_X - 12);
    }
    for (s = 0; s < n; s++) {
        int32_t x = sq_cell_x(p, s), w = sq_cell_x(p, s + 1u) - x - 1;
        uint32_t ps = cyc * n + s;
        int cur = sqe.focus == SF_STEP && tr == sqe.track && ps == sqe.cursor;
        if (s + 1u == n)
            w = SQ_GRID_X + SQ_GRID_W - x;
        box(x, y0 + 1, w, h, K_PANEL, cur ? K_TEXT : K_LINE, cur ? 2 : 1);
        if (tr == TR_PERC) {
            char t[3] = {0, 0, 0};
            uint32_t a, b, strong;
            if (p->custom) {
                a = p->perc[ps][0];
                b = p->perc[ps][1];
                strong = p->pvel[ps] >= 100u;
                t[0] = a ? PAD_LETTER[(a - 1u) % KV_PADS] : 0;
                t[1] = b ? (char)(PAD_LETTER[(b - 1u) % KV_PADS] + 32) : 0;
            } else {
                const uint8_t *st = u->pat[p->var % 3u][s];
                a = st[0] & 7u;
                b = st[1] & 7u;
                strong = st[0] >> 3 & 1u;
                t[0] = a ? SQ_STROKES[a - 1u] : 0;
                t[1] = b ? (char)(SQ_STROKES[b - 1u] + 32) : 0;
                if (!a && b) {
                    t[0] = t[1];
                    t[1] = 0;
                }
            }
            if (t[0])
                kt_c(x + w / 2, y0 + 10, kw(&VT16, t) <= w - 2 ? &VT16 : &VTC, t, strong ? K_TEXT : K_DIM);
        } else {
            for (voice = 0; voice < (tr == TR_SECTION ? 2u : 1u); voice++) {
                uint32_t v = tr == TR_LEAD ? V_LEAD : tr == TR_BASS ? V_BASS : V_SEC1 + voice, k;
                int32_t vy = tr == TR_SECTION ? y0 + 2 + (int32_t)voice * 13 : y0 + 2, vh = tr == TR_SECTION ? 12 : 26;
                const sq_note_t *nt = &p->note[v][ps];
                if (nt->len) {                                 /* a note starts here */
                    char t[8];
                    sq_deg_text(t, nt->deg, nt->cb >> 5 & 1u);
                    cv_rect(x + 1, vy, w - 2, vh, K_SELECTED);
                    kt_c(x + w / 2, vy + vh / 2 - 4, &VTC, t, nt->velg >> 7 ? K_ORKESTRA : K_TEXT);
                } else {                                       /* held from an earlier step: a bar */
                    for (k = 1; k <= ps && k <= SQ_MAXSTEPS; k++) {
                        const sq_note_t *q = &p->note[v][ps - k];
                        if (q->len) {
                            if (q->len > k)
                                cv_rect(x + 1, vy + vh / 2 - 1, w - 2, 3, K_LINE);
                            break;
                        }
                    }
                }
            }
        }
    }
    cv_blit(0, SQ_ROW_Y(tr));
}

static void seq_playhead(void)           /* the step playing, a bar above the grid */
{
    const sq_pat_t *p = &sq_pats[sqe.view_pat];
    cv_begin(240, 6, K_GROUND);
    if (sqe.head >= 0) {
        int32_t x = sq_cell_x(p, (uint32_t)sqe.head), x1 = sqe.head + 1 >= (int32_t)SQ_USULS[p->usul].num
                                                               ? SQ_GRID_X + SQ_GRID_W : sq_cell_x(p, (uint32_t)sqe.head + 1u) - 1;
        cv_rect(x, 1, x1 - x, 4, K_TEXT);
    }
    cv_blit(0, 32);
}

static void seq_info(void)
{
    const sq_pat_t *p = &sq_pats[sqe.view_pat];
    char a[48], t[12];
    cv_begin(240, 44, K_GROUND);
    a[0] = 0;
    cat(a, "CYCLE ");
    num_text(t, (int32_t)sqe.view_cyc + 1, 0);
    cat(a, t);
    cat(a, "/");
    num_text(t, p->cycles, 0);
    cat(a, t);
    cat(a, "  VAR ");
    num_text(t, p->var, 0);
    cat(a, p->var ? t : "-");
    cat(a, "  FEEL ");
    num_text(t, p->feel, 0);
    cat(a, t);
    kt(8, 4, &VT16, a, K_DIM);
    if (sqe.rec)
        kt_r(232, 4, &PX16, "REC", K_HALK);
    a[0] = 0;
    if (sqe.focus == SF_STEP) {
        const sq_note_t *nt = sqe.track == TR_PERC ? 0
                              : &p->note[sqe.track == TR_LEAD ? V_LEAD : sqe.track == TR_BASS ? V_BASS : V_SEC1][sqe.cursor];
        cat(a, "STEP ");
        num_text(t, (int32_t)sqe.cursor + 1, 2);
        cat(a, t);
        if (nt && nt->len) {
            cat(a, "  LEN ");
            num_text(t, nt->len, 0);
            cat(a, t);
            cat(a, "  VEL ");
            num_text(t, nt->velg & 127u, 0);
            cat(a, t);
            if (nt->velg >> 7)
                cat(a, "  GLIDE");
        } else if (!nt && p->custom && p->perc[sqe.cursor][0]) {
            cat(a, "  VEL ");
            num_text(t, p->pvel[sqe.cursor], 0);
            cat(a, t);
            if (p->perc[sqe.cursor][1])
                cat(a, "  DOUBLE");
        }
    } else if (sqe.focus == SF_CHAIN) {
        uint32_t i;
        cat(a, "CHAIN");
        for (i = 0; i < 7u; i++) {
            uint32_t slot = sqe.chain_slot < 7u ? i : sqe.chain_slot - 6u + i;
            cat(a, slot == sqe.chain_slot ? " [" : " ");
            if (sq_g.chain[slot]) {
                num_text(t, sq_g.chain[slot], 2);
                cat(a, t);
            } else {
                cat(a, "--");
            }
            if (slot == sqe.chain_slot)
                cat(a, "]");
            if (!sq_g.chain[slot] && slot >= sqe.chain_slot)
                break;
        }
        cat(a, sq_g.loop ? "  LOOP" : "  ONCE");
    } else {
        static const char *const TRN[SQ_NTR] = {"PERC", "LEAD", "SECTION", "BASS"};
        cat(a, "TRACK ");
        cat(a, TRN[sqe.track]);
        cat(a, sq_g.quant ? "  QUANT ON" : "  QUANT OFF");
        cat(a, sq_g.loop ? "  LOOP" : "  ONCE");
    }
    kt(8, 24, fit(a, 224, 0), a, K_TEXT);
    cv_blit(0, SQ_INFO_Y);
}

static void seq_footer(void)
{
    static const char *const P[] = {"PLAY", "REC", "FX: USUL", "SELECT: PATT"};
    static const char *const Q[] = {"PLAY: STOP", "REC", "FX: USUL", "SELECT: PATT"};
    static const char *const S[] = {"KEY: NOTE", "K1-3: LEN VEL GL", "REC: DEL"};
    static const char *const C[] = {"SELECT: SLOT", "PRESET: PATT", "K1: LOOP"};
    if (sqe.focus == SF_STEP)
        footer(S, 3);
    else if (sqe.focus == SF_CHAIN)
        footer(C, 3);
    else
        footer(sq.playing ? Q : P, 4);
}

/* ---------------------------------------------------------------------------- the usul picker --- */
/* UI_SPEC.md 10: list rows: name, meter, grouping, and the groups as blocks (a long beat wider, in halk) */
static void usul_row(uint32_t i)
{
    const sq_usul_t *u = &SQ_USULS[i];
    char t[16], m[8];
    uint32_t g;
    int32_t x = 176;
    int sel = i == sqe.usul_sel;
    cv_begin(240, 15, K_GROUND);
    if (sel)
        box(2, 0, 236, 15, K_SELECTED, K_TEXT, 1);
    kt(8, 3, &VT16, u->name, sel ? K_TEXT : K_DIM);
    num_text(m, u->num, 0);
    cat(m, "/");
    num_text(t, u->den, 0);
    cat(m, t);
    kt(96, 3, &VT16, m, K_TEXT);
    t[0] = 0;
    for (g = 0; g < u->ngroups; g++) {
        char d[2] = {(char)('0' + u->groups[g]), 0};
        if (g)
            cat(t, "+");
        cat(t, d);
    }
    kt(126, 4, &VTC, t, K_DIM);
    for (g = 0; g < u->ngroups; g++) {
        int32_t w = u->groups[g] == 3u ? 15 : 10;
        cv_rect(x, 4, w, 7, u->groups[g] == 3u ? K_HALK : K_TEXT);
        x += w + 2;
    }
    cv_blit(0, 32 + i * 15u);
}

static void usul_footer(void)
{
    static const char *const H[] = {"K1: USUL", "FX: OK", "HOME: BACK"};
    footer(H, 3);
}

/* ------------------------------------------------------------------------------ Davul-Zurna --- */
/* UI_SPEC.md 11: the two names big (ZURNA in halk, DAVUL in orkestra), a block that flashes at each davul stroke,
 * the usul and its beats (the step playing lit), the tempo, the variation and the fill */
static void dz_names(void)
{
    cv_begin(240, 64, K_GROUND);
    outline(8, 0, 108, 64, 1, K_HALK);
    kt(14, 8, &PX8, "KEYS", K_DIM);
    kt_c(62, 28, &PX24, "ZURNA", K_HALK);
    outline(124, 0, 108, 64, 1, K_ORKESTRA);
    kt(130, 8, &PX8, "USUL", K_DIM);
    kt_c(170, 28, &PX24, "DAVUL", K_ORKESTRA);
    cv_blit(0, 34);
}

static void dz_flash(uint32_t level)     /* the stroke block, in the DAVUL box */
{
    cv_begin(16, 16, K_GROUND);
    box(0, 0, 16, 16, mix565(K_PANEL, K_ORKESTRA, level), K_LINE, 1);
    cv_blit(210, 38);
}

static void dz_usul(void)
{
    const sq_pat_t *p = &sq_pats[SQ_DZ];
    const sq_usul_t *u = &SQ_USULS[p->usul];
    char t[24], m[8];
    uint32_t s;
    cv_begin(240, 56, K_GROUND);
    t[0] = 0;
    cat(t, u->name);
    cat(t, " ");
    num_text(m, u->num, 0);
    cat(t, m);
    cat(t, "/");
    num_text(m, u->den, 0);
    cat(t, m);
    kt(8, 4, &VT20, t, K_TEXT);
    for (s = 0; s < u->num; s++) {           /* the beats, as on the sequencer's grid, 8 .. 232 */
        int32_t x = 8 + (sq_cell_x(p, s) - SQ_GRID_X) * 224 / SQ_GRID_W;
        int32_t x1 = s + 1u < u->num ? 8 + (sq_cell_x(p, s + 1u) - SQ_GRID_X) * 224 / SQ_GRID_W - 2 : 232;
        int lit = (int32_t)s == dz.head;
        box(x, 30, x1 - x, 18, lit ? K_TEXT : K_PANEL, K_LINE, 1);
        {
            const uint8_t *st = u->pat[sq.fill_now && sq.pat == SQ_DZ ? 3u : p->var % 3u][s];
            if (st[0] & 7u) {
                char c[2] = {SQ_STROKES[(st[0] & 7u) - 1u], 0};
                kt_c((x + x1) / 2, 35, &VTC, c, lit ? K_GROUND : st[0] >> 3 & 1u ? K_TEXT : K_DIM);
            }
        }
    }
    cv_blit(0, 102);
}

static void dz_info(void)
{
    const sq_pat_t *p = &sq_pats[SQ_DZ];
    char t[16];
    uint32_t v;
    cv_begin(240, 56, K_GROUND);
    num_text(t, (int32_t)(sq.playing && sq.pat == SQ_DZ ? (sq.bpm_shown + 50u) / 100u : p->bpm), 0);
    kt(8, 6, &PX24, t, K_TEXT);
    kt(8 + kw(&PX24, t) + 6, 14, &VT16, "BPM", K_DIM);
    kt(120, 4, &PX8, "VARIATION", K_DIM);
    for (v = 0; v < 3u; v++) {
        static const char *const VN[3] = {"BASE", "V1", "V2"};
        int on = p->var == v;
        box(120 + (int32_t)v * 38, 16, 34, 16, on ? K_SELECTED : K_PANEL, on ? K_TEXT : K_LINE, 1);
        kt_c(137 + (int32_t)v * 38, 20, &VTC, VN[v], on ? K_TEXT : K_DIM);
    }
    {
        int fill = sq.fill_req || (sq.fill_now && sq.pat == SQ_DZ);
        box(120, 36, 72, 16, fill ? K_SELECTED : K_PANEL, fill ? K_ORKESTRA : K_LINE, 1);
        kt_c(156, 40, &VTC, "FILL", fill ? K_ORKESTRA : K_DIM);
    }
    if (tn.drone)
        kt(198, 40, &PX8, "MEY", K_ORKESTRA);
    kt(8, 38, &VT16, sq.playing && sq.pat == SQ_DZ ? "PLAYING" : "STOPPED", sq.playing ? K_TEXT : K_DIM);
    cv_blit(0, 160);
}

static void dz_footer(void)
{
    static const char *const H[] = {"SELECT: USUL", "PRESET: BPM", "K1: VAR", "K2: FILL"};
    footer(H, 4);
}
