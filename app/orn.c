/* SPDX-License-Identifier: GPL-3.0-only */
/* Kochekche: the ornaments (susleme), Phase 5. Part of app.c's unity build, after tuning.c and clock.c.
 *
 * An ornament is a pitch script on the sounding note (kvoice.h kv_orn_t): the note itself moves through its
 * neighbours, so it costs no voice. The neighbours are the makam's: the upper one the next degree up, the lower the
 * next down, through the tuning layer (tn_cell), each as a pair (makam offset, 12-TET twin's difference), so an
 * ornament sounds in the part's tuning and glides with K4 in FOLLOW as the note does. A slide moves through the commas.
 *
 * Each instrument has a Halk set and an Orkestra set; the morph picks the side, note by note (morph 30 %: three
 * notes in ten take the Orkestra side). The amount (0..100) sets how often, and how rich: simple ones first, the
 * trills, turns and shakes from the middle up. Where: mostly a phrase's first note (after a rest), long notes and a
 * phrase's end; rarely in a fast run.
 *
 * Callable from both sides (the main loop's keys, the audio side's sequencer and demo): tables and the caller's own
 * random state only. */

enum {
    OR_CHARPMA, OR_TRILL, OR_SCOOP, OR_APPOG, OR_STRILL, OR_GRACE_UP, OR_MORDENT, OR_FALL, OR_TURN, OR_GLISS,
    OR_SWELL, OR_HAMMER, OR_TREMOLO, OR_GRACE_DN, OR_OCTAVE, OR_ARPGRACE, OR_SLIDE, OR_WIDEVIB, OR_SLIDE_O, OR_VIB,
    OR_SCOOP_SLOW, OR_SOB, OR_SHAKE, OR_FALLOFF, OR_FLAM, OR_ROLL, OR_N
};
enum { OC_NORMAL, OC_START, OC_LONG, OC_FAST, OC_END, OC_END_PHRASE };   /* where a note is in its phrase */
#define OR_NONE 0xFFu

typedef struct {
    char name[10];
    uint8_t rich;                        /* 1 simple .. 3 rich: from which amount it may come */
    uint8_t end;                         /* 1: at the note's end (its release) */
    uint8_t pre;                         /* 1: its first segment is a grace before the note: a sequencer starts it early */
    int8_t from;                         /* KO_FROM: commas (> -20) or a degree offset (-20 - n: n degrees down) */
    uint8_t n;
    kv_oseg_t seg[KO_NSEG];              /* dur, target, slew (2.9 ms units), flags */
} or_type_t;

