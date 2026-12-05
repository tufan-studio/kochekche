/* SPDX-License-Identifier: GPL-3.0-only */
/* Kochekche: the voice layer. Plays the instrument table (kinst.h) on the FM6 engine: voice allocation, mono legato
 * and glide, vibrato, the knobs' macros, and the Halk <-> Orkestra morph, live on sounding notes.
 *
 * Pitch: every note is given as a pitch, not a key: Q24 log2 relative to MIDI note 0 (12-TET note n is n * KV_SEMI).
 * Any value is allowed, so a later tuning layer (the 53-comma makam grid) only changes how keys become pitches.
 *
 * Two sides. The control side (main loop) queues: kv_select, kv_note_on/off, kv_pad, kv_all_off, and sets values:
 * kv_set_morph, kv_set_knob. The render side (audio interrupt) is kv_render, and kv_midi for notes that arrive
 * there. kv_morph_mod is added to the morph each block: a modulation input for later phases (automation). */
#pragma once
#include <stdint.h>
#include "kinst.h"

enum {
    KV_MELODIC = 8,                      /* instruments 0..7 */
    KV_KIT = 8,                          /* instrument 8: the percussion kit */
    KV_NINST = 9,
    KV_PADS = 8,
    KV_VOICES = 12                       /* the most voices any instrument has (measured: 8 at 35 % CPU) */
};
#define KV_SEMI (16777216 / 12)          /* a 12-TET semitone in the pitch unit */
#define KV_CENT (16777216 / 1200)
#define KV_MORPH_MAX 1000                /* the morph: 0 Halk .. 1000 Orkestra */

/* ---- control side (main loop) ---- */
void kv_init(void);
void kv_select(uint32_t inst);                                  /* the sounding notes fade out first */
void kv_note_on(uint32_t id, int32_t pitch, uint32_t vel);     /* id: the key's identity (0..127); vel 1..127 */
void kv_note_off(uint32_t id);
void kv_pad(uint32_t pad, uint32_t vel);                        /* the kit: pad 0..7 (C .. G) */
void kv_all_off(void);
void kv_set_morph(int32_t m);                                   /* 0..KV_MORPH_MAX */
void kv_set_knob(uint32_t k, int32_t v);                        /* K1..K3 as 0..2, 0..100 (50: as the patch) */
extern volatile int32_t kv_morph_mod;                           /* added to the morph, -1000..1000 */

/* ---- readouts (any side) ---- */
const kinst_t *kv_info(uint32_t inst);                          /* 0..7 */
const kpad_t *kv_pad_info(uint32_t pad);
const kkit_t *kv_kit(void);
uint32_t kv_notes(void);                 /* voices sounding */
uint32_t kv_capacity(void);              /* voices the current instrument may have now (lowered on overload) */
uint32_t kv_overloads(void);             /* times the render ran out of time */
int32_t kv_morph_now(void);              /* the morph as it sounds (smoothed, modulation added), 0..1000 */
uint32_t kv_cost(void);                  /* notes rendered in the last block (a crossfaded voice is two) */

/* ---- render side (audio interrupt) ---- */
void kv_render(float *out, uint32_t n);  /* n mono samples (a multiple of 32), 1.0 = full scale */
void kv_midi(uint32_t status, uint32_t d1, uint32_t d2);      /* a note message, played on the current instrument */
void kv_overload(void);                  /* the render took too long: shed a voice */
