// The two that wait at the end: a giant of basalt and fire, and the old one, rooted in its hall.

#include "cast.h"
#include "creature.h"
#include "flesh.h"

namespace {
using namespace gear;
using human::Half;

// ---- Chthon -------------------------------------------------------------------------------------------------------
namespace lava {
using namespace human;
constexpr float kSize = 7.35f, kSink = .925f; // metres per unit of the body, and how much of it stays below the lava
enum { kJaw = human::Count, kCount };
constexpr Shape kStone{.bulk = 1.52f, .belly = .010f, .cut = 1.1f, .waist = 1.28f};

Skeleton skeleton() {
    Skeleton s = human::skeleton(kSize);
    for (std::size_t i = 1; i < s.bones.size(); ++i)
        s.bones[i].head.y -= kSink * kSize;
    s.bones[Weapon].head = {};
    s.add("jaw", Head, (V3{0, 1.640f, .040f} - V3{0, kSink, 0}) * kSize);
    return s;
}

// The crust has broken into plates. 0 in a crack, growing towards the middle of a plate.
float plates(V3 p, float *id = nullptr) {
    const V3 w = p + V3{snoise(p * 11.f), snoise(p * 11.f + V3{4, 4, 4}), snoise(p * 11.f + V3{8, 1, 3})} * .022f;
    const Cells c = cells(w * 11.5f);
    if (id)
        *id = c.id;
    return c.border() * .087f;
}
// Turns a surface into plates of rock over fire. `open` widens the cracks, `height` raises the plates.
void crust(Hit &h, V3 p, float open = 1, float height = 1) {
    if (h.d > .05f || h.d < -.06f)
        return;
    float id = 0;
    const float gap = plates(p, &id),
                width = (.0022f + .0056f * smooth(.44f, .70f, noise(p * 4.f + V3{1, 5, 2}))) * open;
    h.d -= (.013f + .010f * id) * height * smooth(width, width + .016f, gap);
    if (fine)
        h.d -= .0050f * height * ridge(p * 26.f, 3) * smooth(width, width + .010f, gap) + .0040f * fbm(p * 52.f, 2);
    h.mat = gap < width ? Light : Plate;
}

Hit body(V3 p) {
    const Half f(p);
    const V3 q = f.q;
    const int side = f.side;
    Hit h;
    if (q.y > .90f)
        h = human::body(q, side, kStone);
    else
        h.d = 1e9f;
    if (q.y > 1.36f && q.x < .30f) {
        join(h, ellipsoid(q, {.085f, 1.545f, -.060f}, {.150f, .090f, .105f}, euler(0, 0, -20)), 0, Chest, .06f);
        join(h, ellipsoid(q, {0, 1.575f, .000f}, {.088f, .095f, .088f}), 0, Neck, .05f);
    }
    if (q.x > .36f && q.y > .9f) { // forearms like boulders
        join(h, belly(q, {.400f, 1.275f, .000f}, {.580f, 1.060f, .046f}, .040f, .086f, .60f), 0, Fore + side, .03f);
        join(h, belly(q, {.425f, 1.230f, -.045f}, {.575f, 1.050f, .010f}, .038f, .078f, .64f), 0, Twist + side, .03f);
    }
    { // where it rises, the lava has been drawn up and frozen into a skirt
        const float a = std::atan2(p.x, p.z), y = q.y - kSink, r = std::hypot(p.x, p.z * 1.12f);
        const float flare = .188f + .165f * std::exp(-y / .045f) + .012f * std::sin(a * 7) * std::exp(-y / .05f);
        const float skirt = std::max((r - flare) * .62f, y - .150f);
        join(h, skirt, 0, y < .05f ? int(Root) : int(Pelvis), .05f);
    }
    h.d = std::max(h.d, kSink + .001f - q.y);
    const float before = h.d;
    // The heart of it burns through the breastbone.
    if (q.z > 0 && q.x < .10f && q.y > 1.14f && q.y < 1.46f) {
        const float split =
            polygon({q.x, q.y},
                    {{0, 1.440f}, {.022f, 1.400f}, {.030f, 1.335f}, {.040f, 1.290f}, {.020f, 1.220f}, {0, 1.165f}}) +
            .014f * snoise(p * 34.f);
        h.d = carve(h.d, std::max(split, std::fabs(before + .004f) - .034f), .008f);
        crust(h, p);
        if (split < .010f && before < -.003f)
            h.mat = Light, h.d -= .006f * fbm(p * 30.f);
        return h;
    }
    crust(h, p, q.y < kSink + .10f ? 2.6f : 1.f);
    return h;
}

Hit shards(V3 p) { // obsidian that has grown out of the shoulders, the back and the forearms
    const Half f(p);
    const V3 q = f.q;
    const int side = f.side;
    Hit h;
    const auto shard = [&](V3 from, V3 to, float r, int bone, int seed) {
        const V3 axis = to - from;
        const float l = length(axis);
        const V3 k = Placed{from, frameOf(axis, {.3f, .1f, 1})}(q);
        if (k.y < -.06f || k.y > l + .03f || std::hypot(k.x, k.z) > r * 2.2f) {
            join(h, std::max(length(q - (from + to) * .5f) - l * .5f - r, .02f), Glass, bone);
            return;
        }
        // A leaning prism with five faces that narrows to a chisel.
        float d = -1e9f;
        const float t = clamp01(k.y / l), w = r * (1 - .25f * t) * (t < .62f ? 1.f : 1 - .92f * (t - .62f) / .38f);
        for (int i = 0; i < 5; ++i) {
            const float a = kTau * (float(i) + .35f * hash1(i, seed, 3)) / 5;
            d = std::max(d, k.x * std::cos(a) + k.z * std::sin(a) - w * (.78f + .3f * hash1(i, seed, 9)));
        }
        join(h, std::max({d * .92f, k.y - l, -.05f - k.y}), Glass, bone);
    };
    if (q.y > 1.30f && q.x < .42f) {
        shard({.205f, 1.520f, -.010f}, {.300f, 1.700f, -.050f}, .030f, Pad + side, 1),
            shard({.245f, 1.505f, .030f}, {.365f, 1.610f, .040f}, .024f, Pad + side, 2);
        shard({.170f, 1.545f, -.060f}, {.222f, 1.755f, -.130f}, .027f, Chest, 3),
            shard({.262f, 1.480f, -.050f}, {.385f, 1.545f, -.095f}, .022f, Pad + side, 4),
            shard({.110f, 1.560f, -.110f}, {.130f, 1.720f, -.215f}, .022f, Chest, 5);
        for (int i = 0; i < 3; ++i)
            shard({.030f, 1.480f - .090f * float(i), -.135f},
                  {.040f, 1.580f - .090f * float(i), -.250f + .015f * float(i)}, .021f, i < 2 ? Chest : Ribs, 6 + i);
    }
    if (q.x > .36f && q.y > .9f) {
        shard({.470f, 1.225f, -.055f}, {.520f, 1.330f, -.120f}, .024f, Fore + side, 11),
            shard({.520f, 1.170f, -.030f}, {.595f, 1.255f, -.075f}, .021f, Fore + side, 12),
            shard({.560f, 1.110f, -.005f}, {.640f, 1.165f, -.030f}, .017f, Twist + side, 13);
    }
    if (q.x > .44f && q.y > .7f) { // hands of rock
        const auto [skin, horn] = talons(handSpace(q), 1.72f, .040f, .9f);
        Hit g{skin, 0, short(Hand + side)};
        crust(g, p, .8f);
        join(h, g.d, g.mat, g.bone), join(h, horn, Glass, Hand + side);
    }
    return h;
}

Hit head(V3 p) {
    const V3 q{std::fabs(p.x), p.y, p.z};
    Hit h;
    float d = blend(ellipsoid(q, {0, 1.722f, .000f}, {.092f, .088f, .105f}),
                    ellipsoid(q, {0, 1.668f, .062f}, {.070f, .060f, .070f}), .04f);
    d = blend(d, capsule(q, {.010f, 1.722f, .120f}, {.086f, 1.752f, .066f}, .022f), .014f); // a scowl like a ledge
    d = blend(d, capsule(q, {.040f, 1.668f, .112f}, {.088f, 1.690f, .030f}, .018f), .014f);
    d = blend(d, cone(q, {0, 1.712f, .118f}, {0, 1.664f, .140f}, .013f, .018f), .010f);
    d = carve(d, ellipsoid(q, {.043f, 1.698f, .118f}, {.026f, .0155f, .034f}, euler(0, 0, 22)), .006f);
    d = std::max(
        d, -std::max(polygon({q.x, q.y}, {{0, 1.650f}, {.044f, 1.646f}, {.066f, 1.630f}, {.060f, 1.570f}, {0, 1.560f}}),
                     .020f - q.z));
    Hit rock{d, Plate, Head};
    crust(rock, p, .55f, .34f);
    join(h, rock.d, rock.mat, Head);
    float jaw = cone(q, {.076f, 1.640f, .030f}, {.034f, 1.575f, .120f}, .028f, .026f);
    jaw = blend(jaw, ellipsoid(q, {0, 1.570f, .122f}, {.040f, .024f, .032f}), .016f);
    jaw = blend(jaw, spike(q, {0, 1.560f, .130f}, {0, 1.525f, .155f}, {0, 1.490f, .150f}, .022f), .012f);
    Hit chin{jaw, Plate, kJaw};
    crust(chin, p, .55f, .34f);
    join(h, chin.d, chin.mat, kJaw);
    join(h, ellipsoid(q, {0, 1.625f, .040f}, {.058f, .052f, .060f}), Light, Head);
    join(h, ball(q, {.043f, 1.698f, .100f}, .0155f), Light, Head);
    for (int i = 0; i < 5; ++i) {
        const float t = float(i) / 4, a = .16f + 1.0f * t, x = .058f * std::sin(a), z = .070f + .064f * std::cos(a);
        join(h,
             spike(q, {x, 1.652f - .006f * t, z}, {x * 1.03f, 1.632f, z + .010f}, {x, 1.610f + .012f * t, z + .002f},
                   .0095f),
             Glass, Head);
        join(h,
             spike(q, {x * .95f, 1.590f + .022f * t, z - .004f}, {x * 1.05f, 1.612f + .016f * t, z + .010f},
                   {x, 1.630f + .006f * t, z + .002f}, .0090f),
             Glass, kJaw);
    }
    // ---- Horns, and a crown of splinters between them ----
    const V3 a{.070f, 1.775f, .000f}, b{.235f, 1.800f, -.055f}, c{.225f, 2.015f, .045f};
    float horn = 1e9f, t = 0;
    V3 last = a;
    float radius = .038f;
    for (int i = 1; i <= 14; ++i) {
        const float u = float(i) / 14, w = 1 - u, next = mix(.038f, .0015f, std::pow(u, 1.2f));
        const V3 at = a * (w * w) + b * (2 * u * w) + c * (u * u);
        const OnLine l = onLine(q, last, at);
        const float e = (l.d - mix(radius, next, l.t)) * .96f;
        if (e < horn)
            horn = e, t = u;
        last = at, radius = next;
    }
    horn -= .0040f * std::pow(std::fabs(std::sin(t * 40)), .5f) * (1 - t);
    join(h, horn, Horn, Head);
    for (int i = 0; i < 4; ++i) {
        const float s = float(i);
        const V3 from{.018f + .012f * s, 1.795f - .004f * s, .055f - .040f * s};
        join(h,
             spike(q, from, from + V3{.004f, .035f, -.004f}, from + V3{.008f + .004f * s, .085f - .010f * s, -.024f},
                   .0145f),
             Glass, Head);
    }
    return h;
}

void move(Pose &pose, const Clip &clip, float u) {
    using motion::Beat, motion::Grasp, motion::Posture;
    static const motion::Figure figure{.size = kSize, .crouch = 0};
    motion::Biped b(pose, figure);
    const std::string_view act = clip.name;
    const float turn = kTau * u, key = u * float(clip.count - 1);
    const auto both_ = [](V3 at, V3 thumb, V3 fingers, V3 elbow) {
        return std::pair{Grasp{at, thumb, fingers, elbow},
                         Grasp{mirror(at), mirror(thumb), mirror(fingers), mirror(elbow)}};
    };
    const auto rest = both_({.385f, 1.215f, .300f}, {-.55f, .65f, .35f}, {-.10f, -.10f, .98f}, {.85f, -.35f, -.7f});
    const Posture guard{{}, {4, 0, 0}, {14, 0, 0}, {6, 0, 0}, rest.first, rest.second};
    Posture now = guard;
    float jaw = 6;
    if (act == "stand") {
        const float breath = std::sin(turn);
        now.hips = {.012f * std::sin(turn), .006f * breath, 0},
        now.chest = {14 - 2 * breath, 4 * std::sin(turn + 1), 2 * std::sin(turn)},
        now.head = {6 + 2 * breath, 9 * std::sin(turn + .5f), 0};
        now.left.at += V3{0, .020f * breath, .016f * std::sin(turn + 1)},
            now.right.at += V3{0, .020f * std::sin(turn - 1.2f), .016f * std::sin(turn + 2.2f)};
        jaw = 8 + 5 * breath;
    } else if (act == "attack") { // a throw with the right hand and one with the left
        const auto wind = [&](bool right) {
            Posture p = guard;
            const float s = right ? 1.f : -1.f;
            p.hips = {-.01f * s, .01f, -.03f}, p.pelvis = {-3, -10 * s, 0}, p.chest = {-6, -34 * s, -5 * s},
            p.head = {4, 12 * s, 0};
            const auto far =
                           both_({.300f, 1.700f, -.030f}, {-.60f, .20f, -.60f}, {-.05f, .95f, -.20f}, {1, .15f, -.2f}),
                       guardArm =
                           both_({.270f, 1.330f, .400f}, {-.55f, .75f, .2f}, {-.10f, .10f, .98f}, {.9f, -.5f, -.2f});
            (right ? p.right : p.left) = right ? far.second : far.first,
                               (right ? p.left : p.right) = right ? guardArm.first : guardArm.second;
            return p;
        };
        const auto hurl = [&](bool right) {
            Posture p = guard;
            const float s = right ? 1.f : -1.f;
            p.hips = {.01f * s, -.02f, .06f}, p.pelvis = {10, 10 * s, 0}, p.chest = {30, 30 * s, 5 * s},
            p.head = {-8, -12 * s, 0};
            const auto out = both_({.120f, 1.430f, .520f}, {-.90f, .3f, 0}, {-.05f, .10f, .99f}, {.9f, -.5f, 0}),
                       back = both_({.420f, 1.140f, .120f}, {-.5f, .5f, .6f}, {.1f, -.5f, .85f}, {.8f, -.2f, -.9f});
            (right ? p.right : p.left) = right ? out.second : out.first,
                               (right ? p.left : p.right) = right ? back.first : back.second;
            return p;
        };
        static const std::vector<Beat> beats{
            {0, guard},           {4.2f, wind(true)},   {5.6f, wind(true)}, {7, hurl(true)},      {8.6f, hurl(true)},
            {13.6f, wind(false)}, {15.4f, wind(false)}, {17, hurl(false)},  {18.6f, hurl(false)}, {22, guard}};
        now = motion::blend(beats, key);
        static const creature::Keys<1> open{
            {{0, {6}}, {4, {14}}, {7, {34}}, {10, {8}}, {14, {14}}, {17, {34}}, {20, {8}}, {22, {6}}}};
        jaw = open(key)[0];
    } else if (act == "pain") {
        Posture hurt = guard, bent = guard;
        const auto shield = both_({.190f, 1.560f, .300f}, {-.30f, .90f, -.2f}, {-.85f, .10f, .4f}, {1, -.2f, .1f});
        hurt.hips = {.02f, .01f, -.05f}, hurt.chest = {-22, 18, 8}, hurt.head = {-24, 16, -10},
        hurt.left = shield.first, hurt.right.at = {-.460f, 1.360f, .160f};
        bent.chest = {30, -10, -6}, bent.head = {18, -8, 6}, bent.hips = {0, -.03f, .02f};
        now = motion::blend({{0, guard}, {2, hurt}, {3.4f, hurt}, {6, bent}, {9, guard}}, key),
        jaw = 6 + 30 * std::sin(kPi * std::pow(u, .6f));
    } else { // it claws at the edge and goes under
        Posture roar = guard, grasp = guard, gone = guard;
        const auto up = both_({.400f, 1.750f, .100f}, {-.8f, .3f, .3f}, {.10f, .95f, .1f}, {1, 0, -.3f}),
                   cling = both_({.300f, 1.420f, .470f}, {-.9f, .3f, 0}, {.0f, -.25f, .97f}, {1, .1f, 0}),
                   under = both_({.180f, 1.640f, .260f}, {-.9f, .1f, .2f}, {.0f, .97f, .2f}, {1, .2f, 0});
        roar.hips = {0, .02f, -.03f}, roar.chest = {-20, 0, 0}, roar.head = {-30, 0, 0}, roar.left = up.first,
        roar.right = up.second;
        grasp.hips = {.03f, -.30f, .04f}, grasp.chest = {34, 12, 8}, grasp.head = {-20, 0, 0}, grasp.left = cling.first,
        grasp.right = cling.second;
        gone.hips = {.05f, -1.02f, .05f}, gone.chest = {10, 20, 10}, gone.head = {-34, 10, 0}, gone.left = under.first,
        gone.right = under.second;
        now = motion::blend({{0, guard}, {1.6f, roar}, {2.8f, roar}, {4.8f, grasp}, {8, gone}}, key), jaw = 36 - 10 * u;
    }
    motion::take(b, now);
    pose.turn[kJaw] = euler(jaw);
    b.settle();
}
} // namespace lava

// ---- The old one --------------------------------------------------------------------------------------------------
namespace elder {
constexpr int kLow = 8, kHigh = 6, kJoints = 5;
enum Bones {
    Root,
    Trunk,
    Trunk1,
    Trunk2,
    Crown,
    MawL,
    MawR,
    First,
    FirstHigh = First + kLow * kJoints,
    Count = FirstHigh + kHigh * kJoints
};

struct Arms { // the resting curves of all tentacles
    V3 low[kLow][kJoints + 1], high[kHigh][kJoints + 1];
    float lowTurn[kLow], highTurn[kHigh];
    Arms() {
        for (int i = 0; i < kLow; ++i) {
            const float a = lowTurn[i] = kTau * (float(i) + .5f) / kLow + .12f * std::sin(float(i) * 2.3f),
                        reach = 1 + .06f * std::sin(float(i) * 5);
            const V3 out{std::sin(a), 0, std::cos(a)}, side{std::cos(a), 0, -std::sin(a)};
            const float bow = i % 2 ? .22f : -.22f;
            const V2 along[]{{.62f, .95f}, {1.20f, .52f}, {1.72f, .26f}, {2.20f, .20f}, {2.62f, .24f}, {2.92f, .46f}};
            for (int k = 0; k <= kJoints; ++k)
                low[i][k] = out * (along[k].x * reach) + side * (bow * std::sin(float(k) * .9f)) + V3{0, along[k].y, 0};
        }
        for (int i = 0; i < kHigh; ++i) {
            const float a = highTurn[i] = kTau * (float(i) + .5f) / kHigh;
            const V3 out{std::sin(a), 0, std::cos(a)}, side{std::cos(a), 0, -std::sin(a)};
            const V2 along[]{{.55f, 4.55f},  {1.05f, 5.02f}, {1.42f, 5.62f},
                             {1.52f, 6.22f}, {1.32f, 6.76f}, {.92f, 7.10f}};
            for (int k = 0; k <= kJoints; ++k)
                high[i][k] = out * along[k].x + side * ((i % 2 ? .16f : -.16f) * float(k) * .5f) +
                             V3{0, along[k].y - (i % 2 ? .20f : 0.f) * float(k) / kJoints, 0};
        }
    }
};
const Arms &arms() {
    static const Arms a;
    return a;
}

Skeleton skeleton() {
    Skeleton s;
    s.add("root", -1, {}), s.add("trunk", Root, {0, .70f, 0}), s.add("trunk_1", Trunk, {0, 1.90f, 0}),
        s.add("trunk_2", Trunk1, {0, 3.10f, 0}), s.add("crown", Trunk2, {0, 4.20f, 0});
    s.add("maw_L", Trunk1, {.75f, 2.75f, .30f}), s.add("maw_R", Trunk1, {-.75f, 2.75f, .30f});
    for (int i = 0; i < kLow; ++i)
        for (int k = 0; k < kJoints; ++k)
            s.add("low_" + std::to_string(i) + "_" + std::to_string(k), k ? First + i * kJoints + k - 1 : int(Trunk),
                  arms().low[i][k]);
    for (int i = 0; i < kHigh; ++i)
        for (int k = 0; k < kJoints; ++k)
            s.add("high_" + std::to_string(i) + "_" + std::to_string(k),
                  k ? FirstHigh + i * kJoints + k - 1 : int(Crown), arms().high[i][k]);
    return s;
}

struct Near { // the closest tentacle
    float d = 1e9f, run = 0, radius = 0;
    int bone = 0;
    V3 centre{}, dir{0, 1, 0}, inward{};
};
Near tentacles(V3 p) {
    Near best;
    const auto look = [&](const V3 *joints, int first, float thick, V3 inward) {
        float run = 0;
        for (int k = 0; k < kJoints; ++k) {
            const float l = length(joints[k + 1] - joints[k]);
            const OnLine on = onLine(p, joints[k], joints[k + 1]);
            const float t = (float(k) + on.t) / kJoints, r = thick * mix(1.f, .10f, std::pow(t, .85f));
            if (on.d - r < best.d)
                best = {on.d - r,
                        run + l * on.t,
                        r,
                        first + k,
                        mix(joints[k], joints[k + 1], on.t),
                        joints[k + 1] - joints[k],
                        inward};
            run += l;
        }
    };
    if (p.y < 1.6f)
        for (int i = 0; i < kLow; ++i)
            look(arms().low[i], First + i * kJoints, .300f, {0, -1, 0});
    if (p.y > 3.9f)
        for (int i = 0; i < kHigh; ++i)
            look(arms().high[i], FirstHigh + i * kJoints, .235f,
                 V3{-std::sin(arms().highTurn[i]), .15f, -std::cos(arms().highTurn[i])});
    best.dir = normalize(best.dir);
    return best;
}

float mawEdge(V3 p) { // the outline of the mouth on the front: negative inside
    const float y = (p.y - 2.72f) / 1.30f;
    return (std::fabs(p.x) - .40f * std::sqrt(std::max(0.f, 1 - y * y)) * (1 - .12f * y)) * .8f +
           .02f * snoise(p * 6.f) + (std::fabs(y) > 1 ? .25f * (std::fabs(y) - 1) : 0);
}
struct Gaze {
    V3 at;
    float r;
};
const Gaze kEyes[]{{{.62f, 3.62f, .86f}, .150f},   {{-.58f, 3.78f, .82f}, .125f}, {{.98f, 3.02f, .62f}, .110f},
                   {{-1.00f, 3.10f, .60f}, .140f}, {{.98f, 2.16f, .74f}, .095f},  {{-1.02f, 2.26f, .72f}, .085f},
                   {{.26f, 4.22f, .78f}, .095f},   {{-.30f, 4.28f, .72f}, .075f}, {{1.18f, 2.62f, .10f}, .090f},
                   {{-1.20f, 2.62f, .06f}, .100f}};

float trunk(V3 p) {
    const V3 w = p + V3{snoise(p * 1.3f), 0, snoise(p * 1.3f + V3{5, 5, 5})} * .11f;
    float d = ellipsoid(w, {0, 2.55f, 0}, {1.12f, 1.95f, 1.02f});
    d = blend(d, cone(w, {0, .55f, 0}, {0, 1.80f, 0}, 1.02f, .88f), .35f);
    d = blend(d, ellipsoid(w, {0, 4.05f, -.05f}, {.78f, .85f, .74f}), .35f);
    return blend(d, std::max(std::hypot(p.x, p.z) - 1.10f, std::fabs(p.y - .32f) - .30f), .40f);
}

Hit body(V3 p) {
    Hit h;
    const float r = std::hypot(p.x, p.z);
    const int spine = p.y < 1.4f ? Trunk : p.y < 2.6f ? Trunk1 : p.y < 3.8f ? Trunk2 : Crown;
    join(h, trunk(p), Skin, spine);
    const Near n = tentacles(p);
    if (n.d < .5f) {
        float d = n.d;
        const V3 q = p - n.centre, in = normalize(n.inward - n.dir * dot(n.inward, n.dir)), side = cross(n.dir, in);
        const float x = dot(q, side), z = dot(q, in);
        int mat = Skin;
        if (z > 0 && n.radius > .035f) { // two rows of suckers on the inner side
            const float pitch = .17f, cell = wrap(n.run, pitch), sx = std::fabs(x) - n.radius * .42f,
                        size = std::min(.066f, n.radius * .40f);
            const float disc = std::hypot(cell, sx),
                        high = z - std::sqrt(std::max(0.f, sq(n.radius) - sq(n.radius * .42f)));
            const float cup = std::max(disc - size, std::fabs(high) - .030f);
            d = blend(d, cup, .018f);
            if (disc < size * .62f && high > -.03f)
                d += .022f * smooth(size * .62f, size * .40f, disc);
            if (disc < size)
                mat = Slime;
        }
        if (fine)
            d -= .012f * smooth(-.3f, .8f, std::cos(n.run * kTau / .11f)) *
                 smooth(.1f, -.2f, z / std::max(n.radius, .01f)); // rings of muscle on the back
        join(h, d, mat, n.bone, n.run < .7f ? .16f : .05f);
    }
    // ---- The maw ----
    if (p.z > .15f && p.y > 1.1f && p.y < 4.3f && std::fabs(p.x) < 1.1f) {
        const float edge = mawEdge(p), skin = h.d;
        h.d = blend(h.d, std::max(std::fabs(edge) - .075f, std::fabs(skin) - .10f) * .9f, .10f); // lips
        h.d = carve(h.d, std::max(edge + .02f, -skin - .62f), .05f);
        if (edge < .0f && skin < -.02f) {
            h.mat = Flesh;
            if (fine)
                h.d -= .022f * smooth(-.3f, .8f, std::cos((p.y + .12f * p.z) * kTau / .115f)); // a gullet of rings
        }
        if (skin < -.46f && edge < .05f)
            h.mat = Light;
        if (std::fabs(edge) < .22f && std::fabs(p.y - 2.72f) < 1.35f)
            h.bone = p.x > 0 ? MawL : MawR;
    }
    // ---- Eyes that open anywhere ----
    for (const Gaze &e : kEyes) {
        const V3 out = normalize(V3{e.at.x, .15f * (e.at.y - 2.6f), e.at.z}),
                 at = e.at - out * (trunk(e.at) + e.r * .25f);
        const float d = length(p - at);
        if (d > e.r * 2.4f)
            continue;
        h.d = blend(h.d, ellipsoid(p, at, {e.r * 1.45f, e.r * 1.30f, e.r * 1.35f}), .09f);
        const V3 k = Placed{at, frameOf({0, 1, 0}, out)}(p);
        h.d = carve(h.d,
                    std::max(std::fabs(k.y) - e.r * .74f * std::sqrt(std::max(0.f, 1 - sq(k.x / (e.r * 1.3f)))), -k.z),
                    .02f);
        join(h, d - e.r * 1.12f, Eye, spine);
    }
    h.d = std::max(h.d, .001f - p.y);
    if (fine && (h.mat == Skin)) {
        h.d -= .020f * sq(ridge(p * 2.6f, 3)) + .012f * fbm(p * 5.f);
        const Cells c = cells(p * 4.2f);
        h.d -= .030f * smooth(.30f, .06f, c.nearest) * (c.id > .55f) * smooth(1.6f, .9f, r); // warts
    }
    return h;
}

Hit iron(V3 p) { // teeth, and what an earlier age drove into it to hold it here
    Hit h;
    const float side = p.x < 0 ? -1.f : 1.f;
    const V3 q{std::fabs(p.x), p.y, p.z};
    for (int i = 0; i < 11; ++i) {
        const float t = float(i) / 10, y = mix(1.56f, 3.88f, t), v = (y - 2.72f) / 1.30f,
                    w = .40f * std::sqrt(std::max(0.f, 1 - v * v)) * (1 - .12f * v);
        const float size = (.30f + .16f * std::sin(kPi * t)) * (i % 2 ? .72f : 1.f);
        const float z = .92f - .16f * v * v;
        const V3 from{w + .07f, y, z - .08f};
        if (length(q - from) > .75f) {
            join(h, length(q - from) - .55f, Tooth, side > 0 ? MawL : MawR);
            continue;
        }
        join(h, spike(q, from, from + V3{-.02f, -.02f * v, .16f}, from + V3{-size, -.05f * v, .10f}, .080f, .005f, 10),
             Tooth, side > 0 ? MawL : MawR);
        if (i % 2) {
            const V3 deep{w + .02f, y + .09f, z - .34f};
            join(h, spike(q, deep, deep + V3{-.06f, 0, .06f}, deep + V3{-size * .75f, 0, .04f}, .058f, .004f, 8), Tooth,
                 side > 0 ? MawL : MawR);
        }
    }
    // Rods through the trunk, a broken ring and chains.
    const struct {
        V3 a, b;
        int bone;
    } rods[]{{{-1.55f, 1.55f, -.35f}, {1.35f, 1.25f, -.75f}, Trunk1},
             {{-1.10f, 3.55f, -.85f}, {1.45f, 3.95f, -.25f}, Trunk2},
             {{.55f, 4.95f, -.95f}, {-.35f, 3.55f, .20f}, Trunk2}};
    for (const auto &r : rods) {
        const OnLine l = onLine(p, r.a, r.b);
        if (l.d > .4f) {
            join(h, l.d - .1f, Steel, r.bone);
            continue;
        }
        const float len = length(r.b - r.a), along = l.t * len;
        float d = l.d - .055f;
        d = groove(d, wrap(along, .14f), .010f, .012f);
        join(h, d, Steel, r.bone);
        for (const float end : {.0f, 1.f})
            join(h, std::max(l.d - .110f, std::fabs(along - mix(.05f, len - .05f, end)) - .045f), Steel, r.bone);
    }
    { // the ring around the waist
        const float a = std::atan2(p.x, p.z), y = p.y - 1.30f - .10f * std::sin(a + 1),
                    ring = std::hypot(p.x, p.z) - 1.13f - .05f * std::cos(a * 2);
        float d = chamferBoth(std::fabs(ring) - .045f, std::fabs(y) - .120f, .02f);
        d = groove(d, std::fabs(y) - .075f, .008f, .014f);
        const float cell = wrap(a, kTau / 14) * 1.15f;
        if (fine)
            d = std::min(d, std::max(std::hypot(cell, y) - .034f, ring - .070f));
        d = std::max(d, .30f - std::fabs(a)); // torn open at the front
        join(h, d, Steel, Trunk);
        const V3 k{cell, y + .19f, ring - .02f}; // links hang from it
        const int link = int(std::lround(a / (kTau / 14)));
        if (link % 3 == 0)
            for (int i = 0; i < 4; ++i) {
                const V3 c = k + V3{0, .125f * float(i), 0}, r = i % 2 ? V3{c.y, c.x, c.z} : V3{c.y, c.z, c.x};
                join(h, std::hypot(std::hypot(std::max(std::fabs(r.x) - .040f, 0.f), r.y) - .046f, r.z) - .0165f, Steel,
                     Trunk);
            }
    }
    return h;
}

void move(Pose &p, const Clip &clip, float u) {
    using creature::Keys;
    const std::string_view act = clip.name;
    const float turn = kTau * u, key = u * float(clip.count - 1);
    // sway of the trunk, bend, opening of the maw, how far the upper tentacles spread and lash, slackness
    float pitch = 0, yaw = 0, roll = 0, open = 8, spread = 0, lash = 0, limp = 0, tall = 1, writhe = 1;
    if (act == "stand") {
        pitch = 2.5f * std::sin(turn), yaw = 5 * std::sin(turn + 1), roll = 2.5f * std::cos(turn),
        open = 7 + 5 * std::sin(turn - .8f), tall = 1 + .012f * std::sin(turn);
    } else if (act == "attack") { // it swells, gapes and spits twice
        static const Keys<5> k{{{0, {0, 8, 0, 0, 1}},
                                {2.8f, {-9, -4, 26, -22, 1.04f}},
                                {4.2f, {-11, 4, 30, -28, 1.06f}},
                                {5, {13, 34, -18, 34, .97f}},
                                {6.6f, {7, 22, -8, 16, .99f}},
                                {8.8f, {-9, -2, 26, -22, 1.04f}},
                                {10.2f, {-11, 4, 30, -28, 1.06f}},
                                {11, {13, 34, -18, 34, .97f}},
                                {12.6f, {6, 18, -6, 12, 1}},
                                {14, {0, 8, 0, 0, 1}}}};
        const auto v = k(key);
        pitch = v[0], open = v[1], spread = v[2], lash = v[3], tall = v[4], writhe = 1.3f;
    } else if (act == "pain") {
        const float hit = std::sin(kPi * std::pow(u, .55f));
        pitch = -13 * hit, yaw = 18 * hit, roll = 9 * hit, open = 8 + 24 * hit, spread = -26 * hit, lash = -18 * hit,
        writhe = 1 + 1.5f * hit;
    } else { // convulsions, then the trunk folds
        static const Keys<7> k{{{0, {0, 0, 0, 10, 0, 0, 1}},
                                {.12f, {-15, 20, 8, 36, 30, 0, 1.05f}},
                                {.26f, {12, -22, -10, 8, -20, .05f, .98f}},
                                {.42f, {-10, 14, 12, 32, 30, .15f, 1}},
                                {.66f, {26, 4, 16, 22, 8, .6f, .84f}},
                                {.86f, {42, 6, 22, 14, 4, 1, .66f}},
                                {1, {41, 6, 21, 15, 4, 1, .67f}}}};
        const auto v = k(u);
        pitch = v[0], yaw = v[1], roll = v[2], open = v[3], spread = v[4], limp = v[5], tall = v[6],
        writhe = 1 + 1.6f * smooth(0, .12f, u) * (1 - limp) - .9f * limp;
    }
    p.turn[Trunk] = euler(pitch * .16f, yaw * .2f, roll * .16f),
    p.turn[Trunk1] = euler(pitch * .24f, yaw * .3f, roll * .24f),
    p.turn[Trunk2] = euler(pitch * .32f, yaw * .3f, roll * .32f),
    p.turn[Crown] = euler(pitch * .28f, yaw * .2f, roll * .28f);
    for (const int b : {Trunk1, Trunk2, Crown})
        p.shift[std::size_t(b)] = {0, 1.2f * (tall - 1), 0};
    const float girth = 1 + .5f * (1 - tall);
    for (const int b : {Trunk, Trunk1, Trunk2})
        p.scale[std::size_t(b)] = {girth, 1, girth};
    p.turn[MawL] = euler(0, open), p.turn[MawR] = euler(0, -open);
    for (int i = 0; i < kLow; ++i) {
        const float a = arms().lowTurn[i], own = float(i) * 1.7f;
        const Quat face = euler(0, a * 180 / kPi);
        for (int k = 0; k < kJoints; ++k) {
            const float s = float(k), wave = std::sin(turn - .8f * s + own) * writhe,
                        side = std::sin(turn * (i % 2 ? 1.f : 2.f) - .9f * s + own * 2) * writhe;
            const float lift =
                act == "attack" ? -7 * lash / 34 * (k < 2) * (i % 2 ? 1.f : .2f) : 0; // some of them slap the floor
            const Quat bend =
                euler((k ? 3.2f : 1.2f) * wave - (k > 2 ? 5.f : 0.f) * (1 - limp) * std::max(0.f, wave) + lift,
                      (3 + 2.6f * s) * side, 0);
            p.turn[std::size_t(First + i * kJoints + k)] = face * bend * conj(face);
        }
    }
    for (int i = 0; i < kHigh; ++i) {
        const float a = arms().highTurn[i], own = float(i) * 2.1f, front = std::cos(a);
        const Quat face = euler(0, a * 180 / kPi);
        for (int k = 0; k < kJoints; ++k) {
            const float s = float(k), wave = std::sin(turn - .75f * s + own) * writhe,
                        side = std::sin(turn - .85f * s + own * 1.4f + 1) * writhe;
            // `spread` opens the crown, `lash` throws the front arms forward and the rear ones over the top.
            const float out =
                5 * wave + spread * (k ? .22f : .5f) + lash * (front > 0 ? .34f : -.34f) + 34 * limp * (k ? .5f : 1.f);
            const Quat bend = euler(out, 0, 6 * side);
            p.turn[std::size_t(FirstHigh + i * kJoints + k)] = face * bend * conj(face);
        }
    }
}
} // namespace elder

} // namespace

