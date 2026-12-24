// The three animals from the incubators, loose in the corridors and asleep in their capsules.

#include "cast.h"
#include "creature.h"
#include "flesh.h"

namespace {
using namespace gear;
using human::Half;

Skeleton &pair(Skeleton &s, const char *name, int parent, V3 at, bool sided) {
    s.add(std::string(name) + "_L", parent, at), s.add(std::string(name) + "_R", parent + sided, mirror(at));
    return s;
}
// A cannula: a steel collar screwed into the skin at `at`, looking along `out`.
void port(Hit &h, V3 p, V3 at, V3 out, float r, int bone, bool lamp = false) {
    const V3 n = normalize(out);
    if (length(p - at) > .12f)
        return;
    join(h, cylinder(p, at - n * .02f, at + n * .012f, r, .003f), Steel, bone);
    join(h,
         std::max(cylinder(p, at, at + n * .024f, r * .62f, .002f),
                  -cylinder(p, at + n * .010f, at + n * .04f, r * .40f)),
         lamp ? Trim : Steel, bone);
    if (lamp)
        join(h, ellipsoid(p, at + n * .018f, {r * .42f, r * .42f, r * .42f}), Light, bone);
}

// ---- A-07: a tall thing under the skull of a deer -----------------------------------------------------------------
namespace stag {
enum Bones {
    Root,
    Body,
    Hips,
    Chest,
    Neck,
    Head,
    JawL,
    JawR,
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
    Tail3,
    Tube,
    Tube1
};
constexpr V3 kShoulder{.178f, 1.395f, .085f}, kElbow{.310f, 1.135f, -.030f}, kWrist{.372f, .885f, .135f},
    kKnuckle{.380f, .805f, .170f}, kHip{.092f, .905f, -.095f}, kKnee{.138f, .610f, .110f}, kHock{.142f, .335f, -.165f},
    kToe{.152f, .045f, -.045f};
constexpr V3 kTail[]{
    {0, .915f, -.170f}, {0, .800f, -.370f}, {0, .665f, -.530f}, {0, .570f, -.690f}, {0, .545f, -.850f}};
constexpr V3 kTube[]{{-.045f, 1.395f, -.085f}, {-.080f, 1.300f, -.210f}, {-.085f, 1.130f, -.250f}};
const V3 kFingers = normalize(kKnuckle - kWrist), kPalm{-.75f, -.10f, .15f};

Skeleton skeleton() {
    Skeleton s;
    s.add("root", -1, {}), s.add("body", Root, {0, 1.020f, -.030f}), s.add("hips", Body, {0, .950f, -.080f}),
        s.add("chest", Body, {0, 1.170f, .020f}), s.add("neck", Chest, {0, 1.425f, .110f}),
        s.add("head", Neck, {0, 1.545f, .200f});
    s.add("jaw_L", Head, {.030f, 1.520f, .235f}), s.add("jaw_R", Head, {-.030f, 1.520f, .235f});
    pair(s, "arm", Chest, kShoulder, false), pair(s, "fore", Arm, kElbow, true), pair(s, "hand", Fore, kWrist, true),
        pair(s, "thigh", Hips, kHip, false), pair(s, "shank", Thigh, kKnee, true), pair(s, "hock", Shank, kHock, true),
        pair(s, "toe", Hock, kToe, true);
    for (int i = 0; i < 4; ++i)
        s.add("tail_" + std::to_string(i), i ? Tail + i - 1 : int(Hips), kTail[i]);
    s.add("tube", Chest, kTube[0]), s.add("tube_1", Tube, kTube[1]);
    return s;
}

Hit body(V3 p) {
    const Half f(p);
    const V3 q = f.q;
    const int side = f.side;
    Hit h;
    join(h, ellipsoid(q, {0, 1.265f, .055f}, {.126f, .175f, .112f}, euler(14)), Skin, Chest);
    join(h, ellipsoid(q, {0, 1.375f, .060f}, {.140f, .070f, .085f}, euler(14)), Skin, Chest, .05f);
    join(h, cone(q, {0, 1.110f, .010f}, {0, .955f, -.060f}, .070f, .078f), Skin, Body, .05f);
    join(h, ellipsoid(q, {0, .920f, -.095f}, {.102f, .082f, .088f}), Skin, Hips, .04f);
    join(h, ellipsoid(q, {.068f, 1.345f, .135f}, {.066f, .055f, .034f}, euler(-6, 20, 14)), Skin, Chest, .02f);
    join(h, belly(q, {.030f, 1.400f, -.060f}, {.030f, .985f, -.120f}, .018f, .030f), Skin, Chest, .02f);
    join(h, cone(q, {0, 1.400f, .080f}, {0, 1.560f, .205f}, .054f, .043f), Skin, Neck, .04f);
    for (int i = 0; i < 3; ++i)
        join(h,
             belly(q, {.030f + .012f * float(i), 1.400f, .110f - .050f * float(i)},
                   {.022f + .008f * float(i), 1.555f, .215f - .024f * float(i)}, .010f, .017f),
             Skin, Neck, .010f);
    if (q.x > .08f && q.y > .70f) {
        join(h, ellipsoid(q, {.186f, 1.374f, .078f}, {.047f, .066f, .054f}, euler(0, 0, 30)), Skin, Arm + side, .040f);
        join(h, belly(q, {.040f, 1.468f, .095f}, {.200f, 1.398f, .070f}, .014f, .029f, .55f), Skin, Chest, .030f);
        join(h, belly(q, {.070f, 1.350f, .135f}, {.212f, 1.352f, .098f}, .016f, .030f, .45f), Skin, Chest, .026f);
        join(h, belly(q, {.085f, 1.330f, -.035f}, {.205f, 1.372f, .040f}, .016f, .034f, .45f), Skin, Chest, .026f);
        join(h, cone(q, kShoulder, kElbow, .038f, .027f), Skin, Arm + side, .02f);
        join(h, belly(q, {.215f, 1.375f, .100f}, {.318f, 1.150f, -.005f}, .014f, .032f, .5f), Skin, Arm + side, .012f);
        join(h, belly(q, {.215f, 1.365f, .050f}, {.308f, 1.135f, -.050f}, .014f, .032f, .45f), Skin, Arm + side, .012f);
        join(h, ball(q, kElbow, .030f), Skin, Fore + side, .010f);
        join(h, cone(q, kElbow, kWrist, .028f, .0195f), Skin, Fore + side, .012f);
        join(h, belly(q, {.324f, 1.145f, -.005f}, {.374f, .930f, .120f}, .010f, .025f, .3f), Skin, Fore + side, .010f);
        join(h, belly(q, {.304f, 1.120f, -.035f}, {.364f, .930f, .095f}, .010f, .023f, .3f), Skin, Fore + side, .010f);
        join(h, spike(q, kElbow, kElbow + V3{.012f, .020f, -.060f}, kElbow + V3{.016f, .070f, -.105f}, .0165f), Horn,
             Fore + side, .004f);
    }
    if (q.y < 1.02f && q.x > .01f && q.z > -.30f) {
        join(h, cone(q, kHip, kKnee, .066f, .040f), Skin, Thigh + side, .035f);
        join(h, belly(q, {.105f, .925f, -.045f}, {.142f, .625f, .128f}, .024f, .047f, .42f), Skin, Thigh + side, .020f);
        join(h, belly(q, {.092f, .890f, -.140f}, {.136f, .595f, .065f}, .022f, .044f, .42f), Skin, Thigh + side, .020f);
        join(h, ellipsoid(q, kKnee + V3{0, .004f, .018f}, {.028f, .036f, .026f}), Skin, Shank + side, .014f);
        join(h, cone(q, kKnee, kHock, .037f, .0215f), Skin, Shank + side, .014f);
        join(h, belly(q, {.140f, .590f, .055f}, {.142f, .400f, -.125f}, .012f, .034f, .32f), Skin, Shank + side, .010f);
        join(h, capsule(q, {.142f, .450f, -.135f}, {.142f, .345f, -.196f}, .0070f), Skin, Shank + side, .008f);
        join(h, cone(q, kHock + V3{0, .003f, -.008f}, kToe + V3{0, .014f, -.008f}, .0235f, .0200f), Skin, Hock + side,
             .010f);
    }
    if (q.z < -.12f && q.y > .45f)
        for (int i = 0; i < 4; ++i)
            join(h, cone(q, kTail[i], kTail[i + 1], .034f - .008f * float(i), .026f - .0075f * float(i)), Skin,
                 Tail + i, .02f);
    // ---- What it is grown from can be seen through the belly ----
    if (q.z > .0f && q.y > .98f && q.y < 1.24f) {
        const float glass = ellipsoid(q, {0, 1.115f, .085f}, {.055f, .100f, .050f}) + .010f * snoise(p * 30.f);
        if (glass < .01f && h.d > -.03f)
            h.mat = Light, h.d -= .004f * smooth(.4f, .1f, cells(p * 34.f).nearest);
    }
    if (fine) {
        const float line = q.y + .30f * q.x - .12f * std::max(0.f, q.z);
        if (h.mat == Skin)
            h.d -= .0070f * smooth(-.2f, .8f, std::cos(line * kTau / .034f)) * smooth(1.13f, 1.18f, q.y) *
                   smooth(1.36f, 1.31f, q.y) * smooth(.03f, .06f, q.x) * smooth(.17f, .14f, q.x);
        h.d -= .0015f * sq(ridge(p * 24.f, 2)) + .0025f * fbm(p * 14.f);
    }
    return h;
}

Hit parts(V3 p) {
    const Half f(p);
    const V3 q = f.q;
    const int side = f.side;
    Hit h;
    // ---- A sail along the spine: bone rays with skin between them ----
    if (q.x < .05f && q.y > .85f && q.z < .10f) {
        V3 roots[8], tips[8];
        for (int i = 0; i < 8; ++i) {
            const float t = float(i) / 7;
            roots[i] = {0, mix(1.440f, .960f, t), mix(-.010f, -.150f, std::pow(t, .8f)) - .030f * std::sin(kPi * t)};
            tips[i] = roots[i] + V3{0, .085f - .050f * t, -.120f - .055f * std::sin(kPi * std::min(1.f, t * 1.3f))};
            const int bone = t < .55f ? Chest : t < .9f ? Body : Hips;
            const float d = spike(q, roots[i] + V3{0, 0, .03f}, mix(roots[i], tips[i], .5f) + V3{0, -.010f, 0}, tips[i],
                                  .0110f, .0010f, 6);
            join(h, d, Horn, bone);
            if (i) { // the sail
                const V2 a[]{{roots[i - 1].z, roots[i - 1].y},
                             {tips[i - 1].z * .86f + roots[i - 1].z * .14f, mix(roots[i - 1].y, tips[i - 1].y, .86f)},
                             {tips[i].z * .80f + roots[i].z * .20f, mix(roots[i].y, tips[i].y, .80f)},
                             {roots[i].z, roots[i].y}};
                const float web = std::max(polygon({q.z, q.y}, a) + .004f * noise(p * 60.f), q.x - .0032f);
                join(h, web, Flesh, bone);
            }
        }
    }
    // ---- Hands ----
    if (q.x > .28f && q.y > .50f && q.y < 1.0f) {
        const V3 g = Placed{kWrist, frameOf(kFingers, kPalm)}(q); // for the left hand X points away from the thumb
        const auto [skin, horn] = human::talons({-g.x, g.y, g.z}, 1.12f, .062f, .7f);
        join(h, skin, Skin, Hand + side), join(h, horn, Horn, Hand + side);
    }
    if (q.y < .12f && q.x > .05f) { // two hooves of claw and a dew claw
        float d = ellipsoid(q, kToe + V3{0, -.008f, .004f}, {.028f, .026f, .036f});
        for (int i = 0; i < 2; ++i) {
            const float k = i ? 1.f : -1.f;
            const V3 a = kToe + V3{.014f * k, -.012f, .020f}, b = kToe + V3{.026f * k, -.018f, .072f};
            d = blend(d, cone(q, a, b, .0195f, .0150f), .008f);
            join(h,
                 spike(q, b - V3{0, 0, .012f}, b + V3{.004f * k, .018f, .040f}, b + V3{.006f * k, -.024f, .082f},
                       .0145f),
                 Horn, Toe + side);
        }
        join(h,
             spike(q, kToe + V3{0, .008f, -.020f}, kToe + V3{0, .010f, -.055f}, kToe + V3{0, -.030f, -.075f}, .0095f),
             Horn, Toe + side);
        join(h, std::max(d, .001f - q.y), Skin, Toe + side);
    }
    // ---- Ports left by the surgeons, and two lines torn from the ceiling of the capsule ----
    for (int i = 0; i < 3; ++i)
        port(h, q, {.052f, 1.360f - .105f * float(i), -.082f - .018f * float(i)}, {.35f, .15f, -1}, .0145f,
             i < 2 ? Chest : Body, i == 1);
    port(h, p, {.118f, 1.300f, .128f}, {.8f, .1f, .7f}, .0150f, Chest, true);
    static const Curve line{
        {-.045f, 1.390f, -.080f}, {-.075f, 1.400f, -.180f}, {-.085f, 1.290f, -.245f}, {-.082f, 1.140f, -.250f}};
    if (p.x < .02f) {
        const auto n = line.near(p);
        join(h,
             std::max(n.d - .0125f * (1 + .12f * std::sin(n.t * line.total * 95 * kTau)),
                      (n.t - .96f + .03f * noise(p * 90.f)) * .3f),
             Polymer, n.t < .5f ? Tube : Tube1);
    }
    return h;
}

Hit head(V3 p) {
    const Half f(p);
    const V3 q = f.q;
    Hit h;
    // ---- A bare skull ----
    float d = ellipsoid(q, {0, 1.600f, .225f}, {.066f, .062f, .086f}, euler(12));
    const float m = clamp01((q.z - .27f) / .21f);
    const V3 s = Placed{{0, mix(1.577f, 1.508f, m), .375f}, euler(18)}(q);
    d = blend(d, box({s.x, s.y, s.z}, {mix(.046f, .024f, m), mix(.034f, .020f, m), .115f}, .015f), .028f);
    d = blend(d, capsule(q, {.018f, 1.632f, .285f}, {.066f, 1.618f, .245f}, .0135f), .012f);
    d = blend(d, capsule(q, {.034f, 1.545f, .360f}, {.068f, 1.575f, .245f}, .0095f), .010f);
    d = carve(d, ellipsoid(q, {.056f, 1.602f, .290f}, {.021f, .0175f, .026f}, euler(0, 38, -18)),
              .004f); // eye sockets, two on each side
    d = carve(d, ellipsoid(q, {.049f, 1.568f, .345f}, {.014f, .0095f, .018f}, euler(0, 24, -26)), .003f);
    d = carve(d, ellipsoid(q, {.0085f, 1.530f, .480f}, {.0080f, .0125f, .034f}, euler(26, 0, 10)), .003f);
    d = groove(d, q.x, .0012f, .003f),
    d = groove(d, polyline({q.x, q.z}, {{0, .285f}, {.022f, .270f}, {.045f, .230f}}) + (q.y < 1.6f), .0011f,
               .0025f); // sutures
    if (fine)
        d += .0022f * smooth(.60f, .85f, ridge(q * 34.f, 2)) - .0012f * fbm(q * 40.f);
    join(h, d, Horn, Head);
    join(h, ball(q, {.0475f, 1.601f, .278f}, .0125f), Light, Head),
        join(h, ball(q, {.0435f, 1.568f, .338f}, .0080f), Light, Head);
    join(h, ellipsoid(q, {0, 1.545f, .275f}, {.040f, .034f, .090f}, euler(16)), Flesh, Head);
    for (int i = 0; i < 8; ++i) {
        const float t = float(i) / 7, z = mix(.468f, .315f, t), y = mix(1.488f, 1.538f, t), x = mix(.018f, .040f, t),
                    size = i == 0 ? .026f : .016f;
        join(h, spike(q, {x, y + .006f, z}, {x + .003f, y - size * .4f, z + .004f}, {x + .001f, y - size, z}, .0055f),
             Tooth, Head);
    }
    // ---- The lower jaw is split: two arms that open like shears ----
    {
        float jaw = cone(q, {.058f, 1.545f, .235f}, {.022f, 1.462f, .462f}, .0165f, .0095f);
        jaw =
            blend(jaw, spike(q, {.024f, 1.466f, .452f}, {.018f, 1.452f, .492f}, {.006f, 1.482f, .512f}, .0110f), .006f);
        jaw = blend(jaw, ellipsoid(q, {.060f, 1.560f, .235f}, {.012f, .028f, .022f}), .010f);
        join(h, jaw, Horn, JawL + f.side);
        for (int i = 0; i < 6; ++i) {
            const float k = float(i) / 5;
            const V3 at = mix(V3{.050f, 1.526f, .290f}, V3{.022f, 1.470f, .448f}, k);
            join(h, spike(q, at, at + V3{-.004f, .012f, .002f}, at + V3{-.010f, .026f - .006f * k, .002f}, .0052f),
                 Tooth, JawL + f.side);
        }
    }
    // ---- Antlers, one of them broken ----
    const auto beam = [&](V3 a, V3 b, V3 c, float r) { return spike(p, a, b, c, r, .0030f, 9); };
    for (const float k : {1.f, -1.f}) {
        const auto o = [&](float x, float y, float z) { return V3{x * k, y, z}; };
        float antler = beam(o(.040f, 1.645f, .215f), o(.115f, 1.705f, .170f), o(.128f, 1.800f, .085f), .0165f);
        antler = blend(antler, beam(o(.076f, 1.685f, .185f), o(.122f, 1.720f, .235f), o(.128f, 1.788f, .262f), .0105f),
                       .008f);
        if (k > 0)
            antler = blend(
                antler, beam(o(.121f, 1.760f, .125f), o(.170f, 1.785f, .110f), o(.190f, 1.838f, .080f), .0095f), .008f);
        else
            antler = std::max(antler, dot(p - o(.120f, 1.762f, .120f), normalize(V3{-.2f, .8f, -.5f})) +
                                          .004f * noise(p * 220.f));
        if (fine)
            antler -= .0016f * ridge(p * V3{60, 24, 60}, 2);
        join(h, antler, Horn, Head, .006f);
    }
    return h;
}

void rest(Pose &p) { // hanging in the capsule with folded arms
    p.shift[Body] = {0, -1.10f, -.02f}, p.turn[Body] = euler(4, 0, 2), p.turn[Chest] = euler(16, -4),
    p.turn[Neck] = euler(20), p.turn[Head] = euler(14, 8, 4), p.turn[Hips] = euler(-8);
    p.turn[JawL] = euler(6, 6), p.turn[JawR] = euler(6, -6);
    for (int side = 0; side < 2; ++side) {
        const auto own = [&](V3 v) { return side ? mirror(v) : v; };
        const creature::Arm arm{Chest,         Arm + side, Fore + side, Hand + side, own({.25f, .05f, -1}),
                                own(kFingers), own(kPalm)};
        creature::reach(p, arm, own({-.020f, side ? 1.205f : 1.150f, .235f}), own({-.80f, .30f, -.10f}),
                        own({-.1f, -.2f, -1}), own({1, -.5f, .1f}));
        p.turn[std::size_t(Thigh + side)] = euler(side ? -44.f : -30.f, 0, side ? -4.f : 5.f),
                                   p.turn[std::size_t(Shank + side)] = euler(side ? 34.f : 20.f),
                                   p.turn[std::size_t(Hock + side)] = euler(side ? -8.f : -4.f),
                                   p.turn[std::size_t(Toe + side)] = euler(52);
    }
    for (int i = 0; i < 4; ++i)
        p.turn[std::size_t(Tail + i)] = euler(i ? 26.f : 40.f, 12);
}
} // namespace stag

// ---- A-08: a drowned toad with the wiring still in its head ---------------------------------------------------------
namespace toad {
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
    Gill,
    GillR,
    Tail,
    Tail1
};
constexpr V3 kShoulder{.150f, .665f, .085f}, kElbow{.285f, .485f, -.050f}, kWrist{.318f, .262f, .150f},
    kKnuckle{.322f, .190f, .200f}, kHip{.095f, .430f, -.150f}, kKnee{.215f, .455f, .110f}, kHock{.205f, .205f, -.165f},
    kToe{.222f, .035f, -.030f};
constexpr V3 kTail[]{{0, .420f, -.220f}, {0, .370f, -.330f}, {0, .310f, -.420f}}, kGill{.112f, .775f, .165f};
const V3 kFingers = normalize(kKnuckle - kWrist), kPalm{-.60f, -.45f, -.20f};

Skeleton skeleton() {
    Skeleton s;
    s.add("root", -1, {}), s.add("body", Root, {0, .490f, -.050f}), s.add("hips", Body, {0, .450f, -.120f}),
        s.add("chest", Body, {0, .570f, .030f}), s.add("neck", Chest, {0, .700f, .110f}),
        s.add("head", Neck, {0, .750f, .165f}), s.add("jaw", Head, {0, .735f, .185f});
    pair(s, "arm", Chest, kShoulder, false), pair(s, "fore", Arm, kElbow, true), pair(s, "hand", Fore, kWrist, true),
        pair(s, "thigh", Hips, kHip, false), pair(s, "shank", Thigh, kKnee, true), pair(s, "hock", Shank, kHock, true),
        pair(s, "toe", Hock, kToe, true), pair(s, "gill", Head, kGill, false);
    s.add("tail", Hips, kTail[0]), s.add("tail_1", Tail, kTail[1]);
    return s;
}

Hit body(V3 p) {
    const Half f(p);
    const V3 q = f.q;
    const int side = f.side;
    Hit h;
    join(h, ellipsoid(q, {0, .600f, .040f}, {.125f, .125f, .120f}, euler(22)), Skin, Chest);
    join(h, ellipsoid(q, {0, .485f, .020f}, {.128f, .108f, .122f}), Skin, Body, .06f);
    join(h, ellipsoid(q, {0, .430f, -.140f}, {.098f, .080f, .085f}), Skin, Hips, .05f);
    join(h, cone(q, {0, .660f, .080f}, {0, .755f, .170f}, .076f, .070f), Skin, Neck, .05f);
    if (q.x > .07f && q.y > .20f && q.z > -.14f) {
        join(h, ellipsoid(q, {.156f, .654f, .080f}, {.040f, .053f, .048f}, euler(0, 0, 30)), Skin, Arm + side, .036f);
        join(h, belly(q, {.045f, .715f, .110f}, {.176f, .672f, .075f}, .016f, .029f, .55f), Skin, Chest, .028f);
        join(h, belly(q, {.080f, .610f, .125f}, {.182f, .640f, .100f}, .016f, .028f, .45f), Skin, Chest, .024f);
        join(h, belly(q, {.080f, .600f, -.020f}, {.176f, .652f, .045f}, .016f, .032f, .45f), Skin, Chest, .024f);
        join(h, cone(q, kShoulder, kElbow, .033f, .024f), Skin, Arm + side, .016f);
        join(h, belly(q, {.185f, .650f, .090f}, {.290f, .500f, -.030f}, .012f, .028f, .5f), Skin, Arm + side, .010f);
        join(h, ball(q, kElbow, .026f), Skin, Fore + side, .008f);
        join(h, cone(q, kElbow, kWrist, .025f, .0175f), Skin, Fore + side, .010f);
        join(h, belly(q, {.300f, .490f, -.020f}, {.322f, .300f, .130f}, .009f, .024f, .32f), Skin, Fore + side, .009f);
    }
    if (q.x > .01f && q.y < .58f && q.z > -.30f) {
        join(h, cone(q, kHip, kKnee, .058f, .036f), Skin, Thigh + side, .03f);
        join(h, belly(q, {.110f, .455f, -.120f}, {.218f, .475f, .105f}, .024f, .044f, .42f), Skin, Thigh + side, .018f);
        join(h, belly(q, {.110f, .395f, -.130f}, {.208f, .430f, .080f}, .022f, .044f, .42f), Skin, Thigh + side, .018f);
        join(h, ellipsoid(q, kKnee + V3{0, .002f, .004f}, {.029f, .032f, .031f}), Skin, Shank + side, .020f);
        join(h, cone(q, kKnee, kHock, .033f, .0195f), Skin, Shank + side, .012f);
        join(h, belly(q, {.214f, .440f, .060f}, {.206f, .255f, -.120f}, .012f, .032f, .35f), Skin, Shank + side, .010f);
        join(h, cone(q, kHock + V3{0, .003f, -.007f}, kToe + V3{0, .012f, -.006f}, .0210f, .0180f), Skin, Hock + side,
             .008f);
    }
    if (q.z < -.16f) { // the stump of a tail with a fin
        for (int i = 0; i < 2; ++i)
            join(h, cone(q, kTail[i], kTail[i + 1], .040f - .016f * float(i), .024f - .016f * float(i)), Skin, Tail + i,
                 .02f);
        const V3 a = mix(kTail[0], kTail[2], clamp01((kTail[0].z - q.z) / (kTail[0].z - kTail[2].z)));
        join(h,
             std::max({q.x - .0045f, std::fabs(q.y - a.y) - .075f + .02f * std::fabs(std::sin(q.z * 90)),
                       kTail[2].z - .04f - q.z, q.z - kTail[0].z}) *
                 .85f,
             Flesh, q.z > kTail[1].z ? Tail : Tail1, .012f);
    }
    // ---- The belly is clear, and something in it glows ----
    if (q.z > .02f && q.y > .39f && q.y < .60f) {
        const float glass = ellipsoid(q, {0, .490f, .115f}, {.085f, .078f, .060f}) + .008f * snoise(p * 34.f);
        if (glass < 0 && h.d > -.03f) {
            const Cells egg = cells(p * 26.f);
            h.mat = Light, h.d -= .008f * smooth(.5f, .12f, egg.nearest);
        }
    }
    if (fine) {
        const float wart = cells(p * 26.f).nearest;
        if (h.mat == Skin)
            h.d -= .0060f * smooth(.30f, .06f, wart) * smooth(-.02f, .04f, q.y - .52f - .6f * q.z) +
                   .0016f * sq(ridge(p * 30.f, 2));
        const float line = q.y + .25f * q.x + .5f * q.z;
        if (h.mat == Skin && q.x < .16f)
            h.d -= .0050f * smooth(-.2f, .8f, std::cos(line * kTau / .030f)) * smooth(.54f, .57f, q.y) *
                   smooth(.68f, .65f, q.y) * smooth(.05f, .08f, q.x);
    }
    return h;
}

Hit parts(V3 p) {
    const Half f(p);
    const V3 q = f.q;
    const int side = f.side;
    Hit h;
    if (q.x > .22f && q.y > .02f && q.y < .34f) {
        const V3 g = Placed{kWrist, frameOf(kFingers, kPalm)}(q);
        const auto [skin, horn] = human::talons({-g.x, g.y, g.z}, .90f, .036f, .8f, 3);
        join(h, skin, Skin, Hand + side), join(h, horn, Horn, Hand + side);
    }
    if (q.y < .10f && q.x > .10f) { // webbed feet
        float d = ellipsoid(q, kToe + V3{0, -.008f, 0}, {.026f, .022f, .030f}), web = 1e9f;
        V3 last{};
        for (int i = 0; i < 4; ++i) {
            const float a = -.62f + .42f * float(i);
            const V3 tip = kToe + V3{std::sin(a) * .098f, -.022f, .022f + std::cos(a) * .098f};
            d = blend(d, cone(q, kToe + V3{0, -.010f, .008f}, tip, .0135f, .0095f), .006f),
            d = blend(d, ball(q, tip, .0115f), .004f);
            if (i) {
                const V2 v[]{{kToe.x, kToe.z}, {tip.x, tip.z - .012f}, {last.x, last.z - .012f}};
                web = std::min(web, std::max(polygon({q.x, q.z}, v), std::fabs(q.y - .020f) - .0035f));
            }
            last = tip;
        }
        join(h, std::max(d, .001f - q.y), Skin, Toe + side), join(h, web, Flesh, Toe + side, .006f);
    }
    // Vertebrae with small sails, and the port of the umbilical line.
    for (int i = 0; i < 6; ++i) {
        const float t = float(i) / 5;
        const V3 at{0, mix(.700f, .490f, t) + .035f * std::sin(kPi * t), mix(-.015f, -.200f, t)};
        join(h, spike(q, at, at + V3{0, .022f, -.034f}, at + V3{0, .030f + .01f * t, -.078f}, .0135f), Horn,
             t < .5f    ? Chest
             : t < .85f ? Body
                        : Hips);
    }
    port(h, p, {-.070f, .560f, .128f}, {-.4f, .1f, 1}, .0135f, Chest, true),
        port(h, p, {.095f, .640f, -.040f}, {.7f, .3f, -.8f}, .0130f, Chest);
    return h;
}

Hit head(V3 p) {
    const Half f(p);
    const V3 q = f.q;
    Hit h;
    float d = blend(ellipsoid(q, {0, .815f, .205f}, {.112f, .078f, .108f}),
                    ellipsoid(q, {0, .785f, .285f}, {.098f, .046f, .080f}), .04f);
    const V3 eyes[2]{{.066f, .862f, .262f}, {.094f, .820f, .262f}};
    for (const V3 e : eyes)
        d = blend(d, ball(q, e, .030f), .012f), d = carve(d, ball(q, e + V3{.004f, 0, .010f}, .0215f), .003f);
    d = std::max(d, -std::max({ellipsoid(q, {0, .752f, .270f}, {.102f, .034f, .110f}), .16f - q.z}));
    if (fine)
        d -= .0050f * smooth(.30f, .06f, cells(p * 28.f).nearest) * smooth(.80f, .86f, q.y) +
             .0016f * sq(ridge(p * 30.f, 2));
    join(h, d, Skin, Head);
    join(h, ball(q, eyes[0], .0215f), Eye, Head), join(h, ball(q, eyes[1], .0190f), Eye, Head);
    join(h, std::max(ellipsoid(q, {0, .770f, .255f}, {.090f, .024f, .100f}), .752f - q.y), Flesh, Head);
    float jaw = ellipsoid(q, {0, .738f, .262f}, {.103f, .030f, .098f});
    jaw = std::max(jaw, q.y - .752f), jaw = blend(jaw, ellipsoid(q, {0, .725f, .215f}, {.070f, .034f, .060f}), .02f);
    join(h, jaw, Skin, Jaw),
        join(h, std::max(ellipsoid(q, {0, .752f, .262f}, {.088f, .012f, .084f}), .742f - q.y), Slime, Jaw, .003f);
    for (int i = 0; i < 8; ++i) {
        const float a = .10f + 1.45f * float(i) / 7, x = .094f * std::sin(a), z = .262f + .089f * std::cos(a),
                    odd = i % 2 ? .65f : 1.f;
        join(h, spike(q, {x, .772f, z}, {x * 1.02f, .758f, z + .006f}, {x * .98f, .772f - .034f * odd, z}, .0060f),
             Tooth, Head);
        join(h,
             spike(q, {x * .97f, .748f, z - .004f}, {x * 1.02f, .762f, z + .006f},
                   {x * .97f, .748f + .030f * (1.65f - odd), z}, .0056f),
             Tooth, Jaw);
    }
    // ---- Gills like red ferns ----
    if (q.x > .08f)
        for (int i = 0; i < 3; ++i) {
            const V3 a = kGill + V3{-.010f, .012f - .024f * float(i), 0},
                     c = a + V3{.105f, .070f - .055f * float(i), -.060f}, b = mix(a, c, .5f) + V3{0, .020f, -.010f};
            join(h, spike(q, a, b, c, .0095f, .0020f, 8), Flesh, Gill + f.side);
            for (int k = 0; k < 7; ++k) {
                const float t = .22f + .11f * float(k);
                const V3 at = a * sq(1 - t) + b * (2 * t * (1 - t)) + c * sq(t), up{.006f, .030f * (1.1f - t), .010f},
                         down{.012f, -.028f * (1.1f - t), -.008f};
                join(h, std::min(cone(q, at, at + up, .0036f, .0022f), cone(q, at, at + down, .0036f, .0022f)), Light,
                     Gill + f.side);
            }
        }
    // ---- Electrodes ----
    const struct {
        V3 at, out;
        float l;
    } rods[]{{{.0f, .882f, .200f}, {0, 1, -.06f}, .120f},
             {{.058f, .868f, .150f}, {.42f, .9f, -.42f}, .120f},
             {{-.062f, .864f, .140f}, {-.46f, .86f, -.52f}, .105f}};
    for (const auto &r : rods) {
        const V3 n = normalize(r.out);
        join(h, cylinder(p, r.at - n * .03f, r.at + n * r.l, .0065f, .001f), Steel, Head);
        join(h, cylinder(p, r.at - n * .010f, r.at + n * .014f, .0155f, .003f), Steel, Head);
        join(h, cylinder(p, r.at + n * (r.l - .030f), r.at + n * r.l, .0105f, .002f), Trim, Head),
            join(h, ball(p, r.at + n * r.l, .0095f), Light, Head);
    }
    static const Curve wire{{.0f, .995f, .194f}, {.030f, .990f, .130f}, {.100f, .980f, .096f}},
        lead{{-.110f, .952f, .084f}, {-.110f, .900f, .020f}, {-.060f, .790f, .020f}, {-.030f, .710f, .010f}};
    join(h, std::min(hose(p, wire, .0040f), hose(p, lead, .0045f, 130, .15f)), Polymer, Head);
    return h;
}

void rest(Pose &p) { // curled up like something not yet born
    p.shift[Body] = {0, -.54f, -.02f}, p.turn[Body] = euler(-16, 0, -4), p.turn[Chest] = euler(20),
    p.turn[Neck] = euler(16), p.turn[Head] = euler(20, -6, -4), p.turn[Jaw] = euler(4), p.turn[Hips] = euler(-22);
    for (int side = 0; side < 2; ++side) {
        const auto own = [&](V3 v) { return side ? mirror(v) : v; };
        const creature::Arm arm{Chest,         Arm + side, Fore + side, Hand + side, own({.45f, .1f, -1}),
                                own(kFingers), own(kPalm)};
        creature::reach(p, arm, own({.115f, .520f, .270f}), own({-.45f, .75f, .1f}), own({-.4f, -.1f, -1}),
                        own({1, -.6f, -.2f}));
        p.turn[std::size_t(Thigh + side)] = euler(-26), p.turn[std::size_t(Shank + side)] = euler(24),
                                   p.turn[std::size_t(Hock + side)] = euler(-20),
                                   p.turn[std::size_t(Toe + side)] = euler(46);
        p.turn[std::size_t(Gill + side)] = euler(0, 0, side ? -16.f : 16.f);
    }
    p.turn[Tail] = euler(34), p.turn[Tail1] = euler(26);
}
} // namespace toad

