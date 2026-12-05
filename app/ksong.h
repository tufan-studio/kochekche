/* SPDX-License-Identifier: GPL-3.0-only */
/* Kochekche: the song table's format (tools/midi2song.py writes app/gen/songs.h in it).
 *
 * A song: its tempo, meter and loop length, its lanes (each played by one instrument as one part of the voice
 * layer: kvoice.h) and its sources (the MIDI tracks folded into the lanes, each with its lane and, on a kit lane,
 * its pad), then one event stream in time order:
 *   varint delta ticks (7 bits a byte, the high bit: more follow, the most significant first)
 *   byte: source (low 4 bits) | flags << 4 (bit 0: a fine-pitch byte follows: reserved for the makam grid)
 *   a note (source 0..14): pitch, velocity (1..127), varint duration in ticks
 *   a control (source 15): type 1 tempo: varint BPM x 100; type 2 meter: numerator, denominator
 * Pitches are sounding pitches (the lanes ignore an instrument's keyboard transpose). A pitched pad plays the note
 * minus the pad's Orkestra note as its pitch offset; an unpitched one only takes the note as its trigger. */
#pragma once
#include <stdint.h>

#define KSONG_FORMAT 1
#define KSONG_CONTROL 15u
#define KSONG_NOPAD 0xFFu

typedef struct {
    char name[10];                       /* ASCII caps */
    uint8_t inst;                        /* 0..8 (8: the kit) */
    uint8_t voices;                      /* the most at once */
    uint8_t prio;                        /* higher keeps its voices when the engine runs short */
    uint8_t flags;                       /* (none yet) */
    uint16_t gain_q12;                   /* the lane's level, Q12 (4096: 0 dB) */
} ksong_lane_t;

typedef struct {
    uint8_t lane;
    uint8_t pad;                         /* the kit's pad 0..7, or KSONG_NOPAD */
    uint8_t pitched;                     /* a pad: the note moves its pitch */
    uint8_t rsv;
} ksong_src_t;

typedef struct {
    char name[16];
    uint16_t ppq;
    uint16_t bpm100;                     /* the starting tempo, BPM x 100 */
    uint8_t num, den;                    /* the starting meter */
    uint32_t length;                     /* the loop, in ticks (whole bars) */
    uint16_t nnotes;
    uint8_t nlanes, nsrc;
    const ksong_lane_t *lane;
    const ksong_src_t *src;
    const uint8_t *ev;
    uint32_t ev_len;
} ksong_t;

/* the songs, if the generator ran; else none (the demo says NO SONG) */
#if defined(__has_include)
#if __has_include("songs.h")
#include "songs.h"
#endif
#endif
#ifndef KSONG_N
#define KSONG_N 0
static const ksong_t *const KSONGS = 0;
#endif
