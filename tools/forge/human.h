#pragma once
// The human figure under every biped: joints, muscles, hands, and the poses they share.
// Modelled 1.80 m tall with the arms half raised; other sizes scale the whole field.

#include "sculpt.h"

namespace human {

// ---- Joints of the bind pose (left side; the right one mirrors X) -------------------------------------------
inline constexpr V3 kPelvis{0, .99f, 0}, kSpine{0, 1.10f, -.005f}, kRibs{0, 1.23f, -.012f}, kChest{0, 1.36f, -.010f},
    kNeck{0, 1.525f, -.020f}, kHead{0, 1.605f, .002f}, kSkull{0, 1.690f, .022f}, kHip{.098f, .945f, 0},
    kKnee{.118f, .515f, .015f}, kAnkle{.128f, .088f, -.018f}, kBall{.140f, .030f, .105f},
    kClavicle{.025f, 1.480f, .005f}, kShoulder{.190f, 1.455f, -.015f}, kElbow{.399f, 1.255f, -.021f},
    kWrist{.571f, 1.068f, .031f}, kKnuckles{.630f, 1.000f, .052f};
inline constexpr V3 kElbowPole{-.12f, -.12f, -1.f},
    kKneePole{.05f, 0, 1.f}; // where the joints bend towards in the bind pose

struct Half { // a point folded onto the left half of the body
    V3 q;
    int side; // 1: it was on the right
    explicit Half(V3 p) : q{std::fabs(p.x), p.y, p.z}, side{p.x < 0} {}
};
// Fields and boxes are written for a body of 1.80 m; this fits them to another size.
struct Fit {
    float size;
    [[nodiscard]] std::function<Hit(V3)> field(Hit (*of)(V3)) const {
        return [of, s = size](V3 p) {
            Hit h = of(p * (1 / s));
            h.d *= s;
            return h;
        };
    }
    [[nodiscard]] Bounds box(V3 lo, V3 hi) const { return {lo * size, hi * size}; }
};

// Bones in the order every biped shares; `kArm + side` and so on, side 0 is left.
enum Bones {
    Root,
    Pelvis,
    Spine,
    Ribs,
    Chest,
    Neck,
    Head,
    Pad,
    PadR,
    Collar,
    CollarR,
    Arm,
    ArmR,
    Fore,
    ForeR,
    Twist,
    TwistR,
    Hand,
    HandR,
    Thigh,
    ThighR,
    Knee,
    KneeR,
    Shin,
    ShinR,
    Foot,
    FootR,
    Toe,
    ToeR,
    Weapon,
    Count
};

inline Skeleton skeleton(float size = 1) {
    Skeleton s;
    const auto add = [&](const char *name, int parent, V3 at) { s.add(name, parent, at * size); };
    const auto pair = [&](const char *name, int parent, V3 at, bool sided = true) {
        s.add(std::string(name) + "_L", parent, at * size),
            s.add(std::string(name) + "_R", parent + (sided ? 1 : 0), mirror(at) * size);
    };
    add("root", -1, {}), add("pelvis", Root, kPelvis), add("spine", Pelvis, kSpine), add("ribs", Spine, kRibs),
        add("chest", Ribs, kChest);
    add("neck", Chest, kNeck), add("head", Neck, kHead);
    pair("pad", Chest, kShoulder, false), pair("collar", Chest, kClavicle, false), pair("arm", Collar, kShoulder),
        pair("fore", Arm, kElbow);
    pair("twist", Fore, mix(kElbow, kWrist, .55f)), pair("hand", Fore, kWrist);
    pair("thigh", Pelvis, kHip, false), pair("knee", Thigh, kKnee), pair("shin", Thigh, kKnee),
        pair("foot", Shin, kAnkle), pair("toe", Foot, kBall);
    s.add("weapon", -1, {}); // modelled around its grip and placed by the pose
    return s;
}

// ---- Muscles ------------------------------------------------------------------------------------------------
struct Shape {
    float bulk = 1;  // thickness of the muscles
    float belly = 0; // fat, metres
    float cut = 1;   // depth of the grooves between muscles: small fillets when large
    float waist = 1;
};

// The body without head, hands and feet. `q` has X >= 0; `side` is 0 for the left half and 1 for the right one.
inline Hit body(V3 q, int side, const Shape &s) {
    Hit h;
    const float b = s.bulk, k = .022f / s.cut;
    const auto torso = [&] {
        join(h, ellipsoid(q, {0, 1.300f, -.004f}, {.150f * b, .200f, .108f * b}), 0, Ribs);
        join(h, ellipsoid(q, {0, 1.405f, -.006f}, {.160f * b, .095f, .098f * b}), 0, Chest, .05f);
        join(h, ellipsoid(q, {0, 1.110f, s.belly * .5f}, {.130f * s.waist + s.belly, .150f, .092f * s.waist + s.belly}),
             0, Spine, .06f);
        join(h, ellipsoid(q, {0, .975f, -.006f}, {.152f * s.waist + s.belly * .5f, .112f, .106f * s.waist}), 0, Pelvis,
             .05f);
        join(h, ellipsoid(q, {.138f * b, 1.275f, -.046f}, {.050f * b, .150f, .060f * b}, euler(0, 0, -9)), 0, Ribs,
             k * 1.4f); // back
        join(h, ellipsoid(q, {.080f * b, 1.382f, .070f * b}, {.092f * b, .066f, .040f * b}, euler(-16, 16, 12)), 0,
             Chest, k * 1.3f); // breast
        join(h, cone(q, {.022f, 1.560f, -.040f}, {.150f * b, 1.482f, -.030f}, .034f * b, .034f * b), 0, Chest,
             k * 1.6f); // nape
        join(h, cone(q, {0, 1.500f, -.016f}, {0, 1.625f, .006f}, .060f * mix(1, b, .7f), .056f * mix(1, b, .6f)), 0,
             Neck, k * 1.4f);
        join(h, capsule(q, {.014f, 1.482f, .040f}, {.054f, 1.615f, -.006f}, .013f * b), 0, Neck, k);
        join(h, capsule(q, {.030f, 1.500f, .030f}, {.165f * b, 1.490f, .006f}, .011f), 0, Chest, k); // collarbone
        join(h, belly(q, {.034f, 1.02f, -.092f}, {.036f, 1.36f, -.098f}, .020f, .034f * b), 0, Ribs,
             k * 1.5f); // along the spine
        for (int i = 0; i < 4; ++i)
            join(h,
                 ellipsoid(
                     q,
                     {.033f, 1.225f - .062f * float(i), .078f + s.belly * (i == 0 ? 1.0f : 1.35f) - .004f * float(i)},
                     {.036f, .034f, .022f}),
                 0, i < 2 ? Ribs : Spine, k * 1.1f);
        join(h, ellipsoid(q, {.100f * s.waist + s.belly * .7f, 1.105f, .032f}, {.040f, .100f, .056f}, euler(0, 0, 8)),
             0, Spine, k * 1.4f);
        for (int i = 0; i < 4; ++i)
            join(h,
                 belly(q, {.128f * b - .007f * float(i), 1.330f - .036f * float(i), .040f - .002f * float(i)},
                       {.104f * b - .006f * float(i), 1.300f - .036f * float(i), .078f}, .006f, .013f),
                 0, Ribs, k * .6f);
        join(h, ellipsoid(q, {.074f, .930f, -.076f}, {.080f * b, .084f, .062f * b}), 0, Pelvis, k * 1.5f);
    };
    const auto arm = [&] {
        const int up = Arm + side, low = Fore + side, tw = Twist + side;
        join(h, ellipsoid(q, {.206f * mix(1, b, .5f), 1.440f, -.012f}, {.058f * b, .080f, .062f * b}, euler(0, 0, 32)),
             0, up, k * 1.6f);
        join(h, cone(q, kShoulder, kElbow, .040f * b, .032f * b), 0, up, k);
        join(h, belly(q, {.225f, 1.435f, .018f}, {.385f, 1.268f, .008f}, .018f, .040f * b, .55f), 0, up, k); // biceps
        join(h, belly(q, {.215f, 1.420f, -.040f}, {.385f, 1.262f, -.040f}, .020f, .041f * b, .42f), 0, up,
             k); // triceps
        join(h, ball(q, kElbow, .036f * mix(1, b, .4f)), 0, low, k);
        join(h, cone(q, kElbow, mix(kElbow, kWrist, .5f), .040f * b, .036f * b), 0, low, k);
        join(h, cone(q, mix(kElbow, kWrist, .5f), kWrist, .035f * b, .027f * mix(1, b, .5f)), 0, tw, k);
        join(h, belly(q, {.380f, 1.275f, .012f}, {.520f, 1.120f, .030f}, .014f, .030f * b, .35f), 0, low, k);
        join(h, belly(q, {.405f, 1.240f, -.030f}, {.535f, 1.095f, .004f}, .014f, .028f * b, .35f), 0, low, k);
    };
    const auto leg = [&] {
        const int up = Thigh + side, low = Shin + side;
        join(h, cone(q, {.092f, .930f, -.005f}, kKnee, .074f * b, .046f * mix(1, b, .6f)), 0, up, k * 2.2f);
        join(h, belly(q, {.105f, .930f, .035f}, {.120f, .560f, .042f}, .030f, .056f * b, .42f), 0, up,
             k * 1.2f); // quadriceps
        join(h, belly(q, {.150f, .900f, .000f}, {.146f, .575f, .020f}, .026f, .048f * b, .45f), 0, up, k * 1.2f);
        join(h, belly(q, {.076f, .800f, .020f}, {.096f, .560f, .030f}, .016f, .038f * b, .72f), 0, up, k);
        join(h, belly(q, {.090f, .910f, -.050f}, {.112f, .545f, -.030f}, .030f, .052f * b, .45f), 0, up,
             k * 1.2f);                                                                        // hamstrings
        join(h, ellipsoid(q, {.119f, .522f, .050f}, {.028f, .034f, .020f}), 0, low, k * 1.2f); // kneecap
        join(h, cone(q, kKnee, kAnkle, .044f * mix(1, b, .6f), .031f), 0, low, k * 1.5f);
        join(h, belly(q, {.100f, .490f, -.022f}, {.120f, .230f, -.038f}, .022f, .043f * b, .34f), 0, low, k);
        join(h, belly(q, {.140f, .490f, -.020f}, {.134f, .250f, -.036f}, .020f, .040f * b, .30f), 0, low, k);
        join(h, belly(q, {.128f, .470f, .028f}, {.128f, .170f, .012f}, .016f, .027f * b, .35f), 0, low, k);
    };
    torso();
    if (q.x > .10f && q.y > .9f)
        arm();
    if (q.y < 1.10f)
        leg();
    return h;
}
// A smooth hull of the torso alone, which plates and vests are laid over.
inline float torsoHull(V3 q, const Shape &s) {
    float d = ellipsoid(q, {0, 1.330f, .004f}, {.168f * s.bulk, .205f, .120f * s.bulk});
    d = blend(d, ellipsoid(q, {0, 1.110f, .002f}, {.138f * s.waist, .170f, .104f * s.waist}), .08f);
    return blend(d, ellipsoid(q, {0, .965f, -.006f}, {.162f * s.waist, .125f, .116f * s.waist}), .07f);
}

// ---- Hands --------------------------------------------------------------------------------------------------
// In the axes of a hand: Y runs from the wrist to the knuckles, Z is where the palm faces, X points to the thumb.
inline const Quat kHandTurn = frameOf(kKnuckles - kWrist, {-.74f, -.62f, -.10f}); // palm towards the thigh
inline V3 handSpace(V3 q) {                                                       // of the left hand in the bind pose
    const V3 p = rotate(conj(kHandTurn), q - kWrist);
    return {-p.x, p.y, p.z};
}
// A fist closed around a bar along X at (0, .088, .034). `thick` swells it into a glove.
inline float fist(V3 p, float thick = 0, bool trigger = false) {
    float d = box(p - V3{-.002f, .050f, -.004f}, {.040f + thick, .046f, .014f + thick}, .012f);
    d = blend(d, ellipsoid(p, {.022f, .034f, .010f}, {.022f + thick, .034f, .018f + thick}), .014f);
    for (int i = 0; i < 4; ++i) {
        const float x = .031f - .0205f * float(i), r = .0102f - .0007f * float(i == 3 ? 3 : 0) + thick * .8f;
        const float reach = i == 1 ? .004f : i == 3 ? -.007f : 0;
        const V3 a{x, .088f + reach * .5f, -.004f};
        if (trigger && i == 0) {
            const V3 b{x + .002f, .122f, .014f}, c{x + .001f, .146f, .032f};
            d = blend(d, capsule(p, a, b, r), .008f), d = blend(d, cone(p, b, c, r, r * .85f), .005f);
            continue;
        }
        const V3 b{x, .119f + reach, .022f}, c{x + .001f, .103f + reach * .6f, .055f}, e{x + .002f, .070f, .056f};
        d = blend(d, capsule(p, a, b, r), .008f), d = blend(d, cone(p, b, c, r, r * .95f), .004f),
        d = blend(d, cone(p, c, e, r * .95f, r * .85f), .004f);
    }
    const V3 t0{.036f, .022f, .010f}, t1{.050f, .058f, .032f}, t2{.030f, .080f, .060f};
    d = blend(d, cone(p, t0, t1, .0150f + thick, .0125f + thick), .012f);
    return blend(d, cone(p, t1, t2, .0125f + thick, .0100f + thick), .005f);
}
// Spread fingers, half bent, ending in claws of length `claw` (reported apart so that they can be painted as horn).
struct Claws {
    float skin, horn;
};
inline Claws talons(V3 p, float size, float claw, float bend = 1, int fingers = 4) {
    p = p * (1 / size);
    float d = box(p - V3{0, .050f, -.004f}, {.040f, .044f, .015f}, .013f), horn = 1e9f;
    d = blend(d, ellipsoid(p, {.022f, .034f, .010f}, {.022f, .034f, .018f}), .014f);
    for (int i = 0; i < fingers; ++i) {
        const float u = fingers > 1 ? float(i) / float(fingers - 1) : .5f, x = mix(.034f, -.034f, u),
                    out = mix(.018f, -.022f, u);
        const V3 a{x, .088f, -.004f}, b{x + out * .7f, .126f, .002f + .006f * bend},
            c{x + out * 1.3f, .152f, .012f + .020f * bend}, e{x + out * 1.5f, .166f, .022f + .034f * bend};
        d = blend(d, cone(p, a, b, .0115f, .0105f), .010f), d = blend(d, ball(p, b, .0118f), .005f);
        d = blend(d, cone(p, b, c, .0100f, .0090f), .005f), d = blend(d, cone(p, c, e, .0095f, .0080f), .005f);
        horn = std::min(horn, spike(p, mix(c, e, .75f), e + V3{out * .2f, claw * .45f, claw * .10f},
                                    e + V3{out * .3f, claw * .62f, claw * .78f}, .0078f, .0008f, 6));
    }
    const V3 t0{.034f, .024f, .008f}, t1{.062f, .056f, .022f}, t2{.070f, .086f, .040f};
    d = blend(d, cone(p, t0, t1, .0155f, .0120f), .012f), d = blend(d, cone(p, t1, t2, .0115f, .0090f), .005f);
    horn = std::min(horn, spike(p, mix(t1, t2, .8f), t2 + V3{0, claw * .4f, claw * .15f},
                                t2 + V3{-claw * .15f, claw * .5f, claw * .6f}, .0080f, .0008f, 6));
    return {d * size, horn * size};
}

// ---- Boots --------------------------------------------------------------------------------------------------
struct Boot {
    float upper, sole;
};
inline Boot boot(V3 q, float thick = .012f, float shaft = .27f) {
    static const V3 heel{.126f, .048f, -.045f}, mid{.133f, .058f, .050f}, toe{.146f, .046f, .142f};
    const V3 up{.122f, shaft, -.012f};
    float d = cone(q, up, {.128f, .085f, -.020f}, .053f + thick, .044f + thick);
    d = blend(d, ellipsoid(q, heel, {.036f + thick, .046f, .042f + thick}), .03f);
    d = blend(d, cone(q, {.129f, .078f, .005f}, mid, .038f + thick, .034f + thick), .03f);
    d = blend(d, ellipsoid(q, toe, {.040f + thick, .034f + thick * .6f, .058f + thick}, euler(6, 6)), .03f);
    d = both(d, .024f - q.y, .004f);
    // The sole follows the outline of the foot seen from above.
    const V2 f{q.x, q.z};
    float outline = polygon(f,
                            {{.104f, -.082f},
                             {.152f, -.082f},
                             {.166f, -.02f},
                             {.178f, .08f},
                             {.186f, .142f},
                             {.166f, .190f},
                             {.128f, .192f},
                             {.104f, .150f},
                             {.106f, .06f}},
                            .008f + thick * .4f);
    float sole = chamferBoth(outline, std::fabs(q.y - .016f) - .015f, .005f);
    const float lug =
        std::min(std::fabs(wrap(q.z + .35f * std::fabs(q.x - .14f), .024f)) - .004f, std::fabs(q.x - .143f) - .003f);
    sole = sink(sole, std::max(lug, q.y - .008f) * .8f);
    return {d, sole};
}

} // namespace human
