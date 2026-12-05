# Phase 4 test checklist: the usul sequencer and Davul-Zurna

Host (automatic): `./build.sh --host`, then
`app/build/host/kochekche_host tests/usuls.txt usuls` and `... tests/seq.txt seq`.
Every expectation must pass, and the earlier suites too (boot, demo, screens, makam, sounds).

## One test per usul (tests/usuls.txt; on the FM-1 by ear)
Pattern N starts as usul N. On the device: SEQ, SELECT to the pattern, PLAY; listen to two cycles.
Host checks for each one: it plays; the cycle has the usul's steps; the long beats are long
(`sq_gridN`, the cycle length with the feel at 40); every step is within 32 samples of its exact time; the
MIDI clock goes out.

| # | Usul | Meter | Grouping | Listen for |
|---|------|-------|----------|------------|
| 1 | AKSAK | 9/8 | 2+2+2+3 | D . T . D . T . T: the limp on the last, long beat |
| 2 | KARSILAMA | 9/8 | 2+2+2+3 | on davul: DAVUL / CHIRPI, the T T at the end |
| 3 | AKSAK SEMAI | 10/8 | 3+2+2+3 | long-short-short-long |
| 4 | DEVRI HINDI | 7/8 | 3+2+2 | long first |
| 5 | DEVRI TURAN | 7/8 | 2+2+3 | long last |
| 6 | TURK AKSAGI | 5/8 | 2+3 | short-long |
| 7 | SEMAI | 6/8 | 3+3 | two even long beats |
| 8 | SOFYAN | 4/4 | 2+2 | plain D . T . |
| 9 | DUYEK | 8/8 | 2+2+2+2 | D T . T D . T . (the 2+1+2+1+2 feel) |
| 10 | CIFTETELLI | 8/8 | 3+3+2 | D . . T . T D . |
| 11 | HORON | 7/16 | 2+2+3 | fast, on davul |
| 12 | ZEYBEK | 9/4 | 2+2+2+3 | slow and heavy, on davul |

- [ ] Aksak feel (tests/usuls.txt end): K2 to 0, the long beat a strict 3:2; K2 to 100, 2.5:2. By ear: the
      long beat audibly shortens as K2 turns, with no stumble at the change (it lands on the next cycle).
- [ ] K3 variations 1 and 2 differ from the base; K2 on Davul-Zurna gives one fill cycle.

## Recording (tests/seq.txt)
- [ ] Step entry: EDIT to STEP; keys write LEAD notes and the cursor moves on; K1 length, K2 velocity,
      K3 glide; REC deletes. SECTION: two keys at once write a chord. BASS below the karar. PERC: C .. G
      write pads; the preset is copied first (the usul's own preset stays as it was).
- [ ] Live: PLAY, REC on, play a phrase; it plays back on the grid (quantize on); GLO + REC quantize off:
      played as played (between steps).
- [ ] Makam re-voice: the recorded E sounds Segah in RAST, Nim Hicaz in HICAZ (SEL, K1, SEL), at once
      on the next note, without stopping.
- [ ] Clear track (LFO), clear pattern (GLO + LFO), copy (ARP) and paste (GLO + ARP) while it plays:
      no click or dropout.
- [ ] SAVE stores the patterns (playing: when it stops); power off and on: still there.

## Chain and clock
- [ ] EDIT to CHAIN: slots 01 02, K1 loop off: plays both then stops; loop on: goes round.
- [ ] PLAY on Play starts the demo; SEQ, PLAY: the sequencer takes over (the demo stops); one at a time.
- [ ] MIDI clock out: a DAW on USB follows the tempo (24 a quarter, Start / Stop). In: a DAW's clock sets the
      tempo and Start / Stop start and stop the sequencer (tempo only, not the bar position).

## Davul-Zurna
- [ ] SEQ held + PLAY: the davul starts on the usul; keys play the zurna in the makam.
- [ ] SELECT changes the usul, PRESET the tempo: both on the next cycle, no stumble.
- [ ] K1 variation, K2 fill; the block flashes on each stroke.
- [ ] FX: the mey drone on the karar; FX again: off.
- [ ] HOME: the davul stops, the keyboard's own instrument is back.
