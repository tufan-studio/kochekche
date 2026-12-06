/* SPDX-License-Identifier: GPL-3.0-only */
/* Kochekche: Erkin harmony, Phase 5. Part of app.c's unity build, after seq.c. Named for Ulvi Cemal Erkin, whose
 * orchestral writing (Kochekche, 1943) harmonises makam melodies in fourths and fifths.
 *
 * The player plays one melody (the keys, or the sequencer's LEAD track when no key is held); this adds 2 or 3 notes
 * below it, on the harmony part (7, priority 0: the first to give a voice up). Every note is a makam degree through
 * the tuning layer (tn_cell), so it sounds in the makam, in 12-TET, or gliding between them (FOLLOW), as the melody.
 *
 * Modes: DRONE+5 (the karar and the guchlu, held), QUARTAL (a stack of in-scale fourths and fifths under the melody,
 * the default), TRIADS (thirds: for 12-TET), AUTO (each voice QUARTAL on the Halk side, TRIADS on the Orkestra side,
 * the voices crossing over one by one as K4 passes 40, 50 and 60 %). Rules: the chord rests on the karar and the
 * guchlu where it can, and stays put while the melody does not clash with it; a colour degree (Segah, Evich: the
 * makam table's) or an alternate in the melody keeps the chord; a change moves each voice the least it can.
 * Style SUSTAIN (held; a plucked instrument strikes the voices that move, a sustained one glides them) or ARP (the
 * chord broken on the usul's grid: a group's first step the lowest note, then upwards, so 2+2+2+3 dances in 9/8).
 * Rate: a change per melody note, per beat (a group of the usul) or per cycle.
 *
 * Audio side only: the main loop's keys arrive by clock.c's queue; the sequencer calls in directly. */

enum { HM_OFF, HM_DRONE5, HM_QUARTAL, HM_TRIADS, HM_AUTO, HM_NMODE };
enum { HS_SUSTAIN, HS_ARP, HS_N };
enum { HR_NOTE, HR_BEAT, HR_CYCLE, HR_N };
static const char *const HM_NAME[HM_NMODE] = {"OFF", "DRONE+5", "QUARTAL", "TRIADS", "AUTO"};
static const char *const HM_BADGE[HM_NMODE] = {"OFF", "DRN", "QRT", "TRI", "AUTO"};
static const char *const HS_NAME[HS_N] = {"SUSTAIN", "ARP"};
static const char *const HR_NAME[HR_N] = {"NOTE", "BEAT", "CYCLE"};
#define HM_MAXV 3
#define HM_NOFF 8
#define HARM_PART_R 7u                   /* (app.c's HARM_PART) */
static volatile uint8_t hm_inst_now = 4; /* the harmony's instrument now (KANUN; the main loop sets it) */

static struct {
    /* the settings (the main loop's) */
    volatile uint8_t mode, voices, style, rate;
    volatile int32_t morph;              /* 0..1000: AUTO's crossover (the sounding morph) */
    volatile uint8_t free_usul, free_feel;   /* the grid when the sequencer is not playing (its shown pattern) */
    volatile uint16_t free_bpm;
    /* the melody */
    uint8_t mel_on, msrc, mblack, pend;
    int32_t mdeg;
    uint32_t rel_at;                     /* the harmony's release (samples), after the melody stopped */
    /* the chord: degrees, high to low, and what sounds */
    int32_t ch[HM_MAXV];
    uint8_t nch, mode_used;
    uint8_t sid[HM_MAXV];                /* a sustained voice's note id (0: none) */
    int32_t sdeg[HM_MAXV];
    uint8_t tri_on[HM_MAXV];             /* AUTO: each voice on its triad side */
    uint8_t idn;
    struct { uint32_t t; uint8_t id; } off[HM_NOFF];
    uint32_t noff;
    /* the free grid */
    uint64_t pos, step;
    uint32_t step_bpm, start[SQ_USTEPS + 1];
    uint8_t n, st, gusul;
    /* readouts (the Harmony screen, tests) */
    volatile int32_t show[HM_MAXV];
    volatile uint8_t show_n, show_mel_on;
    volatile int32_t show_mel;
    volatile uint32_t changes, notes, colour_kept, steps;
} hm = {.mode = HM_QUARTAL, .voices = 3, .style = HS_SUSTAIN, .rate = HR_NOTE};

