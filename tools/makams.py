#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Kochekche: THE makam table (Phase 3). The tuning layer (app/tuning.c) reads what this writes.

Run `tools/makams.py app/gen/makams.h` (build.sh does). With no argument it prints the tables for checking.

The grid: 53 equal commas to the octave (the Holdrian comma, 1200/53 = 22.64 cents). Every pitch is a perde
position in commas from Rast (G; the firmware sounds Rast at G3). The perdes and the scales are Arel-Ezgi-Uzdilek
(AEU) theory, checked against the TDV Islam Ansiklopedisi entries "Saba" and "Segah" and the AEU pitch table:
  Rast 0, Nim Zirgule 4, Zirgule 5, Dik Zirgule 8, Dugah 9, Kurdi 13, Dik Kurdi 14, Segah 17, Buselik 18,
  Dik Buselik 19, Chargah 22, Nim Hicaz 26, Hicaz 27, Dik Hicaz 30, Neva 31, Nim Hisar 35, Hisar 36,
  Dik Hisar 39, Huseyni 40, Acem 44, Dik Acem 45, Evich 48, Mahur 49, Dik Mahur 50, Gerdaniye 53.

A makam is a table of degrees -7 .. +14 from its karar (degree 0), white keys from C = the karar. Each degree
may have an alternate a black key plays: the black key right above that degree's white key (C#: after degree 0,
D#: 1, F#: 3, G#: 4, A#: 5). An alternate marked FLAG is the rule's (the degree below + a bakiye, 4 commas) or
one not settled by the references: to check by ear.
"""
import sys
from pathlib import Path

LO, HI = -7, 14                              # the table's degrees
N = HI - LO + 1
NONE = -32768
SLOTS = (0, 1, 3, 4, 5)                      # degrees (mod 7) with a black key above them

# (position, name): every perde over three octaves, ASCII (Turkish letters: c -> ch, s -> sh, the rest plain)
PERDES = [
    (-31, "KABA CHARGAH"), (-27, "KABA NIM HICAZ"), (-26, "KABA HICAZ"), (-23, "KABA DIK HICAZ"),
    (-22, "YEGAH"), (-18, "PEST NIM HISAR"), (-17, "PEST HISAR"), (-14, "PEST DIK HISAR"),
    (-13, "HUSEYNI ASIRAN"), (-9, "ACEM ASIRAN"), (-8, "DIK ACEM ASIRAN"), (-5, "IRAK"),
    (-4, "GEVESHT"), (-3, "DIK GEVESHT"),
    (0, "RAST"), (4, "NIM ZIRGULE"), (5, "ZIRGULE"), (8, "DIK ZIRGULE"), (9, "DUGAH"), (13, "KURDI"),
    (14, "DIK KURDI"), (17, "SEGAH"), (18, "BUSELIK"), (19, "DIK BUSELIK"), (22, "CHARGAH"), (26, "NIM HICAZ"),
    (27, "HICAZ"), (30, "DIK HICAZ"), (31, "NEVA"), (35, "NIM HISAR"), (36, "HISAR"), (39, "DIK HISAR"),
    (40, "HUSEYNI"), (44, "ACEM"), (45, "DIK ACEM"), (48, "EVICH"), (49, "MAHUR"), (50, "DIK MAHUR"),
    (53, "GERDANIYE"), (57, "NIM SHEHNAZ"), (58, "SHEHNAZ"), (61, "DIK SHEHNAZ"), (62, "MUHAYYER"),
    (66, "SUNBULE"), (67, "DIK SUNBULE"), (70, "TIZ SEGAH"), (71, "TIZ BUSELIK"), (72, "TIZ DIK BUSELIK"),
    (75, "TIZ CHARGAH"), (79, "TIZ NIM HICAZ"), (80, "TIZ HICAZ"), (83, "TIZ DIK HICAZ"), (84, "TIZ NEVA"),
    (88, "TIZ NIM HISAR"), (89, "TIZ HISAR"), (92, "TIZ DIK HISAR"), (93, "TIZ HUSEYNI"), (97, "TIZ ACEM"),
    (101, "TIZ EVICH"), (102, "TIZ MAHUR"), (106, "TIZ GERDANIYE"),
]
NAME = dict(PERDES)
AEU24 = [p for p, _ in PERDES if 0 <= p < 53]

FLAG = "flag"


def makam(name, steps_from, octave, black, periodic=True, override=None, lo_note=None, western=False):
    """octave: degrees 0..6 as positions; black: {degree 0..6: (position in that octave, why or FLAG)};
    override: {degree: position} where the makam is not one octave repeated; lo_note: the karar's own position
    when it differs from the repeated class (Saba: Dugah, the class Zirgule/Shehnaz)"""
    w, b, fl = [], [], []
    for d in range(LO, HI + 1):
        q, r = divmod(d, 7)
        w.append(octave[r] + 53 * q)
        if r in black:
            pos, why = black[r]
            b.append(pos + 53 * q)
            fl.append(1 if why == FLAG else 0)
        else:
            b.append(NONE)
            fl.append(0)
    for d, pos in (override or {}).items():
        w[d - LO] = pos
    return dict(name=name, karar=w[-LO], w=w, b=b, flag=fl, periodic=periodic, black=black, western=western)


# the makams. Steps (commas) from the karar, for checking: as the Phase 3 brief gives them, all confirmed.
MAKAMS = [
    # WESTERN: no makam. Every key plays its own note in 12-TET (C4 is C4), whatever the tuning mode; the tuning
    # layer computes it itself (tuning.c). Its table is only the nearest commas, for completeness.
    makam("WESTERN", "-", [0, 9, 18, 22, 31, 40, 49], {0: (4, ""), 1: (13, ""), 3: (27, ""), 4: (35, ""), 5: (44, "")},
          western=True),
    makam("RAST", "Rast", [0, 9, 17, 22, 31, 40, 48],
          {0: (4, FLAG), 1: (13, "Kurdi: Nihavend colour"), 3: (27, "Hicaz: Nikriz"), 4: (35, FLAG),
           5: (44, "Acem: the descending 7th")}),
    makam("USSAK", "Dugah", [9, 17, 22, 31, 40, 44, 53],
          {0: (13, FLAG), 1: (21, FLAG), 3: (36, "Hisar: Hicaz on Neva"), 4: (44, FLAG),
           5: (48, "Evich: ascending")}),
    makam("HUSEYNI", "Dugah", [9, 17, 22, 31, 40, 48, 53],
          {0: (13, FLAG), 1: (21, FLAG), 3: (36, "Hisar: Hicaz on Neva"), 4: (44, "Acem: descending"),
           5: (52, FLAG)}),
    makam("HICAZ", "Dugah", [9, 14, 26, 31, 40, 48, 53],
          {0: (13, FLAG), 1: (27, "Hicaz: the higher C#"), 3: (35, FLAG), 4: (44, "Acem: descending"),
           5: (52, FLAG)}),
    makam("KURDI", "Dugah", [9, 13, 22, 31, 40, 44, 53],
          {0: (13, FLAG), 1: (17, "Segah: Ussak colour"), 3: (35, FLAG), 4: (44, FLAG), 5: (48, FLAG)}),
    makam("NIHAVEND", "Rast", [0, 9, 13, 22, 31, 35, 44],
          {0: (4, FLAG), 1: (18, FLAG), 3: (26, FLAG), 4: (36, "Hisar: the raised 6th"),
           5: (48, "Evich: the leading tone")}),
    makam("KARCIGAR", "Dugah", [9, 17, 22, 31, 36, 48, 53],
          {0: (13, FLAG), 1: (21, FLAG), 3: (35, FLAG), 4: (40, "Huseyni: back to Ussak"), 5: (44, "Acem")}),
    # Saba (TDV): the Saba tetrachord 8 5 5 on Dugah + a zirgule'd Hicaz line on Chargah (5 12 5 9 5 12 5 ...):
    # Dugah, Segah, Chargah, Hicaz, Dik Hisar, Acem, Gerdaniye, Shehnaz, tiz Segah, tiz Chargah. No octave of
    # Dugah: above it the class is Shehnaz (58), below Rast (0) is the leading tone. The repeated class of the
    # karar is Zirgule (5): only degree 0 itself is Dugah. (Below Rast: the Chargah line continued: FLAG.)
    makam("SABA", "Dugah", [5, 17, 22, 27, 39, 44, 53],
          {0: (8, FLAG), 1: (21, FLAG), 3: (30, "Dik Hicaz: Hicaz as played (TDV: 2-2.5 commas sharper)"),
           4: (43, FLAG), 5: (48, FLAG)},
          periodic=False, override={0: 9}),
    # Segah (TDV): the Segah pentachord 5 9 8 9 on Segah + Hicaz 5 13 4 on Evich (Gerdaniye, Sunbule, tiz
    # Segah); below: Kurdi (the leading tone), Rast, Irak (the Hicaz on Irak) and Huseyni Asiran (Rast on Yegah).
    makam("SEGAH", "Segah", [17, 22, 31, 39, 48, 53, 66],
          {0: (21, FLAG), 1: (26, FLAG), 3: (44, "Acem: descending (TDV)"), 4: (52, FLAG),
           5: (62, "Muhayyer: for Sunbule (TDV)")},
          periodic=False, override={-4: -13}),
]
# Saba's black key above degree 0: Kurdi (13) in the karar's octave, Dik Shehnaz (61, TDV) above it
_saba = MAKAMS[8]
_saba["b"][0 - LO] = 13
_saba["b"][7 - LO] = 61
_saba["flag"][7 - LO] = 0

# Phase 5 (the harmony): each makam's guchlu (the dominant, its second resting note) as a degree from the karar, and
# its colour degrees (melody notes the harmony passes over: the koma-flat Segah and Evich). Guchlus: TDV Islam
# Ansiklopedisi and the usual theory books (Rast, Ussak, Hicaz, Kurdi, Karcigar, Nihavend, Segah: Neva; Huseyni:
# Huseyni; Saba: Chargah). WESTERN: G, the 5th.
GUCHLU = {"WESTERN": 4, "RAST": 4, "USSAK": 3, "HUSEYNI": 4, "HICAZ": 3, "KURDI": 3, "NIHAVEND": 4, "KARCIGAR": 3,
          "SABA": 2, "SEGAH": 2}
GUCHLU_PERDE = {"RAST": "NEVA", "USSAK": "NEVA", "HUSEYNI": "HUSEYNI", "HICAZ": "NEVA", "KURDI": "NEVA",
                "NIHAVEND": "NEVA", "KARCIGAR": "NEVA", "SABA": "CHARGAH", "SEGAH": "NEVA"}
COLOUR = {"RAST": [2, 6], "USSAK": [1], "HUSEYNI": [1, 5], "KARCIGAR": [1], "SABA": [1]}

EXPECT_STEPS = {                              # the brief's, checked against the tables
    "RAST": [9, 8, 5, 9, 9, 8, 5], "USSAK": [8, 5, 9, 9, 4, 9, 9], "HUSEYNI": [8, 5, 9, 9, 8, 5, 9],
    "HICAZ": [5, 12, 5, 9, 8, 5, 9], "KURDI": [4, 9, 9, 9, 4, 9, 9], "NIHAVEND": [9, 4, 9, 9, 4, 9, 9],
    "KARCIGAR": [8, 5, 9, 5, 12, 5, 9],
    "SABA": [8, 5, 5, 12, 5, 9, 5], "SEGAH": [5, 9, 8, 9, 5, 13, 4],
}


def steps(m, a=0, b=7):
    return [m["w"][d + 1 - LO] - m["w"][d - LO] for d in range(a, b)]


def perde_name(pos):
    best = min(PERDES, key=lambda p: (abs(p[0] - pos), -p[0]))
    off = pos - best[0]
    return best[1] + (f" {off:+d}" if off else "")


def check():
    for m in MAKAMS:
        assert len(m["name"]) <= 9 and m["name"].isascii(), m["name"]
        if m["western"]:
            continue
        assert steps(m) == EXPECT_STEPS[m["name"]], (m["name"], steps(m))
        g = m["w"][GUCHLU[m["name"]] - LO]
        assert perde_name(g) == GUCHLU_PERDE[m["name"]], (m["name"], perde_name(g))
        for d in range(LO, HI):              # rising whites
            assert m["w"][d + 1 - LO] > m["w"][d - LO], (m["name"], d)
        for d in range(LO, HI + 1):
            r = d % 7
            if r in SLOTS:
                assert m["b"][d - LO] != NONE
    for p, n in PERDES:
        assert n.isascii() and len(n) <= 15, n


def c_str(s):
    return '"' + s + '"'


def emit(path):
    out = ["/* generated by tools/makams.py: do not edit */", "#pragma once", "#include <stdint.h>", "",
           f"#define TN_NMAKAM {len(MAKAMS)}", f"#define TN_LO ({LO})", f"#define TN_N {N}",
           f"#define TN_NONE ({NONE})", f"#define TN_NPERDE {len(PERDES)}", "",
           "typedef struct {", "    char name[10];",
           "    int16_t karar;                       /* the karar's position (commas from Rast) */",
           "    uint8_t periodic;                    /* 1: degree + 7 is always + 53 commas */",
           "    uint8_t western;                     /* 1: no makam: keys are their own 12-TET notes */",
           "    int16_t w[TN_N], b[TN_N];            /* degrees TN_LO.. : white, the black above it */",
           "    uint32_t flag;                       /* bit d - TN_LO: that black is the rule's (check by ear) */",
           "    uint8_t guchlu;                      /* the dominant: a degree from the karar */",
           "    uint8_t colour;                      /* bit d (0..6): a colour degree (the harmony passes over it) */",
           "} tn_makam_t;", "",
           "typedef struct { int16_t pos; char name[16]; } tn_perde_t;", "",
           "static const tn_makam_t TN_MAKAMS[TN_NMAKAM] = {"]
    for m in MAKAMS:
        fl = sum(1 << i for i, f in enumerate(m["flag"]) if f)
        out.append(f"    {{{c_str(m['name'])}, {m['karar']}, {1 if m['periodic'] else 0}, {1 if m['western'] else 0},")
        out.append("     {" + ", ".join(str(x) for x in m["w"]) + "},")
        col = sum(1 << d for d in COLOUR.get(m["name"], []))
        out.append("     {" + ", ".join(str(x) for x in m["b"]) + f"}}, 0x{fl:08X}u, {GUCHLU[m['name']]}, 0x{col:02X}}},")
    out.append("};")
    out.append("")
    out.append("static const tn_perde_t TN_PERDES[TN_NPERDE] = {")
    for p, n in PERDES:
        out.append(f"    {{{p}, {c_str(n)}}},")
    out.append("};")
    out.append("")
    out.append("/* the 24 perdes of an octave (positions 0..52): the demo's MAKAM mode snaps a score's notes to them */")
    out.append("static const uint8_t TN_AEU24[24] = {" + ", ".join(str(p) for p in AEU24) + "};")
    Path(path).write_text("\n".join(out) + "\n")


def summary():
    keys = ["C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"]
    WH = [0, None, 1, None, 2, 3, None, 4, None, 5, None, 6]
    BL = [None, 0, None, 1, None, None, 3, None, 4, None, 5, None]
    for m in MAKAMS:
        if m["western"]:
            print("WESTERN   every key its own note, 12-TET")
            continue
        print(f"{m['name']:9s} karar {perde_name(m['karar']):10s} steps {' '.join(map(str, steps(m)))}"
              f"   below {' '.join(str(m['w'][d + 1 - LO] - m['w'][d - LO]) for d in range(-4, 0))}")
        row = []
        for s in range(12):
            if WH[s] is not None:
                pos = m["w"][WH[s] - LO]
                row.append(f"{keys[s]}={perde_name(pos)}")
            else:
                d = BL[s]
                pos = m["b"][d - LO]
                row.append(f"{keys[s]}={perde_name(pos)}{'*' if m['flag'][d - LO] else ''}")
        print("          " + ", ".join(row))


if __name__ == "__main__":
    check()
    if len(sys.argv) > 1:
        emit(sys.argv[1])
        print(f"makams   {len(MAKAMS)} makams checked, {sys.argv[1]}")
    else:
        summary()
