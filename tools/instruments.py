#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Kochekche: THE instrument table. Every sound of the firmware is defined here, and only here.

Run `tools/instruments.py app/gen/instruments.h` (tools/build.sh does) to generate the C table the firmware reads.
The generator checks the table: names in plain ASCII, values in range, and that a pair which interpolates its
parameters (crossfade=False) shares its algorithm and its operators' frequency ratios, so the morph never sweeps a
partial through inharmonic territory. Pairs that cannot share them crossfade instead (crossfade=True).

Each instrument is two FM patches for the 6-operator engine (msfa / DX7 layout): its Halk (folk) form and its
Orkestra (orchestral) form. Units are the DX7's:
  envelope rates 0..99 (99 fastest), levels 0..99; output level 0..99 (about 0.75 dB a step);
  ratio: a frequency multiple of the note (0.5 .. 31.99); hz: a fixed frequency (1 .. 9772 Hz) for drums;
  vel: velocity sensitivity 0..7; det: detune -7..+7; rs: rate scaling 0..7 (higher notes decay faster);
  ks: keyboard level scaling (breakpoint MIDI note, left depth, right depth, left curve, right curve; curves
      0 -LIN, 1 -EXP, 2 +EXP, 3 +LIN), mostly used to tame the modulators of high notes.
