#pragma once
// Movement of everything that is not built like a man: keyed numbers, legs with a raised heel, chains and gaits.

#include "motion.h"

#include <span>
#include <string_view>

namespace creature {

// A smooth curve through rows of numbers at given times; rows that repeat hold still.
template <std::size_t N> struct Keys {
    struct Row {
        float at;
        std::array<float, N> value;
    };
    std::vector<Row> rows;
    [[nodiscard]] std::array<float, N> operator()(float at) const {
        const int n = int(rows.size());
        int i = 0;
        while (i + 2 < n && at > rows[std::size_t(i + 1)].at)
            ++i;
        const auto row = [&](int k) -> const Row & { return rows[std::size_t(std::clamp(k, 0, n - 1))]; };
        const Row &a = row(i - 1), &b = row(i), &c = row(i + 1), &d = row(i + 2);
        const float gap = std::max(c.at - b.at, 1e-4f), t = clamp01((at - b.at) / gap), t2 = t * t, t3 = t2 * t;
        const float before = i > 0 ? gap / (c.at - a.at) : 0, after = i + 2 < n ? gap / (d.at - b.at) : 0;
        std::array<float, N> out;
        for (std::size_t k = 0; k < N; ++k)
            out[k] = b.value[k] * (2 * t3 - 3 * t2 + 1) + (c.value[k] - a.value[k]) * before * (t3 - 2 * t2 + t) +
                     c.value[k] * (3 * t2 - 2 * t3) + (d.value[k] - b.value[k]) * after * (t3 - t2);
        return out;
    }
};

// A leg of three parts that stands on its toes: thigh, shank, raised heel, and the toes.
struct Leg {
    int thigh, shank, heel, toe;
    V3 pole; // where the joint between thigh and shank points in the bind pose, and always
};
// Puts the toe joint at `goal`. `rake` degrees lean the raised heel back; `curl` bends the toes down.
inline void plant(Pose &p, const Leg &l, V3 goal, float rake, float yaw = 0, float curl = 0, V3 pole = {}) {
    const V3 h = p.rig.head(l.heel), t = p.rig.head(l.toe), bind = t - h;
    const Quat facing = euler(0, yaw);
    const float a = rake * kPi / 180, len = length(bind), side = bind.x;
    const V3 down = rotate(facing, V3{side, 0, 0} + V3{0, -std::cos(a), std::sin(a)} *
                                                        std::sqrt(std::max(1e-6f, len * len - side * side)));
    const V3 to = dot(pole, pole) > 0 ? pole : l.pole;
    p.reach(l.thigh, l.shank, l.heel, goal - down, rotate(facing, to), l.pole);
    const V3 from = p.at(l.heel);
    p.face(l.heel, frameOf(goal - from, rotate(facing, {0, 0, 1})) * conj(frameOf(bind, {0, 0, 1})));
    p.face(l.toe, facing * euler(curl));
}

// One foot through a cycle: planted for the share `planted` of it, then swung forward.
struct Tread {
    V3 at;       // from the resting place
    float swing; // 0..1 through the air, 0 on the floor
    float load;  // 0..1..0 while planted
    float push;  // the last part of the contact
};
inline Tread tread(float phase, float stride, float planted, float lift) {
    phase -= std::floor(phase);
    const float reach = stride * .5f;
    if (phase < planted) {
        const float u = phase / planted;
        return {{0, 0, reach * (1 - 2 * u)}, 0, std::sin(kPi * u), smooth(.6f, 1, u)};
    }
    const float w = (phase - planted) / (1 - planted), e = w * w * (3 - 2 * w),
                slip = -stride / planted * (1 - planted);
    const float z = mix(-reach, reach, e) + slip * .5f * (w * (1 - w) * (1 - w) - w * w * (1 - w));
    return {{0, lift * std::sin(kPi * std::pow(w, .8f)), z}, w, 0, 1 - smooth(0, .4f, w)};
}

// Bends a row of bones like a tail or a tentacle. Every bone turns by `bend(i)` degrees: pitch, yaw, roll.
template <typename Bend> void chain(Pose &p, std::span<const int> bones, Bend &&bend) {
    for (std::size_t i = 0; i < bones.size(); ++i) {
        const V3 d = bend(int(i));
        p.turn[std::size_t(bones[i])] = euler(d.x, d.y, d.z);
    }
}
[[nodiscard]] inline float wave(float turns, float at = 0) { return std::sin(kTau * (turns - at)); }

} // namespace creature

namespace creature {

// Hunting beasts on four legs. The skeleton names its bones here; the feet rest where the bind pose has them.
struct Quadruped {
    int body, hips, chest, neck, neck2, head, jaw;
    Leg fore[2], hind[2];
    std::vector<int> tail;
    float size = 1; // of the bind pose, relative to a hound of 0.7 m at the withers
    float walkSpeed = 1, runSpeed = 6;
    float crouch = .03f;                 // metres below the bind pose
    float foreRake = 14, hindRake = -12; // how the pasterns lean at rest
    float low = 0;                       // degrees that the head hangs while it stalks
    float girth = 1;                     // half the thickness of the body lying on its side, relative to the hound
    float gape = 26;                     // degrees the jaw opens for a bite
};
void quadruped(Pose &pose, const Clip &clip, float u, const Quadruped &q);

// An arm of any build. `fingers` and `palm` are where they point in the bind pose.
struct Arm {
    int chest, upper, fore, hand;
    V3 pole, fingers, palm;
};
// Places the wrist at `at`, a point that moves with the chest and is given in the bind pose; so are the directions.
inline void reach(Pose &p, const Arm &a, V3 at, V3 fingers, V3 palm, V3 elbow) {
    const Quat body = p.worldTurn(a.chest);
    p.reach(a.upper, a.fore, a.hand, p.carry(a.chest, at), rotate(body, elbow), a.pole);
    p.face(a.hand, body * frameOf(fingers, palm) * conj(frameOf(a.fingers, a.palm)));
}

// Hunched things on two legs with a raised heel. Turns are relative to the bind pose, which already leans forward.
// In a posture `hips` moves the trunk, `pelvis` turns it, `chest` bends the back and `head` is seen from the world;
// a grasp gives the wrist, and its `thumb` is where the palm faces.
struct Stalker {
    int body, hips, chest, neck, head, jaw = -1;
    Arm arm[2];
    Leg leg[2];
    std::vector<int> tail;
    float size = 1, walkSpeed = 1, runSpeed = 6, crouch = 0, rake = -18, lift = .16f, walkTime = .9f, runTime = .6f;
    motion::Posture stand, walk, run;
    std::vector<motion::Beat> attack, pain, leap;
    Keys<1> bite, cry; // degrees the jaw opens during an attack and in pain, by key frame
    V3 swing{0, .02f, .10f};
    float breath = 1, jawRest = 6, sway = 1;
    Keys<8> death; // by progress: movement, turn, slackness and jaw
    std::function<void(Pose &, const Clip &, float)> extra{};
};
void stalker(Pose &pose, const Clip &clip, float u, const Stalker &s);

} // namespace creature
