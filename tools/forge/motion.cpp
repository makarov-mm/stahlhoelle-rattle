#include "motion.h"

#include <string_view>
#include <type_traits>

namespace motion {
using namespace human;

namespace {
// Directions of the right hand in the bind pose.
const V3 kThumbR = mirror(-rotate(kHandTurn, {1, 0, 0})), kFingersR = mirror(rotate(kHandTurn, {0, 1, 0})),
         kPalmR = mirror(rotate(kHandTurn, {0, 0, 1}));
const Quat kRight = fromAxes(kThumbR, kFingersR, kPalmR);
Quat handFor(int side, const Grip &g) { // the turn from the bind pose that closes the hand around the grip
    return side ? fromAxes(g.thumb, g.fingers, g.palm) * conj(kRight)
                : fromAxes(-g.thumb, g.fingers, g.palm) * conj(kHandTurn);
}
V3 wristFor(const Grip &g, float size) { return g.at - g.fingers * (.088f * size) - g.palm * (.034f * size); }
V3 sided(V3 v, int side) { return side ? mirror(v) : v; }
} // namespace

Grip cradle(V3 at) {
    const V3 fingers = normalize(V3{-.80f, .26f, .54f}), up{.22f, .97f, .05f},
             palm = normalize(up - fingers * dot(up, fingers));
    return {at, cross(palm, fingers), fingers, palm};
}

void Biped::hips(V3 offset, Quat turn) {
    p.shift[Pelvis] = offset + V3{0, -f.crouch * f.size, 0};
    p.turn[Pelvis] = turn;
}
void Biped::spine(Quat bend) {
    const Quat none;
    p.turn[Spine] = slerp(none, bend, .36f), p.turn[Ribs] = slerp(none, bend, .36f),
    p.turn[Chest] = slerp(none, bend, .28f);
}
void Biped::chest(Quat world) { spine(conj(p.worldTurn(Pelvis)) * world); }
void Biped::look(Quat world) {
    const Quat q = conj(p.worldTurn(Chest)) * world;
    p.turn[Neck] = slerp({}, q, .45f), p.turn[Head] = conj(p.turn[Neck]) * q;
}
void Biped::foot(int side, const Foot &t, V3 knee) {
    const V3 pole = rotate(euler(0, t.yaw), knee);
    p.reach(Thigh + side, Shin + side, human::Foot + side, t.ankle, pole, sided(kKneePole, side));
    p.face(human::Foot + side, euler(0, t.yaw) * euler(t.pitch));
    p.turn[Toe + side] = euler(-t.toe);
}
void Biped::wrist(int side, V3 at, V3 elbow, Quat hand) {
    // The collarbone follows a raised or reaching arm.
    const V3 to = rotate(conj(p.worldTurn(Chest)), at - p.at(Arm + side)),
             rest = sided(normalize(kWrist - kShoulder), side);
    p.turn[Collar + side] = slerp({}, turn(rest, to), .16f);
    p.reach(Arm + side, Fore + side, Hand + side, at, elbow, sided(kElbowPole, side));
    p.face(Hand + side, hand);
}
void Biped::hold(int side, Quat weapon, V3 at, const Grip &g, V3 elbow) {
    wrist(side, at + rotate(weapon, wristFor(g, f.size)), elbow, weapon * handFor(side, g));
}
void Biped::weapon(Quat turn, V3 at) { p.turn[Weapon] = turn, p.shift[Weapon] = at; }
void Biped::weaponInHand(const Grip &g) {
    const Quat q = p.worldTurn(HandR) * conj(handFor(1, g));
    weapon(q, p.at(HandR) - rotate(q, wristFor(g, f.size)));
}
void Biped::settle() {
    for (int side = 0; side < 2; ++side) {
        const Quat none;
        // Half of the roll of the hand is taken up by the forearm.
        const Quat q = p.turn[Hand + side];
        const V3 axis = sided(normalize(kWrist - kElbow), side);
        const float along = dot({q.x, q.y, q.z}, axis);
        p.turn[Twist + side] =
            slerp(none, normalize(Quat{axis.x * along, axis.y * along, axis.z * along, q.w + 1e-6f}), .55f);
        p.turn[Pad + side] = slerp(none, conj(p.worldTurn(Chest)) * p.worldTurn(Arm + side), .52f);
        p.turn[Knee + side] = slerp(none, p.turn[Shin + side], .5f);
    }
}

Gait gait(const Figure &f, float speed, float seconds, bool running) {
    const float planted = running ? .36f : .60f;
    Gait g{speed * seconds * planted, planted,
           running ? .20f : .085f,    running ? .030f : .016f,
           running ? .012f : .024f,   running ? 9.f : 6.f,
           running ? 13.f : 4.f,      running};
    g.lift *= f.size, g.bounce *= f.size, g.sway *= f.size * f.weight;
    return g;
}

Foot step(const Figure &f, const Gait &g, float phase, int side) {
    phase -= std::floor(phase);
    const float sign = side ? -1.f : 1.f, reach = g.stride * .5f, x = sign * (g.running ? .075f : .105f) * f.size,
                rest = kAnkle.y * f.size, sole = .145f * f.size;
    Foot out;
    out.yaw = sign * 6;
    if (phase < g.planted) {
        const float u = phase / g.planted;
        const float strike = 1 - smooth(0, .22f, u), push = smooth(g.running ? .45f : .58f, 1, u);
        out.pitch = push * (g.running ? 48.f : 36.f) - strike * (g.running ? 6.f : 16.f),
        out.toe = push * (g.running ? 40.f : 32.f);
        // The heel rises about the ball of the foot, which keeps travelling with the floor.
        const float a = out.pitch * kPi / 180, up = std::max(0.f, a);
        out.ankle = {x, rest + sole * std::sin(up) + (a < 0 ? .045f * f.size * std::sin(-a) : 0),
                     reach * (1 - 2 * u) + sole * (1 - std::cos(up)) * .6f};
        return out;
    }
    const float w = (phase - g.planted) / (1 - g.planted), e = w * w * (3 - 2 * w), back = -reach + sole * .15f,
                slip = -2 * reach / g.planted * (1 - g.planted);
    // Hermite curve that leaves and meets the floor at the speed of the floor.
    const float z = back * (1 - e) + reach * e + slip * .55f * (w * (1 - w) * (1 - w) - w * w * (1 - w));
    const float rise = std::sin(kPi * std::pow(w, g.running ? .72f : .80f));
    const float from = g.running ? 48.f : 36.f, to = g.running ? -6.f : -16.f;
    out.pitch = w < .3f ? mix(from, g.running ? 62.f : 40.f, ease(w / .3f))
                        : mix(g.running ? 62.f : 40.f, to, ease((w - .3f) / .7f));
    out.toe = mix(g.running ? 40.f : 32.f, 0, ease(w * 3)) * (w < .34f);
    out.ankle = {x * mix(1, 1.15f, rise),
                 rest + g.lift * rise + sole * std::sin(from * kPi / 180) * sq(1 - w) * (1 - w), z};
    return out;
}

void stride(Biped &b, const Gait &g, float phase) {
    const float a = kTau * (phase - g.planted * .5f), beat = std::cos(2 * a), size = b.f.size;
    const float height = g.running ? -g.bounce * beat * 1.0f - .035f * size : g.bounce * beat - .012f * size;
    b.hips({g.sway * std::cos(a), height, 0},
           euler(g.lean * .55f, -g.twist * std::cos(kTau * phase), 2.6f * std::cos(a)));
    for (int side = 0; side < 2; ++side)
        b.foot(side, step(b.f, g, phase + .5f * float(side), side));
}

void plant(Biped &b, float breath) {
    const float s = b.f.size;
    b.hips({0, -.030f * s + .004f * s * breath, -.01f * s}, euler(3, -14));
    b.foot(0, {{b.f.stance * s, kAnkle.y * s, b.f.stagger * s}, 6, 0, 0}, {.10f, 0, 1});
    b.foot(1, {{-b.f.stance * s, kAnkle.y * s, -b.f.stagger * s}, -34, 0, 0}, {-.05f, 0, 1});
}

// ---- Falling --------------------------------------------------------------------------------------------------
namespace {
struct Key {
    float t;
    V3 hips; // position of the pelvis, unscaled
    Quat turn, back, head;
    V3 foot[2], knee[2], hand[2], elbow[2];
    float point[2]; // degrees the toes point away from the shin
    Quat palm[2];
};
template <typename T> T between(const T &a, const T &b, float t) {
    if constexpr (std::is_same_v<T, Quat>)
        return slerp(a, b, t);
    else
        return a + (b - a) * t;
}
} // namespace

void fall(Biped &b, Fall how, float u, float girth) {
    const float g = .115f * girth; // the hips of a body lying on the floor
    std::vector<Key> keys;
    switch (how) {
    case Fall::Back:
        keys = {{0,
                 {0, .90f, 0},
                 euler(0, -14),
                 euler(4, 10),
                 euler(4),
                 {{.15f, .088f, .13f}, {-.15f, .088f, -.13f}},
                 {{.1f, 0, 1}, {-.4f, 0, 1}},
                 {{.16f, 1.12f, .42f}, {-.16f, 1.06f, .30f}},
                 {{.5f, -1, -.2f}, {-.6f, -1, -.5f}},
                 {0, 0},
                 {{}, {}}},
                {.20f,
                 {.02f, .82f, -.10f},
                 euler(-14, -20, 4),
                 euler(-24, 14),
                 euler(22),
                 {{.15f, .088f, .17f}, {-.16f, .10f, -.16f}},
                 {{.3f, 0, 1}, {-.4f, .1f, 1}},
                 {{.46f, 1.28f, .34f}, {-.44f, 1.20f, .26f}},
                 {{.6f, -1, -.4f}, {-.6f, -1, -.4f}},
                 {0, 0},
                 {euler(-20, 30), euler(-20, -30)}},
                {.45f,
                 {.03f, .46f, -.34f},
                 euler(-46, -12, 6),
                 euler(-14, 6),
                 euler(30),
                 {{.17f, .10f, .24f}, {-.18f, .10f, .02f}},
                 {{.4f, .5f, 1}, {-.5f, .5f, 1}},
                 {{.62f, .92f, .02f}, {-.60f, .84f, -.06f}},
                 {{.4f, -1, -.4f}, {-.4f, -1, -.4f}},
                 {-8, 0},
                 {euler(-50, 40), euler(-50, -40)}},
                {.66f,
                 {.02f, g + .03f, -.44f},
                 euler(-80, -6, 4),
                 euler(-6, 4),
                 euler(16, 10),
                 {{.20f, .12f, .36f}, {-.24f, .10f, .24f}},
                 {{.7f, 1, .4f}, {-.8f, .8f, .4f}},
                 {{.70f, .24f, -.58f}, {-.72f, .26f, -.66f}},
                 {{.3f, .1f, 1}, {-.3f, .1f, 1}},
                 {14, 16},
                 {euler(-80, 60), euler(-80, -60)}},
                {.76f,
                 {.02f, g + .012f, -.44f},
                 euler(-88, -4, 3),
                 euler(5, 3),
                 euler(-6, 24),
                 {{.20f, .13f, .40f}, {-.25f, .085f, .36f}},
                 {{.8f, 1, .3f}, {-1, .5f, .3f}},
                 {{.71f, .11f, -.60f}, {-.73f, .10f, -.70f}},
                 {{.3f, .1f, 1}, {-.3f, .1f, 1}},
                 {22, 30},
                 {euler(-88, 65), euler(-88, -65)}},
                {1,
                 {.02f, g, -.44f},
                 euler(-90, -4, 3),
                 euler(2, 4),
                 euler(4, 46),
                 {{.23f, .088f, .42f}, {-.27f, .075f, .42f}},
                 {{1, .45f, .2f}, {-1, .22f, .2f}},
                 {{.71f, .070f, -.60f}, {-.73f, .066f, -.70f}},
                 {{.3f, .1f, 1}, {-.3f, .1f, 1}},
                 {30, 34},
                 {euler(-90, 65), euler(-90, -65)}}};
        break;
    case Fall::Front:
        keys = {{0,
                 {0, .90f, 0},
                 euler(0, -14),
                 euler(4, 10),
                 euler(4),
                 {{.15f, .088f, .13f}, {-.15f, .088f, -.13f}},
                 {{.1f, 0, 1}, {-.4f, 0, 1}},
                 {{.16f, 1.12f, .42f}, {-.16f, 1.06f, .30f}},
                 {{.5f, -1, -.2f}, {-.6f, -1, -.5f}},
                 {0, 0},
                 {{}, {}}},
                {.18f,
                 {.01f, .80f, -.03f},
                 euler(4, -10, -4),
                 euler(26, 10),
                 euler(22),
                 {{.15f, .088f, .13f}, {-.15f, .10f, -.15f}},
                 {{.2f, 0, 1}, {-.3f, 0, 1}},
                 {{.22f, .98f, .30f}, {-.20f, .96f, .30f}},
                 {{.8f, -.4f, -.4f}, {-.8f, -.4f, -.4f}},
                 {0, 6},
                 {{}, {}}},
                {.42f,
                 {.02f, .50f, .10f},
                 euler(18, -4, -5),
                 euler(26, 6),
                 euler(10),
                 {{.16f, .12f, -.26f}, {-.17f, .12f, -.34f}},
                 {{.2f, -.6f, 1}, {-.2f, -.6f, 1}},
                 {{.30f, .74f, .52f}, {-.30f, .70f, .50f}},
                 {{.9f, .1f, -.3f}, {-.9f, .1f, -.3f}},
                 {40, 48},
                 {euler(20, 0), euler(20, 0)}},
                {.64f,
                 {.02f, .24f, .28f},
                 euler(66, 2, -4),
                 euler(8, 4),
                 euler(-24),
                 {{.17f, .08f, -.42f}, {-.19f, .09f, -.52f}},
                 {{.3f, -1, .2f}, {-.4f, -1, .2f}},
                 {{.40f, .14f, .94f}, {-.36f, .16f, .98f}},
                 {{1, .5f, -.3f}, {-1, .5f, -.3f}},
                 {58, 62},
                 {euler(76, 0), euler(76, 0)}},
                {.78f,
                 {.02f, g + .015f, .30f},
                 euler(87, 3, -3),
                 euler(-3, 3),
                 euler(4, 30),
                 {{.20f, .062f, -.52f}, {-.24f, .062f, -.54f}},
                 {{.9f, -.5f, 0}, {-.7f, -1, 0}},
                 {{.42f, .060f, 1.02f}, {-.52f, .058f, .74f}},
                 {{1, .25f, -.3f}, {-1, .25f, .2f}},
                 {64, 66},
                 {euler(88, 10), euler(88, -30)}},
                {1,
                 {.02f, g, .30f},
                 euler(90, 3, -3),
                 euler(-2, 3),
                 euler(2, 58),
                 {{.23f, .058f, -.52f}, {-.26f, .058f, -.52f}},
                 {{1, -.4f, 0}, {-.9f, -.7f, 0}},
                 {{.42f, .050f, 1.02f}, {-.54f, .050f, .72f}},
                 {{1, .2f, -.3f}, {-1, .2f, .2f}},
                 {66, 68},
                 {euler(90, 10), euler(90, -30)}}};
        break;
    case Fall::Side:
        keys = {{0,
                 {0, .90f, 0},
                 euler(0, -14),
                 euler(4, 10),
                 euler(4),
                 {{.15f, .088f, .13f}, {-.15f, .088f, -.13f}},
                 {{.1f, 0, 1}, {-.4f, 0, 1}},
                 {{.16f, 1.12f, .42f}, {-.16f, 1.06f, .30f}},
                 {{.5f, -1, -.2f}, {-.6f, -1, -.5f}},
                 {0, 0},
                 {{}, {}}},
                {.20f,
                 {-.05f, .80f, -.04f},
                 euler(6, -30, 10),
                 euler(20, -20, 10),
                 euler(16),
                 {{.15f, .088f, .13f}, {-.17f, .088f, -.13f}},
                 {{.2f, 0, 1}, {-.4f, 0, 1}},
                 {{.10f, 1.00f, .26f}, {-.40f, .98f, .16f}},
                 {{.8f, -.6f, 0}, {-.8f, -.6f, -.3f}},
                 {0, 0},
                 {{}, {}}},
                {.45f,
                 {-.16f, .48f, -.02f},
                 euler(14, -46, 24),
                 euler(20, -16, 12),
                 euler(8),
                 {{.16f, .10f, .12f}, {-.20f, .10f, -.26f}},
                 {{-.2f, .2f, 1}, {-.8f, 0, 1}},
                 {{-.02f, .70f, .34f}, {-.62f, .60f, .22f}},
                 {{.8f, -.2f, .2f}, {-.6f, -.2f, -.6f}},
                 {10, 30},
                 {euler(10, -20), euler(30, -20)}},
                {.68f,
                 {-.30f, .20f, 0},
                 euler(8, -40, 74),
                 euler(16, -4, 8),
                 euler(4, 0, -16),
                 {{.14f, .16f, .20f}, {-.06f, .075f, -.16f}},
                 {{-.3f, .3f, 1}, {-.6f, .1f, 1}},
                 {{-.54f, .22f, .46f}, {-.96f, .16f, .42f}},
                 {{.2f, .6f, .6f}, {-.2f, .1f, -1}},
                 {26, 34},
                 {euler(70, -60), euler(80, -60)}},
                {.80f,
                 {-.30f, .165f * girth, 0},
                 euler(4, -38, 90),
                 euler(10, 0, -4),
                 euler(6, 0, 8),
                 {{.18f, .13f, .24f}, {-.02f, .070f, -.12f}},
                 {{-.3f, .2f, 1}, {-.5f, .1f, 1}},
                 {{-.58f, .080f, .46f}, {-1.00f, .060f, .40f}},
                 {{.2f, .7f, .5f}, {-.2f, .1f, -1}},
                 {34, 36},
                 {euler(88, -60), euler(88, -60)}},
                {1,
                 {-.30f, .155f * girth, 0},
                 euler(8, -38, 96),
                 euler(12, 0, -2),
                 euler(8, -10, 12),
                 {{.20f, .075f, .28f}, {-.02f, .062f, -.10f}},
                 {{-.2f, .15f, 1}, {-.5f, .1f, 1}},
                 {{-.58f, .056f, .46f}, {-1.00f, .050f, .40f}},
                 {{.2f, .7f, .5f}, {-.2f, .1f, -1}},
                 {38, 38},
                 {euler(90, -60), euler(90, -60)}}};
        break;
    }
    std::size_t i = 0;
    while (i + 2 < keys.size() && u > keys[i + 1].t)
        ++i;
    const Key &a = keys[i], &c = keys[i + 1];
    const float raw = clamp01((u - a.t) / (c.t - a.t));
    // Speed gathers until the floor stops it.
    const float t = i == 0 ? ease(raw) : i + 2 < keys.size() && c.t < .7f ? mix(raw, raw * raw, .35f) : 1 - sq(1 - raw);
    const float s = b.f.size;
    const auto at = [&](auto Key::*m) { return between(a.*m, c.*m, t); };
    b.p.shift[Pelvis] = at(&Key::hips) * s - b.p.rig.head(Pelvis);
    b.p.turn[Pelvis] = at(&Key::turn);
    b.spine(at(&Key::back));
    b.p.turn[Neck] = slerp({}, at(&Key::head), .45f), b.p.turn[Head] = conj(b.p.turn[Neck]) * at(&Key::head);
    for (int side = 0; side < 2; ++side) {
        const auto get = [&](auto(&x)[2], auto(&y)[2]) { return between(x[side], y[side], t); };
        const V3 ankle = get(a.foot, c.foot) * s;
        b.p.reach(Thigh + side, Shin + side, human::Foot + side, ankle, get(a.knee, c.knee), sided(kKneePole, side));
        const float flat = 1 - smooth(.18f, .5f, u); // standing feet stay level, lying ones follow the shin
        const Quat level = conj(b.p.worldTurn(Shin + side)) * euler(0, side ? -34.f : 6.f);
        b.p.turn[human::Foot + side] = slerp(euler(mix(a.point[side], c.point[side], t)), level, flat);
        b.wrist(side, get(a.hand, c.hand) * s, get(a.elbow, c.elbow), get(a.palm, c.palm));
    }
}

// ---- The rifleman -----------------------------------------------------------------------------------------------
void rifle(Pose &pose, const Clip &clip, float u, const Rifle &r) {
    const Figure &f = r.figure;
    Biped b(pose, f);
    const float s = f.size, turn = kTau * u;
    const V3 elbowR{-.75f, -1, -.35f}, elbowL{.55f, -1, .05f};
    const auto grips = [&](Quat q, V3 at) {
        b.weapon(q, at);
        b.hold(1, q, at, kPistol, elbowR), b.hold(0, q, at, r.support, elbowL);
    };
    const std::string_view act = clip.name;
    if (act == "stand") {
        const float breath = std::sin(turn);
        plant(b, breath);
        b.chest(euler(f.lean + 1.2f * breath, 8 + 1.5f * std::sin(turn + 1), 0));
        b.look(euler(3 - breath, 7 * std::sin(turn), 0));
        grips(euler(5 + 1.2f * std::sin(turn - .5f), -3 + 2.5f * std::sin(turn + 1), 4),
              (r.ready + V3{0, .006f * breath, 0}) * s);
    } else if (act == "walk" || act == "run") {
        const bool running = act == "run";
        const float seconds = float(clip.count) / 10;
        const int cycles = std::max(1, int(std::lround(seconds / (running ? .72f : 1.25f))));
        const Gait g = gait(f, running ? f.runSpeed : f.walkSpeed, seconds / float(cycles), running);
        const float phase = u * float(cycles), a = kTau * phase, beat = std::cos(2 * (a - kPi * g.planted));
        stride(b, g, phase);
        const float yaw = g.twist * .55f * std::cos(a);
        b.chest(euler(f.lean + g.lean + 1.5f * beat, 6 + yaw, -1.5f * std::cos(a - kPi * g.planted)));
        b.look(euler(running ? 2.f : 1.f, yaw * .2f, 0));
        const V3 lift{.006f * std::sin(a), (running ? -.016f : .006f) * beat, .012f * std::cos(a + .6f)};
        grips(euler((running ? 7.f : 4.f) - 2.5f * beat, 2 + yaw * .55f, 3 + 2 * std::sin(a)),
              (r.ready + V3{0, running ? -.030f : 0.f, running ? .045f : .010f} + lift) * s);
    } else if (act == "attack") {
        const float key = u * (r.keys - 1), up = smooth(0, 2.6f, key) * (1 - smooth(r.keys - 2.2f, r.keys - 1, key)),
                    since = (key - r.fire) / 10;
        const float kick = knock(since, .03f, 11) - .10f * knock(since - .12f, .08f, 9);
        plant(b, 0);
        b.p.shift[Pelvis] += V3{0, -.012f * up, .025f * up - .030f * kick} * s;
        b.chest(euler(f.lean + 3 * up - 7 * kick, 8 - 3 * up - 4 * kick, 0));
        b.look(euler(4 + 2 * up - 3 * kick, 2, 5 * up));
        const V3 at = mix(r.ready, r.aim, up) + V3{0, .014f * kick, -.055f * kick};
        grips(euler(mix(5, 0, up) - 9 * kick, mix(-3, 0, up), 4 * (1 - up)), at * s);
    } else if (act == "pain") {
        const float hit = std::sin(kPi * std::pow(clamp01(u * 1.02f), .55f));
        plant(b, 0);
        b.p.shift[Pelvis] += V3{-.02f, -.035f, -.075f} * (hit * s);
        b.foot(0, {{f.stance * s, kAnkle.y * s, f.stagger * s}, 6, 0, 0}, {.10f, 0, 1}),
            b.foot(1, {{-f.stance * s, kAnkle.y * s, -f.stagger * s}, -34, 0, 0}, {-.05f, 0, 1});
        b.chest(euler(f.lean - 24 * hit, 8 + 26 * hit, 9 * hit));
        b.look(euler(3 - 20 * hit, 24 * hit, -12 * hit));
        grips(euler(5 - 26 * hit, -3 + 34 * hit, 4 + 18 * hit), (r.ready + V3{.09f, .05f, -.05f} * hit) * s);
    } else if (act == "death") {
        fall(b, r.death, u, r.girth);
        // The weapon leaves the hands, turns over once and comes to lie beside the body.
        const float drop = clamp01((u - .12f) / .42f);
        const V3 rest = r.death == Fall::Back    ? V3{-.46f, .030f, .34f}
                        : r.death == Fall::Front ? V3{-.62f, .030f, .26f}
                                                 : V3{.42f, .030f, .52f};
        const V3 from = r.ready,
                 at = V3{mix(from.x, rest.x, drop), mix(from.y, rest.y, sq(drop)) + .10f * std::sin(kPi * drop),
                         mix(from.z, rest.z, drop)};
        const float slide = 1 - sq(1 - clamp01((u - .54f) / .3f));
        const Quat flying = slerp(euler(5, -3, 4), euler(4, 60, 90), drop);
        b.weapon(slerp(flying, euler(0, 84, 90), slide), (at + V3{rest.x < 0 ? -.05f : .05f, 0, .02f} * slide) * s);
    }
    b.settle();
}

// ---- Postures ---------------------------------------------------------------------------------------------------
namespace {
template <typename T>
void each(Posture &out, const Posture &a, const Posture &b, const Posture &c, const Posture &d, T mix4) {
    const auto put = [&](auto get) { get(out) = mix4(get(a), get(b), get(c), get(d)); };
    put([](auto &p) -> auto & { return p.hips; }), put([](auto &p) -> auto & { return p.pelvis; }),
        put([](auto &p) -> auto & { return p.chest; });
    put([](auto &p) -> auto & { return p.head; });
    put([](auto &p) -> auto & { return p.left.at; }), put([](auto &p) -> auto & { return p.left.thumb; }),
        put([](auto &p) -> auto & { return p.left.fingers; }), put([](auto &p) -> auto & { return p.left.elbow; });
    put([](auto &p) -> auto & { return p.right.at; }), put([](auto &p) -> auto & { return p.right.thumb; }),
        put([](auto &p) -> auto & { return p.right.fingers; }), put([](auto &p) -> auto & { return p.right.elbow; });
}
Quat turned(V3 degrees) { return euler(degrees.x, degrees.y, degrees.z); }
} // namespace

Posture blend(const std::vector<Beat> &beats, float key, V3 *step, V3 *back) {
    const int n = int(beats.size());
    int i = 0;
    while (i + 2 < n && key > beats[std::size_t(i + 1)].key)
        ++i;
    const Beat &b = beats[std::size_t(i)], &c = beats[std::size_t(std::min(i + 1, n - 1))];
    const Beat &a = beats[std::size_t(std::max(i - 1, 0))], &d = beats[std::size_t(std::min(i + 2, n - 1))];
    const float gap = std::max(c.key - b.key, 1e-4f), t = clamp01((key - b.key) / gap), t2 = t * t, t3 = t2 * t;
    // Cubic through the postures with tangents from the neighbours: no jerks, and holds where a posture repeats.
    const float before = i > 0 ? gap / (c.key - a.key) : 0, after = i + 2 < n ? gap / (d.key - b.key) : 0;
    const auto curve = [&](V3 p0, V3 p1, V3 p2, V3 p3) {
        const V3 m1 = (p2 - p0) * before, m2 = (p3 - p1) * after;
        return p1 * (2 * t3 - 3 * t2 + 1) + m1 * (t3 - 2 * t2 + t) + p2 * (3 * t2 - 2 * t3) + m2 * (t3 - t2);
    };
    Posture out;
    each(out, a.is, b.is, c.is, d.is, curve);
    if (step)
        *step = curve(a.step, b.step, c.step, d.step);
    if (back)
        *back = curve(a.back, b.back, c.back, d.back);
    return out;
}

namespace {
void arrange(Biped &b, const Posture &s, Quat pelvis) {
    const float size = b.f.size;
    b.hips(s.hips * size, pelvis);
    b.chest(turned(s.chest));
    b.look(turned(s.head));
    for (int side = 0; side < 2; ++side) {
        const Grasp &arm = side ? s.right : s.left;
        const Quat body = b.p.worldTurn(Chest);
        const V3 thumb = normalize(arm.thumb), fingers = normalize(arm.fingers - thumb * dot(arm.fingers, thumb)),
                 palm = side ? cross(thumb, fingers) : cross(fingers, thumb);
        const Quat hand =
            side ? fromAxes(thumb, fingers, palm) * conj(kRight) : fromAxes(-thumb, fingers, palm) * conj(kHandTurn);
        const V3 wrist = arm.at - fingers * .088f - palm * .034f;
        b.wrist(side, b.p.at(Chest) + rotate(body, (wrist - kChest) * size), rotate(body, arm.elbow), body * hand);
    }
}
} // namespace
void take(Biped &b, const Posture &s) { arrange(b, s, turned(s.pelvis)); }

void fighter(Pose &pose, const Clip &clip, float u, const Fighter &f) {
    Biped b(pose, f.figure);
    const float s = f.figure.size;
    const std::string_view act = clip.name;
    if (act == "stand") {
        const float turn = kTau * u, breath = std::sin(turn) * f.breath;
        plant(b, breath);
        Posture p = f.stand;
        p.hips = p.hips + V3{.004f * std::sin(turn) * f.breath, -.030f + .004f * breath, -.01f};
        p.chest = p.chest + V3{1.4f * breath, 1.5f * std::sin(turn + 1) * f.breath, 0},
        p.head = p.head + V3{-1.2f * breath, 5 * std::sin(turn) * f.breath, 0};
        p.left.at += V3{0, .006f, .004f} * breath,
            p.right.at += V3{0, .006f, .004f} * (std::sin(turn - .6f) * f.breath);
        take(b, p);
        b.foot(0, {{f.figure.stance * s, kAnkle.y * s, f.figure.stagger * s}, 6, 0, 0}, {.10f, 0, 1}),
            b.foot(1, {{-f.figure.stance * s, kAnkle.y * s, -f.figure.stagger * s}, -34, 0, 0}, {-.05f, 0, 1});
    } else if (act == "walk" || act == "run") {
        const bool running = act == "run";
        const float seconds = float(clip.count) / 10, pace = running ? .72f : 1.25f;
        const int cycles = std::max(1, int(std::lround(seconds / (pace * std::sqrt(s)))));
        const Gait g =
            gait(f.figure, running ? f.figure.runSpeed : f.figure.walkSpeed, seconds / float(cycles), running);
        const float phase = u * float(cycles), a = kTau * phase, beat = std::cos(2 * (a - kPi * g.planted)),
                    sway = std::cos(a);
        stride(b, g, phase);
        const V3 hips = (b.p.shift[Pelvis] + V3{0, f.figure.crouch * s, 0}) * (1 / s);
        const Quat pelvis = b.p.turn[Pelvis];
        Posture p = running ? f.run : f.walk;
        p.hips += hips;
        p.chest = p.chest + V3{1.6f * beat, g.twist * .9f * sway, -1.8f * std::cos(a - kPi * g.planted)};
        p.head = p.head + V3{0, g.twist * .15f * sway, 0};
        // The left arm swings with the right leg.
        p.left.at += f.swing * V3{sway, .5f - .5f * std::cos(2 * a), -sway},
            p.right.at += f.swing * V3{sway, .5f - .5f * std::cos(2 * a), sway};
        arrange(b, p, turned(p.pelvis) * pelvis);
        for (int side = 0; side < 2; ++side)
            b.foot(side, step(f.figure, g, phase + .5f * float(side), side));
    } else if (act == "attack" || act == "pain" || act == "leap") {
        const auto &beats = act == "attack" ? f.attack : act == "pain" ? f.pain : f.leap;
        V3 left, right;
        Posture p = blend(beats, u * float(clip.count - 1), &left, &right);
        p.hips = p.hips + V3{0, -.030f, -.01f};
        take(b, p);
        b.foot(0, {(V3{f.figure.stance, kAnkle.y, f.figure.stagger} + left) * s, 6, std::max(0.f, left.y) * 160, 0},
               {.10f, 0, 1});
        b.foot(1,
               {(V3{-f.figure.stance, kAnkle.y, -f.figure.stagger} + right) * s,
                -34 + 60 * std::clamp(right.z, 0.f, .4f), std::max(0.f, right.y) * 160, 0},
               {-.05f, 0, 1});
    } else if (act == "death") {
        fall(b, f.death, u, f.girth);
    }
    if (f.armed && act != "death")
        b.weaponInHand(f.grip);
    if (f.armed && act == "death") {
        // The weapon stays in the hand at first, turns over in the air and comes to rest beside the body.
        constexpr float kLoose = .13f;
        if (u <= kLoose)
            b.weaponInHand(f.grip);
        else {
            Pose early(pose.rig);
            Biped e(early, f.figure);
            fall(e, f.death, kLoose, f.girth);
            e.weaponInHand(f.grip);
            const float drop = clamp01((u - kLoose) / .42f), slide = 1 - sq(1 - clamp01((u - .52f) / .3f));
            const V3 from = early.shift[Weapon], to = f.rest * s;
            const V3 at{mix(from.x, to.x, drop), mix(from.y, to.y, sq(drop)) + .09f * s * std::sin(kPi * drop),
                        mix(from.z, to.z, drop)};
            b.weapon(slerp(early.turn[Weapon], f.lying, clamp01(drop * .85f + .15f * slide)),
                     at + V3{0, 0, .03f * slide});
        }
    }
    b.settle();
    if (f.extra)
        f.extra(b, clip, u);
}

} // namespace motion
