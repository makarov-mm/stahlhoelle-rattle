"""Render the menu and nine level loops from oscillators and noise. Requires NumPy and SoundFile."""

import argparse
from pathlib import Path

import numpy as np
import soundfile as sf

RATE = 44100
TAU = np.pi * 2
BARS = 32

# Name, tempo, MIDI tonic, eight two-bar bass steps, bell motif, kick and metal hits
# (sixteenth-note grid), drive, bell overtone ratio. Dots are rests.
SCORE = [
    ("Cold Start", 76, 26, (0, 0, 3, 1, 0, -2, -4, 1), (12, 19, 13, 12, 7), "X.....o...X.....", 0.31, 2.71),
    (
        "Pressure Lock",
        100,
        28,
        (0, 0, 0, 5, 3, 1, -2, -2),
        (7, 12, 10, 15, 13),
        "X..X..o.X...o.X.",
        0.61,
        3.04,
    ),
    ("Slag Rain", 118, 24, (0, 3, 0, 6, 0, 3, 1, 1), (6, 12, 7, 3), "X.o.X.X.o.X.oo..", 0.96, 2.37),
    ("Votive", 70, 29, (0, -5, -2, -4, 0, 0, 1, -5), (19, 20, 15, 12, 7, 8), "X.......X...o...", 0.33, 2.01),
    (
        "White Fracture",
        86,
        31,
        (0, -4, 0, -4, -7, -5, -2, -2),
        (24, 19, 14, 15, 10),
        "X.....o....X..o.",
        0.22,
        4.07,
    ),
    (
        "Apogee",
        110,
        30,
        (0, 0, -3, -3, 2, 0, -5, -7),
        (0, 12, 7, 14, 7, 15, 10),
        "X..o..X.X..o..X.",
        0.57,
        3.97,
    ),
    ("Black Furnace", 132, 25, (0, 1, 0, -1, 0, 6, 5, 1), (0, 6, 1, 7, 6), "X.X.o..XX.X.o.X.", 1.0, 1.48),
    (
        "Undertank",
        82,
        27,
        (0, -2, 3, 0, 5, 3, -2, 1),
        (12, 15, 19, 20, 10, 7),
        "X...o..X..o.....",
        0.41,
        2.55,
    ),
    (
        "Index of Ash",
        92,
        28,
        (0, 3, 7, 6, 0, 3, -4, -5),
        (15, 14, 7, 12, 19, 13),
        "X..o....X....o..",
        0.38,
        5.13,
    ),
    (
        "The Last Gate",
        124,
        26,
        (0, 0, 1, 3, 5, 1, -5, -2),
        (12, 7, 13, 15, 24, 19, 6),
        "X.XXo.X.X..Xo.X.",
        0.86,
        2.94,
    ),
]


def hz(note):
    return 440 * 2 ** ((note - 69) / 12)


