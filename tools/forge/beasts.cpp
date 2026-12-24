// Beasts: the war hound, the fiend, the shambler and the brood mother.

#include "cast.h"
#include "creature.h"
#include "flesh.h"

namespace {
using namespace gear;
using human::Half;

// Two rows of bent claws on a paw. `at` is the middle of the pads.
struct Paw {
    float skin, claw;
};
Paw paw(V3 q, V3 at, float size, float claw, int toes = 4) {
    const V3 p = (q - at) * (1 / size);
    float d = ellipsoid(p, {0, .010f, -.012f}, {.036f, .028f, .040f}), horn = 1e9f;
    for (int i = 0; i < toes; ++i) {
        const float u = float(i) - float(toes - 1) * .5f, x = u * .0205f, z = .040f - .008f * u * u;
        d = blend(d, cone(p, {x * .7f, .016f, 0}, {x, .012f, z}, .0145f, .0125f), .006f);
        d = blend(d, ellipsoid(p, {x, .008f, z + .010f}, {.0112f, .0115f, .015f}), .004f);
        const float c = claw / size;
        horn = std::min(horn, spike(p, {x, .014f, z + .014f}, {x * 1.06f, .016f, z + .018f + c * .6f},
                                    {x * 1.1f, -.004f, z + .020f + c}, .0068f));
    }
    return {std::max(d, -.0125f - p.y) * size, horn * size};
}

// ---- Hound ------------------------------------------------------------------------------------------------------
namespace hound {
enum Bones {
    Root,
    Body,
    Hips,
    Chest,
    Neck,
    Neck2,
    Head,
    Jaw,
    Scap,
    ScapR,
    Upper,
    UpperR,
    Fore,
    ForeR,
    Wrist,
    WristR,
    Paw_,
    PawR,
    Thigh,
    ThighR,
    Shank,
    ShankR,
    Hock,
    HockR,
    Hind,
    HindR,
    Tail,
    Tail1,
    Tail2,
    Tail3
};
constexpr V3 kShoulder{.098f, .545f, .245f}, kElbow{.106f, .445f, .085f}, kWrist{.110f, .205f, .125f},
    kPaw{.112f, .040f, .150f}, kHip{.082f, .605f, -.42f}, kStifle{.116f, .415f, -.315f}, kHock{.118f, .235f, -.515f},
    kHind{.120f, .040f, -.470f};
constexpr V3 kTail[]{
    {0, .655f, -.540f}, {0, .605f, -.640f}, {0, .550f, -.725f}, {0, .505f, -.805f}, {0, .490f, -.900f}};

Skeleton skeleton() {
    Skeleton s;
    s.add("root", -1, {}), s.add("body", Root, {0, .630f, -.10f}), s.add("hips", Body, {0, .635f, -.26f}),
        s.add("chest", Body, {0, .640f, .02f}), s.add("neck", Chest, {0, .655f, .235f}),
        s.add("neck2", Neck, {0, .735f, .345f});
    s.add("head", Neck2, {0, .820f, .455f}), s.add("jaw", Head, {0, .800f, .485f});
    const auto pair = [&](const char *name, int parent, V3 at, bool sided) {
        s.add(std::string(name) + "_L", parent, at), s.add(std::string(name) + "_R", parent + sided, mirror(at));
    };
    pair("scapula", Chest, {.080f, .680f, .120f}, false), pair("upper", Scap, kShoulder, true),
        pair("fore", Upper, kElbow, true), pair("wrist", Fore, kWrist, true), pair("paw", Wrist, kPaw, true);
    pair("thigh", Hips, kHip, false), pair("shank", Thigh, kStifle, true), pair("hock", Shank, kHock, true),
        pair("hind", Hock, kHind, true);
    for (int i = 0; i < 4; ++i)
        s.add("tail_" + std::to_string(i), i ? Tail + i - 1 : int(Hips), kTail[i]);
    return s;
}

Hit body(V3 p) {
    const Half f(p);
    const V3 q = f.q;
    const int side = f.side;
    Hit h;
    join(h, ellipsoid(q, {0, .600f, .075f}, {.126f, .170f, .250f}, euler(-6)), Skin, Chest);
    join(h, ellipsoid(q, {0, .510f, .165f}, {.076f, .105f, .150f}), Skin, Chest, .06f);
    join(h, cone(q, {0, .640f, -.06f}, {0, .645f, -.36f}, .104f, .088f), Skin, Body, .06f);
    join(h, ellipsoid(q, {0, .628f, -.430f}, {.096f, .096f, .130f}), Skin, Hips, .05f);
    join(h, belly(q, {.030f, .745f, .150f}, {.042f, .705f, -.40f}, .024f, .040f), Skin, Body, .03f);
    if (q.z > .10f) { // neck
        const V3 a{0, .645f, .200f}, b{0, .815f, .440f};
        join(h, cone(q, a, b, .106f, .070f), Skin, onLine(q, a, b).t < .55f ? Neck : Neck2, .05f);
        join(h, belly(q, {.058f, .600f, .260f}, {.044f, .815f, .445f}, .020f, .034f), Skin, Neck, .016f);
        join(h, belly(q, {.018f, .540f, .290f}, {.022f, .775f, .455f}, .016f, .026f), Skin, Neck, .014f);
    }
    if (q.x > .02f && q.z > -.13f && q.z < .44f) {
        join(h, ellipsoid(q, {.092f, .612f, .160f}, {.040f, .128f, .076f}, euler(-18, 0, -6)), Skin, Scap + side,
             .022f);
        join(h, ellipsoid(q, {.100f, .545f, .222f}, {.042f, .068f, .058f}), Skin, Upper + side, .022f);
        join(h, cone(q, kShoulder, kElbow, .055f, .042f), Skin, Upper + side, .02f);
        join(h, belly(q, {.106f, .600f, .095f}, {.110f, .452f, .052f}, .020f, .044f), Skin, Upper + side, .016f);
        if (!side) { // the right foreleg is a machine: see the harness
            join(h, ball(q, kElbow + V3{0, .004f, -.014f}, .036f), Skin, Fore, .012f);
            join(h, cone(q, kElbow, kWrist, .039f, .0245f), Skin, Fore, .018f);
            join(h, belly(q, {.114f, .440f, .102f}, {.112f, .270f, .126f}, .015f, .033f, .3f), Skin, Fore, .012f);
            join(h, belly(q, {.108f, .430f, .066f}, {.110f, .290f, .098f}, .013f, .025f, .35f), Skin, Fore, .010f);
            join(h, ball(q, kWrist, .0275f), Skin, Wrist, .012f);
            join(h, cone(q, kWrist, kPaw + V3{0, .022f, -.004f}, .0245f, .0225f), Skin, Wrist, .012f);
            const Paw k = paw(q, {.112f, .0145f, .172f}, 1.14f, .026f);
            join(h, k.skin, Skin, Paw_, .014f), join(h, k.claw, Horn, Paw_);
        } else
            join(h, cone(q, kElbow, mix(kElbow, kWrist, .22f), .037f, .030f), Flesh, ForeR, .014f);
    }
    if (q.x > .01f && q.z < -.15f) {
        join(h, ellipsoid(q, {.086f, .540f, -.408f}, {.050f, .135f, .108f}, euler(16, 0, -6)), Skin, Thigh + side,
             .03f);
        join(h, cone(q, kHip, kStifle, .068f, .046f), Skin, Thigh + side, .026f);
        join(h, belly(q, {.098f, .590f, -.490f}, {.116f, .360f, -.425f}, .020f, .040f), Skin, Thigh + side, .016f);
        join(h, ball(q, kStifle, .042f), Skin, Shank + side, .02f);
        join(h, cone(q, kStifle, kHock, .042f, .0235f), Skin, Shank + side, .018f);
        join(h, belly(q, {.118f, .400f, -.350f}, {.118f, .290f, -.470f}, .015f, .033f, .35f), Skin, Shank + side,
             .012f);
        join(h, capsule(q, {.117f, .335f, -.478f}, {.118f, .252f, -.552f}, .0080f), Skin, Shank + side, .010f);
        join(h, cone(q, kHock + V3{0, .004f, -.012f}, kHind + V3{0, .022f, -.006f}, .0255f, .0215f), Skin, Hock + side,
             .012f);
        const Paw k = paw(q, {.120f, .0145f, -.452f}, 1.08f, .024f);
        join(h, k.skin, Skin, Hind + side, .014f), join(h, k.claw, Horn, Hind + side);
    }
    if (q.z < -.46f && q.y > .40f) { // a bony tail
        float best = 1e9f;
        int bone = Tail;
        for (int i = 0; i < 4; ++i) {
            const float d = cone(q, kTail[i], kTail[i + 1], .030f - .006f * float(i), .024f - .006f * float(i));
            if (d < best)
                best = d, bone = Tail + i;
        }
        const float along = (q.z + .54f) / -.36f;
        best -= .0045f * smooth(-.2f, .8f, std::cos(q.z * kTau / .030f)) * smooth(-.05f, .1f, along);
        join(h, best, Skin, bone, .02f);
    }
    if (fine) { // ribs, sinew and the wrinkles over the joints
        const float line = q.z + .30f * (q.y - .60f);
        const float mask = smooth(-.13f, -.07f, q.z) * smooth(.15f, .10f, q.z) * smooth(.46f, .52f, q.y) *
                           smooth(.72f, .66f, q.y) * smooth(.05f, .08f, q.x);
        h.d -= .0065f * smooth(-.2f, .8f, std::cos(line * kTau / .037f)) * mask + .0016f * sq(ridge(p * 20.f, 2));
        if (h.mat == Skin) {
            const float patch = fbm(p * V3{6, 6, 5} + V3{3, 1, 6}, 3) +
                                .12f * smooth(.05f, .30f, q.z) * smooth(.52f, .66f, q.y) +
                                .05f * smooth(-.30f, -.42f, q.z);
            const float bare = smooth(.600f, .612f, patch);
            h.d += .0032f * bare - .0018f * band(patch - .594f, .004f, .010f);
            if (bare > .5f)
                h.mat = Flesh, h.d -= .0016f * noise(p * V3{90, 40, 20});
        }
    }
    return h;
}

Hit harness(V3 p) {
    const Half f(p);
    const V3 q = f.q;
    Hit h;
    // ---- Plates bolted along the spine, each with a fin ----
    if (q.y > .62f && q.x < .10f)
        for (int i = 0; i < 9; ++i) {
            const float t = float(i) / 8, z = mix(.190f, -.510f, t),
                        y = .762f - .030f * t - .050f * sq(t) + .012f * std::sin(t * 5);
            const V3 k = Placed{{0, y, z}, euler(4 + 14 * t)}(q);
            if (std::fabs(k.z) > .07f)
                continue;
            float d = both(bevelBox(k, {.042f - .012f * t, .017f, .036f}, .008f),
                           plane(k, {.026f, .010f, 0}, normalize(V3{.75f, .66f, 0})), .004f);
            d = groove(d, k.z - .018f, .0014f, .004f);
            d = bolt(d, k, {.026f - .008f * t, .012f, -.010f}, normalize(V3{.75f, .66f, 0}), .0055f);
            const int bone = z > .0f ? Chest : z > -.24f ? Body : Hips;
            join(h, d, Steel, bone);
            const float fin = std::max(
                polygon({k.z, k.y},
                        {{.024f, .010f}, {-.024f, .010f}, {-.052f, .062f - .020f * t}, {-.014f, .040f - .010f * t}}),
                std::fabs(k.x) - .0050f + .08f * std::max(0.f, k.y - .01f));
            join(h, fin, Steel, bone);
        }
    // ---- Collar with a row of spikes and a lamp ----
    const V3 centre{0, .722f, .322f}, axis = normalize(V3{0, .58f, .81f});
    if (length(q - centre) < .20f) {
        const V3 k = Placed{centre, frameOf(axis, {0, 1, 0})}(q);
        const float r = std::hypot(k.x, k.z * .94f), a = std::atan2(k.x, k.z);
        float ring = chamferBoth(std::fabs(r - .104f) - .0085f, std::fabs(k.y) - .026f, .005f);
        ring = groove(ring, std::fabs(k.y) - .016f, .0013f, .003f);
        join(h, ring, Trim, Neck);
        const float cell = wrap(a, kTau / 9);
        join(h,
             spike(V3{std::sin(cell) * r, k.y, std::cos(cell) * r}, {0, 0, .108f}, {0, .004f, .135f}, {0, .010f, .162f},
                   .0115f),
             Steel, Neck);
        const V3 lamp = q - V3{.098f, .700f, .322f};
        const float box_ = bevelBox(lamp, {.016f, .020f, .024f}, .006f);
        join(h, box_, Polymer, Neck),
            join(h, bevelBox(lamp - V3{.004f, 0, 0}, {.0155f, .012f, .016f}, .004f), Light, Neck);
    }
    static const Curve feed{{.062f, .770f, .285f}, {.090f, .815f, .200f}, {.070f, .790f, .090f}, {.040f, .775f, .030f}};
    join(h, hose(q, feed, .0085f, 110, .13f), Polymer, q.z > .22f ? Neck : Chest);
    // ---- The right foreleg from the elbow down ----
    if (f.side && q.y < .52f && q.z > -.02f) {
        const V3 elbow = kElbow, wrist = kWrist;
        join(h, cylinder(q, elbow - V3{.034f, 0, 0}, elbow + V3{.036f, 0, 0}, .027f, .005f), Steel, ForeR);
        join(h,
             sink(cylinder(q, elbow + V3{.030f, 0, 0}, elbow + V3{.042f, 0, 0}, .019f, .003f),
                  std::fabs(length(q - elbow - V3{.04f, 0, 0}) - .011f) - .002f),
             Trim, ForeR);
        const V3 a = mix(elbow, wrist, .10f);
        for (const float x : {-.017f, .017f})
            join(h, cylinder(q, a + V3{x, 0, .010f}, wrist + V3{x, 0, .004f}, .0095f, .002f), Steel, ForeR);
        join(h, cylinder(q, a + V3{0, 0, -.024f}, mix(a, wrist, .55f) + V3{0, 0, -.022f}, .0140f, .003f), Trim, ForeR),
            join(h, cylinder(q, mix(a, wrist, .5f) + V3{0, 0, -.022f}, wrist + V3{0, .01f, -.016f}, .0080f), Steel,
                 ForeR);
        const V3 k = Placed{mix(elbow, wrist, .45f) + V3{0, 0, .022f}, frameOf(elbow - wrist, {0, 0, 1})}(q);
        float guard = both(bevelBox(k, {.031f, .082f, .010f}, .007f),
                           plane(k, {.018f, 0, .008f}, normalize(V3{.6f, 0, .8f})), .003f);
        join(h, groove(guard, std::fabs(k.y) - .040f, .0013f, .003f), Plate, ForeR);
        join(h, cylinder(q, wrist - V3{.031f, 0, 0}, wrist + V3{.031f, 0, 0}, .021f, .004f), Steel, WristR);
        join(
            h,
            bevelBox(Placed{mix(wrist, kPaw, .52f), frameOf(wrist - kPaw, {0, 0, 1})}(q), {.017f, .066f, .017f}, .006f),
            Trim, WristR);
        join(h, bevelBox(q - V3{.112f, .026f, .160f}, {.036f, .022f, .044f}, .012f), Steel, PawR);
        for (int i = 0; i < 3; ++i) {
            const float x = .112f + .023f * float(i - 1);
            join(h,
                 spike(q, {x, .034f, .186f}, {x + .004f * float(i - 1), .052f, .245f},
                       {x + .006f * float(i - 1), .004f, .262f}, .0125f),
                 Blade, PawR);
        }
    }
    // ---- A plate over the left haunch ----
    if (!f.side && q.z < -.26f && q.y > .40f && q.x > .05f) {
        const float under = body(p).d;
        const float edge = polygon(
            {q.z + .408f, q.y - .560f},
            {{-.062f, .080f}, {.058f, .085f}, {.072f, .010f}, {.030f, -.085f}, {-.030f, -.078f}, {-.076f, .005f}});
        float d = plate(under, .008f, std::max(edge, .055f - q.x), .004f);
        d = groove(d, edge + .014f, .0013f, .003f);
        for (const V2 b : {V2{-.044f, .058f}, V2{.044f, .062f}, V2{.030f, -.056f}, V2{-.026f, -.052f}})
            if (fine && std::hypot(q.z + .408f - b.x, q.y - .560f - b.y) < .007f)
                d -= .004f * smooth(.007f, .004f, std::hypot(q.z + .408f - b.x, q.y - .560f - b.y));
        join(h, d, Plate, Thigh);
    }
    return h;
}

Hit head(V3 p) {
    const V3 q{std::fabs(p.x), p.y, p.z};
    Hit h;
    float d = ellipsoid(q, {0, .842f, .492f}, {.068f, .060f, .086f});
    const float m = clamp01((q.z - .54f) / .19f);
    const V3 s{q.x, q.y - mix(.822f, .798f, m), q.z - .640f};
    d = blend(d, box(s, {mix(.043f, .029f, m), mix(.031f, .022f, m), .096f}, .018f), .030f);
    d = blend(d, capsule(q, {.016f, .872f, .562f}, {.058f, .866f, .522f}, .0125f), .014f);
    d = blend(d, ellipsoid(q, {.050f, .802f, .500f}, {.030f, .044f, .056f}), .014f);
    d = blend(d, capsule(q, {.026f, .824f, .600f}, {.056f, .826f, .530f}, .0095f), .010f);
    d = carve(d, ellipsoid(q, {.047f, .848f, .568f}, {.017f, .0125f, .019f}, euler(0, 30, -14)), .005f);
    d = carve(d, ellipsoid(q, {.012f, .812f, .740f}, {.0055f, .0065f, .012f}), .003f);
    d = std::max(d, -std::max(plane(q, {0, .787f, .52f}, normalize(V3{0, -1, -.10f})) * -1.f - .012f,
                              .53f - q.z)); // flat palate
    int mat = Skin;
    const float raw = q.y - .799f + .06f * (q.z - .60f) + .012f * snoise(p * 50.f); // the lips are gone
    if (q.z > .555f && raw < .006f)
        mat = Flesh, d += .0025f;
    const float ear = std::max(cone(q, {.046f, .885f, .462f}, {.078f, .978f, .418f}, .024f, .004f),
                               -cone(q, {.052f, .900f, .474f}, {.082f, .978f, .432f}, .016f, .003f));
    if (ear < d)
        mat = Skin;
    d = blend(d, ear, .012f);
    if (fine)
        d -= .0014f * sq(ridge(p * 34.f, 2));
    join(h, d, mat, Head);
    join(h, ball(q, {.0445f, .847f, .5575f}, .0130f), Light, Head);
    // ---- Steel: a brace over the snout, the lower jaw and all the teeth ----
    const V3 b = Placed{{0, .826f, .640f}, euler(7)}(q);
    float brace = std::max(shell(box(b - V3{0, -.022f, 0}, {.041f, .036f, .2f}, .018f), .0042f),
                           std::max(std::fabs(std::fabs(b.z) - .036f) - .012f, -.012f - b.y));
    brace = std::min(brace, std::max(shell(box(b - V3{0, -.022f, 0}, {.041f, .036f, .2f}, .018f), .0042f),
                                     std::max(q.x - .009f, std::fabs(b.z) - .075f)));
    join(h, brace, Steel, Head);
    const float jm = clamp01((q.z - .50f) / .22f);
    float jaw = cone(q, {.040f, .786f, .492f}, {.016f, .757f, .712f}, .0185f, .0135f);
    jaw =
        blend(jaw, box(q - V3{0, mix(.770f, .755f, jm), .640f}, {mix(.036f, .020f, jm), .0085f, .080f}, .006f), .008f);
    jaw = groove(jaw, dot(q - V3{0, .765f, .62f}, normalize(V3{0, .3f, 1})), .0014f, .004f);
    join(h, jaw, Steel, Jaw),
        join(h, cylinder(q, {.030f, .792f, .490f}, {.064f, .792f, .490f}, .0165f, .003f), Trim, Jaw);
    for (int i = 0; i < 7; ++i) {
        const float t = float(i) / 6, z = mix(.722f, .572f, t), x = mix(.017f, .037f, std::sqrt(t)),
                    size = i == 1 ? .036f : .013f + .006f * (i % 2);
        join(h,
             spike(q, {x, .789f + .008f * t, z}, {x + .002f, .782f - size * .4f, z + .003f},
                   {x, .785f - size, z - .003f}, i == 1 ? .0062f : .0052f),
             Steel, Head);
        if (i < 6) {
            const float zl = z - .012f, low = i == 0 ? .030f : .011f + .005f * (i % 2);
            join(h,
                 spike(q, {x - .002f, .768f + .010f * t, zl}, {x, .774f + low * .4f, zl + .003f},
                       {x - .001f, .770f + .010f * t + low, zl - .002f}, i == 0 ? .0058f : .0048f),
                 Steel, Jaw);
        }
    }
    return h;
}
} // namespace hound

// ---- Fiend ------------------------------------------------------------------------------------------------------
namespace demon {
enum Bones {
    Root,
    Body,
    Hips,
    Chest,
    Neck,
    Head,
    Jaw,
    Arm,
    ArmR,
    Fore,
    ForeR,
    Hand,
    HandR,
    Thigh,
    ThighR,
    Shank,
    ShankR,
    Hock,
    HockR,
    Toe,
    ToeR,
    Tail,
    Tail1,
    Tail2,
    Tail3
};
constexpr V3 kShoulder{.255f, 1.160f, .140f}, kElbow{.432f, .905f, -.030f}, kWrist{.500f, .650f, .210f},
    kKnuckle{.512f, .582f, .272f}, kHip{.130f, .890f, -.300f}, kKnee{.212f, .610f, .020f}, kHock{.214f, .335f, -.300f},
    kToe{.226f, .055f, -.150f};
constexpr V3 kTail[]{
    {0, .930f, -.400f}, {0, .850f, -.590f}, {0, .755f, -.760f}, {0, .675f, -.920f}, {0, .640f, -1.080f}};
const V3 kFingers = normalize(kKnuckle - kWrist), kPalm{-.35f, -.55f, -.55f};

Skeleton skeleton() {
    Skeleton s;
    s.add("root", -1, {}), s.add("body", Root, {0, 1.00f, -.12f}), s.add("hips", Body, {0, .930f, -.24f}),
        s.add("chest", Body, {0, 1.06f, .00f}), s.add("neck", Chest, {0, 1.190f, .240f}),
        s.add("head", Neck, {0, 1.265f, .390f}), s.add("jaw", Head, {0, 1.240f, .430f});
    const auto pair = [&](const char *name, int parent, V3 at, bool sided) {
        s.add(std::string(name) + "_L", parent, at), s.add(std::string(name) + "_R", parent + sided, mirror(at));
    };
    pair("arm", Chest, kShoulder, false), pair("fore", Arm, kElbow, true), pair("hand", Fore, kWrist, true),
        pair("thigh", Hips, kHip, false), pair("shank", Thigh, kKnee, true), pair("hock", Shank, kHock, true),
        pair("toe", Hock, kToe, true);
    for (int i = 0; i < 4; ++i)
        s.add("tail_" + std::to_string(i), i ? Tail + i - 1 : int(Hips), kTail[i]);
    return s;
}

Hit body(V3 p) {
    const Half f(p);
    const V3 q = f.q;
    const int side = f.side;
    Hit h;
    join(h, ellipsoid(q, {0, 1.085f, .095f}, {.200f, .200f, .255f}, euler(24)), Skin, Chest);
    join(h, ellipsoid(q, {0, 1.225f, .015f}, {.185f, .120f, .205f}, euler(22)), Skin, Chest, .08f);
    join(h, cone(q, {0, 1.030f, -.040f}, {0, .930f, -.280f}, .150f, .122f), Skin, Body, .07f);
    join(h, ellipsoid(q, {0, .895f, -.310f}, {.135f, .122f, .140f}), Skin, Hips, .06f);
    join(h, ellipsoid(q, {.095f, 1.030f, .262f}, {.098f, .090f, .062f}, euler(38, 22, 0)), Skin, Chest,
         .025f); // breast
    join(h, ellipsoid(q, {.168f, 1.075f, -.010f}, {.060f, .185f, .105f}, euler(16, 0, -8)), Skin, Chest, .03f); // flank
    for (int i = 0; i < 4; ++i)
        join(
            h,
            ellipsoid(q, {.040f, .955f - .028f * float(i), .165f - .095f * float(i)}, {.044f, .034f, .042f}, euler(30)),
            Skin, i < 2 ? Chest : Body, .022f);
    join(h, cone(q, {0, 1.170f, .200f}, {0, 1.262f, .400f}, .128f, .092f), Skin, Neck, .05f);
    join(h, belly(q, {.050f, 1.080f, .300f}, {.050f, 1.225f, .420f}, .020f, .034f), Skin, Neck, .02f);
    join(h, belly(q, {.120f, 1.240f, .040f}, {.052f, 1.320f, .380f}, .030f, .048f), Skin, Neck, .03f);
    if (q.x > .12f && q.z > -.24f) { // arms
        join(h, ellipsoid(q, {.268f, 1.170f, .132f}, {.090f, .105f, .100f}, euler(10, 0, 24)), Skin, Arm + side, .03f);
        join(h, cone(q, kShoulder, kElbow, .068f, .048f), Skin, Arm + side, .03f);
        join(h, belly(q, {.300f, 1.130f, .150f}, {.440f, .920f, .010f}, .024f, .052f, .5f), Skin, Arm + side, .018f);
        join(h, belly(q, {.300f, 1.130f, .080f}, {.430f, .905f, -.060f}, .024f, .054f, .45f), Skin, Arm + side, .018f);
        join(h, ball(q, kElbow, .049f), Skin, Fore + side, .016f);
        join(h, cone(q, kElbow, kWrist, .050f, .034f), Skin, Fore + side, .02f);
        join(h, belly(q, {.450f, .930f, .010f}, {.505f, .690f, .190f}, .018f, .046f, .3f), Skin, Fore + side, .016f);
        join(h, belly(q, {.415f, .890f, -.040f}, {.488f, .690f, .150f}, .018f, .042f, .3f), Skin, Fore + side, .016f);
    }
    if (q.x > .02f && q.y < 1.05f && q.z < .20f) { // legs
        join(h, cone(q, kHip, kKnee, .105f, .060f), Skin, Thigh + side, .05f);
        join(h, belly(q, {.150f, .930f, -.215f}, {.216f, .630f, .055f}, .040f, .078f, .45f), Skin, Thigh + side, .03f);
        join(h, belly(q, {.130f, .860f, -.370f}, {.206f, .590f, -.045f}, .036f, .072f, .45f), Skin, Thigh + side, .03f);
        join(h, belly(q, {.225f, .880f, -.270f}, {.244f, .640f, .010f}, .020f, .046f, .45f), Skin, Thigh + side, .02f);
        join(h, ellipsoid(q, kKnee + V3{.002f, .006f, .026f}, {.044f, .056f, .042f}), Skin, Shank + side, .02f);
        join(h, cone(q, kKnee, kHock, .056f, .034f), Skin, Shank + side, .02f);
        join(h, belly(q, {.216f, .580f, -.050f}, {.214f, .390f, -.255f}, .020f, .050f, .35f), Skin, Shank + side,
             .016f);
        join(h, belly(q, {.236f, .600f, .010f}, {.222f, .380f, -.220f}, .016f, .036f, .35f), Skin, Shank + side, .014f);
        join(h, capsule(q, {.213f, .455f, -.252f}, {.214f, .345f, -.340f}, .0105f), Skin, Shank + side, .012f);
        join(h, cone(q, kHock + V3{0, .004f, -.014f}, kToe + V3{0, .018f, -.012f}, .037f, .031f), Skin, Hock + side,
             .016f);
    }
    if (q.z < -.34f && q.y > .5f) { // tail
        float best = 1e9f;
        int bone = Tail;
        for (int i = 0; i < 4; ++i) {
            const float d = cone(q, kTail[i], kTail[i + 1], .058f - .0125f * float(i), .0455f - .0125f * float(i));
            if (d < best)
                best = d, bone = Tail + i;
        }
        join(h, best, Skin, bone, .04f);
    }
    if (fine) {
        h.d -= .0030f * sq(ridge(p * 13.f, 2)) + .006f * fbm(p * 8.f);
        const float scale = cells(p * 46.f).border(); // scales on the back and the outside of the limbs
        const float where =
            smooth(-.03f, .08f, q.y - 1.10f + .35f * std::fabs(q.z)) * smooth(.45f, .60f, noise(p * 7.f));
        h.d -= .0030f * smooth(.04f, .25f, scale) * where;
    }
    return h;
}

// The hand of a reaper: three claws as long as a forearm. `q` is on the left side.
void talon(Hit &h, V3 q, int side) {
    const V3 g = Placed{kWrist, frameOf(kFingers, kPalm)}(q);
    if (length(g) > .60f)
        return;
    float d = box(g - V3{0, .052f, -.004f}, {.050f, .050f, .020f}, .017f), horn = 1e9f;
    d = blend(d, ball(g, {0, 0, 0}, .036f), .02f);
    for (int i = 0; i < 3; ++i) {
        const float k = float(i) - 1, x = .036f * k, long_ = i == 1 ? 1.12f : 1;
        const V3 a{x, .088f, 0}, b{x * 1.4f, .146f * long_, .006f}, c{x * 1.6f, .188f * long_, .030f};
        d = blend(d, ball(g, a, .0215f), .012f), d = blend(d, cone(g, a, b, .0185f, .0165f), .008f),
        d = blend(d, ball(g, b, .0185f), .006f), d = blend(d, cone(g, b, c, .0160f, .0145f), .006f);
        const V3 s{(g.x - x * 1.7f) * 1.55f + x * 1.7f, g.y, g.z};
        horn = std::min(horn, spike(s, mix(b, c, .7f), {x * 1.8f, .345f * long_, .035f},
                                    {x * 1.6f, .435f * long_, .190f}, .0215f, .0010f, 12) *
                                  .8f);
    }
    const V3 t0{.044f, .030f, .010f}, t1{.082f, .062f, .036f};
    d = blend(d, cone(g, t0, t1, .0190f, .0150f), .010f);
    horn = std::min(horn, spike(g, mix(t0, t1, .8f), {.108f, .120f, .060f}, {.080f, .180f, .120f}, .0150f));
    join(h, d - (fine ? .003f * fbm(q * 26.f) : 0), Skin, Hand + side), join(h, horn, Horn, Hand + side);
}

Hit limbs(V3 p) {
    const Half f(p);
    const V3 q = f.q;
    const int side = f.side;
    Hit h;
    if (q.x > .30f)
        talon(h, q, side);
    if (q.y < .16f && q.x > .05f) { // three toes and a spur
        const V3 at = kToe;
        float d = ellipsoid(q, at + V3{0, -.012f, -.004f}, {.046f, .036f, .050f}), horn = 1e9f;
        for (int i = 0; i < 3; ++i) {
            const float k = float(i) - 1;
            const V3 a = at + V3{.018f * k, -.014f, .020f}, b = at + V3{.042f * k, -.020f, .088f - .010f * k * k},
                     c = at + V3{.052f * k, -.030f, .122f - .014f * k * k};
            d = blend(d, cone(q, a, b, .0270f, .0205f), .012f), d = blend(d, cone(q, b, c, .0215f, .0165f), .006f);
            horn = std::min(horn, spike(q, mix(b, c, .6f), c + V3{.008f * k, .024f, .036f},
                                        c + V3{.012f * k, -.022f, .078f}, .0150f));
        }
        horn = std::min(
            horn, spike(q, at + V3{0, .010f, -.030f}, at + V3{0, .016f, -.080f}, at + V3{0, -.030f, -.110f}, .0130f));
        join(h, std::max(d, .001f - q.y), Skin, Toe + side), join(h, std::max(horn, .001f - q.y), Horn, Toe + side);
    }
    return h;
}

Hit iron(V3 p) {
    const Half f(p);
    const V3 q = f.q;
    const int side = f.side;
    Hit h;
    // ---- A furnace door in the chest ----
    const V3 core{0, .990f, .312f}, out = normalize(V3{0, -.30f, .95f});
    const V3 k = Placed{core, frameOf({0, 1, 0}, out)}(q);
    if (std::fabs(k.z) < .16f && length(V2{k.x, k.y}) < .16f) {
        const float r = std::hypot(k.x, k.y), a = std::atan2(k.x, k.y);
        float ring =
            std::max(chamferBoth(r - .092f, std::fabs(k.z - .020f) - .048f, .010f), -std::max(r - .064f, .020f - k.z));
        for (int i = 0; i < 6; ++i) {
            const float b = kTau * (float(i) + .5f) / 6;
            ring = bolt(ring, k, {.078f * std::sin(b), .078f * std::cos(b), .070f}, {0, 0, 1}, .0095f);
        }
        join(h, groove(ring, wrap(a, kTau / 12) * .08f, .0014f, k.z > .05f ? .003f : 0), Steel, Chest);
        const float bars = std::max({std::min(std::fabs(wrap(k.x, .031f)) - .0055f, std::fabs(k.y) - .0050f), r - .066f,
                                     std::fabs(k.z - .050f) - .007f});
        join(h, bars, Steel, Chest);
        join(h, std::max({r - .064f, std::fabs(k.z + .010f) - .034f + .010f * snoise(p * 40.f)}), Light, Chest);
    }
    // ---- Chimneys on the back ----
    if (q.y > 1.10f && q.z < .24f)
        for (int i = 0; i < 4; ++i) {
            const float t = float(i) / 3;
            const V3 base{.092f - .018f * t, mix(1.300f, 1.130f, t), mix(.120f, -.200f, t)},
                tip = base + normalize(V3{.34f, .80f, -.52f}) * (.135f - .025f * t);
            float pipe = cylinder(q, base - (tip - base) * .4f, tip, .0265f, .004f);
            pipe = std::min(pipe, cylinder(q, mix(base, tip, .74f), tip, .0325f, .005f)),
            pipe = std::max(pipe, -cylinder(q, mix(base, tip, .55f), tip + (tip - base), .0205f));
            join(h, pipe, Steel, i < 3 ? Chest : Body),
                join(h, cylinder(q, base, mix(base, tip, .66f), .022f), Light, i < 3 ? Chest : Body);
        }
    if (q.x < .05f && q.y > .60f) // spikes along the spine
        for (int i = 0; i < 8; ++i) {
            const float t = float(i) / 7;
            const V3 at{0, mix(1.345f, .960f, sq(t) * .55f + t * .45f), mix(.170f, -.420f, t)};
            join(h,
                 spike(q, at - V3{0, .03f, 0}, at + V3{0, .045f, -.020f}, at + V3{0, .085f - .030f * t, -.075f},
                       .024f - .008f * t),
                 Horn,
                 t < .45f   ? Chest
                 : t < .75f ? Body
                            : Hips);
        }
    if (q.x > .30f && q.y > .55f) { // plates screwed to the forearm, with a blade behind the elbow
        static const Limb limb(kElbow, kWrist, {.9f, .1f, -.35f});
        const Around a = limb.at(q, .058f);
        const V3 l = limb.local(q);
        const float under = body(p).d;
        const float edge = polygon({a.u, a.v}, {{-.050f, .010f},
                                                {.046f, -.006f},
                                                {.066f, .070f},
                                                {.056f, .220f},
                                                {.020f, .275f},
                                                {-.030f, .265f},
                                                {-.060f, .180f},
                                                {-.062f, .070f}});
        float d = plate(both(under - .010f, l.z - .074f, .01f), 0, std::max(edge, -l.z), .006f);
        d = groove(d, a.v - .120f, .0018f, .005f), d = groove(d, a.v - .200f, .0018f, .005f);
        for (const V2 b : {V2{-.036f, .040f}, V2{.040f, .050f}, V2{-.034f, .160f}, V2{.036f, .165f}})
            if (fine && std::hypot(a.u - b.x, a.v - b.y) < .011f && l.z > 0)
                d -= .005f * smooth(.010f, .006f, std::hypot(a.u - b.x, a.v - b.y));
        join(h, d, Steel, Fore + side);
        const V3 s{(q.x - .47f) * 1.7f + .47f, q.y, q.z};
        join(h,
             spike(s, {.452f, .930f, -.020f}, {.490f, .955f, -.170f}, {.500f, .860f, -.300f}, .034f, .0015f, 12) * .75f,
             Blade, Fore + side);
    }
    if (q.y < .95f && q.y > .28f && q.x > .10f) { // rods beside the leg
        const V3 a{.262f, .800f, -.150f}, b{.272f, .560f, -.020f}, c{.262f, .360f, -.292f};
        join(h, cylinder(q, a, mix(a, b, .6f), .0185f, .004f), Trim, Thigh + side),
            join(h, cylinder(q, mix(a, b, .5f), b, .0110f), Steel, Thigh + side);
        join(h, cylinder(q, b - V3{.05f, 0, 0}, b + V3{.016f, 0, 0}, .026f, .005f), Steel, Shank + side);
        join(h, cylinder(q, mix(b, c, .08f), mix(b, c, .62f), .0165f, .004f), Trim, Shank + side),
            join(h, cylinder(q, mix(b, c, .55f), c, .0100f), Steel, Shank + side);
        join(h, cylinder(q, c - V3{.05f, 0, 0}, c + V3{.012f, 0, 0}, .021f, .004f), Steel, Hock + side);
    }
    return h;
}

Hit head(V3 p) {
    const V3 q{std::fabs(p.x), p.y, p.z};
    Hit h;
    float d = ellipsoid(q, {0, 1.292f, .432f}, {.098f, .078f, .125f}, euler(8));
    d = blend(d, box(Placed{{0, 1.262f, .570f}, euler(10)}(q), {.066f, .040f, .088f}, .030f), .040f);
    d = blend(d, capsule(q, {.022f, 1.340f, .540f}, {.104f, 1.350f, .440f}, .0225f), .020f);
    d = blend(d, ellipsoid(q, {.080f, 1.240f, .440f}, {.036f, .060f, .072f}), .020f);
    d = blend(d, capsule(q, {.050f, 1.280f, .610f}, {.092f, 1.290f, .480f}, .0135f), .012f);
    d = carve(d, ellipsoid(q, {.060f, 1.313f, .556f}, {.023f, .0130f, .030f}, euler(0, 34, -24)), .006f);
    d = carve(d, ellipsoid(q, {.026f, 1.288f, .660f}, {.0080f, .0130f, .020f}, euler(0, 0, 24)), .004f);
    d = std::max(d, -std::max(1.232f - .18f * (q.z - .55f) - q.y, .47f - q.z) + 0.f);
    if (fine)
        d -= .0028f * sq(ridge(p * 24.f, 2)) + .0020f * smooth(-.2f, .8f, std::cos((q.z - .4f) * 260)) *
                                                   smooth(1.29f, 1.31f, q.y) * smooth(.60f, .64f, q.z);
    join(h, d, Skin, Head);
    join(h, ball(q, {.0520f, 1.311f, .5320f}, .0140f), Light, Head);
    join(h, std::max(ellipsoid(q, {0, 1.236f, .520f}, {.058f, .022f, .095f}), -.0f - (q.z - .42f)), Flesh, Head);
    // ---- Lower jaw ----
    float jaw = cone(q, {.078f, 1.222f, .425f}, {.030f, 1.172f, .640f}, .036f, .026f);
    jaw = blend(jaw, ellipsoid(q, {0, 1.168f, .600f}, {.050f, .024f, .070f}), .02f),
    jaw = blend(jaw, ellipsoid(q, {0, 1.150f, .640f}, {.026f, .030f, .026f}), .015f);
    join(h, jaw - (fine ? .003f * fbm(p * 24.f) : 0), Skin, Jaw, .006f);
    join(h, ellipsoid(q, {0, 1.196f, .550f}, {.044f, .020f, .100f}), Slime, Jaw, .004f);
    for (int i = 0; i < 9; ++i) {
        const float t = float(i) / 8, z = mix(.672f, .500f, t), x = mix(.018f, .070f, std::pow(t, .6f)),
                    size = (i == 1   ? .066f
                            : i == 0 ? .034f
                                     : .040f - .018f * t) *
                           (i % 2 ? 1.1f : .85f);
        join(h,
             spike(q, {x, 1.232f - .18f * (z - .55f) + .012f, z}, {x + .004f, 1.215f - size * .3f, z + .008f},
                   {x, 1.220f - size, z - .004f}, .0092f - .002f * t),
             Tooth, Head);
        if (i < 8) {
            const float zl = z - .014f, low = (i == 1 ? .080f : .034f - .014f * t) * (i % 2 ? 1.f : .8f);
            join(h,
                 spike(q, {x * .92f, 1.188f + .030f * t, zl}, {x + .010f, 1.200f + .030f * t + low * .4f, zl + .012f},
                       {x + .004f, 1.196f + .030f * t + low, zl + .002f}, i == 1 ? .0115f : .0082f),
                 Tooth, Jaw);
        }
    }
    // ---- Horns shod with steel ----
    const V3 a{.080f, 1.335f, .400f}, b{.330f, 1.385f, .190f}, c{.265f, 1.560f, .560f};
    float horn = 1e9f, t = 0;
    V3 last = a;
    float radius = .048f;
    for (int i = 1; i <= 16; ++i) {
        const float u = float(i) / 16, w = 1 - u, next = mix(.048f, .0015f, std::pow(u, 1.15f));
        const V3 at = a * (w * w) + b * (2 * u * w) + c * (u * u);
        const OnLine l = onLine(q, last, at);
        const float e = (l.d - mix(radius, next, l.t)) * .96f;
        if (e < horn)
            horn = e, t = u;
        last = at, radius = next;
    }
    horn -= .0038f * std::pow(std::fabs(std::sin(t * 52)), .6f) * (1 - t);
    if (t > .72f)
        horn -= .003f;
    join(h, horn, t > .72f ? Blade : Horn, Head);
    return h;
}
} // namespace demon

// ---- Shambler -----------------------------------------------------------------------------------------------------
namespace giant {
using namespace human;
constexpr Shape kColossus{.bulk = 1.46f, .belly = .026f, .cut = 1.75f, .waist = 1.26f};

Hit body(V3 p) {
    const Half f(p);
    const V3 q = f.q;
    const int side = f.side;
    Hit h = human::body(q, side, kColossus);
    h.mat = Skin;
    if (q.y > 1.34f && q.x < .34f) { // a hump that swallows the neck
        join(h, ellipsoid(q, {.085f, 1.560f, -.070f}, {.160f, .115f, .120f}, euler(0, 0, -18)), Skin, Chest, .06f);
        join(h, ellipsoid(q, {0, 1.600f, -.020f}, {.115f, .110f, .110f}), Skin, Neck, .05f);
    }
    if (q.x > .36f && q.y > .9f) { // forearms like clubs
        join(h, belly(q, {.395f, 1.285f, .000f}, {.575f, 1.070f, .046f}, .036f, .078f, .55f), Skin, Fore + side, .03f);
        join(h, belly(q, {.420f, 1.235f, -.040f}, {.570f, 1.055f, .014f}, .034f, .070f, .60f), Skin, Twist + side,
             .03f);
    }
    if (q.y < .55f && q.x > .02f)
        join(h, cone(q, {.118f, .500f, -.010f}, {.127f, .092f, -.018f}, .064f, .050f), Skin, Shin + side, .05f);
    h.d += .030f * smooth(1.0f, .93f, q.y) * smooth(.54f, .64f, q.y); // drawn in under the hide
    if (fine) {
        h.d -= .0024f * sq(ridge(p * 12.f, 2)) + .0055f * fbm(p * 8.f);
        h.d -= flesh::ribs(q, .006f);
    }
    { // matted hide on the shoulders, forearms and shins
        const V3 w = p + V3{snoise(p * 7.f), 0, snoise(p * 7.f + V3{3, 3, 3})} * .03f;
        const float shag = noise(w * V3{40, 7, 40}) + .5f * noise(w * V3{85, 13, 85});
        const float where = std::max(
            {smooth(1.44f, 1.54f, q.y + .10f * std::fabs(q.z)), smooth(.40f, .47f, q.x), smooth(.54f, .40f, q.y)});
        h.d -= .0150f * sq(shag * .72f) * where;
    }
    // ---- Organs that store the charge shine through thin skin ----
    for (const V3 o :
         {V3{.088f, 1.285f, .168f}, V3{.128f, 1.215f, .130f}, V3{.070f, 1.190f, .158f}, V3{.180f, 1.330f, .090f}}) {
        const float r = length(q - o) - .032f + .009f * snoise(p * 38.f);
        if (r < .04f) {
            h.d = blend(h.d, ellipsoid(q, o, {.036f, .040f, .018f}), .030f);
            if (r < 0)
                h.mat = Light;
        }
    }
    return h;
}

Hit gear_(V3 p) {
    const Half f(p);
    const V3 q = f.q;
    const int side = f.side;
    Hit h;
    // ---- Coils planted in the back ----
    if (q.y > 1.42f && q.z < .10f) {
        const struct {
            V3 from, to;
            float r;
        } rods[]{{{.090f, 1.590f, -.140f}, {.120f, 1.815f, -.215f}, .017f},
                 {{.200f, 1.540f, -.090f}, {.292f, 1.720f, -.150f}, .015f}};
        for (const auto &c : rods) {
            const OnLine l = onLine(q, c.from, c.to);
            const float len = length(c.to - c.from);
            join(h, l.d - c.r * .7f, Steel, Chest);
            float winding =
                std::max(std::hypot(l.d - c.r - .006f, wrap(l.t * len, .0145f)) - .0068f, std::fabs(l.t - .48f) - .30f);
            join(h, winding, Brass, Chest);
            join(h, cylinder(q, mix(c.from, c.to, -.08f), mix(c.from, c.to, .12f), c.r + .022f, .006f), Steel, Chest);
            join(h, cylinder(q, mix(c.from, c.to, .82f), mix(c.from, c.to, .88f), c.r + .014f, .003f), Trim, Chest);
            join(h, ball(q, c.to, c.r * 1.55f), Light, Chest);
        }
        const float spine =
            std::max(bevelBox(Placed{{0, 1.560f, -.196f}, euler(-14)}(q), {.026f, .110f, .020f}, .008f), -1.f);
        join(h, groove(spine, wrap(q.y, .034f), .0016f, .005f), Steel, Chest);
        static const Curve wire{{.020f, 1.64f, -.200f}, {.050f, 1.690f, -.215f}, {.090f, 1.650f, -.165f}},
            cable{{.024f, 1.50f, -.205f}, {.110f, 1.500f, -.235f}, {.170f, 1.545f, -.185f}, {.200f, 1.545f, -.110f}};
        join(h, std::min(hose(q, wire, .0075f, 70), hose(q, cable, .0085f, 70)), Polymer, Chest);
    }
    const float under = human::body(q, side, kColossus).d - .004f;
    if (q.y < 1.12f && q.y > .90f && q.x < .30f) { // girdle
        const float hips = ellipsoid(q, {0, .985f, -.004f}, {.222f, .160f, .160f});
        float belt = strap(std::max(hips, under - .012f), q.y - 1.005f, .034f, .010f);
        belt = groove(belt, std::fabs(q.y - 1.005f) - .022f, .0016f, .003f);
        join(h, belt, Steel, Pelvis);
        const float a = std::atan2(q.x, q.z);
        for (int i = 0; i < 5; ++i)
            if (std::fabs(a - .62f * float(i)) < .06f)
                join(h, ellipsoid(V3{(a - .62f * float(i)) * .2f, q.y - 1.005f, hips - .010f}, {.011f, .011f, .009f}),
                     Steel, Pelvis);
    }
    if (q.x > .30f && q.y > .9f) { // broken fetters
        const V3 g = handSpace(q);
        float ring = chamferBoth(std::fabs(std::hypot(g.x * .92f, g.z + .002f) - .078f) - .0095f,
                                 std::fabs(g.y + .052f) - .030f, .006f);
        ring = groove(ring, std::fabs(g.y + .052f) - .018f, .0016f, .004f);
        join(h, std::min(ring, bevelBox(g - V3{0, -.052f, -.090f}, {.020f, .024f, .014f}, .005f)), Steel, Twist + side);
        for (int i = 0; i < (side ? 5 : 3); ++i) {
            const V3 c = q - (kWrist + V3{.066f, .058f, -.004f} + V3{.004f, -.036f, 0} * float(i));
            const V3 r = i % 2 ? V3{c.y, c.x, c.z} : V3{c.y, c.z, c.x};
            join(h, std::hypot(std::hypot(std::max(std::fabs(r.x) - .011f, 0.f), r.y) - .0125f, r.z) - .0050f, Steel,
                 Twist + side);
        }
    }
    return h;
}

Hit hide(V3 p) { // a raw skin tied round the hips, torn into strips
    const Half f(p);
    const float t = clamp01((1.f - p.y) / .52f), a = std::atan2(p.x, p.z + .004f);
    const float fold = .014f * t * (std::sin(a * 9 + 1.3f) + .6f * std::sin(a * 17 + 4 * p.y));
    const V2 r{mix(.230f, .292f, t) + fold,
               (p.z > 0 ? mix(.174f, .258f, std::sqrt(t)) : mix(.196f, .262f, std::sqrt(t))) + fold},
        e{p.x / r.x, (p.z + .004f) / r.y};
    const float k = std::hypot(e.x, e.y), off = (k - 1) * k / std::max(std::hypot(e.x / r.x, e.y / r.y), 1e-3f);
    const float hem = .535f + .085f * noise(V3{std::sin(a) * 3, 2, std::cos(a) * 3}) +
                      .035f * noise(V3{std::sin(a) * 11, 7, std::cos(a) * 11});
    // Tears run up from the hem.
    const float tear =
        std::fabs(wrap(a + .30f + .10f * std::sin(p.y * 13), kTau / 7)) * .26f - .020f * smooth(.35f, 1.f, t);
    float d = both(std::fabs(off) - .0085f - .004f * noise(p * V3{30, 9, 30}),
                   std::max({p.y - 1.015f, hem - p.y, -tear}), .006f) *
              .8f;
    if (fine)
        d -= .0022f * fbm(p * 26.f);
    return {d, Leather, short(p.y > .92f ? Pelvis : Thigh + f.side)};
}

Hit limbs(V3 p) {
    const Half f(p);
    const V3 q = f.q;
    const int side = f.side;
    Hit h;
    if (q.x > .42f && q.y > .7f) {
        const auto [skin, horn] = talons(handSpace(q), 1.62f, .074f, .8f);
        join(h, skin - (fine ? .003f * fbm(p * 24.f) : 0), Skin, Hand + side), join(h, horn, Horn, Hand + side);
    }
    if (q.y < .20f) {
        const auto [skin, nail] = flesh::foot(q, .016f, .046f);
        join(h, skin - (fine ? .002f * fbm(p * 26.f) : 0), Skin, q.z > .105f ? Toe + side : Foot + side),
            join(h, nail, Horn, Toe + side);
    }
    return h;
}

Hit head(V3 p) { // half of it is mouth; the eyes are behind a riveted plate
    const V3 q{std::fabs(p.x), p.y, p.z};
    Hit h;
    float d = blend(ellipsoid(q, {0, 1.700f, .010f}, {.118f, .108f, .120f}),
                    ellipsoid(q, {0, 1.655f, .080f}, {.100f, .085f, .085f}), .05f);
    d = blend(d, capsule(q, {.030f, 1.735f, .118f}, {.098f, 1.722f, .056f}, .020f), .02f);
    d = blend(d, ellipsoid(q, {.090f, 1.625f, .040f}, {.036f, .060f, .058f}), .02f);
    // The maw.
    const float w = .078f;
    const float mouth = std::max(polygon({q.x, q.y}, {{0, 1.668f},
                                                      {.040f, 1.672f},
                                                      {w, 1.655f},
                                                      {w + .010f, 1.622f},
                                                      {w - .010f, 1.585f},
                                                      {.035f, 1.560f},
                                                      {0, 1.556f}}),
                                 .055f - q.z);
    float chin = cone(q, {.088f, 1.610f, .030f}, {.034f, 1.548f, .112f}, .036f, .032f);
    chin = blend(chin, ellipsoid(q, {0, 1.545f, .112f}, {.050f, .026f, .040f}), .02f);
    d = blend(d, chin, .02f);
    d = std::max(d, -mouth);
    if (fine)
        d -= .0024f * sq(ridge(p * 22.f, 2)) + .002f * fbm(p * 18.f);
    join(h, d, Skin, Head);
    join(h, std::max(mouth - .004f, ellipsoid(q, {0, 1.615f, .040f}, {.090f, .070f, .062f})), Flesh, Head);
    join(h, ellipsoid(q, {0, 1.590f, .070f}, {.046f, .022f, .066f}, euler(-14)), Slime, Head, .006f);
    join(h, ellipsoid(q, {0, 1.618f, .062f}, {.030f, .028f, .030f}), Light, Head);
    for (int i = 0; i < 6; ++i) {
        const float t = float(i) / 5, a = .10f + 1.16f * t, x = .083f * std::sin(a),
                    z = .048f + .098f * std::cos(a) * (1 - .1f * t), up = .056f - .022f * t, low = .050f - .020f * t;
        const float odd = i % 2 ? .82f : 1.f;
        join(h,
             spike(q, {x, 1.676f - .012f * t, z}, {x * 1.04f, 1.652f - .012f * t, z + .016f},
                   {x * 1.0f, 1.668f - .012f * t - up * odd, z + .004f}, .0098f - .002f * t),
             Tooth, Head);
        join(h,
             spike(q, {x * .96f, 1.556f + .020f * t, z}, {x * 1.04f, 1.580f + .020f * t, z + .018f},
                   {x * 1.0f, 1.560f + .020f * t + low * (1.84f - odd), z + .006f}, .0095f - .002f * t),
             Tooth, Head);
    }
    // ---- The blinder ----
    const V2 u{q.x, q.y - 1.722f};
    float band_ = std::max(shell(ellipsoid(q, {0, 1.702f, .012f}, {.130f, .120f, .136f}), .0065f),
                           std::max({std::fabs(u.y) - .030f + .05f * q.x, -.02f - q.z}));
    band_ = groove(band_, std::fabs(u.y) - .020f, .0012f, .003f);
    for (const float x : {.036f, .086f}) {
        const V3 at{x, 1.722f, .012f + .1425f * std::sqrt(1 - sq(x / .1365f))};
        band_ = bolt(band_, q, at, {x * .9f, 0, .1f}, .0085f);
    }
    join(h, band_, Steel, Head);
    static const Curve lead{
        {.092f, 1.722f, .086f}, {.150f, 1.760f, .050f}, {.142f, 1.740f, -.050f}, {.080f, 1.690f, -.105f}};
    join(h, hose(q, lead, .0078f, 80, .14f), Polymer, Head);
    return h;
}
} // namespace giant

// ---- Shalrath -----------------------------------------------------------------------------------------------------
namespace brood {
enum Bones {
    Root,
    Body,
    Torso,
    Chest,
    Neck,
    Head,
    Fang,
    FangR,
    Sac,
    Sac1,
    Arm,
    ArmR,
    Fore,
    ForeR,
    Hand,
    HandR,
    Femur,
    FemurR,
    Femur1,
    Femur1R,
    Femur2,
    Femur2R,
    Tibia,
    TibiaR,
    Tibia1,
    Tibia1R,
    Tibia2,
    Tibia2R,
    Tip,
    TipR,
    Tip1,
    Tip1R,
    Tip2,
    Tip2R
};
constexpr V3 kHip[3]{{.092f, 1.010f, .085f}, {.112f, 1.000f, -.030f}, {.092f, 1.010f, -.140f}},
    kKnee[3]{{.330f, 1.270f, .330f}, {.440f, 1.290f, -.060f}, {.320f, 1.280f, -.400f}},
    kTip[3]{{.470f, .012f, .540f}, {.660f, .012f, -.070f}, {.460f, .012f, -.600f}};
constexpr V3 kShoulder{.128f, 1.500f, .110f}, kElbow{.262f, 1.400f, -.060f}, kWrist{.225f, 1.560f, .210f},
    kBlade{.215f, 1.420f, .450f}, kBend{.222f, 1.640f, .430f};

Skeleton skeleton() {
    Skeleton s;
    s.add("root", -1, {}), s.add("body", Root, {0, 1.020f, -.030f}), s.add("torso", Body, {0, 1.130f, .040f}),
        s.add("chest", Torso, {0, 1.360f, .090f}), s.add("neck", Chest, {0, 1.575f, .115f}),
        s.add("head", Neck, {0, 1.680f, .165f});
    const auto pair = [&](const std::string &name, int parent, V3 at, bool sided) {
        s.add(name + "_L", parent, at), s.add(name + "_R", parent + sided, mirror(at));
    };
    pair("fang", Head, {.040f, 1.665f, .245f}, false);
    s.add("sac", Body, {0, 1.030f, -.190f}), s.add("sac_1", Sac, {0, 1.080f, -.420f});
    pair("arm", Chest, kShoulder, false), pair("fore", Arm, kElbow, true), pair("hand", Fore, kWrist, true);
    for (int i = 0; i < 3; ++i)
        pair("femur_" + std::to_string(i), Body, kHip[i], false);
    for (int i = 0; i < 3; ++i)
        pair("tibia_" + std::to_string(i), Femur + 2 * i, kKnee[i], true);
    for (int i = 0; i < 3; ++i)
        pair("tip_" + std::to_string(i), Tibia + 2 * i, kTip[i], true);
    return s;
}

Hit body(V3 p) {
    const Half f(p);
    const V3 q = f.q;
    const int side = f.side;
    Hit h;
    // ---- Soft parts: trunk and the brood sac ----
    join(h, ellipsoid(q, {0, 1.015f, -.030f}, {.108f, .085f, .185f}), Skin, Body);
    join(h, cone(q, {0, 1.050f, .010f}, {0, 1.300f, .070f}, .082f, .066f), Skin, Torso, .05f);
    join(h, ellipsoid(q, {0, 1.420f, .090f}, {.108f, .125f, .086f}, euler(-6)), Skin, Chest, .05f);
    join(h, cone(q, {0, 1.520f, .100f}, {0, 1.680f, .150f}, .042f, .034f), Skin, Neck, .03f);
    join(h, cone(q, {.040f, 1.500f, .100f}, kShoulder, .046f, .044f), Skin, Chest, .03f);
    if (q.z < -.10f) {
        const float egg = cells(p * V3{9.5f, 9.5f, 9.5f} + V3{.3f, .1f, .7f}, .7f).nearest;
        float sac = blend(ellipsoid(q, {0, 1.030f, -.280f}, {.128f, .122f, .150f}),
                          ellipsoid(q, {0, 1.105f, -.470f}, {.180f, .175f, .200f}, euler(-18)), .06f);
        sac -= .022f * smooth(.55f, .10f, egg);
        join(h, sac, Slime, q.z > -.34f ? Sac : Sac1, .03f);
    }
    if (q.y > 1.20f && q.y < 1.42f && q.z > .05f) { // a glowing womb of light under the ribs
        const float belly_ = ellipsoid(q, {0, 1.285f, .105f}, {.052f, .085f, .048f});
        join(h, belly_, Light, Torso, .010f);
    }
    if (q.x > .08f && q.y > 1.10f && q.z > -.10f) { // arms
        join(h, cone(q, kShoulder, kElbow, .034f, .026f), Skin, Arm + side, .02f);
        join(h, cone(q, kElbow, kWrist, .027f, .020f), Skin, Fore + side, .014f);
    }
    for (int i = 0; i < 3; ++i) {
        join(h, cone(q, kHip[i] * V3{.55f, 1, .8f}, kHip[i], .052f, .044f), Skin, Body, .02f);
        join(h, cone(q, kHip[i], kKnee[i], .034f, .024f), Skin, Femur + 2 * i + side, .012f);
        join(h, cone(q, kKnee[i], mix(kKnee[i], kTip[i], .5f), .024f, .015f), Skin, Tibia + 2 * i + side, .010f);
    }
    if (fine)
        h.d -= .0022f * sq(ridge(p * 22.f, 2)) + .0030f * fbm(p * 16.f);
    return h;
}

// Segmented shell around a limb from `a` to `b`: `n` rings that overlap like the armour of a crab.
float carapace(V3 q, V3 a, V3 b, float ra, float rb, int n, float bulge = .28f) {
    const OnLine l = onLine(q, a, b);
    const float t = l.t * float(n), part = t - std::floor(std::min(t, float(n) - .001f));
    return (l.d -
            mix(ra, rb, l.t) * (1 + bulge * std::sin(kPi * std::pow(part, .7f)) * .6f + bulge * .35f * (1 - part))) *
           .80f;
}

Hit shell_(V3 p) {
    const Half f(p);
    const V3 q = f.q;
    const int side = f.side;
    Hit h;
    // ---- Legs ----
    for (int i = 0; i < 3; ++i) {
        const V3 a = kHip[i], b = kKnee[i], c = kTip[i];
        const V3 ab = normalize(b - a);
        if (onLine(q, a, b).d < .16f) {
            float d = carapace(q, mix(a, b, .06f), mix(a, b, .94f), .043f, .029f, 2);
            const V3 k = Placed{mix(a, b, .5f), frameOf(ab, {0, 1, -.2f})}(q);
            d = blend(d, std::max(ellipsoid(k, {.0085f, .150f, .062f}), -k.z), .012f); // a crest on the upper side
            join(h, d, Plate, Femur + 2 * i + side);
        }
        if (onLine(q, b, c).d < .16f) {
            join(h, ellipsoid(q, b, {.036f, .036f, .036f}), Plate, Tibia + 2 * i + side);
            const V3 m = mix(b, c, .80f);
            float d = carapace(q, mix(b, c, .05f), m, .032f, .021f, 3, .22f);
            const V3 out = normalize(cross(cross(c - b, V3{c.x, 0, c.z}), c - b));
            join(h, d, Plate, Tibia + 2 * i + side);
            join(
                h,
                spike(q, b - (c - b) * .02f, b + V3{0, .055f, 0} - ab * -.03f, b + ab * .055f + V3{0, .115f, 0}, .020f),
                Horn, Tibia + 2 * i + side);
            join(h, spike(q, mix(b, c, .77f), mix(b, c, .92f) + out * .020f, c, .0215f, .0025f, 10), Horn,
                 Tibia + 2 * i + side);
            for (int k = 0; k < 3; ++k)
                join(h,
                     spike(q, mix(b, c, .20f + .19f * float(k)), mix(b, c, .24f + .19f * float(k)) + out * .035f,
                           mix(b, c, .28f + .19f * float(k)) + out * .052f, .0105f),
                     Horn, Tibia + 2 * i + side);
        }
    }
    const float soft = body(p).d;
    // ---- Tergites over the back, the trunk and the front of the sac ----
    if (q.z < .06f && q.y < 1.32f)
        for (int i = 0; i < 4; ++i) {
            const float z = .030f - .072f * float(i);
            const V3 k = q - V3{0, 1.000f + .010f * float(i), z};
            float d = std::max(std::fabs(ellipsoid(k, {.128f + .006f * float(i), .108f, .066f})) - .0065f,
                               std::max(-.004f - k.y - .1f * q.x, k.z - .012f));
            join(h, d * .9f, Plate, i < 3 ? Body : Sac);
        }
    if (q.y > 1.06f && q.y < 1.62f && q.x < .20f) {
        for (int i = 0; i < 5; ++i) { // the spine
            const float y = 1.130f + .078f * float(i), z = -.050f + .062f * float(i) * .55f;
            float d = std::max(plate(soft, .012f, std::fabs(q.y - y - .20f * q.x) - .034f + .10f * q.x, .005f),
                               q.z - .02f - .30f * (q.y - 1.1f) * .5f + .06f);
            join(h, d, Plate, i < 3 ? Torso : Chest);
            join(h, spike(q, {0, y + .008f, z - .020f}, {0, y + .018f, z - .068f}, {0, y + .062f, z - .110f}, .017f),
                 Horn, i < 3 ? Torso : Chest);
        }
        for (int i = 0; i < 5; ++i) { // ribs that close over the light
            const float y = 1.250f + .036f * float(i), w = .060f + .012f * float(i), z = .098f + .004f * float(i);
            const V3 a{w + .020f, y + .012f, z - .075f}, b{w + .012f, y - .008f, z + .020f},
                c{.012f, y - .030f, z + .070f};
            join(h, spike(q, a, b * 1.f + V3{.012f, 0, .030f}, c, .0135f, .0040f, 8), Plate, i < 2 ? Torso : Chest);
        }
        // Breast shield.
        const V2 e{q.x, q.y};
        const float edge = std::max(polygon(e, {{0, 1.560f},
                                                {.060f, 1.572f},
                                                {.128f, 1.525f},
                                                {.118f, 1.455f},
                                                {.060f, 1.425f},
                                                {.020f, 1.440f},
                                                {0, 1.400f}}),
                                    .02f - q.z);
        float d = plate(soft, .012f + .010f * std::exp(-sq(q.x / .012f)), edge, .006f);
        d = groove(d, polyline(e, {{0, 1.50f}, {.05f, 1.485f}, {.13f, 1.51f}}), .0014f, .004f);
        join(h, d, Plate, Chest);
    }
    // ---- Shoulders and the scythes ----
    if (q.x > .07f && q.y > 1.05f && q.z > -.12f) {
        const V3 r = rotate(euler(0, 0, 26), q - V3{.142f, 1.512f, .105f});
        float cap = std::max(ellipsoid(r, {.062f, .056f, .068f}), -.016f - r.y);
        join(h, cap, Plate, Arm + side);
        join(h, spike(q, {.150f, 1.545f, .100f}, {.205f, 1.610f, .070f}, {.215f, 1.700f, .000f}, .0215f), Horn,
             Arm + side);
        join(h, carapace(q, mix(kShoulder, kElbow, .18f), mix(kShoulder, kElbow, .94f), .036f, .029f, 2), Plate,
             Arm + side);
        join(h, ellipsoid(q, kElbow, {.032f, .032f, .032f}), Plate, Fore + side);
        join(h, carapace(q, mix(kElbow, kWrist, .08f), mix(kElbow, kWrist, .92f), .031f, .024f, 2), Plate, Fore + side);
        join(h, ellipsoid(q, kWrist, {.026f, .028f, .028f}), Plate, Hand + side);
        const V3 s{(q.x - .220f) * 2.0f + .220f, q.y, q.z};
        float blade = spike(s, kWrist, kBend, kBlade, .030f, .0015f, 14) * .70f;
        for (int i = 0; i < 4; ++i) {
            const float t = .30f + .14f * float(i);
            const V3 at = kWrist * sq(1 - t) + kBend * (2 * t * (1 - t)) + kBlade * sq(t);
            blade = std::min(blade, spike(s, at, at + V3{0, -.020f, -.012f}, at + V3{0, -.038f, -.008f}, .0105f) * .7f);
        }
        join(h, blade, Horn, Hand + side);
    }
    return h;
}

Hit head(V3 p) {
    const Half f(p);
    const V3 q = f.q;
    Hit h;
    // A long skull under a crest that sweeps back like a crown.
    float d = blend(ellipsoid(q, {0, 1.735f, .165f}, {.062f, .066f, .098f}, euler(16)),
                    ellipsoid(q, {0, 1.690f, .235f}, {.040f, .040f, .058f}, euler(24)), .03f);
    const float fan = std::atan2(q.x, q.y - 1.62f);
    const V3 c = Placed{{0, 1.800f, .060f}, euler(-38)}(q);
    float crest =
        std::max({std::fabs(c.z + 1.6f * sq(c.x) - .3f * sq(c.y)) - .0105f, polygon({q.x, c.y}, {{0, -.080f},
                                                                                                 {.062f, -.060f},
                                                                                                 {.118f, .050f},
                                                                                                 {.172f, .215f},
                                                                                                 {.108f, .150f},
                                                                                                 {.085f, .262f},
                                                                                                 {.042f, .175f},
                                                                                                 {0, .300f}})});
    crest = rib(crest, wrap(fan, .11f) * .3f, .007f, .004f);
    d = blend(d, crest * .85f, .020f);
    d = blend(d, capsule(q, {.016f, 1.768f, .252f}, {.062f, 1.772f, .190f}, .0125f), .010f);
    const V3 eyes[4]{{.026f, 1.746f, .262f}, {.047f, 1.747f, .232f}, {.018f, 1.722f, .280f}, {.060f, 1.738f, .196f}};
    const float size[4]{.0125f, .0105f, .0080f, .0080f};
    for (int i = 0; i < 4; ++i)
        d = carve(d, ball(q, eyes[i] + normalize(eyes[i] - V3{0, 1.73f, .17f}) * .006f, size[i] + .002f), .004f);
    if (fine)
        d -= .0015f * sq(ridge(p * 30.f, 2));
    join(h, d, Plate, Head);
    for (int i = 0; i < 4; ++i)
        join(h, ball(q, eyes[i], size[i]), Light, Head);
    // Mouth parts.
    join(h, ellipsoid(q, {0, 1.655f, .240f}, {.024f, .030f, .034f}), Flesh, Head, .006f);
    for (int i = 0; i < 3; ++i)
        join(h,
             spike(q, {.010f + .009f * float(i), 1.655f, .268f - .010f * float(i)},
                   {.012f + .012f * float(i), 1.625f, .285f - .012f * float(i)},
                   {.006f + .008f * float(i), 1.592f + .008f * float(i), .268f - .010f * float(i)}, .0060f),
             Tooth, Head);
    float jaw = spike(q, {.044f, 1.672f, .222f}, {.112f, 1.640f, .315f}, {.022f, 1.592f, .368f}, .0205f, .0015f, 12);
    for (int i = 0; i < 3; ++i) {
        const float t = .45f + .16f * float(i);
        const V3 at = V3{.044f, 1.672f, .222f} * sq(1 - t) + V3{.112f, 1.640f, .315f} * (2 * t * (1 - t)) +
                      V3{.022f, 1.592f, .368f} * sq(t);
        jaw = std::min(jaw, spike(q, at, at + V3{-.014f, -.004f, .004f}, at + V3{-.026f, -.002f, .002f}, .0070f));
    }
    join(h, jaw, Horn, Fang + f.side);
    return h;
}

void move(Pose &p, const Clip &clip, float u) {
    using creature::Keys;
    const std::string_view act = clip.name;
    const float turn = kTau * u, key = u * float(clip.count - 1);
    V3 shift, trunk, bend, look, sac;
    V3 wrist{.300f, 1.330f, .380f}, down{0, -.65f, .75f}, feet[6]{};
    float fangs = 0, limp = 0;
    if (act == "attack") {
        // up, forward, pitch, bend, look, arms wide, arms up, fangs, sac
        static const Keys<9> k{{{0, {0, 0, 0, 0, 0, 0, 0, 4, 0}},
                                {2, {-.10f, -.06f, 6, 10, -4, .3f, -.3f, 8, 10}},
                                {4.6f, {.10f, -.05f, -16, -20, 14, 1, 1, 26, -24}},
                                {5.8f, {.12f, -.05f, -18, -24, 16, 1, 1.05f, 30, -30}},
                                {7, {-.04f, .10f, 8, 20, -10, .15f, .1f, 34, 16}},
                                {8.2f, {-.05f, .10f, 8, 18, -8, .1f, .0f, 20, 8}},
                                {10, {0, 0, 0, 0, 0, 0, 0, 4, 0}}}};
        const auto v = k(key);
        shift = {0, v[0], v[1]}, trunk = {v[2], 0, 0}, bend = {v[3], 0, 0}, look = {v[4], 0, 0}, fangs = v[7],
        sac = {v[8], 0, 0};
        wrist = wrist + V3{.16f * v[5], .22f * v[6], -.10f * v[6]}, down = down + V3{.25f * v[5], .95f * v[6], 0};
        const float lift = smooth(3, 4.6f, key) * (1 - smooth(6, 7, key)); // the front pair paws the air
        feet[0] = {.06f * lift, .42f * lift, .10f * lift}, feet[1] = {-.04f * lift, .36f * lift, .14f * lift};
    } else if (act == "pain") {
        const float hit = std::sin(kPi * std::pow(clamp01(u), .55f));
        shift = V3{.05f, -.06f, -.08f} * hit, trunk = V3{-8, 12, 6} * hit, bend = V3{-16, 24, 14} * hit,
        look = V3{-22, 26, -10} * hit, fangs = 30 * hit, sac = V3{12, -14, 0} * hit;
        wrist = wrist + V3{.10f, .16f, -.14f} * hit, down = down + V3{.3f, .8f, 0} * hit,
        feet[3] = V3{0, .18f, .05f} * hit;
    } else if (act == "death") {
        static const Keys<6> k{{{0, {0, 0, 0, 0, 0, 0}},
                                {.22f, {.06f, -10, -20, 10, -20, .05f}},
                                {.55f, {-.52f, 6, 26, -8, 18, .6f}},
                                {.75f, {-.86f, 10, 52, -14, 40, 1}},
                                {1, {-.85f, 9, 58, -16, 46, 1}}}};
        const auto v = k(u);
        shift = {0, v[0], 0}, trunk = {v[1], 0, v[3] * .6f}, bend = {v[2], 0, v[3]}, look = {v[4], 10 * v[5], 0},
        limp = v[5], fangs = 26 * limp, sac = {-6 * limp, 0, 0};
        wrist = wrist + V3{.10f, -.02f, .02f} * limp;
    } else {
        const float s = std::sin(turn), c = std::cos(turn),
                    stride = act == "run"    ? 2.8f * .8f * .52f
                             : act == "walk" ? .8f * 1.2f * .60f
                                             : 0;
        shift = {.010f * s, .012f * std::cos(2 * turn), 0}, trunk = {1.5f * std::sin(2 * turn), 2.5f * c, 1.5f * s},
        bend = {3 + 2 * std::sin(turn + 1), 3 * s, 0}, look = {2 * s, 6 * std::sin(turn + 2), 3 * c},
        fangs = 6 + 6 * std::sin(2 * turn), sac = {4 * std::sin(turn - 1), 5 * c, 0};
        wrist = wrist + V3{0, .025f * s, .015f * c};
        for (int i = 0; i < 6; ++i) {
            const float phase = u + (((i >> 1) + i) % 2 ? .5f : 0) + .06f * float(i >> 1);
            if (stride > 0)
                feet[i] = creature::tread(phase, std::min(stride, .74f), act == "run" ? .52f : .60f,
                                          act == "run" ? .24f : .15f)
                              .at;
            else if (i == 1 || i == 4)
                feet[i] = {0, .05f * std::pow(std::max(0.f, std::sin(turn + float(i))), 3.f), 0}; // a restless tap
        }
    }
    const auto turned = [](V3 d) { return euler(d.x, d.y, d.z); };
    p.shift[Body] = shift, p.turn[Body] = turned(trunk);
    p.turn[Torso] = slerp({}, turned(bend), .5f), p.turn[Chest] = slerp({}, turned(bend), .5f);
    p.turn[Neck] = slerp({}, turned(look), .4f), p.turn[Head] = slerp({}, turned(look), .6f);
    p.turn[Sac] = turned(sac * .5f), p.turn[Sac1] = turned(sac * .5f);
    p.scale[Sac1] = V3{1, 1, 1} * (1 + .025f * std::sin(turn));
    for (int side = 0; side < 2; ++side) {
        const float sign = side ? -1.f : 1.f;
        const auto own = [&](V3 v) { return side ? mirror(v) : v; };
        p.turn[std::size_t(Fang + side)] = euler(0, sign * fangs * .8f, 0);
        const creature::Arm arm{Chest,
                                Arm + side,
                                Fore + side,
                                Hand + side,
                                own({.55f, -.30f, -.9f}),
                                own(normalize(kBlade - kWrist)),
                                own({0, -1, -.2f})};
        const float lag =
            act == "attack" || act == "pain" || act == "death" ? 0 : .02f * std::sin(turn + 2.2f * float(side));
        creature::reach(p, arm, own(wrist + V3{0, lag, 0}), own(down), own({0, -.8f, -.6f}), own({.55f, -.5f, -.75f}));
        for (int i = 0; i < 3; ++i) {
            const V3 rest = own(kTip[i]), hip = own(kHip[i]);
            V3 goal = rest + feet[i * 2 + side];
            if (limp > 0)
                goal = mix(goal, V3{rest.x * 1.12f, .02f + .10f * float(i == 1), rest.z * 1.08f}, limp);
            const V3 out = normalize(V3{goal.x - hip.x, 0, goal.z - hip.z});
            p.reach(Femur + 2 * i + side, Tibia + 2 * i + side, Tip + 2 * i + side, goal,
                    normalize(V3{out.x * .25f, 1, out.z * .25f}),
                    normalize(V3{(rest - hip).x * .25f, .6f, (rest - hip).z * .25f}));
        }
    }
}
} // namespace brood

} // namespace

