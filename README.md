# Kochekche: firmware for the M-VAVE FM-1

Kochekche is custom firmware for the M-VAVE FM-1 (a JieLi AC79 synthesizer with a
240 x 240 RGB565 screen, 27 velocity keys, 14 buttons and 7 encoders). It is an
homage to Ulvi Cemal Erkin's orchestral dance rhapsody *Kocekce* (1943): every
instrument exists twice, as its **Halk** (folk) form and its **Orkestra**
translation, and K4 morphs live between the two.

Version **v0.8** (Phases 1 to 7). The end-user guide is
[docs/USER_MANUAL.md](docs/USER_MANUAL.md); the screen-by-screen visual spec is
[docs/UI_SPEC.md](docs/UI_SPEC.md).

| Phase | What it added | Main files |
|---|---|---|
| 1 | 8 instruments + kit, Halk/Orkestra morph, UI | `app/app.c`, `app/ui.c`, `app/dsp/` |
| 2a | Demo song player (ULVI) | `app/player.c`, `songs/` |
| 3 | Makam tuning: 9 makams + WESTERN, karar, perde edits, ahenk, drone | `app/tuning.c`, `tools/makams.py` |
| 4 | Usul sequencer (16 patterns, chain), Davul-Zurna mode, the one clock | `app/seq.c`, `app/clock.c`, `tools/usuls.py` |
| 5 | Ornaments (susleme), Erkin harmony | `app/orn.c`, `app/harm.c` |
| 6 | Rhapsody (sections A..H, automation lanes), accelerando | `app/rhap.c`, `app/clock.c` |
| 7 | Reverb (yanki): ACIK HAVA, SALON, RADYO, AUTO | `app/reverb.c` |

## Repository layout

```
app/                the firmware (one unity build: app.c includes the rest)
  app.c             main loop: settings, screens' input, glue; #includes the modules below in order
  clock.c           the one clock: transport owner, MIDI clock in/out, accelerando, main->audio message queue
  tuning.c          makams, karar, perde edits, ahenk, drone          (tables: gen/makams.h)
  orn.c             ornament scripts (graces, trills, slides...) per instrument and side
  player.c          the demo song player                               (songs: gen/songs.h)
  seq.c             the usul sequencer, Davul-Zurna                    (usuls: gen/usuls.h)
  harm.c            the Erkin harmony (DRONE+5, QUARTAL, TRIADS, AUTO)
  rhap.c            the Rhapsody: sections, transitions, lanes, tempo curves
  reverb.c          the reverb: 4-line FDN at 22.05 kHz, echoes, diffusers
  ui.c              every screen's drawing (UI_SPEC.md)
  dsp/kvoice.c      the voice layer: 8 parts, voice pool, morph, ornaments, glide, reverb sends (-O2 unit)
  dsp/fm6_core.c    the 6-operator FM engine (from Felucca's FM6 / msfa)
  gen/              generated headers (fonts, tables, instruments, makams, usuls, songs, UI images)
  fm1.toml          build settings for fm1-base's build.py
docs/UI_SPEC.md     the visual and interaction spec, screen by screen
docs/USER_MANUAL.md the end-user manual (with the homage)
fm1-base/           the platform: device BSP glue, host simulator, build and install tools (MPL-2.0)
songs/              the demo song: MIDI + its lane map (ulvi.map.json)
tests/              host-simulator scripts (*.txt) and listening checklists (*_CHECK.md)
tools/              generators (instruments, makams, usuls, fonts, UI) and analysis (rt60.py, analyse.py)
```

## Building

Prerequisites: macOS or Linux, Python 3, and Docker (the device toolchain runs in a
container). `tools/env.sh` sets `KPY` (the Python to use) and forces `CC=/usr/bin/cc` for
the host simulator (an Anaconda `CC` has no macOS SDK).

```sh
./build.sh            # device firmware  -> app/build/kochekche.fwsc
./build.sh --host     # host simulator   -> app/build/host/kochekche_host
```

`build.sh` regenerates every table first (`tools/gen_tables.py`, `instruments.py`,
`makams.py`, `usuls.py`, `gen_kfont.py`, `gen_ui.py`, `midi2song.py`), then runs
`fm1-base/tools/build.py app`. The build checks the budgets and prints them, e.g.

```
image 214888 B; RAM code .ram_text 3716 B of 32768; RAM .data+.bss 74352 B of 98304; pool 128412 B of 344064
```

Toolchain rules for the device (the build enforces some, not all):

- No 64-bit division (the device links no libgcc): use `ck_udiv64()` or float. Avoid
  64-bit multiplies in hot paths.