#define S(d, t, s, f) {d, t, s, f}
static const or_type_t OR_T[OR_N] = {
    {"CHARPMA", 1, 0, 1, 0, 2, {S(11, KO_UP, 0, 0), S(1, KO_MAIN, 1, 0)}},
    {"TRILL", 3, 0, 0, 0, 8, {S(12, KO_MAIN, 0, 0), S(6, KO_UP, 1, 0), S(6, KO_MAIN, 1, 0), S(6, KO_UP, 1, 0),
                               S(6, KO_MAIN, 1, 0), S(6, KO_UP, 1, 0), S(6, KO_MAIN, 1, 0), S(6, KO_UP, 1, 0)}},
    {"SCOOP", 1, 0, 0, -4, 2, {S(1, KO_FROM, 0, 0), S(30, KO_MAIN, 14, 0)}},
    {"APPOGG", 1, 0, 1, 0, 2, {S(20, KO_UP, 0, 0), S(1, KO_MAIN, 2, 0)}},
    {"TRILL", 2, 0, 0, 0, 5, {S(14, KO_MAIN, 0, 0), S(6, KO_UP, 1, 0), S(6, KO_MAIN, 1, 0), S(6, KO_UP, 1, 0),
                               S(1, KO_MAIN, 1, 0)}},
    {"GRACE", 1, 0, 1, 0, 2, {S(13, KO_UP, 0, 0), S(1, KO_MAIN, 1, 0)}},
    {"MORDENT", 2, 0, 0, 0, 3, {S(10, KO_MAIN, 0, 0), S(8, KO_UP, 1, 0), S(1, KO_MAIN, 1, 0)}},
    {"FALL", 1, 1, 0, 0, 2, {S(1, KO_MAIN, 0, 0), S(60, KO_DOWN, 40, 0)}},
    {"TURN", 3, 0, 0, 0, 4, {S(11, KO_UP, 1, 0), S(10, KO_MAIN, 1, 0), S(10, KO_DOWN, 1, 0), S(1, KO_MAIN, 1, 0)}},
    {"GLISS", 2, 0, 0, 0, 2, {S(1, KO_DOWN2, 0, 0), S(45, KO_MAIN, 30, 0)}},
    {"SWELL", 2, 0, 0, 0, 1, {S(120, KO_MAIN, 0, KO_VIB)}},
    {"HAMMER", 1, 0, 1, 0, 2, {S(12, KO_DOWN, 0, 0), S(1, KO_MAIN, 0, KO_RETRIG)}},
    {"TREMOLO", 2, 0, 0, 0, 6, {S(22, KO_MAIN, 0, 0), S(22, KO_MAIN, 0, KO_RETRIG), S(22, KO_MAIN, 0, KO_RETRIG),
                                 S(22, KO_MAIN, 0, KO_RETRIG), S(22, KO_MAIN, 0, KO_RETRIG),
                                 S(22, KO_MAIN, 0, KO_RETRIG)}},
    {"GRACE", 1, 0, 1, 0, 2, {S(12, KO_DOWN, 0, 0), S(1, KO_MAIN, 1, 0)}},
    {"OCTAVE", 2, 0, 0, 0, 0, {S(0, 0, 0, 0)}},                     /* a second note, an octave up (the caller's) */
    {"ARP GRACE", 2, 0, 1, -24, 3, {S(9, KO_FROM, 0, 0), S(9, KO_DOWN, 0, KO_RETRIG), S(1, KO_MAIN, 0, KO_RETRIG)}},
    {"SLIDE", 1, 0, 0, 0, 2, {S(1, KO_DOWN, 0, 0), S(35, KO_MAIN, 25, 0)}},
    {"VIBRATO", 2, 0, 0, 0, 1, {S(150, KO_MAIN, 0, KO_VIB)}},
    {"SLIDE", 1, 0, 0, 0, 2, {S(1, KO_DOWN, 0, 0), S(20, KO_MAIN, 12, 0)}},
    {"VIBRATO", 1, 0, 0, 0, 1, {S(100, KO_MAIN, 0, KO_VIB)}},
    {"SCOOP", 1, 0, 0, -6, 2, {S(1, KO_FROM, 0, 0), S(60, KO_MAIN, 35, 0)}},
    {"SOB", 1, 1, 0, -3, 2, {S(25, KO_FROM, 10, 0), S(80, KO_DOWN, 50, 0)}},
    {"SHAKE", 3, 0, 0, 0, 8, {S(10, KO_MAIN, 0, 0), S(8, KO_UP2, 1, 0), S(8, KO_MAIN, 1, 0), S(8, KO_UP2, 1, 0),
                               S(8, KO_MAIN, 1, 0), S(8, KO_UP2, 1, 0), S(8, KO_MAIN, 1, 0), S(1, KO_MAIN, 1, 0)}},
    {"FALL-OFF", 1, 1, 0, 0, 1, {S(70, KO_DOWN2, 45, 0)}},
    {"FLAM", 1, 0, 0, 0, 0, {S(0, 0, 0, 0)}},                       /* the kit: extra hits (the caller's) */
    {"ROLL", 3, 0, 0, 0, 0, {S(0, 0, 0, 0)}},
};
#undef S

