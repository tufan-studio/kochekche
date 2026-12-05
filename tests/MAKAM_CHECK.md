# Kochekche Phase 3: makam check by ear

The tuning is measured automatically (`tools/makam_check.py`: every key of every makam
within 0.5 cent of the AEU table, from the sound). This list is for the ear, on the FM-1.

**Setup.** Instrument KAVAL (SELECT), K2 VIBRATO to 0, K4 MORPH at 0 (Halk). On the Makam
screen (SEL) pick the makam with K1, EDIT until the header says `MAKAM`, SEL back.
OCT at +0. White keys from C4 are the makam's degrees from its karar (C = the karar).

## 1. A tuner (A4 = 440, ahenk 0)

Each white key C4 .. C5 should read this. Kaval, Zurna, Klarnet, Baglama, Kanun,
Kemenche and Boru sound as written; Mey sounds an octave lower.

| Makam | C4 | D4 | E4 | F4 | G4 | A4 | B4 | C5 |
|---|---|---|---|---|---|---|---|---|
| RAST | G3 +0 | A3 +4 | B3 -15 | C4 -2 | D4 +2 | E4 +6 | F#4 -13 | G4 +0 |
| USSAK | A3 +4 | B3 -15 | C4 -2 | D4 +2 | E4 +6 | F4 -4 | G4 +0 | A4 +4 |
| HUSEYNI | A3 +4 | B3 -15 | C4 -2 | D4 +2 | E4 +6 | F#4 -13 | G4 +0 | A4 +4 |
| HICAZ | A3 +4 | A#3 +17 | C#4 -11 | D4 +2 | E4 +6 | F#4 -13 | G4 +0 | A4 +4 |
| KURDI | A3 +4 | A#3 -6 | C4 -2 | D4 +2 | E4 +6 | F4 -4 | G4 +0 | A4 +4 |
| NIHAVEND | G3 +0 | A3 +4 | A#3 -6 | C4 -2 | D4 +2 | D#4 -8 | F4 -4 | G4 +0 |
| KARCIGAR | A3 +4 | B3 -15 | C4 -2 | D4 +2 | D#4 +15 | F#4 -13 | G4 +0 | A4 +4 |
| SABA | A3 +4 | B3 -15 | C4 -2 | C#4 +11 | E4 -17 | F4 -4 | G4 +0 | G#4 +13 |
| SEGAH | B3 -15 | C4 -2 | D4 +2 | E4 -17 | F#4 -13 | G4 +0 | A#4 -6 | B4 -15 |

## 2. One phrase per makam

Keys are named as on the keyboard (B3 is the white key left of C4). Listen for the
point given after each phrase. Compare with a recording of a taksim in the same
makam if you have one.

| Makam | Play | Listen for |
|---|---|---|
| RAST | C D E F G A B C5, then C5 A# A G F E D C | E (Segah) is a comma under a tempered B: a "neutral" third. Coming down, A# (Acem) replaces B (Evich), as in descending Rast. |
| USSAK | C D E D C, then F G A G F E D C | D (Segah) sits between Bb and B: the Ussak tetrachord's neutral second. A (Acem) on the way down. |
| HUSEYNI | C D E F G A B C5, then C5 B G# G F E D C | A (Evich) going up, G# (Acem) coming down: the Huseyni turn. |
| HICAZ | C D E F, F E D C, then F G A B C5, C5 B G# G F E D C | The wide D -> E step (12 commas, an augmented second) between two narrow ones. |
| KURDI | C D E D C, then G F E D C | D (Kurdi) is a narrow half step above the karar: the darkest makam here. |
| NIHAVEND | C D E F G A B C5, then G G# A# C5 | The minor scale; G# (Hisar) and A# (Evich) give the raised 6th and the leading tone of the Hicaz colour. |
| KARCIGAR | C D E F G A G F E D C | Ussak below, Hicaz on Neva above: G (Hisar) -> A (Evich) is the wide step. |
| SABA | C D E F, F E D C, then C D E F# E D C | F (Hicaz) is low, only 18 commas over the karar (the Saba diminished fourth). F# plays it 3 commas higher (Dik Hicaz), as players often press it. |
| SEGAH | C D E D C, then C B3 C | The karar itself is a comma under B; B3 (Kurdi) is the narrow leading tone below it. |

## 3. The rest

- **WESTERN** (top of the list): every key plays its own note in 12-TET (C4 is C4, black keys
  chromatic), in any tuning mode; K4 changes only the timbre. The drone plays C (+ G).
- **12-TET**: EDIT until `12-TET`; the same phrases now sound tempered (Rast's E is a plain B).
- **FOLLOW** (default): hold Rast's E and turn K4 0 -> 100: the pitch glides up 15 cents to B,
  smoothly, with the timbre (Halk -> Orkestra). Back to 0: back to Segah.
- **Perde mode**: hold a key and turn K1: the note moves a comma per detent (+-9); the overlay
  shows it. The edit stays for that degree in that makam; REC on the Makam screen resets it.
- **Karar**: K2 moves it a comma, K3 a perde; held notes and the drone follow without a click.
- **Drone**: FX on the Makam screen (Mey, the karar an octave down), ENV adds the fifth, K4 its
  level, LFO another instrument.
- **Demo**: plays tempered in 12-TET and FOLLOW; in MAKAM mode its notes sit on the nearest AEU perdes.