Character chthon() {
    using lava::kSize, lava::kSink;
    Character c;
    c.file = "boss.mdl";
    c.rig = lava::skeleton();
    const auto field = [](Hit (*of)(V3)) {
        return [of](V3 p) {
            Hit h = of(p * (1 / kSize) + V3{0, kSink, 0});
            h.d *= kSize;
            return h;
        };
    };
    const auto box_ = [](V3 lo, V3 hi) {
        return Bounds{(lo - V3{0, kSink, 0}) * kSize, (hi - V3{0, kSink, 0}) * kSize};
    };
    c.layers = {{.name = "body",
                 .field = field(lava::body),
                 .box = box_({-.70f, .925f, -.37f}, {.70f, 1.69f, .37f}),
                 .cell = .034f,
                 .triangles = 9000,
                 .share = 1,
                 .soft = .24f},
                {.name = "shards",
                 .field = field(lava::shards),
                 .box = box_({-.90f, .74f, -.27f}, {.90f, 1.78f, .30f}),
                 .cell = .024f,
                 .triangles = 5600,
                 .share = .95f,
                 .soft = 0},
                {.name = "head",
                 .field = field(lava::head),
                 .box = box_({-.27f, 1.48f, -.14f}, {.27f, 2.04f, .20f}),
                 .cell = .019f,
                 .triangles = 7500,
                 .share = 1.5f,
                 .soft = .01f}};
    c.paint = [](const Spot &s) {
        const V3 q = s.p * (1 / kSize) + V3{0, kSink, 0};
        const float grunge = fbm(q * 9.f), blotch = fbm(q * 34.f, 3);
        if (s.mat == Light) {
            const float heat = clamp01(.35f + .9f * (noise(q * 21.f) - .3f) + .4f * noise(q * 60.f));
            Paint m{mix(hex(0xb81a02), hex(0xffa22a), heat), .5f, 0, .42f + .50f * heat};
            const float skin = smooth(.60f, .75f, blotch); // a skin of slag drifts on the melt
            m.color = mix(m.color, hex(0x1a0d08), .7f * skin), m.glow *= 1 - .75f * skin;
            return m;
        }
        if (s.mat == Glass) { // obsidian
            Paint m{mix(V3{.006f, .005f, .006f}, V3{.040f, .030f, .034f}, grunge), .10f + .16f * blotch};
            m.color = mix(m.color, V3{.10f, .08f, .08f}, .5f * smooth(.1f, .5f, s.curve));
            return m;
        }
        if (s.mat == Horn) {
            Paint m{mix(hex(0x1d1512), hex(0x6e5644), clamp01(grunge + .35f * s.curve)), .45f + .2f * blotch};
            m.color = mix(m.color, hex(0x0c0808), smooth(1.90f, 2.0f, q.y));
            return m;
        }
        Paint m{mix(hex(0x1c1613), hex(0x51443a), clamp01(.15f + .9f * grunge)), .82f + .12f * (blotch - .5f)};
        m.color = mix(m.color, hex(0x7d7266),
                      .55f * smooth(.35f, .9f, s.n.y) * smooth(.40f, .60f, blotch)); // ash settles on ledges
        m.color = mix(m.color, hex(0x877868), .4f * smooth(.10f, .5f, s.curve));
        // Rock next to a crack is still hot.
        const float gap = lava::plates(q),
                    hot = smooth(.024f, .004f, gap) * smooth(.36f, .60f, noise(q * 4.f + V3{1, 5, 2}));
        m.color = mix(m.color, hex(0x8c1a04), .85f * hot), m.glow = .30f * sq(hot);
        return m;
    };
    c.relief = [](V3 p, V3 n, int mat) {
        return mat == Glass ? .0010f * fbm(p * 6.f, 2)
                            : relief(p * .25f, n, mat == Plate ? int(Steel) : mat) * 5.f + .004f * fbm(p * 9.f, 3);
    };
    c.animate = lava::move;
    c.clips = {{"stand", 17, 12, true}, {"attack", 57, 23, false}, {"pain", 80, 10, false}, {"death", 48, 9, false}};
    c.frames = 90;
    return c;
}