static int32_t hm_mod7(int32_t d) { return (d % 7 + 7) % 7; }
static const tn_makam_t *hm_mk(void) { return &TN_MAKAMS[tn.makam % TN_NMAKAM]; }
static int hm_struct(int32_t d) { return hm_mod7(d) == 0 || hm_mod7(d) == hm_mk()->guchlu; }
static int hm_colour(int32_t d, int black)
{
    if (black)
        return 1;
    return !hm_struct(d) && (hm_mk()->colour >> hm_mod7(d) & 1u);
}
static int32_t hm_iv(int32_t hi, int32_t lo) { return tn_pos(hi, 0) - tn_pos(lo, 0); }   /* commas */
static int32_t hm_perfect(int32_t iv)    /* how far from a fourth or a fifth (commas), or 99 */
{
    int32_t a = iv - 22 < 0 ? 22 - iv : iv - 22, b = iv - 31 < 0 ? 31 - iv : iv - 31;
    a = a < b ? a : b;
    return a <= 2 ? a : 99;
}
static int hm_clash(int32_t mel, int32_t d)   /* a second or a seventh against the melody */
{
    int32_t iv = (tn_pos(mel, 0) - tn_pos(d, 0)) % 53;
    iv = iv < 0 ? iv + 53 : iv;
    return (iv >= 2 && iv <= 7) || (iv >= 46 && iv <= 51);
}
static int32_t hm_motion(const int32_t *c, uint32_t n)   /* degrees the voices move from the chord now */
{
    uint32_t i;
    int32_t m = 0;
    if (!hm.nch)
        return 0;
    for (i = 0; i < n && i < hm.nch; i++)
        m += c[i] > hm.ch[i] ? c[i] - hm.ch[i] : hm.ch[i] - c[i];
    return m;
}
static int32_t hm_place(int32_t cls, int32_t below)   /* the highest degree of class cls under below */
{
    int32_t d = below - 1;
    while (hm_mod7(d) != hm_mod7(cls))
        d--;
    return d;
}
static void hm_sort(int32_t *c, uint32_t n)   /* high to low */
{
    uint32_t i, j;
    for (i = 0; i < n; i++)
        for (j = i + 1u; j < n; j++)
            if (c[j] > c[i]) {
                int32_t t = c[i];
                c[i] = c[j];
                c[j] = t;
            }
}

/* the best quartal chord under melody degree m: the in-scale fourth or fifth below it, and so on down */
static int hm_quartal(int32_t m, uint32_t nv, int32_t *out)
{
    static const int8_t STEPS[2] = {3, 4};
    int32_t best = 1 << 30, c[HM_MAXV];
    uint32_t a, b, e, i;
    int found = 0;
    for (a = 0; a < 2u; a++)
        for (b = 0; b < 2u; b++)
            for (e = 0; e < (nv > 2u ? 2u : 1u); e++) {
                int32_t cost = 0, ok = 1;
                c[0] = m - STEPS[a];
                c[1] = c[0] - STEPS[b];
                c[2] = c[1] - STEPS[e];
                cost += hm_perfect(hm_iv(m, c[0])) * 2;
                for (i = 1; i < nv; i++)
                    cost += hm_perfect(hm_iv(c[i - 1u], c[i])) * 2;
                if (cost >= 99)
                    ok = 0;
                if (!hm_struct(c[nv - 1u]))
                    cost += 6;           /* the bass on the karar or the guchlu, where it can */
                for (i = 0; i < nv; i++)
                    cost += hm_colour(c[i], 0) ? 5 : 0;
                cost += hm_motion(c, nv) * 2;
                if (ok && cost < best) {
                    best = cost;
                    for (i = 0; i < nv; i++)
                        out[i] = c[i];
                    found = 1;
                }
            }
    return found;
}

/* the best triad with the melody in it (thirds of 12..18 commas, a fifth of 29..33): its other two tones nearest
 * under the melody, the third voice the root below them */
