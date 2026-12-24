// Things without a skeleton worth the name: the flying scrag, the tar spawn and the rotfish.

#include "cast.h"
#include "creature.h"
#include "flesh.h"

namespace {
using namespace gear;
using human::Half;

// ---- Scrag --------------------------------------------------------------------------------------------------------
namespace scrag {
enum Bones {
    Root,
    Body,
    Chest,
    Neck,
    Head,
    Jaw,
    Wing,
    WingR,
    Wing1,
    Wing1R,
    Wing2,
    Wing2R,
    Feeler,
    FeelerR,
    Feeler1,
    Feeler1R,
    Tail,
    Tail1,
    Tail2,
    Tail3,
    Tail4,
    Tail5
};
constexpr V3 kWing[]{{.095f, 1.010f, .010f}, {.360f, 1.130f, .000f}, {.640f, 1.080f, -.060f}, {.905f, .930f, -.200f}};
constexpr V3 kTail[]{{0, .760f, -.060f}, {0, .610f, -.125f}, {0, .465f, -.165f}, {0, .330f, -.160f},
                     {0, .215f, -.105f}, {0, .125f, -.020f}, {0, .075f, .090f}};
constexpr V3 kFeeler[]{{.050f, .900f, .100f}, {.075f, .760f, .150f}, {.070f, .610f, .145f}};

Skeleton skeleton() {
    Skeleton s;
    s.add("root", -1, {}), s.add("body", Root, {0, .860f, -.010f}), s.add("chest", Body, {0, .980f, .030f}),
        s.add("neck", Chest, {0, 1.075f, .080f}), s.add("head", Neck, {0, 1.120f, .170f}),
        s.add("jaw", Head, {0, 1.095f, .205f});
    const auto pair = [&](const char *name, int parent, V3 at, bool sided) {
        s.add(std::string(name) + "_L", parent, at), s.add(std::string(name) + "_R", parent + sided, mirror(at));
    };
    pair("wing", Chest, kWing[0], false), pair("wing_1", Wing, kWing[1], true), pair("wing_2", Wing1, kWing[2], true),
        pair("feeler", Body, kFeeler[0], false), pair("feeler_1", Feeler, kFeeler[1], true);
    for (int i = 0; i < 6; ++i)
        s.add("tail_" + std::to_string(i), i ? Tail + i - 1 : int(Body), kTail[i]);
    return s;
}

Hit body(V3 p) {
    const Half f(p);
    const V3 q = f.q;
    const int side = f.side;
    Hit h;
    join(h, ellipsoid(q, {0, .965f, .010f}, {.120f, .150f, .110f}), Skin, Chest);
    join(h, ellipsoid(q, {0, .840f, -.030f}, {.088f, .130f, .085f}), Skin, Body, .05f);
    join(h, cone(q, {0, 1.020f, .040f}, {0, 1.120f, .165f}, .082f, .062f), Skin, Neck, .05f);
    // A hood like a cobra's.
    const V3 k = Placed{{0, 1.080f, .040f}, euler(28)}(q);
    const float hood =
        both(std::fabs(k.z + 1.7f * sq(k.x) - .02f) - .0125f, rect({k.x, k.y}, {.150f, .125f}, .120f), .008f) * .85f;
    join(h, hood, Skin, Chest, .035f);
    for (int i = 0; i < 6; ++i) { // the tail
        const float a = .078f * std::pow(.70f, float(i)), b = .078f * std::pow(.70f, float(i + 1));
        const float d = cone(q, kTail[i], kTail[i + 1], a, b);
        if (d < .10f)
            join(h, d, Skin, Tail + i, .03f);
    }
    join(h, spike(q, kTail[5], {0, .080f, .060f}, {0, .150f, .175f}, .020f), Horn, Tail5);
    for (int i = 0; i < 2; ++i)
        join(h,
             spike(q, mix(kTail[5], kTail[6], .4f), {.040f, .085f + .04f * float(i), .080f},
                   {.050f, .135f + .05f * float(i), .060f}, .0095f),
             Horn, Tail5);
    // ---- Wings: a long arm, two fingers and the skin between them ----
    if (q.x > .02f) {
        for (int i = 0; i < 3; ++i)
            join(h, cone(q, kWing[i], kWing[i + 1], .034f - .010f * float(i), .025f - .0095f * float(i)), Skin,
                 Wing + 2 * i + side, .012f);
        for (int i = 1; i < 3; ++i)
            join(h, ball(q, kWing[i], .031f - .008f * float(i)), Skin, Wing + 2 * i + side, .010f);
        join(h, spike(q, kWing[1], kWing[1] + V3{.010f, .070f, .030f}, kWing[1] + V3{-.02f, .105f, .085f}, .0165f),
             Horn, Wing1 + side);
        // Height and leading edge above every x.
        int s = q.x < kWing[1].x ? 0 : q.x < kWing[2].x ? 1 : 2;
        const float t = clamp01((q.x - kWing[s].x) / (kWing[s + 1].x - kWing[s].x)),
                    top = mix(kWing[s].y, kWing[s + 1].y, t), lead = mix(kWing[s].z, kWing[s + 1].z, t);
        const float u = clamp01(q.x / .905f), scallop = .050f * std::fabs(std::sin(u * 3 * kPi)) * smooth(.05f, .2f, u);
        const float depth =
            .50f * (1 - std::pow(u, 1.9f)) + .050f - scallop + .026f * noise(V3{q.x * 26, side ? 4.f : 0.f, 0});
        const float back = clamp01((lead - q.z) / std::max(depth, .02f));
        const float sheet = top - .19f * std::pow(back, 1.4f) * (1 - .45f * u) + .012f * std::sin(q.x * 26 + q.z * 14);
        float edge = std::max({lead - depth - q.z, q.z - lead, q.x - .900f, .03f - q.x});
        float skin = both((std::fabs(q.y - sheet) - .0052f) * .72f, edge, .004f);
        // Fingers that stretch the skin.
        for (int i = 1; i < 3; ++i) {
            const V3 from = kWing[i], to{from.x - (i == 1 ? .10f : -.02f), 0, from.z - (i == 1 ? .40f : .30f)};
            const float a = clamp01(dot(V2{q.x - from.x, q.z - from.z}, V2{to.x - from.x, to.z - from.z}) /
                                    dot(V2{to.x - from.x, to.z - from.z}, V2{to.x - from.x, to.z - from.z}));
            const float off = length(V2{q.x - mix(from.x, to.x, a), q.z - mix(from.z, to.z, a)}),
                        r = mix(.0125f, .0035f, a);
            skin = blend(skin, std::max(std::hypot(off, (q.y - sheet) * .8f) - r, edge - .010f), .008f);
        }
        if (fine) {
            skin -= .0014f * smooth(.80f, .95f, ridge(p * V3{16, 3, 16}, 2));
            const float hole = noise(p * V3{17, 4, 17} + V3{1, 0, 5});
            skin = std::max(skin, (hole - .80f - .1f * (1 - back)) * .06f);
        }
        join(h, skin, Flesh, back > .75f && q.x < .20f ? int(Body) : Wing + 2 * s + side, .010f);
    }
    for (int i = 0; i < 2; ++i)
        join(h, cone(q, kFeeler[i], kFeeler[i + 1], .017f - .007f * float(i), .0105f - .007f * float(i)), Skin,
             Feeler + 2 * i + side, .012f);
    if (fine) {
        const float belly = smooth(.0f, .06f, q.z) * (q.x < .10f);
        h.d -= .0030f * smooth(-.2f, .9f, std::cos(q.y * kTau / .034f)) * belly * (h.mat == Skin) +
               .0016f * sq(ridge(p * 24.f, 2)) * (h.mat == Skin);
    }
    return h;
}

Hit gear_(V3 p) { // what the laboratory added: a throttle around the neck and three phials
    const V3 q{std::fabs(p.x), p.y, p.z};
    Hit h;
    const V3 centre{0, 1.072f, .098f}, axis = normalize(V3{0, .62f, .78f});
    const V3 k = Placed{centre, frameOf(axis, {0, 1, 0})}(q);
    const float r = std::hypot(k.x, k.z);
    float ring = chamferBoth(std::fabs(r - .083f) - .0090f, std::fabs(k.y) - .020f, .005f);
    ring = groove(ring, k.y, .0014f, .0035f);
    for (int i = 0; i < 4; ++i) {
        const float b = .4f + .75f * float(i);
        ring = bolt(ring, k, {.092f * std::sin(b), 0, .092f * std::cos(b)}, {std::sin(b), 0, std::cos(b)}, .0065f);
    }
    join(h, ring, Steel, Neck);
    for (int i = -1; i < 2; ++i) {
        const V3 at = p - V3{.036f * float(i), .975f, -.128f + .010f * float(i * i)};
        float phial = cylinder(at, .0150f, .040f, .006f);
        join(h, phial, Light, Chest);
        join(h, std::max(std::hypot(at.x, at.z) - .0175f, std::fabs(std::fabs(at.y) - .042f) - .0085f), Steel, Chest);
    }
    static const Curve hoseA{
        {.0f, 1.020f, -.125f}, {.055f, 1.085f, -.110f}, {.094f, 1.105f, -.030f}, {.082f, 1.090f, .055f}};
    join(h, hose(q, hoseA, .0070f, 120, .14f), Polymer, Chest);
    join(h, bevelBox(q - V3{0, .975f, -.112f}, {.056f, .050f, .014f}, .006f), Trim, Chest);
    return h;
}

Hit head(V3 p) {
    const V3 q{std::fabs(p.x), p.y, p.z};
    Hit h;
    float d = blend(ellipsoid(q, {0, 1.165f, .215f}, {.074f, .062f, .120f}, euler(10)),
                    ellipsoid(q, {0, 1.140f, .300f}, {.052f, .040f, .066f}, euler(16)), .04f);
    d = blend(d, capsule(q, {.020f, 1.205f, .270f}, {.072f, 1.185f, .190f}, .014f), .014f);
    d = blend(d, spike(q, {.045f, 1.205f, .200f}, {.085f, 1.255f, .120f}, {.095f, 1.275f, .020f}, .020f),
              .014f); // swept horns of cartilage
    // The mouth is a tunnel lined with teeth.
    const V3 lip{0, 1.118f, .345f}, in = normalize(V3{0, .10f, 1});
    const float along = dot(q - lip, in), r = length(q - lip - in * along);
    d = std::max(d, -std::max(r * mix(1.f, .92f, clamp01(-along * 6)) - .036f, -along - .125f));
    for (const V3 e : {V3{.040f, 1.178f, .305f}, V3{.055f, 1.172f, .268f}, V3{.064f, 1.160f, .228f}})
        d = carve(d, ball(q, e + normalize(e - V3{0, 1.14f, .22f}) * .004f, .0105f), .003f);
    if (fine)
        d -= .0020f * sq(ridge(p * 28.f, 2));
    join(h, d, Skin, Head);
    for (const V3 e : {V3{.040f, 1.178f, .305f}, V3{.055f, 1.172f, .268f}, V3{.064f, 1.160f, .228f}})
        join(h, ball(q, e, .0088f), Eye, Head);
    join(h, std::max(r - .038f, std::fabs(along + .100f) - .020f), Light, Head);
    float jaw = blend(cone(q, {.048f, 1.095f, .215f}, {.020f, 1.068f, .335f}, .021f, .015f),
                      ellipsoid(q, {0, 1.070f, .300f}, {.034f, .014f, .052f}), .014f);
    jaw = std::max(jaw, -(r - .033f));
    join(h, jaw, Skin, Jaw, .003f);
    for (int ring = 0; ring < 2; ++ring)
        for (int i = 0; i < 9; ++i) {
            const float a = (float(i) + .5f * float(ring)) / 9 * kPi, s = std::sin(a), c = std::cos(a),
                        z = -.006f - .030f * float(ring);
            const V3 up = normalize(cross(in, V3{1, 0, 0})), side{1, 0, 0}, out = side * s - up * c;
            const V3 from = lip + in * z + out * .036f;
            const float size = ring ? .020f : i == 1 || i == 7 ? .034f : .024f;
            join(h,
                 spike(q, from, from + in * .012f - out * (size * .45f), from + in * .006f - out * size, .0050f, .0006f,
                       5),
                 Tooth, c > .1f ? int(Jaw) : int(Head));
        }
    return h;
}

void move(Pose &p, const Clip &clip, float u) {
    using creature::Keys;
    const std::string_view act = clip.name;
    const float turn = kTau * u, key = u * float(clip.count - 1);
    V3 shift, body, chest, look;
    float flaps = 2, power = 1, jaw = 6, tuck = 0, limp = 0, tailCurl = 0;
    if (act == "stand") {
        look = {-2, 8 * std::sin(turn), 0};
    } else if (act == "run") {
        flaps = 3, power = 1.25f, body = {26, 0, 0}, chest = {8, 0, 0}, look = {-26, 5 * std::sin(turn), 0},
        tailCurl = 16, jaw = 10;
    } else if (act == "attack") { // two gouts of acid
        static const Keys<6> k{{{0, {0, 0, 0, 0, 6, 0}},
                                {3, {-.10f, .07f, -22, -26, 12, .5f}},
                                {4.2f, {-.11f, .08f, -24, -28, 20, .6f}},
                                {5, {.12f, -.03f, 18, 14, 34, -.4f}},
                                {6.4f, {-.04f, .04f, -12, -18, 14, .4f}},
                                {8.2f, {-.10f, .07f, -22, -26, 22, .6f}},
                                {9, {.12f, -.03f, 18, 14, 34, -.4f}},
                                {10.2f, {.04f, 0, 6, 4, 16, 0}},
                                {12, {0, 0, 0, 0, 6, 0}}}};
        const auto v = k(key);
        shift = {0, v[1], v[0]}, body = {v[2] * .5f, 0, 0}, chest = {v[2] * .5f, 0, 0}, look = {v[3] * .6f, 0, 0},
        jaw = v[4], tuck = v[5], flaps = 2, power = .8f;
    } else if (act == "pain") {
        const float hit = std::sin(kPi * std::pow(clamp01(u), .55f));
        shift = V3{.04f, -.06f, -.10f} * hit, body = V3{-20, 26, 18} * hit, chest = V3{-10, 10, 0} * hit,
        look = V3{-24, 20, -14} * hit, jaw = 6 + 26 * hit, tuck = .9f * hit, flaps = 1, power = .6f * (1 - hit);
    } else if (act == "death") {
        // It folds up and drops: the clip ends with a heap on the floor.
        static const Keys<8> k{{{0, {0, 0, 0, 0, 0, 6, 0, 0}},
                                {.18f, {.05f, -.05f, -26, 14, -20, 34, .8f, .05f}},
                                {.55f, {-.32f, .02f, 38, 30, 20, 26, .9f, .5f}},
                                {.80f, {-.765f, .05f, 84, 24, 6, 20, .35f, 1}},
                                {1, {-.770f, .05f, 86, 26, 8, 22, .30f, 1}}}};
        const auto v = k(u);
        shift = {0, v[0], v[1]}, body = {v[2], v[3], 0}, look = {v[4] * .6f, 0, 12 * v[7]}, jaw = v[5], tuck = v[6],
        limp = v[7], power = .5f * (1 - limp), flaps = 1;
    }
    const float beat = kTau * u * flaps, down = std::sin(beat);
    shift.y += .045f * power * std::sin(beat - 1.9f);
    const auto turned = [](V3 d) { return euler(d.x, d.y, d.z); };
    p.shift[Body] = shift, p.turn[Body] = turned(body),
    p.turn[Chest] = turned(chest + V3{2.5f * power * std::sin(beat - 1.2f), 0, 0});
    p.turn[Neck] = slerp({}, turned(look), .5f), p.turn[Head] = slerp({}, turned(look), .5f), p.turn[Jaw] = euler(jaw);
    for (int side = 0; side < 2; ++side) {
        const float sign = side ? -1.f : 1.f;
        const auto flap = [&](float lift, float sweep, float twist) { return euler(twist, sweep * sign, lift * sign); };
        const float spread = 1 - .9f * limp;
        p.turn[std::size_t(Wing + side)] = flap((26 * down * power + 6 + 26 * tuck) * spread - 6 * limp,
                                                16 * tuck + 24 * limp, 9 * std::cos(beat) * power);
        p.turn[std::size_t(Wing1 + side)] =
            flap((22 * std::sin(beat - .8f) * power - 4 - 44 * tuck) * spread + 4 * limp, 18 * tuck + 20 * limp, 0);
        p.turn[std::size_t(Wing2 + side)] =
            flap((24 * std::sin(beat - 1.5f) * power - 6 - 30 * tuck) * spread + 8 * limp, 14 * tuck + 26 * limp, 0);
        for (int i = 0; i < 2; ++i)
            p.turn[std::size_t(Feeler + 2 * i + side)] =
                euler((8 + 7 * float(i)) * std::sin(turn * 2 - .9f * float(i) + float(side)) -
                          body.x * .6f * (1 - limp) - 50 * limp * float(i),
                      0, 5 * std::sin(turn + float(side) * 2));
    }
    for (int i = 0; i < 6; ++i) {
        const float whip = std::sin(turn * (flaps > 2 ? 2.f : 1.f) - .75f * float(i)),
                    side = std::sin(turn * 2 - .7f * float(i) + 1);
        p.turn[std::size_t(Tail + i)] =
            euler((4 + 2.4f * float(i)) * whip * (1 - limp) + tailCurl * (i ? .25f : 1.f) - (i ? 4.f : 26.f) * limp -
                      (i < 3 ? 10.f : 0.f) * limp,
                  (9 * float(i % 2 ? 1 : -1) + 14) * limp, (3 + 2.0f * float(i)) * side * (1 - limp));
    }
}
} // namespace scrag

// ---- Tar spawn ----------------------------------------------------------------------------------------------------
namespace tar {
enum Bones { Root, Base, Mid, Top, Skull, Jaw, Arm, Arm1, Hand, Lobe, Lobe1, Lobe2, Rib };
constexpr V3 kSkull{-.030f, .500f, .285f}, kArm[]{{.270f, .400f, .130f}, {.455f, .585f, .215f}, {.470f, .760f, .345f}};
constexpr float kSkullSize = 1.75f;

Skeleton skeleton() {
    Skeleton s;
    s.add("root", -1, {}), s.add("base", Root, {0, 0, 0}), s.add("mid", Root, {0, .26f, 0}),
        s.add("top", Mid, {0, .52f, 0}), s.add("skull", Top, kSkull), s.add("jaw", Skull, kSkull + V3{0, -.06f, -.04f});
    s.add("arm", Mid, kArm[0]), s.add("arm_1", Arm, kArm[1]), s.add("hand", Arm1, kArm[2]),
        s.add("lobe", Mid, {-.28f, .36f, -.10f}), s.add("lobe_1", Top, {.06f, .74f, -.10f}),
        s.add("lobe_2", Mid, {.12f, .34f, -.30f}), s.add("rib", Mid, {-.30f, .30f, .20f});
    return s;
}
V3 toSkull(V3 p) {
    return rotate(conj(euler(-14, -8, 10)), p - kSkull) * (1 / kSkullSize) + V3{0, 1.690f, .030f};
} // into the axes of flesh::face

Hit mass(V3 p) {
    Hit h;
    const V3 w = p + V3{snoise(p * 3.2f), snoise(p * 3.2f + V3{4, 4, 4}), snoise(p * 3.2f + V3{8, 1, 3})} * .055f;
    join(h, ellipsoid(w, {0, .330f, -.030f}, {.390f, .330f, .370f}), Slime, Mid);
    join(h, ellipsoid(w, {.030f, .610f, .040f}, {.270f, .250f, .270f}), Slime, Top, .12f);
    join(h, ellipsoid(w, {.090f, .790f, -.070f}, {.120f, .110f, .130f}), Slime, Lobe1, .09f);
    join(h, ellipsoid(w, {-.300f, .360f, -.090f}, {.190f, .210f, .200f}), Slime, Lobe, .10f);
    join(h, ellipsoid(w, {.140f, .320f, -.320f}, {.210f, .200f, .180f}), Slime, Lobe2, .10f);
    join(h, ellipsoid(w, kSkull + V3{.010f, .020f, -.130f}, {.165f, .200f, .130f}), Slime, Skull, .07f);
    // A skirt that has run out over the floor.
    const float a = std::atan2(p.x, p.z), r = std::hypot(p.x, p.z);
    const float lobes =
        .500f + .055f * std::sin(a * 5 + .6f) + .035f * std::sin(a * 9 + 2) + .025f * std::sin(a * 14 + 1);
    join(h, std::max((r - lobes) * .7f, (p.y - .085f * std::sqrt(clamp01(1 - r / lobes)) - .012f) * .8f), Slime, Base,
         .10f);
    // Strands that stretch between the jaws and up from the crown.
    for (int i = 0; i < 5; ++i) {
        const float s = float(i) - 2, x = kSkull.x + .034f * s;
        if (std::fabs(p.y - .355f) < .085f)
            join(h,
                 std::hypot(p.x - x - .006f * std::sin(p.y * 40 + s), p.z - kSkull.z - .165f + .030f * s * s * .5f) -
                     .0050f - .012f * sq((p.y - .355f) / .07f),
                 Slime, Jaw, .010f);
    }
    // Arms of tar around what it is digesting.
    join(h, spike(p, {.090f, .820f, -.080f}, {.150f, .960f, -.060f}, {.080f, 1.020f, .030f}, .050f, .006f), Slime,
         Lobe1, .05f);
    join(h, spike(p, {-.340f, .500f, -.120f}, {-.520f, .640f, -.140f}, {-.500f, .780f, -.040f}, .055f, .006f), Slime,
         Lobe, .05f);
    join(h, cone(w, kArm[0], kArm[1], .100f, .052f), Slime, Arm, .06f);
    join(h, cone(w, kArm[1], mix(kArm[1], kArm[2], .55f), .052f, .030f), Slime, Arm1, .03f);
    h.d = std::max(h.d, .001f - p.y);
    if (fine)
        h.d -= .0050f * fbm(p * 11.f, 3) + .006f * smooth(.30f, .05f, cells(p * 9.f).nearest); // slow bubbles
    return h;
}

Hit remains(V3 p) {
    Hit h;
    { // a head that went under long ago
        const V3 s = toSkull(p), q{std::fabs(s.x), s.y, s.z};
        if (length(p - kSkull) < .42f) {
            Hit f = flesh::face(q, s.x < 0,
                                {.gaunt = 1, .brow = .6f, .open = .045f, .nose = false, .lips = false, .ears = false},
                                Skull);
            if (f.mat == Skin)
                f.mat = Horn;
            if (f.mat == Eye)
                f.mat = Light;
            if (s.y < 1.640f && f.mat != Light && s.z > .0f)
                f.bone = Jaw;
            f.d *= kSkullSize;
            h = f;
        }
    }
    { // the bones of an arm that still reaches out
        const V3 a = mix(kArm[0], kArm[1], .5f), b = kArm[1], c = kArm[2];
        join(h, std::min(cone(p, a, b, .0225f, .0190f), ball(p, b, .0290f)), Horn, Arm);
        const V3 side = normalize(cross(c - b, V3{0, 1, 0})) * .0155f;
        join(h, std::min(cone(p, b + side, c + side, .0130f, .0110f), cone(p, b - side, c - side, .0130f, .0110f)),
             Horn, Arm1);
        const V3 g = Placed{c, frameOf(V3{.10f, .75f, .55f}, V3{0, -.55f, .8f})}(p);
        const auto [skin, claw] = human::talons({-g.x, g.y, g.z}, 1.42f, .020f, 1.0f);
        join(h, skin + .0045f, Horn, Hand), join(h, claw, Tooth, Hand);
    }
    // Ribs, a steel helmet and a chain, half swallowed.
    for (int i = 0; i < 4; ++i) {
        const float t = float(i) * .052f;
        join(h,
             spike(p, {-.300f - .2f * t, .420f - t, .060f}, {-.475f, .440f - t, .200f + .3f * t},
                   {-.330f, .350f - t, .375f}, .0140f, .0070f, 9),
             Tooth, Rib);
    }
    const V3 k = Placed{{.215f, .690f, -.190f}, euler(-34, 30, -28)}(p);
    float dome = std::max(shell(ellipsoid(k, {.125f, .110f, .145f}), .0045f), -.018f - k.y + .10f * std::max(0.f, k.z));
    const float brim =
        std::max(shell(ellipsoid(k, {.150f, .050f, .175f}), .0040f), std::max(-.030f - k.y, k.y - .004f));
    dome = blend(dome, brim, .008f);
    join(h, dome, Steel, Top);
    for (int i = 0; i < 9; ++i) {
        const float t = float(i) / 8, a = -1.9f + 1.5f * t;
        const V3 at{.44f * std::sin(a), .20f - .17f * t + .05f * std::sin(t * 6), .44f * std::cos(a)};
        const V3 r0 = p - at;
        const V3 along = normalize(V3{std::cos(a), -.3f, -std::sin(a)}),
                 q = Placed{{}, frameOf(along, V3{std::sin(a), 0, std::cos(a)})}(r0);
        const V3 r = i % 2 ? V3{q.y, q.x, q.z} : V3{q.y, q.z, q.x};
        join(h, std::hypot(std::hypot(std::max(std::fabs(r.x) - .0140f, 0.f), r.y) - .0155f, r.z) - .0062f, Steel,
             t < .4f ? Mid : Base);
    }
    return h;
}

void move(Pose &p, const Clip &clip, float u) {
    using creature::Keys;
    const std::string_view act = clip.name;
    const float turn = kTau * u, key = u * float(std::max(1u, clip.count - 1));
    // height, stretch upward, lean, jaw; volume is kept
    float y = 0, tall = 1, lean = 0, jaw = 8, forward = 0, limp = 0, swing = 0;
    if (act == "walk" || act == "run") {
        const bool running = act == "run";
        const float hops = running ? 2 : 1, phase = u * hops - std::floor(u * hops);
        // squat, spring, fly, land
        static const Keys<3> k{{{0, {0, .86f, 0}},
                                {.16f, {0, .74f, -6}},
                                {.32f, {.08f, 1.22f, 10}},
                                {.55f, {.30f, 1.08f, 4}},
                                {.76f, {.10f, 1.14f, -6}},
                                {.86f, {0, .72f, -4}},
                                {1, {0, .86f, 0}}}};
        const auto v = k(phase);
        y = v[0] * (running ? 1.15f : .42f), tall = mix(1.f, v[1], running ? 1.f : .7f),
        lean = v[2] * (running ? 1.5f : .8f), jaw = 10 + 24 * smooth(.3f, .5f, phase) * smooth(.95f, .7f, phase),
        swing = std::sin(kTau * phase);
    } else if (act == "attack") {
        static const Keys<5> k{{{0, {0, .86f, 0, 10, 0}},
                                {1.4f, {0, .68f, -14, 20, -.08f}},
                                {2.4f, {.14f, 1.30f, 22, 48, .14f}},
                                {3, {.08f, 1.12f, 34, 14, .26f}},
                                {4, {0, .74f, 12, 8, .14f}},
                                {5, {0, .86f, 0, 10, 0}}}};
        const auto v = k(key);
        y = v[0], tall = v[1], lean = v[2], jaw = v[3], forward = v[4], swing = (v[1] - 1) * 2;
    } else if (act == "pain") {
        const float hit = std::sin(kPi * std::pow(clamp01(u), .5f));
        tall = 1 - .22f * hit, lean = -22 * hit, jaw = 8 + 36 * hit, swing = std::sin(turn * 2) * hit;
    } else if (act == "death") { // it loses its shape and runs out, leaving the bones on top
        static const Keys<3> k{{{0, {.86f, 0, 10}},
                                {.18f, {1.18f, 0, 44}},
                                {.45f, {.74f, .5f, 30}},
                                {.75f, {.50f, .95f, 14}},
                                {1, {.46f, 1, 12}}}};
        const auto v = k(u);
        tall = v[0], limp = v[1], jaw = v[2], swing = std::sin(turn * 2) * (1 - limp) * .8f;
    } else { // slow breathing, and a bubble now and then
        tall = .90f + .045f * std::sin(turn), swing = .35f * std::sin(turn + 1), lean = 2.5f * std::sin(turn + 2),
        jaw = 10 + 7 * std::sin(turn - .6f);
    }
    const float wide = 1 / std::sqrt(std::max(tall, .2f));
    p.shift[Base] = {0, y * .55f, forward * .4f},
    p.scale[Base] = {mix(1.f, wide, .8f) * (1 - .25f * smooth(0, .25f, y)), tall,
                     mix(1.f, wide, .8f) * (1 - .25f * smooth(0, .25f, y))};
    p.shift[Mid] = V3{0, y + .26f * (tall - 1), forward * .7f}, p.turn[Mid] = euler(lean * .5f),
    p.scale[Mid] = {wide, tall, wide};
    p.shift[Top] = V3{0, .26f * (tall - 1), .1f * forward}, p.turn[Top] = euler(lean * .6f),
    p.scale[Top] = {mix(1.f, wide, .8f), mix(1.f, tall, .7f), mix(1.f, wide, .8f)};
    const auto ride = [&](int bone, V3 at) { p.shift[std::size_t(bone)] = at; }; // parts float on the swelling mass
    ride(Skull, {0, .10f * (tall - 1) + .02f * limp, .24f * (wide - 1)}),
        p.turn[Skull] = euler(-lean * .5f - 10 * swing - 58 * limp, 6 * swing), p.turn[Jaw] = euler(jaw);
    ride(Arm, V3{.25f, 0, .12f} * (wide - 1) + V3{0, .14f * (tall - 1), 0}),
        p.turn[Arm] = euler(-12 * swing, 0, 10 * swing - 46 * limp),
        p.turn[Arm1] = euler(10 * swing + 14 * limp, 0, -8 * swing - 10 * limp),
        p.turn[Hand] = euler(-16 * swing + 30 * limp);
    ride(Lobe, V3{-.28f, 0, -.10f} * (wide - 1) + V3{0, .10f * (tall - 1) + .02f * swing, 0}),
        ride(Lobe1, V3{0, .10f * (tall - 1) - .02f * swing, 0}),
        ride(Lobe2, V3{.12f, 0, -.30f} * (wide - 1) + V3{0, .08f * (tall - 1) - .02f * swing, 0}),
        ride(Rib, V3{-.30f, 0, .20f} * (wide - 1) + V3{0, .06f * (tall - 1), 0});
    for (const int b : {Lobe, Lobe1, Lobe2})
        p.scale[std::size_t(b)] =
            V3{mix(1.f, wide, .6f), mix(1.f, tall, .6f), mix(1.f, wide, .6f)} * (1 + .05f * swing);
}
} // namespace tar

// ---- Rotfish ------------------------------------------------------------------------------------------------------
namespace angler {
enum Bones { Root, Body, Head, Jaw, Spine, Spine1, Spine2, Tail, Fin, FinR, Lure, Lure1, Lure2, Back };
constexpr V3 kLure[]{{0, .620f, .600f}, {0, .770f, .760f}, {0, .770f, .930f}, {0, .690f, .985f}};

Skeleton skeleton() {
    Skeleton s;
    s.add("root", -1, {}), s.add("body", Root, {0, .400f, .200f}), s.add("head", Body, {0, .420f, .420f}),
        s.add("jaw", Head, {0, .330f, .440f});
    s.add("spine", Body, {0, .420f, -.100f}), s.add("spine_1", Spine, {0, .425f, -.420f}),
        s.add("spine_2", Spine1, {0, .425f, -.740f}), s.add("tail", Spine2, {0, .425f, -1.040f});
    s.add("fin_L", Body, {.180f, .310f, .180f}), s.add("fin_R", Body, {-.180f, .310f, .180f});
    s.add("lure", Head, kLure[0]), s.add("lure_1", Lure, kLure[1]), s.add("lure_2", Lure1, kLure[2]),
        s.add("back", Body, {0, .600f, .050f});
    return s;
}

int spineAt(float z) { return z > -.05f ? Body : z > -.38f ? Spine : z > -.70f ? Spine1 : Spine2; }

// A ragged fin: rays that fan out from `root`, with skin between them. `u` runs along the root, `v` away from it.
float fin(float side, float u, float v, float lengthAt, float half, float rays) {
    const float edge = std::max(std::fabs(u) - half,
                                v - lengthAt * (.72f + .28f * std::pow(std::fabs(std::cos(u * rays * kPi)), .5f)) +
                                    .03f * noise(V3{u * 70, 0, v * 9}));
    const float thick = .0035f + .0040f * smooth(.35f, .1f, std::fabs(wrap(u, 1 / rays)) * rays) *
                                     (1 - .6f * clamp01(v / std::max(lengthAt, .01f)));
    return both(std::fabs(side) - thick, edge, .003f) * .85f;
}

Hit body(V3 p) {
    const Half f(p);
    const V3 q = f.q;
    const int side = f.side;
    Hit h;
    // ---- A bag of a body behind a head that is mostly mouth ----
    join(h, ellipsoid(q, {0, .420f, .150f}, {.200f, .245f, .360f}), Skin, Body);
    join(h, ellipsoid(q, {0, .440f, .440f}, {.195f, .205f, .260f}, euler(8)), Skin, Head, .10f);
    join(h, cone(q, {0, .420f, -.050f}, {0, .425f, -1.060f}, .165f, .030f), Skin, spineAt(p.z), .10f);
    for (int i = 0; i < 2; ++i)
        join(h, ellipsoid(q, {.060f, .580f, .560f - .16f * float(i)}, {.055f, .040f, .090f}, euler(14, 14)), Skin, Head,
             .03f);
    join(h, capsule(q, {.030f, .575f, .660f}, {.150f, .560f, .470f}, .030f), Skin, Head, .03f); // brow
    join(h, capsule(q, {.045f, .465f, .710f}, {.180f, .400f, .440f}, .026f), Skin, Head, .03f); // upper lip
    h.d = carve(h.d, ellipsoid(q, {.140f, .520f, .585f}, {.050f, .042f, .055f}, euler(0, 40)), .012f);
    const float maw = std::max(ellipsoid(q, {0, .380f, .700f}, {.165f, .115f, .320f}, euler(-6)), .36f - q.z);
    h.d = std::max(h.d, -maw);
    if (h.d > -.004f && maw < .004f)
        h.mat = Flesh;
    for (int i = 0; i < 4; ++i) { // gill slits
        const float z = .200f - .050f * float(i);
        h.d = carve(h.d,
                    ellipsoid(q, {.200f - .006f * float(i), .400f, z}, {.040f, .085f - .010f * float(i), .0085f},
                              euler(0, -24, 0)),
                    .006f);
    }
    // ---- The rot has opened its flank: ribs and meat ----
    const float rot = fbm(p * V3{5, 5, 4} + V3{2, 7, 1}, 3) +
                      .10f * (p.x > 0 ? 1.f : -.6f) * smooth(.15f, -.10f, p.z) * smooth(-.60f, -.30f, p.z);
    if (q.z < .22f && h.mat == Skin) {
        const float gone = smooth(.560f, .580f, rot);
        h.d += .013f * gone;
        if (gone > .5f) {
            h.mat = Flesh;
            const float bone = std::fabs(wrap(p.z + .30f * std::fabs(p.y - .43f), .058f)) - .009f;
            if (bone < 0 && q.y > .30f && q.y < .56f && p.z > -.66f)
                h.mat = Tooth, h.d -= .011f * std::sqrt(clamp01(-bone / .009f));
        }
    }
    // ---- Fins ----
    if (q.y > .52f) { // dorsal
        const float u = p.z + .16f;
        join(h,
             fin(p.x + .008f * std::sin(p.z * 21), u, p.y - (.640f - .10f * sq(u * 1.6f)),
                 .170f * (1 - sq(u / .40f)) + .03f, .37f, 15),
             Flesh, p.z > -.05f ? int(Back) : spineAt(p.z), .012f);
    }
    if (p.z < -.96f) { // tail
        const float u = p.y - .425f, v = -1.02f - p.z;
        join(h,
             fin(p.x + .010f * std::sin(p.y * 24), u * (1 - .45f * clamp01(v / .45f)), v,
                 .38f + .28f * std::fabs(u) * 1.4f, .105f + .20f * clamp01(v / .3f), 17),
             Flesh, Tail, .014f);
    }
    if (q.x > .10f && q.z < .32f && q.z > -.32f) { // pectoral
        const V3 k = Placed{{.170f, .310f, .170f}, euler(0, 0, -32)}(q);
        const float u = k.z + .35f * k.x, v = k.x;
        join(h, fin(k.y + .05f * sq(v * 3), u, v, .270f, .085f + .20f * v, 24), Flesh, Fin + side, .014f);
    }
    if (q.y < .30f && p.z < -.20f && p.z > -.80f)
        join(h, fin(p.x, p.z + .52f, .345f - p.y + .06f * (p.z + .52f), .150f, .13f, 22), Flesh, spineAt(p.z), .012f);
    if (fine) {
        const float scale = cells(p * V3{44, 44, 38}).border();
        if (h.mat == Skin)
            h.d -= .0030f * smooth(.04f, .3f, scale) * smooth(.45f, .10f, q.z) + .0035f * fbm(p * 13.f);
        const float wart = cells(p * 15.f).nearest;
        if (h.mat == Skin && q.z > .15f)
            h.d -= .009f * smooth(.26f, .05f, wart);
    }
    return h;
}

Hit parts(V3 p) { // teeth, eyes, jaw and lure
    const V3 q{std::fabs(p.x), p.y, p.z};
    const int side = p.x < 0;
    Hit h;
    // ---- Lower jaw: an iron underbite ----
    float jaw = cone(q, {.170f, .300f, .420f}, {.062f, .235f, .800f}, .044f, .036f);
    jaw = blend(jaw, cone(q, {.062f, .235f, .800f}, {0, .240f, .840f}, .036f, .034f), .02f);
    jaw = blend(jaw, std::max(ellipsoid(q, {0, .270f, .580f}, {.165f, .070f, .270f}), q.y - .262f), .03f);
    if (fine)
        jaw -= .006f * fbm(p * 14.f) + .008f * smooth(.26f, .05f, cells(p * 15.f).nearest);
    join(h, jaw, Skin, Jaw);
    join(h, std::max(ellipsoid(q, {0, .262f, .560f}, {.120f, .030f, .200f}), .25f - q.y), Slime, Jaw, .006f);
    for (int i = 0; i < 9; ++i) {
        const float t = float(i) / 8, a = .06f + 1.30f * t;
        const V3 low{.170f * std::sin(a) * (.62f + .38f * t), .262f + .034f * t,
                     .835f - .36f * t - .03f * (1 - std::cos(a))};
        const float size = (.135f - .070f * t) * (i % 2 ? .62f : 1.f);
        join(h,
             spike(q, low, low + V3{.012f, size * .5f, .020f}, low + V3{-.006f, size, -.006f}, .0125f - .004f * t,
                   .0010f, 7),
             Tooth, Jaw);
        const V3 up{.165f * std::sin(a) * (.58f + .42f * t), .468f - .040f * t,
                    .775f - .33f * t - .03f * (1 - std::cos(a))};
        const float down = (.120f - .060f * t) * (i % 2 ? 1.f : .58f);
        join(h,
             spike(q, up, up + V3{.008f, -down * .5f, .018f}, up + V3{-.004f, -down, -.004f}, .0115f - .004f * t,
                   .0010f, 7),
             Tooth, Head);
    }
    // ---- Milky eyes ----
    join(h, ball(q, {.132f, .520f, .562f}, .0320f), Eye, Head);
    // ---- The lure ----
    for (int i = 0; i < 3; ++i)
        join(h, cone(q, kLure[i], kLure[i + 1], .0140f - .0030f * float(i), .0110f - .0030f * float(i)), Skin, Lure + i,
             .006f);
    join(h,
         blend(ellipsoid(q, kLure[3] + V3{0, -.018f, .006f}, {.032f, .040f, .034f}),
               ellipsoid(q, kLure[3] + V3{0, -.050f, .006f}, {.018f, .026f, .018f}), .01f),
         Light, Lure2);
    for (int i = 0; i < 3; ++i) {
        const float a = float(i) * .9f;
        const V3 at = kLure[3] + V3{.020f * std::sin(a), -.060f, .006f + .016f * std::cos(a)};
        join(h, spike(q, at, at + V3{.012f, -.03f, 0}, at + V3{.004f, -.075f, .012f}, .0042f), Skin, Lure2);
    }
    // ---- A harpoon that did not kill it ----
    if (!side || q.x < .05f) {
        const V3 a{.060f, .560f, -.200f}, b{.330f, .800f, -.330f};
        join(h, cylinder(p, a, b, .0105f, .002f), Steel, Spine);
        join(h,
             std::max(std::fabs(length(p - b) - .020f) - .005f,
                      std::fabs(dot(p - b, normalize(V3{.3f, .2f, .9f}))) - .005f),
             Steel, Spine);
    }
    return h;
}

void move(Pose &p, const Clip &clip, float u) {
    using creature::Keys;
    const std::string_view act = clip.name;
    const float turn = kTau * u, key = u * float(clip.count - 1);
    float power = 1, beats = 2, jaw = 6, roll = 0, limp = 0, forward = 0, up = 0, pitch = 0, bend = 0;
    if (act == "attack") { // two bites
        static const Keys<4> k{{{0, {0, 0, 6, 0}},
                                {3.2f, {-.14f, -8, 14, 0}},
                                {4.5f, {.10f, -4, 46, 0}},
                                {5, {.18f, 4, 2, 0}},
                                {6.6f, {.06f, 4, 6, 10}},
                                {9.6f, {-.12f, -6, 16, -6}},
                                {11.4f, {.10f, -4, 46, 0}},
                                {12, {.18f, 4, 2, 0}},
                                {14, {.06f, 2, 8, 0}},
                                {17, {0, 0, 6, 0}}}};
        const auto v = k(key);
        forward = v[0], pitch = v[1], jaw = v[2], bend = v[3], beats = 3, power = 1.2f;
    } else if (act == "pain") {
        const float hit = std::sin(kPi * std::pow(clamp01(u), .5f));
        bend = 34 * hit, roll = 26 * hit, jaw = 6 + 34 * hit, pitch = -10 * hit, beats = 2, power = 1 + hit;
    } else if (act == "death") { // it thrashes, turns belly up and hangs in the water
        limp = smooth(.25f, .75f, u), power = 1.5f * (1 - smooth(.1f, .6f, u)), beats = 3,
        roll = 172 * smooth(.20f, .80f, u), jaw = mix(6, 30, smooth(.05f, .3f, u)), pitch = -14 * limp,
        up = .04f * limp, bend = 26 * std::sin(kPi * smooth(0, .4f, u));
    }
    const float a = turn * beats;
    p.shift[Body] = {.012f * power * std::sin(a), up + .010f * std::sin(turn), forward},
    p.turn[Body] = euler(pitch, 4 * power * std::sin(a + .5f) + bend * .3f, roll);
    p.turn[Head] = euler(-pitch * .4f, -5 * power * std::sin(a + .9f) + bend * .4f), p.turn[Jaw] = euler(jaw);
    const int spine[]{Spine, Spine1, Spine2, Tail};
    for (int i = 0; i < 4; ++i)
        p.turn[std::size_t(spine[i])] =
            euler(-3 * limp, (6 + 4.5f * float(i)) * power * std::sin(a - .55f - .85f * float(i)) - bend * .45f, 0);
    for (int side = 0; side < 2; ++side)
        p.turn[std::size_t(Fin + side)] =
            euler(10 * std::sin(a + 1), (side ? -1.f : 1.f) * (12 * std::sin(a * .5f + float(side)) - 6),
                  (side ? -1.f : 1.f) * (16 * std::sin(a - .6f) * (1 - limp) - 30 * limp));
    p.turn[Back] = euler(4 * std::sin(a), 0, 4 * std::sin(a - .4f));
    for (int i = 0; i < 3; ++i)
        p.turn[std::size_t(Lure + i)] =
            euler(6 * std::sin(turn * 2 - .8f * float(i)) + 26 * limp, 7 * std::sin(turn - .7f * float(i)));
}
} // namespace angler

} // namespace