def render(index, target):
    title, bpm, root, progression, motif, rhythm, drive, ratio = SCORE[index]
    rng = np.random.default_rng(815 + index)
    bar = round(240 * RATE / bpm)
    mix = np.zeros((BARS * bar, 2), dtype=np.float32)

    def play(position, waveform, pan=0):
        # Wrap every note tail into the start of the loop, including the slow pads.
        start = round(position * bar) % len(mix)
        n = min(len(waveform), len(mix) - start)
        stereo = waveform[:, None] * np.sqrt([1 - pan, 1 + pan])
        mix[start : start + n] += stereo[:n]
        mix[: len(waveform) - n] += stereo[n:]

    def clock(bars):
        return np.arange(round(bars * bar)) / RATE

    t = clock(0.32)
    kick = np.sin(TAU * (hz(root + 4) * t - 2.6 * np.exp(-43 * t))) * np.exp(-10 * t)
    strike = sum(np.sin(TAU * f * t) for f in (193, 371, 503 * ratio, 1823))
    strike = (0.14 * strike + 0.24 * rng.normal(size=t.size)) * np.exp(-17 * t)
    attack = np.minimum(t / 0.0015, 1)
    kick *= attack
    strike *= attack
    bass = clock(0.19)
    pad = clock(3)
    bell = clock(2)
    for i in range(BARS):
        note = root + progression[i // 2 % len(progression)]
        energy = (0.28, 0.62, 0.83, 0.56, 0.19, 0.74, 1.0, 0.48)[i // 4]
        if i % 2 == 0:
            window = np.maximum(0, np.sin(np.pi * pad / pad[-1])) ** 1.6
            chord = (0, 12, 19, 26 if i % 8 == 4 else 27)
            for j, offset in enumerate(chord):
                phase = TAU * hz(note + offset) * pad
                depth = (0.25 + drive * energy) * (1 + 0.6 * np.sin(2.4 * pad + j))
                wave = np.sin(phase + depth * np.sin(phase * 2.003))
                wave += 0.62 * np.sin(phase * 0.997 + 0.4 * np.sin(3.1 * pad))
                play(i - 0.48, window * wave * (0.4, 0.21, 0.16, 0.08)[j], (0, -0.36, 0.44, -0.62)[j])
        for step, hit in enumerate(rhythm):
            position = i + step / 16
            if hit == "X" and (step == 0 or rng.random() < energy + 0.1):
                play(position, kick * drive * (0.48 + energy))
            if hit == "o" and energy > 0.35:
                play(position, strike * drive * energy, rng.uniform(-0.6, 0.6))
            if step % 2 == 0 and rng.random() < energy * drive:
                phase = TAU * hz(note + (7 if step == 14 else 0)) * bass
                shape = (1 - np.exp(-250 * bass)) * np.exp(-18 * bass)
                grit = np.sin(phase + 2.7 * drive * np.exp(-16 * bass) * np.sin(phase))
                play(position, shape * grit * 0.57)
        for beat in (0, 0.375, 0.75):
            if rng.random() > (0.65 if i % 8 >= 4 else 0.18):
                continue
            degree = motif[(i + int(beat * 8)) % len(motif)]
            phase = TAU * hz(root + 24 + degree) * bell
            attack = 1 - np.exp(-90 * bell)
            chime = np.sin(phase + 1.9 * np.exp(-3 * bell) * np.sin(ratio * phase))
            play(i + beat, attack * chime * np.exp(-2.2 * bell) * 0.17, rng.uniform(-0.8, 0.8))

    # Cross-channel reflections with tempo-synced repeats.
    for delay, gain in ((0.023, 0.16), (0.071, 0.14), (0.375, 0.25), (0.75, 0.17)):
        mix += np.roll(mix[:, ::-1], round(delay * bar), axis=0) * gain
    mix = np.tanh(mix * 1.15)
    # Leave a short guard at the decoder seek point to avoid a click on repeat.
    mix = np.roll(mix, bar // 32, axis=0)
    fade = np.sin(np.linspace(0, np.pi / 2, RATE // 80))[:, None] ** 2
    mix[: len(fade)] *= fade
    mix[-len(fade) :] *= fade[::-1]
    mix *= 0.137 / np.sqrt(np.mean(mix**2))
    path = target / f"track{index + 2:02}.ogg"
    with sf.SoundFile(path, "w", RATE, 2, subtype="VORBIS") as stream:
        for start in range(0, len(mix), 4096):
            stream.write(mix[start : start + 4096])
    decoded, rate = sf.read(path, dtype="float32")
    rms = np.sqrt(np.mean(decoded**2))
    if (
        rate != RATE
        or decoded.shape != mix.shape
        or not (0.13 < rms < 0.15 and np.max(np.abs(decoded)) < 0.99)
    ):
        raise ValueError(f"Bad encode for {title}")
    if np.max(np.abs(decoded[-1] - decoded[0])) > 0.015:
        raise ValueError(f"Discontinuity at loop boundary for {title}")
    print(path, title, round(len(mix) / RATE, 1), "seconds", flush=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    folder = parser.parse_args().output
    folder.mkdir(parents=True, exist_ok=True)
    for track in range(len(SCORE)):
        render(track, folder)
