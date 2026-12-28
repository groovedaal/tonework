#!/usr/bin/env python3
"""Builds the factory sounds in Resources/Sounds.

Usage: build_sounds.py VCSL_DIR VSCO_DIR OUTPUT_DIR
Needs numpy, scipy, numba and soundfile, and git checkouts of two CC0 libraries:
  https://github.com/sgossner/VCSL  and  https://github.com/sgossner/VSCO-2-CE

Pack format (little endian): "TWPK", int32 count, then per sample:
  name[32], float root, int32 lo, hi, vlo, vhi, loopStart, loopEnd, byteSize, Ogg Vorbis data
"""
import io, re, struct, subprocess, sys
import numpy as np, soundfile as sf
from numba import njit
from scipy import signal
from pathlib import Path

VCSL, VSCO, OUT = map(Path, sys.argv[1:4])
SR = 44100
SEMI = dict(zip("C C# D D# E F F# G G# A A# B".split(), range(12)))


def fetch(repo, paths):
    missing = sorted({p for p in paths if not (repo / p).exists()})
    if missing:
        subprocess.run(["git", "-C", str(repo), "checkout", "-q", "HEAD", "--", *missing], check=True)


def listing(repo, folder):
    out = subprocess.run(["git", "-C", str(repo), "ls-tree", "-r", "-z", "--name-only", "HEAD", "--", folder],
                         check=True, capture_output=True).stdout.decode()
    return [p for p in out.split("\0") if p.lower().endswith(".wav")]