Character dog() {
    using namespace hound;
    Character c;
    c.file = "dog.mdl";
    c.rig = hound::skeleton();
    c.layers = {{.name = "body",
                 .field = hound::body,
                 .box = {{-.17f, 0, -.92f}, {.17f, .92f, .52f}},
                 .cell = .0038f,
                 .triangles = 7000,
                 .share = 1,
                 .soft = .035f},
                {.name = "harness",
                 .field = harness,
                 .box = {{-.18f, 0, -.58f}, {.18f, .90f, .48f}},
                 .cell = .0029f,
                 .triangles = 5200,
                 .share = 1,
                 .soft = 0},
                {.name = "head",
                 .field = hound::head,
                 .box = {{-.11f, .72f, .38f}, {.11f, 1.0f, .78f}},
                 .cell = .0024f,
                 .triangles = 5200,
                 .share = 1.5f,
                 .soft = .006f}};
    const Scheme scheme{.plate = hex(0x6a2a1c),
                        .trim = hex(0x2a2c30),
                        .light = hex(0xff2a10),
                        .skin = hex(0x5c4a40),
                        .mottle = hex(0x3a201c),
                        .flesh = hex(0x6a2018),
                        .steel = hex(0x7c8086),
                        .wear = 1.2f,
                        .dirt = 1.2f,
                        .wet = .45f,
                        .vein = .5f};
    c.paint = [scheme](const Spot &s) { return paint(s, scheme); };
    c.relief = relief;
    creature::Quadruped q{.body = Body,
                          .hips = Hips,
                          .chest = Chest,
                          .neck = Neck,
                          .neck2 = Neck2,
                          .head = Head,
                          .jaw = Jaw,
                          .tail = {Tail, Tail1, Tail2, Tail3},
                          .walkSpeed = 1.f,
                          .runSpeed = 6.2f};
    for (int side = 0; side < 2; ++side) {
        q.fore[side] = {Upper + side, Fore + side, Wrist + side, Paw_ + side, {0, 0, -1}};
        q.hind[side] = {Thigh + side, Shank + side, Hock + side, Hind + side, {0, 0, 1}};
    }
    c.animate = [q](Pose &pose, const Clip &clip, float u) { creature::quadruped(pose, clip, u, q); };
    c.clips = {{"stand", 69, 9, true},  {"walk", 78, 8, true},  {"run", 48, 12, true},
               {"attack", 0, 8, false}, {"pain", 26, 6, false}, {"death", 8, 9, false}};
    c.frames = 86;
    return c;
}

