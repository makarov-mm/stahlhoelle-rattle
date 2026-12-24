#pragma once
// Vectors, quaternions, noise and small helpers shared by the whole generator.
// Authoring space: +X is the character's left, +Y up, +Z forward, in metres.

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <functional>
#include <thread>
#include <vector>

constexpr float kPi = 3.14159265358979f, kTau = 2 * kPi;

struct V2 {
    float x{}, y{};
};
constexpr V2 operator+(V2 a, V2 b) { return {a.x + b.x, a.y + b.y}; }
constexpr V2 operator-(V2 a, V2 b) { return {a.x - b.x, a.y - b.y}; }
constexpr V2 operator*(V2 a, float s) { return {a.x * s, a.y * s}; }
constexpr float dot(V2 a, V2 b) { return a.x * b.x + a.y * b.y; }
inline float length(V2 a) { return std::sqrt(dot(a, a)); }

struct V3 {
    float x{}, y{}, z{};
    float &operator[](int i) { return i == 0 ? x : i == 1 ? y : z; }
    float operator[](int i) const { return i == 0 ? x : i == 1 ? y : z; }
};
constexpr V3 operator+(V3 a, V3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
constexpr V3 operator-(V3 a, V3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
constexpr V3 operator-(V3 a) { return {-a.x, -a.y, -a.z}; }
constexpr V3 operator*(V3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }
constexpr V3 operator*(float s, V3 a) { return a * s; }
constexpr V3 operator*(V3 a, V3 b) { return {a.x * b.x, a.y * b.y, a.z * b.z}; }
constexpr V3 operator/(V3 a, V3 b) { return {a.x / b.x, a.y / b.y, a.z / b.z}; }
constexpr V3 &operator+=(V3 &a, V3 b) { return a = a + b; }
constexpr float dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
constexpr V3 cross(V3 a, V3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline float length(V3 a) { return std::sqrt(dot(a, a)); }
inline V3 normalize(V3 a) {
    const float l = length(a);
    return l > 1e-12f ? a * (1 / l) : V3{0, 1, 0};
}
inline V3 abs3(V3 a) { return {std::fabs(a.x), std::fabs(a.y), std::fabs(a.z)}; }
constexpr V3 min3(V3 a, V3 b) { return {std::min(a.x, b.x), std::min(a.y, b.y), std::min(a.z, b.z)}; }
constexpr V3 max3(V3 a, V3 b) { return {std::max(a.x, b.x), std::max(a.y, b.y), std::max(a.z, b.z)}; }
constexpr float maxOf(V3 a) { return std::max(a.x, std::max(a.y, a.z)); }

constexpr float clamp01(float x) { return x < 0 ? 0 : x > 1 ? 1 : x; }
constexpr float mix(float a, float b, float t) { return a + (b - a) * t; }
constexpr V3 mix(V3 a, V3 b, float t) { return a + (b - a) * t; }
constexpr V3 mirror(V3 a) { return {-a.x, a.y, a.z}; }
constexpr float sq(float x) { return x * x; }
// 0 below `a`, 1 above `b`; `a` may be the larger one.
constexpr float smooth(float a, float b, float x) {
    const float t = clamp01((x - a) / (b - a));
    return t * t * (3 - 2 * t);
}
// 1 within `width` of zero, fading to 0 over `soft`.
inline float band(float x, float width, float soft) { return 1 - smooth(width, width + soft, std::fabs(x)); }
inline V3 hex(unsigned rgb) { // sRGB as painted, returned linear
    const auto f = [](unsigned c) { return std::pow(float(c) / 255, 2.2f); };
    return {f(rgb >> 16 & 255), f(rgb >> 8 & 255), f(rgb & 255)};
}

// ---- Rotations -------------------------------------------------------------
struct Quat {
    float x{}, y{}, z{}, w = 1;
};
constexpr Quat operator*(Quat a, Quat b) {
    return {a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y, a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
            a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w, a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z};
}
constexpr Quat conj(Quat q) { return {-q.x, -q.y, -q.z, q.w}; }
constexpr V3 rotate(Quat q, V3 v) {
    const V3 u{q.x, q.y, q.z}, t = cross(u, v) * 2;
    return v + t * q.w + cross(u, t);
}
inline Quat normalize(Quat q) {
    const float l = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
    return {q.x / l, q.y / l, q.z / l, q.w / l};
}
inline Quat axisAngle(V3 axis, float a) {
    const V3 n = normalize(axis) * std::sin(a / 2);
    return {n.x, n.y, n.z, std::cos(a / 2)};
}
// Degrees: pitch about X first (positive leans forward), then roll about Z, then yaw about Y (positive turns left).
inline Quat euler(float pitch, float yaw = 0, float roll = 0) {
    constexpr float d = kPi / 180;
    return axisAngle({0, 1, 0}, yaw * d) * axisAngle({0, 0, 1}, roll * d) * axisAngle({1, 0, 0}, pitch * d);
}
inline Quat slerp(Quat a, Quat b, float t) {
    float c = a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w;
    if (c < 0)
        b = {-b.x, -b.y, -b.z, -b.w}, c = -c;
    float u = 1 - t, v = t;
    if (c < .9995f) {
        const float w = std::acos(c), s = std::sin(w);
        u = std::sin(u * w) / s, v = std::sin(v * w) / s;
    }
    return normalize(Quat{a.x * u + b.x * v, a.y * u + b.y * v, a.z * u + b.z * v, a.w * u + b.w * v});
}
// The rotation with the given orthonormal columns.
inline Quat fromAxes(V3 x, V3 y, V3 z) {
    const float t = x.x + y.y + z.z;
    Quat q;
    if (t > 0) {
        const float s = std::sqrt(t + 1) * 2;
        q = {(y.z - z.y) / s, (z.x - x.z) / s, (x.y - y.x) / s, s / 4};
    } else if (x.x > y.y && x.x > z.z) {
        const float s = std::sqrt(1 + x.x - y.y - z.z) * 2;
        q = {s / 4, (y.x + x.y) / s, (z.x + x.z) / s, (y.z - z.y) / s};
    } else if (y.y > z.z) {
        const float s = std::sqrt(1 + y.y - x.x - z.z) * 2;
        q = {(y.x + x.y) / s, s / 4, (z.y + y.z) / s, (z.x - x.z) / s};
    } else {
        const float s = std::sqrt(1 + z.z - x.x - y.y) * 2;
        q = {(z.x + x.z) / s, (z.y + y.z) / s, s / 4, (x.y - y.x) / s};
    }
    return normalize(q);
}
// The frame whose Y axis is `along` and whose Z axis leans towards `front`.
inline Quat frameOf(V3 along, V3 front) {
    const V3 y = normalize(along);
    V3 z = front - y * dot(front, y);
    if (dot(z, z) < 1e-8f)
        z = std::fabs(y.z) < .9f ? V3{0, 0, 1} - y * y.z : V3{1, 0, 0} - y * y.x;
    z = normalize(z);
    return fromAxes(cross(y, z), y, z);
}
// The shortest turn that takes direction `a` to `b`.
inline Quat turn(V3 a, V3 b) {
    a = normalize(a), b = normalize(b);
    const float d = dot(a, b);
    if (d < -.9999f)
        return axisAngle(std::fabs(a.x) < .9f ? cross(a, {1, 0, 0}) : cross(a, {0, 1, 0}), kPi);
    const V3 c = cross(a, b);
    return normalize(Quat{c.x, c.y, c.z, 1 + d});
}

// ---- Noise -----------------------------------------------------------------
inline std::uint32_t hashInt(std::uint32_t n) {
    n = (n ^ n >> 16) * 0x45d9f3bu;
    n = (n ^ n >> 16) * 0x45d9f3bu;
    return n ^ n >> 16;
}
inline float hash1(int x, int y, int z) {
    return float(hashInt(std::uint32_t(x) * 1597334677u ^ std::uint32_t(y) * 3812015801u ^
                         std::uint32_t(z) * 2798796415u) &
                 0xffffff) /
           16777215.f;
}
// Smooth value noise in 0..1.
inline float noise(V3 p) {
    const float fx = std::floor(p.x), fy = std::floor(p.y), fz = std::floor(p.z);
    const int x = int(fx), y = int(fy), z = int(fz);
    const auto fade = [](float t) { return t * t * t * (t * (t * 6 - 15) + 10); };
    const float u = fade(p.x - fx), v = fade(p.y - fy), w = fade(p.z - fz);
    const auto row = [&](int j, int k) { return mix(hash1(x, y + j, z + k), hash1(x + 1, y + j, z + k), u); };
    return mix(mix(row(0, 0), row(1, 0), v), mix(row(0, 1), row(1, 1), v), w);
}
inline float snoise(V3 p) { return noise(p) * 2 - 1; }
constexpr V3 askew(V3 p) {
    return {.64f * p.x + .60f * p.y - .48f * p.z, -.768f * p.x + .50f * p.y - .40f * p.z, .625f * p.y + .781f * p.z};
} // off the lattice
inline float fbm(V3 p, int octaves = 4) {
    float sum = 0, amp = .5f, norm = 0;
    p = askew(p);
    for (int i = 0; i < octaves; ++i, amp *= .5f, p = V3{p.y, p.z, p.x} * 2.03f + V3{7.1f, 3.7f, 5.3f})
        sum += amp * noise(p), norm += amp;
    return sum / norm;
}
// Sharp ridges in 0..1: veins, cracks, wrinkles.
inline float ridge(V3 p, int octaves = 3) {
    float sum = 0, amp = .5f, norm = 0;
    p = askew(p);
    for (int i = 0; i < octaves; ++i, amp *= .5f, p = V3{p.y, p.z, p.x} * 2.07f + V3{1.7f, 9.2f, 4.1f})
        sum += amp * (1 - std::fabs(snoise(p))), norm += amp;
    return sum / norm;
}
struct Cells {
    float nearest = 9, second = 9, id = 0;
    [[nodiscard]] float border() const { return second - nearest; } // 0 where two cells meet
};
// Distances to the scattered middles of a cellular pattern.
inline Cells cells(V3 p, float jitter = .9f) {
    const int x = int(std::floor(p.x)), y = int(std::floor(p.y)), z = int(std::floor(p.z));
    Cells c;
    for (int k = -1; k <= 1; ++k)
        for (int j = -1; j <= 1; ++j)
            for (int i = -1; i <= 1; ++i) {
                const int a = x + i, b = y + j, e = z + k;
                const V3 q{float(a) + .5f + jitter * (hash1(a, b, e) - .5f),
                           float(b) + .5f + jitter * (hash1(a + 57, b, e) - .5f),
                           float(e) + .5f + jitter * (hash1(a, b + 91, e) - .5f)};
                const float d = length(p - q);
                if (d < c.nearest)
                    c.second = c.nearest, c.nearest = d, c.id = hash1(a, b, e + 133);
                else if (d < c.second)
                    c.second = d;
            }
    return c;
}

struct Bounds {
    V3 lo{1e9f, 1e9f, 1e9f}, hi{-1e9f, -1e9f, -1e9f};
    void add(V3 p) { lo = min3(lo, p), hi = max3(hi, p); }
    [[nodiscard]] V3 size() const { return hi - lo; }
    [[nodiscard]] V3 middle() const { return (lo + hi) * .5f; }
};

// Runs `body(i)` for 0..count-1 on every core, in blocks.
template <typename Body> void parallel(std::size_t count, Body &&body, std::size_t block = 64) {
    std::atomic<std::size_t> next{0};
    const auto work = [&] {
        for (std::size_t at; (at = next.fetch_add(block)) < count;)
            for (std::size_t i = at; i < std::min(count, at + block); ++i)
                body(i);
    };
    std::vector<std::jthread> crew;
    for (unsigned i = 1; i < std::max(1u, std::thread::hardware_concurrency()); ++i)
        crew.emplace_back(work);
    work();
}
