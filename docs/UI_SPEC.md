# Kochekche UI spec (Phases 1 to 7)

Visual target for the firmware's screens. The `.dc.html` files in `design/` are the
source mockups (HTML, viewable in a browser apart from their editor runtime); this
document is the authoritative spec to implement from.

## Scale
- Mockups are drawn at **480 x 270 px**, i.e. 2x a placeholder 240 x 135 display.
- Step 0 of the firmware work finds the real FM-1 display size. Scale every
  coordinate below proportionally to that size; keep the layout order and hierarchy.
- All text is ASCII only (see naming rule in the main prompt).

## Look: 80s Turkish public TV
Dark chocolate brown screens, cream text, and a thin three-colour stripe
(mustard / orange / brown) like an 80s TV ident. Halk is always orange, Orkestra is
always mustard. Never use colour alone to carry meaning: names and labels also say it.

## Colour tokens (RGB888, convert to the display's format, e.g. RGB565)
| Token        | Hex      | Use                                       |
|--------------|----------|-------------------------------------------|
| ground       | #2A1A0E  | screen background                         |
| panel        | #3D2715  | header bar, knob cells, pads, bar track   |
| line         | #6B4626  | borders, dividers, idle gauge arc         |
| selected     | #4B301A  | selected list row / hit pad fill          |
| text         | #F3E3B5  | primary text, selection outline, marker   |
| dim          | #C9A46A  | labels, hints, secondary text             |
| halk         | #F5843F  | folk instrument names, Halk end of morph  |
| orkestra     | #F2B632  | orchestral names, Orkestra end, morph gauge |
| stripe_brown | #8B4A1F  | bottom band of the 80s stripe             |

Stripe = three 2 px bands (design px) top to bottom: orkestra, halk, stripe_brown.

## Type
- **Labels / titles**: pixel caps font (mockups use "Silkscreen"). Sizes 11 px
  (labels) and 34-40 px (instrument title, splash wordmark).
- **Values / names / hints**: tall bitmap terminal font (mockups use "VT323"),
  18-30 px.
- On the device, use bitmap fonts of similar character. Two fonts at most; if
  flash is tight, one pixel font in 2-3 sizes is fine.

## Shared elements
- **Stripe**: 6 px tall, full width, top edge of every screen.
- **Header bar**: 26 px, panel fill, 2 px line border at bottom. Left: label in
  pixel caps (dim). Right: status in values font (dim, key value in text colour).
- **Footer hint bar**: 24 px, 2 px line border on top, 3-4 hints spread evenly
  (dim), e.g. `HOME: BROWSE   EDIT: MORE   OCT -/+`.
- **Morph bar**: `HALK [track] ORKESTRA nn%`. Track 14 px tall, panel fill, 2 px
  line border. Fill from left = morph %, gradient halk -> orkestra. Marker: 4 x 20 px
  text-colour bar at the morph position, overhanging the track by 5 px top and bottom.
- **Knob gauge**: 270 degree arc, radius 17, stroke 5, starting bottom-left
  (rotated 135 degrees), idle arc in line colour, value arc in text colour
  (orkestra colour for the morph knob). Value number centred. Below it the knob id
  (`K1`, dim, pixel caps) and parameter name (values font).
- **List row**: 22 px tall: number (dim), Halk name (halk), Orkestra name
  (orkestra), mode tag (dim). Selected = selected fill + 2 px text-colour outline.
- **Drum pad**: 108 x 82 px, panel fill, 2 px line border; key name top (dim,
  pixel caps), Halk name (halk), Orkestra name (orkestra). Hit = selected fill +
  text-colour border, flash about 80 ms.
- **Mode badges**: MONO (text colour), POLY (orkestra), DRUM (halk): pixel caps
  11 px in a 2 px outlined box.
- **Logo mark**: 8-point star = two 24 px squares, one axis-aligned (halk
  outline), one rotated 45 degrees (orkestra outline), 6 px text-colour square in
  the centre.

## Screens