// ---- A-09: made to run along walls
// ------------------------------------------------------------------------------------
namespace mantis {
enum Bones {
    Root,
    Body,
    Hips,
    Chest,
    Neck,
    Neck2,
    Head,
    Jaw,
    Upper,
    UpperR,
    Fore,
    ForeR,
    Wrist,
    WristR,
    Paw,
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
constexpr V3 kUpper{.100f, .375f, .140f}, kFore{.285f, .520f, .120f}, kWrist{.325f, .215f, .270f},
    kPaw{.340f, .030f, .312f}, kThigh{.095f, .365f, -.190f}, kShank{.275f, .520f, -.160f}, kHock{.312f, .220f, -.325f},
    kHind{.330f, .030f, -.300f};
constexpr V3 kTail[]{
    {0, .365f, -.290f}, {0, .372f, -.390f}, {0, .385f, -.475f}, {0, .405f, -.550f}, {0, .440f, -.620f}};

Skeleton skeleton() {
    Skeleton s;
    s.add("root", -1, {}), s.add("body", Root, {0, .365f, -.040f}), s.add("hips", Body, {0, .365f, -.130f}),
        s.add("chest", Body, {0, .372f, .040f}), s.add("neck", Chest, {0, .385f, .180f}),
        s.add("neck2", Neck, {0, .395f, .250f}), s.add("head", Neck2, {0, .405f, .310f}),
        s.add("jaw", Head, {0, .385f, .335f});
    pair(s, "upper", Chest, kUpper, false), pair(s, "fore", Upper, kFore, true), pair(s, "wrist", Fore, kWrist, true),
        pair(s, "paw", Wrist, kPaw, true);
    pair(s, "thigh", Hips, kThigh, false), pair(s, "shank", Thigh, kShank, true), pair(s, "hock", Shank, kHock, true),
        pair(s, "hind", Hock, kHind, true);
    for (int i = 0; i < 4; ++i)
        s.add("tail_" + std::to_string(i), i ? Tail + i - 1 : int(Hips), kTail[i]);
    return s;
}

Hit body(V3 p) {
    const Half f(p);
    const V3 q = f.q;
    const int side = f.side;
    Hit h;
    join(h, ellipsoid(q, {0, .368f, .080f}, {.112f, .088f, .170f}), Skin, Chest);
    join(h, ellipsoid(q, {0, .360f, -.080f}, {.088f, .072f, .150f}), Skin, Body, .05f);
    join(h, ellipsoid(q, {0, .362f, -.205f}, {.092f, .072f, .095f}), Skin, Hips, .04f);
    join(h, cone(q, {0, .380f, .180f}, {0, .405f, .320f}, .074f, .056f), Skin, q.z < .25f ? Neck : Neck2, .04f);
    const auto limb = [&](V3 a, V3 b, V3 c, V3 e, int bones, float k) {
        join(h, cone(q, a, b, .044f * k, .030f * k), Skin, bones + side, .022f);
        join(h, belly(q, mix(a, b, .05f) + V3{0, .014f, .012f}, mix(a, b, .95f), .016f * k, .034f * k, .45f), Skin,
             bones + side, .012f);
        join(h, belly(q, mix(a, b, .05f) + V3{0, -.016f, -.014f}, mix(a, b, .92f), .014f * k, .032f * k, .45f), Skin,
             bones + side, .012f);
        join(h, cone(q, b, c, .028f * k, .0185f * k), Skin, bones + 2 + side, .010f);
        join(h, belly(q, mix(b, c, .04f), mix(b, c, .80f) + V3{.004f, 0, 0}, .010f, .030f * k, .30f), Skin,
             bones + 2 + side, .008f);
        join(h, cone(q, c, e + V3{0, .014f, 0}, .0180f * k, .0165f * k), Skin, bones + 4 + side, .008f);
    };
    limb(kUpper, kFore, kWrist, kPaw, Upper, 1.06f), limb(kThigh, kShank, kHock, kHind, Thigh, 1.f);
    if (q.z < -.24f)
        for (int i = 0; i < 4; ++i)
            join(h, cone(q, kTail[i], kTail[i + 1], .040f - .0085f * float(i), .0315f - .0085f * float(i)), Skin,
                 Tail + i, .016f);
    if (fine) {
        const float line = q.z + .5f * (q.y - .36f);
        h.d -= .0050f * smooth(-.2f, .8f, std::cos(line * kTau / .030f)) * smooth(.40f, .34f, q.y) *
               smooth(-.10f, -.05f, q.z) * smooth(.18f, .12f, q.z) * smooth(.03f, .06f, q.x) * (q.x < .13f);
        h.d -= .0016f * sq(ridge(p * 30.f, 2)) + .002f * fbm(p * 18.f);
        const float patch = fbm(p * 9.f + V3{2, 5, 1}, 3);
        if (patch > .60f)
            h.mat = Flesh, h.d += .0025f * smooth(.60f, .615f, patch);
    }
    return h;
}

Hit shell_(V3 p) {
    const Half f(p);
    const V3 q = f.q;
    const int side = f.side;
    Hit h;
    // ---- Plates that slide over each other from the shoulders to the tail; light leaks from the seams ----
    for (int i = 0; i < 9; ++i) {
        const float t = float(i) / 8, z = mix(.185f, -.330f, t),
                    w = mix(.142f, .080f, std::fabs(t - .1f)) * (1 - .25f * t);
        const V3 k = q - V3{0, .378f + .020f * std::sin(kPi * std::min(1.f, t * 1.2f)), z};
        if (std::fabs(k.z) > .10f)
            continue;
        const float r = ellipsoid(k, {w, .092f - .022f * t, .064f});
        float d = std::max({std::fabs(r) - .0065f, .004f - k.y - .22f * q.x, k.z - .020f});
        d = d * .9f;
        const int bone = z > .0f ? Chest : z > -.12f ? Body : z > -.27f ? Hips : Tail;
        join(h, d, Plate, bone);
        join(h,
             spike(q, {.004f, .460f - .030f * t, z}, {.004f, .490f - .030f * t, z - .030f},
                   {.004f, .505f - .030f * t, z - .072f}, .0135f),
             Horn, bone);
        join(h,
             spike(q, {w * .80f, .420f - .018f * t, z - .010f}, {w * 1.05f, .432f - .018f * t, z - .045f},
                   {w * 1.10f, .425f - .018f * t, z - .085f}, .0110f),
             Horn, bone);
        if (i)
            join(h, std::max({std::fabs(r + .012f) - .004f, .010f - k.y, std::fabs(k.z - .010f) - .013f}), Light, bone);
    }
    // ---- Shins and elbows ----
    const auto guard = [&](V3 a, V3 b, V3 c, V3 e, int bones) {
        join(h, ellipsoid(q, b, {.034f, .036f, .036f}), Plate, bones + 2 + side);
        join(h, spike(q, b, b + V3{.012f, .055f, 0}, b + (b - a) * .10f + V3{.010f, .105f, 0}, .0185f), Horn,
             bones + 2 + side);
        const V3 out = normalize(V3{1, .15f, 0});
        const V3 k = Placed{mix(b, c, .45f) + out * .016f, frameOf(c - b, out)}(q);
        const float slim = 1 - .35f * smooth(-.02f, .12f, k.y); // narrow at the wrist, with a keel and a toothed edge
        float d = std::max(shell(ellipsoid(k, {.031f * slim, .128f, .024f}), .0045f),
                           -.004f - k.z + .004f * std::fabs(std::sin(k.y * 95.f)));
        d -= .0045f * smooth(.012f, .001f, std::fabs(k.x)) * smooth(.12f, .08f, std::fabs(k.y));
        join(h, groove(d, std::fabs(k.y + .010f) - .038f, .0012f, .003f), Plate, bones + 2 + side);
        // Three hooks that hold on to concrete.
        for (int i = 0; i < 3; ++i) {
            const float s = float(i) - 1;
            const V3 at = e + V3{.012f * s, -.006f, .008f},
                     knee = at + V3{.034f * s + .008f, .022f, .050f - .008f * std::fabs(s)},
                     tip = at + V3{.050f * s + .010f, -.022f, .088f - .012f * std::fabs(s)};
            join(h, cone(q, at, mix(at, knee, .8f), .0125f, .0095f), Skin, bones + 6 + side, .004f);
            join(h, spike(q, mix(at, knee, .6f), knee + V3{0, .012f, .010f}, tip, .0105f), Horn, bones + 6 + side);
        }
        join(h, ellipsoid(q, e + V3{0, -.004f, 0}, {.0215f, .0200f, .0240f}), Skin, bones + 6 + side, .008f);
    };
    guard(kUpper, kFore, kWrist, kPaw, Upper), guard(kThigh, kShank, kHock, kHind, Thigh);
    // The tail ends in a hook.
    join(h, spike(q, kTail[3], {0, .440f, -.640f}, {0, .540f, -.640f}, .0175f), Horn, Tail3);
    port(h, q, {.080f, .455f, .055f}, {.5f, 1, 0}, .0125f, Chest, true);
    return h;
}

Hit head(V3 p) {
    const Half f(p);
    const V3 q = f.q;
    Hit h;
    // A flat wedge under a shield, all jaw below.
    float d = blend(ellipsoid(q, {0, .425f, .360f}, {.078f, .046f, .092f}, euler(6)),
                    ellipsoid(q, {0, .412f, .450f}, {.052f, .030f, .070f}, euler(10)), .03f);
    d = std::max(d, .398f - .10f * (q.z - .36f) - q.y);
    join(h, d, Skin, Head);
    float shield = std::max(shell(ellipsoid(q, {0, .418f, .365f}, {.108f, .066f, .125f}, euler(6)), .0060f),
                            std::max(.436f - .16f * (q.z - .30f) - q.y, polygon({q.x, q.z},
                                                                                {{0, .505f},
                                                                                 {.030f, .480f},
                                                                                 {.052f, .420f},
                                                                                 {.100f, .345f},
                                                                                 {.088f, .275f},
                                                                                 {.040f, .250f},
                                                                                 {0, .262f}},
                                                                                .006f)));
    shield = groove(shield, q.x, .0012f, .003f),
    shield = groove(shield, polyline({q.x, q.z}, {{0, .395f}, {.04f, .370f}, {.11f, .300f}}), .0012f, .003f);
    join(h, shield, Plate, Head);
    join(h, spike(q, {.066f, .470f, .315f}, {.122f, .520f, .250f}, {.105f, .600f, .165f}, .0190f), Horn, Head),
        join(h, spike(q, {.022f, .482f, .350f}, {.036f, .530f, .310f}, {.030f, .575f, .240f}, .0130f), Horn, Head);
    for (const V3 e : {V3{.036f, .436f, .478f}, V3{.056f, .428f, .440f}, V3{.070f, .420f, .402f}})
        join(h, ball(q, e, .0098f), Eye, Head);
    join(h, ellipsoid(q, {0, .398f, .400f}, {.056f, .018f, .080f}), Flesh, Head);
    float jaw = cone(q, {.056f, .385f, .345f}, {.020f, .362f, .505f}, .0175f, .0110f);
    jaw = blend(jaw, std::max(ellipsoid(q, {0, .368f, .425f}, {.048f, .014f, .080f}), -1.f), .010f);
    join(h, jaw, Skin, Jaw);
    for (int i = 0; i < 7; ++i) {
        const float t = float(i) / 6, z = mix(.512f, .385f, t), x = mix(.016f, .052f, std::sqrt(t)),
                    size = i == 1 ? .040f : .022f;
        join(h, spike(q, {x, .402f, z}, {x + .004f, .390f, z + .006f}, {x, .400f - size, z}, .0056f), Tooth, Head);
        join(h,
             spike(q, {x * .92f, .372f, z - .010f}, {x + .004f, .386f, z - .004f},
                   {x * .95f, .374f + size * .85f, z - .008f}, .0052f),
             Tooth, Jaw);
    }
    // Hooked feelers beside the mouth.
    join(h, spike(q, {.060f, .400f, .400f}, {.112f, .392f, .475f}, {.040f, .378f, .560f}, .0135f, .0010f, 10), Horn,
         Jaw);
    return h;
}

void rest(Pose &p) { // upright in the capsule, limbs gathered in front
    p.shift[Body] = {0, -.30f, -.10f}, p.turn[Body] = euler(-78, 0, 3), p.turn[Chest] = euler(14),
    p.turn[Hips] = euler(-20), p.turn[Neck] = euler(24), p.turn[Neck2] = euler(20), p.turn[Head] = euler(22, 6),
    p.turn[Jaw] = euler(6);
    for (int side = 0; side < 2; ++side) {
        const float s = side ? -1.f : 1.f;
        p.turn[std::size_t(Upper + side)] = euler(20, 34 * s, -18 * s),
                                   p.turn[std::size_t(Fore + side)] = euler(34, 0, -34 * s),
                                   p.turn[std::size_t(Wrist + side)] = euler(30, 0, 0),
                                   p.turn[std::size_t(Paw + side)] = euler(50);
        p.turn[std::size_t(Thigh + side)] = euler(-24, -30 * s, -22 * s),
                                   p.turn[std::size_t(Shank + side)] = euler(10, 0, -34 * s),
                                   p.turn[std::size_t(Hock + side)] = euler(20),
                                   p.turn[std::size_t(Hind + side)] = euler(40);
    }
    for (int i = 0; i < 4; ++i)
        p.turn[std::size_t(Tail + i)] = euler(-26, 10);
}
} // namespace mantis

// ---- Paint, clips and capsules
// ----------------------------------------------------------------------------------------
struct Breed {
    Scheme scheme;
    V3 light, deep;           // colours of the light inside
    float spots;              // cold spots on the skin
    V3 womb{}, room{1, 1, 1}; // middle and radii of the part of the belly that is clear
    bool spawn{};             // many small things live in there, or one large
};
Paint fade(const Paint &a, const Paint &b, float t) {
    return {mix(a.color, b.color, t), mix(a.rough, b.rough, t), mix(a.metal, b.metal, t), mix(a.glow, b.glow, t)};
}
Paint skinOf(const Spot &s, const Breed &b) {
    Paint m = paint(s, b.scheme);
    if (s.mat == Skin) {
        m.color =
            mix(m.color * 1.15f, m.color * V3{.46f, .48f, .55f}, .75f * smooth(-.25f, .75f, s.n.y - .35f * s.n.z));
        const Cells k = cells(s.p * 30.f);
        const float spot =
            smooth(.24f, .13f, k.nearest) * (k.id > .62f) * b.spots * smooth(.44f, .58f, fbm(s.p * 5.f + V3{1, 1, 4}));
        m.color = mix(m.color, b.light, spot), m.glow = .35f * spot;
    }
    if (s.mat == Flesh) { // membranes and raw muscle
        const float vein = smooth(.74f, .92f, ridge(s.p * 22.f, 2)), fibre = ridge(s.p * V3{95, 38, 95}, 2);
        m.color = mix(m.color, b.scheme.flesh * .35f, .6f * vein) * (.62f + .6f * fibre), m.rough = .22f + .20f * fibre;
    }
    if (s.mat == Light && s.layer == 0) { // clear skin over the light, dimmer towards its rim, with veins across it
        Spot around = s;
        around.mat = Skin;
        const V3 k{(s.p.x - b.womb.x) / b.room.x, (s.p.y - b.womb.y) / b.room.y, 0};
        const float rim = length(k), vein = smooth(.70f, .92f, ridge(s.p * (b.spawn ? 21.f : 15.f) + V3{3, 1, 0}, 3)),
                    haze = fbm(s.p * 16.f, 3);
        float lit = smooth(1.05f, .15f, rim) * (.55f + .75f * haze), shade = 0;
        if (b.spawn) {
            const Cells egg = cells(s.p * 26.f);
            lit *= .35f + .85f * smooth(.50f, .22f, egg.nearest), shade = smooth(.17f, .11f, egg.nearest);
        } else { // it lies curled up with its head down
            const V2 at{s.p.x, s.p.y - b.womb.y};
            const float d =
                std::min({length(at - V2{.014f, -.034f}) - .0165f,
                          polyline(at, {{.004f, -.020f}, {-.016f, .004f}, {-.012f, .034f}, {.010f, .046f}}) - .0095f,
                          polyline(at, {{-.006f, .012f}, {.018f, .006f}, {.020f, -.010f}}) - .0040f});
            shade = smooth(.0050f, -.0030f, d);
        }
        Paint glass{mix(b.deep * .5f, b.light, clamp01(lit)), .10f, 0, .62f * clamp01(lit)};
        glass.color = mix(glass.color, b.scheme.flesh * .25f, std::max(.80f * vein, .92f * shade)),
        glass.glow *= (1 - .65f * vein) * (1 - .92f * shade);
        m = fade(skinOf(around, b), glass, smooth(1.12f, .86f, rim));
    } else if (s.mat == Light) {
        const float n = noise(s.p * 34.f);
        m.color = mix(b.deep, b.light, n), m.glow = .25f + .45f * n, m.rough = .12f;
    }
    if (s.mat == Eye)
        m = {b.light, .06f, 0, .65f};
    if (s.mat == Plate) {
        const float grunge = fbm(s.p * 14.f), crease = smooth(-.04f, -.34f, s.curve),
                    edge = smooth(.08f, .45f, s.curve);
        m = {mix(b.scheme.plate * .55f, b.scheme.plate * 1.25f, grunge), .30f + .25f * fbm(s.p * 40.f, 2)};
        m.color = mix(m.color, b.scheme.horn * 1.2f, .6f * edge), m.color = m.color * mix(1.f, .3f, crease);
    }
    return m;
}
const Breed kStag{{.trim = hex(0x25292c),
                   .skin = hex(0x7f9088),
                   .mottle = hex(0x36444c),
                   .flesh = hex(0x5c4a50),
                   .horn = hex(0xb8ac90),
                   .steel = hex(0x868c90),
                   .dirt = .8f,
                   .wet = .85f,
                   .vein = .8f},
                  hex(0x7dffc8),
                  hex(0x0c8a62),
                  .8f,
                  {0, 1.115f, .085f},
                  {.060f, .108f, 1}};
const Breed kToad{{.trim = hex(0x2a2630),
                   .skin = hex(0x9a7a88),
                   .mottle = hex(0x4a2f4e),
                   .flesh = hex(0x8c2f44),
                   .horn = hex(0x9a8a84),
                   .steel = hex(0x868c90),
                   .dirt = .8f,
                   .wet = 1,
                   .vein = .9f},
                  hex(0xffa85c),
                  hex(0xc02a48),
                  .3f,
                  {0, .490f, .115f},
                  {.092f, .086f, 1},
                  true};
const Breed kMantis{{.plate = hex(0x6a5236),
                     .trim = hex(0x2b2a26),
                     .skin = hex(0x75604c),
                     .mottle = hex(0x33241e),
                     .flesh = hex(0x6a2c20),
                     .horn = hex(0x8a7a5a),
                     .steel = hex(0x868c90),
                     .dirt = 1,
                     .wet = .7f,
                     .vein = .5f},
                    hex(0xd8ff5c),
                    hex(0x4c8a10),
                    .0f};

std::pair<motion::Grasp, motion::Grasp> both_(V3 at, V3 fingers, V3 palm, V3 elbow) {
    return {{at, palm, fingers, elbow}, {mirror(at), mirror(palm), mirror(fingers), mirror(elbow)}};
}

std::vector<Clip> clips() {
    return {{"stand", 0, 8, true},  {"walk", 8, 10, true},   {"run", 18, 8, true},  {"attack", 26, 10, false},
            {"pain", 36, 5, false}, {"death", 41, 9, false}, {"leap", 50, 6, false}};
}

// A line that ends in the body: drawn where the pose has carried its socket.
struct Line {
    std::vector<V3> path;
    float r, ribs;
};
// The same animal asleep: one pose, and the lines that feed it.
Character asleep(Character c, const char *file, void (*rest)(Pose &), std::vector<Line> (*lines)(const Pose &)) {
    c.file = file;
    c.skin = 1024, c.frames = 1, c.coarse = .22f;
    c.clips = {{"float", 0, 1, false}};
    c.animate = [rest](Pose &p, const Clip &, float) { rest(p); };
    for (Layer &l : c.layers)
        l.triangles = l.triangles * 3 / 4;
    Pose pose(c.rig);
    rest(pose);
    struct Drawn {
        Curve curve;
        float r, ribs;
    };
    std::vector<Drawn> drawn;
    Bounds box;
    for (const Line &l : lines(pose)) {
        drawn.push_back({Curve(l.path, 12), l.r, l.ribs});
        for (const V3 at : drawn.back().curve.at)
            box.add(at - V3{1, 1, 1} * (l.r + .02f)), box.add(at + V3{1, 1, 1} * (l.r + .02f));
    }
    const int own = int(c.layers.size());
    c.layers.push_back({.name = "lines",
                        .field =
                            [drawn](V3 p) {
                                Hit h;
                                for (const auto &l : drawn) {
                                    join(h, hose(p, l.curve, l.r, l.ribs, .10f), l.ribs > 0 ? Polymer : Flesh, 0);
                                    const V3 end = l.curve.at.back(),
                                             n = normalize(l.curve.at.back() - l.curve.at[l.curve.at.size() - 3]);
                                    join(h, cylinder(p, end - n * .030f, end + n * .004f, l.r * 1.45f, .003f), Steel,
                                         0);
                                }
                                return h;
                            },
                        .box = box,
                        .bone = 0,
                        .cell = .0042f,
                        .triangles = 2600,
                        .share = .7f,
                        .apart = true});
    const auto skin = c.paint;
    c.paint = [skin, own](const Spot &s) {
        if (s.layer != own)
            return skin(s);
        static const Scheme tubes{.trim = hex(0x2a2d30), .flesh = hex(0x7a2f38), .dirt = .3f, .wet = 1};
        return paint(s, tubes);
    };
    return c;
}
} // namespace