Character oldone() {
    Character c;
    c.file = "oldone.mdl";
    c.rig = elder::skeleton();
    c.layers = {{.name = "body",
                 .field = elder::body,
                 .box = {{-3.15f, 0, -3.15f}, {3.15f, 7.2f, 3.15f}},
                 .cell = .036f,
                 .triangles = 15000,
                 .share = 1,
                 .soft = .30f},
                {.name = "iron",
                 .field = elder::iron,
                 .box = {{-1.75f, .55f, -1.40f}, {1.75f, 5.1f, 1.30f}},
                 .cell = .022f,
                 .triangles = 4600,
                 .share = 1,
                 .soft = 0}};
    const Scheme scheme{.light = hex(0xffa030),
                        .skin = hex(0x6c5a54),
                        .mottle = hex(0x2c1c2a),
                        .flesh = hex(0x7a2420),
                        .steel = hex(0x5a5450),
                        .wear = 1,
                        .dirt = 1.5f,
                        .wet = 1,
                        .vein = .7f};
    c.paint = [scheme](const Spot &s) {
        Spot t = s;
        t.p = s.p * .22f;
        Paint m = paint(t, scheme);
        const float grunge = fbm(s.p * 1.7f), blotch = fbm(s.p * 5.f, 3);
        if (s.mat == Skin) {
            m.color = mix(m.color, m.color * V3{.42f, .40f, .52f}, .8f * smooth(-.1f, .8f, s.n.y));
            const Cells k = cells(s.p * 4.2f);
            m.color = mix(m.color, hex(0xa8805c), .6f * smooth(.30f, .10f, k.nearest) * (k.id > .55f));
            m.color = mix(m.color, hex(0x1c1418), .6f * smooth(.55f, .70f, grunge));
            m.rough = .20f + .30f * blotch;
        }
        if (s.mat == Slime)
            m.color = mix(hex(0x8a6a62), hex(0xc8a08c), blotch) * mix(.35f, 1.f, s.ao), m.rough = .22f;
        if (s.mat == Eye) {
            for (const auto &e : elder::kEyes) {
                const V3 out = normalize(V3{e.at.x, .15f * (e.at.y - 2.6f), e.at.z}),
                         at = e.at - out * (elder::trunk(e.at) + e.r * .25f);
                if (length(s.p - at) > e.r * 1.3f)
                    continue;
                const V3 k = Placed{at, frameOf({0, 1, 0}, out)}(s.p) * (1 / e.r);
                const float slit = std::max(std::fabs(k.x) / .20f, 0.f) + sq(k.y / .62f), iris = std::hypot(k.x, k.y);
                m = {mix(hex(0xffb428), hex(0xb83a08), smooth(.25f, .62f, iris)) *
                         (.6f + .8f * noise(V3{std::atan2(k.x, k.y) * 9, iris * 3, e.r * 90})),
                     .05f, 0, .38f};
                m.color = mix(m.color, hex(0xb8a48c), smooth(.60f, .68f, iris)), m.glow *= 1 - smooth(.60f, .68f, iris);
                if (slit < 1)
                    m = {{.004f, .003f, .003f}, .05f};
            }
        }
        if (s.mat == Light) {
            const float heat = fbm(s.p * V3{4, 7, 4}, 3);
            m.color = mix(hex(0x7a1404), hex(0xff9430), smooth(.32f, .68f, heat)),
            m.glow = .12f + .60f * smooth(.36f, .70f, heat);
        }
        if (s.mat == Flesh)
            m.color = mix(m.color, hex(0xff6a18), .35f * smooth(.75f, .45f, s.p.z)),
            m.glow = .16f * smooth(.70f, .40f, s.p.z), m.rough = .16f;
        return m;
    };
    c.relief = [](V3 p, V3 n, int mat) { return relief(p * .22f, n, mat) * 4.f; };
    c.animate = elder::move;
    c.clips = {{"stand", 0, 24, true}, {"attack", 67, 15, false}, {"pain", 82, 8, false}, {"death", 54, 13, false}};
    c.frames = 90;
    return c;
}
