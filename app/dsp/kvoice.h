/* SPDX-License-Identifier: GPL-3.0-only */
/* Kochekche: the voice layer. Plays the instrument table (kinst.h) on the FM6 engine: voice allocation, mono legato
 * and glide, vibrato, the knobs' macros, and the Halk <-> Orkestra morph, live on sounding notes.
 *
 * Parts. Several instruments sound at once, each as a part: its instrument, knobs, morph, the voices it may own and
 * a priority. Part 0 is the keyboard (the calls without a part act on it); the others are the players' (the demo's
 * lanes now; a song player's or a sequencer's later). The voices are one pool: a part takes free ones up to its
 * own limit, then reuses its own; when the pool is short, the part of lowest priority gives one up.
 *
 * Pitch: every note is given as a pitch, not a key: Q24 log2 relative to MIDI note 0 (12-TET note n is n * KV_SEMI).
 * Any value is allowed: the tuning layer (app/tuning.c, the 53-comma makam grid) turns keys into pitches. A note may
 * carry its 12-TET twin as dtet (the equal-tempered pitch minus the given one); the part's tuning sounds
 * pitch + dtet x blend, the blend 0 (KV_TUNE_MAKAM: as given), 1 (KV_TUNE_TET) or the part's morph (KV_TUNE_FOLLOW:
 * Halk in makam, Orkestra tempered, gliding with K4), smoothed over a few ms. A retune (kv_retune) moves a sounding
 * note to a new pitch, slewed over a few ms: no click.
 *
 * Two sides. The control side (main loop) queues its calls; the render side (audio interrupt) is kv_render, and
 * the kv_r_* calls, made from the clock hook (kv_set_clock) or kv_midi, which act at once, at the engine's
 * 32-sample step. kv_morph_mod is added to every part's morph each block: a modulation input (automation). */
#pragma once
#include <stdint.h>
#include "kinst.h"

enum {
    KV_MELODIC = 8,                      /* instruments 0..7 */
    KV_KIT = 8,                          /* instrument 8: the percussion kit */
    KV_NINST = 9,
    KV_PADS = 8,
    KV_PARTS = 7,                        /* part 0: the keyboard; 1..5: the players' (the demo); 6: the drone */
    KV_VOICES = 20                       /* the pool (the device measured 8 melodic notes at 35 % CPU) */
};
#define KV_SEMI (16777216 / 12)          /* a 12-TET semitone in the pitch unit */
#define KV_CENT (16777216 / 1200)
#define KV_MORPH_MAX 1000                /* the morph: 0 Halk .. 1000 Orkestra */
enum { KV_TUNE_MAKAM, KV_TUNE_TET, KV_TUNE_FOLLOW };   /* a part's tuning (kv_part_tuning); MAKAM: as given */

/* a part's flags (kv_part) */
#define KVP_RAW_PITCH 1u                 /* pitches as given: no instrument transpose (a score's sounding pitch) */
#define KVP_PAD_RETRIG 2u                /* the kit: a pad hit again restarts its oldest voice once 2 ring */

/* ---- control side (main loop) ---- */
void kv_init(void);
void kv_part(uint32_t part, uint32_t inst, uint32_t voices, uint32_t prio, uint32_t flags);  /* (re)assign a part */
void kv_part_free(uint32_t part);                               /* a player's part: its notes released, it goes */
void kv_part_morph(uint32_t part, int32_t m);                   /* 0..KV_MORPH_MAX */
void kv_part_knob(uint32_t part, uint32_t k, int32_t v);        /* K1..K3 as 0..2, 0..100 (50: as the patch) */
void kv_part_gain(uint32_t part, int32_t q12);                  /* the part's level, Q12 (4096: as the table) */
void kv_select(uint32_t inst);                                  /* part 0's instrument; its notes fade out first */
void kv_note_on(uint32_t id, int32_t pitch, uint32_t vel);     /* part 0. id: the key's identity (0..127) */
void kv_note_off(uint32_t id);
void kv_pad(uint32_t pad, uint32_t vel);                        /* part 0 on the kit: pad 0..7 (C .. G) */
void kv_all_off(void);                                          /* every part */
void kv_set_morph(int32_t m);                                   /* part 0's */
void kv_set_knob(uint32_t k, int32_t v);                        /* part 0's */
void kv_note_on_t(uint32_t id, int32_t pitch, int32_t dtet, uint32_t vel);   /* part 0, with its 12-TET twin */
void kv_retune(uint32_t part, uint32_t id, int32_t pitch, int32_t dtet);    /* a sounding note's new pitch */
void kv_part_tuning(uint32_t part, uint32_t mode);              /* KV_TUNE_* */
void kv_part_note_on(uint32_t part, uint32_t id, int32_t pitch, int32_t dtet, uint32_t vel);   /* any part */
void kv_part_note_off(uint32_t part, uint32_t id);
void kv_part_pad(uint32_t part, uint32_t pad, uint32_t vel);   /* a kit part's pad */
extern volatile int32_t kv_morph_mod;                           /* added to the morph, -1000..1000 */

/* ---- render side (audio interrupt: the clock hook, kv_midi) ---- */
void kv_set_clock(void (*fn)(void));     /* called at the start of every 32-sample step, before it renders */
void kv_r_note_on(uint32_t part, uint32_t id, int32_t pitch, uint32_t vel);
void kv_r_note_on_t(uint32_t part, uint32_t id, int32_t pitch, int32_t dtet, uint32_t vel);
void kv_r_note_off(uint32_t part, uint32_t id);
void kv_r_pad(uint32_t part, uint32_t pad, uint32_t vel, int32_t tune);   /* tune: pitch offset (pitched drums) */
void kv_r_part_off(uint32_t part);       /* the part's held notes released */
void kv_r_part(uint32_t part, uint32_t inst, uint32_t voices, uint32_t prio, uint32_t flags);   /* kv_part, now */

/* ---- readouts (any side) ---- */
const kinst_t *kv_info(uint32_t inst);                          /* 0..7 */
const kpad_t *kv_pad_info(uint32_t pad);
const kkit_t *kv_kit(void);
uint32_t kv_notes(void);                 /* voices sounding, every part */
uint32_t kv_part_notes(uint32_t part);   /* voices sounding in a part */
uint32_t kv_capacity(void);              /* voices part 0 may have now (its limit, or less on overload) */
uint32_t kv_overloads(void);             /* times the render ran out of time */
int32_t kv_morph_now(void);              /* part 0's morph as it sounds (smoothed, modulation added), 0..1000 */
int32_t kv_tune_blend(uint32_t part);    /* the part's tuning blend as it sounds: 0 makam .. 32768 12-TET */
int32_t kv_sounding_pitch(uint32_t part, uint32_t id);   /* a held note's pitch as it sounds, no vibrato (tests) */
uint32_t kv_cost(void);                  /* FM notes rendered in the last step (a crossfaded voice is two) */
uint32_t kv_cost_peak(void);             /* the most since the last call (then reset) */

/* ---- render side ---- */
void kv_render(float *out, uint32_t n);  /* n mono samples (a multiple of 32), 1.0 = full scale */
void kv_midi(uint32_t status, uint32_t d1, uint32_t d2);      /* a note message, played on part 0 */
void kv_overload(void);                  /* the render took too long: shed a voice, lowest priority first */
