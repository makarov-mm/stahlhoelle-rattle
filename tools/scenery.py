"""Synthesize the 13 mono scenery loops from scratch. Run with an output directory."""

import argparse
import pathlib
import wave

import numpy as np

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("output", type=pathlib.Path)
output = parser.parse_args().output
output.mkdir(parents=True, exist_ok=True)

rng = np.random.default_rng(7441)
R = 22050
S = np.sin
P = np.pi * 2
E = np.exp
U = rng.uniform


def scene(sec):
    global t, N, dur, y
    dur = sec
    N = R * sec
    t = np.arange(N) / R
    y = np.zeros(N)


def tone(hz, mod=0):
    return S(P * (round(hz * dur) / dur) * t + mod)


def noise(n, lo, hi):
    f = np.fft.rfftfreq(n, 1 / R)
    a = np.fft.rfft(rng.normal(size=n))
    a *= 1 / np.sqrt((1 + (lo / (f + 0.1)) ** 6) * (1 + (f / hi) ** 6))
    a[0] = 0
    z = np.fft.irfft(a, n)
    return z / np.std(z)


def bed(lo, hi):
    return noise(N, lo, hi)


def swell(hz):
    return 0.5 + 0.5 * tone(hz, U(0, 6))


def add(at, d, fn):
    n = int(d * R)
    x = np.arange(n) / R
    a = fn(x)
    a *= np.minimum(1, (d - x) / min(0.03, d * 0.2))
    y[(int(at * R) + np.arange(n)) % N] += a


def impact(at, hz, vol, decay=0.18, bright=1):
    freqs = [1, 1.492, 2.079, 2.777, 3.98, 5.331]
    add(
        at,
        decay * 5,
        lambda x: (
            vol
            * (1 - E(-1800 * x))
            * (
                sum(
                    (0.59**i) * S(P * hz * f * x) * E(-(1 + i * 0.36) * x / decay)
                    for i, f in enumerate(freqs)
                    if f * hz < 9100
                )
                + 0.38 * bright * noise(len(x), 800, 6000) * E(-230 * x)
            )
        ),
    )


def puff(at, vol, lo, hi, length, attack=0.03):
    add(at, length * 5, lambda x: vol * noise(len(x), lo, hi) * E(-x / length) * (1 - E(-x / attack)))


def bubbles(amount, hz, gain):
    for i in range(amount):
        at = U(0, dur)
        for j in range(rng.integers(2, 7)):
            f = hz * U(0.45, 2.35)
            d = U(0.014, 0.046) * (hz / f) ** 0.45
            a = gain * U(0.28, 1) * (hz / f) ** 0.48
            bend = U(0.09, 0.34)
            add(
                at,
                d * 5,
                lambda x, a=a, d=d, f=f, bend=bend: (
                    a
                    * (1 - E(-x * 550))
                    * E(-x / d)
                    * (
                        S(P * f * x * (1 + 0.5 * bend * x / d))
                        + 0.22 * S(P * f * 2.03 * x * (1 + 0.5 * bend * x / d))
                        + 0.17 * noise(len(x), 290, 1900)
                    )
                ),
            )
            at += U(0.026, 0.126)


def creak(at, f, gain, d):
    def voice(x):
        h = f * (
            1 + 0.115 * S(P * x / d) + 0.035 * S(39 * x) + 0.021 * S(73 * x) + 0.017 * noise(len(x), 9, 90)
        )
        a = np.cumsum(h) * P / R
        stick = (0.6 + 0.4 * S(2.4 * a / f * 16 + 0.8 * S(80 * x))) ** 2
        env = S(np.pi * x / d) ** 0.8
        return (
            gain
            * env
            * stick
            * (0.5 * S(a) + 0.21 * S(a * 2.01) + 0.18 * S(a * 3.13) + 0.18 * noise(len(x), f, 2100))
        )

    add(at, d, voice)


def clink(at, f, gain):
    for j in range(rng.integers(2, 6)):
        impact(at, U(0.8, 1.28) * f, gain * U(0.33, 1), U(0.04, 0.17))
        at += U(0.02, 0.1)