### 1. Splash (boot)
Centered column: logo mark; `KOCHEKCHE` wordmark (pixel caps, 40 px, text);
`HALK ----- ORKESTRA` with a 80 x 4 px halk->orkestra gradient between the words;
`1943 - for Ulvi Cemal Erkin` (dim). Stripe at top. Wide three-band stripe (each
8 px, 4 px gaps: orkestra, halk, stripe_brown) across the full width about 34 px
above the bottom edge. The version (`v0.8`) small, bottom right (dim). Shown while the demo song plays once at power-on (every lane at 50 % Halk / 50 % Orkestra, no loop, about 13.5 s), then Play; any button or knob ends it and the music. Without a song, about 1.5 s.

### 2. Play (main screen)
Top to bottom: stripe; header (the makam and its karar, `HICAZ - DUGAH`, then a small
`DRONE` badge while the drone plays (pixel caps in orkestra, 1 px orkestra border on
selected fill) | `OCT +0  V 1/1`; a long karar name is cut to leave the status room);
instrument title row: Halk name in pixel caps 34 px (halk) followed by
`/ ORKESTRA NAME` (values font 26 px, orkestra); morph bar; row of 4 knob cells
(equal width, panel fill, 2 px line border): K1 BRIGHT, K2 VIBRATO, K3 ATTACK,
K4 MORPH; footer hints (`HOME: BROWSE   EDIT: MORE   SEL: MAKAM   OCT -/+`).
`V 1/1` = active voices / max voices. While a key is held, K1 is perde mode: the
perde overlay (8.) covers the knob cells.

### 3. Instrument browser (HOME)
Stripe; header `INSTRUMENTS` | `HALK / ORKESTRA` (each in its colour); 9 list rows:
01 ZURNA / OBUA+PIKOLO, 02 KAVAL / FLUT, 03 KLARNET / KLARINET,
04 BAGLAMA / PIZZ. YAYLILAR, 05 KANUN / ARP+CHELESTA, 06 KEMENCHE / KEMAN,
07 MEY / FAGOT, 08 BORU / TROMPET, 09 KIT / PERKUSYON; footer
`K1: SCROLL   KEY: AUDITION   HOME: SELECT`.

### 4. Morph overlay
Pops up while K4 turns; returns to Play about 1 s after the knob stops.
Stripe; header line `K4 MORPH` | `CROSSFADE: OFF/ON` (whether this pair crossfades
instead of interpolating); two name boxes side by side (left: HALK label + name,
halk border; right: ORKESTRA label + name, orkestra border, right-aligned). Box
brightness follows the morph: Halk box fades from 100% to 40%, Orkestra box from
40% to 100%. Big percentage (pixel caps 44 px). 20-segment meter, segments lit up
to the morph value with the halk->orkestra gradient across the segments, unlit =
selected colour. Caption row: `0 RAW REED   50 BLEND   100 SECTION` (text changes
per instrument).

### 5. Percussion kit
Stripe; header `09 KIT` | `MORPH nn% - KEYS C-G`; 4 x 2 pad grid:
C DAVUL/TIMPANI, C# CHIRPI/BASS DRUM, D DUM/SNARE, D# TEK/RIMSHOT,
E KA/SNARE GHOST, F DEF/TAMBOURINE, F# ZIL/TRIANGLE, G ZIL OPEN/BELLS.
Pad flashes on hit. Footer `K1: TUNE   K2: DECAY   K3: SNAP   K4: MORPH`.

