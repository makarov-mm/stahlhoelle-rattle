#pragma once
// Signed distance fields: shapes, the ways to join them and the frames to place them in.

#include "maths.h"

#include <initializer_list>
#include <span>

// ---- Joining ---------------------------------------------------------------
// Rounded union, intersection and cut: `k` is the size of the fillet.
inline float blend(float a, float b, float k) {
    const float h = std::max(k - std::fabs(a - b), 0.f) / k;
    return std::min(a, b) - h * h * k * .25f;
}
inline float carve(float a, float b, float k) { return -blend(-a, b, k); } // `a` without `b`
inline float both(float a, float b, float k) { return -blend(-a, -b, k); }
// Union and intersection with a flat 45-degree chamfer, the look of machined parts.
inline float chamferBoth(float a, float b, float k) { return std::max(std::max(a, b), (a + b + k) * .70710678f); }
inline float chamferCut(float a, float b, float k) { return chamferBoth(a, -b, k); }
// Shallow detail exists for the baked maps only: while a mesh is cut from the fields, this is false.
inline bool fine = true;
// A groove of the given width and depth along the zero line of `line`, cut into surface `d`.
inline float groove(float d, float line, float width, float depth) {
    return fine ? std::max(d, std::min(width - std::fabs(line), d + depth)) : d;
}
// Slots, recesses and other shallow cuts of shape `cut`.
inline float sink(float d, float cut) { return fine ? std::max(d, -cut) : d; }
// A raised rib along the zero line of `line`.
inline float rib(float d, float line, float width, float height) {
    return fine ? d - height * (1 - smooth(width * .55f, width, std::fabs(line))) : d;
}
inline float shell(float d, float thickness) { return std::fabs(d) - thickness; }

// ---- Shapes ----------------------------------------------------------------
inline float ball(V3 p, V3 c, float r) { return length(p - c) - r; }
inline float ellipsoid(V3 p, V3 r) { // near enough to a distance around the surface
    const float k0 = length(p / r), k1 = length(p / (r * r));
    return k1 > 1e-6f ? k0 * (k0 - 1) / k1 : -std::min(r.x, std::min(r.y, r.z));
}
inline float ellipsoid(V3 p, V3 c, V3 r) { return ellipsoid(p - c, r); }
inline float ellipsoid(V3 p, V3 c, V3 r, Quat q) { return ellipsoid(rotate(conj(q), p - c), r); }
inline float box(V3 p, V3 half, float round = 0) {
    const V3 q = abs3(p) - half + V3{round, round, round};
    return length(max3(q, {})) + std::min(maxOf(q), 0.f) - round;
}
// A box with flat bevels on every edge.
inline float bevelBox(V3 p, V3 half, float bevel) {
    const V3 q = abs3(p) - half;
    const float faces = maxOf(q);
    const float edges = std::max(q.x + q.y, std::max(q.y + q.z, q.z + q.x)) + bevel;
    return std::max(faces, edges * .70710678f);
}
struct OnLine {
    float t, d; // position along the segment 0..1 and the distance from it
};
inline OnLine onLine(V3 p, V3 a, V3 b) {
    const V3 ab = b - a, ap = p - a;
    const float t = clamp01(dot(ap, ab) / std::max(dot(ab, ab), 1e-12f));
    return {t, length(ap - ab * t)};
}
inline float capsule(V3 p, V3 a, V3 b, float r) { return onLine(p, a, b).d - r; }
// A capsule whose radius runs from `ra` to `rb`.
inline float cone(V3 p, V3 a, V3 b, float ra, float rb) {
    const OnLine l = onLine(p, a, b);
    return (l.d - mix(ra, rb, l.t)) * .98f;
}
// A muscle: thin at both ends and swollen in the middle, `peak` along the way.
inline float belly(V3 p, V3 a, V3 b, float ends, float middle, float peak = .45f) {
    const OnLine l = onLine(p, a, b);
    const float t = l.t < peak ? l.t / peak : (1 - l.t) / (1 - peak);
    return (l.d - mix(ends, middle, smooth(0, 1, t))) * .93f;
}
// A cylinder about Y with a chamfer.
inline float cylinder(V3 p, float r, float half, float bevel = 0) {
    const float side = std::sqrt(p.x * p.x + p.z * p.z) - r, cap = std::fabs(p.y) - half;
    return std::max(std::max(side, cap), (side + cap + bevel) * .70710678f);
}
inline float cylinder(V3 p, V3 a, V3 b, float r, float bevel = 0) {
    const V3 axis = b - a;
    const float l = length(axis);
    const V3 q = p - (a + b) * .5f, u = axis * (1 / l);
    const float h = dot(q, u), side = length(q - u * h) - r, cap = std::fabs(h) - l * .5f;
    return std::max(std::max(side, cap), (side + cap + bevel) * .70710678f);
}
inline float torus(V3 p, float R, float r) { return std::hypot(std::hypot(p.x, p.z) - R, p.y) - r; }
inline float plane(V3 p, V3 on, V3 normal) { return dot(p - on, normal); }
// A curved spike from `a` through `b` to the sharp tip `c`.
inline float spike(V3 p, V3 a, V3 b, V3 c, float r, float tip = .0015f, int steps = 9) {
    float d = 1e9f;
    V3 last = a;
    for (int i = 1; i <= steps; ++i) {
        const float t = float(i) / float(steps), u = 1 - t;
        const V3 q = a * (u * u) + b * (2 * u * t) + c * (t * t);
        const float ra = mix(r, tip, std::pow(t - 1.f / float(steps), 1.15f)), rb = mix(r, tip, std::pow(t, 1.15f));
        d = std::min(d, cone(p, last, q, ra, rb));
        last = q;
    }
    return d;
}

