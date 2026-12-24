#pragma once
// Parts of living and dead things: faces, teeth, ribs, bare feet, digging claws.

#include "gear.h"

namespace flesh {
using namespace gear;

// A tooth or claw is a curved spike; a row of them follows an arc.
struct Face {
    float gaunt = 0; // how far the skin has sunk onto the skull, 0..1
    float brow = 0;  // heaviness of the brow ridge
    float jaw = 0;   // width of the jaw
    float open = 0;  // the lower jaw hangs this far, metres
    bool nose = true, lips = true, ears = true;
    bool blind[2]{}; // left and right eye missing
    float tusk = 0;  // length of the lower canines
};

// A head of human size in the axes of the 1.80 m body; `q` has X >= 0, `side` is 1 on the right.
inline Hit face(V3 q, int side, const Face &f, int bone = human::Head) {
    Hit h;
    const float g = f.gaunt;
    const V3 j{q.x, q.y + f.open * smooth(-.02f, .08f, q.z), q.z + f.open * .25f}; // the jaw swings about the ears
    float d = ellipsoid(q, {0, 1.718f, -.008f}, {.077f, .087f, .098f});            // cranium
    d = blend(d, ellipsoid(q, {0, 1.722f, .038f}, {.062f, .056f, .056f}), .03f);   // forehead
    d = blend(d, ellipsoid(q, {0, 1.650f, .050f}, {.050f - .006f * g, .050f, .050f}), .025f); // upper jaw
    d = blend(d, capsule(q, {.004f, 1.704f, .092f + .008f * f.brow}, {.054f, 1.710f, .070f}, .010f + .005f * f.brow),
              .014f);                                                                                    // brow ridge
    d = blend(d, capsule(q, {.034f, 1.664f, .082f}, {.069f, 1.678f, .036f}, .0105f + .003f * g), .012f); // cheekbone
    d = blend(d, capsule(q, {.069f, 1.678f, .036f}, {.076f, 1.688f, -.002f}, .009f), .010f);
    d = carve(d, ellipsoid(q, {.090f, 1.708f, .040f}, {.022f + .004f * g, .030f, .036f}), .02f);  // temple
    d = carve(d, ellipsoid(q, {.076f - .010f * g, 1.642f, .058f}, {.024f, .024f, .034f}), .018f); // hollow cheek
    d = carve(d,
              ellipsoid(q, {.0315f, 1.684f, .098f}, {.0185f + .003f * g, .0125f + .004f * g, .022f}, euler(0, 0, -8)),
              .009f); // socket
    // ---- Lower jaw ----
    const float w = f.jaw;
    float low = cone(j, {.060f + w * .5f, 1.655f, .008f}, {.047f + w, 1.612f, .026f}, .016f + w * .3f, .016f + w * .3f);
    low = blend(low,
                cone(j, {.047f + w, 1.612f, .026f}, {.014f + w * .4f, 1.594f, .084f}, .016f + w * .3f, .015f + w * .2f),
                .012f);
    low = blend(low, ellipsoid(j, {0, 1.594f, .086f}, {.022f + w * .5f, .016f, .016f}), .012f);
    const float mouth = std::max({std::fabs(q.y + f.open * .5f - 1.626f) - f.open * .5f - .0045f,
                                  q.x - .034f - w * .5f - .10f * f.open, .040f - q.z});
    d = blend(d, low, f.open > .004f ? .010f : .018f);
    d = std::max(d, -std::max(mouth, .02f + d * 0 - q.z)); // the slit of the mouth
    if (f.nose) {
        d = blend(d, cone(q, {0, 1.694f, .092f}, {0, 1.656f, .113f}, .0075f, .0110f), .010f);
        d = blend(d, ball(q, {.0105f, 1.653f, .103f}, .0078f), .006f);
        d = carve(d, ellipsoid(q, {.0068f, 1.6475f, .111f}, {.0036f, .0040f, .0070f}), .002f);
    } else
        d = carve(d, ellipsoid(q, {.0050f, 1.662f, .100f}, {.0068f, .0135f, .016f}, euler(0, 0, 14)), .003f);
    if (f.lips && f.open < .004f)
        d = blend(d, capsule(q, {0, 1.630f, .098f}, {.024f, 1.627f, .086f}, .0050f), .005f),
        d = blend(d, capsule(q, {0, 1.621f, .096f}, {.022f, 1.622f, .085f}, .0055f), .005f);
    if (f.ears) {
        const V3 e = Placed{{.080f, 1.682f, -.010f}, euler(8, 62, 6)}(q);
        float ear = both(ellipsoid(e, {.020f, .030f, .0085f}),
                         -ellipsoid(e, {-.002f, .003f, .008f}, {.013f, .021f, .008f}), .004f);
        d = blend(d, ear, .006f);
    }
    if (g > .5f && fine) { // skin stretched over the bone
        d += .0014f * smooth(.5f, .95f, ridge(q * V3{38, 60, 38}, 2)) * g;
    }
    join(h, d, Skin, bone);
    // ---- Gums, teeth and eyes ----
    if (!f.lips || f.open > .004f) {
        const float up = std::max(ellipsoid(q, {0, 1.634f, .052f}, {.036f, .014f, .043f}), .03f - q.z),
                    down = std::max(ellipsoid(j, {0, 1.612f, .048f}, {.034f + w * .6f, .013f, .042f}), .03f - q.z);
        join(h, up, Flesh, bone), join(h, down, Flesh, bone);
        const float a = std::atan2(q.x, q.z - .040f);
        const float ring = std::hypot(q.x, (q.z - .046f) * .95f), cell = wrap(a - .115f, .23f);
        const float roots = .0040f;
        const float teethUp =
                        std::max({box(V3{cell * ring, q.y - 1.6235f, ring - .0415f}, {roots, .0078f, .0040f}, .0025f),
                                  a - 1.35f}),
                    teethLow = std::max({box(V3{cell * ring, j.y - 1.6215f, ring - .0395f - w * .5f},
                                             {roots * .9f, .0074f, .0036f}, .0025f),
                                         a - 1.35f});
        join(h, teethUp, Tooth, bone), join(h, teethLow, Tooth, bone);
    }
    if (f.tusk > 0)
        join(h,
             spike(j, {.030f + w * .7f, 1.612f, .076f}, {.040f + w, 1.622f, .100f}, {.040f + w, 1.622f + f.tusk, .094f},
                   .0095f),
             Tooth, bone);
    if (!f.blind[side])
        join(h, ball(q, {.0315f, 1.684f, .0815f}, .0132f), Eye, bone);
    else
        join(h, ellipsoid(q, {.0315f, 1.684f, .074f}, {.016f, .011f, .012f}), Flesh, bone);
    return h;
}

// Ribs that show through the skin on one side of the chest. Adds a height to the surface.
inline float ribs(V3 q, float depth) {
    if (q.y < 1.16f || q.y > 1.42f || q.x < .02f || q.x > .19f)
        return 0;
    const float line = q.y + .34f * std::pow(q.x, .8f) * (q.z > 0 ? 1.f : -.4f) - .10f * std::max(0.f, q.z);
    return depth * smooth(-.2f, .8f, std::cos(line * kTau / .0375f)) * smooth(1.16f, 1.21f, q.y) *
           smooth(1.42f, 1.37f, q.y) * smooth(.02f, .05f, q.x) * smooth(.19f, .165f, q.x);
}

// A bare foot with toes and nails.
struct Foot {
    float skin, nail;
};
inline Foot foot(V3 q, float thick = 0, float claw = 0) {
    float d = blend(ellipsoid(q, {.126f, .040f, -.045f}, {.031f + thick, .040f, .036f + thick}),
                    cone(q, {.128f, .088f, -.018f}, {.136f, .042f, .080f}, .030f + thick, .026f + thick), .03f);
    d = blend(d, ellipsoid(q, {.140f, .026f, .095f}, {.040f + thick, .025f, .038f}), .02f);
    float nail = 1e9f;
    for (int i = 0; i < 5; ++i) {
        const float u = float(i) * .25f, x = mix(.112f, .172f, u), z = .150f - .036f * u * u - .006f * (i == 0),
                    r = i ? .0095f - .0007f * float(i) : .0135f;
        const V3 a{x, .022f, .105f}, b{x + .002f * float(i), .020f, z - .012f},
            c{x + .002f * float(i), .012f, z + .006f};
        d = blend(d, cone(q, a, b, r, r * .95f), .007f), d = blend(d, cone(q, b, c, r * .95f, r * .85f), .004f);
        nail = std::min(nail, claw > 0 ? spike(q, b + V3{0, .006f, .002f}, c + V3{0, .010f, claw * .4f},
                                               c + V3{0, -.008f, claw}, r * .62f)
                                       : ellipsoid(q, c + V3{0, r * .62f, .001f}, {r * .62f, .0025f, .0075f}));
    }
    return {std::max(d, .001f - q.y), std::max(nail, -q.y)};
}

// Iron staples along a scar between two points. Material comes back through `mat`.
inline float scar(float d, V3 p, V3 a, V3 b, int &mat, float pitch = .024f, bool stapled = true) {
    if (!fine)
        return d;
    const V3 axis = b - a;
    const float l = length(axis);
    const V3 u = axis * (1 / l), q = p - a;
    const float along = dot(q, u), from = length(q - u * along);
    if (along < -.01f || along > l + .01f || from > .03f)
        return d;
    const float line = from + .003f * std::fabs(snoise(p * 80.f));
    if (line < .0035f)
        mat = Flesh;
    d += .0035f * smooth(.006f, .001f, line) - .0022f * band(line - .008f, .002f, .004f);
    if (stapled) {
        const float staple = std::max({std::fabs(wrap(along, pitch)) - .0017f, from - .011f, along - l});
        if (staple < .003f) {
            const float wire = std::max(staple, d - .0025f);
            if (wire < d)
                d = wire, mat = Steel;
        }
    }
    return d;
}

} // namespace flesh