def save(name, rms=0.072, echo=0.2, tail=0.21, lp=8200):
    global y
    # circular late field and early reflections
    h = noise(N, 140, 3600) * E(-t / tail) * np.minimum(1, t / 0.045)
    h /= np.linalg.norm(h)
    h[0] = 1 / echo
    for d, g in [(0.031, 0.37), (0.057, 0.29), (0.121, -0.21)]:
        h[int(d * R)] += g
    f = np.fft.rfftfreq(N, 1 / R)
    y = np.fft.irfft(
        np.fft.rfft(y) * np.fft.rfft(h) * echo / np.sqrt((1 + (f / lp) ** 8) * (1 + (34 / (f + 0.1)) ** 8)), N
    )
    y = 0.82 * np.tanh(y / np.std(y) * rms / 0.82)
    print(name, round(np.std(y), 3), round(np.max(abs(y)), 3))
    with wave.open(str(output / (name + ".wav")), "wb") as w:
        w.setparams((1, 2, R, N, "NONE", "NONE"))
        w.writeframes((y * 32767).astype("<i2").tobytes())


for mature in [True, False]:
    scene(8 if mature else 10)
    y += 0.043 * bed(65, 195) + 0.018 * bed(250, 980) + 0.036 * tone(57 if mature else 61, 0.19 * tone(0.75))
    y += 0.037 * bed(115, 370) * swell(0.375)
    bubbles(28 if mature else 37, 390 if mature else 550, 0.47)
    for i in range(7):
        puff(U(0, dur), 0.08, 155, 520, 0.22)
    save("incubator-a" if mature else "incubator-b", 0.062, 0.17, 0.13, 3600)
scene(8)
y += 0.044 * tone(99.75, 0.16 * tone(2)) + 0.021 * bed(610, 2400) + 0.028 * bed(100, 400)
for i in range(4):
    add(i * 2 + 0.303, 0.168, lambda x: 0.57 * S(P * 884 * x) * np.minimum(1, x / 0.005) * E(-x * 12))
    impact(i * 2 + 0.472, 520, 0.16, 0.026)
for i in [1.32, 4.87, 5.17, 7.63]:
    impact(i, 1310, 0.18, 0.048)
save("monitor", 0.041, 0.19, 0.125)
scene(10)
y += bed(72, 127) * 0.072 + tone(62, 0.3 * tone(1.6)) * 0.046
for at in [0.4, 2.91, 6.45, 8.52]:
    puff(at, 0.17, 90, 520, 0.46, 0.18)
    add(
        at,
        0.94,
        lambda x: (
            (
                0.23 * S(P * (82 * x + 41 * x * x - 25 * x**3))
                + 0.09 * S(P * (164 * x + 82 * x * x - 50 * x**3))
            )
            * S(np.pi * x / 0.94) ** 2
        ),
    )
    bubbles(1, 270, 0.16)
    creak(at + 0.34, U(185, 255), 0.11, 0.22)
save("observer", 0.061, 0.27, 0.25, 2300)
scene(8)
y += 0.18 * bed(47, 159) + 0.083 * bed(185, 590) + 0.044 * bed(950, 4100) * (0.62 + swell(1.25) * 0.37)
for i in range(125):
    puff(U(0, 8), U(0.15, 0.55), 890, 4520, U(0.004, 0.033), 0.0008)
for i in [1.28, 3.72, 7.31]:
    puff(i, 0.26, 670, 5500, 0.27, 0.03)
save("foundry", 0.081, 0.18, 0.24)
scene(10)
y += 0.024 * bed(68, 177) + 0.018 * bed(195, 540)
for i in range(4):
    at = i * 2.5 + 0.81
    creak(at, U(255, 333), 0.46, 0.75)
    clink(at + 0.45, 865, 0.18)
    impact(at + 0.48, 138, 0.37, 0.31)
save("scales", 0.059, 0.44, 0.49)
scene(12)
y += 0.11 * bed(90, 330) + (0.13 * bed(350, 820) + 0.043 * bed(960, 3000)) * (0.18 + 0.82 * swell(0.25))
y += 0.066 * tone(476, 14 * tone(0.25)) * (swell(0.1667) ** 3)
for i in [0.65, 4.84, 8.45, 9.97]:
    for j in range(6):
        at = i + U(0, 0.27)
        puff(at, 0.44, 550, 6000, 0.011, 0.00045)
        impact(at, U(440, 1700), U(0.09, 0.31), 0.088)
    puff(i + 0.12, 0.41, 60, 130, 0.18)