// ---- Curves ----------------------------------------------------------------
// A smooth curve through points, prepared once and measured many times.
struct Curve {
    std::vector<V3> at;
    std::vector<float> run; // distance along the curve
    float total{};
    Curve() = default;
    Curve(std::initializer_list<V3> points, int steps = 8) : Curve(std::vector<V3>(points), steps) {}
    explicit Curve(const std::vector<V3> &points, int steps = 8) {
        const int n = int(points.size());
        const auto get = [&](int i) {
            return i < 0 ? points[0] * 2 - points[1] : i >= n ? points[n - 1] * 2 - points[n - 2] : points[i];
        };
        for (int i = 0; i + 1 < n; ++i)
            for (int s = 0; s < steps; ++s)
                at.push_back(spline(get(i - 1), get(i), get(i + 1), get(i + 2), float(s) / float(steps)));
        at.push_back(points.back());
        run.push_back(0);
        for (std::size_t i = 1; i < at.size(); ++i)
            run.push_back(run.back() + length(at[i] - at[i - 1]));
        total = run.back();
        for (const V3 q : at)
            middle += q * (1 / float(at.size()));
        for (const V3 q : at)
            reach = std::max(reach, length(q - middle));
    }
    struct Near {
        float d, t; // distance from the curve and position along it 0..1
        V3 at, dir;
    };
    [[nodiscard]] Near near(V3 p) const {
        Near best{1e9f, 0, {}, {0, 1, 0}};
        for (std::size_t i = 0; i + 1 < at.size(); ++i) {
            const OnLine l = onLine(p, at[i], at[i + 1]);
            if (l.d < best.d)
                best = {l.d, mix(run[i], run[i + 1], l.t) / total, mix(at[i], at[i + 1], l.t), at[i + 1] - at[i]};
        }
        return best;
    }
    [[nodiscard]] bool far(V3 p, float margin) const { return length(p - middle) > reach + margin; }
    static V3 spline(V3 a, V3 b, V3 c, V3 d, float t) {
        return (b * 2 + (c - a) * t + (a * 2 - b * 5 + c * 4 - d) * (t * t) + (b * 3 - a - c * 3 + d) * (t * t * t)) *
               .5f;
    }
    V3 middle{};
    float reach{};
};
// A hose along `curve`; `ribs` rings per metre swell it by the share `depth`.
inline float hose(V3 p, const Curve &curve, float r, float ribs = 0, float depth = .12f) {
    if (curve.far(p, r + .05f))
        return length(p - curve.middle) - curve.reach - r;
    const auto n = curve.near(p);
    return n.d - r * (1 + (ribs > 0 ? depth * std::sin(n.t * curve.total * ribs * kTau) : 0));
}