static int hm_triad(int32_t m, uint32_t nv, int32_t *out)
{
    int32_t best = 1 << 30, c[HM_MAXV];
    uint32_t k, i;
    int found = 0;
    for (k = 0; k < 3u; k++) {
        int32_t r = m - 2 * (int32_t)k, o[2], n = 0, cost = 0, i3 = hm_iv(r + 2, r), i5 = hm_iv(r + 4, r);
        int32_t i35 = hm_iv(r + 4, r + 2), t;
        if (i3 < 12 || i3 > 18 || i35 < 12 || i35 > 18 || i5 < 29 || i5 > 33)
            continue;
        for (t = 0; t < 3; t++)
            if (hm_mod7(r + 2 * t) != hm_mod7(m) && n < 2)
                o[n++] = r + 2 * t;
        c[0] = hm_place(o[0], m);
        c[1] = hm_place(o[1], m);
        hm_sort(c, 2);
        c[2] = hm_place(r, c[1]);
        if (!hm_struct(r))
            cost += 3;
        cost += hm_motion(c, nv) * 2;
        if (cost < best) {
            best = cost;
            for (i = 0; i < nv; i++)
                out[i] = c[i];
            found = 1;
        }
    }
    return found;
}

static void hm_drone(uint32_t nv, int32_t *out)   /* the karar and the guchlu, an octave under the keys' karar */
{
    out[0] = -7 + hm_mk()->guchlu;
    out[1] = -7;
    out[2] = -14;
    (void)nv;
}

/* the chord for the melody now */
static void hm_choose(void)
{
    int32_t q[HM_MAXV], t[HM_MAXV], c[HM_MAXV];
    uint32_t nv = hm.voices == 2u ? 2u : 3u, i, mode = hm.mode;
    int okt;
    if (mode == HM_DRONE5) {
        hm_drone(nv, c);
    } else {
        if (hm.nch == nv && hm.mode_used == mode && mode != HM_AUTO) {   /* the chord still fits: it stays */
            int keep = hm.ch[0] < hm.mdeg;
            for (i = 0; i < hm.nch && keep; i++)
                keep = !hm_clash(hm.mdeg, hm.ch[i]);
            if (keep)
                return;
        }
        if (!hm_quartal(hm.mdeg, nv, q)) {   /* nothing in fourths here: the karar and the guchlu hold */
            hm_drone(nv, q);
            for (i = 0; i < nv; i++)
                while (q[i] >= hm.mdeg)
                    q[i] -= 7;
            hm_sort(q, nv);
        }
        okt = mode != HM_QUARTAL && hm_triad(hm.mdeg, nv, t);
        for (i = 0; i < nv; i++) {
            if (mode == HM_AUTO) {           /* voice by voice, by the morph (hysteresis 3 %) */
                int32_t thr = 400 + 100 * (int32_t)i;
                if (hm.morph > thr + 30)
                    hm.tri_on[i] = 1;
                else if (hm.morph < thr - 30)
                    hm.tri_on[i] = 0;
            }
            c[i] = okt && (mode == HM_TRIADS || (mode == HM_AUTO && hm.tri_on[i])) ? t[i] : q[i];
        }
    }
    for (i = 0; i < nv; i++)
        if (c[i] < -16)                  /* (not below the bottom of the range: up an octave) */
            c[i] += 7;
    hm_sort(c, nv);
    for (i = 0; i < nv && i < hm.nch; i++)
        if (c[i] != hm.ch[i])
            break;
    if (i == nv && hm.nch == nv && hm.mode_used == mode)
        return;
    for (i = 0; i < nv; i++)
        hm.ch[i] = c[i];
    hm.nch = (uint8_t)nv;
    hm.mode_used = (uint8_t)mode;
    hm.changes++;
}

static uint8_t hm_id(void) { return (uint8_t)(0x40u | (hm.idn++ & 0x3Fu)); }

static void hm_off_all(void)
{
    uint32_t i;
    for (i = 0; i < HM_MAXV; i++)
        if (hm.sid[i]) {
            kv_r_note_off(HARM_PART_R, hm.sid[i]);
            hm.sid[i] = 0;
        }
    for (i = 0; i < hm.noff; i++)
        kv_r_note_off(HARM_PART_R, hm.off[i].id);
    hm.noff = 0;
}

/* SUSTAIN: the chord onto the held voices: a voice that stays rings on; one that moves glides (a sustained
 * instrument) or is struck again (a plucked one); a new one starts */