Character fiend() {
    using namespace demon;
    Character c;
    c.file = "fiend.mdl";
    c.rig = demon::skeleton();
    c.layers = {{.name = "body",
                 .field = demon::body,
                 .box = {{-.56f, .03f, -1.12f}, {.56f, 1.40f, .47f}},
                 .cell = .0050f,
                 .triangles = 7200,
                 .share = 1,
                 .soft = .05f},
                {.name = "limbs",
                 .field = demon::limbs,
                 .box = {{-.70f, 0, -.30f}, {.70f, .74f, .72f}},
                 .cell = .0038f,
                 .triangles = 3400,
                 .share = 1.05f,
                 .soft = .010f},
                {.name = "iron",
                 .field = iron,
                 .box = {{-.60f, .30f, -.55f}, {.60f, 1.50f, .42f}},
                 .cell = .0036f,
                 .triangles = 5000,
                 .share = 1,
                 .soft = 0},
                {.name = "head",
                 .field = demon::head,
                 .box = {{-.32f, 1.09f, .24f}, {.32f, 1.60f, .74f}},
                 .cell = .0030f,
                 .triangles = 5800,
                 .share = 1.45f,
                 .soft = .008f}};
    const Scheme scheme{.trim = hex(0x2b2624),
                        .light = hex(0xff6a12),
                        .skin = hex(0x5e342a),
                        .mottle = hex(0x261214),
                        .flesh = hex(0x7a2018),
                        .horn = hex(0x54443a),
                        .steel = hex(0x5e5c5e),
                        .wear = 1.1f,
                        .dirt = 1.2f,
                        .wet = .5f,
                        .vein = .5f};
    c.paint = [scheme](const Spot &s) {
        Paint m = paint(s, scheme);
        if (s.mat == Light) {
            const float heat = noise(s.p * 26.f);
            m.color = mix(hex(0xc82604), hex(0xff9a2c), heat), m.glow = .5f + .4f * heat;
        }
        if (s.mat == Skin) { // the belly is paler, the back almost black, and the skin around the furnace is scorched
            const float back = smooth(-.3f, .8f, s.n.y);
            m.color = mix(m.color * 1.25f, m.color * V3{.36f, .32f, .34f}, .8f * back);
            const float scorch = smooth(.24f, .10f, length(s.p - V3{0, .99f, .312f}));
            m.color = mix(m.color, hex(0x140a08), .8f * scorch);
        }
        return m;
    };
    c.relief = relief;
    creature::Stalker f{.body = Body,
                        .hips = Hips,
                        .chest = Chest,
                        .neck = Neck,
                        .head = Head,
                        .jaw = Jaw,
                        .tail = {Tail, Tail1, Tail2, Tail3},
                        .walkSpeed = 1.2f,
                        .runSpeed = 6.6f,
                        .crouch = .04f,
                        .lift = .20f,
                        .walkTime = .8f,
                        .runTime = .6f};
    for (int side = 0; side < 2; ++side) {
        const auto own = [&](V3 v) { return side ? mirror(v) : v; };
        f.arm[side] = {Chest, Arm + side, Fore + side, Hand + side, own({.35f, .25f, -1}), own(kFingers), own(kPalm)};
        f.leg[side] = {Thigh + side, Shank + side, Hock + side, Toe + side, own({.12f, .15f, 1})};
    }
    const auto both_ = [](V3 at, V3 fingers, V3 palm, V3 elbow) {
        return std::pair{motion::Grasp{at, palm, fingers, elbow},
                         motion::Grasp{mirror(at), mirror(palm), mirror(fingers), mirror(elbow)}};
    };
    const auto hang = both_({.470f, .720f, .360f}, {-.20f, -.40f, .90f}, {-.45f, -.80f, -.25f}, {.55f, .30f, -1});
    f.stand = {{}, {}, {}, {4, 0, 0}, hang.first, hang.second};
    f.walk = f.stand, f.walk.pelvis = {3, 0, 0};
    const auto charge = both_({.440f, .800f, .420f}, {-.10f, -.20f, .97f}, {-.35f, -.90f, -.10f}, {.7f, .4f, -.9f});
    f.run = {{0, -.03f, .02f}, {12, 0, 0}, {2, 0, 0}, {6, 0, 0}, charge.first, charge.second};
    f.swing = {.02f, .05f, .16f};
    const motion::Posture guard = f.stand;
    motion::Posture coil = guard, rear = guard, slam = guard, rake = guard, hurt = guard;
    const auto wide = both_({.560f, .880f, .100f}, {.30f, -.35f, .85f}, {-.60f, -.60f, .50f}, {.5f, .5f, -1}),
               high = both_({.430f, 1.520f, .330f}, {.10f, .62f, .75f}, {-.30f, -.55f, .75f}, {1, .2f, -.6f});
    const auto hit = both_({.190f, .860f, .640f}, {-.25f, -.42f, .87f}, {-.30f, -.85f, -.35f}, {1, .35f, -.3f}),
               drag = both_({.300f, .700f, .420f}, {-.35f, -.60f, .70f}, {-.30f, -.60f, -.70f}, {.9f, .4f, -.5f});
    coil.hips = {0, -.11f, -.10f}, coil.pelvis = {10, 0, 0}, coil.chest = {8, 0, 0}, coil.left = wide.first,
    coil.right = wide.second;
    rear.hips = {0, .10f, .06f}, rear.pelvis = {-30, 0, 0}, rear.chest = {-14, 0, 0}, rear.head = {-6, 0, 0},
    rear.left = high.first, rear.right = high.second;
    slam.hips = {0, -.10f, .30f}, slam.pelvis = {16, 0, 0}, slam.chest = {16, 0, 0}, slam.head = {4, 0, 0},
    slam.left = hit.first, slam.right = hit.second;
    rake = slam, rake.hips = {0, -.12f, .26f}, rake.left = drag.first, rake.right = drag.second;
    f.attack = {{0, guard},
                {3, coil},
                {6.4f, rear, {0, 0, .04f}, {0, 0, -.04f}},
                {7.4f, rear, {0, .02f, .08f}, {0, 0, -.04f}},
                {9, slam, {0, 0, .22f}, {0, 0, .04f}},
                {10.6f, rake, {0, 0, .22f}, {0, 0, .04f}},
                {14, guard}};
    f.bite = {{{0, {6}}, {3, {4}}, {6.4f, {30}}, {9, {38}}, {10.4f, {8}}, {14, {6}}}};
    hurt.hips = {.02f, -.06f, -.10f}, hurt.pelvis = {-12, 14, 8}, hurt.chest = {-10, 20, 8}, hurt.head = {-24, 28, -14},
    hurt.left = wide.first, hurt.right.at = {-.480f, .820f, .240f};
    f.pain = {{0, guard}, {1.6f, hurt, {0, .06f, -.04f}}, {5, guard}};
    f.cry = {{{0, {6}}, {1.4f, {34}}, {5, {6}}}};
    f.death = {{{0, {0, 0, 0, 0, 0, 0, 0, 8}},
                {.20f, {0, .05f, -.08f, -18, 12, 6, .05f, 36}},
                {.50f, {-.14f, -.42f, -.04f, 12, 10, 40, .55f, 28}},
                {.72f, {-.26f, -.82f, 0, 6, 6, 84, 1, 20}},
                {1, {-.26f, -.81f, 0, 6, 6, 80, 1, 24}}}};
    c.animate = [f](Pose &pose, const Clip &clip, float u) { creature::stalker(pose, clip, u, f); };
    c.clips = {{"stand", 0, 13, true},    {"walk", 13, 8, true},  {"run", 21, 6, true},
               {"attack", 54, 15, false}, {"pain", 39, 6, false}, {"death", 45, 9, false}};
    c.frames = 69;
    return c;
}

