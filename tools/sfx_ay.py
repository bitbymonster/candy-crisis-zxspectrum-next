#!/usr/bin/env python3
"""The original's sound effects (CandyCrisisResources snd_128..144.wav, soundfx.h's order)
approximated for one AY channel, automatically: for each frame (50 or 60 a second), from the
sample's window there,
  volume  its loudness (RMS, against the effect's loudest frame), on the AY's log scale (about
          3dB a step: 15 the loudest, 0 off)
  tone    its pitch, by autocorrelation (the strongest repeat between 60Hz and 4kHz), if clear
  noise   if the sound is noisy (no clear pitch, or a flat spectrum): the noise generator on, its
          period from the spectrum's centre
and the frames written as an AYFX-like table (one per frame: flags|volume, tone period, noise
period; packed as the Next's player reads them: encode).

That is an effect's first part.  It can have up to two more, each another channel of the same
chip, started with it (partials): a tone each, the strongest peaks of each frame's spectrum that
are not harmonics of the first part's tone, at their own volumes, followed from frame to frame.
How many an effect gets (parts) is chosen by how much nearer each brings the AY's spectrogram to
the original's (spectral_distance: the mean difference in dB, in bands); the distances are
printed.  The two that the original plays with
the music stopped - kLoss, kVictory - are samples instead (pcm: 8-bit, at the music's rate).
--preview DIR renders each through a simple AY model (square tone, 17-bit LFSR noise,
the AY's volume table, tone AND noise) and writes, for listening, the original then the AY's,
each effect: DIR/NNN_name.wav (the original, its first part alone, and all its parts), and
DIR/all.wav with them all in a row.

tools/build_assets.py puts them in the build (sfx_data.h, and the pack's SFX_PCM).

Usage: tools/sfx_ay.py [--hz 60] [--preview DIR] [--res DIR]"""
import argparse
import os
import wave

import numpy as np

RES = os.path.expanduser("~/Developer/opensource/CandyCrisis/CandyCrisisResources")
NAMES = ["shift", "rotate", "place", "squishy", "bounce", "splop", "whistle", "pause", "loss",
         "victory", "magic", "whomp", "chime", "click", "levelup", "continue", "batsu"]
SAMPLED = {8: "loss", 9: "victory"}  # (soundfx.h kLoss, kVictory: played as samples)
PCM_RATE = 8040                 # (the music's at 60Hz: src/music_engine.c s_set_rate)
PCM_GAIN = 0.7                  # (soundfx.c k_soundEffectGain)
AY_CLOCK = 1_750_000            # (the Next's AY: 28MHz / 16)
PREVIEW_RATE = 22050
# the AY's volume levels (AY-3-8910 measurements, as emulators use), 0..15
AY_VOL = np.array([0.0, 0.0106, 0.0150, 0.0222, 0.0320, 0.0466, 0.0665, 0.1039, 0.1237, 0.1986,
                   0.2803, 0.3548, 0.4702, 0.6030, 0.7875, 1.0])


def read_wav(path):
    with wave.open(path) as w:
        n, width, rate = w.getnframes(), w.getsampwidth(), w.getframerate()
        raw = w.readframes(n)
        ch = w.getnchannels()
    if width == 1:
        x = (np.frombuffer(raw, np.uint8).astype(np.float64) - 128) / 128
    else:
        x = np.frombuffer(raw, np.int16).astype(np.float64) / 32768
    return x[::ch], rate