static void hm_sound(void)
{
    uint32_t i, plucked = kv_info(hm_inst_now)->mode == KMODE_POLY;
    for (i = 0; i < HM_MAXV; i++) {
        tn_pitch_t tp;
        if (i >= hm.nch) {
            if (hm.sid[i]) {
                kv_r_note_off(HARM_PART_R, hm.sid[i]);
                hm.sid[i] = 0;
            }
            continue;
        }
        if (hm.sid[i] && hm.sdeg[i] == hm.ch[i])
            continue;
        tp = tn_cell(hm.ch[i], 0, 0);
        if (hm.sid[i] && !plucked) {
            kv_r_retune(HARM_PART_R, hm.sid[i], tp.pitch, tp.dtet);
        } else {
            if (hm.sid[i])
                kv_r_note_off(HARM_PART_R, hm.sid[i]);
            hm.sid[i] = hm_id();
            kv_r_note_on_t(HARM_PART_R, hm.sid[i], tp.pitch, tp.dtet, i == hm.nch - 1u ? 80u : 68u);
            hm.notes++;
        }
        hm.sdeg[i] = hm.ch[i];
    }
}

/* the makam or the karar changed under it: each held voice glides to its degree's new pitch (render side) */
static void hm_retune(void)
{
    uint32_t i;
    for (i = 0; i < HM_MAXV && i < hm.nch; i++)
        if (hm.sid[i]) {
            tn_pitch_t tp = tn_cell(hm.sdeg[i], 0, 0);
            kv_r_retune(HARM_PART_R, hm.sid[i], tp.pitch, tp.dtet);
        }
}

static void hm_show(void)
{
    uint32_t i;
    for (i = 0; i < HM_MAXV; i++)
        hm.show[i] = hm.ch[i];
    hm.show_n = hm.mode == HM_OFF ? 0 : hm.nch;
    hm.show_mel = hm.mdeg;
    hm.show_mel_on = hm.mel_on;
}

static void hm_update(void)              /* the chord chosen again; held (SUSTAIN) voices follow */
{
    hm_choose();
    hm.pend = 0;
    if (hm.style == HS_SUSTAIN)
        hm_sound();
    hm_show();
}

/* the melody: a note on (degree, alternate) from a source (0 the keys, 1 the sequencer's LEAD) */
static void hm_melody(uint32_t src, int32_t deg, int black)
{
    if (hm.mode == HM_OFF)
        return;
    if (src == 1u && hm.mel_on && hm.msrc == 0u)
        return;                          /* the keys lead */
    hm.mel_on = 1;
    hm.msrc = (uint8_t)src;
    hm.rel_at = 0;
    if (hm.mode != HM_DRONE5 && hm_colour(deg, black) && hm.nch) {
        hm.colour_kept++;                /* a passing colour: the chord stays */
        hm.show_mel = deg;
        return;
    }
    hm.mdeg = deg;
    hm.mblack = (uint8_t)black;
    if (hm.rate == HR_NOTE || !hm.nch || !(hm.sid[0] || hm.style == HS_ARP))
        hm_update();
    else
        hm.pend = 1;                     /* at the next beat or cycle */
    hm_show();
}

static void hm_melody_off(uint32_t src)
{
    if (!hm.mel_on || hm.msrc != src)
        return;
    hm.mel_on = 0;
    hm.rel_at = ck.samples + CK_FS / 4u; /* a moment's grace: the next note keeps the chord sounding */
    if (!hm.rel_at)
        hm.rel_at = 1;
    hm.show_mel_on = 0;
}

/* a step of the usul's grid: gp its place in its group of gs, len its samples, cyc: a cycle starts */
static void hm_step(uint32_t gp, uint32_t gs, uint32_t len, int cyc)
{
    uint32_t idx;
    hm.steps++;
    if (hm.pend && (hm.rate == HR_BEAT ? gp == 0u : cyc))
        hm_update();
    if (hm.style != HS_ARP || !hm.nch || hm.mode == HM_OFF || (!hm.mel_on && !hm.rel_at))
        return;
    /* the group's first step the lowest note, then up: 2: low, high; 3: low, middle, high */
    idx = gp == 0u ? hm.nch - 1u : gs == 2u || hm.nch < 3u ? 0u : gp == 1u ? 1u : 0u;
    if (hm.noff < HM_NOFF) {
        tn_pitch_t tp = tn_cell(hm.ch[idx], 0, 0);
        uint8_t id = hm_id();
        kv_r_note_on_t(HARM_PART_R, id, tp.pitch, tp.dtet, gp == 0u ? 86u : 64u);
        hm.off[hm.noff].t = ck.samples + len * 85u / 100u;
        hm.off[hm.noff].id = id;
        hm.noff++;
        hm.notes++;
    }
}