/* each instrument's sets: Halk, Orkestra (OR_NONE ends a list) */
static const uint8_t OR_SET[KV_NINST][2][4] = {
    {{OR_CHARPMA, OR_TRILL, OR_SCOOP, OR_NONE}, {OR_APPOG, OR_STRILL, OR_NONE, OR_NONE}},          /* ZURNA */
    {{OR_GRACE_UP, OR_MORDENT, OR_FALL, OR_NONE}, {OR_MORDENT, OR_TURN, OR_NONE, OR_NONE}},        /* KAVAL */
    {{OR_GLISS, OR_TURN, OR_SWELL, OR_NONE}, {OR_APPOG, OR_TURN, OR_NONE, OR_NONE}},               /* KLARNET */
    {{OR_HAMMER, OR_TREMOLO, OR_NONE, OR_NONE}, {OR_GRACE_DN, OR_NONE, OR_NONE, OR_NONE}},         /* BAGLAMA */
    {{OR_TREMOLO, OR_GRACE_UP, OR_OCTAVE, OR_NONE}, {OR_ARPGRACE, OR_NONE, OR_NONE, OR_NONE}},     /* KANUN */
    {{OR_SLIDE, OR_WIDEVIB, OR_NONE, OR_NONE}, {OR_SLIDE_O, OR_VIB, OR_NONE, OR_NONE}},            /* KEMENCHE */
    {{OR_SCOOP_SLOW, OR_SOB, OR_NONE, OR_NONE}, {OR_APPOG, OR_NONE, OR_NONE, OR_NONE}},            /* MEY */
    {{OR_SHAKE, OR_FALLOFF, OR_NONE, OR_NONE}, {OR_STRILL, OR_TURN, OR_NONE, OR_NONE}},            /* BORU */
    {{OR_FLAM, OR_NONE, OR_NONE, OR_NONE}, {OR_FLAM, OR_ROLL, OR_NONE, OR_NONE}},                  /* KIT */
};

/* the sequencer's per-step choice: auto, none, force, or one of these */
enum { OV_AUTO, OV_NONE, OV_FORCE, OV_TYPE0 };
#define OV_NTYPE 5
static const uint8_t OV_TYPES[OV_NTYPE] = {OR_GRACE_UP, OR_STRILL, OR_MORDENT, OR_TURN, OR_SLIDE_O};
static const char *const OV_NAME[OV_TYPE0 + OV_NTYPE] = {"AUTO", "NONE", "FORCE", "GRACE", "TRILL", "MORDENT",
                                                         "TURN", "SLIDE"};

static volatile uint32_t or_count;       /* ornaments played (the Ornament screen's flash) */
static volatile uint8_t or_last = OR_NONE, or_last_side;

static uint32_t or_rand(uint32_t *r)     /* xorshift32 */
{
    uint32_t x = *r ? *r : 0x9E3779B9u;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    *r = x;
    return x;
}

static uint32_t or_hash(uint32_t a, uint32_t b, uint32_t c)   /* a seed for "same every loop" */
{
    uint32_t h = a * 0x9E3779B1u ^ (b + 0x7F4A7C15u) * 0x85EBCA77u ^ (c + 0x165667B1u) * 0xC2B2AE3Du;
    h ^= h >> 15;
    return h ? h : 1u;
}

/* how likely (0..1000 at amount 100) an ornament is on a note, by where it is */
static uint32_t or_base(uint32_t ctx)
{
    static const uint16_t B[6] = {350, 900, 750, 60, 120, 600};
    return B[ctx % 6u];
}

/* an ornament for a note, or OR_NONE: inst 0..8, morph 0..1000 (the side), amount 0..100, where (OC_*). force: one
 * for sure (the sequencer's FORCE). */