def analyse(x, rate, hz):
    """[(volume, tone period or 0, noise period or 0)] a frame"""
    step = rate / hz
    nframes = int(np.ceil(len(x) / step))
    win = int(rate / 30)                            # (33ms: two periods of 60Hz)
    rms = []
    for i in range(nframes):
        a = int(i * step)
        rms.append(np.sqrt(np.mean(x[a:a + int(step)] ** 2)) if a < len(x) else 0.0)
    peak = max(rms) or 1.0
    frames = []
    for i in range(nframes):
        c = int(i * step + step / 2)
        seg = x[max(0, c - win // 2):c + win // 2]
        if len(seg) < 64 or rms[i] < peak * 0.01:
            frames.append((0, 0, 0))
            continue
        vol = int(round(15 + 2 * np.log2(rms[i] / peak)))   # (about 3dB a step)
        vol = max(0, min(15, vol))
        seg = (seg - seg.mean()) * np.hanning(len(seg))
        # pitch: the normalised autocorrelation's best peak in 60Hz..4kHz
        ac = np.correlate(seg, seg, "full")[len(seg) - 1:]
        ac /= ac[0] or 1
        lo, hi = int(rate / 4000), min(len(ac) - 1, int(rate / 60))
        lag = lo + int(np.argmax(ac[lo:hi])) if hi > lo else 0
        clarity = ac[lag] if lag else 0
        # (the shortest repeat nearly as strong: else an octave low, now and then)
        for k in range(lo + 1, lag):
            if ac[k] >= 0.88 * clarity and ac[k] >= ac[k - 1] and ac[k] >= ac[k + 1]:
                lag, clarity = k, ac[k]
                break
        # noisiness: the spectrum's flatness, and its centre
        spec = np.abs(np.fft.rfft(seg, 2048)) + 1e-9
        flat = np.exp(np.mean(np.log(spec))) / np.mean(spec)
        freqs = np.fft.rfftfreq(2048, 1 / rate)
        centre = float(np.sum(freqs * spec) / np.sum(spec))
        tone = noise = 0
        if clarity > 0.45:
            # (parabolic interpolation of the peak, for the period's fraction)
            if 0 < lag < len(ac) - 1:
                y0, y1, y2 = ac[lag - 1], ac[lag], ac[lag + 1]
                d = y0 - 2 * y1 + y2
                frac = max(-0.5, min(0.5, 0.5 * (y0 - y2) / d)) if d else 0
            else:
                frac = 0
            f0 = rate / (lag + frac)
            tone = max(1, min(4095, int(round(AY_CLOCK / (16 * f0)))))
        if clarity < 0.6 or flat > 0.3:
            noise = max(1, min(31, int(round(AY_CLOCK / (16 * max(centre, 100) * 2)))))
        if not tone and not noise:
            noise = 16
        frames.append((vol, tone, noise))
    while frames and frames[-1][0] == 0:
        frames.pop()
    return frames


def render(frames, hz, rate=PREVIEW_RATE):
    """The frames through a simple AY channel, at rate"""
    out = np.zeros(int(len(frames) * rate / hz) + 1)
    t_phase = 0.0
    t_out = 1
    n_phase = 0.0
    lfsr = 1
    n_out = 1
    tick = AY_CLOCK / 16 / rate                     # (the AY's counters' steps a sample)
    for i, (vol, tone, noise) in enumerate(frames):
        a, b = int(i * rate / hz), int((i + 1) * rate / hz)
        for s in range(a, min(b, len(out))):
            if tone:
                t_phase += tick
                while t_phase >= tone:
                    t_phase -= tone
                    t_out ^= 1
            if noise:
                n_phase += tick
                while n_phase >= noise * 2:
                    n_phase -= noise * 2
                    bit = (lfsr ^ (lfsr >> 3)) & 1
                    lfsr = (lfsr >> 1) | (bit << 16)
                    n_out = lfsr & 1
            on = (t_out if tone else 1) & (n_out if noise else 1)
            out[s] = AY_VOL[vol] * on
    return out - out.mean()


MAX_PARTS = 3
GAIN_NEEDED = 0.92   # (a part is added if it brings the distance down to this of the last's)


PEAKY = 0.6         # (a frame this much in its strongest peaks is played as those peaks alone)


def partials(x, rate, hz, base, n):
    """n parts for an effect whose one-part version is base: [[(volume, tone, noise)] a frame].
    A frame whose spectrum is mostly n peaks (PEAKY) is those peaks, a tone each, their volumes
    sharing the frame's loudness, no noise; any other keeps base's frame as the first part, the
    rest the strongest peaks that are not harmonics of its tone."""
    step = rate / hz
    win = int(rate / 30)
    nfft = 8192
    lobe = int(2 * nfft / win) + 1                  # (half a Hann window's main lobe, in bins)
    freqs = np.fft.rfftfreq(nfft, 1 / rate)
    band = (freqs > 80) & (freqs < 5000)
    parts = [[(0, 0, 0)] * len(base) for _ in range(n)]
    prev = [0.0] * n                                # (each part's last frequency)
    for i, (vol0, tone0, noise0) in enumerate(base):
        c = int(i * step + step / 2)
        seg = x[max(0, c - win // 2):c + win // 2]
        if vol0 == 0 or len(seg) < 64:
            prev = [0.0] * n
            continue
        seg = (seg - seg.mean()) * np.hanning(len(seg))
        mag = np.abs(np.fft.rfft(seg, nfft))
        # the spectrum's peaks (their frequencies interpolated), strongest first
        k = np.where(band[1:-1] & (mag[1:-1] > mag[:-2]) & (mag[1:-1] >= mag[2:]))[0] + 1
        peaks = []
        for j in k:
            y0, y1, y2 = np.log(mag[j - 1] + 1e-12), np.log(mag[j] + 1e-12), np.log(mag[j + 1] + 1e-12)
            d = y0 - 2 * y1 + y2
            frac = max(-0.5, min(0.5, 0.5 * (y0 - y2) / d)) if d else 0
            peaks.append((mag[j], freqs[j] + frac * rate / nfft, j))
        peaks.sort(reverse=True)
        if not peaks:
            parts[0][i] = base[i]
            prev = [0.0] * n
            continue

        def pick(first, exclude_f0):
            got = []
            for a_, f, j in peaks:
                if a_ < peaks[0][0] * 0.1 or len(got) == first:
                    break
                if exclude_f0 and f > exclude_f0 * 0.95 and abs(f / exclude_f0 - round(f / exclude_f0)) < 0.05:
                    continue                        # (a harmonic of the first part's tone)
                if any(abs(f / g - 1) < 0.06 for _, g, _ in got):
                    continue
                got.append((a_, f, j))
            return got

        e = mag ** 2
        total = e[band].sum() or 1
        top = pick(n, 0)
        inlobes = sum(e[max(0, j - lobe):j + lobe + 1].sum() for _, _, j in top)
        if inlobes / total >= PEAKY:
            chosen, fixed = top, []                 # (the peaks alone)
        else:
            f0 = AY_CLOCK / (16 * tone0) if tone0 else 0
            chosen, fixed = pick(n - 1, f0), [0]    # (the first part as base's)
            parts[0][i] = base[i]
        norm = np.sqrt(sum(a_ * a_ for a_, _, _ in chosen)) or 1
        if fixed:
            near = [a_ for a_, f, _ in peaks if f0 and abs(f / f0 - 1) < 0.05]
            ref = near[0] if near else peaks[0][0]
        # each part the chosen peak nearest its last frequency (so that they follow a partial)
        free = [j for j in range(n) if j not in fixed]
        new = [0.0] * n
        for a_, f, _ in sorted(chosen, key=lambda p_: -p_[0]):
            if not free:
                break
            j = min(free, key=lambda j_: abs(np.log(f / prev[j_])) if prev[j_] else 9)
            free.remove(j)
            vol = int(round(vol0 + 2 * np.log2(a_ / (ref if fixed else norm))))
            if vol < 1:
                continue
            parts[j][i] = (min(15, vol), max(1, min(4095, int(round(AY_CLOCK / (16 * f))))), 0)
            new[j] = f
        prev = new
    out = []
    for p_ in parts:
        while p_ and p_[-1][0] == 0:
            p_.pop()
        out.append(p_)
    return out


def bands(x, rate=PREVIEW_RATE, hz=60):
    """x's spectrogram in dB, 32 bands log-spaced 100Hz-8kHz, a frame each 1/hz s; the loudest 0"""
    w, hop = 1024, int(rate / hz)
    edges = np.geomspace(100, 8000, 33)
    freqs = np.fft.rfftfreq(w, 1 / rate)
    idx = [np.where((freqs >= edges[i]) & (freqs < edges[i + 1]))[0] for i in range(32)]
    x = np.concatenate([x, np.zeros(w)])
    out = []
    for a in range(0, len(x) - w, hop):
        m = np.abs(np.fft.rfft(x[a:a + w] * np.hanning(w))) ** 2
        out.append([m[i].sum() if len(i) else 0 for i in idx])
    db = 10 * np.log10(np.array(out) + 1e-12)
    return np.maximum(db - db.max(), FLOOR)


FLOOR = -35  # (dB below the loudest: quieter differences are not counted)


def spectral_distance(orig, ay):
    """The mean difference in dB between the two's spectrograms, where either is above FLOOR"""
    a, b = bands(orig), bands(ay)
    n = max(len(a), len(b))
    a = np.pad(a, ((0, n - len(a)), (0, 0)), constant_values=FLOOR)
    b = np.pad(b, ((0, n - len(b)), (0, 0)), constant_values=FLOOR)
    m = (a > FLOOR) | (b > FLOOR)
    return float(np.abs(a - b)[m].mean())


def render_parts(parts, hz, rate=PREVIEW_RATE):
    out = [render(p_, hz, rate) for p_ in parts if p_]
    n = max(len(o) for o in out)
    return sum(np.pad(o, (0, n - len(o))) for o in out)


def parts_of(x, rate, hz, verbose=False):
    """An effect's parts (1 to MAX_PARTS), as many as bring it nearer the original"""
    base = analyse(x, rate, hz)
    orig = resample(x, rate)
    best, dist = [base], [spectral_distance(orig, render(base, hz))]
    for k in range(2, MAX_PARTS + 1):
        cand = [p_ for p_ in partials(x, rate, hz, base, k) if p_]
        if len(cand) < k:
            break
        d = spectral_distance(orig, render_parts(cand, hz))
        dist.append(d)
        if d > dist[len(best) - 1] * GAIN_NEEDED:
            break
        best = cand
    if verbose:
        return best, dist
    return best


def resample(x, rate, to=PREVIEW_RATE):
    t = np.arange(int(len(x) * to / rate)) * rate / to
    return np.interp(t, np.arange(len(x)), x)


def write_wav(path, x):
    x = np.clip(x, -1, 1)
    with wave.open(path, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(PREVIEW_RATE)
        w.writeframes((x * 30000).astype("<i2").tobytes())


def effects(res=RES, hz=60):
    """Each effect's parts, each [frames] (none for the sampled ones)"""
    out = []
    for k in range(len(NAMES)):
        x, rate = read_wav(os.path.join(res, f"snd_{128 + k}.wav"))
        out.append([] if k in SAMPLED else parts_of(x, rate, hz))
    return out


def encode(frames):
    """A frame in 3 bytes, for src/sfx_engine.c: volume | the tone's period's bits 8-11 << 4,
    its bits 0-7, then the noise's period (0: none) | 0x80 if no tone"""
    out = bytearray()
    for vol, tone, noise in frames:
        out += bytes([vol | (tone >> 8) << 4, tone & 0xff, noise | (0 if tone else 0x80)])
    return bytes(out)


def lowpass(x, rate, cut):
    """A windowed sinc's low pass at cut Hz"""
    n = 63
    t = np.arange(n) - n // 2
    h = np.sinc(2 * cut / rate * t) * np.hamming(n)
    return np.convolve(x, h / h.sum(), "same")


def pcm(k, res=RES, rate=PCM_RATE):
    """Effect k as unsigned 8-bit samples at rate (silence 0x80), at the original's gain"""
    x, r = read_wav(os.path.join(res, f"snd_{128 + k}.wav"))
    x = resample(lowpass(x, r, rate * 0.45), r, rate)
    return np.clip(np.round(128 + x * PCM_GAIN * 127), 0, 255).astype(np.uint8).tobytes()


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--hz", type=int, default=60)
    ap.add_argument("--res", default=RES)
    ap.add_argument("--preview")
    a = ap.parse_args()
    whole = []
    gap = np.zeros(PREVIEW_RATE // 3)
    for k, name in enumerate(NAMES):
        x, rate = read_wav(os.path.join(a.res, f"snd_{128 + k}.wav"))
        if k in SAMPLED:
            print(f"{128 + k} {name:9} {len(x) / rate:5.2f}s sampled, {len(pcm(k, a.res))} bytes")
            continue
        parts, dist = parts_of(x, rate, a.hz, verbose=True)
        frames = parts[0]
        kinds = "".join("t" if t and not n else "n" if n and not t else "m" if t else "." for _, t, n in frames)
        print(f"{128 + k} {name:9} {len(x) / rate:5.2f}s {len(frames):3} frames, {len(parts)} part(s) "
              f"(distance by parts: {' '.join(f'{d:.1f}' for d in dist)})  {kinds}")
        if a.preview:
            os.makedirs(a.preview, exist_ok=True)
            norm = lambda v: v * (0.8 / (np.max(np.abs(v)) or 1))  # noqa: E731
            orig = norm(resample(x, rate))
            one = norm(render(frames, a.hz))
            seq = [orig, gap, one]
            if len(parts) > 1:
                seq += [gap, norm(render_parts(parts, a.hz))]
            both = np.concatenate(seq)
            write_wav(os.path.join(a.preview, f"{128 + k}_{name}.wav"), both)
            whole += [both, gap, gap]
    if a.preview:
        write_wav(os.path.join(a.preview, "all.wav"), np.concatenate(whole))


if __name__ == "__main__":
    main()
