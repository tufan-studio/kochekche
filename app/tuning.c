/* SPDX-License-Identifier: GPL-3.0-only */
/* Kochekche: the tuning layer (tuning.h). Part of app.c's unity build; it touches no UI and no voice: callers give
 * its pitches to the voice layer. tn_midi reads only the tables, so the audio side (the demo player) may call it. */
#include "tuning.h"

#define TN_MAGIC 0x4B544E31u             /* "KTN1" */

static tn_state_t tn;

void tn_defaults(void)
{
    memset(&tn, 0, sizeof tn);
    tn.magic = TN_MAGIC;
    tn.makam = 1;                        /* RAST (0 is WESTERN) */
    tn.mode = TN_FOLLOW;                 /* the Halk vs Orkestra idea: K4 takes the tuning along */
    tn.drone_inst = 6;                   /* MEY */
    tn.drone_lvl = 50;
}

static int32_t mod7(int32_t d) { return (d % 7 + 7) % 7; }

/* commas as the pitch unit (Q24 log2): exact to the unit, no 64-bit divide */
static int32_t comma_q24(int32_t c)
{
    int32_t q = c >= 0 ? c / 53 : -((52 - c) / 53), r = c - q * 53;
    return q * 16777216 + (r * 16777216 + 26) / 53;
}

static const tn_makam_t *tn_m(void) { return &TN_MAKAMS[tn.makam % TN_NMAKAM]; }

int32_t tn_karar_pos(void) { return tn_m()->karar + tn.karar; }

/* the table's index of a degree, folded into it by octaves (oct: how many) */
static int32_t tn_fold(int32_t deg, int32_t *oct)
{
    *oct = 0;
    while (deg < TN_LO) {
        deg += 7;
        (*oct)--;
    }
    while (deg >= TN_LO + TN_N) {
        deg -= 7;
        (*oct)++;
    }
    return deg - TN_LO;
}

int8_t *tn_edit_of(int32_t deg, int black)
{
    int32_t oct, i = tn_m()->periodic ? mod7(deg) - TN_LO : tn_fold(deg, &oct);   /* (periodic: every octave) */
    return &tn.edit[tn.makam % TN_NMAKAM][(black ? TN_N : 0) + i];
}

uint32_t tn_edits(void)
{
    uint32_t i, n = 0;
    for (i = 0; i < 2u * TN_N; i++)
        n += tn.edit[tn.makam % TN_NMAKAM][i] != 0;
    return n;
}

int32_t tn_pos(int32_t deg, int black)
{
    const tn_makam_t *m = tn_m();
    int32_t oct, i = tn_fold(deg, &oct), p = black && m->b[i] != TN_NONE ? m->b[i] : m->w[i];
    return p + 53 * oct + *tn_edit_of(deg, black) + tn.karar;
}

tn_pitch_t tn_at(int32_t pos)
{
    tn_pitch_t r;
    int32_t n;
    r.pitch = TN_RAST_NOTE * KV_SEMI + comma_q24(pos + tn.ahenk_c) + tn.ahenk_s * KV_SEMI;
    n = (r.pitch + KV_SEMI / 2) / KV_SEMI;               /* (a pitch above MIDI 0: always, on this keyboard) */
    r.dtet = n * KV_SEMI - r.pitch;
    return r;
}

int tn_western(void) { return tn_m()->western; }

/* WESTERN: a note as it is, 12-TET (the ahenk still moves it); no 12-TET twin to blend to: it is one */
static tn_pitch_t tn_note(int32_t note)
{
    tn_pitch_t r;
    r.pitch = note * KV_SEMI + comma_q24(tn.ahenk_c) + tn.ahenk_s * KV_SEMI;
    r.dtet = 0;
    return r;
}

tn_pitch_t tn_degree(int32_t deg, int black)
{
    if (tn_western()) {
        static const int8_t ST[7] = {0, 2, 4, 5, 7, 9, 11};
        int32_t o = deg >= 0 ? deg / 7 : -((6 - deg) / 7);
        return tn_note(60 + o * 12 + ST[deg - o * 7] + (black ? 1 : 0));
    }
    return tn_at(tn_pos(deg, black));
}