Character specimenA07() {
    using namespace stag;
    Character c;
    c.file = "specimen_a07_combat.mdl";
    c.rig = stag::skeleton();
    c.layers = {{.name = "body",
                 .field = stag::body,
                 .box = {{-.44f, .02f, -.90f}, {.44f, 1.62f, .30f}},
                 .cell = .0042f,
                 .triangles = 7000,
                 .share = 1,
                 .soft = .04f},
                {.name = "parts",
                 .field = stag::parts,
                 .box = {{-.52f, 0, -.42f}, {.52f, 1.58f, .42f}},
                 .cell = .0032f,
                 .triangles = 5400,
                 .share = 1.05f,
                 .soft = .008f},
                {.name = "head",
                 .field = stag::head,
                 .box = {{-.24f, 1.42f, .02f}, {.24f, 1.87f, .56f}},
                 .cell = .0026f,
                 .triangles = 7000,
                 .share = 1.55f,
                 .soft = 0}};
    c.paint = [](const Spot &s) {
        Paint m = skinOf(s, kStag);
        if (s.layer == 0 && s.p.x > 0 && s.mat == Skin) { // the number of the capsule, tattooed on the shoulder
            const V3 k = Placed{{.232f, 1.375f, .100f}, euler(0, 62)}(s.p);
            const float number =
                std::min(digit({(k.x + .013f) * 46, k.y * 46}, 0), digit({(k.x - .013f) * 46, k.y * 46}, 7)) / 46;
            if (s.n.x > .2f && std::fabs(k.z) < .06f)
                m.color = mix(m.color, hex(0x10181c), .85f * smooth(.0010f, -.0010f, number));
        }
        return m;
    };
    c.relief = relief;
    creature::Stalker f{.body = Body,
                        .hips = Hips,
                        .chest = Chest,
                        .neck = Neck,
                        .head = Head,
                        .jaw = JawL,
                        .tail = {Tail, Tail1, Tail2, Tail3},
                        .walkSpeed = 1.4f,
                        .runSpeed = 5.8f,
                        .crouch = .055f,
                        .rake = -14,
                        .lift = .17f,
                        .walkTime = 1.f,
                        .runTime = .80f};
    for (int side = 0; side < 2; ++side) {
        const auto own = [&](V3 v) { return side ? mirror(v) : v; };
        f.arm[side] = {Chest, Arm + side, Fore + side, Hand + side, own({.25f, .05f, -1}), own(kFingers), own(kPalm)};
        f.leg[side] = {Thigh + side, Shank + side, Hock + side, Toe + side, own({.08f, .10f, 1})};
    }
    const auto hang = both_({.330f, .980f, .280f}, {-.10f, -.55f, .83f}, {-.75f, -.40f, -.25f}, {.55f, -.10f, -1}),
               reach_ = both_({.270f, 1.200f, .420f}, {-.10f, -.10f, .99f}, {-.35f, -.90f, -.10f}, {.8f, -.4f, -.5f});
    const auto wide = both_({.420f, 1.400f, .080f}, {.25f, .45f, .85f}, {-.55f, -.55f, .55f}, {.9f, .1f, -.7f}),
               hit = both_({.080f, 1.130f, .560f}, {-.45f, -.30f, .84f}, {-.45f, -.80f, -.40f}, {1, -.1f, -.1f});
    f.stand = {{}, {}, {4, 0, 0}, {4, 0, 0}, hang.first, hang.second};
    f.walk = f.stand, f.walk.pelvis = {4, 0, 0};
    f.run = {{0, -.03f, .02f}, {16, 0, 0}, {4, 0, 0}, {2, 0, 0}, reach_.first, reach_.second};
    f.swing = {.02f, .05f, .17f};
    const motion::Posture guard = f.stand;
    motion::Posture coil = guard, slash = guard, through = guard, hurt = guard, crouch = guard, fly = guard,
                    land = guard;
    coil.hips = {0, -.05f, -.06f}, coil.pelvis = {-10, 0, 0}, coil.chest = {-10, 10, 0}, coil.head = {-10, 0, 0},
    coil.left = wide.first, coil.right = wide.second;
    slash.hips = {0, -.08f, .16f}, slash.pelvis = {18, 0, 0}, slash.chest = {18, 0, 0}, slash.left = hit.first,
    slash.right = hit.second;
    through = slash, through.chest = {24, -10, 0}, through.left.at = {-.02f, .960f, .400f},
    through.right.at = {.02f, 1.020f, .420f};
    f.attack = {{0, guard},
                {2, coil},
                {2.8f, coil, {0, .03f, .06f}},
                {4, slash, {0, 0, .18f}, {0, 0, -.03f}},
                {5.2f, through, {0, 0, .18f}, {0, 0, -.03f}},
                {9, guard}};
    f.bite = {{{0, {6}}, {2, {26}}, {4, {34}}, {5.2f, {8}}, {9, {6}}}};
    hurt.hips = {.02f, -.03f, -.08f}, hurt.pelvis = {-12, 10, 5}, hurt.chest = {-14, 18, 8}, hurt.head = {-26, 24, -12},
    hurt.left = wide.first, hurt.right.at = {-.380f, 1.080f, .160f};
    f.pain = {{0, guard}, {1.3f, hurt, {0, .04f, -.03f}}, {4, guard}};
    f.cry = {{{0, {6}}, {1.2f, {32}}, {4, {6}}}};
    crouch.hips = {0, -.20f, -.04f}, crouch.pelvis = {22, 0, 0}, crouch.left.at = {.340f, .950f, .100f},
    crouch.right.at = {-.340f, .950f, .100f};
    fly.hips = {0, .10f, .10f}, fly.pelvis = {28, 0, 0}, fly.chest = {-6, 0, 0}, fly.head = {-4, 0, 0},
    fly.left = reach_.first, fly.right = reach_.second, fly.left.at = {.240f, 1.360f, .460f},
    fly.right.at = {-.240f, 1.360f, .460f};
    land = crouch, land.hips = {0, -.15f, .04f}, land.left = hit.first, land.right = hit.second;
    f.leap = {{0, crouch},
              {1.2f, fly, {0, .10f, -.16f}, {0, .06f, -.26f}},
              {3.2f, fly, {0, .26f, .16f}, {0, .22f, .04f}},
              {5, land, {0, 0, .06f}, {0, 0, -.02f}}};
    f.death = {{{0, {0, 0, 0, 0, 0, 0, 0, 8}},
                {.18f, {0, .02f, -.07f, -20, 14, 8, .05f, 34}},
                {.48f, {-.12f, -.46f, -.05f, 14, 14, 40, .6f, 24}},
                {.72f, {-.26f, -.895f, 0, 6, 10, 88, 1, 16}},
                {1, {-.26f, -.890f, 0, 6, 10, 84, 1, 20}}}};
    f.extra = [](Pose &p, const Clip &clip, float u) {
        const Quat jaw = p.turn[JawL];
        const float open = 2 * std::atan2(jaw.x, jaw.w) * 180 / kPi; // the halves swing down and apart
        p.turn[JawL] = euler(open * .6f, open * .75f), p.turn[JawR] = euler(open * .6f, -open * .75f);
        const float swing = std::sin(kTau * u * (std::string_view(clip.name) == "run" ? 2 : 1));
        p.turn[Tube] = euler(8 * swing, 0, 6 * swing),
        p.turn[Tube1] = euler(12 * std::sin(kTau * u - .8f), 0, 8 * swing);
    };
    c.animate = [f](Pose &pose, const Clip &clip, float u) { creature::stalker(pose, clip, u, f); };
    c.clips = clips(), c.frames = 56;
    return c;
}

