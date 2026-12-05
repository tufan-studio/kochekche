#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Kochekche: a MIDI file and its mapping -> the song table the firmware embeds (app/gen/songs.h).

  python3 tools/midi2song.py SONG.mid SONG.map.json [more pairs ...] [-o app/gen/songs.h]
                             [--optional | --no-optional]
  python3 tools/midi2song.py --maps songs/*.map.json [-o ...]   each map names its file: "midi": "x.mid"
                                                                (beside the map); no map: no songs.h

Standard library only. The mapping (JSON) folds the file's tracks into lanes, each played by one Kochekche
instrument as one part of the voice layer:

  {"name": "PRESTO",                       the song's name on the screen (ASCII caps)
   "include_optional": true,               the tracks marked optional: in or out (--optional overrides)
   "bpm": 160,                             optional: the song's tempo, in place of the file's (its tempo changes
                                           scaled with it)
   "loop": "bar",                          the loop's length: "bar" (the last note's end, up to a whole bar),
                                           or a number of bars
   "lanes": [
     {"name": "LEAD", "inst": "ZURNA", "voices": 1, "prio": 5, "gain_db": 0,
      "tracks": ["Piccolo"]},
     {"name": "PERC", "inst": "KIT", "voices": 4, "prio": 3,
      "tracks": [{"track": "Timpani", "pad": "C", "pitched": true}, {"track": "Bells", "pad": "G"}]},
     ...]}

  inst: an instrument by its Halk name (ZURNA .. BORU, KIT) or number (1..9, as the browser shows them).
  voices: the most the lane may sound at once; prio: who keeps its voices when the engine runs short (higher
  keeps). A kit lane's track names its pad (C .. G); pitched: the MIDI note moves the pad's pitch (the note
  minus the pad's Orkestra note, app/ksong.h), else the note only triggers the pad. A track entry may say
  "optional": true. The pitches stay sounding pitches: the lanes ignore an instrument's keyboard transpose.

The events (app/ksong.h: KSONG_FORMAT 1), one stream in time order:
  varint delta ticks; byte src | flags << 4; then for a note: pitch, velocity, varint duration ticks;
  for src 15 (control): type 1 tempo (varint BPM x 100), type 2 meter (numerator, denominator).
  flags bit 0 is kept for a fine-pitch byte (the makam grid), not written yet.
"""
import json
import struct
import sys
from pathlib import Path

INSTRUMENTS = ["ZURNA", "KAVAL", "KLARNET", "BAGLAMA", "KANUN", "KEMENCHE", "MEY", "BORU", "KIT"]
KIT = 8
PADS = ["C", "C#", "D", "D#", "E", "F", "F#", "G"]
FORMAT = 1
CONTROL = 15
MAX_LANES = 5                            # the voice layer's parts 1..5 (kvoice.h KV_PARTS)
MAX_SRC = 15


class SongError(Exception):
    pass


# ------------------------------------------------------------------------------------------- MIDI --- #
def vlq(d, p):
    v = 0
    while True:
        b = d[p]
        p += 1
        v = (v << 7) | (b & 0x7F)
        if b < 0x80:
            return v, p


def read_midi(path):
    """-> ppq, tracks [(name, [(tick, pitch, dur, vel)])], tempos [(tick, bpm)], meters [(tick, num, den)]"""
    d = Path(path).read_bytes()
    if d[:4] != b"MThd":
        raise SongError(f"{path}: not a MIDI file")
    fmt, ntr, ppq = struct.unpack(">HHH", d[8:14])
    if ppq & 0x8000:
        raise SongError(f"{path}: SMPTE time division is not supported")
    p = 8 + struct.unpack(">I", d[4:8])[0]
    tracks, tempos, meters = [], [], []
    for _ in range(ntr):
        if d[p:p + 4] != b"MTrk":
            raise SongError(f"{path}: a broken track chunk")
        end = p + 8 + struct.unpack(">I", d[p + 4:p + 8])[0]
        q, p = p + 8, end
        tick, rs, name, notes, held = 0, 0, "", [], {}
        while q < end:
            dt, q = vlq(d, q)
            tick += dt
            st = d[q]
            if st == 0xFF:
                ty = d[q + 1]
                ln, q = vlq(d, q + 2)
                data = d[q:q + ln]
                q += ln
                if ty == 0x03 and not name:
                    name = data.decode("latin-1").strip()
                elif ty == 0x51:
                    tempos.append((tick, 60e6 / int.from_bytes(data, "big")))
                elif ty == 0x58:
                    meters.append((tick, data[0], 1 << data[1]))
                continue
            if st in (0xF0, 0xF7):
                ln, q = vlq(d, q + 1)
                q += ln
                continue
            if st & 0x80:
                rs = st
                q += 1
            st = rs
            hi = st & 0xF0
            nb = 1 if hi in (0xC0, 0xD0) else 2
            a, b = d[q], (d[q + 1] if nb == 2 else 0)
            q += nb
            key = (st & 15, a)
            if hi == 0x90 and b:
                held.setdefault(key, []).append((tick, b))
            elif hi in (0x80, 0x90) and held.get(key):
                t0, v = held[key].pop(0)
                notes.append((t0, a, max(1, tick - t0), v))
        tracks.append((name, sorted(notes)))
    return ppq, tracks, sorted(tempos), sorted(meters)


# ---------------------------------------------------------------------------------------- mapping --- #
def inst_index(v):
    if isinstance(v, int):
        if not 1 <= v <= 9:
            raise SongError(f"instrument number {v}: 1..9")
        return v - 1
    s = str(v).upper().split("/")[0].strip()
    if s not in INSTRUMENTS:
        raise SongError(f"instrument {v!r}: one of {', '.join(INSTRUMENTS)}")
    return INSTRUMENTS.index(s)


def ascii_caps(s, n):
    s = str(s).upper()
    if not all(32 <= ord(c) < 127 for c in s):
        raise SongError(f"{s!r}: ASCII only")
    return s[:n]


def peak(notes):
    pts = sorted([(t, 1) for t, _, _, _ in notes] + [(t + d, -1) for t, _, d, _ in notes], key=lambda x: (x[0], x[1]))
    c = m = 0
    for _, s in pts:
        c += s
        m = max(m, c)
    return m


def convert(mid, mapping, optional=None):
    ppq, tracks, tempos, meters = read_midi(mid)
    m = json.loads(Path(mapping).read_text())
    opt = m.get("include_optional", False) if optional is None else optional
    by_name = {}
    for name, notes in tracks:
        if name:
            by_name.setdefault(name, []).extend(notes)
    lanes, srcs, events, report = [], [], [], []
    if not 1 <= len(m["lanes"]) <= MAX_LANES:
        raise SongError(f"{mapping}: 1..{MAX_LANES} lanes")
    for li, L in enumerate(m["lanes"]):
        inst = inst_index(L["inst"])
        lane_notes, used, dropped = [], [], []
        for t in L["tracks"]:
            t = {"track": t} if isinstance(t, str) else dict(t)
            if t["track"] not in by_name:
                raise SongError(f"{mapping}: no track {t['track']!r} in {mid} (it has: {', '.join(by_name)})")
            if t.get("optional") and not opt:
                dropped.append(t["track"])
                continue
            pad = 0xFF
            if inst == KIT:
                if t.get("pad") not in PADS:
                    raise SongError(f"{mapping}: kit track {t['track']!r} needs a pad, one of {' '.join(PADS)}")
                pad = PADS.index(t["pad"])
            elif "pad" in t:
                raise SongError(f"{mapping}: {t['track']!r}: a pad on a melodic lane")
            si = len(srcs)
            if si >= MAX_SRC:
                raise SongError(f"{mapping}: more than {MAX_SRC} tracks")
            srcs.append((li, pad, 1 if t.get("pitched") else 0))
            for tick, pitch, dur, vel in by_name[t["track"]]:
                events.append((tick, si, pitch, vel, dur))
                lane_notes.append((tick, pitch, dur, vel))
            used.append(t["track"])
        voices = int(L.get("voices", 1))
        lanes.append(dict(name=ascii_caps(L["name"], 9), inst=inst, voices=voices, prio=int(L.get("prio", 1)),
                          gain=int(round(4096 * 10 ** (float(L.get("gain_db", 0)) / 20)))))
        report.append((lanes[-1], len(lane_notes), peak(lane_notes), used, dropped))
    if not events:
        raise SongError(f"{mapping}: no notes")
    num, den = (meters[0][1], meters[0][2]) if meters else (4, 4)
    bpm = tempos[0][1] if tempos else 120.0
    if "bpm" in m:                       # the map's tempo: the file's changes keep their proportion to it
        scale = float(m["bpm"]) / bpm
        tempos = [(t, b * scale) for t, b in tempos]
        bpm = float(m["bpm"])
    bar = ppq * 4 * num // den
    last = max(t + d for t, _, _, _, d in events)
    loop = m.get("loop", "bar")
    length = (last + bar - 1) // bar * bar if loop == "bar" else int(loop) * bar
    if length < last:
        raise SongError(f"{mapping}: loop of {loop} bars ends before the last note")
    ctl = [(t, CONTROL, 1, round(b * 100), 0) for t, b in tempos[1:]] + \
          [(t, CONTROL, 2, n, dd) for t, n, dd in meters[1:]]
    stream = sorted(events + ctl, key=lambda e: (e[0], e[1] != CONTROL, e[1], e[2]))
    out, prev = bytearray(), 0

    def varint(v):
        b = [v & 0x7F]
        v >>= 7
        while v:
            b.append(0x80 | (v & 0x7F))
            v >>= 7
        out.extend(reversed(b))

    for tick, src, a, b, dur in stream:
        varint(tick - prev)
        prev = tick
        out.append(src)
        if src == CONTROL:
            out.append(a)
            if a == 1:
                varint(b)
            else:
                out.extend((b, dur))
        else:
            out.extend((a & 0x7F, max(1, min(127, b))))
            varint(dur)
    song = dict(name=ascii_caps(m.get("name", Path(mid).stem), 15), ppq=ppq, bpm100=round(bpm * 100), num=num,
                den=den, length=length, lanes=lanes, srcs=srcs, ev=bytes(out), nnotes=len(events))
    return song, report


# ---------------------------------------------------------------------------------------- output --- #
def c_header(songs, sources):
    L = ["/* generated by tools/midi2song.py from " + ", ".join(sources) + ": do not edit */",
         "#pragma once", "#include \"ksong.h\"", f"#if KSONG_FORMAT != {FORMAT}",
         "#error songs.h was made for another song format: run tools/midi2song.py again", "#endif"]
    for i, s in enumerate(songs):
        L.append(f"static const ksong_lane_t KSONG{i}_LANE[{len(s['lanes'])}] = {{")
        for ln in s["lanes"]:
            L.append(f"    {{\"{ln['name']}\", {ln['inst']}, {ln['voices']}, {ln['prio']}, 0, {ln['gain']}}},")
        L.append("};")
        L.append(f"static const ksong_src_t KSONG{i}_SRC[{len(s['srcs'])}] = {{")
        L.append("    " + ", ".join(f"{{{a}, {b}, {c}, 0}}" for a, b, c in s["srcs"]) + ",")
        L.append("};")
        L.append(f"static const uint8_t KSONG{i}_EV[{len(s['ev'])}] = {{")
        for k in range(0, len(s["ev"]), 24):
            L.append("    " + ", ".join(str(b) for b in s["ev"][k:k + 24]) + ",")
        L.append("};")
    L.append(f"#define KSONG_N {len(songs)}")
    L.append("static const ksong_t KSONGS[KSONG_N] = {")
    for i, s in enumerate(songs):
        L.append(f"    {{\"{s['name']}\", {s['ppq']}, {s['bpm100']}, {s['num']}, {s['den']}, {s['length']}, "
                 f"{s['nnotes']}, {len(s['lanes'])}, {len(s['srcs'])}, KSONG{i}_LANE, KSONG{i}_SRC, KSONG{i}_EV, "
                 f"{len(s['ev'])}}},")
    L.append("};")
    return "\n".join(L) + "\n"


