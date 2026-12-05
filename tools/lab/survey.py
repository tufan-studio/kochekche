import sys; sys.path.insert(0,'.')
from lab import *
import importlib
def survey(names=None):
    importlib.reload(I)
    pairs = [(m["halk"], m["h"]) for m in I.MELODIC] + [(m["ork"], m["o"]) for m in I.MELODIC]
    order = []
    for m in I.MELODIC: order += [(m["halk"], m["h"], m["transpose"]), (m["ork"], m["o"], m["transpose"])]
    for name, p, tr in order:
        if names and name not in names: continue
        note = 60 + tr
        f0 = 440 * 2 ** ((note - 69) / 12)
        x = render(p, note)
        seg = x[int(0.3*44100):int(0.75*44100)]
        hs, noise, cen = harmonics(seg, f0, 12)
        nf, _ = noise_frac(seg, f0, 200, 12000)
        rel = [db(h / max(hs[0], 1e-9)) for h in hs]
        odd = np.sum(hs[0::2]**2) / max(np.sum(hs[1::2]**2), 1e-12)
        print(f"{name:14s} rms {db(np.sqrt(np.mean(seg**2))):5.1f}  cen {cen:5.0f} ({cen/f0:4.1f}xf0)  inh {100*nf:4.1f}%  odd/ev {db(odd)/2:+5.1f}  H2..H10 " + " ".join(f"{v:+3.0f}" for v in rel[1:10]))
if __name__ == "__main__":
    survey(sys.argv[1:] or None)
