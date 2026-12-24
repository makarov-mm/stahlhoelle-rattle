// What the surgeons left alive: the ogre with tools for hands, and the flayed dead.

#include "flesh.h"
#include "cast.h"
#include "motion.h"

namespace {
using namespace human;
using namespace gear;

// ---- Ogre -------------------------------------------------------------------------------------------------------
constexpr Shape kBrute{.bulk = 1.40f, .belly = .046f, .cut = .95f, .waist = 1.22f};

Hit bruteBody(V3 p) {
    const Half f(p);
    const V3 q = f.q;
    const int side = f.side;
    Hit h = body(q, side, kBrute);
    h.mat = Skin;
    if (q.y > 1.40f) {
        join(h, ellipsoid(q, {.070f, 1.525f, -.062f}, {.130f, .085f, .090f}, euler(0, 0, -20)), Skin, Chest, .05f);
        join(h, ellipsoid(q, {0, 1.555f, .008f}, {.092f, .095f, .092f}), Skin, Neck, .05f);
    }
    if (q.y > .92f && q.y < 1.34f) {
        join(h, ellipsoid(q, {0, 1.085f, .080f}, {.172f, .140f, .128f}), Skin, Spine, .05f);
        h.d += .010f * std::exp(-sq((q.y - 1.015f - .10f * q.x * q.x) / .010f)) * (q.z > 0); // the fold under the gut
    }
    if (q.x > .33f && q.y > .9f) { // iron rings bolted through the forearms
        const float t = dot(q - kElbow, normalize(kWrist - kElbow)) / length(kWrist - kElbow);
        h.d += .004f * band(t - .80f, .10f, .06f);
    }
    if (fine)
        h.d -= .0022f * sq(ridge(p * 15.f, 2)) + .004f * fbm(p * 9.f);
    int mat = h.mat;
    h.d = flesh::scar(h.d, p, {.085f, 1.455f, .175f}, {-.020f, 1.200f, .235f}, mat),
    h.d = flesh::scar(h.d, p, {-.300f, 1.42f, .060f}, {-.375f, 1.285f, .045f}, mat);
    h.d = flesh::scar(h.d, p, {.05f, 1.46f, -.175f}, {.170f, 1.20f, -.150f}, mat),
    h.d = flesh::scar(h.d, p, {-.160f, 1.12f, .185f}, {-.060f, 1.070f, .235f}, mat, .020f);
    h.d = flesh::scar(h.d, p, {.300f, 1.395f, .055f}, {.330f, 1.245f, .040f}, mat);
    h.mat = short(mat);
    // Trousers cut from sailcloth.
    const float waist = 1.000f + .02f * std::sin(std::atan2(p.x, p.z) * 5);
    if (q.y < waist && !(q.x > .25f)) {
        h.mat = Cloth;
        h.d -= .012f + .010f * band(q.y - .31f, .03f, .06f);
        h.d -= folds(p, q.y - .58f, .014f, .12f) + folds(p, q.y - .90f, .012f, .10f);
        const float torn = noise(p * V3{9, 6, 9} + V3{2, 5, 1});
        if (torn > .70f && q.y < .66f && q.y > .40f)
            h.mat = Skin, h.d += .010f * smooth(.70f, .72f, torn);
    }
    return h;
}

// The hull that the apron lies on.
float apronHull(V3 p) {
    float d = ellipsoid(p, {0, 1.300f, .010f}, {.250f, .260f, .196f});
    d = blend(d, ellipsoid(p, {0, 1.085f, .082f}, {.200f, .165f, .150f}), .06f);
    return blend(d, cone(p, {0, .95f, .030f}, {0, .30f, .060f}, .195f, .205f), .08f);
}
Hit apron(V3 p) {
    Hit h;
    const int side = p.x < 0;
    const float x = std::fabs(p.x), fold = .014f * std::sin(p.x * 34 + 2 * noise(p * 5.f)) * smooth(.98f, .55f, p.y);
    const float edge = std::max(
        polygon(
            {x, p.y},
            {{0, 1.395f}, {.118f, 1.405f}, {.128f, 1.300f}, {.198f, 1.120f}, {.212f, .85f}, {.206f, .42f}, {0, .40f}},
            .004f) +
            .020f * noise(V3{p.x * 30, 1, 0}) * (p.y < .6f),
        .015f - p.z);
    float d = both((std::fabs(apronHull(p) + fold - .010f) - .0065f) * .85f, edge, .004f);
    int mat = Leather;
    if (std::fabs(edge + .016f) < .0025f && fine)
        d += .0012f * (std::sin((p.y + p.x) * 420) > 0 ? 1.f : -1.f);
    if (fine)
        d -= .0030f * band(edge + .007f, .003f, .004f);
    // A pocket and patches.
    const float pocket = rect({p.x + .045f, p.y - .800f}, {.075f, .055f}, .008f);
    d = emboss(d, pocket, .005f),
    d = emboss(d, polygon({p.x, p.y}, {{.060f, .690f}, {.150f, .670f}, {.140f, .570f}, {.070f, .585f}}), .004f);
    join(h, d, mat, p.y > 1.22f ? Chest : p.y > 1.05f ? Spine : p.y > .88f ? Pelvis : Thigh + side);
    return h;
}

Hit butcherGear(V3 p) {
    const Half f(p);
    const V3 q = f.q;
    const int side = f.side;
    Hit h;
    const float under = body(q, side, kBrute).d - .006f;
    const V2 front{q.x, q.y};
    if (q.y > .86f && q.x < .30f) {
        // ---- Harness: straps over the shoulders that cross on the back, a belt with hooks ----
        const float skin =
            std::min({under, ellipsoid(q, {.070f, 1.525f, -.062f}, {.134f, .090f, .094f}, euler(0, 0, -20)),
                      ellipsoid(q, {0, 1.085f, .080f}, {.176f, .145f, .132f})});
        if (q.y > 1.03f) {
            const float line = q.z > 0 ? polyline(front, {{.105f, 1.38f}, {.130f, 1.60f}})
                                       : polyline(front, {{-.02f, 1.18f}, {.140f, 1.46f}, {.125f, 1.62f}});
            join(h, strap(skin, line, .024f, .007f), Leather, Chest);
            if (q.z < 0) {
                const float ring = std::hypot(std::hypot(q.x, q.y - 1.215f) - .034f, q.z + .180f) - .0075f;
                join(h, ring, Steel, Chest);
            }
        }
        const float hips = ellipsoid(q, {0, 1.000f, .030f}, {.215f, .150f, .200f});
        join(h, strap(hips, q.y - .985f, .032f, .008f), Leather, Pelvis);
        if (q.y < 1.08f) { // chain around the belt
            const float a = std::atan2(q.x, q.z - .03f), cell = wrap(a, .155f);
            const bool flat = int(std::lround(a / .155f)) % 2 != 0;
            const V3 l{cell * .205f, q.y - .945f + .018f * std::cos(a * 3), hips - .012f};
            const V3 r = flat ? V3{l.x, l.y, l.z} : V3{l.x, l.z, l.y};
            const float link =
                std::hypot(std::hypot(std::max(std::fabs(r.x) - .010f, 0.f), r.y) - .0125f, r.z) - .0050f;
            join(h, link, Steel, Pelvis);
        }
        for (int i = 0; i < 3 && side; ++i) { // grenades on the right hip
            const V3 at{.205f - .012f * float(i * i), .955f, .085f - .078f * float(i)};
            float g = blend(ellipsoid(q, at, {.034f, .040f, .034f}),
                            cylinder(q - at - V3{0, .040f, 0}, .014f, .014f, .003f), .006f);
            g = groove(groove(g, wrap(q.y - at.y, .017f), .0016f, .004f),
                       wrap(std::atan2(q.x - at.x, q.z - at.z), kTau / 7) * .034f, .0016f, .004f);
            join(h, g, q.y > at.y + .030f ? Brass : Trim, Pelvis);
            join(h, bevelBox(q - at - V3{.012f, .034f, 0}, {.004f, .030f, .007f}, .002f), Steel, Pelvis);
        }
        // ---- Fuel tank ----
        if (q.z < -.10f && q.y > 1.05f) {
            const V3 k = q - V3{0, 1.300f, -.262f};
            float tank =
                blend(cylinder(k, .074f, .118f, .004f), ellipsoid(k, {0, .118f, 0}, {.072f, .036f, .072f}), .012f);
            tank = blend(tank, ellipsoid(k, {0, -.118f, 0}, {.072f, .034f, .072f}), .012f);
            tank = groove(tank, k.y - .118f, .0016f, .003f), tank = groove(tank, k.y + .118f, .0016f, .003f);
            int mat = Plate;
            for (const float y : {-.060f, .060f}) {
                const float b = std::max(std::fabs(std::hypot(k.x, k.z) - .077f) - .004f, std::fabs(k.y - y) - .012f);
                if (b < tank)
                    tank = b, mat = Steel;
            }
            join(h, tank, mat, Chest);
            join(h, cylinder(k - V3{0, .160f, 0}, .018f, .016f, .004f), Brass, Chest);
        }
        if (!side) {
            static const Curve line{
                {.0f, 1.462f, -.262f}, {.080f, 1.560f, -.235f}, {.190f, 1.570f, -.130f}, {.262f, 1.480f, -.050f}};
            join(h, hose(q, line, .0115f, 80, .14f), Polymer, Chest);
        }
    }
    // ---- A slab of iron screwed onto the left shoulder ----
    if (!side && q.y > 1.26f && q.x > .10f) {
        const V3 r = rotate(euler(0, 0, 22), q - V3{.250f, 1.478f, -.012f});
        for (int i = 0; i < 2; ++i) {
            const float k = float(i);
            float d = std::max(
                shell(ellipsoid(r + V3{0, .050f * k, 0}, {.128f - .008f * k, .108f, .132f - .008f * k}), .0065f),
                std::max(
                    {(i ? -.062f : -.012f) - r.y - .035f * noise(p * 21.f), i ? r.y + .004f : -1.f, -.070f - r.x}));
            for (const V2 b :
                 {V2{.070f, i ? -.030f : .022f}, V2{-.070f, i ? -.030f : .022f}, V2{0, i ? -.034f : .062f}}) {
                const V3 out =
                    normalize(V3{std::sqrt(std::max(.05f, 1 - sq(b.x / .13f) - sq((b.y + .05f * k) / .108f))) / .128f,
                                 (b.y + .05f * k) / sq(.108f), b.x / sq(.13f)});
                d = bolt(d, r,
                         {(.128f - .008f * k) * std::sqrt(std::max(.02f, 1 - sq(b.x / (.132f - .008f * k)) -
                                                                             sq((b.y + .05f * k) / .108f))) +
                              .006f,
                          b.y, b.x},
                         out, .0095f);
            }
            join(h, d, Steel, Pad);
        }
        for (int i = 0; i < 3; ++i) {
            const V3 from{.052f + .034f * float(i % 2), .094f - .022f * float(i % 2), -.062f + .062f * float(i)};
            join(h, spike(r, from, from + V3{.030f, .050f, 0}, from + V3{.040f, .098f, 0}, .018f), Steel, Pad);
        }
    }
    if (side && q.y > 1.20f && q.x > .18f && q.x < .42f) { // barbed wire around the right arm
        static const Limb arm(kShoulder, kElbow, {.6f, .7f, .2f});
        const Around a = arm.at(q, .06f);
        const float turnAt = wrap(a.v - .125f - .009f * a.angle, .056f);
        if (a.v > .08f && a.v < .22f) {
            float wire = std::hypot(under - .001f, turnAt) - .0028f;
            if (fine) {
                const float b = wrap(a.angle * .06f + .3f * a.v, .040f);
                wire = std::min(wire,
                                std::max(std::hypot(b * .7f + under * .4f, turnAt - .3f * b) - .0020f, under - .013f));
            }
            join(h, wire, Steel, ArmR);
        }
    }
    // ---- Boots shod with iron ----
    if (q.y < .40f) {
        const Boot b = boot(q, .024f, .30f);
        const int toe = q.z > .105f ? Toe + side : Foot + side;
        float upper = b.upper - .003f * fbm(p * 22.f);
        int mat = Leather;
        const float cap = std::max(plate(b.upper, .008f, std::max(.100f - q.z, .020f - q.y), .004f), q.y - .105f);
        if (cap < upper)
            upper = cap, mat = Steel;
        for (const float y : {.120f, .185f, .250f}) {
            const float s = strap(b.upper, q.y - y - .2f * q.z, .014f, .005f);
            if (s < upper)
                upper = s, mat = Webbing;
        }
        join(h, upper, mat, q.y > .12f ? Shin + side : toe);
        join(h, b.sole - .004f, Ribbed, toe);
    }
    return h;
}

Hit chainsaw(V3 q) { // in the axes of the left hand: Y away from the wrist, Z to the palm
    const V3 g = handSpace(q);
    Hit h;
    // Clamps that bite into the forearm.
    float cuff = chamferBoth(std::hypot(g.x * .92f, g.z + .002f) - .058f, std::fabs(g.y + .070f) - .034f, .006f);
    cuff = groove(cuff, g.y + .070f, .002f, .004f);
    for (int i = 0; i < 6; ++i) {
        const float a = kTau * (float(i) + .5f) / 6;
        cuff = bolt(cuff, g, {.063f * std::cos(a), -.070f, .058f * std::sin(a)}, {std::cos(a), 0, std::sin(a)}, .009f);
    }
    join(h, cuff, Steel, Hand);
    // Housing, engine and fuel cap.
    float body_ = bevelBox(g - V3{0, .045f, 0}, {.050f, .095f, .070f}, .022f);
    body_ = groove(body_, std::fabs(g.y - .045f) - .050f, .0018f, .005f);
    body_ = emboss(body_, std::max(rect({g.y - .045f, g.z}, {.036f, .040f}, .008f), .04f - std::fabs(g.x)), .004f);
    join(h, body_, Plate, Hand);
    float engine = cylinder(V3{g.y - .030f, g.x - .066f, g.z + .005f}, .048f, .030f, .008f);
    engine = sink(
        engine, std::max(std::fabs(wrap(g.x - .066f, .0125f)) - .0035f, .036f - std::hypot(g.y - .030f, g.z + .005f)));
    join(h, engine, Steel, Hand);
    float pull = cylinder(V3{g.y - .040f, g.x + .058f, g.z}, .044f, .012f, .005f);
    pull = sink(pull, std::max(slots(std::atan2(g.z, g.y - .040f) * .03f, std::hypot(g.z, g.y - .040f) - .024f, .0157f,
                                     12, .0030f, .012f),
                               -.064f - g.x));
    join(h, pull, Trim, Hand);
    static const Curve exhaust{
        {.040f, .000f, -.060f}, {.050f, -.020f, -.100f}, {.045f, .030f, -.128f}, {.040f, .095f, -.120f}};
    join(h, std::max(hose(g, exhaust, .0145f), -std::max(ball(g, {.040f, .100f, -.120f}, .0105f), -1.f)), Steel, Hand);
    // The bar and its chain.
    const V2 b{g.y - .440f, g.z};
    const float bar = rect(b, {.330f, .052f}, .050f);
    float plate_ = chamferBoth(bar, std::fabs(g.x) - .0060f, .002f);
    plate_ = sink(plate_, std::max({rect({wrap(g.y - .36f, .12f), g.z}, {.034f, .014f}, .013f), g.y - .66f, .16f - g.y,
                                    .0035f - std::fabs(g.x)}));
    join(h, plate_, Blade, Hand);
    float chain = std::max(std::fabs(bar - .004f) - .0065f, std::fabs(g.x) - .0082f);
    const float run = std::fabs(g.z) > .030f && std::fabs(b.x) < .285f
                          ? g.y * (g.z > 0 ? 1.f : -1.f)
                          : std::atan2(g.z, b.x - std::copysign(.28f, b.x)) * .056f;
    const float link = wrap(run, .0265f);
    if (fine)
        chain += .002f * smooth(.0075f, .0095f, std::fabs(link));
    join(h, chain, Steel, Hand);
    const float tooth =
        std::max({polygon({link, bar}, {{-.0095f, .006f}, {.0095f, .006f}, {.0065f, .024f}, {-.0060f, .013f}}),
                  std::fabs(g.x) - .0062f, .13f - g.y});
    join(h, tooth, Steel, Hand);
    return h;
}

Hit launcher(V3 q) { // on the right hand, mirrored onto the left one
    const V3 g = handSpace(q);
    Hit h;
    float cuff = chamferBoth(std::hypot(g.x * .92f, g.z + .002f) - .058f, std::fabs(g.y + .065f) - .038f, .006f);
    cuff = groove(cuff, std::fabs(g.y + .065f) - .014f, .002f, .004f);
    for (int i = 0; i < 6; ++i) {
        const float a = kTau * float(i) / 6;
        cuff = bolt(cuff, g, {.063f * std::cos(a), -.065f, .058f * std::sin(a)}, {std::cos(a), 0, std::sin(a)}, .009f);
    }
    join(h, cuff, Steel, HandR);
    // Revolving drum.
    const float r = std::hypot(g.x, g.z), a = std::atan2(g.z, g.x);
    float drum = std::max(r - .080f, std::fabs(g.y - .070f) - .062f);
    drum = chamferBoth(r - .080f, std::fabs(g.y - .070f) - .062f, .010f);
    const float u = wrap(a, kTau / 6), off = wrap(a + kTau / 12, kTau / 6);
    drum = std::max(drum, -std::hypot(r * std::cos(off) - .090f, r * std::sin(off)) + .0200f);
    const float chamber = std::hypot(r * std::cos(u) - .050f, r * std::sin(u)) - .0205f;
    drum = sink(drum, std::max(chamber, .122f - g.y));
    join(h, drum, chamber < 0 && g.y > .110f ? Brass : Plate, HandR);
    // Barrel with a heavy muzzle.
    const V3 axis{0, 0, -.012f};
    const float rb = std::hypot(g.x, g.z - axis.z);
    float barrel = chamferBoth(rb - .044f, std::fabs(g.y - .270f) - .140f, .004f);
    barrel = sink(barrel, std::max(std::fabs(wrap(g.y - .27f, .030f)) - .0055f, .0385f - rb));
    float muzzle = chamferBoth(rb - .057f, std::fabs(g.y - .425f) - .036f, .008f);
    muzzle = sink(muzzle, std::max(std::fabs(wrap(std::atan2(g.x, g.z), kTau / 8)) * .055f - .0065f,
                                   std::fabs(g.y - .428f) - .017f));
    barrel = std::max(std::min(barrel, muzzle), -std::max(rb - .034f, .300f - g.y));
    join(h, barrel, Steel, HandR);
    join(h, bevelBox(g - V3{0, .180f, -.066f}, {.016f, .165f, .012f}, .005f), Trim, HandR); // rail
    join(h, bevelBox(g - V3{0, .355f, -.086f}, {.006f, .012f, .014f}, .003f), Trim, HandR);
    static const Curve feed{
        {.060f, -.080f, .030f}, {.098f, -.030f, .050f}, {.100f, .040f, .052f}, {.060f, .120f, .050f}};
    join(h, hose(g, feed, .0105f, 90, .14f), Polymer, HandR);
    return h;
}

constexpr V3 kOgreHead{0, -.030f, .045f}; // how far the head hangs forward of a man's
Hit ogreHead(V3 p) {
    V3 q = (V3{std::fabs(p.x), p.y, p.z} - kHead - kOgreHead) * (1 / 1.14f) + kHead;
    const int side = p.x < 0;
    Hit h = flesh::face(q, side,
                        {.gaunt = .25f,
                         .brow = 1.5f,
                         .jaw = .024f,
                         .open = .010f,
                         .nose = true,
                         .lips = false,
                         .ears = true,
                         .blind = {false, true},
                         .tusk = .062f});
    const V3 s{p.x < 0 ? -q.x : q.x, q.y, q.z};
    h.d = blend(h.d, ellipsoid(q, {0, 1.640f, -.060f}, {.085f, .070f, .050f}), .03f); // rolls of fat at the nape
    int mat = h.mat;
    h.d = flesh::scar(h.d, s, {.052f, 1.785f, .040f}, {.020f, 1.795f, -.060f}, mat, .018f),
    h.d = flesh::scar(h.d, s, {.060f, 1.672f, .080f}, {.030f, 1.752f, .092f}, mat, .016f);
    h.mat = short(mat);
    // An iron jaw, screwed on.
    const V3 j{q.x, q.y + .010f * smooth(-.02f, .08f, q.z), q.z};
    float jaw = std::max(h.d - .0055f, std::max({q.y - 1.606f + .10f * (q.z - .08f), 1.560f - q.y, -.010f - q.z}));
    jaw = groove(jaw, q.x - .026f, .0014f, .004f);
    for (const V3 b : {V3{.052f, 1.598f, .070f}, V3{.076f, 1.600f, .022f}})
        jaw = bolt(jaw, j, b, {.8f, .1f, .6f}, .0065f);
    if (jaw < h.d)
        h.d = jaw, h.mat = Steel;
    // The right eye is a lens.
    if (side) {
        const V3 at{.0320f, 1.686f, .088f}, out{.22f, 0, 1};
        const V3 n = normalize(out);
        const float along = dot(q - at, n), r = length(q - at - n * along);
        float rim = std::max(r - .021f, std::fabs(along - .010f) - .016f);
        rim = std::max(rim, -std::max(r - .014f, .016f - along));
        rim = sink(rim,
                   std::max(std::fabs(wrap(std::atan2(q.y - at.y, q.x - at.x), kTau / 8)) * .02f - .002f, .0185f - r));
        join(h, rim, Steel, Head), join(h, std::max(r - .0145f, std::fabs(along) - .017f), Light, Head);
        join(h, bevelBox(q - V3{.060f, 1.694f, .064f}, {.022f, .006f, .014f}, .003f), Steel, Head);
    }
    // Ports in the skull.
    if (!side)
        for (int i = 0; i < 2; ++i) {
            const V3 at{.055f + .010f * float(i), 1.780f - .034f * float(i), -.050f - .026f * float(i)},
                n = normalize(at - V3{0, 1.70f, -.01f});
            join(h, cylinder(q, at - n * .006f, at + n * .012f, .012f, .003f), Steel, Head);
        }
    h.d *= 1.14f;
    return h;
}

// ---- Zombie -------------------------------------------------------------------------------------------------------
constexpr Shape kStarved{.bulk = .80f, .belly = -.010f, .cut = 1.7f, .waist = .84f};

Hit corpse(V3 p) {
    const Half f(p);
    const V3 q = f.q;
    const int side = f.side;
    Hit h = body(q, side, kStarved);
    h.mat = Skin;
    if (fine)
        h.d -= flesh::ribs(q, .0075f);
    // Collarbones, hip bones and the ladder of the spine stand out.
    join(h, capsule(q, {.022f, 1.492f, .030f}, {.170f, 1.488f, -.004f}, .0095f), Skin, Chest, .012f);
    join(h, ellipsoid(q, {.100f, .990f, .052f}, {.028f, .040f, .024f}, euler(0, 0, -24)), Skin, Pelvis, .02f);
    if (q.z < 0 && q.y > 1.0f && q.y < 1.52f)
        join(h,
             ellipsoid(V3{q.x, wrap(q.y, .042f), q.z + .074f + .020f * smooth(1.05f, 1.35f, q.y)},
                       {.012f, .015f, .016f}),
             Skin,
             q.y > 1.30f   ? Chest
             : q.y > 1.16f ? Ribs
                           : Spine,
             .012f);
    // ---- Skin hangs in patches; muscle shows between them ----
    const float patch =
        fbm(p * V3{6.5f, 5.f, 6.5f} + V3{3, 8, 1}, 3) + .10f * smooth(1.25f, 1.45f, q.y) * (side ? 1.f : -.4f);
    const float bare = smooth(.580f, .592f, patch);
    h.d += .0042f * bare - .0020f * band(patch - .575f, .004f, .010f);
    if (bare > .5f)
        h.mat = Flesh, h.d -= fine ? .0018f * noise(p * V3{90, 18, 90}) : 0;
    // ---- The chest is open on the left ----
    if (p.x > -.01f && q.y > 1.10f && q.y < 1.42f && q.z > 0) {
        const float hole =
            ellipsoid(p, {.072f, 1.262f, .086f}, {.052f, .092f, .062f}, euler(0, 18, 10)) + .006f * snoise(p * 42.f);
        const float before = h.d;
        h.d = carve(h.d, hole, .006f);
        if (h.d > before + .0005f || (hole < .006f && h.d > -.004f))
            h.mat = Flesh;
        const V3 w = p + V3{snoise(p * 16.f), snoise(p * 16.f + V3{5, 5, 5}), 0} * .012f;
        const float gut =
            std::hypot(std::fabs(wrap(w.y + .4f * w.x, .034f)), w.z - .056f - .008f * std::sin(w.x * 70)) - .0155f;
        if (hole < .004f)
            join(h, std::max(gut, hole + .001f), Slime, Ribs);
        for (int i = 0; i < 4; ++i) {
            const float y = 1.325f - .036f * float(i);
            join(h,
                 std::min(
                     capsule(p, {.125f, y - .012f, .060f}, {.082f, y - .026f, .100f}, .0068f),
                     capsule(p, {.082f, y - .026f, .100f}, {.024f + (i == 1 ? .030f : 0), y - .012f, .108f}, .0062f)),
                 Tooth, Ribs);
        }
    }
    if (side && q.y < .44f && q.y > .10f) { // the right shin is bare to the bone
        const float gone = band(q.y - .285f, .070f, .05f) * smooth(-.012f, .012f, q.z);
        const float bone_ = blend(cone(q, kKnee, kAnkle, .021f, .016f), 1e3f, .01f);
        if (gone > 0)
            h.d = mix(h.d, std::max(h.d, bone_ - .003f + .018f * (1 - gone)), smooth(0, .3f, gone)),
            h.mat = bone_ < .006f ? Tooth : Flesh;
    }
    // ---- What is left of the trousers ----
    const float ragged = (side ? .52f : .33f) +
                         .10f * noise(V3{std::atan2(q.x - .12f, q.z) * 2.2f, side ? 4.f : 1.f, 0}) +
                         .04f * noise(V3{std::atan2(q.x - .12f, q.z) * 9, 0, 2});
    if (q.x < .27f && q.y < 1.005f && q.y > ragged) {
        const float hole = noise(p * V3{10, 7, 10} + V3{1, 4, 7});
        if (hole < .73f) {
            h.mat = Cloth;
            h.d -= (.009f + folds(p, q.y - .58f, .012f, .14f) + folds(p, q.y - .92f, .011f, .10f)) *
                       smooth(.73f, .70f, hole) +
                   .004f * smooth(ragged + .03f, ragged, q.y);
        }
    }
    return h;
}

Hit deadHands(V3 p) {
    const Half f(p);
    const V3 q = f.q;
    const int side = f.side;
    Hit h;
    if (q.x > .40f && q.y > .8f) {
        const auto [skin, horn] = talons(handSpace(q), 1.04f, .034f, 1.1f);
        join(h, skin + .0010f * noise(p * 60.f), side ? Flesh : Skin, Hand + side), join(h, horn, Horn, Hand + side);
        // Shackles; a few links still hang from the left one.
        const V3 g = handSpace(q);
        float ring = chamferBoth(std::fabs(std::hypot(g.x * .84f, g.z + .002f) - .040f) - .0050f,
                                 std::fabs(g.y + .030f) - .017f, .003f);
        ring = std::min(ring, bevelBox(g - V3{.050f, -.030f, 0}, {.010f, .017f, .011f}, .003f));
        join(h, ring, Steel, Twist + side);
        for (int i = 0; i < (side ? 2 : 4); ++i) {
            const V3 c = q - V3{.600f + .008f * float(i), 1.052f - .029f * float(i), .010f};
            const V3 r = i % 2 ? V3{c.y, c.x, c.z} : V3{c.y, c.z, c.x};
            join(h, std::hypot(std::hypot(std::max(std::fabs(r.x) - .009f, 0.f), r.y) - .0095f, r.z) - .0036f, Steel,
                 Twist + side);
        }
    }
    if (q.y < .16f) {
        const auto [skin, nail] = flesh::foot(q, -.003f);
        join(h, skin, side ? Skin : Flesh, q.z > .105f ? Toe + side : Foot + side), join(h, nail, Horn, Toe + side);
    }
    return h;
}

Hit deadHead(V3 p) {
    const V3 q{std::fabs(p.x), p.y, p.z};
    const int side = p.x < 0;
    Hit h = flesh::face(q, side,
                        {.gaunt = 1,
                         .brow = .5f,
                         .jaw = -.004f,
                         .open = .030f,
                         .nose = false,
                         .lips = false,
                         .ears = false,
                         .blind = {true, false}});
    if (h.mat == Skin) {
        const float patch = fbm(p * 13.f + V3{1, 6, 2}, 3);
        if (patch > .55f)
            h.mat = Flesh, h.d += .0028f * smooth(.55f, .565f, patch);
    }
    // A frame screwed to the skull.
    const V3 c = q - V3{0, 1.742f + .10f * q.z, -.004f};
    const float ring = std::hypot(c.x, c.z * .86f) - .102f;
    float halo = chamferBoth(std::fabs(ring) - .0040f, std::fabs(c.y) - .0085f, .002f);
    halo =
        sink(halo, std::max(std::fabs(wrap(std::atan2(c.x, c.z), kTau / 24)) * .1f - .0032f, std::fabs(c.y) - .0032f));
    join(h, halo, Steel, Head);
    for (const float a : {.62f, 2.35f}) {
        const V3 out{std::sin(a), 0, std::cos(a) * 1.16f},
            at = V3{0, 1.742f + .0116f * std::cos(a) * 1.0f, -.004f} + out * .102f;
        join(h,
             std::min(cylinder(q, at - out * .034f, at + out * .020f, .0042f, .001f),
                      cylinder(q, at + out * .012f, at + out * .024f, .0085f, .002f)),
             Steel, Head);
    }
    if (!side) { // wires into the crown
        static const Curve a{
            {.030f, 1.800f, .010f}, {.052f, 1.842f, -.018f}, {.062f, 1.800f, -.074f}, {.040f, 1.700f, -.108f}},
            b{{.052f, 1.788f, -.014f}, {.084f, 1.812f, -.040f}, {.070f, 1.740f, -.092f}, {.030f, 1.640f, -.080f}};
        join(h, std::min(hose(p, a, .0042f), hose(p, b, .0036f)), Polymer, Head);
    }
    return h;
}

Hit gobbet(V3 p) { // a handful of itself, ready to be thrown
    const V3 w = p + V3{snoise(p * 26.f), snoise(p * 26.f + V3{3, 3, 3}), snoise(p * 26.f + V3{7, 7, 7})} * .016f;
    Hit h;
    join(h, ellipsoid(w, {.044f, .034f, .052f}), Flesh, Weapon);
    join(h, capsule(w, {-.03f, .012f, -.03f}, {.03f, -.012f, .062f}, .009f), Tooth, Weapon);
    join(h, capsule(w, {.02f, .01f, .03f}, {.045f, -.04f, .05f}, .010f), Slime, Weapon, .008f);
    return h;
}

} // namespace