Character shambler() {
    using namespace giant;
    Character c;
    c.file = "shambler.mdl";
    constexpr float size = 3.30f / 1.83f;
    c.rig = human::skeleton(size);
    const Fit fit{size};
    c.layers = {{.name = "body",
                 .field = fit.field(giant::body),
                 .box = fit.box({-.66f, .08f, -.24f}, {.66f, 1.72f, .24f}),
                 .cell = .0088f,
                 .triangles = 7200,
                 .share = 1},
                {.name = "iron",
                 .field = fit.field(gear_),
                 .box = fit.box({-.74f, .58f, -.27f}, {.74f, 1.86f, .26f}),
                 .cell = .0060f,
                 .triangles = 4600,
                 .share = .95f,
                 .soft = 0},
                {.name = "hide",
                 .field = fit.field(hide),
                 .box = fit.box({-.36f, .50f, -.31f}, {.36f, 1.05f, .31f}),
                 .cell = .0072f,
                 .triangles = 2600,
                 .share = .8f,
                 .soft = .20f},
                {.name = "limbs",
                 .field = fit.field(giant::limbs),
                 .box = fit.box({-.90f, 0, -.14f}, {.90f, 1.12f, .30f}),
                 .cell = .0054f,
                 .triangles = 4200,
                 .share = 1,
                 .soft = .012f},
                {.name = "head",
                 .field = fit.field(giant::head),
                 .box = fit.box({-.17f, 1.50f, -.13f}, {.17f, 1.84f, .20f}),
                 .bone = Head,
                 .cell = .0048f,
                 .triangles = 5400,
                 .share = 1.35f}};
    const Scheme scheme{.trim = hex(0x2c2f34),
                        .light = hex(0x5ab4ff),
                        .leather = hex(0x4a3626),
                        .skin = hex(0x928a7c),
                        .mottle = hex(0x857a72),
                        .flesh = hex(0x6a201a),
                        .horn = hex(0x5a4c3e),
                        .steel = hex(0x787c82),
                        .brass = hex(0xb0703a),
                        .wear = 1.f,
                        .dirt = 1.2f,
                        .wet = .35f,
                        .vein = .8f};
    c.paint = [scheme](const Spot &s) {
        Spot t = s;
        t.p = s.p * .62f; // marks stay the size they have on a man
        Paint m = paint(t, scheme);
        const V3 q = s.p * (1 / size);
        if (s.mat == Light) {
            const float beat = noise(s.p * 16.f),
                        web = s.layer ? 0.f : smooth(.72f, .90f, ridge(q * 26.f, 2)); // veins across the organs
            m.color = mix(hex(0x1a50e0), hex(0x8ad4ff), beat), m.glow = (s.layer ? .55f : .28f) + .35f * beat;
            m.color = mix(m.color, hex(0x10203c), .85f * web), m.glow *= 1 - .9f * web;
        }
        if (s.mat == Skin) {
            const float where = std::max({smooth(1.44f, 1.54f, q.y + .10f * std::fabs(q.z)),
                                          smooth(.40f, .47f, std::fabs(q.x)), smooth(.54f, .40f, q.y)}) *
                                (s.layer == 0);
            const float strand = noise(q * V3{85, 13, 85});
            m.color = mix(m.color, mix(hex(0x2a2320), hex(0x9c9078), smooth(.25f, .75f, strand)), .85f * where),
            m.rough = mix(m.rough, .85f, .7f * where);
            // Veins of light run out from the organs over the ribs; the hands and mouth are caked with blood.
            const float near = smooth(.20f, .04f, length(V3{std::fabs(q.x), q.y, q.z} - V3{.105f, 1.26f, .150f}));
            const float vein = smooth(.90f, .97f, ridge(q * 15.f, 2)) * near;
            m.color = mix(m.color, hex(0x7ac8ff), vein), m.glow = .5f * vein;
            const float gore = smooth(1.10f, .84f, q.y - .10f * fbm(q * 11.f)) *
                               smooth(.40f, .47f, std::fabs(q.x)); // dried blood, thicker towards the claws
            m.color = mix(m.color, hex(0x330b08), (.45f + .5f * smooth(.35f, .65f, fbm(q * 13.f))) * gore),
            m.rough = mix(m.rough, .38f, .6f * gore);
            m.color = m.color * mix(1.f, .55f, smooth(.45f, .10f, q.y));
        }
        return m;
    };
    c.relief = [](V3 p, V3 n, int mat) { return relief(p * .62f, n, mat) * 1.6f; };
    const motion::Grasp left{{.335f, .985f, .215f}, {-.70f, .20f, .65f}, {.06f, -.86f, .48f}, {.60f, -.10f, -1}},
        right{{-.335f, .985f, .215f}, {.70f, .20f, .65f}, {-.06f, -.86f, .48f}, {-.60f, -.10f, -1}};
    const auto both_ = [](V3 at, V3 thumb, V3 fingers, V3 elbow) {
        return std::pair{motion::Grasp{at, thumb, fingers, elbow},
                         motion::Grasp{mirror(at), mirror(thumb), mirror(fingers), mirror(elbow)}};
    };
    motion::Fighter f{.figure = {.size = size,
                                 .walkSpeed = 1.f,
                                 .runSpeed = 3.6f,
                                 .stance = .185f,
                                 .crouch = .070f,
                                 .lean = 14,
                                 .weight = 1.4f,
                                 .stagger = .10f},
                      .stand = {{}, {7, -10, 0}, {24, 2, 0}, {8, 0, 0}, left, right},
                      .walk = {{}, {5, 0, 0}, {25, 0, 0}, {8, 0, 0}, left, right}};
    const auto run = both_({.330f, 1.100f, .260f}, {-.65f, .30f, .68f}, {.06f, -.50f, .86f}, {.75f, 0, -1});
    f.run = {{0, -.01f, 0}, {8, 0, 0}, {36, 0, 0}, {6, 0, 0}, run.first, run.second};
    f.swing = {.012f, .02f, .085f}, f.breath = 1.5f;
    const motion::Posture guard = f.stand;
    motion::Posture gather = guard, lift = guard, strike = guard, again = guard, hurt = guard;
    const auto low = both_({.300f, .900f, .100f}, {-.5f, .4f, .75f}, {.1f, -.95f, .2f}, {.7f, .1f, -1}),
               high = both_({.240f, 1.830f, .080f}, {-.96f, .1f, .1f}, {-.10f, .95f, .30f}, {1, .1f, .2f}),
               front = both_({.170f, 1.250f, .520f}, {-.80f, .55f, .1f}, {-.05f, -.05f, 1}, {1, -.4f, -.2f});
    gather.hips = {0, -.05f, -.04f}, gather.chest = {38, 0, 0}, gather.head = {16, 0, 0}, gather.left = low.first,
    gather.right = low.second;
    lift.hips = {0, .015f, -.02f}, lift.pelvis = {-4, -10, 0}, lift.chest = {-12, 0, 0}, lift.head = {-16, 0, 0},
    lift.left = high.first, lift.right = high.second;
    strike.hips = {0, -.05f, .08f}, strike.pelvis = {12, -10, 0}, strike.chest = {34, 0, 0}, strike.head = {-4, 0, 0},
    strike.left = front.first, strike.right = front.second;
    again = lift, again.chest = {4, 0, 0}, again.left.at = {.260f, 1.640f, .240f},
    again.right.at = {-.260f, 1.640f, .240f};
    f.attack = {{0, guard},
                {1.6f, gather},
                {3.8f, lift},
                {5, strike, {0, 0, .10f}},
                {6.5f, again, {0, 0, .10f}},
                {8, strike, {0, 0, .14f}},
                {9.2f, strike, {0, 0, .14f}},
                {11, guard}};
    hurt.hips = {.02f, -.03f, -.07f}, hurt.chest = {-4, 28, 10}, hurt.head = {-18, 24, -8},
    hurt.left.at = {.400f, 1.180f, .200f}, hurt.right.at = {-.380f, 1.060f, .120f};
    f.pain = {{0, guard}, {1.6f, hurt}, {5, guard}};
    f.death = motion::Fall::Front, f.girth = 1.55f;
    c.animate = [f](Pose &pose, const Clip &clip, float u) { motion::fighter(pose, clip, u, f); };
    c.clips = {{"stand", 0, 17, true},    {"walk", 17, 12, true}, {"run", 29, 6, true},
               {"attack", 65, 12, false}, {"pain", 77, 6, false}, {"death", 83, 11, false}};
    c.frames = 94;
    return c;
}

