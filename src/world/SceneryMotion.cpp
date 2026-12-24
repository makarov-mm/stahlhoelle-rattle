// How the parts of the exhibits move around their places. The renderer samples these motions.
#include "world/SceneryMotion.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <numbers>

namespace {
constexpr float tau = 2 * std::numbers::pi_v<float>;
// Periods divide the game's 7200-second clock. Phase is measured in turns.
float cycle(float t, float period, float phase = 0) {
    const float u = t / period + phase;
    return u - std::floor(u);
}

float wave(float t, float period, float phase = 0) { return std::sin(tau * cycle(t, period, phase)); }

Placement roll(float angle) {
    const float c = std::cos(angle), s = std::sin(angle);
    return {.x = {c, s, 0}, .y = {-s, c, 0}};
}

Placement turn(float angle, float pitch = 0) {
    const float c = std::cos(angle), s = std::sin(angle);
    const Vec3 right{c, 0, -s}, forward{s * std::cos(pitch), std::sin(pitch), c * std::cos(pitch)};
    return {.x = right, .y = cross(forward, right), .z = forward};
}

// Shrink at birth and death without making the ray tracing transform singular.
Placement particle(Vec3 offset, float life) {
    const float r = std::clamp(12 * std::min(life, 1 - life), .06f, 1.f);
    return {.origin = offset, .x = {r, 0, 0}, .y = {0, r, 0}, .z = {0, 0, r}};
}

Placement rise(float t, float phase, float height, float sway) {
    const float u = cycle(t, std::sin(phase * 91) < 0 ? 3.f : 3.6f, phase);
    return particle({sway * wave(t, 1.2f, phase * 7), height * u, sway * wave(t, 1.6f, phase * 5)}, u);
}

Placement rest(float, Vec3, float) { return {}; }

Placement specimen(float t, Vec3, float phase) {
    auto p = roll(.036f * wave(t, 6, phase));
    p.origin.y = .046f * wave(t, 4.8f, phase);
    p.x = p.x * (1 + .023f * wave(t, 3, phase));
    p.z.z = 1 + .04f * wave(t, 3, phase);
    return p;
}

Placement bubble(float t, Vec3, float phase) { return rise(t, phase, 2.82f, .022f); }

// The line of the pulse on a monitor. laboratory.rs draws it with the same points.
constexpr Vec3 signal[]{{-.69f, 2.07f, -1}, {-.43f, 2.07f, -1}, {-.36f, 2.23f, -1},
                        {-.29f, 1.97f, -1}, {-.22f, 2.07f, -1}, {1.4f, 2.07f, -1}};

Placement trace(float t, Vec3, float) {
    const float u = cycle(t, 2);
    const float x = signal[0].x + (signal[std::size(signal) - 1].x - signal[0].x) * u;
    for (size_t i = 1; i < std::size(signal); ++i) {
        const auto a = signal[i - 1], b = signal[i];
        if (x <= b.x)
            return particle(a + (b - a) * ((x - a.x) / (b.x - a.x)) - signal[0], u);
    }
    return {};
}

Placement watch(float, Vec3 viewer, float) {
    const float depth = std::max(viewer.z, .1f);
    const float yaw = std::atan2(viewer.x, depth);
    const float pitch = std::atan2(viewer.y, std::hypot(viewer.x, depth));
    return turn(std::clamp(yaw, -.45f, .45f), std::clamp(pitch, -.3f, .3f));
}

Placement spark(float t, Vec3, float phase) {
    const float a = phase * 17 * scenery::kSparks;
    const Vec3 d{std::sin(a), 0, std::cos(a)};
    const float h = .49f + .93f * std::abs(d.z);
    const float u = cycle(t, h > 1 ? 1.f : .8f, phase);
    auto p = particle(d * (1.43f * u) + Vec3{0, 4 * h * u * (1 - u), 0}, u);
    // The local Y axis follows the tangent of the ballistic arc.
    const Vec3 tangent = normalize(d * 1.43f + Vec3{0, 4 * h * (1 - 2 * u), 0});
    const Vec3 right{d.z, 0, -d.x};
    const float r = p.x.x;
    p.x = right * r;
    p.y = tangent * r;
    p.z = cross(right, tangent) * r;
    return p;
}

Placement balance(float t, Vec3, float) { return roll(.061f * wave(t, 5) + .012f * wave(t, 2.5f)); }

Placement pan(float t, Vec3, float side) {
    // Follow the end of the beam, keeping the suspension vertical.
    const Vec3 hook = Vec3{2.36f, .308f, 0} * side;
    return {.origin = balance(t, {}, 0).toWorld(hook) - hook};
}

Placement snow(float t, Vec3, float phase) {
    const float u = cycle(t, std::sin(phase * 91) < 0 ? 6.f : 8.f, phase);
    return particle({.19f * wave(t, 3, phase * 7), -4.7f * u, .07f * wave(t, 2, phase * 9)}, u);
}

Placement drift(float t, Vec3, float) {
    auto p = roll(.145f * wave(t, 16));
    p.origin = {.16f * wave(t, 12), .19f * wave(t, 9), .1f * wave(t, 10)};
    return p;
}

Placement beat(float t, Vec3, float) {
    // Two contractions followed by a longer filling phase.
    const float u = cycle(t, .8f);
    const auto pulse = [u](float centre, float width) {
        const float x = std::min(1.f, std::abs(u - centre) / width);
        return .5f + .5f * std::cos(tau * .5f * x);
    };
    const float contraction = pulse(.16f, .16f) + .62f * pulse(.43f, .11f);
    const float radius = 1 - .105f * contraction;
    return {.x = {radius, 0, 0}, .y = {0, 1 + .048f * contraction, 0}, .z = {0, 0, radius}};
}

Placement cinder(float t, Vec3, float phase) { return rise(t, phase, 4.5f, .17f); }

Placement tentacle(float t, Vec3, float phase) {
    return roll(.092f * wave(t, 4.8f, phase) + .032f * wave(t, 3, phase * 2));
}

Placement foam(float t, Vec3, float phase) { return rise(t, phase, 4.01f, .075f); }

Placement skull(float t, Vec3, float) {
    auto p = turn(.19f * wave(t, 8), -.12f + .1f * wave(t, 6));
    p.origin.y = .085f * wave(t, 4);
    return p;
}

Placement flame(float t, Vec3, float phase) {
    auto p = roll(.16f * wave(t, .4f, phase));
    p.y = p.y * (1 + .19f * wave(t, .25f, phase) + .13f * wave(t, .6f, phase * 3));
    return p;
}

Placement crown(float t, Vec3, float) {
    auto p = turn(tau * cycle(t, 30));
    p.origin.y = .09f * wave(t, 4);
    return p;
}

constexpr Decoration::Sample motions[]{rest,  specimen, bubble, trace,    watch, spark, balance, pan,  snow,
                                       drift, beat,     cinder, tentacle, foam,  skull, flame,   crown};
static_assert(std::size(motions) == scenery::kMotions);
} // namespace

Decoration::Sample scenery::motion(std::size_t number) { return motions[number]; }