Character ogre() {
    Character c;
    c.file = "ogre.mdl";
    constexpr float size = 2.02f / 1.80f;
    c.rig = skeleton(size);
    const Fit fit{size};
    const auto hand = [](Hit (*part)(V3), bool right) {
        return [part, right](V3 p) {
            p = p * (1 / size);
            Hit h = part(right ? mirror(p) : p);
            h.d *= size;
            return h;
        };
    };
    const auto around = [&](V3 lo, V3 hi, bool right) { // a box in the axes of the hand
        Bounds b;
        for (int i = 0; i < 8; ++i) {
            const V3 g{i & 1 ? hi.x : lo.x, i & 2 ? hi.y : lo.y, i & 4 ? hi.z : lo.z},
                at = kWrist + rotate(kHandTurn, {-g.x, g.y, g.z});
            b.add((right ? mirror(at) : at) * size);
        }
        return b;
    };
    c.layers = {{.name = "body",
                 .field = fit.field(bruteBody),
                 .box = fit.box({-.64f, .16f, -.24f}, {.64f, 1.68f, .27f}),
                 .cell = .0052f,
                 .triangles = 5600,
                 .share = 1},
                {.name = "gear",
                 .field = fit.field(butcherGear),
                 .box = fit.box({-.40f, 0, -.36f}, {.40f, 1.72f, .27f}),
                 .cell = .0036f,
                 .triangles = 5200,
                 .soft = 0},
                {.name = "apron",
                 .field = fit.field(apron),
                 .box = fit.box({-.23f, .38f, 0}, {.23f, 1.43f, .30f}),
                 .cell = .0048f,
                 .triangles = 2800,
                 .share = .8f,
                 .soft = .10f},
                {.name = "head",
                 .field = fit.field(ogreHead),
                 .box = fit.box({-.12f, 1.50f, -.09f}, {.12f, 1.82f, .21f}),
                 .bone = Head,
                 .cell = .0030f,
                 .triangles = 4600,
                 .share = 1.5f},
                {.name = "chainsaw",
                 .field = hand(chainsaw, false),
                 .box = around({-.10f, -.12f, -.15f}, {.11f, .82f, .10f}, false),
                 .bone = Hand,
                 .cell = .0030f,
                 .triangles = 3800,
                 .share = .85f,
                 .apart = true},
                {.name = "launcher",
                 .field = hand(launcher, true),
                 .box = around({-.12f, -.12f, -.12f}, {.12f, .47f, .10f}, true),
                 .bone = HandR,
                 .cell = .0032f,
                 .triangles = 3400,
                 .share = .85f,
                 .apart = true}};
    const Scheme scheme{.cloth = hex(0x4c4334),
                        .plate = hex(0x7a5a1e),
                        .trim = hex(0x3a3d30),
                        .light = hex(0xff3010),
                        .leather = hex(0x3a2216),
                        .skin = hex(0x96806a),
                        .mottle = hex(0x6e3a30),
                        .wear = 1.2f,
                        .dirt = 1.4f,
                        .wet = .45f,
                        .vein = .5f};
    c.paint = [scheme](const Spot &s) {
        Paint m = paint(s, scheme);
        const V3 q = s.p * (1 / size);
        if (s.mat == Eye)
            m = {hex(0xd8c890), .08f, 0, .10f};
        // Blood: down the apron, on the saw and up the arm that holds it.
        const float run = noise(q * V3{46, 5, 46}), pool = fbm(q * 7.f + V3{4, 1, 9}, 3);
        float blood = 0;
        if (s.layer == 2)
            blood = smooth(.56f, .64f, .62f * pool + .42f * run + .10f * smooth(1.2f, .8f, q.y));
        if (s.layer == 4)
            blood = smooth(.50f, .62f, pool + .12f * run) * (s.mat == Blade || s.mat == Steel ? .85f : .55f);
        if (s.layer == 0 && s.mat == Skin)
            blood = .8f * smooth(.60f, .72f, pool + .5f * smooth(.36f, .60f, q.x));
        m.color = mix(m.color, hex(0x3c0705) * (.6f + .6f * run), .85f * blood),
        m.rough = mix(m.rough, .22f, .7f * blood), m.metal *= 1 - .8f * blood;
        return m;
    };
    c.relief = relief;
    const motion::Grasp saw{{.330f, 1.020f, .300f}, {.95f, .15f, .10f}, {-.10f, -.22f, .97f}, {.70f, -.35f, -.8f}},
        gun{{-.335f, 1.010f, .265f}, {-.95f, .15f, .05f}, {.06f, -.34f, .94f}, {-.70f, -.35f, -.8f}};
    motion::Fighter f{
        .figure = {.size = size,
                   .walkSpeed = .8f,
                   .runSpeed = 2.6f,
                   .stance = .200f,
                   .crouch = .065f,
                   .lean = 10,
                   .weight = 1.5f,
                   .stagger = .11f},
        .stand = {{}, {5, -14, 0}, {15, 4, 0}, {4, 0, 0}, saw, gun},
        .walk = {{}, {2, 0, 0}, {16, 2, 0}, {4, 0, 0}, saw, gun},
        .run = {{0, -.01f, 0},
                {5, 0, 0},
                {25, 0, 0},
                {4, 0, 0},
                {{.300f, 1.260f, .330f}, {.95f, .1f, 0}, {-.18f, .30f, .94f}, {.9f, -.2f, -.6f}},
                {{-.340f, 1.060f, .230f}, {-.95f, .15f, .05f}, {.06f, -.10f, .99f}, {-.75f, -.2f, -.8f}}}};
    f.swing = {.010f, .012f, .045f}, f.breath = 1.4f;
    const motion::Posture guard = f.stand;
    motion::Posture aim = guard, kick = guard, hurt = guard;
    aim.hips = {.01f, -.02f, .02f}, aim.pelvis = {4, 6, 0}, aim.chest = {8, 26, 0},
    aim.right = {{-.215f, 1.300f, .420f}, {-.97f, .1f, 0}, {.02f, .06f, .99f}, {-.8f, -.5f, -.2f}},
    aim.left.at = {.350f, 1.040f, .200f};
    kick = aim, kick.hips = {-.01f, -.02f, -.05f}, kick.chest = {-6, 20, -3}, kick.head = {-4, 0, 0},
    kick.right.at = {-.225f, 1.345f, .330f}, kick.right.fingers = {.02f, .34f, .94f};
    f.attack = {{0, guard}, {1.3f, aim}, {2, aim}, {2.5f, kick}, {3.4f, aim}, {5, guard}};
    hurt.hips = {.03f, -.03f, -.07f}, hurt.chest = {-10, -28, -8}, hurt.head = {-10, -24, 10},
    hurt.left.at = {.360f, 1.160f, .240f}, hurt.right.at = {-.360f, 1.060f, .200f};
    f.pain = {{0, guard}, {1.2f, hurt}, {4, guard}};
    f.death = motion::Fall::Front, f.girth = 1.55f;
    c.animate = [f](Pose &pose, const Clip &clip, float u) { motion::fighter(pose, clip, u, f); };
    c.clips = {{"stand", 0, 9, true},    {"walk", 9, 16, true},  {"run", 25, 8, true},
               {"attack", 61, 6, false}, {"pain", 67, 5, false}, {"death", 112, 14, false}};
    c.frames = 126;
    return c;
}

