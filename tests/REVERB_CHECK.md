# Phase 7 test checklist: the reverb

Host (automatic): `./build.sh --host`, then `app/build/host/kochekche_host tests/reverb.txt OUT` and
`tools/rt60.py OUT/reverb_salon.wav OUT/reverb_acik.wav`. Every expectation must pass, and the earlier suites too.

What the host checks (tests/reverb.txt):
- SALON's decay time 2.2..2.6 s nominal (measured from the sound, tools/rt60.py: 2.1 s at SIZE 50; 1.75..2.45 s
  over SIZE: the damping shortens it), no echoes; the tail still sounding 1 s after a note;
- ACIK HAVA short (< 0.9 s nominal, 0.6 s measured), the first slapback strong; DISTANCE moves the echoes later
  (60..160 and 110..200 ms);
- RADYO short and bright (other line lengths: the return fades over, no click);
- AUTO: ACIK HAVA's decay and echoes at Halk, SALON's at Orkestra, gliding with K4;
- the sends page; at rest the network is not run (`rv_idle`); the tail rings out after the sequencer's stop; OFF
  fades the return out.

The cost: the reverb runs at 22.05 kHz (a 4-line network, two allpasses, the slapback taps). Measured on the host
with 8 KANUN notes: 9% (SALON) to 12% (RADYO) of the render's time, 0 at rest. The device's FM voices take about 35%
for 8 notes, so the reverb is about 3..5% of the device's CPU. On the FM-1: GLO + LFO on the Reverb screen says the
reverb's share and the whole render's since the last ask.

## By ear on the FM-1
| # | Do | Listen for |
|---|----|-----------|
| 1 | ACIK HAVA, ZURNA, short notes | a dry, open sound, a slapback or two off a wall; DISTANCE (K2) moves the wall away |
| 2 | SALON, KLARNET legato | a hall around it, highs softer in the tail, about 2 s |
| 3 | RADYO, BORU | a short bright plate, an 80s broadcast feel |
| 4 | AUTO, sweep K4 | open air at Halk, the hall growing toward Orkestra, no zipper noise |
| 5 | A pattern playing, stop | the tail rings out, no cut |
| 6 | The rhapsody, section to section | the tail carries over the boundary; a makam change does not cut it |
| 7 | TONE 0 .. 100 | darker .. brighter tail |
| 8 | GLO + LFO on the Reverb screen with 8 notes | the header says the reverb's share (expected 3..5%) |