def load(path):
    x, sr = sf.read(path, always_2d=True, dtype="float64")
    x = x[:, :2]
    if sr != SR:
        g = np.gcd(sr, SR)
        x = signal.resample_poly(x, SR // g, sr // g, axis=0)
    x = signal.sosfiltfilt(signal.butter(2, 25, "hp", fs=SR, output="sos"), x, axis=0)
    e = np.abs(x).max(axis=1)
    start = int(np.argmax(e > e.max() * 0.02))
    x = x[max(0, start - 60):]
    x[:40] *= np.linspace(0, 1, 40)[:, None]
    return x


def pitch(x, near):
    """MIDI pitch closest in class to `near`; sorts out octave naming differences."""
    m = x[int(0.12 * SR):int(0.12 * SR) + 32768].mean(axis=1)
    m = m * np.hanning(len(m))
    spec = np.abs(np.fft.rfft(m, 1 << 18))
    hz = np.fft.rfftfreq(1 << 18, 1 / SR)
    best = None
    for octave in (-12, 0, 12, 24):
        for cents in np.arange(-60, 61, 2):
            f = 440 * 2 ** ((near + octave + cents / 100 - 69) / 12)
            if not 24 < f < 4500:
                continue
            idx = np.searchsorted(hz, f * np.arange(1, 9))
            idx = idx[idx < len(spec)]
            score = (np.log(spec[idx] + spec.max() * 1e-3) * (0.75 ** np.arange(len(idx)))).sum()
            odd = np.searchsorted(hz, f * np.arange(0.5, 4, 1))      # energy between harmonics means the octave is too high
            score -= 0.55 * np.log(spec[odd] + spec.max() * 1e-3).sum()
            if best is None or score > best[0]:
                best = (score, near + octave + cents / 100)
    return best[1]


def loop(x, begin, end, fade):
    """Loops [begin, end) seconds with a crossfade at the best-matching point."""
    ls, le, xf, w = int(begin * SR), int(end * SR), int(fade * SR), 6000
    le = min(le, len(x) - 4000)
    m = x.mean(axis=1)
    ref = m[ls:ls + w]
    best, at = -2, le
    for c in range(le - 3000, min(le + 3000, len(x) - w)):
        if (c - le) % 3:
            continue
        s = m[c:c + w]
        r = float(ref @ s / (np.sqrt((ref @ ref) * (s @ s)) + 1e-12))
        if r > best:
            best, at = r, c
    le = at
    y = x[:le + 600].copy()
    t = np.linspace(0, 1, xf)[:, None]
    a, b = np.cos(t * np.pi / 2), np.sin(t * np.pi / 2)
    n = np.sqrt(a * a + b * b + 2 * a * b * max(0.0, best))         # keeps the level steady for correlated material
    y[le - xf:le] = (x[le - xf:le] * a + x[ls - xf:ls] * b) / n
    y[le:le + 600] = x[ls:ls + 600]
    return y, ls, le


def finish(x, peak, secs=None, fade=0.6):
    if secs is not None:
        x = x[:int(secs * SR)].copy()
        n = min(len(x), int(fade * SR))
        x[-n:] *= (np.cos(np.linspace(0, np.pi, n)) * 0.5 + 0.5)[:, None]
    return x * peak / np.abs(x).max()


def mono_if_narrow(x):
    if x.shape[1] == 1:
        return x
    side = np.sqrt(((x[:, 0] - x[:, 1]) ** 2).mean()) / (np.sqrt((x ** 2).mean()) + 1e-12)
    return x.mean(axis=1, keepdims=True) if side < 0.03 else x


def pack(name, items, quality=0.45):
    """items: (label, audio, root, lo, hi, vlo, vhi, ls, le)"""
    out = [b"TWPK", struct.pack("<i", len(items))]
    for label, x, root, lo, hi, vlo, vhi, ls, le in items:
        f = io.BytesIO()
        x = mono_if_narrow(x)
        with sf.SoundFile(f, "w", SR, x.shape[1], format="OGG", subtype="VORBIS", compression_level=1 - quality) as s:
            for i in range(0, len(x), 65536):
                s.write(x[i:i + 65536].astype("float32"))
        d = f.getvalue()
        out.append(struct.pack("<32sfiiiiiii", label.encode()[:31], root, lo, hi, vlo, vhi, ls, le, len(d)) + d)
    data = b"".join(out)
    (OUT / f"{name}.twpk").write_bytes(data)
    print(f"{name:10s} {len(items):3d} samples {len(data) / 1e6:5.2f} MB")


def note_of(text):
    k = re.findall(r"(?:^|_)([A-G]#?)(-?\d)(?=_|\.|$)", text)[-1]
    return (int(k[1]) + 2) * 12 + SEMI[k[0]]


def multi(name, layers, every, make, lowest=0, highest=127):
    """layers: [(repo, folder, regex)], soft to loud. Keeps roughly one root per `every` semitones."""
    chosen = []
    for repo, folder, rx in layers:
        files = [(note_of(Path(p).name), p) for p in listing(repo, folder) if re.search(rx, Path(p).name)]
        chosen.append(dict(sorted(files, reverse=True)))
    notes, roots = sorted(set.intersection(*map(set, chosen))), []
    for n in notes:
        if (not roots or n - roots[-1] >= every):
            roots.append(n)
    for (repo, _, _), c in zip(layers, chosen):
        fetch(repo, [c[n] for n in roots])
    shift, raw = [], {}
    for n in roots:
        for k, (repo, _, _) in enumerate(layers):
            raw[n, k] = x = load(repo / chosen[k][n])
            raw[n, k, "p"] = pitch(x, n)
            shift.append(round((raw[n, k, "p"] - n) / 12))
    octave = int(np.median(shift)) * 12
    roots = [n for n in roots if lowest <= n + octave <= highest]
    items = []
    for i, n in enumerate(roots):
        real = n + octave
        lo = 0 if i == 0 else (roots[i - 1] + n) // 2 + 1 + octave
        hi = 127 if i + 1 == len(roots) else (n + roots[i + 1]) // 2 + octave
        for k in range(len(layers)):
            tuned = raw[n, k, "p"] if abs(raw[n, k, "p"] - real) < 0.6 else real
            x, ls, le = make(raw[n, k], i / max(1, len(roots) - 1), k)
            vlo = 0 if k == 0 else k * 127 // len(layers) + 6
            vhi = 127 if k + 1 == len(layers) else (k + 1) * 127 // len(layers) + 5
            items.append((name, x, tuned, max(0, lo), hi, vlo, vhi, ls, le))
    print("  roots", [r + octave for r in roots], "cents", [round((t[2] - round(t[2])) * 100) for t in items])
    return items


def decaying(first, last, peaks=(0.55, 0.85)):
    return lambda x, t, k: (finish(x, peaks[-1] if len(peaks) == 1 else peaks[k], first + (last - first) * t, 1.2), -1, -1)


def looped(begin, end, fade, peak=0.7):
    def make(x, t, k):
        e = min(end, len(x) / SR - 0.3)
        y, ls, le = loop(x, begin, e, fade)
        return finish(y, peak), ls, le
    return make


# ------------------------------------------------------------------ analogue-style synthesis
@njit
def ladder(x, g):
    y = np.empty_like(x)
    for c in range(x.shape[1]):
        z0 = z1 = z2 = z3 = 0.0
        for i in range(len(x)):
            k, v = g[i], x[i, c]
            u = np.tanh(v - 1.1 * (z3 - 0.5 * v))
            z0 += k * (u - np.tanh(z0))
            z1 += k * (np.tanh(z0) - np.tanh(z1))
            z2 += k * (np.tanh(z1) - np.tanh(z2))
            z3 += k * (np.tanh(z2) - np.tanh(z3))
            y[i, c] = z3
    return y


def analog(note, secs, seed, cutoff, voices=3, detune=0.09, sub=0.35, env=None):
    """Drifting saws and pulses into a saturating ladder filter, at 4x rate."""
    r, os = np.random.default_rng(seed), 4
    fs, n = SR * os, int(secs * SR * os)
    t = np.arange(n) / fs
    out = np.zeros((n, 2))
    knots = int(secs * 3) + 3

    def drift(amount):
        return np.interp(t, np.linspace(0, secs, knots), r.normal(0, amount, knots))

    def saw(f):
        p = np.cumsum(f / fs) + r.random()
        p %= 1
        d = f / fs
        y = 2 * p - 1
        a, b = p < d, p > 1 - d
        q = p[a] / d[a]
        y[a] -= q + q - q * q - 1
        q = (p[b] - 1) / d[b]
        y[b] -= q * q + q + q + 1
        return y
    base = 440 * 2 ** ((note - 69) / 12)
    for v in range(voices):
        off = (v - (voices - 1) / 2) * detune
        y = saw(base * 2 ** ((off + drift(0.012)) / 12)) * 0.8
        pan = 0.5 + 0.38 * (v - (voices - 1) / 2) / max(1, (voices - 1) / 2)
        out += np.stack([y * np.cos(pan * np.pi / 2), y * np.sin(pan * np.pi / 2)], 1)
    s = saw(base / 2 * 2 ** (drift(0.01) / 12)) * sub
    out += s[:, None]
    out += r.normal(0, 0.006, (n, 1))
    f = cutoff * 2 ** (drift(0.05)) * (1 if env is None else 2 ** (env(t)))
    g = 1 - np.exp(-2 * np.pi * np.minimum(f, 16000) / fs)
    y = ladder(out * 0.55, g)
    return signal.resample_poly(np.tanh(y * 1.3), 1, os, axis=0)


def one(repo, path, label, root, make):
    fetch(repo, [path])
    x = load(repo / path)
    p = pitch(x, root) if root else 60
    y, ls, le = make(x, 0, 0)
    return [(label, y, p, 0, 127, 0, 127, ls, le)]


def kit(name, hits):
    """hits: (label, repo, folder, file, peak, seconds)"""
    items = []
    for label, repo, folder, file, peak, secs in hits:
        found = [p for p in listing(repo, folder) if Path(p).name == file]
        fetch(repo, found[:1])
        items.append((label, finish(load(repo / found[0]), peak, secs, min(0.3, secs / 3)), 60, 0, 127, 0, 127, -1, -1))
    pack(name, items, 0.75)


if __name__ == "__main__":
    OUT.mkdir(parents=True, exist_ok=True)
    only = sys.argv[4:]
    want = lambda n: not only or n in only
    Z, S, M = "Chordophones/Zithers/", "Idiophones/Struck Idiophones/", "Membranophones/Struck Membranophones/"
    if want("upright"):
        pack("upright", multi("Upright", [(VCSL, Z + "Upright Piano, Knight/Sustains", r"vl1_rr1_(A|D#)"), (VCSL, Z + "Upright Piano, Knight/Sustains", r"vl2_rr1_(A|D#)")], 6, decaying(9, 2.5)))
    if want("vibes"):
        pack("vibes", multi("Vibraphone", [(VCSL, S + "Vibraphone/Soft Mallets", "_v1_"), (VCSL, S + "Vibraphone/Soft Mallets", "_v2_")], 3, decaying(6, 3.5)))
    if want("kalimba"):
        pack("kalimba", multi("Kalimba", [(VCSL, "Idiophones/Plucked Idiophones/Kalimba, Tanzania", "pluck")], 3, decaying(3.5, 1.8, (0.8,))))
    if want("fm"):
        pack("fm", multi("FM piano", [(VCSL, "Electrophones/TX81Z/FM Piano", "vl1"), (VCSL, "Electrophones/TX81Z/FM Piano", "vl3")], 8, decaying(6, 2.5), lowest=28))
    if want("organ"):
        pack("organ", multi("Pipe organ", [(VCSL, "Aerophones/Edge-blown Aerophones/Pipe Organ/Quiet", "NT5")], 6, looped(1.4, 4.2, 0.5, 0.65)))
    if want("strings"):
        lo = multi("Strings", [(VSCO, "Strings/Cello Section/susvib", "_v3_1")], 4, looped(1.6, 4.6, 0.9))
        hi = multi("Strings", [(VSCO, "Strings/Violin Section/susVib", "_v2")], 5, looped(1.6, 4.6, 0.9))
        lo = [i for i in lo if i[2] < 58]
        hi = [i for i in hi if i[2] > lo[-1][2] + 2.5]
        z = lo + hi
        roots = [round(i[2]) for i in z]
        z = [(*i[:3], 0 if k == 0 else (roots[k - 1] + roots[k]) // 2 + 1, 127 if k + 1 == len(z) else (roots[k] + roots[k + 1]) // 2, *i[5:]) for k, i in enumerate(z)]
        pack("strings", z)
    if want("analog"):
        items, roots = [], [28, 36, 44, 52, 60, 68, 76, 84]
        for i, n in enumerate(roots):
            y, ls, le = loop(analog(n, 4.4, 70 + i, 700 + 22 * n), 1.0, 3.9, 0.9)
            items.append(("Analog poly", finish(y, 0.7), n, 0 if i == 0 else n - 3, 127 if i + 1 == len(roots) else n + 4, 0, 127, ls, le))
        pack("analog", items)
    if want("bass"):
        pack("bass", one(VSCO, "Strings/Solo Contrabass/Pizz/BKCtbss_Pizz_E1_v3_rr1.wav", "Double bass", 40, decaying(3.5, 3.5, (0.85,))), 0.75)
    if want("sub"):
        x = analog(33, 3.2, 5, 260, voices=2, detune=0.06, sub=0.7, env=lambda t: 2.6 * np.exp(-t / 0.22))
        pack("sub", [("Analog bass", finish(x, 0.85, 3.2, 1.5), 33, 0, 127, 0, 127, -1, -1)], 0.75)
    if want("harp"):
        pack("harp", one(VCSL, "Chordophones/Composite Chordophones/Concert Harp/KSHarp_C3_mf3.wav", "Harp", 60, decaying(5, 5, (0.85,))), 0.75)
    if want("glass"):
        pack("glass", one(VCSL, "Idiophones/Friction Idiophones/Wine Glasses/Sustains/Slow/glass1_D#4_Slow_1_Main.wav", "Wine glass", 75, looped(2.0, 6.5, 1.0)), 0.75)
    if want("cello"):
        pack("cello", one(VSCO, "Strings/Cello Section/susvib/susvib_D2_v1_1.wav", "Cellos", 50, looped(1.6, 5.5, 1.0)), 0.75)
    if want("recorder"):
        pack("recorder", one(VCSL, "Aerophones/Edge-blown Aerophones/Baroque Bass Recorder/Sustain/BassRecorder_Sus_G#2_rr1_Main.wav", "Bass recorder", 56, looped(1.2, 4.0, 0.7)), 0.75)
    if want("chimes"):
        pack("chimes", one(VCSL, S + "Mark Trees/Legacy/windchimes_slowDesc1.wav", "Wind chimes", 0, decaying(10, 10, (0.8,))), 0.5)
    if want("studio"):
        kit("studio", [("Kick", VCSL, M + "Bass Drum 1", "BDrumNew_hit_v5_rr1_Sum.wav", 0.95, 0.9), ("Snare", VCSL, M + "Snare Drum, Modern 1", "Snare2_HitSN_v7_rr1_Mid.wav", 0.9, 0.7),
                       ("Clap", VCSL, S + "Claps", "Clap_rr2.wav", 0.85, 0.7), ("Cross stick", VCSL, M + "Snare Drum, Modern 2", "Snare3M_Xstick_v2_rr1_Mid.wav", 0.8, 0.4),
                       ("Closed hat", VCSL, S + "Hi-Hat Cymbal", "HiHat_HitC_v3_rr1_Mid.wav", 0.7, 0.35), ("Open hat", VCSL, S + "Hi-Hat Cymbal", "HiHat_HitO_rr1_Mid.wav", 0.7, 1.6),
                       ("Tom", VCSL, M + "Tom 1/Stick", "TomH_HitS_v3_rr1_Mid.wav", 0.9, 1.2), ("Shaker", VCSL, S + "Shaker, Small", "Mid_ShakerDouble_Down_rr1.wav", 0.6, 0.4)])
    if want("hands"):
        kit("hands", [("Cajon low", VCSL, S + "Cajon", "Cajon_hit1_f_rr1.wav", 0.95, 0.8), ("Cajon slap", VCSL, S + "Cajon", "Cajon_hit3_f_rr1.wav", 0.85, 0.5),
                      ("Conga", VCSL, M + "Conga", "Conga_HitN_v2_rr1_Sum.wav", 0.85, 0.8), ("Woodblock", VCSL, S + "Woodblock", "wood_click_f_rr1.wav", 0.7, 0.4),
                      ("Shaker", VCSL, S + "Shaker, Large", "LShaker_Shake1D_rr2_Mid.wav", 0.55, 0.4), ("Tambourine", VCSL, S + "Tambourine 1", "Tamb1_Hit_v2_rr1_Mid.wav", 0.6, 0.8),
                      ("Bongo", VCSL, M + "Bongos", "BongoH_Hit1_v3_rr1_Mid.wav", 0.8, 0.5), ("Log drum", VCSL, S + "Slit Drum", "LogDrumLo_MedM_v2_rr1_Sum.wav", 0.85, 1.0)])