def main(argv):
    out, optional, files, maps = "app/gen/songs.h", None, [], False
    i = 0
    while i < len(argv):
        a = argv[i]
        if a == "--maps":
            maps = True
        elif a == "-o":
            out = argv[i + 1]
            i += 2
            continue
        elif a in ("--optional", "--no-optional"):
            optional = a == "--optional"
        elif a.startswith("-"):
            print(__doc__)
            return 2
        else:
            files.append(a)
        i += 1
    if maps:                             # the build's way: every map in, each naming its MIDI file
        pairs = []
        for mp in sorted(files):
            try:
                mid = json.loads(Path(mp).read_text())["midi"]
            except (KeyError, OSError, json.JSONDecodeError) as e:
                print(f"midi2song: {mp}: needs a \"midi\" entry ({e})", file=sys.stderr)
                return 1
            pairs += [str(Path(mp).parent / mid), mp]
        if not pairs:
            if Path(out).exists():
                Path(out).unlink()
            print("songs: none (the demo says NO SONG)")
            return 0
        files = pairs
    if not files or len(files) % 2:
        print(__doc__)
        return 2
    songs = []
    try:
        for mid, mp in zip(files[0::2], files[1::2]):
            song, report = convert(mid, mp, optional)
            songs.append(song)
            beats = song["length"] / song["ppq"]
            print(f"{song['name']}: {song['nnotes']} notes, {song['bpm100'] / 100:g} BPM {song['num']}/{song['den']}, "
                  f"loop {song['length'] // (song['ppq'] * 4 * song['num'] // song['den'])} bars "
                  f"({beats * 6000 / song['bpm100']:.2f} s), events {len(song['ev'])} B")
            for ln, n, pk, used, dropped in report:
                warn = "  (MORE THAN ITS VOICES: notes will steal)" if pk > ln["voices"] and ln["inst"] != KIT else ""
                print(f"  {ln['name']:8s} {INSTRUMENTS[ln['inst']]:9s} {n:4d} notes, peak {pk} held, "
                      f"{ln['voices']} voices, prio {ln['prio']}: {', '.join(used)}"
                      + (f"  [left out: {', '.join(dropped)}]" if dropped else "") + warn)
    except (SongError, KeyError, ValueError, json.JSONDecodeError) as e:
        print(f"midi2song: {e}", file=sys.stderr)
        return 1
    text = c_header(songs, [Path(f).name for f in files])
    Path(out).parent.mkdir(parents=True, exist_ok=True)
    Path(out).write_text(text)
    total = sum(len(s["ev"]) + 12 * len(s["lanes"]) + 4 * len(s["srcs"]) + 36 for s in songs)
    print(f"songs: {out} ({len(songs)} song{'s' * (len(songs) != 1)}, about {total} B of flash)")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