save("ice", 0.058, 0.42, 0.33)
scene(10)
y += 0.074 * bed(46, 125) + 0.042 * tone(91, 0.6 * tone(0.4)) + 0.029 * bed(280, 510)
for a in [0.46, 3.81, 7.2]:
    puff(a, 0.28, 650, 3300, 0.14, 0.012)
    for j in range(10):
        puff(a + U(0.012, 0.98), 0.17, 590, 2720, 0.024, 0.002)
    for j in range(2):
        add(
            a + 0.17 + j * 0.21,
            0.119,
            lambda x, j=j: 0.17 * S(P * (1210 - 200 * j) * x) * S(np.pi * x / 0.119),
        )
    impact(a + 1.6, 97, 0.32, 0.28)
save("orbit", 0.054, 0.16, 0.24, 3800)
scene(8)
y += 0.044 * bed(39, 92)
# systole and second closure at 0.128 and 0.344 s (animation peaks).
for i in range(10):
    for delay, f, v, decay in [(0.102, 51, 1.35, 0.055), (0.326, 64, 0.93, 0.042)]:
        at = i * 0.8 + delay

        def body(x, f=f, v=v, decay=decay):
            p = P * f * (x + 0.024 * (1 - E(-47 * x)))
            return (
                v
                * (1 - E(-128 * x))
                * E(-x / decay)
                * (S(p) + 0.48 * S(2.07 * p) + 0.19 * S(3.13 * p) + 0.56 * noise(len(x), 60, 185))
            )

        add(at, 0.32, body)
        puff(at + 0.026, 0.13, 130, 440, 0.064)
        puff(at + 0.095, 0.049, 54, 143, 0.14)
save("heart", 0.134, 0.25, 0.185, 1050)
scene(12)
y += 0.017 * bed(80, 260)
for at in [0.53, 2.85, 5.25, 8.52, 10.05]:
    creak(at, U(145, 207), 0.53, U(0.39, 0.91))
    clink(at + 0.29, 679, 0.24)
    clink(at + 0.47, 1205, 0.1)
    impact(at + 0.3, 98, 0.24, 0.14)
save("chains", 0.049, 0.5, 0.5, 4800)
scene(12)
y += 0.111 * bed(41, 180) + 0.027 * bed(240, 830)
bubbles(37, 267, 0.46)
for at in [0.3, 5.55, 9.21]:
    puff(at, 0.17, 78, 230, 0.51, 0.19)
    add(at, 1.76, lambda x: 0.28 * S(P * (103 * x - 17 * x * x) + 0.3 * S(41 * x)) * S(np.pi * x / 1.76) ** 2)
save("reservoir", 0.076, 0.28, 0.28, 1800)
scene(12)
y += 0.071 * bed(60, 185) + 0.023 * bed(220, 520) + 0.059 * tone(138, 0.43 * tone(0.75))
for a in [0.49, 2.85, 5.6, 9.36]:
    for j in range(7):
        puff(a + j * 0.081, U(0.06, 0.22), 890, 4800, 0.062, 0.015)
    puff(a + 0.14, 0.12, 280, 690, 0.26, 0.082)
    impact(a + 0.59, 173, 0.28, 0.06)
    for f in [387, 695, 2240]:
        puff(a + 0.64, 0.063, f, f * 1.14, 0.42, 0.23)
save("archive", 0.052, 0.39, 0.39)
scene(12)
y += 0.036 * bed(52, 147)
for f in [55, 82.5, 110, 110.3, 164.6, 222]:
    y += 0.072 * tone(f, 0.34 * tone(0.25)) * swell(U(0.081, 0.3))
for a, f in [(0.2, 327), (4.9, 245), (8.64, 163.5)]:
    impact(a, f, 0.15, 1.37, 0.03)
for i in range(94):
    puff(U(0, dur), U(0.04, 0.21), 450, 4100, U(0.005, 0.024), 0.0008)
save("crown", 0.065, 0.51, 0.66)