static uint32_t or_pick(uint32_t inst, int32_t morph, uint32_t amount, uint32_t ctx, int force, uint32_t *rng)
{
    const uint8_t *set;
    uint32_t side, rich, i, tot = 0, w[4], r, end = ctx == OC_END || ctx == OC_END_PHRASE;
    if (!amount && !force)
        return OR_NONE;
    if (!force && or_rand(rng) % 100000u >= amount * or_base(ctx))
        return OR_NONE;
    side = (int32_t)(or_rand(rng) % 1000u) < morph;
    set = OR_SET[inst % KV_NINST][side];
    rich = amount < 35u ? 1u : amount < 70u ? 2u : 3u;
    for (i = 0; i < 4u; i++) {
        w[i] = 0;
        if (set[i] == OR_NONE || OR_T[set[i]].end != end)
            continue;
        if (OR_T[set[i]].rich > rich)
            w[i] = force ? 1u : 0u;      /* (forced: even a rich one, rarely) */
        else
            w[i] = OR_T[set[i]].rich == 1u ? 4u : 1u + amount / 30u;
        tot += w[i];
    }
    if (!tot)
        return OR_NONE;
    r = or_rand(rng) % tot;
    for (i = 0; i < 4u; i++) {
        if (r < w[i]) {
            or_last = set[i];
            or_last_side = (uint8_t)side;
            or_count++;
            return set[i];
        }
        r -= w[i];
    }
    return OR_NONE;
}

static void or_slot(kv_orn_t *o, uint32_t slot, tn_pitch_t main, tn_pitch_t n)
{
    o->m[slot] = n.pitch - main.pitch;
    o->d[slot] = n.dtet - main.dtet;
}

/* the script of an ornament from its pitches: the note, its neighbours (up, down, two up, two down) and the start
 * point of a slide from below (a degree down; FROM in commas is the type's own) */
static int or_fill(uint32_t type, const tn_pitch_t *pv, uint32_t lead, kv_orn_t *o)
{
    const or_type_t *t;
    uint32_t i;
    if (type >= OR_N || !OR_T[type].n)
        return 0;
    t = &OR_T[type];
    o->m[KO_MAIN] = o->d[KO_MAIN] = 0;
    for (i = 1; i <= 4u; i++)
        or_slot(o, i, pv[0], pv[i]);
    if (t->from <= -20) {
        or_slot(o, KO_FROM, pv[0], pv[5]);
    } else {
        o->m[KO_FROM] = t->from * (16777216 / 53);
        o->d[KO_FROM] = 0;
    }
    o->n = t->n;
    for (i = 0; i < KO_NSEG; i++)
        o->seg[i] = t->seg[i];
    if (lead && t->pre)
        o->seg[0].dur = (uint8_t)(lead > 40u ? 40u : lead);
    return 1;
}

/* on a makam note (degree, its alternate, commas); lead: a grace's length to stretch it to (2.9 ms units; 0: its
 * own). A black key's lower neighbour is its white; its upper the next degree. */
static int or_build(uint32_t type, int32_t deg, int black, int32_t comma, uint32_t lead, kv_orn_t *o)
{
    tn_pitch_t pv[6];
    if (type >= OR_N || !OR_T[type].n)
        return 0;
    pv[0] = tn_cell(deg, black, comma);
    pv[1] = tn_cell(deg + 1, 0, 0);
    pv[2] = tn_cell(black ? deg : deg - 1, 0, 0);
    pv[3] = tn_cell(deg + 2, 0, 0);
    pv[4] = tn_cell(black ? deg - 1 : deg - 2, 0, 0);
    pv[5] = OR_T[type].from <= -20 ? tn_cell(deg - (-20 - OR_T[type].from), 0, 0) : pv[0];
    return or_fill(type, pv, lead, o);
}

/* on a score's note (the demo): the neighbours the nearest perdes a whole step away, through the tuning layer */
static int or_build_midi(uint32_t type, int32_t note, kv_orn_t *o)
{
    tn_pitch_t pv[6];
    if (type >= OR_N || !OR_T[type].n)
        return 0;
    pv[0] = tn_midi(note);
    pv[1] = tn_midi(note + 2);
    pv[2] = tn_midi(note - 2);
    pv[3] = tn_midi(note + 4);
    pv[4] = tn_midi(note - 4);
    pv[5] = tn_midi(note - 7);
    return or_fill(type, pv, 0, o);
}