tn_pitch_t tn_cell(int32_t deg, int black, int32_t comma)
{
    if (tn_western())
        return tn_degree(deg, black);
    return tn_at(tn_pos(deg, black) + comma);
}

int32_t tn_cell_midi(int32_t deg, int black, int32_t comma, int32_t *cents)
{
    tn_pitch_t p = tn_cell(deg, black, comma);
    int32_t n = (p.pitch + KV_SEMI / 2) / KV_SEMI;
    if (cents)
        *cents = (p.pitch - n * KV_SEMI) / KV_CENT;
    return n;
}

tn_pitch_t tn_drone(int fifth)
{
    if (tn_western())
        return tn_note(48 + (fifth ? 7 : 0));
    return tn_at(tn_pos(0, 0) - 53 + (fifth ? 31 : 0));
}

void tn_karar_name(char *out)
{
    if (tn_western()) {
        out[0] = 'C';
        out[1] = 0;
        return;
    }
    tn_perde_name(tn_karar_pos(), out);
}

/* white keys C D E F G A B are degrees 0..6 from the karar; a black key is the alternate of the white below it */
void tn_key_degree(int32_t semis, int32_t *deg, int *black)
{
    static const int8_t WH[12] = {0, 0, 1, 1, 2, 3, 3, 4, 4, 5, 5, 6};
    static const uint8_t BL[12] = {0, 1, 0, 1, 0, 0, 1, 0, 1, 0, 1, 0};
    int32_t o = semis >= 0 ? semis / 12 : -((11 - semis) / 12), r = semis - o * 12;
    *deg = o * 7 + WH[r];
    *black = BL[r];
}

tn_pitch_t tn_key(int32_t semis)
{
    int32_t deg;
    int black;
    if (tn_western())
        return tn_note(60 + semis);
    tn_key_degree(semis, &deg, &black);
    return tn_degree(deg, black);
}

/* a score note: its 12-TET pitch as written, its makam twin on the nearest of the 24 AEU perdes (no karar, no
 * ahenk: the score keeps its key). Read by the audio side: tables only. */
tn_pitch_t tn_midi(int32_t note)
{
    tn_pitch_t r;
    int32_t u = (note - TN_RAST_NOTE) * 53, o, rem, i, best = 0, bd = 1 << 30;   /* twelfths of a comma */
    o = u >= 0 ? u / 636 : -((635 - u) / 636);
    rem = u - o * 636;
    for (i = 0; i <= 24; i++) {
        int32_t p = i < 24 ? TN_AEU24[i] : 53, d = p * 12 - rem;
        d = d < 0 ? -d : d;
        if (d < bd) {
            bd = d;
            best = p;
        }
    }
    r.pitch = TN_RAST_NOTE * KV_SEMI + comma_q24(o * 53 + best);
    r.dtet = note * KV_SEMI - r.pitch;
    return r;
}

void tn_perde_name(int32_t pos, char *out)
{
    int32_t i, best = 0, bd = 1 << 30, off, fold = 0;
    while (pos < TN_PERDES[0].pos - 5) {                 /* beyond the table: an octave's name (approximate) */
        pos += 53;
        fold = 1;
    }
    while (pos > TN_PERDES[TN_NPERDE - 1].pos + 5) {
        pos -= 53;
        fold = 1;
    }
    (void)fold;
    for (i = 0; i < TN_NPERDE; i++) {
        int32_t d = TN_PERDES[i].pos - pos;
        d = d < 0 ? -d : d;
        if (d < bd || (d == bd && TN_PERDES[i].pos > pos)) {   /* a tie: the perde above, offset negative */
            bd = d;
            best = i;
        }
    }
    for (i = 0; TN_PERDES[best].name[i] && i < 15; i++)
        out[i] = TN_PERDES[best].name[i];
    out[i] = 0;
    off = pos - TN_PERDES[best].pos;
    if (off && i < 12) {
        out[i++] = ' ';
        out[i++] = off > 0 ? '+' : '-';
        off = off < 0 ? -off : off;
        if (off >= 10 && i < 14)
            out[i++] = (char)('0' + off / 10);
        out[i++] = (char)('0' + off % 10);
        out[i] = 0;
    }
}