Character zombie() {
    Character c;
    c.file = "zombie.mdl";
    constexpr float size = 1.70f / 1.80f;
    c.rig = skeleton(size);
    const Fit fit{size};
    c.layers = {{.name = "body",
                 .field = fit.field(corpse),
                 .box = fit.box({-.62f, .05f, -.18f}, {.62f, 1.66f, .18f}),
                 .cell = .0042f,
                 .triangles = 7200,
                 .share = 1},
                {.name = "hands",
                 .field = fit.field(deadHands),
                 .box = fit.box({-.76f, 0, -.10f}, {.76f, 1.14f, .22f}),
                 .cell = .0028f,
                 .triangles = 4200,
                 .share = 1.1f,
                 .soft = .006f},
                {.name = "head",
                 .field = fit.field(deadHead),
                 .box = fit.box({-.13f, 1.53f, -.14f}, {.13f, 1.86f, .16f}),
                 .bone = Head,
                 .cell = .0025f,
                 .triangles = 5000,
                 .share = 1.6f},
                {.name = "gobbet",
                 .field = gobbet,
                 .box = {{-.08f, -.08f, -.09f}, {.08f, .08f, .10f}},
                 .bone = Weapon,
                 .cell = .0032f,
                 .triangles = 700,
                 .share = .8f,
                 .apart = true}};
    const Scheme scheme{.cloth = hex(0x5c5f58),
                        .light = hex(0xb8ff4a),
                        .skin = hex(0x8d8a70),
                        .mottle = hex(0x54383c),
                        .flesh = hex(0x5a1f19),
                        .wear = 1.1f,
                        .dirt = 1.4f,
                        .wet = .55f,
                        .vein = .9f};
    c.paint = [scheme](const Spot &s) {
        Paint m = paint(s, scheme);
        const V3 q = s.p * (1 / size);
        if (s.mat == Eye)
            m = {hex(0xc8ff60), .08f, 0,
                 .75f * smooth(.012f, .004f, std::hypot(std::fabs(q.x) - .033f, q.y - 1.684f)) + .15f};
        if (s.mat == Slime)
            m.color = mix(m.color, hex(0x76803a), .38f), m.glow = .05f;
        if (s.mat == Cloth) { // stains that have dried
            const float stain = fbm(q * 9.f, 3);
            m.color = mix(m.color, hex(0x3a1710), .8f * smooth(.50f, .62f, stain + .15f * smooth(.75f, 1.0f, q.y)));
        }
        return m;
    };
    c.relief = relief;
    const motion::Grasp left{{.215f, 1.285f, .400f}, {-.80f, .55f, .10f}, {.04f, -.38f, .92f}, {.55f, -1, -.10f}},
        right{{-.275f, 1.000f, .215f}, {.70f, .30f, .55f}, {-.02f, -.82f, .56f}, {-.70f, -.30f, -.8f}};
    motion::Fighter f{.figure = {.size = size,
                                 .walkSpeed = .65f,
                                 .runSpeed = 2.1f,
                                 .stance = .125f,
                                 .crouch = .075f,
                                 .lean = 14,
                                 .weight = .9f,
                                 .stagger = .10f},
                      .stand = {{0, -.01f, 0}, {8, -14, 0}, {27, 6, 6}, {-4, 6, -9}, left, right},
                      .walk = {{0, -.01f, 0}, {6, 0, 0}, {27, 4, 5}, {-6, 4, -9}, left, right},
                      .run = {{0, -.02f, 0},
                              {8, 0, 0},
                              {33, 2, 3},
                              {-10, 0, -6},
                              {{.200f, 1.310f, .440f}, {-.80f, .5f, 0}, {.02f, .05f, .99f}, {.85f, -.5f, -.3f}},
                              {{-.215f, 1.250f, .410f}, {.80f, .5f, 0}, {-.02f, -.10f, .99f}, {-.85f, -.5f, -.3f}}}};
    f.swing = {.012f, .02f, .050f}, f.breath = 1.6f;
    const motion::Posture guard = f.stand;
    motion::Posture dig = guard, tear = guard, wind = guard, release = guard, follow = guard, hurt = guard;
    dig.chest = {34, 12, 6}, dig.head = {22, 6, -4},
    dig.right = {{.030f, 1.205f, .200f}, {.25f, .9f, .2f}, {.75f, .05f, -.60f}, {-.9f, -.35f, -.1f}},
    dig.left.at = {.230f, 1.160f, .240f};
    tear = dig, tear.chest = {20, -10, -4}, tear.head = {6, 10, 4},
    tear.right = {{-.170f, 1.240f, .330f}, {.35f, .85f, .3f}, {.55f, .25f, .70f}, {-.9f, -.4f, -.2f}};
    wind.hips = {-.01f, 0, -.04f}, wind.chest = {2, -38, -6}, wind.head = {0, 10, 0},
    wind.left = {{.180f, 1.330f, .420f}, {-.6f, .75f, 0}, {-.05f, .05f, .99f}, {.8f, -.6f, 0}},
    wind.right = {{-.340f, 1.600f, -.120f}, {.60f, .60f, .1f}, {-.10f, .75f, -.60f}, {-1, .10f, -.1f}};
    release.hips = {.01f, -.04f, .09f}, release.pelvis = {12, 4, 0}, release.chest = {36, 30, 4},
    release.head = {-12, -8, 0},
    release.left = {{.300f, 1.120f, .100f}, {-.6f, .5f, .5f}, {.1f, -.6f, .75f}, {.8f, -.2f, -.8f}},
    release.right = {{-.085f, 1.455f, .520f}, {.85f, .4f, 0}, {.05f, .25f, .97f}, {-.8f, -.5f, 0}};
    follow = release, follow.chest = {40, 38, 5},
    follow.right = {{.060f, 1.180f, .440f}, {.80f, .5f, 0}, {.25f, -.60f, .75f}, {-.8f, -.5f, 0}};
    f.attack = {{0, guard},
                {2.4f, dig},
                {3.6f, dig},
                {5, tear},
                {7.6f, wind, {}, {}},
                {8.4f, wind, {0, 0, .05f}},
                {10, release, {0, 0, .10f}},
                {10.9f, follow, {0, 0, .10f}},
                {12, guard}};
    hurt.hips = {.02f, -.03f, -.08f}, hurt.chest = {-6, -30, -12}, hurt.head = {-24, -26, 16},
    hurt.left.at = {.320f, 1.260f, .240f}, hurt.right.at = {-.330f, 1.120f, .120f};
    motion::Posture bent = guard;
    bent.hips = {0, -.05f, .02f}, bent.chest = {46, 14, 8}, bent.head = {14, 10, -14};
    f.pain = {{0, guard}, {1.6f, hurt}, {5, bent}, {8, bent}, {11, guard}};
    f.death = motion::Fall::Side, f.girth = .85f;
    f.extra = [](motion::Biped &b, const Clip &clip, float u) {
        const float key = std::string_view(clip.name) == "attack" ? u * float(clip.count - 1) : -1;
        const bool held = key > 3.4f && key < 9.8f;
        const motion::Grip palm{{0, 0, 0}, {1, 0, 0}, {0, 0, 1}, {0, -1, 0}};
        b.weaponInHand(palm);
        const float k = held ? smooth(3.4f, 4.2f, key) + .02f : .02f; // too small to be seen when there is none
        b.p.scale[Weapon] = {k, k, k};
    };
    c.animate = [f](Pose &pose, const Clip &clip, float u) { motion::fighter(pose, clip, u, f); };
    c.clips = {{"stand", 0, 15, true},    {"walk", 15, 19, true},  {"run", 34, 18, true},
               {"attack", 52, 13, false}, {"pain", 91, 12, false}, {"death", 162, 10, false}};
    c.frames = 172;
    return c;
}
