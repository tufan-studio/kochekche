#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Kochekche: a reverb's decay time from a recording (tests/reverb.txt's reverb_salon.wav, reverb_acik.wav).

The level in 20 ms windows (dB); from where it has fallen 6 dB below its peak (the note let go), the line fitted
through the next 30 dB, kept 10 dB above the recording's floor; RT60 = 60 dB over that slope.
Usage: tools/rt60.py FILE.wav ...
"""
import sys
import wave
import numpy as np


def rt60(path, span_db=30.0):
    with wave.open(path) as w:
        n, ch, fs, sw = w.getnframes(), w.getnchannels(), w.getframerate(), w.getsampwidth()
        raw = w.readframes(n)
    x = np.frombuffer(raw, dtype={2: np.int16, 4: np.int32}[sw]).astype(np.float64).reshape(-1, ch).mean(axis=1)
    hop = int(0.02 * fs)
    lv = np.array([10 * np.log10((x[i:i + hop] ** 2).mean() + 1e-30) for i in range(0, len(x) - hop, hop)])
    t = np.arange(len(lv)) * 0.02
    pk = int(np.argmax(lv))
    floor = np.percentile(lv[-10:], 50)
    after = np.where(lv[pk:] < lv[pk] - 6.0)[0]
    if not len(after):
        return None
    s = pk + int(after[0])
    top = lv[s]
    m = np.zeros(len(lv), bool)
    m[s:] = True
    m &= (lv <= top) & (lv >= max(top - span_db, floor + 10.0))
    if m.sum() < 5:
        return None
    slope = np.polyfit(t[m], lv[m], 1)[0]
    return -60.0 / slope, float(top - lv[m].min())


if __name__ == "__main__":
    for f in sys.argv[1:]:
        r = rt60(f)
        print(f, "no decay found" if r is None else f"RT60 {r[0]:.2f} s (fitted over {r[1]:.0f} dB)")
