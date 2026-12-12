#!/usr/bin/env python3
"""Prepares the recorded spaces of COLOSSUS (Assets/Spaces/IR_*.wav).

    python3 tools/Spaces/prepare_spaces.py <library.zip> Assets/Spaces

Source: "Sonic Palimpsest Impulse Response library", (c) 2022 Sonic Palimpsest team, University of Kent,
CC BY 4.0, https://research.kent.ac.uk/sonic-palimpsest/impulse-responses/ (30 MB, the checksum is below).
Needs numpy, scipy and soundfile.  Not part of the build: its results are in the repository.

Every space is made of two independent stereo recordings of one place: the first answers a sound on the left, the
second a sound on the right, which gives the four paths of true stereo (L-L, L-R, R-L, R-R).  Steps, per half octave:

  1. The start is moved to the first arrival, and the direct sound is faded out (the plug-in has its own dry path).
  2. Where the decay meets the noise of the recording, it is carried on by noise that falls at the same rate, with the
     same likeness of left and right.  Sides out of phase are made unrelated, so that mono loses nothing;
     sides nearly alike (microphones close together) are widened as if these stood 45 cm apart.
  3. Overloaded starts (submarine only) get the level back that the decay behind them says they had.
  4. The colour of the source and the microphones is taken out: carried back to time zero, the decay of every band
     starts from what the balloon put in, so these levels are made alike (over one octave, at most 12 dB up, 18 dB above
     8 kHz, 6 dB below 100 Hz).
  5. Both recordings are given the same decay, the mean of the two, and the same level.
  6. Stored like the computed spaces: 16 bits with the decay taken out ("expd" chunk, dB per second).
"""
import hashlib
import io
import struct
import sys
import zipfile

import numpy as np
import soundfile as sf
from scipy.optimize import least_squares
from scipy.signal import butter, fftconvolve, minimum_phase, sosfilt

FS = 48000
SHA256 = "8424f9992bb4fa15cc85b16fc7e5398aad2192822edd21740fbb1e51da7927fe"
CENTRES = 1000.0 * 2.0 ** (np.arange(-10, 10) / 2.0)   # 31 Hz to 22.6 kHz

SPACES = [   # name, recording for the left, for the right (end of the file name), options
    # The slip from the mezzanine: the recordings from the ground floor have 20 dB more noise.
    dict(name="CoveredSlip", left="3Mezz-KM184-MidSpace-BURST.wav", right="3Mezz-KM184-Distant-BURST.wav", longest=4.5, seed=12),
    dict(name="YarnStore", left="02a-TYS-ST450-Stereo-BURST.wav", right="02b-TYS-ST450-Stereo-BURST.wav", longest=2.0, seed=14),
    dict(name="Submarine", left="05a_Ocelot_Front-DPA4061-Stereo-48K-BURST.wav", right="05b_Ocelot_Rear-DPA4061-Stereo-48K-BURST.wav", longest=2.2, seed=15, overload=0.060),
    dict(name="Shelter", left="07b-AirRaidShelterRear-KM184-Stereo-48K-BURST.wav", right="07c-AirRaidShelterFront-KM184-Stereo-48K-BURST.wav", longest=5.0, seed=16, direct=0.0055),
]


# ------------------------------------------------------------------ half octaves that add up to the signal again
def bands(x, size):
    """[band, channel, time]; raised cosines over log frequency, zero phase."""
    f = np.fft.rfftfreq(size, 1.0 / FS)
    pos = np.clip(2.0 * np.log2(np.maximum(f, 1.0) / CENTRES[0]), 0.0, len(CENTRES) - 1.0)
    X = np.fft.rfft(x, size, axis=-1)
    out = []
    for k in range(len(CENTRES)):
        d = np.abs(pos - k)
        w = np.where(d < 1.0, 0.5 + 0.5 * np.cos(np.pi * np.minimum(d, 1.0)), 0.0)
        out.append(np.fft.irfft(X * w, size, axis=-1)[..., :x.shape[-1]])
    return np.array(out)


def band_energy():
    """What each band keeps of an impulse: the reference for a flat spectrum."""
    x = np.zeros((1, 1 << 16))
    x[0, 1 << 15] = 1.0
    return (bands(x, 1 << 16)[:, 0] ** 2).sum(-1)


