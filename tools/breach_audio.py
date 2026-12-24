"""Synthesize containment-pod glass shatter / fluid gush audio and bio-engineered mutant A-07 / A-08 voices."""

from __future__ import annotations

import argparse
import math
import pathlib
import wave

import numpy as np

RATE = 44100


def bandpass_noise(rng: np.random.Generator, n: int, lo_hz: float, hi_hz: float) -> np.ndarray:
    freqs = np.fft.rfftfreq(n, 1.0 / RATE)
    spec = np.fft.rfft(rng.normal(size=n))
    filt = 1.0 / np.sqrt((1.0 + (lo_hz / np.maximum(freqs, 0.5)) ** 4) * (1.0 + (freqs / max(hi_hz, lo_hz + 10.0)) ** 4))
    spec *= filt
    spec[0] = 0.0
    out = np.fft.irfft(spec, n)
    std = float(np.std(out))
    return (out / max(std, 1e-8)).astype(np.float64)


def save_wav(path: pathlib.Path, samples: np.ndarray, peak: float = 0.92) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    # Soft saturation + peak normalization so glass transients punch cleanly without digital clipping
    m = float(np.max(np.abs(samples)))
    if m > 1e-8:
        samples = samples / m
    samples = np.tanh(samples * 1.35)
    samples = samples / max(float(np.max(np.abs(samples))), 1e-8) * peak
    pcm = np.clip(np.round(samples * 32767.0), -32767, 32767).astype("<i2")
    with wave.open(str(path), "wb") as wf:
        wf.setnchannels(1)
        wf.setsampwidth(2)
        wf.setframerate(RATE)
        wf.writeframes(pcm.tobytes())
    print(f"Wrote {path.name} ({len(pcm) / RATE:.2f}s)")


def synth_pod_breach(rng: np.random.Generator) -> np.ndarray:
    dur = 1.75
    n = int(dur * RATE)
    t = np.arange(n, dtype=np.float64) / RATE
    y = np.zeros(n, dtype=np.float64)

    def add_slice(at_sec: float, length_sec: float, sig: np.ndarray) -> None:
        i0 = int(at_sec * RATE)
        if i0 >= n:
            return
        m = min(len(sig), n - i0)
        if m > 0:
            y[i0 : i0 + m] += sig[:m]

    # 1. Initial high-pressure glass stress crack (0.00 - 0.06s) followed by main cylinder rupture (0.045s)
    for crack_t, amp, base_f in ((0.002, 0.45, 2100.0), (0.024, 0.55, 2650.0)):
        cn = int(0.05 * RATE)
        ct = np.arange(cn) / RATE
        c_sig = amp * np.exp(-ct * 95.0) * (
            0.7 * bandpass_noise(rng, cn, 1600.0, 8500.0)
            + 0.4 * np.sin(math.tau * base_f * ct + 2.5 * np.sin(math.tau * 410.0 * ct))
        )
        add_slice(crack_t, 0.05, c_sig)

    # 2. Main pressurized tempered-glass explosion & low containment thump at t = 0.045s
    bn = int(1.45 * RATE)
    bt = np.arange(bn) / RATE
    thump_phase = math.tau * (128.0 * bt - 34.0 * bt * bt)
    thump = 0.88 * (1.0 - np.exp(-bt * 900.0)) * np.exp(-bt * 9.5) * np.sin(thump_phase)
    glass_blast = 1.05 * (1.0 - np.exp(-bt * 1600.0)) * np.exp(-bt * 11.5) * bandpass_noise(rng, bn, 1400.0, 11500.0)
    # Inharmonic resonant thick glass cylinder modes
    glass_modes = np.zeros(bn, dtype=np.float64)
    for freq, dec, w in (
        (1180.0, 11.0, 0.24),
        (1795.0, 13.5, 0.22),
        (2640.0, 16.0, 0.20),
        (3710.0, 19.0, 0.18),
        (5180.0, 23.0, 0.15),
        (6890.0, 28.0, 0.12),
    ):
        glass_modes += w * np.exp(-bt * dec) * np.sin(math.tau * freq * bt + rng.uniform(0, math.tau))
    add_slice(0.045, 1.45, thump + glass_blast + glass_modes)

    # 3. Cascading shower of individual crystalline glass shards tinkling & bouncing on steel deck (0.10 - 1.65s)
    for _ in range(54):
        st = float(rng.uniform(0.09, 1.48))
        sd = float(rng.uniform(0.055, 0.16))
        sn = int(sd * RATE)
        xt = np.arange(sn) / RATE
        f0 = float(rng.uniform(2400.0, 8800.0))
        amp = float(rng.uniform(0.06, 0.24)) * math.exp(-max(0.0, st - 0.12) * 1.35)
        shard = amp * (1.0 - np.exp(-xt * 1800.0)) * (
            0.55 * np.exp(-xt * 28.0) * np.sin(math.tau * f0 * xt)
            + 0.35 * np.exp(-xt * 36.0) * np.sin(math.tau * f0 * 1.537 * xt + 0.7)
            + 0.25 * np.exp(-xt * 44.0) * np.sin(math.tau * f0 * 2.31 * xt + 1.4)
            + 0.30 * np.exp(-xt * 140.0) * bandpass_noise(rng, sn, 3200.0, 12000.0)
        )
        add_slice(st, sd, shard)

    # 4. Heavy pressurized bio-fluid surge & wet splash sloshing across walkway (0.08 - 1.40s)
    fn = int(1.35 * RATE)
    ft = np.arange(fn) / RATE
    lfo = 0.55 + 0.45 * np.sin(math.tau * (9.5 * ft + 1.8 * np.sin(math.tau * 2.3 * ft)))
    gush_env = (1.0 - np.exp(-ft * 34.0)) * np.exp(-ft * 2.6)
    gush = 0.62 * gush_env * (
        0.65 * bandpass_noise(rng, fn, 240.0, 1450.0) * lfo
        + 0.45 * bandpass_noise(rng, fn, 1100.0, 4200.0) * (1.0 - 0.35 * lfo)
    )
    add_slice(0.08, 1.35, gush)

    # Bubble bursts / wet droplets hitting metal grating
    for _ in range(28):
        bt0 = float(rng.uniform(0.14, 1.30))
        bd = 0.045
        bn2 = int(bd * RATE)
        xt = np.arange(bn2) / RATE
        bf = float(rng.uniform(420.0, 1450.0))
        bloop = float(rng.uniform(0.04, 0.11)) * np.exp(-xt * 55.0) * np.sin(
            math.tau * (bf * xt + 480.0 * xt * xt)
        )
        add_slice(bt0, bd, bloop)

    # 5. Pressurized pneumatic seal hiss & brief containment alarm double-chirp
    hn = int(0.85 * RATE)
    ht = np.arange(hn) / RATE
    hiss = 0.24 * (1.0 - np.exp(-ht * 80.0)) * np.exp(-ht * 4.2) * bandpass_noise(rng, hn, 3800.0, 11000.0)
    add_slice(0.06, 0.85, hiss)

    for chirp_t in (0.18, 0.42):
        kn = int(0.16 * RATE)
        kt = np.arange(kn) / RATE
        klaxon = 0.14 * np.exp(-kt * 8.0) * (1.0 - np.exp(-kt * 120.0)) * (
            np.sin(math.tau * (940.0 * kt - 140.0 * kt * kt))
            + 0.45 * np.sin(math.tau * 2.0 * (940.0 * kt - 140.0 * kt * kt))
        )
        add_slice(chirp_t, 0.16, klaxon)

    return y