Character wizard() {
    Character c;
    c.file = "wizard.mdl";
    c.rig = scrag::skeleton();
    c.layers = {{.name = "body",
                 .field = scrag::body,
                 .box = {{-.93f, .04f, -.56f}, {.93f, 1.27f, .24f}},
                 .cell = .0042f,
                 .triangles = 9500,
                 .share = 1,
                 .soft = .045f},
                {.name = "gear",
                 .field = scrag::gear_,
                 .box = {{-.12f, .90f, -.17f}, {.12f, 1.18f, .20f}},
                 .cell = .0024f,
                 .triangles = 2600,
                 .share = 1.1f,
                 .soft = 0},
                {.name = "head",
                 .field = scrag::head,
                 .box = {{-.13f, 1.03f, -.01f}, {.13f, 1.30f, .39f}},
                 .cell = .0024f,
                 .triangles = 5000,
                 .share = 1.6f,
                 .soft = .004f}};
    const Scheme scheme{.trim = hex(0x25292c),
                        .light = hex(0x9dff3c),
                        .skin = hex(0x70857c),
                        .mottle = hex(0x232f3a),
                        .flesh = hex(0x5e3a48),
                        .horn = hex(0x9a927a),
                        .steel = hex(0x7a8084),
                        .wear = 1,
                        .dirt = .7f,
                        .wet = .9f,
                        .vein = .8f};
    c.paint = [scheme](const Spot &s) {
        Paint m = paint(s, scheme);
        if (s.mat == Skin) { // dark above, pale below, with rows of cold spots along the sides
            m.color =
                mix(m.color * 1.25f, m.color * V3{.34f, .42f, .48f}, .85f * smooth(-.25f, .5f, -s.n.z + .6f * s.n.y));
            const Cells k = cells(s.p * 24.f);
            const float spot =
                smooth(.24f, .14f, k.nearest) * (k.id > .55f) * smooth(.45f, .60f, fbm(s.p * 5.f + V3{2, 2, 2}));
            m.color = mix(m.color, hex(0x58f0c8), spot), m.glow = .40f * spot;
        }
        if (s.mat == Flesh) { // skin of the wings, thin enough to show its veins
            const float vein = smooth(.78f, .94f, ridge(s.p * V3{15, 3, 15}, 2));
            m = {mix(hex(0x2c3a40), hex(0x7a4a56), smooth(.05f, -.42f, s.p.z + .25f * std::fabs(s.p.x))) *
                     (.7f + .5f * fbm(s.p * 14.f)),
                 .30f + .2f * fbm(s.p * 30.f, 2)};
            m.color = mix(m.color, hex(0x7a1c24), .7f * vein);
        }
        if (s.mat == Light) {
            const float n = noise(s.p * 40.f);
            m.color = mix(hex(0x3ec018), hex(0xd8ff78), n), m.glow = .45f + .45f * n;
        }
        if (s.mat == Eye)
            m = {hex(0xe8f8a0), .06f, 0, .45f};
        return m;
    };
    c.relief = relief;
    c.animate = scrag::move;
    c.clips = {{"stand", 0, 15, true},
               {"run", 15, 14, true},
               {"attack", 29, 13, false},
               {"pain", 42, 4, false},
               {"death", 46, 8, false}};
    c.frames = 54;
    return c;
}

