#pragma once
// What the armed bipeds wear and carry: surfaces, plates, straps, pouches and weapons.

#include "human.h"

namespace gear {

enum Material : short {
    Cloth,
    Ribbed,
    Plate,
    Trim,
    Steel,
    Polymer,
    Webbing,
    Leather,
    Glass,
    Light,
    Brass,
    Skin,
    Horn,
    Flesh,
    Mail,
    Blade,
    Tooth,
    Eye,
    Slime,
    Count
};

struct Scheme {
    V3 cloth = hex(0x3a3f42), plate = hex(0x6d7568), trim = hex(0x2c3033), light = hex(0x37e6ff),
       leather = hex(0x4a3222), skin = hex(0xa98770), mottle = hex(0x7c4038), flesh = hex(0x8c2a20),
       horn = hex(0xa8957a), steel = hex(0x8a8e92), brass = hex(0xb08a45);
    float wear = 1, dirt = 1; // chipped edges, dust and grime
    float wet = .3f;          // gloss of bare skin
    float vein = .4f;
    bool tinted = false; // plates take the uniform colour
    bool camo = false;
    V3 camoDark = hex(0x2a2e27), camoLight = hex(0x7b7a63);
};

// ---- Surfaces -----------------------------------------------------------------------------------------------
inline Paint paint(const Spot &s, const Scheme &c) {
    const V3 p = s.p;
    const float grunge = fbm(p * 7.f), blotch = fbm(p * 26.f + V3{3, 1, 8}, 3), speck = noise(p * 210.f);
    const float edge = clamp01(smooth(.10f, .36f, s.curve + .34f * (blotch - .5f)) * c.wear);
    const float crease = smooth(-.04f, -.34f, s.curve), hollow = 1 - smooth(.25f, .85f, s.ao);
    const float dust =
        c.dirt * clamp01(.55f * hollow + .5f * crease + .35f * smooth(.62f, .05f, p.y) + .5f * (grunge - .5f));
    const float scratch =
        smooth(.775f, .80f, noise(p * V3{17, 140, 17} + V3{0, 9 * grunge, 0})) * smooth(.45f, .7f, grunge);
    const V3 grime = hex(0x4b3f31);
    const auto metal = [&](V3 base, float rough) {
        Paint m{base * (.78f + .44f * grunge), rough + .16f * (blotch - .4f), 1};
        m.color = mix(m.color, base * 1.5f, edge * .7f), m.rough = mix(m.rough, .24f, edge * .7f);
        const float rust = c.dirt * smooth(.60f, .80f, blotch + .35f * crease + .15f * hollow);
        m.color = mix(m.color, hex(0x5d3a24), rust * .6f), m.metal = 1 - .75f * rust,
        m.rough = mix(m.rough, .85f, rust);
        m.color = mix(m.color, grime * .5f, .4f * dust), m.metal *= 1 - .4f * dust,
        m.rough = mix(m.rough, .8f, .5f * dust);
        return m;
    };
    const auto lacquer = [&](V3 base, float rough) { // paint over primer over steel
        Paint m{base * (.80f + .40f * grunge) * (.96f + .08f * speck), rough + .12f * (blotch - .5f)};
        const float chip = std::max(edge, .8f * scratch * c.wear);
        m.color = mix(m.color, base * .45f + V3{.05f, .05f, .05f}, smooth(.05f, .45f, chip) * .7f);
        m.color = mix(m.color, hex(0xa4a8ac), smooth(.5f, .72f, chip)), m.metal = smooth(.5f, .72f, chip),
        m.rough = mix(m.rough, .32f, m.metal);
        m.color = mix(m.color, grime * .8f, .55f * dust * (1 - m.metal * .5f)),
        m.rough = mix(m.rough, .88f, .6f * dust);
        return m;
    };
    switch (s.mat) {
    case Cloth: {
        V3 base = c.cloth;
        if (c.camo) {
            const float a = fbm(p * 11.f + V3{5, 0, 0}, 3), b = fbm(p * 14.f + V3{0, 7, 2}, 3);
            base = mix(base, c.camoLight, smooth(.56f, .575f, a)), base = mix(base, c.camoDark, smooth(.56f, .575f, b));
        }
        Paint m{base * (.70f + .5f * grunge) * (.90f + .2f * speck), .88f};
        m.color = mix(m.color, base * 1.45f, .35f * smooth(.0f, .3f, s.curve)); // worn folds
        m.color = mix(m.color, grime * .7f, .5f * dust), m.color = m.color * mix(1.f, .55f, crease);
        return m;
    }
    case Ribbed:
        return {mix(c.cloth * .42f, c.cloth * .72f, grunge) * mix(1.f, .5f, crease), .62f + .15f * blotch};
    case Plate: {
        Paint m = lacquer(c.plate, .46f);
        if (c.tinted)
            m.tint = (1 - m.metal) * (1 - .5f * dust);
        return m;
    }
    case Trim:
        return lacquer(c.trim, .42f);
    case Steel:
        return metal(c.steel, .40f);
    case Polymer: {
        Paint m{V3{.022f, .024f, .027f} * (.8f + .5f * grunge), .52f + .2f * (blotch - .5f)};
        m.color = mix(m.color, V3{.09f, .09f, .09f}, .6f * edge), m.color = mix(m.color, grime * .5f, .4f * dust);
        return m;
    }
    case Webbing:
        return {mix(c.trim * .8f, c.cloth, .4f) * (.7f + .5f * blotch) * (.85f + .3f * speck), .9f};
    case Leather: {
        Paint m{c.leather * (.55f + .8f * grunge), .55f + .25f * (blotch - .5f)};
        m.color = mix(m.color, c.leather * 1.9f, .6f * edge), m.color = mix(m.color, c.leather * .25f, .7f * crease);
        return m;
    }
    case Glass:
        return {V3{.006f, .009f, .011f} + c.light * .02f, .07f + .10f * smooth(.6f, .8f, blotch), 0};
    case Light:
        return {c.light, .3f, 0, 1};
    case Brass:
        return metal(c.brass, .34f);
    case Skin: {
        const float warp = fbm(p * 5.f + V3{9, 2, 5}, 3),
                    vein = smooth(.86f, .97f, ridge(p * 13.f + V3{warp, warp, 0} * 2.f, 2)) * c.vein;
        Paint m{c.skin * (.72f + .5f * grunge), mix(.62f, .34f, c.wet) + .22f * (blotch - .5f)};
        m.color =
            mix(m.color, c.mottle * (.7f + .5f * grunge), .75f * smooth(.44f, .70f, warp + .22f * (blotch - .5f)));
        m.color = mix(m.color, c.mottle * .55f, .75f * crease),
        m.color = mix(m.color, c.skin * 1.35f, .45f * smooth(.05f, .4f, s.curve));
        m.color = mix(m.color, mix(c.mottle, V3{.05f, .03f, .06f}, .5f), .65f * vein),
        m.color = m.color * ((.92f + .16f * speck) * mix(1.f, .6f, hollow * .7f));
        m.rough = mix(m.rough, .30f, .5f * crease * c.wet);
        return m;
    }
    case Horn: {
        const float ring = noise(p * V3{26, 120, 26});
        Paint m{mix(c.horn * .22f, c.horn, clamp01(.30f + .7f * grunge + .5f * std::max(0.f, s.curve))) *
                    mix(1.f, .5f, hollow) * (.8f + .35f * ring),
                .40f + .2f * blotch};
        return m;
    }
    case Tooth: {
        Paint m{mix(hex(0x6b4a26), hex(0xd9cba6), clamp01(.35f + .5f * grunge + .6f * s.curve)) *
                    mix(1.f, .25f, hollow),
                .28f + .15f * blotch};
        m.color = mix(m.color, c.flesh * .5f, .5f * crease);
        return m;
    }
    case Eye:
        return {c.light * .35f, .08f, 0, .5f};
    case Slime: {
        Paint m{c.flesh * (.35f + .8f * grunge), .10f + .12f * blotch};
        m.color = mix(m.color, c.flesh * .15f, crease);
        return m;
    }
    case Flesh: {
        const float fibre = noise(p * V3{60, 22, 60});
        Paint m{mix(c.flesh * .28f, c.flesh * 1.35f, clamp01(.2f + .5f * fibre + .4f * (grunge - .3f))),
                .26f + .25f * blotch};
        m.color = mix(m.color, mix(c.flesh, hex(0xd8b898), .7f), .40f * smooth(.10f, .4f, s.curve)),
        m.color = m.color * mix(1.f, .35f, crease);
        return m;
    }
    case Mail:
        return metal(c.steel * .75f, .46f);
    case Blade: {
        Paint m{hex(0xc4c8cc) * (.8f + .25f * grunge),
                .20f + .16f * noise(p * V3{30, 200, 200}) + .2f * smooth(.55f, .8f, blotch), 1};
        m.color = mix(m.color, hex(0xf2f4f6), edge);
        return m;
    }
    default:
        return {};
    }
}

// Weave, pores and brush marks: only ever seen in the normal map.
inline float relief(V3 p, V3 n, int mat) {
    const V3 a = abs3(n);
    const V2 uv = a.y > a.x && a.y > a.z ? V2{p.x, p.z} : a.x > a.z ? V2{p.z, p.y} : V2{p.x, p.y};
    switch (mat) {
    case Cloth:
        return .00016f * (std::sin(uv.x * 1900) * std::sin(uv.y * 1900)) + .0011f * fbm(p * 34.f, 3);
    case Ribbed:
        return .00045f * std::sin(p.y * 1150) + .0004f * noise(p * 120.f);
    case Plate:
    case Trim:
        return .00022f * fbm(p * 90.f, 3) + .00006f * noise(p * 600.f);
    case Steel:
    case Brass:
        return .0004f * fbm(p * 60.f, 3) + .00012f * noise(p * V3{90, 900, 90});
    case Polymer:
        return .00010f * noise(p * 900.f) + .0002f * noise(p * 160.f);
    case Webbing:
        return .00030f * std::sin(uv.x * 1500 + uv.y * 700) + .0003f * noise(p * 200.f);
    case Leather:
        return -.00028f * smooth(.22f, .0f, cells(p * 85.f).border()) + .0009f * fbm(p * 30.f, 3);
    case Skin:
        return -.00026f * smooth(.22f, 0.f, cells(p * 170.f).border()) + .0016f * fbm(p * 36.f, 3) -
               .0010f * smooth(.80f, .95f, ridge(p * 30.f, 2));
    case Tooth:
        return .0004f * noise(p * V3{160, 40, 160});
    case Slime:
        return .0012f * fbm(p * 40.f, 3);
    case Horn:
        return .0008f * ridge(p * V3{22, 70, 22}, 2) + .0003f * noise(p * 260.f);
    case Flesh:
        return .0011f * noise(p * V3{130, 26, 130}) + .0010f * fbm(p * 60.f, 2);
    case Mail: {
        const float u = uv.x * 210, v = uv.y * 240, row = std::floor(v);
        const V2 c{u + (std::fmod(std::fabs(row), 2.f) < .5f ? .5f : 0.f), v};
        const V2 f{c.x - std::floor(c.x) - .5f, c.y - std::floor(c.y) - .5f};
        return .0011f * band(length(f) - .34f, .06f, .16f);
    }
    case Blade:
        return .00008f * noise(p * V3{60, 1100, 1100});
    default:
        return 0;
    }
}

// ---- Plates -------------------------------------------------------------------------------------------------
// A plate over the surface `skin`, standing `lift` proud of it, cut to the outline `edge` with a machined bevel.
inline float plate(float skin, float lift, float edge, float bevel = .004f) {
    return chamferBoth(skin - lift, edge, bevel);
}
// A raised field inside a plate: `edge` is its outline.
inline float emboss(float d, float edge, float height, float bevel = .003f) {
    return fine ? std::min(d, chamferBoth(d - height, edge, bevel)) : d;
}
inline float bolt(float d, V3 p, V3 at, V3 out, float r = .0055f) {
    if (!fine)
        return d;
    const V3 q = p - at, n = normalize(out);
    const float h = dot(q, n), side = length(q - n * h);
    const float head = chamferBoth(side - r, std::fabs(h) - .0045f, .0015f);
    return std::min(d, std::max(head, -std::max(std::fabs(side - r * .15f) - r * .35f, .0028f - h)));
}
// Rounded slots side by side: `u` across them, `v` along them.
inline float slots(float u, float v, float pitch, int n, float width, float length) {
    return rect({repeat(u, pitch, n), v}, {width, length}, width * .9f);
}

// A strap around surface `skin` at height zero of `line`.
inline float strap(float skin, float line, float width, float thick = .0035f) {
    return chamferBoth(std::fabs(skin - thick * .3f) - thick, std::fabs(line) - width, .0015f);
}
// A pouch in its own axes: Y up, Z out, with a flap and a buckle. Material comes back through `mat`.
inline float pouch(V3 p, V3 half, int &mat, int flap = Webbing) {
    float d = box(p - V3{0, 0, .001f * std::sin(p.y * 90)}, half, .007f);
    d = groove(d, p.y + half.y * .62f, .0012f, .0016f);
    mat = Cloth;
    const float lid = box(p - V3{0, half.y * .58f, .0025f}, {half.x + .002f, half.y * .46f, half.z + .003f}, .006f);
    if (lid < d)
        d = lid;
    if (!fine)
        return d;
    const float tab = bevelBox(p - V3{0, half.y * .10f, half.z + .003f}, {half.x * .24f, half.y * .55f, .0028f}, .001f);
    if (tab < d)
        d = tab, mat = flap;
    const float clasp = bevelBox(p - V3{0, half.y * .06f, half.z + .0062f}, {half.x * .34f, .0065f, .003f}, .0015f);
    if (clasp < d)
        d = clasp, mat = Polymer;
    return d;
}

// Angular stencil digits in a cell of 1 x 1.8 centred on the origin.
inline float digit(V2 p, int n) {
    static constexpr int kSegments[]{0b1110111, 0b0100100, 0b1011101, 0b1101101, 0b0101110,
                                     0b1101011, 0b1111011, 0b0100101, 0b1111111, 0b1101111};
    const auto on = [&](int s) { return kSegments[n % 10] >> s & 1; };
    float d = 9;
    constexpr float t = .13f, x = .5f - t, y = .9f - t;
    const auto bar = [&](V2 at, V2 half) {
        d = std::min(d, polygon({p.x - at.x, p.y - at.y}, {{-half.x, -half.y + .06f},
                                                           {-half.x + .06f, -half.y},
                                                           {half.x, -half.y},
                                                           {half.x, half.y - .06f},
                                                           {half.x - .06f, half.y},
                                                           {-half.x, half.y}}));
    };
    if (on(0))
        bar({0, y}, {x - .02f, t});
    if (on(1))
        bar({-x, y * .5f}, {t, y * .5f - .05f});
    if (on(2))
        bar({x, y * .5f}, {t, y * .5f - .05f});
    if (on(3))
        bar({0, 0}, {x - .02f, t});
    if (on(4))
        bar({-x, -y * .5f}, {t, y * .5f - .05f});
    if (on(5))
        bar({x, -y * .5f}, {t, y * .5f - .05f});
    if (on(6))
        bar({0, -y}, {x - .02f, t});
    return d;
}

// ---- Cloth --------------------------------------------------------------------------------------------------
// Folds that ring a limb where it bends and run out along it. `along` is the distance from the joint in metres.
inline float folds(V3 p, float along, float depth, float reach = .11f, float pitch = .034f) {
    const V3 w = p + V3{snoise(p * 9.f), snoise(p * 9.f + V3{4, 4, 4}), snoise(p * 9.f + V3{8, 1, 3})} * .022f;
    const float ring = ridge(V3{w.x * 7, w.y / pitch * .55f, w.z * 7}, 2);
    const float mask = std::exp(-sq(along / reach));
    return depth * (mask * sq(ring) + .30f * sq(ridge(w * V3{16, 7, 16}, 2)));
}

} // namespace gear