- Big buffers go in the pool: `static T x PLAT_POOL;` (the sequencer's patterns, the
  rhapsody's store, the reverb's delay lines).
- The render side (everything reached from `app_render` / `ck_tick`) never blocks, never
  touches flash, never draws.
- ASCII only in every name and every string shown.

## Flashing

```sh
. tools/env.sh
$KPY fm1-base/tools/fm1_install.py app/build/kochekche.fwsc --yes     # install over USB
$KPY fm1-base/tools/fm1_install.py --info                             # should show [running]
```

The package identity is `FM-1_4300` for development builds (`id_prefix` in
`app/fm1.toml`; releases `FM-1_43XXYYZZ`, after 1943).

## Host simulator and tests

The simulator runs the whole firmware on the computer: screen, keys, knobs,
audio (WAV out), flash store, MIDI. A test is a script:

```sh
mkdir -p app/build/t/seq
app/build/host/kochekche_host tests/seq.txt app/build/t/seq     # OUTDIR must exist
```

Script commands (see the head of `fm1-base/host/plat_host.c` for the full list):
`wait MS`, `tap|press|release BUTTON`, `key K down VEL` / `key K up`,
`turn ENCODER N`, `shot NAME`, `wav NAME` / `wavstop`, `flash_dump` / `flash_load`,
and `expect NAME VALUE` (also `<N`, `>N`, `>=N`). The expect names are in
`app_expect()` at the end of `app/app.c`.

Run every suite:

```sh
./build.sh --host
for t in tests/*.txt; do n=$(basename $t .txt); mkdir -p app/build/t/$n
  app/build/host/kochekche_host $t app/build/t/$n | grep -a "FAIL\|host:"; done
tools/test_migrate.sh      # settings from v0.6 / v0.7 (KCK2) load in this version
```

| Suite | Covers |
|---|---|
| `boot` | splash, demo at power-on, Play |
| `sounds` | every instrument and kit pad, both sides, morph sweeps (WAVs) |
| `demo` | demo player timing, loop, nudge, ensemble morph |
| `makam` | all makams, karar, perde edits, ahenk, drone, WESTERN |
| `usuls` | all 12 usuls, feel, variations |
| `seq` | patterns, step entry, live recording, chain, copy/paste, save, Davul-Zurna |
| `orn_harm` | ornaments and harmony in all 10 makams x 4 modes (generated: `tools/gen_orn_harm_test.py`) |
| `rhapsody` | template, transitions, lanes, recording, accelerando, tempo smoothness |
| `reverb` | types, RT60 per type (`tools/rt60.py`), sends, idle skip, cost |
| `screens` | every screen's drawing |
| `chain_wrap` | audit regressions: chain wrap, SAVE while playing, rhapsody store check |

The `tests/*_CHECK.md` files are listening checklists for things a script cannot judge.

For sanitizers, build the simulator with a wrapper compiler. `env.sh` overrides `CC`,
so call `build.py` directly after sourcing it:

```sh
. tools/env.sh
printf '#!/bin/sh\nexec /usr/bin/cc -fsanitize=address,undefined -fno-omit-frame-pointer -g "$@"\n' > /tmp/ccsan
chmod +x /tmp/ccsan
CC=/tmp/ccsan $KPY fm1-base/tools/build.py app --host
nm app/build/host/kochekche_host | grep -c __asan_init     # must be > 0
```

## Architecture

### Two sides

- **Main loop** (`app_frame`, called continually by the platform): input, screens, drawing, settings,
  flash. It talks to the audio side through `ck_post()` (a single-writer queue in
  `clock.c`) and through the voice layer's event queue (`kv_*` calls post events).
- **Render side** (`app_render`, every 128 frames = 2.9 ms): `kv_render_fx()` renders
  32 samples at a time and calls `ck_tick()` before each block, which runs: the queued
  messages, pending kit hits (flams), the accelerando, the demo (`pl_clock`), the
  sequencer (`sq_clock`), the rhapsody (`rh_tick`), the harmony (`hm_tick`), and the
  MIDI clock. Then the reverb (`rv_process`) runs on the wet buffer, and each channel
  is soft-clipped.

### The voice layer (`dsp/kvoice.c`)

8 parts share one voice pool:

| Part | Use | Priority |
|---|---|---|
| 0 | the keys | highest |
| 1..3 | the sequencer's (and the demo's) LEAD, SECTION, BASS | per track |
| 4 | the kit (PERC) | 3 |
| 5 | a demo song's fifth lane, if it has one | |
| 6 | the drone | 1 |
| 7 | the harmony | 0 |

Each instrument has two FM patches (Halk `h`, Orkestra `o`). The morph either
interpolates every patch value (one voice) or, for pairs marked `crossfade`, renders
both and crossfades. `kv_morph_force` (-1 = none) lets the rhapsody's automation drive
every part's morph. `kv_part_send()` sets each part's reverb send.

