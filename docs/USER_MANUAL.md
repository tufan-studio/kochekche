# KOCHEKCHE - User Manual

*Firmware v0.8 for the M-VAVE FM-1*

> *1943 - for Ulvi Cemal Erkin*

---

## Contents

1. [Homage: Erkin, the Turkish Five and the kocek](#1-homage-erkin-the-turkish-five-and-the-kocek)
2. [The idea: Halk and Orkestra](#2-the-idea-halk-and-orkestra)
3. [The panel](#3-the-panel)
4. [First minutes](#4-first-minutes)
5. [Play: the main screen](#5-play-the-main-screen)
6. [The instruments and the kit](#6-the-instruments-and-the-kit)
7. [Makam: Turkish tuning](#7-makam-turkish-tuning)
8. [Ornaments (susleme)](#8-ornaments-susleme)
9. [Erkin harmony](#9-erkin-harmony)
10. [Reverb (yanki)](#10-reverb-yanki)
11. [The demo](#11-the-demo)
12. [The usul sequencer](#12-the-usul-sequencer)
13. [Davul-Zurna](#13-davul-zurna)
14. [The Rhapsody](#14-the-rhapsody)
15. [Accelerando](#15-accelerando)
16. [Saving](#16-saving)
17. [Quick reference](#17-quick-reference)
18. [Troubleshooting](#18-troubleshooting)
19. [Glossary](#19-glossary)
20. [Credits](#20-credits)

---

## 1. Homage: Erkin, the Turkish Five and the kocek

This instrument is named after a piece of music and dedicated to the man who wrote it.

### Ulvi Cemal Erkin (1906-1972)

Ulvi Cemal Erkin was born in Istanbul in 1906. He trained as a pianist and composer
at the Paris Conservatoire in the late 1920s, then came home in 1930 to a young
Republic that was building its musical institutions from the ground up. In Ankara he
taught at the Musiki Muallim Mektebi, the music teachers' school that grew into the
Ankara State Conservatory, and he spent the rest of his life there as a teacher,
pianist and composer. Generations of Turkish musicians learned from him.

His catalogue includes the piano pieces *Bes Damla* ("Five Drops"), a Piano Concerto,
two symphonies and a Violin Concerto, among other works. His most loved work, and
the one most often heard in concert halls inside Turkey and abroad, is ***Kocekce***.

### *Kocekce*, dance rhapsody for orchestra (1943)

*Kocekce* (written in Turkish with a dotted o and cedilla c's) is a dance rhapsody
for full orchestra, composed in 1943. Erkin took the melodies and the uneven
*aksak* rhythms of the *kocekce*, the dance-song suites that once accompanied the
kocek dancers, and set them for a Western symphony orchestra without smoothing
away what makes them Turkish. The 9/8 limp of the aksak (2+2+2+3) stays. The
woodwinds sing like zurnas and kavals, the strings snap like baglamas, and the
percussion keeps the davul's pulse. The piece moves through contrasting dance sections,
slow and lyrical, then lively, then fast, and drives with mounting energy to a
whirling close.

That journey is what this firmware is built around:

- **Halk / Orkestra**: every sound has a folk form and its orchestral translation.
  Moving between them is what Erkin did on paper; K4 does it with your hand.
- **Makam** tuning: Turkish music's intervals are not the piano's. Erkin wrote for
  tempered instruments while keeping the makam's colour; here you can choose the
  makam's own commas, 12-tone equal temperament, or a blend that follows the morph.
- **Usul**: the rhythmic cycles (aksak, semai, devr-i hindi, and more) that
  give the kocekce its gait.
- The **Erkin harmony**: chords built from fourths and fifths, and drones on the
  karar. These are the colours the Turkish Five used to harmonize modal melodies without
  forcing them into major and minor.
- The **Rhapsody**: sections that change tempo, morph and makam, ending in an
  accelerando. The built-in KOCHEKCHE template follows that arc, from a slow semai
  to a racing aksak.
- **Reverb**: from the open air where the davul and zurna play to the concert hall
  where the orchestra plays (ACIK HAVA to SALON), with the old radio studio between.

The splash screen at power-on, *1943 - for Ulvi Cemal Erkin*, is the dedication.

### The Turkish Five

Erkin was one of the **Turkish Five** (*Turk Besleri*), the first generation of
composers of the Turkish Republic. They studied in Europe and came home to create
a national art music that joined Anatolian folk song and makam to Western forms and
the orchestra:

| Composer | Lived | Known for |
|---|---|---|
| **Cemal Resit Rey** | 1904-1985 | *Enstantaneler*, symphonic and operetta work, Istanbul's orchestras |
| **Ulvi Cemal Erkin** | 1906-1972 | *Kocekce*, the concertos, teaching in Ankara |
| **Hasan Ferit Alnar** | 1906-1978 | a kanun virtuoso turned composer and conductor; a Kanun Concerto |
| **Ahmed Adnan Saygun** | 1907-1991 | the oratorio *Yunus Emre*, symphonies, folk-music research with Bela Bartok |
| **Necil Kazim Akses** | 1908-1999 | orchestral works and teaching in Ankara |

They worked in different styles but shared a conviction: folk music is not raw
material to be "improved", but a living source whose rhythms, modes and
instrumental colours deserve the orchestra's full attention. Kochekche's Halk side
honours that source; its Orkestra side honours what the Five built on it.

### The kocek and the kocekce

The **kocek** were young male dancers in the Ottoman world, from roughly the 17th to
the 19th century. Dressed in long skirts and embroidered jackets, with hair grown
long, they danced at weddings, circumcision feasts, festivals and in the
coffeehouses and taverns of Istanbul and the Balkan towns. They played finger cymbals
(*zil*) or wooden clappers (*calpara*) as they danced. They worked in troupes (*kol*)
with their own musicians, and their art was virtuosic: swaying, spinning, leaping and
playing the rhythm with their hands all at once. The tradition faded during the 19th
century as tastes, laws and city life changed.

The music they danced to is the **kocekce**: suites of dance songs, many from
Rumelia (the Ottoman Balkans), in lively usuls, above all the 9/8 aksak. The suites
grew out of light, urban, playful music, but they kept rich melodies in the makams.
Many kocekce tunes outlived the dancers and are still played at celebrations today.

When Erkin wrote *Kocekce* in 1943, he took this music from the tavern and the
wedding into the concert hall, with its rhythm and its swagger intact. This firmware
tries, in a small way, to let you do the same with your own hands: start with the
zurna and the davul, and morph, section by section, into the orchestra.

---

## 2. The idea: Halk and Orkestra

Every instrument has two forms:

| # | Halk (folk) | Orkestra (orchestral) |
|---|---|---|
| 01 | ZURNA | OBUA+PIKOLO (oboe + piccolo) |
| 02 | KAVAL | FLUT (flute) |
| 03 | KLARNET (Roman clarinet) | KLARINET (classical clarinet) |
| 04 | BAGLAMA | PIZZ. YAYLILAR (pizzicato strings) |
| 05 | KANUN | ARP+CHELESTA (harp + celesta) |
| 06 | KEMENCHE | KEMAN (violin) |
| 07 | MEY | FAGOT (bassoon) |
| 08 | BORU (folk horn) | TROMPET (trumpet) |
| 09 | KIT | PERKUSYON (percussion) |

**K4 MORPH** moves between them: 0 % is pure Halk, 100 % pure Orkestra, and
everything between is a blend. You can turn it while notes are sounding.

On screen, **Halk is always orange and Orkestra always mustard yellow**, and both are
also named in words.

---

## 3. The panel

| Control | General use |
|---|---|
| **Keys** (27, F3 to G5) | Play; velocity sensitive |
| **K1, K2, K3** | The screen's three parameters |
| **K4** | MORPH, Halk to Orkestra (almost everywhere) |
| **SELECT, ALGO, PRESET** (encoders) | Choose, scroll, change values; meanings per screen |
| **HOME** | The instrument list, or back |
| **EDIT** | "More" on the current screen |
| **SEL** | The Makam screen |
| **FX, ENV, LFO, ARP** | On Play they open Ornament (FX), Reverb (ENV) and Harmony (ARP); other uses per screen |
| **GLO** | A modifier: hold it with another control |
| **SEQ** | The sequencer (acts when released) |
| **PLAY, REC** | Transport and recording |
| **OCT- / OCT+** | Octave down / up (-3 to +3). Both together: **all notes off** |
| **SAVE** | Keep your settings |
| **MASTER** | Volume |

The bottom line of every screen (the footer) shows its main controls.

---

## 4. First minutes

1. **Power on.** The splash appears and the demo, *ULVI*, plays once, with every
   instrument halfway between Halk and Orkestra. Press any button or turn any knob to
   skip it.
2. You are on **Play** with ZURNA. Play the keys.
3. Turn **K4** slowly to the right: the zurna becomes oboe and piccolo. A large
   overlay shows the morph while you turn.
4. Press **HOME**, turn **K1** to KEMENCHE, press **HOME** again. Play, and morph to
   the violin.
5. Press **SEL**. The Makam screen opens. Turn **K1** to HICAZ, then press **SEL** to
   go back. The white keys now play Hicaz from its karar (C is the karar), with its
   own intervals.
6. Press **ARP**, turn **K1** to QUARTAL, press **HOME**. Each note you play now
   brings a chord in fourths.
7. Hold **GLO** and press **SEQ**: the **Rhapsody** screen. Hold **GLO** and press
   **LFO** to load the KOCHEKCHE template, then press **PLAY**. Listen to the journey
   from A to E.

---

## 5. Play: the main screen

Top to bottom: the header (makam and karar, badges, octave and voices), the
instrument's Halk / Orkestra names, the morph bar, and four knob cells.

| Control | Effect |
|---|---|
| K1 | BRIGHT (the kit: TUNE) |
| K2 | VIBRATO (the kit: DECAY) |
| K3 | ATTACK (the kit: SNAP) |
| K4 | MORPH |
| SELECT / PRESET | Next / previous instrument |
| ALGO | The ornament amount |
| EDIT | Keep the morph overlay up (EDIT again to close) |
| HOME | Instrument list |
| SEL | Makam screen |
| FX | Ornament screen |
| ARP | Harmony screen (GLO + ARP: harmony on / off) |
| ENV | Reverb screen |
| PLAY | Demo |
| SEQ | Sequencer |
| Hold a key + turn K1 | **Perde mode**: retune that note by commas (see 7) |
| Hold GLO | The header shows the CPU load and the number of notes sounding |

**Header badges** show what is active: `DRN` or `DRONE` (the drone), `ORN nn`
(ornaments), `HARM QRT/DRN/TRI/AUTO` (harmony), `AUTO` (the rhapsody is driving the
morph).

`V 3/8` means 3 voices sounding out of 8 available.

The **morph bar** may show a hollow marker: that is where the rhapsody's automation
wants the morph. When you turn K4 yourself, the marker shows the automation's value
while yours plays.

---

## 6. The instruments and the kit

**HOME** opens the instrument list. Turn K1 (or SELECT) to scroll; playing a key
auditions the highlighted instrument. **HOME** again selects it and returns to Play.
Each instrument remembers its own morph and knobs.

Each pair has its own morph character, shown as three captions on the morph overlay
(e.g. ZURNA: `RAW REED - BLEND - SECTION`). Some pairs crossfade two sounds rather
than blending one (`CROSSFADE: ON` on the overlay).

**The kit (09)** puts eight drums on the keys C to G (in either octave):

| Key | Halk | Orkestra |
|---|---|---|
| C | DAVUL | TIMPANI |
| C# | CHIRPI | BASS DRUM |
| D | DUM (darbuka) | SNARE |
| D# | TEK (darbuka) | RIMSHOT |
| E | KA | SNARE GHOST |
| F | DEF (frame drum) | TAMBOURINE |
| F# | ZIL | TRIANGLE |
| G | ZIL OPEN | BELLS |

Kit knobs: K1 TUNE, K2 DECAY, K3 SNAP, K4 MORPH. The pads flash as you hit them.

---

## 7. Makam: Turkish tuning

**SEL** opens the Makam screen (from Play or Demo). **SEL** again, or **HOME**, goes
back.

**The makams:** WESTERN (no makam: normal 12-tone keys), RAST, USSAK, HUSEYNI,
HICAZ, KURDI, NIHAVEND, KARCIGAR, SABA, SEGAH.

**How the keys play:** the white keys are the makam's degrees, starting from its
**karar** (the tonic; C plays the karar). The black keys play each degree's
alternate. Intervals are in **commas** (the octave has 53), so a Hicaz plays
with its real augmented second, and a Segah with its real segah.

| Control | Effect |
|---|---|
| K1 / SELECT / PRESET | Choose the makam (it starts on its own karar) |
| K2 | Move the karar by commas |
| K3 | Move the karar by perdes (named pitches) |
| Hold SEL + K2 / K3 | **Ahenk**: shift everything by commas / semitones (the "key" of the whole instrument) |
| EDIT | Tuning mode: **MAKAM** (the makam's commas), **12-TET** (piano tuning), **FOLLOW** (makam at Halk, 12-TET at Orkestra, following the morph) |
| FX | The **drone** on / off: a sustained karar under everything |
| ENV | Add the fifth to the drone |
| LFO | The drone's instrument |
| K4 | The drone's level |
| REC | Reset this makam's perde edits |

The right side of the screen shows the karar's name (e.g. DUGAH), the scale as blocks
spaced by their commas, the step sizes (`8 5 9 9 4 9 9`), and the ahenk, drone and
perde edits.

**Perde mode:** on Play, hold a key and turn **K1** to move that note up or down by up
to 9 commas. An overlay shows the perde's name and a ruler. Edits are remembered per
makam until you reset them (REC on the Makam screen).

---

## 8. Ornaments (susleme)

Folk players decorate their melodies with grace notes, trills and slides. Kochekche
adds them for you, in the style of each instrument and of its side: a zurna's
*charpma* graces on the Halk side, a classical appoggiatura on the Orkestra side.

**FX** on Play opens the Ornament screen.

| Control | Effect |
|---|---|
| K1 | Amount: 0 OFF, then SPARE, ORNATE, RICH |
| ENV | PHRASE: **VARY** (different every time) or **SAME** (the same ornaments every loop) |
| K4 | Morph (the active side's ornament set is drawn brightly) |
| FX | Back |

The screen lists both sides' ornaments. The one just played lights for a moment.
Ornaments prefer phrase starts, phrase ends and long notes.

Elsewhere:
- **ALGO on Play** sets the amount directly (`ORN nn` in the header).
- **Sequencer:** GLO + K1 sets the track's ornament amount, and GLO + K2 sets vary or
  same. In STEP focus, GLO + K3 forces a step's ornament: `AUTO`, `NONE`, `FORCE`,
  `GRACE`, `TRILL`, `MORDENT`, `TURN`, `SLIDE`.
- **Demo:** ALGO turns the lead's ornaments on and off.

---

## 9. Erkin harmony

A harmony part that follows your melody with the colours of the Turkish Five:
open fifths and fourths, drones, and modal triads.

**ARP** on Play opens the Harmony screen. Anywhere except the sequencer, **GLO + ARP**
switches the harmony on and off (back to the last mode).

| Mode | Sound |
|---|---|
| OFF | none |
| DRONE+5 | the karar and its fifth under the melody |
| QUARTAL | chords stacked in fourths: open, modern, Anatolian |
| TRIADS | triads built from the makam's own degrees |
| AUTO | follows the morph: fourths at Halk, turning voice by voice into triads as you move toward Orkestra (from about 40 %) |

| Control | Effect |
|---|---|
| K1 | Mode |
| K2 | VOICES: 2 or 3 |
| K3 | RATE: chord change per NOTE, BEAT or CYCLE |
| ENV | STYLE: SUSTAIN or ARP (broken chords) |
| LFO | INST: AUTO (follows the instrument) or a chosen instrument |

The live strip shows the melody's perde and the chord's perdes, with the karar and
the *guclu* (the makam's dominant) in orange. KABA and KK mark the low and high
registers. The harmony follows the sequencer's lead, the demo, and your keys. When
you change the makam or the karar, a chord that is sounding moves to the new pitches.

---

## 10. Reverb (yanki)

**ENV** on Play opens the Reverb screen.

| Type | The space |
|---|---|
| OFF | dry |
| ACIK HAVA | the open air: a village square, a short tail, and slapback echoes off the walls (K2 is DISTANCE) |
| SALON | the concert hall: a long, warm tail (about 1.8 to 2.5 s) |
| RADYO | the old radio studio's plate: bright and dense |
| AUTO | follows the morph: ACIK HAVA at Halk, SALON at Orkestra |

| Control | Effect |
|---|---|
| SELECT / PRESET / ALGO | The type |
| K1 | MIX |
| K2 | SIZE (DISTANCE in ACIK HAVA and AUTO) |
| K3 | TONE (dark to bright) |
| K4 | MORPH |
| LFO | Switch K1 to K4 to the **sends** of the four tracks the sequencer and the demo play: LEAD, SECTION, BASS, PERC |
| GLO + LFO | Show the reverb's CPU share |
| ENV | Back |

The picture shows the room: the dry hit, the echoes (orange spikes), and the decay
(the slope), with its time (`RT 2.1 S`).

The keys always send fully. The drone and the harmony send a part. Tails ring on
through a stop and through a change of section or makam.

---

## 11. The demo

**PLAY** on Play opens the Demo screen and starts the song *ULVI*: a piccolo tune
answered by the full ensemble, on four lanes (LEAD zurna, SECTION kaval, BASS mey,
PERC kit).

| Control | Effect |
|---|---|
| PLAY | Play / stop |
| EDIT | Loop on / off |
| OCT- / OCT+ | Tempo -4 / +4 BPM (reset at the stop) |
| K4 | Morph the whole ensemble |
| K1 to K3 | BRIGHT, VIBRATO, ATTACK on every lane |
| ALGO | The lead's ornaments on / off |
| SEL | Makam screen (the song plays in the makam) |
| HOME | Back to Play (the song plays on) |

You can play the keys along with the demo.

---

## 12. The usul sequencer

**SEQ** (press and release) opens the sequencer from any screen. **SEQ** or **HOME**
goes back, and the music keeps playing.

It has **16 patterns**, each built on an **usul** (rhythmic cycle) and with four
tracks: **PERC** (darbuka or davul playing the usul), **LEAD**, **SECTION** (two
voices) and **BASS**.

**The usuls:** AKSAK 9/8, KARSILAMA 9/8, AKSAK SEMAI 10/8, DEVRI HINDI 7/8,
DEVRI TURAN 7/8, TURK AKSAGI 5/8, SEMAI 6/8, SOFYAN 4/4, DUYEK 8/8, CIFTETELLI 8/8,
HORON 7/16, ZEYBEK 9/4.

The grid shows one cycle: one cell per beat, grouped as the usul counts (2+2+2+3).
The long beats are wider, shortened by the **aksak feel** as they play. PERC shows the
strokes: D (dum), T (tek), K (ka), Z (zil), F (flam).

**Focus PLAY** (the default):

| Control | Effect |
|---|---|
| PLAY | Play / stop |
| REC | Live recording on / off (GLO + REC: quantize on / off) |
| EDIT | Focus: PLAY, then STEP, then CHAIN |
| ENV | The track (PERC, LEAD, SECTION, BASS) |
| ALGO | The track's instrument (PERC: darbuka or davul) |
| FX | The usul picker |
| LFO | Clear the track (GLO + LFO: clear the pattern) |
| ARP | Copy the pattern (GLO + ARP: paste) |
| SELECT | The pattern |
| PRESET | Tempo |
| K1 | Cycles (1 to 4) |
| K2 | Aksak feel |
| K3 | Variation |
| K4 | Morph, on every part |
| GLO + K1 / K2 | Ornament amount / vary-same for the track |
| SAVE | Keep the patterns and the chain |

**Focus STEP** (step entry): SELECT moves the step and a key writes the note (on
SECTION, two keys make a chord). K1 sets length, K2 velocity and K3 glide (on PERC,
K2 sets velocity and K3 adds a half-step double). REC deletes the step and GLO + K3
sets its ornament.

**Focus CHAIN:** SELECT chooses the slot and PRESET its pattern (`--` ends the
chain). K1 turns looping on or off, REC deletes the slot, and PLAY plays the chain.

The **usul picker** (FX): turn to choose and press FX to take it, or press HOME to
cancel. The new usul starts at the end of the cycle that is playing.

The keys always play the selected track (on PERC, C to G play the kit). SEL opens the
Makam screen, and a makam change re-voices the patterns at once.

---

## 13. Davul-Zurna

The street band: you play the **zurna** on the keys, and the **davul** plays the usul.

Hold **SEQ** and press **PLAY** (from any screen). Do it again, or press HOME or SEQ,
to leave.

| Control | Effect |
|---|---|
| SELECT | Usul (from the end of the cycle) |
| PRESET | Tempo |
| K1 | Variation (BASE, V1, V2) |
| K2 | A fill on the next cycle |
| K3 | Aksak feel |
| K4 | Morph |
| FX | The **mey** drone on the karar |
| PLAY | Davul stop / start |

---

## 14. The Rhapsody

The Rhapsody plays your patterns as a **composition in sections**, the way Erkin's
*Kocekce* moves from dance to dance, and it can automate the tempo, the morph, the
makam, the ornaments, the harmony and the reverb along the way.

**GLO + SEQ** opens it. **SEQ** or **HOME** goes back to the sequencer.

The **timeline** shows the sections A to H as blocks (width = length; colour = their
morph from Halk to Orkestra), the tempo curve as dots, and a playhead.

| Control | Effect |
|---|---|
| PLAY | Play from A (GLO + PLAY: slow the current cycle to a **cadence**, then stop) |
| SELECT / K1 | Choose a section |
| FX | Jump to it (at the end of the cycle) |
| ENV | Loop the current section |
| LFO | Go on to the next section at the end of the cycle |
| REC | Record K4 into the section's **lane** (GLO + REC: overdub). REC again stops |
| ARP | LATCH: when you turn K4 it keeps control (otherwise the automation returns 1.5 s after you stop turning) |
| GLO + LFO | Load the **KOCHEKCHE** template |
| K4 | Morph, live (takes over from the automation) |
| EDIT | The Section screen |
| SAVE | Keep the rhapsody (while playing: at the stop) |

**The KOCHEKCHE template**, a sketch of Erkin's arc:

| | Usul | Cycles | Tempo | Morph | Then |
|---|---|---|---|---|---|
| A | Semai | 4 | 70 | Halk | a breath (BREAK) |
| B | Aksak | 6 | 110 to 130 | to 30 % | RAMP |
| C | Devr-i hindi | 8 | 140 | 30 to 60 % | a FILL |
| D | Aksak | 8 | 150 to 190, accelerating | 60 to 85 % | RAMP |
| E | Aksak | 8 | 200 to 230 | Orkestra | CUT |

The drone sounds throughout.

### The Section screen

**EDIT** on the Rhapsody screen. SELECT moves through the fields, K1 or PRESET
changes the value, ALGO switches to another section, and EDIT or HOME goes back.

| Field | Meaning |
|---|---|
| SECTION | PLAYS or OFF |
| SOURCE 1 to 4 | What it plays: a pattern (P01 to P16), an usul's preset, or `--` (end) |
| REPEATS | How many times through its sources |
| TEMPO START / END, TEMPO CURVE | The tempo across the section, linear or exponential |
| MORPH START / END | The morph across the section |
| MORPH LANE | NONE, or LANE 1 to 4 (a recorded K4 curve instead of start/end) |
| LANE LENGTH, LANE CYCLES | The lane loops per PATTERN, per SECTION, or FREE over N cycles |
| LANE MAKE | Draw the lane: RAMP UP, RAMP DOWN, SINE, CLEAR (press FX) |
| MAKAM, KARAR | Change makam for this section, or AS IT IS |
| ORNAMENT, HARMONY, DRONE | Per-section settings |
| REVERB | Scale the tracks' reverb sends for this section |
| TRANSITION | How it ends: CUT, FILL, BREAK (a silent cycle), RAMP (tempo glides into the next) |
| SEQ LANE | The lane the plain sequencer follows (global) |
| ACCEL CURVE | The accelerando's shape: LINEAR or EXPONENTIAL (global) |
| CADENCE | A closing stroke when the rhapsody ends (global) |
| LATCH | As ARP (global) |

---

## 15. Accelerando

While anything plays (demo, sequencer, Davul-Zurna, Rhapsody), **hold GLO and hold
OCT+** to speed up smoothly, or **GLO and OCT-** to slow down. Let go and the tempo
stays where it is. Stopping resets it. The shape (LINEAR or EXPONENTIAL) is set on
the Section screen. The range is 40 to 300 BPM.

---

## 16. Saving

| What | How |
|---|---|
| Instrument, octave, morph and knobs of every instrument, ornament amount, harmony, reverb | **SAVE** on Play (or any screen without its own SAVE). The SAVE light glows when there are unsaved changes |
| The 16 patterns and the chain | **SAVE** on the sequencer |
| The rhapsody | **SAVE** on the Rhapsody or Section screen |

Writing to the flash interrupts the sound for a moment, so **SAVE never writes while
music is playing**. The screen says `SAVE AT STOP`, and the save happens as soon as you
stop.

Settings saved by an earlier Kochekche version are kept when you update.

---

## 17. Quick reference

| From | Press | Goes to / does |
|---|---|---|
| any | HOME | instrument list (or back) |
| Play | SEL | Makam |
| Play | FX | Ornament |
| Play | ARP | Harmony |
| Play | ENV | Reverb |
| Play | EDIT | Morph overlay (pinned) |
| any | PLAY | Demo (or stop what plays) |
| any | SEQ (release) | Sequencer |
| any | SEQ held + PLAY | Davul-Zurna |
| any | GLO + SEQ | Rhapsody |
| any (not sequencer) | GLO + ARP | Harmony on / off |
| playing | GLO + OCT+ / OCT- held | Accelerando |
| any | OCT- and OCT+ together | All notes off |
| Play | hold key + K1 | Perde mode |

---

## 18. Troubleshooting

| Symptom | Try |
|---|---|
| A note hangs | Press OCT- and OCT+ together (all notes off) |
| The morph knob seems to do nothing | The rhapsody's automation may be driving it (`AUTO` badge). Turn K4: it takes over. Turn LATCH on to keep it |
| The keys sound out of tune | You are in a makam: that is its tuning. Choose WESTERN, or EDIT on the Makam screen for 12-TET |
| The tempo is not what was set | An accelerando is active. Stop and start again to reset it |
| `SAVE AT STOP` | Music is playing. It saves when you stop |
| Notes drop out with big chords and harmony | The voice pool is shared. Lower the harmony's VOICES, or hold GLO to see the load |
| Everything sounds far away | Lower the reverb's MIX (ENV on Play, K1) or choose OFF |

---

## 19. Glossary

| Word | Meaning |
|---|---|
| **Ahenk** | The overall pitch of the instrument, as a whole ensemble tunes together |
| **Aksak** | "Limping": a rhythm with a long beat among short ones, e.g. 2+2+2+3 |
| **Davul** | The large double-headed drum of outdoor music |
| **Halk** | Folk (as in *halk muzigi*, folk music) |
| **Karar** | The makam's tonic, where melodies come to rest |
| **Koma** | Comma: a ninth of a whole tone (53 to the octave) |
| **Kocek** | Ottoman-era male dancer (see 1) |
| **Kocekce** | The kocek's dance-song suites; Erkin's 1943 rhapsody |
| **Makam** | A Turkish melodic mode: scale, tonic and characteristic melodic path |
| **Mey** | A double-reed folk pipe with a dark, soft tone |
| **Orkestra** | Orchestra |
| **Perde** | A named pitch (literally a fret) |
| **Susleme** | Ornamentation |
| **Usul** | A rhythmic cycle |
| **Yanki** | Echo, reverberation |
| **Zurna** | A loud double-reed shawm, the davul's partner |

---

## 20. Credits

Kochekche is free software (GPL-3.0). It builds on fm1-base and felucca-bsp (MPL-2.0)
and Felucca's FM6 engine (msfa, Apache-2.0). The fonts are under the SIL Open Font
License.

Dedicated to the memory of **Ulvi Cemal Erkin** (1906-1972), and to the Turkish Five,
the kocek dancers, and the musicians who kept their tunes alive.