Character tarbaby() {
    Character c;
    c.file = "tarbaby.mdl";
    c.rig = tar::skeleton();
    c.layers = {{.name = "tar",
                 .field = tar::mass,
                 .box = {{-.66f, 0, -.66f}, {.66f, 1.04f, .66f}},
                 .cell = .0060f,
                 .triangles = 7000,
                 .share = 1,
                 .soft = .10f},
                {.name = "remains",
                 .field = tar::remains,
                 .box = {{-.52f, 0, -.42f}, {.70f, 1.06f, .58f}},
                 .cell = .0036f,
                 .triangles = 7000,
                 .share = 1.35f,
                 .soft = 0}};
    const Scheme scheme{.light = hex(0xffa01c),
                        .skin = hex(0x8a7a60),
                        .flesh = hex(0x3a1410),
                        .horn = hex(0x9a8a68),
                        .steel = hex(0x5c6054),
                        .wear = .8f,
                        .dirt = 1.4f,
                        .wet = 1,
                        .vein = .2f};
    c.paint = [scheme](const Spot &s) {
        Paint m = paint(s, scheme);
        if (s.mat == Slime) { // black, with a film of oil
            const float film = fbm(s.p * 6.f, 3) * 3 + s.n.y * .8f;
            const V3 sheen{.5f + .5f * std::sin(film * 6.f), .5f + .5f * std::sin(film * 6.f + 2.1f),
                           .5f + .5f * std::sin(film * 6.f + 4.2f)};
            m = {V3{.0055f, .0050f, .0060f} + sheen * .0070f, .07f + .10f * smooth(.55f, .75f, fbm(s.p * 9.f, 2)), 0};
        } else if (s.mat != Light) { // whatever it holds is smeared with tar
            const float smear =
                smooth(.36f, .52f, fbm(s.p * 9.f, 3) + .30f * (1 - s.ao) + .16f * smooth(.6f, .1f, s.p.y));
            m.color = mix(m.color, V3{.008f, .007f, .007f}, .92f * smear), m.rough = mix(m.rough, .10f, smear),
            m.metal *= 1 - smear;
        }
        if (s.mat == Light)
            m.glow = .75f;
        return m;
    };
    c.relief = [](V3 p, V3 n, int mat) { return mat == Slime ? .0010f * fbm(p * 18.f, 2) : relief(p, n, mat); };
    c.animate = tar::move;
    c.clips = {{"stand", 71, 12, true},  {"walk", 0, 12, true},  {"run", 25, 12, true},
               {"attack", 50, 6, false}, {"pain", 56, 4, false}, {"death", 61, 10, false}};
    c.frames = 83;
    return c;
}