### 6. Demo (Phase 2a)
Opened with PLAY from any screen (it starts playing); HOME returns to Play while the
song plays on. Stripe; header `DEMO - ULVI` | `160 BPM  4/4` (the tempo in text
colour, `BPM` and the meter dim; a nudged tempo adds its offset, dim: `184 BPM +8  4/4`;
no song: `DEMO` | `NO SONG`). Four lane rows (list-row style, no selection): lane
name (dim), Halk name (halk), Orkestra name (orkestra), and at the right end a small
activity block (12 px square, 1 px line border, panel fill) that lights in text colour
when its lane plays a note and fades back to panel in about 150 ms. Morph bar (as on
Play; K4 here morphs the whole ensemble). Progress: a thin bar across the width (track
panel with a line border, fill in text colour, the song's position), and under it
`BAR 03:2` (label in pixel caps, dim; value text colour), `PLAYING` (text) / `STOPPED`
(dim) centred, `LOOP ON` / `LOOP OFF` (dim) right. Footer
`PLAY: START/STOP   EDIT: LOOP   OCT: TEMPO   HOME: BACK`. Without a song the rows
show `NO SONG` (pixel caps, text) and a dim hint.

On the 240 x 240 FM-1 screen: rows of 20 px at y 34, 56, 78, 100; activity blocks at
x 216; morph bar at y 128; progress bar at y 160 (5 px), its counter row below.

### 7. Makam (Phase 3)
Opened with SEL (printed on the panel; SCL in Felucca's names) from Play or Demo; SEL
again or HOME goes back. Stripe; header `MAKAM` | the tuning mode (`MAKAM`, `12-TET`
or `FOLLOW`, text colour). Left: `WESTERN` and the nine makams as list rows (number dim, name; the
current one in text colour inside the 2 px selection outline). Right column: `KARAR`
(pixel caps, dim) over the karar's perde name (values font, halk; `DUGAH`, or
`CHARGAH -1` between perdes); `STEPS` over the scale strip: a line track with a
block (5 x 15 px) for each degree from the karar to the eighth, spaced by its commas
(53 commas across 120 px), the karar and the eighth in halk, a degree with a perde
edit in orkestra, the rest text colour; the step sizes in commas under the gaps
(condensed, dim: `8 5 9 9 4 9 9`). Then three label / value lines: `AHENK` `0` or
`+1 KOMA -1 ST`; `DRONE` `OFF` (dim) or `MEY +5 50%` (orkestra; `+5`: with the
fifth); `PERDE` `AS AEU` (dim) or `3 EDITED` (orkestra). Footer
`K1: MAKAM   K2/3: KARAR   FX: DRONE   SEL: BACK`.

Controls: K1 / SELECT / PRESET the makam (it starts on its own karar); K2 the karar
by commas, K3 by perdes; SEL held + K2 / K3 the ahenk (commas / semitones); K4 the
drone level; EDIT the tuning mode; FX drone on / off; ENV the fifth; LFO the drone's
instrument; REC resets the makam's perde edits.

WESTERN (no makam: every key its own note, 12-TET) shows `KEYS` / `AS WRITTEN`,
thirteen even blocks with `12 EQUAL SEMITONES`, and `PERDE` `12-TET`; its Play header
reads `WESTERN - C`; the karar and perde mode do nothing there.

On the 240 x 240 FM-1 screen: rows of 18 px from y 32 in the left 98 px; the right
column from x 100: karar at y 32, strip at y 78, the lines at y 128.

### 8. Perde overlay (Phase 3)
On Play, while a key is held and K1 turns, over the knob cells (panel fill, 1 px
line border), until the key is let go or 1.5 s after the last turn: `PERDE` (pixel
caps, dim); the key's perde name (values font, text: `EVICH`); right, the move in
commas (pixel caps 16 px, orkestra when moved: `+2`, then `KOMA` dim); a ruler of
19 ticks for -9 .. +9 (0 tallest in text colour, 4 and 9 taller, the rest short,
line colour), with a 3 px orkestra marker at the move, and `-9`, `0`, `+9` under it
(condensed, dim).

### 9. Sequencer (Phase 4)
SEQ (tapped: acted on when let go) opens it from any screen; SEQ again or HOME goes
back (the sequencer plays on). Stripe; header `USUL - AKSAK 9/8 2+2+2+3` (pixel caps,
dim; shortened to fit: the grouping dropped first, then `USUL - `) | the tempo (text
colour) then `BPM  P01` (dim): the base note's BPM, the pattern number.

Under the header a playhead bar (4 px, text colour) over the step playing. Then four
track rows (30 px): left the track's sound, its halk name (halk) over its orkestra
name (condensed, orkestra), `DARBUKA` / `DAVUL` over `USUL` (the preset plays) or
`PERKUSYON` (edited) on PERC; the track being edited marked by a 3 px halk bar at the
left edge. Right the step grid, one cycle of the usul: one cell per base note, the
groups 6 px apart, each cell as wide as the step sounds (so a 3-group is the long
beat, shortened by the aksak feel as it plays). PERC cells show the stroke letters
(`D` `T` `K` `Z` `F`, a second small letter for a stroke on the half step; strong in
text colour, soft dim). Melodic cells: a note starts in a selected-fill block with its
degree (`1`..`7` from the karar, `#` its alternate, `'` / `,` octaves; orkestra when
it glides); a held note continues as a line. SECTION shows its two voices as two half
rows. The step cursor (step entry) is a 2 px text-colour outline.

Two info lines: `CYCLE 1/2  VAR 1  FEEL 40` (dim; `REC` in halk at the right while
recording); then by focus: `TRACK LEAD  QUANT ON  LOOP`, or step entry's `STEP 05
LEN 2  VEL 96  GLIDE`, or the chain `CHAIN 01 [02] --  LOOP`. Footer by focus:
`PLAY  REC  FX: USUL  SELECT: PATT` (`PLAY: STOP` while playing);
`KEY: NOTE  K1-3: LEN VEL GL  REC: DEL`; `SELECT: SLOT  PRESET: PATT  K1: LOOP`.

Controls (focus PLAY): PLAY play / stop; REC live recording on / off (GLO + REC:
quantize on / off); EDIT the focus (PLAY, STEP, CHAIN); ENV the track (PERC, LEAD,
SECTION, BASS); ALGO the track's instrument (PERC: darbuka / davul); FX the usul
picker; LFO clear the track (PERC cleared already: the usul's preset again); GLO +
LFO clear the pattern; ARP copy the pattern, GLO + ARP paste; SAVE store the
patterns and chain (playing: at the stop); SELECT the pattern; PRESET the tempo; K1
cycles (1..4); K2 the aksak feel; K3 the variation; K4 MORPH, every part, live.
Focus STEP: SELECT the step, PRESET the pattern, ALGO the track, a key writes the
note at the step (SECTION: a chord of two), K1 length, K2 velocity, K3 glide (PERC:
K2 velocity, K3 the half-step double), REC deletes. Focus CHAIN: SELECT the slot,
PRESET its pattern (`--` ends the chain), K1 loop on / off, REC deletes the slot;
PLAY here plays the chain. The keys always sound the track (C .. G the kit's pads on
PERC); OCT moves them; SEL opens the Makam screen (a makam change re-voices the
patterns at once).

On the 240 x 240 FM-1 screen: header at y 6; playhead at y 32; rows at y 40, 72, 104,
136; the grid from x 58, 178 px wide; info at y 170; footer at y 218.

### 10. Usul picker (Phase 4)
FX on the Sequencer. Stripe; header `USUL`. Twelve list rows (15 px): name (text
colour, the chosen one in the selection outline), the meter (`9/8`), the grouping
(condensed, dim: `2+2+2+3`), and a block preview, one block per group: a short beat
10 px text colour, a long beat 15 px halk. Footer `K1: USUL  FX: OK  HOME: BACK`.
K1 / SELECT / PRESET move; FX takes it for the pattern (the usul's own tempo and
percussion preset; from the end of the cycle playing); HOME back unchanged.

### 11. Davul-Zurna (Phase 4)
SEQ held + PLAY, from any screen (again, or HOME / SEQ, to leave: the davul stops,
the keyboard's own instrument returns). Stripe; header `DAVUL-ZURNA` (+ a `MEY` badge
with the drone) | the tempo `BPM`. Two outlined boxes (64 px high): `KEYS` over
`ZURNA` (pixel caps 24 px, halk) and `USUL` over `DAVUL` (orkestra); in the DAVUL box's
corner a 16 px block that flashes orkestra on each davul stroke (full on a strong
one, softer on a soft one, gone in 120 ms). The usul's name and meter (values font),
then its beats as cells across the screen (grouped as on the grid; the stroke letter
in each; the beat playing in text colour). The tempo (pixel caps 24 px) and `BPM`;
`PLAYING` / `STOPPED`; `VARIATION` with `BASE` `V1` `V2` (the one playing selected);
`FILL` (lit orkestra while asked or playing); `MEY` (orkestra) with the drone.
Footer `SELECT: USUL  PRESET: BPM  K1: VAR  K2: FILL`.

The keys play the zurna (Halk, the makam's own tuning); the davul plays the usul
(DAVUL for dum, CHIRPI for tek). SELECT the usul and PRESET the tempo, on the fly:
both land at the end of the cycle. K1 the variation, K2 a fill on the next cycle, K3
the aksak feel, K4 MORPH; FX the mey drone on the karar; PLAY stops / starts the
davul.

### 12. Ornament - susleme (Phase 5)
FX on Play. Stripe; header `ORNAMENT - SUSLEME` | the status. The instrument's title
(as on Play). A panel: the amount's gauge (K1, 0 = off, orkestra), `AMOUNT` with
`OFF` / `SPARE` / `ORNATE` / `RICH`, `PHRASE` `VARY` / `SAME` (ENV) and the rule in
small type: phrase starts, ends, long notes. Under it the instrument's two sets in
two columns, `HALK` (halk) and `ORKESTRA` (orkestra), one ornament a row (values
font): the side K4 has left is drawn in the line colour; the ornament just played
is boxed in text colour for 250 ms. Footer `K1: AMOUNT  ENV: VARY  K4: MORPH  FX: BACK`.

ALGO on Play turns the amount too (the status says `ORNAMENT nn`). Play's header
carries `ORN nn` (orkestra badge) while the amount is above 0. The sequencer: GLO +
K1 the track's amount, GLO + K2 vary / same every loop (both in the info line:
`ORN 40 SAME`); in STEP focus GLO + K3 the step's override, `AUTO NONE FORCE GRACE
TRILL MORDENT TURN SLIDE` (shown as `ORN FORCE` on the step line). The demo: ALGO
turns its LEAD lane's ornaments on / off (off at first).

### 13. Erkin harmony (Phase 5)
ARP on Play (GLO + ARP anywhere but the sequencer: on / off, back to the last mode).
Stripe; header `ERKIN HARMONY` | the status. Left, the five modes as list rows (18 px,
the selected one boxed): `OFF`, `DRONE+5`, `QUARTAL`, `TRIADS`, `AUTO`. Right,
key / value rows: `VOICES` 2 / 3 (K2), `RATE` `NOTE` `BEAT` `CYCLE` (K3), `STYLE`
`SUSTAIN` / `ARP` (ENV), `INST` `AUTO` or an instrument (LFO; orkestra when chosen).
The live strip, an outlined panel: `MELODY` and its perde, `CHORD` and its perdes
high to low, the karar and guchlu in halk, the other degrees in orkestra, `KABA` /
`KK` under the named range (WESTERN: note names). Footer `K1: MODE  K2: VOICES
K3: RATE  ENV/LFO`. Play's header carries `HARM QRT` / `DRN` / `TRI` / `AUTO` (halk
badge) while it is on; with badges the label is the makam alone.


### 14. Rhapsody (Phase 6)
GLO + SEQ from any screen (again, SEQ or HOME: back to the Sequencer). Stripe; header
`RHAPSODY` (+ `AUTO` orkestra badge while the automation drives the morph, `REC` /
`DUB` while a lane records) | the tempo `BPM`, with a 9 px orkestra triangle before
it while the tempo moves (up: faster, down: slower). The timeline (y 32..112): the
tempo curve as dots (40 BPM at the floor line, 300 at the top) over the sections'
blocks, A..H in order, each as wide as its cycles (a BREAK's silent cycle counted),
filled with the Halk -> Orkestra gradient from its morph start to its end (a block on
a lane: hatched), its letter in pixel caps; the chosen block outlined 2 px in text
colour; the playhead a 2 px orkestra line; a halk bar under the blocks while a lane
records. Under it the chosen section: its sources and repeats, its tempo and curve
and its way out, its morph (or lane) and makam, then where it plays (`PLAYING B 64%`,
`BREAK`, `LOOP`, `NEXT`, `> D`, `LATCH`, `K4`), orkestra while it plays. Footer `PLAY
SEL: SECTION  FX: JUMP  EDIT`.

PLAY plays from A (GLO + PLAY: the cycle playing slows to a cadence, then it stops);
SELECT / K1 choose a section; FX jumps there (at the end of the cycle; stopped: plays
from there); ENV loops the section; LFO goes on to the next at the end of the cycle;
REC records K4 into the section's lane (lane 1 if it had none), GLO + REC overdubs,
REC again stops; ARP LATCH; GLO + LFO loads the KOCHEKCHE template; SAVE keeps it
(stopped); K4 the morph, live (it takes over from the automation; LATCH off: it gives
back 1.5 s after K4 rests); EDIT the Section screen.

The accelerando, in every mode that plays (demo, sequencer, Davul-Zurna, rhapsody):
GLO + OCT+ held speeds up, GLO + OCT- held slows down, let go it holds; a stop sets it
back. Its curve LINEAR (+0.15 x a second) or EXPONENTIAL (x 2^0.25 a second); 40..300.

### 15. Section (Phase 6)
EDIT on the Rhapsody screen. Stripe; header `SECTION B` | the tempo. Nine rows of 20
px: the field's name (dim) left, its value right (text colour; the global ones
orkestra), the chosen row boxed; a line before the global fields. SELECT moves (the
list scrolls), K1 / PRESET change, ALGO another section, FX does `LANE MAKE`, EDIT /
HOME back. Fields: SECTION (PLAYS / OFF), SOURCE 1..4 (`--`, P01..P16, an usul's
preset), REPEATS, TEMPO START / END, TEMPO CURVE, MORPH START / END, MORPH LANE (NONE,
LANE 1..4), LANE LENGTH (PATTERN / SECTION / FREE), LANE CYCLES, LANE MAKE (RAMP UP,
RAMP DOWN, SINE, CLEAR), MAKAM, KARAR (AS IT IS or commas), ORNAMENT, HARMONY, DRONE,
TRANSITION (CUT / FILL / BREAK / RAMP); then SEQ LANE (the lane the Sequencer plays),
ACCEL CURVE, CADENCE, LATCH.

The morph bars (Play, Demo) carry the automation's value as a hollow orkestra marker
(line colour while K4 has taken over); Play's header an `AUTO` badge.

### 16. Reverb - yanki (Phase 7)
ENV on Play. Stripe; header `REVERB - YANKI` | the status. Left, the types as list
rows (18 px, the chosen one boxed): `OFF`, `ACIK HAVA`, `SALON`, `RADYO`, `AUTO`.
Right, an outlined panel with the room's picture over 3 s: the dry hit (a text-colour
bar at 0), the slapbacks as halk spikes (ACIK HAVA, and AUTO toward Halk), the decay
as an orkestra slope fading into the panel down to -60 dB at its time; `RT 2.1 S`
under it and `ECHO 110 MS` (halk) when there are echoes; `DRY` when OFF. Four gauge
cells (54 x 84): K1 `MIX`, K2 `SIZE` (`DISTANCE` in ACIK HAVA and AUTO), K3 `TONE`,
K4 `MORPH` (orkestra). LFO turns the cells into the sends of the four tracks the
sequencer and the demo play: `LEAD`, `SECTION`, `BASS`, `PERC`. Footer `SEL: TYPE
K1-K3  LFO: SENDS  ENV: BACK`.

SELECT / PRESET / ALGO choose the type. AUTO goes from ACIK HAVA at Halk to SALON at
Orkestra with the sounding morph (a lane, the rhapsody, K4). The keys send all of
themselves, the drone and the harmony a part; a rhapsody section's `REVERB` scales
the tracks' sends. Tails ring out through a stop, a section's or a makam's change.
GLO + LFO says the reverb's CPU share and the whole render's (since the last ask).

## Implementation notes
- SAVE never writes the flash while something plays (an erase silences the sound for 8-17 ms): it says
  `SAVE AT STOP` and saves when the music stops (settings, patterns, the rhapsody alike).
- Redraw only changed regions (morph bar, gauges, pads) to keep the audio
  thread safe; never block audio for drawing.
- Gradients can be precomputed as small lookup tables.
- If the screen is monochrome or very small, keep the structure and replace
  colour coding with the text labels (HALK / ORKESTRA) and inverse video for
  selection.
