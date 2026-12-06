# Phase 5 test checklist: ornaments and the Erkin harmony

Host (automatic): `./build.sh --host`, then `python3 tools/gen_orn_harm_test.py` (writes the script) and
`app/build/host/kochekche_host tests/orn_harm.txt OUT`. Every expectation must pass, and the earlier suites too.

What the host checks:
- every makam (all ten, WESTERN included) x every harmony mode (DRONE+5, QUARTAL, TRIADS, AUTO), an eleven-note
  phrase: each harmony voice sounds a makam degree to a cent (`hm_ok`), under the melody (a drone may meet it);
  DRONE+5 always holds the karar or the guchlu (`hm_struct`); the harmony part sounds while a key is held;
- 2 voices with ARP and BEAT rate; the harmony off: its voices gone;
- ornaments on the keys (`or_count`, `orns`), on the sequencer (a forced step, the track amount, the step timing
  still exact: `sq_timing_ok`) and on the demo's LEAD lane (off until ALGO, `timing_ok` kept).

## By ear on the FM-1
| # | Do | Listen for |
|---|----|-----------|
| 1 | FX on Play, K1 to 40, play a slow phrase on ZURNA | a charpma / trill at the phrase start, a scoop now and then; nothing on fast runs |
| 2 | K4 to 100 (OBUA+PIKOLO) | appoggiatura, short trill: lighter, classical |
| 3 | KANUN, amount 70 | tremolo, a grace, sometimes the octave doubling |
| 4 | KEMENCHE, Hicaz | the slide passes through the commas (no 12-TET steps) |
| 5 | KIT, amount 60 | flams on accents, a roll now and then |
| 6 | ENV: SAME, play the same phrase twice | the same ornaments both times |
| 7 | GLO + ARP on Play, Rast, play G A B C | fourths under the melody (kanun); the chord stays on colour notes (Segah) |
| 8 | Mode TRIADS, Ussak | thirds and fifths of the makam (neutral thirds), no 12-TET major / minor |
| 9 | Mode AUTO, sweep K4 | fourths at Halk, triads past the middle, one voice at a time, smooth |
| 10 | STYLE ARP, RATE BEAT, sequencer AKSAK playing | the chord broken low-to-high on each usul group |
| 11 | Davul-Zurna | no harmony until GLO + ARP |
| 12 | Hold GLO with harmony + ornaments + a 4-track pattern | CPU under 70%, no clicks, no lost notes |