Character fish() {
    Character c;
    c.file = "fish.mdl";
    c.rig = angler::skeleton();
    c.layers = {{.name = "body",
                 .field = angler::body,
                 .box = {{-.44f, .14f, -1.50f}, {.44f, .86f, .78f}},
                 .cell = .0050f,
                 .triangles = 7600,
                 .share = 1,
                 .soft = .07f},
                {.name = "parts",
                 .field = angler::parts,
                 .box = {{-.24f, .16f, -.36f}, {.36f, .84f, 1.05f}},
                 .cell = .0035f,
                 .triangles = 4200,
                 .share = 1.2f,
                 .soft = .004f}};
    const Scheme scheme{.light = hex(0x4cf0ff),
                        .skin = hex(0x4c5a52),
                        .mottle = hex(0x1e2a30),
                        .flesh = hex(0x6a3430),
                        .steel = hex(0x6a5c50),
                        .wear = 1,
                        .dirt = 1.2f,
                        .wet = 1,
                        .vein = .3f};
    c.paint = [scheme](const Spot &s) {
        Paint m = paint(s, scheme);
        if (s.mat == Skin)
            m.color = mix(m.color, m.color * V3{.30f, .38f, .42f}, .8f * smooth(-.2f, .7f, s.n.y)), m.rough *= .8f;
        if (s.mat == Eye) { // blind, with a clouded pupil
            const V3 q{std::fabs(s.p.x), s.p.y, s.p.z}, look = normalize(V3{.72f, .10f, .70f});
            const float r = length(cross(q - V3{.132f, .520f, .562f}, look));
            m = {
                mix(hex(0x05080a), mix(hex(0x3c6a66), hex(0x18201e), smooth(.012f, .024f, r)), smooth(.007f, .009f, r)),
                .05f, 0, .22f * band(r - .012f, .002f, .004f)};
        }
        if (s.mat == Light) {
            const float n = noise(s.p * 60.f);
            m.color = mix(hex(0x18b0d8), hex(0xc8ffff), n), m.glow = .7f + .3f * n;
        }
        return m;
    };
    c.relief = relief;
    c.animate = angler::move;
    c.clips = {{"swim", 39, 18, true}, {"attack", 0, 18, false}, {"pain", 57, 9, false}, {"death", 18, 21, false}};
    c.frames = 66;
    return c;
}