def level(e, k):
    """Smoothed level in dB, every 5 ms."""
    width = max(0.030, 3.0 / (0.35 * CENTRES[k]))
    w = np.hanning(2 * int(width * FS) // 2 + 1)
    y = fftconvolve(np.pad(e, (len(w), len(w)), "reflect") if len(e) > len(w) else np.pad(e, len(w)), w / w.sum(), "same")[len(w):-len(w)]
    return 10.0 * np.log10(np.maximum(y[:: FS // 200], 1e-20))


def decay(p, t):
    """Level of one or two decays plus noise, in dB."""
    e = 10.0 ** ((p[0] + p[1] * t) / 10.0) + 10.0 ** (p[2] / 10.0)
    if len(p) > 3:
        e += 10.0 ** ((p[0] - p[3] + p[1] * p[4] * t) / 10.0)
    return 10.0 * np.log10(e)


def fit(L, a, b, longest, two=True):
    """Decay and noise between the times a and b: parameters of `decay`."""
    t = np.arange(len(L)) / 200.0
    quiet = np.nonzero(L < L[int(a * 200):int(a * 200) + 8].max() - 66.0)[0]
    if len(quiet):   # far enough: nothing below is needed
        b = min(b, max(quiet[0] / 200.0, a + 0.08))
    m = (t >= a) & (t <= b)
    t, y = t[m], L[m]
    top, low = y[:6].max(), np.percentile(y, 5)
    lo, hi = [top - 25, -900.0, low - 40], [top + 25, -60.0 / longest, top - 3]
    best = None
    for guess in (0.1, 0.3, 0.8):
        p0 = np.clip([top, -60.0 / (longest * guess), low], np.array(lo) + 1e-6, np.array(hi) - 1e-6)
        r = least_squares(lambda p: decay(p, t) - y, p0, bounds=(lo, hi), loss="soft_l1", f_scale=1.5)
        if best is None or r.cost < best.cost:
            best = r
    if two:   # a second, slower decay, if it explains clearly more
        p0 = np.clip([*best.x, 12.0, 0.6], [*(np.array(lo) + 1e-6), 3.01, 0.201], [*(np.array(hi) - 1e-6), 29.9, 0.949])
        limit = lambda p: np.array([0.3 * max(0.0, p[1] * p[4] + 60.0 / longest)])   # not slower than the longest
        r = least_squares(lambda p: np.concatenate([decay(p, t) - y, limit(p)]), p0, bounds=([*lo, 3.0, 0.2], [*hi, 30.0, 0.95]), loss="soft_l1", f_scale=1.5)
        if r.cost < 0.6 * best.cost:
            best = r
    return best.x, float(np.sqrt(np.mean((decay(best.x, t) - y) ** 2)))


def undo_fade(x):
    """The recordings were faded by hand.  Above 8 kHz they are nothing but noise soon, so the fade shows there."""
    y = sosfilt(butter(4, [8000, 15000], "band", fs=FS, output="sos"), x)
    w = int(0.08 * FS)
    e = np.convolve((y ** 2).mean(0), np.hanning(w) / np.hanning(w).sum(), "same")[:: FS // 200]
    L = 10 * np.log10(e + 1e-20)
    t = np.arange(len(L)) / 200.0
    top = L[4:20].max()
    slope = np.array([L[min(len(L) - 1, i + 24)] - L[max(0, i - 24)] for i in range(len(L))]) / 0.24   # dB per second
    first = -np.percentile(slope[6:40], 30)
    flat = [i for i in range(30, len(L) - 30) if slope[i] > -0.22 * first and L[i] < top - 18]
    if not flat or L[flat[0]] < top - 95:
        return x, x.shape[1] / FS - 0.05, None
    i0 = flat[0] + 12
    noise = np.median(L[i0:i0 + 40])
    F = np.minimum.accumulate(np.minimum(0.0, np.convolve(np.pad(L, 10, "edge"), np.ones(21) / 21, "valid") - noise))
    F[:i0 + 20] = 0.0
    F = np.where(F > -1.5, 0.0, F)
    end = t[int(np.argmax(F < -24.0))] if (F < -24.0).any() else t[-1]
    end = min(float(end), x.shape[1] / FS - 0.05)
    g = np.interp(np.arange(x.shape[1]) / FS, t, F)
    return x * 10.0 ** (np.minimum(-g, 24.0) / 20.0), end, (float(t[i0]), float(noise - top))


# ------------------------------------------------------------------------------------------------- one recording
def start_of(x, fs=FS):
    e = np.abs(x).max(0)
    return max(0, int(np.argmax(e > 0.12 * e.max())) - 12)


def recording(x, o, rng, report):
    x = x[:, start_of(x):].copy()
    x, end, floor = undo_fade(x)
    n = int(o["longest"] * 1.6 * FS)
    y = np.zeros((2, n))
    m = min(n, x.shape[1])
    y[:, :m] = x[:, :m]
    size = 1 << int(np.ceil(np.log2(n + FS)))
    B = bands(y, size)
    noise = bands(rng.standard_normal((2, n)), size)
    ref = 10 * np.log10(band_energy())
    t = np.arange(n) / FS
    count = len(CENTRES)
    P, err, Ls = [], [], []
    for k in range(count):
        L = level((B[k, :, :m] ** 2).mean(0), k)
        p, r = fit(L, o.get("overload", 0.03), min(end, m / FS - 0.05), o["longest"])
        Ls.append(L)
        P.append(p)
        err.append(r)
    # early: the line from 0 to -25 dB; late: the slope where the noise takes over
    early, zero, late, knee, at, span = (np.zeros(count) for _ in range(6))
    tt = np.arange(0, int(200 * o["longest"] * 1.5)) / 200.0
    for k, p in enumerate(P):
        clean = decay([p[0], p[1], -300.0, *p[3:]], tt)
        i = max(4, int(np.argmax(clean < clean[0] - 25.0)))
        early[k], zero[k] = np.polyfit(tt[:i], clean[:i], 1)
        j = int(np.argmax(clean < max(p[2] + 7.0, clean[0] - 62.0)))
        j = min(j if j > 0 else len(tt) - 2, int(end * 200) - 10, len(tt) - 2)
        knee[k], at[k], late[k], span[k] = tt[j], clean[j], (clean[j + 1] - clean[j - 1]) * 100.0, clean[0] - clean[j]
    # a band with little above the noise leans on its neighbours
    w = np.clip((span - 6.0) / 20.0, 0.05, 1.0)
    pad = lambda v: np.pad(v, 1, "edge")
    for v in (early, late):
        lv, pw = np.log(-v), pad(w)
        near = (pad(lv)[:-2] * pw[:-2] + pad(lv)[2:] * pw[2:]) / (pw[:-2] + pw[2:])
        v[:] = -np.exp(w * lv + (1 - w) * near)
    # no band falls much slower than its neighbours, and above 4 kHz the air makes each faster than the one below
    rt = -60.0 / late
    late = -60.0 / np.minimum(rt, 1.15 * np.median([pad(rt)[:-2], rt, pad(rt)[2:]], axis=0))
    for k in range(1, count):
        if CENTRES[k] > 5000 and early[k] > 1.03 * early[k - 1]:          # what was fitted is noise
            early[k] = late[k] = 1.2 * early[k - 1]
            zero[k] = Ls[k][6:10].mean() - early[k] * 0.035
            floor_k = np.median(Ls[k][30:120])
            knee[k] = np.clip((floor_k + 7.0 - zero[k]) / early[k], 0.03, 1.0)
            at[k], span[k] = zero[k] + early[k] * knee[k], -early[k] * knee[k]
        if CENTRES[k] > 5000:
            late[k] = min(late[k], 1.03 * late[k - 1])
    late = np.minimum(late, -60.0 / o["longest"])
    out = np.zeros_like(B)
    lifts = []
    for k in range(count):
        i0, i1 = int(max(0.02, knee[k] - 0.5) * FS), int(max(0.06, knee[k]) * FS)
        u, v = B[k, 0, i0:i1], B[k, 1, i0:i1]
        r = float(np.clip((u * v).sum() / np.sqrt((u * u).sum() * (v * v).sum() + 1e-30), -0.95, 0.95))
        lr = np.clip(np.sqrt(((u * u).mean() + 1e-30) / ((v * v).mean() + 1e-30)), 0.7, 1.4)
        # Left and right: out of phase (the decoded B-format pairs around 2 kHz) they would cancel in mono, so at most
        # unrelated.  Alike (microphones close together), the space is narrow: more of the side, at most 6 dB, as if the
        # microphones stood 45 cm apart.
        apart = 2.0 * CENTRES[k] * 0.45 / 343.0
        goal = float(np.sinc(apart)) if apart < 1.0 else 0.0
        if r < 0.0 or r > goal:
            want = 0.0 if r < 0.0 else max(goal, (1.0 + r - 4.0 * (1.0 - r)) / (1.0 + r + 4.0 * (1.0 - r)))
            mid, side = 0.5 * (B[k, 0] + B[k, 1]), 0.5 * (B[k, 0] - B[k, 1])
            mid, side = mid * np.sqrt((1.0 + want) / (1.0 + r)), side * np.sqrt((1.0 - want) / (1.0 - r))
            B[k] = np.array([mid + side, mid - side])
            r = want
        N = np.array([noise[k, 0], r * noise[k, 0] + np.sqrt(1 - r * r) * noise[k, 1]])
        N /= np.sqrt((N ** 2).mean(-1, keepdims=True) + 1e-30)
        N *= np.array([[np.sqrt(2 * lr * lr / (1 + lr * lr))], [np.sqrt(2 / (1 + lr * lr))]])
        half = min(0.10, 0.4 * knee[k])
        q = np.clip((t - (knee[k] - half)) / (2 * half), 0.0, 1.0)
        out[k] = B[k] * np.cos(0.5 * np.pi * q) + N * 10.0 ** ((at[k] + late[k] * (t - knee[k])) / 20.0) * (q > 0) * np.sin(0.5 * np.pi * q)
        if "overload" in o:   # lift the start to where the decay says it was
            lifts.append(np.clip(zero[k] + early[k] * np.arange(len(Ls[k])) / 200.0 - Ls[k], 0.0, 12.0)[:int(2 * o["overload"] * 200)])
        report.append((k, -60 / early[k], -60 / late[k], knee[k], span[k], err[k], zero[k] - ref[k], r))
    if "overload" in o:
        T = o["overload"]
        lift = np.apply_along_axis(smooth, 0, np.array(lifts))
        for k in range(count):
            g = np.interp(t, np.arange(lift.shape[1]) / 200.0, lift[k]) * np.clip((1.5 * T - t) / (0.5 * T), 0.0, 1.0)
            out[k] *= 10 ** (g / 20.0)
        report.append(("lift", lift[:, 0], lift[:, 8]))
    report.append(("fade", end, floor))
    return out, zero - ref, early


def smooth(v):
    p = np.pad(v, 1, "edge")
    return 0.25 * p[:-2] + 0.5 * p[1:-1] + 0.25 * p[2:]


def colour(first):
    """Gain per band that makes the source flat; the top, weak in every balloon, may need more."""
    mid = first[(CENTRES > 240) & (CENTRES < 4100)].mean()
    return np.clip(smooth(smooth(mid - first)), -12.0, np.select([CENTRES < 100, CENTRES > 8500], [6.0, 18.0], 12.0))


def filtered(x, gains):
    """Minimum phase, so nothing sounds before the first reflection."""
    n = 1 << 14
    f = np.fft.rfftfreq(n, 1.0 / FS)
    g = np.interp(np.log2(np.maximum(f, 5.0)), np.log2(CENTRES), gains)
    h = np.fft.fftshift(np.fft.irfft(10.0 ** (2 * g / 20.0)))[1:] * np.blackman(n - 1)
    return fftconvolve(x, minimum_phase(h, "homomorphic", n_fft=n * 4)[None, :], axes=-1)[..., :x.shape[-1]]


def space(o, load, log=print):
    rng = np.random.default_rng(o["seed"])
    takes = []
    for side in ("left", "right"):
        name = o[side]
        x = load(name.lstrip("~"))
        if name.startswith("~"):
            x = x[::-1]
        rep = []
        out, first, rate = recording(x / np.abs(x).max(), o, rng, rep)
        takes.append((out, first, rate, rep))
        log(f"  {name}")
        log("     Hz   RT early  late   knee  range  error   at 0  L/R")
        for r in rep:
            if r[0] == "lift":
                log("   lift at 0 ms  " + " ".join(f"{v:.0f}" for v in r[1]) + "\n   lift at 40 ms " + " ".join(f"{v:.0f}" for v in r[2]))
            elif r[0] == "fade":
                log(f"   used up to {r[1]:.2f} s, " + (f"noise from {r[2][0]:.2f} s at {r[2][1]:.0f} dB above 8 kHz" if r[2] else "no noise in sight above 8 kHz"))
            else:
                log(f"  {CENTRES[r[0]]:6.0f}  {r[1]:6.2f} {r[2]:6.2f}  {r[3]:5.2f}  {r[4]:4.0f}   {r[5]:4.1f}  {r[6]:6.1f}  {r[7]:+.2f}")
    n = takes[0][0].shape[-1]
    t = np.arange(n) / FS
    goal = -np.sqrt(takes[0][2] * takes[1][2])
    paths = []
    for out, first, rate, _ in takes:
        shift = np.clip(smooth(goal - rate), 0.35 * goal, -0.35 * goal)      # dB per second
        y = (out * 10.0 ** (np.minimum(shift[:, None] * t[None, :], 12.0)[:, None, :] / 20.0)).sum(0)
        y = filtered(y, colour(first))
        # the direct sound
        d = o.get("direct", 0.0035)
        g = np.clip((t - 0.3 * d) / (0.7 * d), 0.0, 1.0)
        y *= 0.5 - 0.5 * np.cos(np.pi * g)
        f = np.fft.rfftfreq(2 * n, 1.0 / FS)
        low = np.where(f < 25.0, (f / 25.0) ** 2, 1.0)
        y = np.fft.irfft(np.fft.rfft(y, 2 * n) * low, 2 * n)[:, :n]
        paths.append(y / np.sqrt((y ** 2).sum()))
        log("   colour " + " ".join(f"{v:+.0f}" for v in colour(first)))
    # the side of its own is the louder one, then both outputs alike
    for i, y in enumerate(paths):
        e = (y ** 2).sum(-1)
        if (e[0] > e[1]) != (i == 0):
            paths[i] = y[::-1]
    x = np.concatenate(paths)                                                  # L-L, L-R, R-L, R-R
    e = (x ** 2).sum(-1)
    bal = np.sqrt((e[0] + e[2]) / (e[1] + e[3]))
    log(f"   energy of the paths {10*np.log10(e[0]):.1f} {10*np.log10(e[1]):.1f} {10*np.log10(e[2]):.1f} {10*np.log10(e[3]):.1f}, balance corrected by {20*np.log10(bal):+.2f} dB")
    x[[0, 2]] /= np.sqrt(bal)
    x[[1, 3]] *= np.sqrt(bal)
    # as long as anything is left 84 dB under the start
    env = (x ** 2).sum(0)
    w = FS // 50
    L = 10 * np.log10(np.convolve(env, np.ones(w) / w, "same") + 1e-30)
    last = int(np.nonzero(L > L.max() - 84)[0][-1])
    x = x[:, :last]
    fade = len(x[0]) // 10
    x[:, -fade:] *= 0.5 + 0.5 * np.cos(np.pi * np.arange(fade) / fade)
    return x


def write(path, x, seed):
    n = x.shape[1]
    t = np.arange(n) / FS
    w = FS // 20
    L = 10 * np.log10(np.convolve((x ** 2).sum(0), np.ones(w) / w, "same") + 1e-30)
    i, j = int(0.05 * FS), int(0.8 * n)
    rate = float(np.clip(-np.polyfit(t[i:j], L[i:j], 1)[0] * 0.9, 0.0, 75.0 / (n / FS)))
    y = x * 10.0 ** (rate * t / 20.0)
    y *= 0.988 / np.abs(y).max()
    rng = np.random.default_rng(seed)
    pcm = np.clip(np.round(y * 32767.0 + rng.uniform(-0.5, 0.5, y.shape) + rng.uniform(-0.5, 0.5, y.shape)), -32768, 32767).astype("<i2")
    data = pcm.T.tobytes()
    with open(path, "wb") as f:
        f.write(b"RIFF" + struct.pack("<I", 48 + len(data)) + b"WAVEfmt " + struct.pack("<IHHIIHH", 16, 1, 4, FS, FS * 8, 8, 16)
                + b"expd" + struct.pack("<If", 4, rate) + b"data" + struct.pack("<I", len(data)) + data)
    return rate


def main():
    raw = open(sys.argv[1], "rb").read()
    if hashlib.sha256(raw).hexdigest() != SHA256:
        sys.exit("This is not the library this script was written for (checksum differs).")
    z = zipfile.ZipFile(io.BytesIO(raw))
    names = [i for i in z.infolist() if i.filename.endswith(".wav") and not i.filename.startswith("__MACOSX")]
    plain = lambda s: "".join(c for c in s.encode("ascii", "replace").decode().replace("?", "-") if c not in "# ")

    def load(end):
        hit = [i for i in names if "-".join(filter(None, plain(i.filename).split("-"))).endswith("-".join(filter(None, plain(end).split("-"))))]
        if len(hit) != 1:
            sys.exit(f"{end}: {len(hit)} files match")
        x, fs = sf.read(io.BytesIO(z.read(hit[0])), always_2d=True)
        assert fs == FS and x.shape[1] == 2
        return x.T

    only = sys.argv[3:]
    for o in SPACES:
        if only and o["name"] not in only:
            continue
        print(o["name"])
        x = space(o, load)
        rate = write(f"{sys.argv[2]}/IR_{o['name']}.wav", x, o["seed"])
        print(f"   {x.shape[1] / FS:.2f} s, stored with {rate:.1f} dB per second")


if __name__ == "__main__":
    main()
