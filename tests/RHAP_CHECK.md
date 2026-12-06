# Phase 6 test checklist: the rhapsody, the accelerando, the morph lanes

Host (automatic): `./build.sh --host`, then `app/build/host/kochekche_host tests/rhapsody.txt OUT`. Every expectation
must pass, and the earlier suites too.

What the host checks (tests/rhapsody.txt):
- the KOCHEKCHE template from A to the end with nothing put in: A Semai at 70 with the drone; the BREAK (a silent
  cycle, a zil); B Aksak 110 -> 130 and the morph rising with it (`rh_auto`, `morph_force`); B's RAMP into C at 140;
  C's FILL; D's exponential 150 -> 190; E at 230 and morph 100; the cadence (a slowed cycle, a dum and the zil); then
  the makam and the drone as they were, the automation off;
- the tempo smooth: its step between 32-sample blocks never changes by more than the tempo's own resolution
  (`rh_jerk`, 0.01 BPM), across the ramps and the RAMP transitions (a CUT or a BREAK is a jump by design);
- jump (FX), next (LFO), loop (ENV), GLO + PLAY's ritardando;
- K4 taking the morph over and giving it back 1.5 s after it rests (LATCH off);
- a lane: made a sine on the Section screen, played on section B; recorded from K4 on the clock;
- the accelerando on the sequencer: GLO + OCT+ held 2 s speeds up, let go it holds, GLO + OCT- slows, the stop sets
  it back.

## By ear on the FM-1
| # | Do | Listen / look for |
|---|----|-------------------|
| 1 | GLO + SEQ, PLAY | KOCHEKCHE: slow Semai with the mey drone, a breath (zil), then the Aksak gathering speed, the orchestra coming in |
| 2 | Watch the timeline | the playhead moves; the tempo arrow up in B and D; the AUTO badge |
| 3 | Hold GLO + OCT+ in a section | the tempo climbs smoothly; let go: it stays; the stop: back to the written tempo |
| 4 | Turn K4 while it plays | the morph follows K4, the ghost marker stays on the automation; 1.5 s later it gives back |
| 5 | ARP (LATCH on), turn K4 | K4 keeps the morph until the stop |
| 6 | Section C: MAKAM HICAZ | at C's first note the makam changes, the drone glides, no click |
| 7 | REC on a section with K4 moving, then play it | the lane plays back what was recorded, cycle by cycle |
| 8 | GLO + PLAY near the end | the cycle slows into a final dum + zil |
| 9 | SAVE, power off and on | the rhapsody and lanes kept |