// ---- Flat outlines ---------------------------------------------------------
inline float polygon(V2 p, std::span<const V2> v, float round = 0) {
    float d = dot(p - v[0], p - v[0]), s = 1;
    for (std::size_t i = 0, j = v.size() - 1; i < v.size(); j = i++) {
        const V2 e = v[j] - v[i], w = p - v[i];
        const V2 b = w - e * clamp01(dot(w, e) / dot(e, e));
        d = std::min(d, dot(b, b));
        const bool c1 = p.y >= v[i].y, c2 = p.y<v[j].y, c3 = e.x * w.y> e.y * w.x;
        if ((c1 && c2 && c3) || (!c1 && !c2 && !c3))
            s = -s;
    }
    return s * std::sqrt(d) - round;
}
inline float polygon(V2 p, std::initializer_list<V2> v, float round = 0) {
    return polygon(p, std::span{v.begin(), v.size()}, round);
}
inline float polyline(V2 p, std::initializer_list<V2> v) {
    float d = 1e9f;
    for (auto a = v.begin(), b = a + 1; b != v.end(); ++a, ++b) {
        const V2 e = *b - *a, w = p - *a, q = w - e * clamp01(dot(w, e) / dot(e, e));
        d = std::min(d, dot(q, q));
    }
    return std::sqrt(d);
}
inline float rect(V2 p, V2 half, float round = 0) {
    const float x = std::fabs(p.x) - half.x + round, y = std::fabs(p.y) - half.y + round;
    return std::hypot(std::max(x, 0.f), std::max(y, 0.f)) + std::min(std::max(x, y), 0.f) - round;
}

// ---- Wrapping plates around limbs ------------------------------------------
// Position on the skin of a limb: `u` metres around it from the front, `v` metres along it from `a`, `r` from the axis.
struct Around {
    float u, v, r, angle;
};
struct Limb {
    V3 a, b, axis, front, side;
    float span;
    Limb(V3 from, V3 to, V3 facing) : a{from}, b{to} {
        span = length(b - a);
        axis = (b - a) * (1 / span);
        front = normalize(facing - axis * dot(facing, axis));
        side = cross(axis, front);
    }
    [[nodiscard]] Around at(V3 p, float radius) const {
        const V3 q = p - a;
        const float v = dot(q, axis), x = dot(q, side), z = dot(q, front), angle = std::atan2(x, z);
        return {angle * radius, v, std::hypot(x, z), angle};
    }
    [[nodiscard]] V3 local(V3 p) const { return {dot(p - a, side), dot(p - a, axis), dot(p - a, front)}; }
};
// A frame for parts with a shape of their own: the point in the local axes of a turned and shifted part.
struct Placed {
    V3 at;
    Quat turn;
    [[nodiscard]] V3 operator()(V3 p) const { return rotate(conj(turn), p - at); }
};

// ---- Repeating details -----------------------------------------------------
// Distance to the nearest of `n` marks spaced `pitch` apart around zero.
inline float repeat(float x, float pitch, int n) {
    const float half = float(n - 1) * .5f;
    return x - pitch * std::clamp(std::round(x / pitch + (n % 2 ? 0.f : .5f)) - (n % 2 ? 0.f : .5f), -half, half);
}
inline float wrap(float x, float pitch) { return x - pitch * std::round(x / pitch); }