/* the free grid, when the sequencer does not play: the shown pattern's usul and tempo, no drums */
static void hm_free_grid(void)
{
    const sq_usul_t *u = &SQ_USULS[hm.free_usul % SQ_NUSUL];
    uint32_t bpm = (uint32_t)hm.free_bpm * 100u, g, k, i = 0, t = 0;
    if (hm.gusul != hm.free_usul || !hm.n) {
        for (g = 0; g < u->ngroups; g++) {
            uint32_t gs = u->groups[g], len = gs * SQ_PPB - (gs == 3u ? SQ_PPB * hm.free_feel / 200u : 0u);
            for (k = 0; k < gs; k++)
                hm.start[i++] = t + len * k / gs;
            t += len;
        }
        hm.n = (uint8_t)i;
        hm.start[i] = t;
        hm.gusul = hm.free_usul;
        hm.st = 0;
        hm.pos = 0;
    }
    if (bpm != hm.step_bpm) {
        hm.step = ck_step_q32(bpm < 4000u ? 4000u : bpm, SQ_PPB);
        hm.step_bpm = bpm;
    }
    while (hm.st < hm.n && hm.start[hm.st] <= (uint32_t)(hm.pos >> 32)) {
        uint32_t s = hm.st, gp = 0, gs = 2, acc = 0;
        for (g = 0; g < u->ngroups; g++) {
            if (s < acc + u->groups[g]) {
                gp = s - acc;
                gs = u->groups[g];
                break;
            }
            acc += u->groups[g];
        }
        hm_step(gp, gs, (uint32_t)((float)(hm.start[s + 1u] - hm.start[s]) * (6000.0f * CK_FS) /
                                   ((float)hm.step_bpm * SQ_PPB)), s == 0u);
        hm.st++;
    }
    hm.pos += hm.step;
    if ((uint32_t)(hm.pos >> 32) >= hm.start[hm.n]) {
        hm.pos -= (uint64_t)hm.start[hm.n] << 32;
        hm.st = 0;
    }
}

/* every engine step (clock.c) */
static void hm_tick(void)
{
    uint32_t i;
    for (i = 0; i < hm.noff;)            /* the arpeggio's offs */
        if ((int32_t)(ck.samples - hm.off[i].t) >= 0) {
            kv_r_note_off(HARM_PART_R, hm.off[i].id);
            hm.off[i] = hm.off[--hm.noff];
        } else {
            i++;
        }
    if (hm.mode == HM_OFF) {
        if (hm.nch || hm.sid[0] || hm.sid[1] || hm.sid[2]) {
            hm_off_all();
            hm.nch = 0;
            hm_show();
        }
        return;
    }
    if (hm.rel_at && (int32_t)(ck.samples - hm.rel_at) >= 0) {   /* the melody stopped: the harmony too */
        hm.rel_at = 0;
        hm_off_all();
        hm.pend = 0;
        hm_show();
    }
    if (hm.mel_on && hm.mode == HM_AUTO && hm.style == HS_SUSTAIN) {   /* AUTO follows the morph as it moves */
        uint32_t nv = hm.voices == 2u ? 2u : 3u, want = 0, had = 0;
        for (i = 0; i < nv; i++) {
            int32_t thr = 400 + 100 * (int32_t)i;
            want |= (uint32_t)(hm.morph > thr + 30 || (hm.tri_on[i] && hm.morph >= thr - 30)) << i;
            had |= (uint32_t)hm.tri_on[i] << i;
        }
        if (want != had)
            hm_update();
    }
    if (hm.mode_used != hm.mode && hm.mel_on)
        hm_update();
    if (!sq.playing && (hm.style == HS_ARP || hm.rate != HR_NOTE))
        hm_free_grid();
}