def synth_mutant_voice(
    rng: np.random.Generator,
    *,
    dur: float,
    f_start: float,
    f_peak: float,
    f_end: float,
    fm_ratio: float,
    fm_index: float,
    rasp_hz: float,
    breath_gain: float,
    snarls: int = 0,
    bite_snap: bool = False,
) -> np.ndarray:
    n = int(dur * RATE)
    t = np.arange(n, dtype=np.float64) / RATE
    u = t / max(dur, 1e-4)

    # Pitch contour: guttural mutant surge to peak, then heavy growling fall
    rise = np.clip(u / 0.24, 0.0, 1.0)
    fall = np.clip((u - 0.24) / 0.76, 0.0, 1.0)
    f0 = np.where(u < 0.24, f_start + (f_peak - f_start) * (rise ** 0.75), f_peak + (f_end - f_peak) * (fall ** 1.10))
    # Coarse vocal-cord rumble & wet throat rattle
    f0 *= 1.0 + 0.055 * np.sin(math.tau * rasp_hz * t) + 0.028 * np.sin(math.tau * (rasp_hz * 2.13) * t)

    phase0 = np.cumsum(math.tau * f0 / RATE)
    phase_mod = np.cumsum(math.tau * (f0 * fm_ratio) / RATE)
    env = (1.0 - np.exp(-t * 75.0)) * ((1.0 - u) ** 0.70) * np.exp(-u * 1.15)

    # Guttural chest roar + distorted throat formant + heavy sub-octave beast growl
    carrier1 = np.tanh(1.5 * np.sin(phase0 + fm_index * env * np.sin(phase_mod)))
    carrier2 = 0.55 * np.sin(phase0 * 1.85 + (fm_index * 0.7) * np.sin(phase_mod * 1.25))
    sub_growl = 0.78 * np.sin(phase0 * 0.5 + 0.9 * np.sin(math.tau * rasp_hz * 0.5 * t))

    flutter = 0.55 + 0.45 * np.sin(math.tau * rasp_hz * t)
    breath = breath_gain * flutter * bandpass_noise(rng, n, max(160.0, f_end * 0.9), min(6800.0, f_peak * 3.8))
    wet_throat = 0.46 * bandpass_noise(rng, n, 150.0, 1150.0) * (0.5 + 0.5 * np.sin(math.tau * (rasp_hz * 1.22) * t))

    y = env * (carrier1 + carrier2 + sub_growl + breath + wet_throat)

    # Wet guttural snarl bursts
    for _ in range(snarls):
        ct = float(rng.uniform(0.04, dur * 0.76))
        cn = int(0.032 * RATE)
        i0 = int(ct * RATE)
        if i0 + cn < n:
            xt = np.arange(cn) / RATE
            cf = float(rng.uniform(320.0, 1150.0))
            y[i0 : i0 + cn] += 0.30 * np.exp(-xt * 115.0) * np.sin(math.tau * cf * xt)

    # Heavy bone-fang jaw crunch & claw slash on attack
    if bite_snap:
        sn = int(0.10 * RATE)
        i0 = min(n - sn - 1, int(0.035 * RATE))
        if i0 >= 0 and sn > 0:
            xt = np.arange(sn) / RATE
            snap = 0.95 * (1.0 - np.exp(-xt * 1800.0)) * np.exp(-xt * 42.0) * (
                0.60 * bandpass_noise(rng, sn, 450.0, 5200.0)
                + 0.65 * np.sin(math.tau * (310.0 * xt - 980.0 * xt * xt))
            )
            y[i0 : i0 + sn] += snap

    return y


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=pathlib.Path)
    out_dir = parser.parse_args().output
    rng = np.random.default_rng(20261217)

    save_wav(out_dir / "pod_breach.wav", synth_pod_breach(rng), peak=0.95)

    # Mature Brute Mutant A-07 (deep guttural chest roar & wet mutant growl)
    save_wav(
        out_dir / "a07_sight.wav",
        synth_mutant_voice(
            rng, dur=1.08, f_start=135.0, f_peak=340.0, f_end=110.0,
            fm_ratio=1.32, fm_index=2.4, rasp_hz=24.0, breath_gain=0.52, snarls=4,
        ),
    )
    save_wav(
        out_dir / "a07_attack.wav",
        synth_mutant_voice(
            rng, dur=0.60, f_start=165.0, f_peak=410.0, f_end=120.0,
            fm_ratio=1.40, fm_index=2.7, rasp_hz=29.0, breath_gain=0.58, snarls=3, bite_snap=True,
        ),
    )
    save_wav(
        out_dir / "a07_pain.wav",
        synth_mutant_voice(
            rng, dur=0.54, f_start=230.0, f_peak=490.0, f_end=165.0,
            fm_ratio=1.48, fm_index=2.9, rasp_hz=34.0, breath_gain=0.62, snarls=2,
        ),
    )
    save_wav(
        out_dir / "a07_death.wav",
        synth_mutant_voice(
            rng, dur=1.24, f_start=260.0, f_peak=380.0, f_end=78.0,
            fm_ratio=1.28, fm_index=3.0, rasp_hz=19.0, breath_gain=0.64, snarls=5,
        ),
    )

    # Juvenile Feral Ghoul Mutant A-08 (raspy higher feral snarl & screech)
    save_wav(
        out_dir / "a08_sight.wav",
        synth_mutant_voice(
            rng, dur=0.90, f_start=290.0, f_peak=760.0, f_end=240.0,
            fm_ratio=1.38, fm_index=2.3, rasp_hz=38.0, breath_gain=0.50, snarls=5,
        ),
    )
    save_wav(
        out_dir / "a08_attack.wav",
        synth_mutant_voice(
            rng, dur=0.50, f_start=340.0, f_peak=860.0, f_end=220.0,
            fm_ratio=1.46, fm_index=2.5, rasp_hz=44.0, breath_gain=0.55, snarls=3, bite_snap=True,
        ),
    )
    save_wav(
        out_dir / "a08_pain.wav",
        synth_mutant_voice(
            rng, dur=0.46, f_start=440.0, f_peak=980.0, f_end=310.0,
            fm_ratio=1.52, fm_index=2.7, rasp_hz=48.0, breath_gain=0.60, snarls=2,
        ),
    )
    save_wav(
        out_dir / "a08_death.wav",
        synth_mutant_voice(
            rng, dur=1.00, f_start=520.0, f_peak=780.0, f_end=135.0,
            fm_ratio=1.34, fm_index=2.8, rasp_hz=28.0, breath_gain=0.62, snarls=4,
        ),
    )


if __name__ == "__main__":
    main()