### Clock and transport (`clock.c`)

One transport (`ck.owner`: demo or sequencer; taking it stops the other). Step math
is Q32 ticks per 32-sample block. The tempo always goes through
`ck_tempo(bpm, lo, hi)`, which applies the accelerando factor `ck.acc` (held
GLO + OCT: linear +0.15 per second, or exponential x 2^(0.25 per second), clamped
0.25..4 and to the player's BPM range). A stop resets it.

### Rhapsody (`rhap.c`)

Up to 8 sections, A..H. Each has 1..4 sources (patterns or usul presets), repeats, a
tempo start/end (linear or exponential), a morph start/end or one of 4 automation
lanes (48 points a cycle, up to 16 cycles; length PATTERN / SECTION / FREE), a makam,
karar, ornament, harmony, drone, a reverb scale, and a transition (CUT / FILL / BREAK /
RAMP). It is stored as `OBJ_RHAP`. The template KOCHEKCHE is:

| Section | Usul | Cycles | Tempo | Morph | Out |
|---|---|---|---|---|---|
| A | Semai | 4 | 70 | 0 | BREAK |
| B | Aksak | 6 | 110 to 130 | 0 to 30 | RAMP |
| C | Devr-i hindi | 8 | 140 | 30 to 60 | FILL |
| D | Aksak | 8 | 150 to 190 (exp.) | 60 to 85 | RAMP |
| E | Aksak | 8 | 200 to 230 | 100 | CUT |

### Reverb (`reverb.c`)

A 4-line feedback delay network at 22.05 kHz (half rate) with float delay lines in
the pool, a pre-delay, two allpass diffusers (113, 79), and an echo line for the
open-air slapbacks.

| Type | RT60 | Character |
|---|---|---|
| ACIK HAVA | 0.35 + 0.5 x size s | open air; 2 slapback echoes at 60..160 ms and 110..200 ms by DISTANCE |
| SALON | 2.0 + 0.8 x size s nominal (about 1.75 to 2.45 s measured) | concert hall, soft damping |
| RADYO | 0.5 + 0.9 x size s | bright plate (the old radio studio) |
| AUTO | follows the morph | ACIK HAVA at Halk, SALON at Orkestra |

Parameters glide. A change of line set fades out and back in. After about 3.5 s of
silence the reverb skips its work entirely. Measured cost on the host is about 9 to
12 % of the render with 8 notes sounding, so an estimated 3 to 5 % of the device CPU,
and 0 at rest. GLO + LFO on the Reverb screen shows the live figure on the device.

### Flash store

`plat_store_*` objects (A/B sectors, CRC, torn-write safe). Offsets are fixed from
release to release (`APP_STORE_MAP` in `app/app.h`):

| Object | Offset | Contents |
|---|---|---|
| `OBJ_SETTINGS` | 0xFC000 | instrument, octave, morph and knobs per instrument, ornament, harmony, reverb (`settings_t`, magic KCK3, 64 B) |
| `OBJ_PANEL` | 0xDC000 | the platform's panel calibration |
| `OBJ_SEQ` | 0xD0000 | the chain, loop, globals |
| `OBJ_PAT0..3` | 0xD2000..0xD8000 | the 16 patterns, 4 per object |
| `OBJ_RHAP` | 0xCE000 | the rhapsody (sections, lanes, LATCH, SEQ LANE...) |

Settings migrate forward: KCK1 (v0.1 to v0.5, 48 B) and KCK2 (v0.6 and v0.7, 60 B)
load with their own values kept and the new fields at their defaults. A record that
fails validation falls back to the defaults. The rhapsody store is validated field by
field (`rh_ok`); an invalid one loads the template.

Flash writes happen only in the main loop and **never while something plays**: an
erase silences the audio for 8 to 17 ms. Every SAVE that arrives during playback
says `SAVE AT STOP` and is done when the music stops.

## Design rules

- The look is "80s Turkish public TV": chocolate ground, cream text, a mustard /
  orange / brown stripe. Halk is always orange, Orkestra always mustard, and names say
  it too (colour never carries meaning alone). See `docs/UI_SPEC.md`.
- Only the regions that changed are redrawn; drawing never blocks audio.
- ASCII only in names (KEMENCHE, not the Turkish spelling).

## Licences

Kochekche is GPL-3.0-only (`LICENSE`). It builds on fm1-base and felucca-bsp
(MPL-2.0) and Felucca's FM6 engine (msfa, Apache-2.0). The fonts are under the SIL
Open Font License. See `LICENSES/`.