Character specimenA08() {
    using namespace toad;
    Character c;
    c.file = "specimen_a08_combat.mdl";
    c.rig = toad::skeleton();
    c.layers = {{.name = "body",
                 .field = toad::body,
                 .box = {{-.38f, .02f, -.48f}, {.38f, .86f, .28f}},
                 .cell = .0036f,
                 .triangles = 6400,
                 .share = 1,
                 .soft = .032f},
                {.name = "parts",
                 .field = toad::parts,
                 .box = {{-.46f, 0, -.32f}, {.46f, .80f, .34f}},
                 .cell = .0028f,
                 .triangles = 3800,
                 .share = 1.05f,
                 .soft = .006f},
                {.name = "head",
                 .field = toad::head,
                 .box = {{-.27f, .66f, -.02f}, {.27f, 1.04f, .40f}},
                 .cell = .0026f,
                 .triangles = 7000,
                 .share = 1.35f,
                 .soft = .003f}};
    c.paint = [](const Spot &s) {
        Paint m = skinOf(s, kToad);
        if (s.mat == Eye) { // a bar for a pupil
            const float bar = std::fabs(s.p.y - (std::fabs(s.p.x) < .080f ? .862f : .820f));
            m.color = mix(hex(0xffc060), hex(0xd05818), noise(s.p * 90.f));
            if (bar < .0035f)
                m = {{.01f, .006f, .004f}, .05f};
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
                        .tail = {Tail, Tail1},
                        .size = 1,
                        .walkSpeed = 1.6f,
                        .runSpeed = 6.5f,
                        .crouch = .02f,
                        .rake = -12,
                        .lift = .13f,
                        .walkTime = .5f,
                        .runTime = .40f};
    for (int side = 0; side < 2; ++side) {
        const auto own = [&](V3 v) { return side ? mirror(v) : v; };
        f.arm[side] = {Chest, Arm + side, Fore + side, Hand + side, own({.45f, .1f, -1}), own(kFingers), own(kPalm)};
        f.leg[side] = {Thigh + side, Shank + side, Hock + side, Toe + side, own({.55f, .75f, .6f})};
    }
    const auto floor = both_({.300f, .275f, .190f}, {-.10f, -.70f, .70f}, {-.35f, -.60f, -.65f}, {.6f, .4f, -1}),
               forward = both_({.200f, .480f, .400f}, {-.10f, .10f, .99f}, {-.35f, -.90f, .1f}, {.9f, .1f, -.5f});
    const auto wide = both_({.330f, .640f, .130f}, {.30f, .55f, .75f}, {-.55f, -.50f, .55f}, {.9f, .3f, -.7f}),
               grab = both_({.090f, .480f, .470f}, {-.45f, -.15f, .88f}, {-.60f, -.75f, -.2f}, {1, .1f, -.2f});
    f.stand = {{}, {}, {}, {-2, 0, 0}, floor.first, floor.second};
    f.walk = f.stand;
    f.run = {{0, .02f, .02f}, {10, 0, 0}, {}, {-6, 0, 0}, forward.first, forward.second};
    f.swing = {.02f, .07f, .12f}, f.breath = 1.2f;
    const motion::Posture guard = f.stand;
    motion::Posture coil = guard, bite = guard, hurt = guard, crouch = guard, fly = guard, land = guard;
    coil.hips = {0, -.07f, -.07f}, coil.pelvis = {-14, 0, 0}, coil.head = {-14, 0, 0}, coil.left = wide.first,
    coil.right = wide.second;
    bite.hips = {0, .05f, .22f}, bite.pelvis = {20, 0, 0}, bite.chest = {8, 0, 0}, bite.head = {2, 0, 0},
    bite.left = grab.first, bite.right = grab.second;
    f.attack = {{0, guard},
                {2, coil},
                {2.9f, coil},
                {4, bite, {0, 0, .12f}, {0, 0, .04f}},
                {5.2f, bite, {0, 0, .12f}, {0, 0, .04f}},
                {9, guard}};
    f.bite = {{{0, {6}}, {2, {24}}, {3.4f, {46}}, {4.1f, {4}}, {9, {6}}}};
    hurt.hips = {.02f, -.05f, -.09f}, hurt.pelvis = {-16, 14, 8}, hurt.chest = {-8, 16, 6}, hurt.head = {-24, 26, -14},
    hurt.left = wide.first, hurt.right.at = {-.310f, .420f, .120f};
    f.pain = {{0, guard}, {1.3f, hurt, {0, .04f, -.02f}}, {4, guard}};
    f.cry = {{{0, {6}}, {1.2f, {40}}, {4, {6}}}};
    crouch.hips = {0, -.11f, -.03f}, crouch.pelvis = {10, 0, 0};
    fly.hips = {0, .12f, .08f}, fly.pelvis = {16, 0, 0}, fly.head = {-8, 0, 0}, fly.left = forward.first,
    fly.right = forward.second, fly.left.at = {.200f, .620f, .400f}, fly.right.at = {-.200f, .620f, .400f};
    land = crouch, land.left = grab.first, land.right = grab.second;
    f.leap = {{0, crouch},
              {1.2f, fly, {0, .06f, -.20f}, {0, .04f, -.24f}},
              {3.2f, fly, {0, .20f, .10f}, {0, .18f, .02f}},
              {5, land, {0, 0, .04f}, {0, 0, 0}}};
    f.death = {{{0, {0, 0, 0, 0, 0, 0, 0, 8}},
                {.20f, {0, .05f, -.06f, -24, 10, 8, .05f, 44}},
                {.50f, {-.08f, -.20f, -.04f, 10, 14, 60, .7f, 30}},
                {.74f, {-.14f, -.365f, 0, 4, 10, 100, 1, 20}},
                {1, {-.14f, -.360f, 0, 4, 10, 94, 1, 24}}}};
    f.extra = [](Pose &p, const Clip &clip, float u) {
        const bool fast = std::string_view(clip.name) == "run";
        for (int side = 0; side < 2; ++side)
            p.turn[std::size_t(Gill + side)] =
                euler(0, (side ? 1.f : -1.f) * (fast ? 26.f : 6.f),
                      (side ? -1.f : 1.f) * 9 * std::sin(kTau * u * (fast ? 2 : 1) + float(side)));
    };
    c.animate = [f](Pose &pose, const Clip &clip, float u) { creature::stalker(pose, clip, u, f); };
    c.clips = clips(), c.frames = 56;
    return c;
}

Character specimenA09() {
    using namespace mantis;
    Character c;
    c.file = "specimen_a09_combat.mdl";
    c.rig = mantis::skeleton();
    c.layers = {{.name = "body",
                 .field = mantis::body,
                 .box = {{-.40f, .01f, -.66f}, {.40f, .58f, .40f}},
                 .cell = .0034f,
                 .triangles = 5600,
                 .share = 1,
                 .soft = .028f},
                {.name = "shell",
                 .field = mantis::shell_,
                 .box = {{-.46f, 0, -.70f}, {.46f, .66f, .44f}},
                 .cell = .0029f,
                 .triangles = 7600,
                 .share = 1,
                 .soft = 0},
                {.name = "head",
                 .field = mantis::head,
                 .box = {{-.17f, .32f, .12f}, {.17f, .64f, .60f}},
                 .cell = .0024f,
                 .triangles = 5600,
                 .share = 1.5f,
                 .soft = 0}};
    c.paint = [](const Spot &s) { return skinOf(s, kMantis); };
    c.relief = [](V3 p, V3 n, int mat) {
        return mat == Plate ? .0011f * ridge(p * 42.f, 2) + .0004f * noise(p * 220.f) : relief(p, n, mat);
    };
    creature::Quadruped q{.body = Body,
                          .hips = Hips,
                          .chest = Chest,
                          .neck = Neck,
                          .neck2 = Neck2,
                          .head = Head,
                          .jaw = Jaw,
                          .tail = {Tail, Tail1, Tail2, Tail3},
                          .size = .66f,
                          .walkSpeed = 1.7f,
                          .runSpeed = 6.1f,
                          .crouch = .02f,
                          .foreRake = 12,
                          .hindRake = -8,
                          .low = -4,
                          .girth = 1.35f,
                          .gape = 30};
    for (int side = 0; side < 2; ++side) {
        const auto own = [&](V3 v) { return side ? mirror(v) : v; };
        q.fore[side] = {Upper + side, Fore + side, Wrist + side, Paw + side, own({.55f, .85f, -.25f})};
        q.hind[side] = {Thigh + side, Shank + side, Hock + side, Hind + side, own({.55f, .85f, .30f})};
    }
    c.animate = [q](Pose &pose, const Clip &clip, float u) { creature::quadruped(pose, clip, u, q); };
    c.clips = clips(), c.frames = 56;
    return c;
}

Character capsuleA07() {
    return asleep(specimenA07(), "specimen_a07.smdl", stag::rest, [](const Pose &p) {
        const V3 neck = p.carry(stag::Chest, {.052f, 1.360f, -.082f}),
                 back = p.carry(stag::Chest, {-.052f, 1.255f, -.100f}), belly = p.carry(stag::Body, {0, 1.115f, .125f}),
                 breast = p.carry(stag::Chest, {.118f, 1.300f, .128f});
        return std::vector<Line>{
            {{{.160f, 1.22f, -.160f}, {.170f, .95f, -.300f}, neck + V3{.06f, .16f, -.16f}, neck}, .0140f, 80},
            {{{-.180f, 1.22f, -.120f}, {-.210f, .85f, -.340f}, back + V3{-.10f, .12f, -.18f}, back}, .0140f, 80},
            {{{.330f, 1.22f, .060f}, {.420f, .85f, .180f}, breast + V3{.16f, .14f, .10f}, breast}, .0110f, 100},
            {{{-.160f, -1.34f, .080f},
              {-.260f, -1.00f, .220f},
              {.060f, -.62f, .380f},
              belly + V3{.05f, -.14f, .16f},
              belly},
             .0190f,
             0}};
    });
}
Character capsuleA08() {
    return asleep(specimenA08(), "specimen_a08.smdl", toad::rest, [](const Pose &p) {
        const V3 crown = p.carry(toad::Head, {0, 1.000f, .194f}), back = p.carry(toad::Chest, {.095f, .640f, -.040f}),
                 belly = p.carry(toad::Body, {0, .500f, .160f}), side = p.carry(toad::Chest, {-.070f, .560f, .128f});
        return std::vector<Line>{
            {{{.040f, 1.22f, -.060f}, {.060f, .90f, -.080f}, crown + V3{.03f, .16f, -.04f}, crown}, .0120f, 90},
            {{{.220f, 1.22f, -.120f}, {.290f, .80f, -.220f}, back + V3{.14f, .20f, -.12f}, back}, .0125f, 85},
            {{{-.240f, 1.22f, .080f}, {-.270f, .70f, .240f}, side + V3{-.16f, .18f, .12f}, side}, .0105f, 100},
            {{{.140f, -1.33f, .060f},
              {.250f, -.95f, .220f},
              {-.090f, -.66f, .300f},
              belly + V3{-.02f, -.16f, .14f},
              belly},
             .0200f,
             0}};
    });
}
Character capsuleA09() {
    return asleep(specimenA09(), "specimen_a09.smdl", mantis::rest, [](const Pose &p) {
        const V3 left = p.carry(mantis::Chest, {.080f, .455f, .055f}),
                 right = p.carry(mantis::Chest, {-.080f, .455f, .055f}),
                 belly = p.carry(mantis::Body, {0, .290f, -.060f}), tail = p.carry(mantis::Hips, {0, .440f, -.210f});
        return std::vector<Line>{
            {{{.200f, 1.22f, -.200f}, {.240f, .80f, -.380f}, left + V3{.06f, .14f, -.18f}, left}, .0130f, 85},
            {{{-.200f, 1.22f, -.200f}, {-.250f, .75f, -.400f}, right + V3{-.08f, .12f, -.18f}, right}, .0130f, 85},
            {{{0, 1.22f, -.330f}, {.02f, .55f, -.460f}, tail + V3{.02f, .24f, -.24f}, tail}, .0115f, 95},
            {{{-.120f, -1.33f, .040f},
              {-.240f, -.98f, .240f},
              {.080f, -.70f, .360f},
              belly + V3{.03f, -.16f, .18f},
              belly},
             .0200f,
             0}};
    });
}