Operators are listed OP1 .. OP6. All patches here use all six operators.
"""
import math
import sys
from pathlib import Path

ENV_HELD = (85, 40, 30, 60, 99, 96, 93, 0)      # a sustained wind or bowed tone (r1..r4, l1..l4)


def op(ratio=1.0, out=99, env=ENV_HELD, vel=2, det=0, rs=1, ks=None, hz=None):
    """one operator: a frequency multiple of the note (ratio), or a fixed frequency (hz, drums)"""
    return dict(ratio=ratio, out=out, env=env, vel=vel, det=det, rs=rs, ks=ks or (60, 0, 0, 0, 0), hz=hz)


def patch(name, alg, fb, ops, penv=(99, 99, 99, 99, 50, 50, 50, 50)):
    """a voice: algorithm 1..32, feedback 0..7 (on the algorithm's feedback operator), OP1..OP6, pitch envelope
    (r1..r4, l1..l4; 50 = no change; it starts from l4)"""
    assert len(ops) == 6
    return dict(name=name, alg=alg, fb=fb, ops=ops, penv=penv)


def mod_ks():
    """a modulator's level falls off above middle C (brightness evened out across the keyboard)"""
    return (60, 0, 24, 0, 0)


# ------------------------------------------------------------------------------------------- melodic ---
# All eight pairs use algorithm 5: three two-operator stacks, OP2->OP1, OP4->OP3 and OP6(feedback)->OP5.
# Stack 1 is the body, stack 2 the formant (nasal / metallic colour), stack 3 a layer (rasp, breath, octave).

def env(r1, r2, r3, r4, l1, l2, l3, l4=0):
    return (r1, r2, r3, r4, l1, l2, l3, l4)


# 1 ZURNA / OBUA+PIKOLO: loud, nasal, buzzy double reed  ->  oboe doubled an octave up by the piccolo
ZURNA = patch("ZURNA", 5, 6, [
    op(1, 99, env(88, 40, 30, 62, 99, 96, 94), vel=2),                       # body
    op(1, 86, env(92, 45, 30, 62, 99, 92, 88), vel=3, ks=mod_ks()),          # saw-bright reed
    op(3, 84, env(88, 40, 30, 62, 99, 95, 93), vel=2),                       # nasal formant (3rd harmonic)
    op(1, 74, env(92, 45, 30, 62, 99, 92, 90), vel=3, ks=mod_ks()),
    op(2, 74, env(88, 40, 30, 62, 99, 95, 93), vel=2),                       # octave layer, buzzed
    op(1, 80, env(92, 40, 30, 62, 99, 94, 92), vel=2, ks=mod_ks()),          # feedback: the buzz
], penv=(60, 99, 99, 70, 50, 50, 50, 46))                                    # a small scoop into the note
OBUA_PIKOLO = patch("OBUA+PIKOL", 5, 1, [
    op(1, 95, env(78, 40, 30, 62, 99, 96, 94), vel=2),
    op(1, 70, env(80, 45, 30, 62, 99, 90, 86), vel=3, ks=mod_ks()),          # less bright than the zurna
    op(3, 84, env(78, 40, 30, 62, 99, 95, 93), vel=2),                       # the oboe's nasal formant
    op(1, 60, env(80, 45, 30, 62, 99, 92, 90), vel=3, ks=mod_ks()),
    op(2, 88, env(72, 40, 30, 62, 99, 95, 93), vel=1),                       # the piccolo: a clean octave
    op(1, 32, env(80, 40, 30, 62, 99, 94, 92), vel=2, ks=mod_ks()),
], penv=(80, 99, 99, 80, 50, 50, 50, 49))

# 2 KAVAL / FLUT: hollow, breathy shepherd's flute  ->  orchestral flute
# OP2 at ratio 2 gives the odd harmonics of a hollow tone; stack 3 is breath: OP6 at full feedback is noise,
# heard through OP5 (pitch-tracking, a band around the 4th harmonic) with a chiff at the attack.
KAVAL = patch("KAVAL", 5, 7, [
    op(1, 99, env(70, 40, 30, 55, 99, 97, 95), vel=2),
    op(2, 66, env(72, 40, 30, 55, 99, 94, 92), vel=3, ks=mod_ks()),
    op(1, 72, env(70, 40, 30, 55, 99, 97, 95), vel=2, det=3),               # a second body, detuned: air
    op(1, 42, env(72, 40, 30, 55, 99, 94, 92), vel=3, ks=mod_ks()),
    op(4, 72, env(95, 50, 40, 55, 99, 74, 76), vel=3),                       # breath band, chiff then steady
    op(5, 99, env(99, 99, 99, 55, 99, 99, 99), vel=0),                       # noise (feedback 7)
])
FLUT = patch("FLUT", 5, 7, [
    op(1, 99, env(74, 40, 30, 55, 99, 97, 95), vel=2),
    op(2, 52, env(76, 40, 30, 55, 99, 94, 92), vel=3, ks=mod_ks()),          # purer: fewer odd harmonics
    op(1, 62, env(74, 40, 30, 55, 99, 97, 95), vel=2, det=1),
    op(1, 30, env(76, 40, 30, 55, 99, 94, 92), vel=3, ks=mod_ks()),
    op(4, 58, env(95, 55, 40, 55, 99, 64, 60), vel=3),                       # less breath
    op(5, 99, env(99, 99, 99, 55, 99, 99, 99), vel=0),
])

# 3 KLARNET (Roman, G clarinet) / KLARINET: both odd-harmonic clarinets; the Roman one brighter, raspier, with
# a wide vibrato and long glissando (glide in the instrument entry), the orchestral one round and short-glided
KLARNET = patch("KLARNET", 5, 6, [
    op(1, 99, env(84, 40, 30, 60, 99, 97, 95), vel=2),
    op(2, 80, env(86, 42, 30, 60, 99, 94, 91), vel=3, ks=mod_ks()),          # odd harmonics, bright
    op(3, 72, env(84, 40, 30, 60, 99, 96, 94), vel=2),
    op(2, 66, env(86, 42, 30, 60, 99, 92, 90), vel=3, ks=mod_ks()),
    op(1, 60, env(84, 40, 30, 60, 99, 95, 93), vel=2, det=2),                # reed rasp
    op(1, 70, env(90, 40, 30, 60, 99, 94, 92), vel=3, ks=mod_ks()),
])
KLARINET = patch("KLARINET", 5, 3, [
    op(1, 99, env(78, 40, 30, 60, 99, 97, 95), vel=2),
    op(2, 70, env(80, 42, 30, 60, 99, 93, 90), vel=3, ks=mod_ks()),
    op(3, 66, env(78, 40, 30, 60, 99, 96, 94), vel=2),
    op(2, 50, env(80, 42, 30, 60, 99, 92, 90), vel=3, ks=mod_ks()),
    op(1, 40, env(78, 40, 30, 60, 99, 95, 93), vel=2, det=1),
    op(1, 45, env(84, 40, 30, 60, 99, 94, 92), vel=3, ks=mod_ks()),
])

# 4 BAGLAMA / PIZZ. YAYLILAR: bright metallic pluck of paired (and octave) steel courses  ->  string section
# pizzicato, woody and short
PLUCK_B = env(99, 38, 30, 50, 99, 60, 0)
BAGLAMA = patch("BAGLAMA", 5, 4, [
    op(1, 99, PLUCK_B, vel=2, det=-2, rs=3),
    op(1, 86, env(99, 60, 35, 50, 99, 55, 0), vel=4, rs=3, ks=mod_ks()),     # metallic attack, fast
    op(1, 92, PLUCK_B, vel=2, det=3, rs=3),                                  # the course's second string
    op(3, 78, env(99, 70, 40, 50, 99, 40, 0), vel=4, rs=3, ks=mod_ks()),     # steel shimmer
    op(2, 80, env(99, 42, 30, 50, 99, 55, 0), vel=2, rs=3),                  # octave string
    op(1, 60, env(99, 60, 35, 50, 99, 50, 0), vel=3, rs=3, ks=mod_ks()),
])
PLUCK_P = env(99, 45, 36, 55, 99, 48, 0)
PIZZ = patch("PIZZ YAYLI", 5, 2, [
    op(1, 99, PLUCK_P, vel=3, det=-1, rs=3),
    op(1, 70, env(99, 60, 38, 55, 99, 38, 0), vel=4, rs=3, ks=mod_ks()),     # woody
    op(1, 80, PLUCK_P, vel=3, det=1, rs=3),                                  # the section's spread
    op(3, 50, env(99, 70, 42, 55, 99, 20, 0), vel=4, rs=3, ks=mod_ks()),
    op(2, 55, env(99, 50, 38, 55, 99, 40, 0), vel=3, rs=3),
    op(1, 40, env(99, 60, 38, 55, 99, 32, 0), vel=3, rs=3, ks=mod_ks()),
])

# 5 KANUN / ARP+CHELESTA: bright plucked zither, long ring  ->  harp (stack 1, 2) with celesta (stack 3: an
# octave up, a 7:2 modulator for its bell). The kanun keeps the bell layer faint, as metallic shimmer.
RING = env(99, 30, 22, 40, 99, 75, 0)
KANUN = patch("KANUN", 5, 0, [
    op(1, 99, RING, vel=2, rs=2),
    op(1, 80, env(99, 55, 30, 40, 99, 50, 0), vel=4, rs=2, ks=mod_ks()),     # bright pluck
    op(1, 90, RING, vel=2, det=2, rs=2),                                     # double courses
    op(3, 70, env(99, 60, 30, 40, 99, 40, 0), vel=4, rs=2, ks=mod_ks()),     # zither metal
    op(2, 55, env(99, 40, 30, 40, 99, 50, 0), vel=2, rs=2),
    op(3.5, 45, env(99, 50, 30, 40, 99, 40, 0), vel=3, rs=2, ks=mod_ks()),
])
ARP_CHELESTA = patch("ARP+CHELES", 5, 0, [
    op(1, 99, env(99, 28, 20, 40, 99, 75, 0), vel=2, rs=2),
    op(1, 62, env(99, 50, 30, 40, 99, 40, 0), vel=3, rs=2, ks=mod_ks()),     # round harp pluck
    op(1, 40, env(99, 28, 20, 40, 99, 75, 0), vel=2, det=1, rs=2),
    op(3, 40, env(99, 60, 30, 40, 99, 30, 0), vel=3, rs=2, ks=mod_ks()),
    op(2, 88, env(99, 35, 30, 40, 99, 50, 0), vel=2, rs=2),                  # celesta, an octave up
    op(3.5, 68, env(99, 48, 30, 40, 99, 45, 0), vel=3, rs=2, ks=mod_ks()),   # its bell (7:2 against OP5)
])

# 6 KEMENCHE / KEMAN: bowed, nasal, rough  ->  violin, richer and smoother. The modulators' attack is slower
# than the carriers': the bow's bloom.
KEMENCHE = patch("KEMENCHE", 5, 7, [
    op(1, 99, env(65, 40, 30, 60, 99, 96, 93), vel=2),
    op(1, 80, env(55, 40, 30, 60, 99, 93, 90), vel=3, ks=mod_ks()),          # saw-bright bowing
    op(2, 82, env(65, 40, 30, 60, 99, 95, 93), vel=2),                       # nasal
    op(1, 74, env(55, 40, 30, 60, 99, 93, 90), vel=3, ks=mod_ks()),
    op(1, 66, env(65, 40, 30, 60, 99, 95, 93), vel=2, det=2),
    op(1, 70, env(60, 40, 30, 60, 99, 92, 90), vel=3, ks=mod_ks()),          # bow rasp (feedback 7)
])
KEMAN = patch("KEMAN", 5, 5, [
    op(1, 99, env(55, 40, 30, 60, 99, 96, 94), vel=2),
    op(1, 78, env(48, 40, 30, 60, 99, 94, 92), vel=3, ks=mod_ks()),
    op(2, 70, env(55, 40, 30, 60, 99, 95, 93), vel=2),
    op(1, 60, env(48, 40, 30, 60, 99, 93, 90), vel=3, ks=mod_ks()),
    op(1, 80, env(55, 40, 30, 60, 99, 95, 93), vel=2, det=2),               # fuller body
    op(1, 55, env(50, 40, 30, 60, 99, 92, 90), vel=3, ks=mod_ks()),
])

# 7 MEY / FAGOT: soft, dark, mournful reed  ->  bassoon, reedier. Played an octave down: the bass voice.
MEY = patch("MEY", 5, 7, [
    op(1, 99, env(62, 40, 30, 55, 99, 97, 95), vel=2),
    op(1, 62, env(60, 40, 30, 55, 99, 94, 92), vel=3, ks=mod_ks()),          # soft
    op(2, 60, env(62, 40, 30, 55, 99, 96, 94), vel=2),
    op(1, 40, env(60, 40, 30, 55, 99, 94, 92), vel=3, ks=mod_ks()),
    op(3, 58, env(90, 50, 40, 55, 99, 72, 70), vel=3),                       # breath band
    op(5, 99, env(99, 99, 99, 55, 99, 99, 99), vel=0),                       # noise (feedback 7)
])
FAGOT = patch("FAGOT", 5, 7, [
    op(1, 99, env(70, 40, 30, 55, 99, 97, 95), vel=2),
    op(1, 76, env(70, 40, 30, 55, 99, 94, 92), vel=3, ks=mod_ks()),          # reedy
    op(2, 74, env(70, 40, 30, 55, 99, 96, 94), vel=2),
    op(1, 60, env(70, 40, 30, 55, 99, 94, 92), vel=3, ks=mod_ks()),
    op(3, 38, env(90, 50, 40, 55, 99, 60, 55), vel=3),
    op(5, 99, env(99, 99, 99, 55, 99, 99, 99), vel=0),
])

# 8 BORU / TROMPET: folk horn, rough and scooped  ->  trumpet, bright and clean (Erkin's trumpet writing).
# Brass: the modulators open more slowly than the carriers, so the tone brightens as it speaks.
BORU = patch("BORU", 5, 6, [
    op(1, 99, env(72, 40, 30, 60, 99, 96, 94), vel=2),
    op(1, 84, env(58, 40, 30, 60, 99, 90, 88), vel=4, ks=mod_ks()),
    op(1, 80, env(72, 40, 30, 60, 99, 95, 93), vel=2, det=3),
    op(1, 78, env(58, 40, 30, 60, 99, 90, 88), vel=4, ks=mod_ks()),
    op(2, 50, env(72, 40, 30, 60, 99, 95, 93), vel=2),
    op(1, 72, env(62, 40, 30, 60, 99, 92, 90), vel=3, ks=mod_ks()),          # rough (feedback 6)
], penv=(55, 99, 99, 70, 50, 50, 50, 44))                                    # a wide scoop
TROMPET = patch("TROMPET", 5, 3, [
    op(1, 99, env(80, 40, 30, 60, 99, 96, 94), vel=2),
    op(1, 82, env(66, 40, 30, 60, 99, 90, 88), vel=4, ks=mod_ks()),
    op(1, 72, env(80, 40, 30, 60, 99, 95, 93), vel=2, det=1),
    op(1, 72, env(66, 40, 30, 60, 99, 90, 88), vel=4, ks=mod_ks()),
    op(2, 60, env(80, 40, 30, 60, 99, 95, 93), vel=2),
    op(1, 50, env(70, 40, 30, 60, 99, 92, 90), vel=3, ks=mod_ks()),
], penv=(75, 99, 99, 75, 50, 50, 50, 48))


def inst(halk, ork, mode, h, o, crossfade=False, voices=1, glide=(0, 0), vib=(5.5, 250, 30), knobs=(50, None, 50),
         gain=0, transpose=0, caps=("RAW", "BLEND", "SECTION")):
    """an instrument. mode: mono / poly. voices: notes at once (mono: 1). glide: legato glide time 0..99 at the
    Halk and Orkestra ends. vib: vibrato rate (Hz), onset delay (ms), default depth (the K2 knob, 0..100).
    knobs: K1 BRIGHT, K2 VIBRATO (None: vib's depth), K3 ATTACK defaults (0..100, 50 = the patch as written).
    gain: output trim (dB). transpose: semitones. caps: the morph overlay's captions at 0, 50 and 100 %."""
    return dict(halk=halk, ork=ork, mode=mode, h=h, o=o, crossfade=crossfade, voices=voices, glide=glide,
                vib=vib, knobs=(knobs[0], vib[2] if knobs[1] is None else knobs[1], knobs[2]), gain=gain,
                transpose=transpose, caps=caps)


MELODIC = [
    inst("ZURNA", "OBUA+PIKOLO", "mono", ZURNA, OBUA_PIKOLO, glide=(10, 4), vib=(6.0, 200, 35), gain=-3,
         caps=("RAW REED", "BLEND", "SECTION")),
    inst("KAVAL", "FLUT", "mono", KAVAL, FLUT, glide=(8, 4), vib=(5.0, 300, 25),
         caps=("BREATH", "BLEND", "PURE")),
    inst("KLARNET", "KLARINET", "mono", KLARNET, KLARINET, glide=(45, 12), vib=(6.5, 150, 45), gain=-2,
         caps=("ROMAN", "BLEND", "CLASSICAL")),
    inst("BAGLAMA", "PIZZ. YAYLILAR", "poly", BAGLAMA, PIZZ, voices=12, vib=(5.5, 400, 0), gain=-4,
         caps=("STEEL", "BLEND", "PIZZICATO")),
    inst("KANUN", "ARP+CHELESTA", "poly", KANUN, ARP_CHELESTA, voices=12, vib=(5.5, 400, 0), gain=-4,
         caps=("ZITHER", "BLEND", "HARP+BELL")),
    inst("KEMENCHE", "KEMAN", "mono", KEMENCHE, KEMAN, glide=(14, 8), vib=(5.0, 300, 40), gain=-3,
         caps=("ROUGH BOW", "BLEND", "VIOLIN")),
    inst("MEY", "FAGOT", "mono", MEY, FAGOT, glide=(12, 6), vib=(4.5, 350, 25), transpose=-12,
         caps=("DARK REED", "BLEND", "BASSOON")),
    inst("BORU", "TROMPET", "mono", BORU, TROMPET, glide=(10, 4), vib=(5.5, 250, 25), gain=-3,
         caps=("FOLK HORN", "BLEND", "FANFARE")),
]

# ---------------------------------------------------------------------------------------- percussion ---
# One-shot drums: fixed-frequency operators, the sustain levels 0 (a hit rings out whether the key is held or not).
# Noise is an operator at full feedback (7) modulating a high fixed carrier. Every pad crossfades: the two forms
# of a pad are different instruments, not one instrument in two styles.
NOISE = op(hz=3000, out=99, env=(99, 99, 99, 99, 99, 99, 99, 0), vel=0, rs=0)


def hit(r2, l1=99, r1=99, r3=99):
    """a one-shot: attack r1, decay r2 to silence"""
    return (r1, r2, r3, 60, l1, 0, 0, 0)


def drum(name, ops, alg=5, fb=7, penv=(99, 99, 99, 99, 50, 50, 50, 50)):
    return patch(name, alg, fb, ops, penv)


# a falling pitch for skins: starts at l4 (above 50), falls to 50 at r1
def drop(depth, rate):
    return (rate, 99, 99, 99, 50, 50, 50, 50 + depth)


DAVUL = drum("DAVUL", [
    op(1, 99, hit(44), vel=2, rs=0),                       # the boom (played at its pad's note, G1)
    op(1, 60, hit(70), vel=4, rs=0),                       # its thud
    op(hz=180, out=78, env=hit(70), vel=3, rs=0),          # skin slap
    op(hz=1300, out=74, env=hit(78), vel=4, rs=0),
    op(hz=2000, out=74, env=hit(86), vel=4, rs=0),         # the mallet's noise
    NOISE], penv=drop(14, 62))
TIMPANI = drum("TIMPANI", [
    op(1, 99, hit(32, r1=92), vel=3, rs=0),                # tuned, long (F2)
    op(1, 46, hit(55, r1=92), vel=4, rs=0),
    op(1.5, 80, hit(35, r1=92), vel=3, rs=0),              # the drum's 3:2 partial
    op(1, 30, hit(60), vel=4, rs=0),
    op(2, 70, hit(38, r1=92), vel=3, rs=0),
    op(hz=600, out=60, env=hit(85), vel=4, rs=0)], fb=3, penv=drop(4, 70))
CHIRPI = drum("CHIRPI", [
    op(hz=1200, out=92, env=hit(88), vel=2, rs=0),         # the thin stick's click
    op(hz=2600, out=80, env=hit(92), vel=4, rs=0),
    op(hz=3500, out=74, env=hit(90), vel=3, rs=0),
    op(hz=5200, out=60, env=hit(92), vel=4, rs=0),
    op(hz=5000, out=76, env=hit(92), vel=3, rs=0),
    NOISE])
BASS_DRUM = drum("BASS DRUM", [
    op(1, 99, hit(36), vel=2, rs=0),                       # deep and long (E1)
    op(1, 52, hit(66), vel=4, rs=0),
    op(hz=90, out=70, env=hit(50), vel=3, rs=0),
    op(hz=240, out=55, env=hit(80), vel=4, rs=0),
    op(hz=300, out=66, env=hit(84), vel=4, rs=0),          # the felt beater
    NOISE], penv=drop(6, 66))
DUM = drum("DUM", [
    op(1, 99, hit(52), vel=2, rs=0),                       # darbuka's open bass stroke (G2)
    op(1, 55, hit(72), vel=4, rs=0),
    op(1.5, 60, hit(60), vel=3, rs=0),
    op(1, 40, hit(75), vel=4, rs=0),
    op(hz=2000, out=55, env=hit(88), vel=3, rs=0),
    NOISE], penv=drop(8, 70))
SNARE = drum("SNARE", [
    op(hz=185, out=86, env=hit(70), vel=2, rs=0),          # the shell
    op(hz=330, out=60, env=hit(76), vel=4, rs=0),
    op(hz=330, out=70, env=hit(72), vel=3, rs=0),
    op(hz=500, out=50, env=hit(80), vel=4, rs=0),
    op(hz=4000, out=96, env=hit(58), vel=3, rs=0),         # the wires
    NOISE])
TEK = drum("TEK", [
    op(hz=620, out=95, env=hit(62), vel=2, rs=0),          # darbuka's rim: ringing, high
    op(hz=1500, out=62, env=hit(80), vel=4, rs=0),
    op(hz=2400, out=72, env=hit(70), vel=3, rs=0),
    op(hz=3600, out=66, env=hit(76), vel=4, rs=0),
    op(hz=5000, out=70, env=hit(90), vel=3, rs=0),         # the finger's click
    NOISE])
RIMSHOT = drum("RIMSHOT", [
    op(hz=500, out=90, env=hit(75), vel=2, rs=0),
    op(hz=1300, out=70, env=hit(82), vel=4, rs=0),
    op(hz=1700, out=86, env=hit(80), vel=3, rs=0),         # the crack
    op(hz=2300, out=80, env=hit(84), vel=4, rs=0),
    op(hz=5000, out=82, env=hit(82), vel=3, rs=0),
    NOISE])
KA = drum("KA", [
    op(hz=330, out=86, env=hit(76), vel=2, rs=0),          # darbuka's muted slap
    op(hz=700, out=60, env=hit(80), vel=4, rs=0),
    op(hz=900, out=72, env=hit(78), vel=3, rs=0),
    op(hz=1400, out=55, env=hit(82), vel=4, rs=0),
    op(hz=1800, out=86, env=hit(80), vel=3, rs=0),         # the slap's noise
    NOISE])
SNARE_GHOST = drum("SNR GHOST", [
    op(hz=185, out=78, env=hit(76), vel=3, rs=0),
    op(hz=330, out=50, env=hit(80), vel=4, rs=0),
    op(hz=330, out=60, env=hit(78), vel=3, rs=0),
    op(hz=500, out=40, env=hit(84), vel=4, rs=0),
    op(hz=4000, out=86, env=hit(68), vel=4, rs=0),         # a brush of the wires
    NOISE])
DEF = drum("DEF", [
    op(hz=110, out=92, env=hit(55), vel=2, rs=0),          # the frame drum's low thump
    op(hz=110, out=50, env=hit(75), vel=4, rs=0),
    op(hz=5200, out=70, env=hit(46), vel=3, rs=0),         # its jingles
    op(hz=7400, out=86, env=hit(50), vel=4, rs=0),
    op(hz=6000, out=62, env=hit(62), vel=3, rs=0),
    NOISE])
TAMBOURINE = drum("TAMBOURIN", [
    op(hz=250, out=50, env=hit(80), vel=2, rs=0),
    op(hz=250, out=30, env=hit(85), vel=4, rs=0),
    op(hz=6000, out=86, env=hit(52), vel=3, rs=0),         # bright jingles
    op(hz=8700, out=88, env=hit(54), vel=4, rs=0),
    op(hz=9000, out=82, env=hit(55), vel=3, rs=0),
    NOISE])
ZIL = drum("ZIL", [
    op(hz=2700, out=92, env=hit(46), vel=2, rs=0),         # finger cymbals, struck together: inharmonic
    op(hz=3900, out=78, env=hit(50), vel=3, rs=0),
    op(hz=4100, out=80, env=hit(48), vel=2, rs=0),
    op(hz=6600, out=72, env=hit(52), vel=3, rs=0),
    op(hz=8000, out=58, env=hit(85), vel=3, rs=0),         # the clash
    NOISE])
TRIANGLE = drum("TRIANGLE", [
    op(hz=1900, out=90, env=hit(24), vel=2, rs=0),         # a long pure ring
    op(hz=5200, out=50, env=hit(40), vel=3, rs=0),
    op(hz=4870, out=56, env=hit(28), vel=2, rs=0),
    op(hz=7300, out=40, env=hit(40), vel=3, rs=0),
    op(hz=7300, out=46, env=hit(30), vel=2, rs=0),
    op(hz=3000, out=30, env=hit(90), vel=3, rs=0)], fb=0)
ZIL_OPEN = drum("ZIL OPEN", [
    op(hz=2700, out=92, env=hit(30), vel=2, rs=0),         # left to ring
    op(hz=3900, out=78, env=hit(36), vel=3, rs=0),
    op(hz=4100, out=80, env=hit(32), vel=2, rs=0),
    op(hz=6600, out=72, env=hit(40), vel=3, rs=0),
    op(hz=8000, out=58, env=hit(85), vel=3, rs=0),
    NOISE])
BELLS = drum("BELLS", [
    op(1, 95, hit(22), vel=2, rs=0),                       # tubular bell (C5): inharmonic partials
    op(3.5, 70, hit(30), vel=3, rs=0),
    op(2.76, 75, hit(25), vel=2, rs=0),
    op(5.4, 55, hit(34), vel=3, rs=0),
    op(5.4, 60, hit(30), vel=2, rs=0),
    op(1, 30, hit(60), vel=3, rs=0)], fb=0)

# key (pitch class), Halk, Orkestra, the MIDI note each form plays at (ratio operators follow it), trim (dB)
PADS = [
    ("C", "DAVUL", "TIMPANI", DAVUL, TIMPANI, 31, 41, 0),
    ("C#", "CHIRPI", "BASS DRUM", CHIRPI, BASS_DRUM, 60, 28, -2),
    ("D", "DUM", "SNARE", DUM, SNARE, 43, 60, 0),
    ("D#", "TEK", "RIMSHOT", TEK, RIMSHOT, 60, 60, -2),
    ("E", "KA", "SNARE GHOST", KA, SNARE_GHOST, 60, 60, -4),
    ("F", "DEF", "TAMBOURINE", DEF, TAMBOURINE, 60, 60, -3),
    ("F#", "ZIL", "TRIANGLE", ZIL, TRIANGLE, 60, 60, -6),
    ("G", "ZIL OPEN", "BELLS", ZIL_OPEN, BELLS, 60, 72, -6),
]
KIT = dict(halk="KIT", ork="PERKUSYON", knobs=(50, 50, 50), caps=("HALK KIT", "BLEND", "ORKESTRA"), voices=8)

# ------------------------------------------------------------------------------------------ generator ---
ASCII_OK = set(map(chr, range(32, 127)))


def ascii_name(s, what):
    assert set(s) <= ASCII_OK, f"{what}: {s!r} is not plain ASCII (romanise: ch, sh, i, g, o, u)"
    return s


def ratio_code(r):
    """a ratio as DX7 coarse (0 = 0.5) and fine (0..99, x (1 + fine / 100))"""
    if r < 1:
        assert abs(r - 0.5) < 1e-6, r
        return 0, 0
    c = int(r)
    f = int(round((r / c - 1) * 100))
    assert 0 <= f <= 99 and c <= 31, r
    return c, f


def hz_code(hz):
    """a fixed frequency as DX7 coarse 0..3 and fine 0..99: 10^(coarse + fine / 100) Hz"""
    x = math.log10(hz)
    c = min(3, int(x))
    f = int(round((x - c) * 100))
    if f > 99:
        c, f = c + 1, f - 100
    assert 0 <= c <= 3 and 0 <= f <= 99, hz
    return c, f


def op_bytes(o):
    r1, r2, r3, r4, l1, l2, l3, l4 = o["env"]
    bp, ld, rd, lc, rc = o["ks"]
    if o["hz"]:
        mode, (fc, ff) = 1, hz_code(o["hz"])
    else:
        mode, (fc, ff) = 0, ratio_code(o["ratio"])
    b = [r1, r2, r3, r4, l1, l2, l3, l4, max(0, min(99, bp - 21)), ld, rd, lc, rc, o["rs"], 0, o["vel"],
         o["out"], mode, fc, ff, o["det"] + 7]
    for v, hi in zip(b, [99] * 8 + [99, 99, 99, 3, 3, 7, 3, 7, 99, 1, 31, 99, 14]):
        assert 0 <= v <= hi, (b, v)
    return b


def patch_bytes(p):
    """the 155-byte voice, OP6 first (the order fm6_core.c reads)"""
    b = []
    for o in reversed(p["ops"]):
        b += op_bytes(o)
    pr1, pr2, pr3, pr4, pl1, pl2, pl3, pl4 = p["penv"]
    #     pitch env, algorithm, feedback, osc sync, LFO speed/delay/pmd/amd/sync/wave, pms, transpose (none)
    b += [pr1, pr2, pr3, pr4, pl1, pl2, pl3, pl4, p["alg"] - 1, p["fb"], 1, 35, 0, 0, 0, 0, 4, 0, 24]
    name = ascii_name(p["name"], "patch")[:10].ljust(10)
    b += [ord(c) for c in name]
    assert len(b) == 155
    return b


def check_pair(a, b, what):
    """an interpolated pair: one algorithm, and each operator the same kind and frequency"""
    assert a["alg"] == b["alg"], f"{what}: algorithms differ ({a['alg']}, {b['alg']}): set crossfade=True"
    for k, (x, y) in enumerate(zip(a["ops"], b["ops"])):
        same = (x["hz"] == y["hz"]) if (x["hz"] or y["hz"]) else abs(x["ratio"] - y["ratio"]) < 1e-9
        assert same, f"{what}: OP{k + 1}'s frequency differs: set crossfade=True"


def gain_q12(db):
    return int(round(4096 * 10 ** (db / 20)))


def c_patch(name, p):
    b = patch_bytes(p)
    return [f"static const uint8_t {name}[155] = {{  /* {p['name']} */"] + \
        ["    " + ", ".join(str(v) for v in b[i:i + 21]) + "," for i in range(0, 155, 21)] + ["};"]


def c_str(s):
    return '"' + ascii_name(s, "name") + '"'


def main(out):
    L = ["/* generated by tools/instruments.py (the instrument table): edit that file, not this one */",
         "#pragma once", '#include "kinst.h"', ""]
    for i, m in enumerate(MELODIC):
        if not m["crossfade"]:
            check_pair(m["h"], m["o"], m["halk"])
        L += c_patch(f"KP_{i}_H", m["h"]) + c_patch(f"KP_{i}_O", m["o"])
    for i, p in enumerate(PADS):
        L += c_patch(f"KD_{i}_H", p[3]) + c_patch(f"KD_{i}_O", p[4])
    L.append("")
    L.append(f"static const kinst_t KINST[{len(MELODIC)}] = {{")
    for i, m in enumerate(MELODIC):
        rate, delay, _ = m["vib"]
        caps = ", ".join(c_str(c) for c in m["caps"])
        L.append(f"    {{{c_str(m['halk'])}, {c_str(m['ork'])}, {{{caps}}}, "
                 f"{'KMODE_MONO' if m['mode'] == 'mono' else 'KMODE_POLY'}, {int(m['crossfade'])}, {m['voices']}, "
                 f"{{{m['glide'][0]}, {m['glide'][1]}}}, {int(round(rate * 10))}, {delay // 10}, "
                 f"{{{', '.join(str(k) for k in m['knobs'])}}}, {gain_q12(m['gain'])}, {m['transpose']}, "
                 f"KP_{i}_H, KP_{i}_O}},")
    L.append("};")
    L.append(f"static const kpad_t KPAD[{len(PADS)}] = {{")
    for i, (key, h, o, _, _, nh, no, db) in enumerate(PADS):
        L.append(f"    {{{c_str(key)}, {c_str(h)}, {c_str(o)}, {{{nh}, {no}}}, {gain_q12(db)}, KD_{i}_H, KD_{i}_O}},")
    L.append("};")
    caps = ", ".join(c_str(c) for c in KIT["caps"])
    L.append(f"static const kkit_t KKIT = {{{c_str(KIT['halk'])}, {c_str(KIT['ork'])}, {{{caps}}}, "
             f"{KIT['voices']}, {{{', '.join(str(k) for k in KIT['knobs'])}}}}};")
    Path(out).parent.mkdir(parents=True, exist_ok=True)
    Path(out).write_text("\n".join(L) + "\n")
    print(f"instruments: {out} ({len(MELODIC)} melodic pairs, {len(PADS)} pads; "
          f"crossfade: {', '.join(m['halk'] for m in MELODIC if m['crossfade']) or 'none'} + the kit)")


if __name__ == "__main__":
    main(sys.argv[1])
