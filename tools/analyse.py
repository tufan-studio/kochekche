#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Kochekche: measure the instruments' sound (the WAVs tests/sounds.txt makes in the host simulator).

  tools/analyse.py sounds [--png DIR]

Per melodic instrument and end (Halk / Orkestra), on the first note (C4, or the chord on the poly ones):
peak level, the harmonics' levels against the fundamental, odd/even balance, the noise between the harmonics, the
spectral centroid (brightness), the attack (to 90 % of the steady level) and, for the sweep, the largest
block-to-block jump in level and brightness (zipper noise or a click would show there). The kit: per pad, its peak,
its main frequency and how long it rings. --png writes spectrograms to look at."""
import sys
import wave
from pathlib import Path
import numpy as np

SR = 44100
NAMES = ["ZURNA / OBUA+PIKOLO", "KAVAL / FLUT", "KLARNET / KLARINET", "BAGLAMA / PIZZ", "KANUN / ARP+CHELESTA",
         "KEMENCHE / KEMAN", "MEY / FAGOT", "BORU / TROMPET"]
POLY = {3, 4}
F0 = {6: 261.6256 / 2}                   # the Mey / Fagot sound an octave down
PADS = ["C", "C#", "D", "D#", "E", "F", "F#", "G"]


def load(p):
    with wave.open(str(p)) as w:
        n, ch, sw = w.getnframes(), w.getnchannels(), w.getsampwidth()
        raw = w.readframes(n)
    x = np.frombuffer(raw, dtype=np.int16 if sw == 2 else np.int32).astype(np.float64)
    x = x.reshape(-1, ch)[:, 0]
    return x / (32768.0 if sw == 2 else 2147483648.0)


def db(v):
    return 20 * np.log10(max(v, 1e-9))


def spectrum(x):
    w = np.hanning(len(x))
    s = np.abs(np.fft.rfft(x * w)) / (np.sum(w) / 2)
    f = np.fft.rfftfreq(len(x), 1 / SR)
    return f, s


def harmonics(x, f0, n=10):
    f, s = spectrum(x)
    hs, mask = [], np.zeros_like(s, dtype=bool)
    for k in range(1, n + 1):
        band = (f > f0 * k * 0.97) & (f < f0 * k * 1.03)
        hs.append(s[band].max() if band.any() else 0.0)
        mask |= band
    tot = np.sum(s ** 2)
    noise = np.sum(s[~mask & (f > f0 * 0.5) & (f < 12000)] ** 2) / max(tot, 1e-18)
    cen = np.sum(f * s ** 2) / max(tot, 1e-18)
    return np.array(hs), noise, cen


def rms_env(x, blk=441):
    n = len(x) // blk
    return np.sqrt(np.mean(x[:n * blk].reshape(n, blk) ** 2, axis=1))


def centroid_env(x, blk=2048, hop=512):
    out = []
    for i in range(0, len(x) - blk, hop):
        f, s = spectrum(x[i:i + blk])
        out.append(np.sum(f * s ** 2) / max(np.sum(s ** 2), 1e-18))
    return np.array(out)


def melodic(d, i):
    print(f"\n{i + 1} {NAMES[i]}")
    f0 = F0.get(i, 261.6256)
    for end in "ho":
        x = load(d / f"inst{i}_{end}.wav")
        pk = db(np.max(np.abs(x)))
        seg = x[int(0.5 * SR):int(1.2 * SR)] if i in POLY else x[int(0.4 * SR):int(0.85 * SR)]
        hs, noise, cen = harmonics(seg, f0)
        rel = [db(h / max(hs[0], 1e-9)) for h in hs]
        env = rms_env(x)
        on = int(0.2 * 100)
        steady = np.median(env[on + 25:on + 60]) if i not in POLY else env[on:on + 30].max()
        att = next((k for k in range(on, len(env)) if env[k] >= 0.9 * steady), on) - on
        odd = np.sum(hs[0::2] ** 2) / max(np.sum(hs[1::2] ** 2), 1e-12)
        line = (f"  {'HALK' if end == 'h' else 'ORK '} peak {pk:6.1f} dB  centroid {cen:6.0f} Hz  noise {100 * noise:5.1f}%"
                f"  odd/even {db(odd) / 2:+5.1f} dB  attack {att * 10:4d} ms")
        if i in POLY:
            t1, t2 = env[on + 10], env[on + 120]
            line += f"  decay 0.1->1.2 s {db(t2 / max(t1, 1e-9)):+.1f} dB"
        print(line)
        if i not in POLY:
            print("        harmonics (dB vs H1): " + " ".join(f"{v:+.0f}" for v in rel[1:8]))
    x = load(d / f"inst{i}_sweep.wav")
    seg = x[int(0.25 * SR):int(2.6 * SR)]
    hop, win = 64, 400                    # 9 ms windows (two cycles of C4) every 1.5 ms: a level step, not the wave
    env = np.array([np.sqrt(np.mean(seg[k:k + win] ** 2)) for k in range(0, len(seg) - win, hop)])
    jump = np.max(np.abs(env[3:] / np.maximum(env[:-3], 1e-9) - 1)) if len(env) > 3 else 0
    jump = 20 * np.log10(1 + jump)
    cen = centroid_env(seg)
    hp = np.diff(seg)
    click = np.max(np.abs(hp)) / max(np.sqrt(np.mean(hp ** 2)), 1e-12)
    print(f"  sweep: level {db(env[5]):.1f} -> {db(env[-5]):.1f} dB, largest step in 4.5 ms {jump:.2f} dB, "
          f"centroid {cen[2]:.0f} -> {cen[-3]:.0f} Hz, peak/rms of the slope {click:.1f}")


def kit(d):
    print("\nKIT")
    for end in "ho":
        print(f"  {'HALK' if end == 'h' else 'ORKESTRA'}")
        for j in range(8):
            seg = load(d / f"kit_{end}{j}.wav")
            pk = np.max(np.abs(seg))
            env = rms_env(seg, 220)
            top = env.max()
            ring = next((k for k in range(int(np.argmax(env)), len(env)) if env[k] < top * 10 ** (-30 / 20)), len(env))
            f, s = spectrum(seg[:8192])
            main = f[np.argmax(s[1:]) + 1]
            cen = np.sum(f * s ** 2) / max(np.sum(s ** 2), 1e-18)
            print(f"    {PADS[j]:2s} peak {db(pk):6.1f} dB  main {main:6.0f} Hz  centroid {cen:6.0f} Hz  "
                  f"rings {ring * 5:4d} ms (to -30 dB){'+' if ring == len(env) else ''}")


def pngs(d, out):
    from PIL import Image
    out.mkdir(parents=True, exist_ok=True)
    for p in sorted(d.glob("*.wav")):
        x = load(p)
        blk, hop = 2048, 256
        cols = []
        for i in range(0, len(x) - blk, hop):
            f, s = spectrum(x[i:i + blk])
            cols.append(20 * np.log10(s[:600] + 1e-9))        # up to ~12.9 kHz
        a = np.array(cols).T[::-1]
        a = np.clip((a + 100) / 100, 0, 1)
        Image.fromarray((a * 255).astype(np.uint8)).resize((min(1200, a.shape[1]), 300)).save(out / (p.stem + ".png"))


def main():
    d = Path(sys.argv[1])
    for i in range(8):
        melodic(d, i)
    kit(d)
    if "--png" in sys.argv:
        pngs(d, Path(sys.argv[sys.argv.index("--png") + 1]))


if __name__ == "__main__":
    main()