Character shalrath() {
    Character c;
    c.file = "shalrath.mdl";
    c.rig = brood::skeleton();
    c.layers = {{.name = "body",
                 .field = brood::body,
                 .box = {{-.60f, .55f, -.72f}, {.60f, 1.74f, .52f}},
                 .cell = .0044f,
                 .triangles = 5600,
                 .share = 1,
                 .soft = .03f},
                {.name = "shell",
                 .field = brood::shell_,
                 .box = {{-.74f, 0, -.68f}, {.74f, 1.74f, .68f}},
                 .cell = .0040f,
                 .triangles = 9000,
                 .share = 1,
                 .soft = 0},
                {.name = "head",
                 .field = brood::head,
                 .box = {{-.20f, 1.56f, -.20f}, {.20f, 2.12f, .40f}},
                 .cell = .0030f,
                 .triangles = 5000,
                 .share = 1.4f,
                 .soft = 0}};
    const Scheme scheme{.light = hex(0xc05cff),
                        .skin = hex(0x4c3a52),
                        .mottle = hex(0x2a1430),
                        .flesh = hex(0x6a2a78),
                        .horn = hex(0x5a4058),
                        .wear = 1,
                        .dirt = .8f,
                        .wet = .85f,
                        .vein = .7f};
    c.paint = [scheme](const Spot &s) {
        Paint m = paint(s, scheme);
        const float grunge = fbm(s.p * 8.f), blotch = fbm(s.p * 30.f, 3);
        if (s.mat == Plate) { // chitin: ivory at the edges, stained violet towards the joints
            const float crease = smooth(-.04f, -.34f, s.curve), edge = smooth(.08f, .45f, s.curve);
            m = {mix(hex(0x8a7a66), hex(0xc2b294), grunge), .30f + .22f * blotch};
            m.color = mix(m.color, hex(0x43264e),
                          .75f * clamp01(.8f * smooth(.50f, .68f, fbm(s.p * 11.f + V3{4, 4, 1}, 3)) + .6f * crease +
                                         .5f * (1 - s.ao)));
            m.color = mix(m.color, hex(0xe0d4b8), .55f * edge), m.color = m.color * mix(1.f, .4f, crease);
        }
        if (s.mat == Slime) { // eggs shine through the skin of the sac
            const float egg = cells(s.p * V3{9.5f, 9.5f, 9.5f} + V3{.3f, .1f, .7f}, .7f).nearest;
            m.color = mix(hex(0x3a1846), hex(0xa85cc8), smooth(.52f, .12f, egg)) * (.6f + .6f * grunge),
            m.glow = .30f * smooth(.42f, .05f, egg), m.rough = .14f + .14f * blotch;
        }
        if (s.mat == Light)
            m.glow = .55f + .35f * grunge, m.color = mix(hex(0x8a30e8), hex(0xe8b0ff), grunge);
        return m;
    };
    c.relief = [](V3 p, V3 n, int mat) {
        return mat == Plate ? .0011f * ridge(p * V3{40, 40, 40}, 2) + .0004f * noise(p * 220.f) : relief(p, n, mat);
    };
    c.animate = brood::move;
    c.clips = {{"stand", 35, 12, true},  {"walk", 23, 12, true}, {"run", 47, 8, true},
               {"attack", 0, 11, false}, {"pain", 11, 5, false}, {"death", 16, 7, false}};
    c.frames = 55;
    return c;
}
