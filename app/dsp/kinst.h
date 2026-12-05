/* SPDX-License-Identifier: GPL-3.0-only */
/* Kochekche: the instrument table's types. The table itself is tools/instruments.py, generated into
 * app/gen/instruments.h. A patch is the 155-byte DX7 single voice fm6_core.c reads (OP6 first). */
#pragma once
#include <stdint.h>

enum { KMODE_MONO, KMODE_POLY, KMODE_DRUM };

typedef struct {
    const char *halk, *ork;              /* display names, plain ASCII */
    const char *cap[3];                  /* the morph overlay's captions at 0, 50 and 100 % */
    uint8_t mode;                        /* KMODE_MONO / KMODE_POLY */
    uint8_t crossfade;                   /* 1: both patches sound, crossfaded; 0: one patch, its parameters interpolated */
    uint8_t voices;                      /* notes at once */
    uint8_t glide[2];                    /* legato glide 0..99 at the Halk and Orkestra ends (mono) */
    uint8_t vib_rate;                    /* vibrato rate, tenths of Hz */
    uint8_t vib_delay;                   /* vibrato onset, tens of ms */
    uint8_t knob[3];                     /* K1..K3 defaults, 0..100 */
    uint16_t gain;                       /* output trim, Q12 */
    int8_t transpose;                    /* semitones */
    const uint8_t *h, *o;                /* the Halk and Orkestra patches (155 bytes each) */
} kinst_t;

typedef struct {
    const char *key, *halk, *ork;        /* the key's name (C .. G), the two drums' names */
    uint8_t note[2];                     /* the MIDI note each form plays at */
    uint16_t gain;                       /* trim, Q12 */
    const uint8_t *h, *o;
} kpad_t;

typedef struct {
    const char *halk, *ork;
    const char *cap[3];
    uint8_t voices;
    uint8_t knob[3];                     /* K1 TUNE, K2 DECAY, K3 SNAP defaults */
} kkit_t;
