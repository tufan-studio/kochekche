/* SPDX-License-Identifier: GPL-3.0-only */
/* Kochekche: the tuning layer (Phase 3). Turns keys, scale degrees and score notes into pitches on the 53-comma
 * makam grid (tools/makams.py: app/gen/makams.h). Anything that plays notes asks it: the keyboard, the demo player,
 * the drone; later the usul sequencer and the ornaments (tn_degree: a degree and its alternate).
 *
 * A pitch comes back as two values for the voice layer (kvoice.h): the makam pitch, and dtet, the 12-TET twin's
 * distance from it (the makam note snapped to the nearest equal-tempered semitone, as an orchestra plays it). The
 * part's tuning mode picks between them, or glides with K4 (FOLLOW).
 *
 * Positions are commas from Rast; Rast sounds at G3 (MIDI 55) before the ahenk. The karar moves the whole makam by
 * commas; the ahenk moves everything (commas and semitones). Perde edits (+-9 commas) are kept per makam per
 * degree in tn_state_t, a plain block of bytes: the save slots will store it as it is. */
#pragma once
#include <stdint.h>
#include "gen/makams.h"

enum { TN_MAKAM, TN_TET, TN_FOLLOW, TN_NMODE };   /* = KV_TUNE_* */
#define TN_EDIT_MAX 9
#define TN_KARAR_MAX 53                  /* the karar's move, commas either way */
#define TN_AHENK_C_MAX 53
#define TN_AHENK_S_MAX 12
#define TN_RAST_NOTE 55                  /* Rast sounds at G3 */

typedef struct { int32_t pitch, dtet; } tn_pitch_t;   /* the makam pitch (kvoice.h's unit); its 12-TET twin's distance */

typedef struct {
    uint32_t magic;
    uint8_t makam, mode;                 /* 0..TN_NMAKAM-1; TN_MAKAM / TN_TET / TN_FOLLOW */
    int16_t karar;                       /* commas the karar is moved from the makam's own */
    int16_t ahenk_c;                     /* the ahenk: commas .. */
    int8_t ahenk_s;                      /* .. and semitones */
    uint8_t drone, drone5;               /* the drone on; with the fifth */
    uint8_t drone_inst, drone_lvl;       /* 0..7; 0..100 */
    uint8_t rsv[3];
    int8_t edit[TN_NMAKAM][2 * TN_N];    /* perde mode: per makam, per degree (white, then black), +-9 commas */
} tn_state_t;

/* the layer's calls (tuning.c) */
void tn_defaults(void);
int32_t tn_karar_pos(void);                          /* the karar now, commas from Rast */
int32_t tn_pos(int32_t deg, int black);              /* a degree (0: the karar) or its alternate: commas from Rast */
tn_pitch_t tn_at(int32_t pos);                       /* a position (commas from Rast) as it sounds, ahenk added */
tn_pitch_t tn_degree(int32_t deg, int black);        /* = tn_at(tn_pos()) */
void tn_key_degree(int32_t semis, int32_t *deg, int *black);   /* semitones from the karar key -> degree */
tn_pitch_t tn_key(int32_t semis);                    /* a key, semitones from the karar's key (C4 = 0) */
int8_t *tn_edit_of(int32_t deg, int black);          /* that degree's perde edit in the current makam */
uint32_t tn_edits(void);                             /* edits not zero in the current makam */
int tn_western(void);                                /* the current entry is WESTERN: no makam */
tn_pitch_t tn_drone(int fifth);                      /* the drone's note: the karar an octave down (+ a fifth) */
void tn_karar_name(char *out);                       /* the karar's perde name ("C" on WESTERN) */
tn_pitch_t tn_cell(int32_t deg, int black, int32_t comma);   /* a stored note (the sequencer): degree, its alternate,
                                                      * a comma offset; read by the audio side too */
int32_t tn_cell_midi(int32_t deg, int black, int32_t comma, int32_t *cents);   /* the nearest MIDI note, the rest in
                                                      * cents (an export: MIDI note + pitch bend) */
tn_pitch_t tn_midi(int32_t note);                    /* a score's 12-TET note; its makam twin the nearest AEU perde */
void tn_perde_name(int32_t pos, char *out);          /* "EVICH", "CHARGAH -1" (16 bytes) */
