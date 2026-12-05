# SPDX-License-Identifier: GPL-3.0-only
"""Kochekche lab: render patches from tools/instruments.py with fmlab and measure them (sound design only)."""
import subprocess, sys, tempfile, os
from pathlib import Path
import numpy as np
HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
import instruments as I
from analyse import load, spectrum, harmonics, rms_env, db

def render(p, note=60, vel=100, hold=800, tail=600):
    d = tempfile.mkdtemp()
    pt, wv = os.path.join(d, "p.txt"), os.path.join(d, "o.wav")
    Path(pt).write_text(" ".join(str(b) for b in I.patch_bytes(p)))
    subprocess.run([str(HERE / "fmlab"), pt, wv, str(note), str(vel), str(hold), str(tail)], check=True)
    return load(wv)

def noise_frac(x, f0, lo=500, hi=12000):
    f, s = spectrum(x)
    m = np.zeros_like(s, bool)
    for k in range(1, int(hi / f0) + 2):
        m |= (f > f0 * k * 0.98) & (f < f0 * k * 1.02)
    band = (f > lo) & (f < hi)
    return np.sum(s[band & ~m] ** 2) / max(np.sum(s[band] ** 2), 1e-18), np.sum(s[band] ** 2) / max(np.sum(s ** 2), 1e-18)

def flatness(x, lo=1000, hi=8000):
    f, s = spectrum(x)
    b = s[(f > lo) & (f < hi)] ** 2 + 1e-18
    return np.exp(np.mean(np.log(b))) / np.mean(b)
