#include "creature.h"

namespace creature {

void quadruped(Pose &p, const Clip &clip, float u, const Quadruped &q) {
    const std::string_view act = clip.name;
    const float s = q.size, turn = kTau * u, key = u * float(clip.count - 1);
    const auto at = [&](int bone) -> Quat & { return p.turn[std::size_t(bone)]; };
    // Turns of the trunk and the places of the feet are collected first; the legs follow at the end.
    V3 shift{0, -q.crouch * s, 0};
    Quat body, hips, chest;
    float neck = 0, neckYaw = 0, headPitch = 0, headRoll = 0, jaw = 3;
    V3 feet[4]{}; // fore left, fore right, hind left, hind right: from their resting places
    float rake[4]{q.foreRake, q.foreRake, q.hindRake, q.hindRake}, curl[4]{};
    float tailPitch = 0, tailWave = 1, tailTurns = 1, limp = 0;

    if (act == "stand") {
        const float breath = std::sin(turn);
        shift = shift + V3{.004f * s * std::sin(turn), .005f * s * breath, 0};
        chest = euler(-1.0f * breath), neck = 6 + q.low + 1.5f * breath, neckYaw = 7 * std::sin(turn),
        headPitch = 4 - 2 * breath, headRoll = 3 * std::sin(turn + 1);
        jaw = 6 + 3 * breath;
    } else if (act == "walk") {
        const float seconds = float(clip.count) / 10;
        const int cycles = std::max(1, int(std::lround(seconds / .85f)));
        const float phase = u * float(cycles), stride = q.walkSpeed * seconds / float(cycles) * .62f;
        constexpr float kPhase[4]{.25f, .75f, 0, .5f};
        for (int i = 0; i < 4; ++i) {
            const Tread t = tread(phase + kPhase[i], stride, .62f, .075f * s);
            feet[i] = t.at, rake[i] += (i < 2 ? 26 : -14) * std::sin(kPi * t.swing) + (i < 2 ? 14.f : 18.f) * t.push,
            curl[i] = 30 * std::sin(kPi * t.swing) + 26 * t.push;
        }
        const float a = kTau * phase;
        shift = shift + V3{.008f * s * std::sin(a), .006f * s * std::cos(2 * a), 0};
        hips = euler(1.5f * std::cos(2 * a), 5 * std::sin(a), 3 * std::sin(a)),
        chest = euler(1.5f * std::sin(2 * a), -5 * std::sin(a), -3 * std::sin(a + .6f));
        neck = 12 + q.low + 3 * std::sin(2 * a), neckYaw = 3 * std::sin(a), headPitch = 2 - 3 * std::sin(2 * a),
        jaw = 8;
    } else if (act == "run") {
        const float seconds = float(clip.count) / 10;
        const int cycles = std::max(1, int(std::lround(seconds / (.52f * std::sqrt(s)))));
        const float phase = u * float(cycles), planted = .25f,
                    stride = std::min(q.runSpeed * seconds / float(cycles) * planted, 1.02f * s);
        constexpr float kPhase[4]{.40f, .52f, .88f,
                                  0}; // the hind legs strike first, then the fore legs, then all are gathered
        for (int i = 0; i < 4; ++i) {
            const Tread t = tread(phase - kPhase[i], stride, planted, (i < 2 ? .16f : .13f) * s);
            feet[i] = t.at + V3{0, 0, (i < 2 ? .10f : .06f) * s},
            rake[i] += (i < 2 ? 62 : -26) * std::sin(kPi * t.swing) + (i < 2 ? 22.f : 34.f) * t.push,
            curl[i] = 52 * std::sin(kPi * t.swing) + 34 * t.push;
        }
        const float a = kTau * phase;
        shift = shift + V3{0, .034f * s * std::cos(a * 1 + .9f) - .012f * s, .030f * s * std::sin(a)};
        body = euler(5.5f * std::sin(a - .4f)), hips = euler(17 * std::sin(a + .9f) - 5),
        chest = euler(-11 * std::sin(a + .9f) + 3);
        neck = 16 + 9 * std::sin(a - .5f), headPitch = -8 - 5 * std::sin(a - .2f), jaw = 16;
        tailPitch = -28, tailWave = 1.5f, tailTurns = float(cycles);
    } else if (act == "attack" || act == "leap") {
        // forward, up, pitch of the trunk, flex of the hips, of the chest, neck, head, jaw, fore feet forward and up,
        // hind feet back and up
        static const Keys<12> kBite{{{0, {0, 0, 0, 0, 0, 6, 4, 6, 0, 0, 0, 0}},
                                     {1.3f, {-.13f, -.105f, -3, -12, 6, 16, -14, 14, -.02f, 0, 0, 0}},
                                     {2.4f, {.20f, .06f, -15, 12, -12, -8, -8, 1, .30f, .20f, 0, 0}},
                                     {3, {.36f, .10f, -10, 16, -8, 2, 0, .9f, .40f, .22f, -.10f, .02f}},
                                     {3.6f, {.36f, .05f, 2, 10, 2, 16, 10, .05f, .34f, .06f, -.05f, .02f}},
                                     {4.6f, {.24f, -.05f, 4, 0, 4, 20, 8, .1f, .20f, 0, .02f, 0}},
                                     {5.8f, {.08f, -.03f, 1, -3, 1, 10, 5, .2f, .06f, 0, .02f, 0}},
                                     {7, {0, 0, 0, 0, 0, 6, 4, 6, 0, 0, 0, 0}}}};
        static const Keys<12> kLeap{{{0, {-.05f, -.12f, -4, -14, 6, 10, -8, .2f, 0, 0, 0, 0}},
                                     {1.4f, {.06f, .10f, -24, 18, -10, 4, 6, .5f, .22f, .30f, -.18f, .02f}},
                                     {3, {.10f, .20f, -4, 8, -4, 8, 0, .8f, .34f, .30f, -.34f, .16f}},
                                     {4.2f, {.06f, .08f, 14, -14, 8, 0, -10, .7f, .22f, .06f, .02f, .20f}},
                                     {5, {0, -.04f, 2, -6, 2, 8, 0, .3f, .02f, 0, .04f, .02f}}}};
        const auto k =
            act == "attack" ? kBite(key * 7 / float(clip.count - 1) * (clip.count > 8 ? 1.0f : 1.f)) : kLeap(key);
        shift = shift + V3{0, k[1], k[0]} * s;
        body = euler(k[2]), hips = euler(k[3]), chest = euler(k[4]), neck = k[5] + q.low * .3f, headPitch = k[6],
        jaw = k[7] < 1.5f ? k[7] * q.gape * 1.35f : k[7];
        for (int i = 0; i < 2; ++i)
            feet[i] = V3{0, std::max(0.f, k[9]), k[8] + (i ? -.05f : .05f) * smooth(0, .2f, k[8])} * s,
            feet[2 + i] =
                V3{0, std::max(0.f, k[11]), k[10] + (i ? .03f : -.03f) * smooth(0, .1f, std::fabs(k[10]))} * s,
            rake[i] += 120 * std::max(0.f, k[9]), curl[i] = 160 * std::max(0.f, k[9]),
            rake[2 + i] -= 90 * std::max(0.f, -k[10]), curl[2 + i] = 120 * k[11];
        tailPitch = -20 * k[1] * 5;
    } else if (act == "pain") {
        const float hit = std::sin(kPi * std::pow(clamp01(u), .6f));
        shift = shift + V3{-.03f, -.05f, -.07f} * (hit * s);
        body = euler(-4 * hit, 9 * hit, 5 * hit), hips = euler(-9 * hit, -12 * hit), chest = euler(5 * hit, 14 * hit);
        neck = 6 - 22 * hit, neckYaw = 30 * hit, headPitch = -14 * hit, headRoll = -22 * hit, jaw = 6 + 26 * hit;
        feet[0] = V3{0, .05f, -.03f} * (hit * s), curl[0] = 40 * hit;
    } else if (act == "death") {
        // The legs give way and the body rolls onto its right side.
        static const Keys<8> kFall{{{0, {0, 0, 0, 0, 0, 0, 0, 0}},
                                    {1.4f, {-.02f, -.09f, -4, 10, -12, 20, .1f, 0}},
                                    {3, {-.10f, -.28f, 10, 34, -4, 6, .45f, .4f}},
                                    {4.4f, {-.22f, -.47f, 6, 78, 10, -14, .85f, .9f}},
                                    {5.2f, {-.24f, -.50f, 2, 92, 4, -2, 1, 1}},
                                    {6.2f, {-.24f, -.495f, 0, 88, 8, 6, 1, 1}},
                                    {8, {-.24f, -.50f, 0, 90, 8, 4, 1, 1}}}};
        const auto k = kFall(key * 8 / float(clip.count - 1));
        limp = k[6];
        const float floor = p.rig.head(q.body).y - .118f * s * q.girth; // height that is lost when it lies
        shift = V3{k[0] * s, mix(shift.y, 0, limp) + k[1] / .50f * floor, 0};
        body = euler(k[2], 8 * limp, k[3]), hips = euler(-10 * limp, 0, 0), chest = euler(8 * limp, 0, 4 * limp);
        neck = k[4], headPitch = k[5], headRoll = 8 * limp, jaw = 8 + 18 * limp;
    }

    p.shift[std::size_t(q.body)] = shift, at(q.body) = body, at(q.hips) = hips, at(q.chest) = chest;
    at(q.neck) = euler(neck * .55f, neckYaw * .4f), at(q.neck2) = euler(neck * .45f, neckYaw * .3f),
    at(q.head) = euler(headPitch - neck * .35f, neckYaw * .3f, headRoll), at(q.jaw) = euler(jaw);
    for (int i = 0; i < 4; ++i) {
        const Leg &l = i < 2 ? q.fore[i] : q.hind[i - 2];
        const V3 rest = p.rig.head(l.toe);
        plant(p, l, rest + feet[i], rake[i], 0, curl[i]);
        if (limp > 0) { // slack legs point away from the body in its own axes
            const float out = i % 2 ? 1.f : -1.f;
            const Quat loose[4]{i < 2 ? euler(26 + 6 * out, 0, 0) : euler(-22 - 8 * out, 0, 0),
                                i < 2 ? euler(-34, 0, 0) : euler(38, 0, 0), i < 2 ? euler(30, 0, 0) : euler(-26, 0, 0),
                                euler(24)};
            const int bones[4]{l.thigh, l.shank, l.heel, l.toe};
            for (int k = 0; k < 4; ++k)
                at(bones[k]) = slerp(at(bones[k]), loose[k], smooth(.25f, 1, limp));
        }
    }
    chain(p, q.tail, [&](int i) {
        const float swing =
            act == "death" ? 0 : (7 + 3 * float(i)) * std::sin(turn * tailTurns - .8f * float(i)) * tailWave;
        return V3{(i ? .5f : 1.f) * tailPitch - 6 * limp, swing * (1 - limp) + 6 * limp, 0};
    });
}

void stalker(Pose &p, const Clip &clip, float u, const Stalker &q) {
    const std::string_view act = clip.name;
    const float s = q.size, turn = kTau * u, key = u * float(clip.count - 1);
    const auto at = [&](int bone) -> Quat & { return p.turn[std::size_t(bone)]; };
    const auto turned = [](V3 d) { return euler(d.x, d.y, d.z); };
    motion::Posture now = q.stand;
    V3 feet[2]{};
    float rake[2]{q.rake, q.rake}, curl[2]{}, jaw = q.jawRest, limp = 0, tailLift = 0, tailTurns = 1;
    if (act == "stand") {
        const float breath = std::sin(turn) * q.breath;
        now.hips += V3{.006f * std::sin(turn), .008f * breath, 0} * q.breath,
            now.chest = now.chest + V3{-1.4f * breath, 1.5f * std::sin(turn + 1), 0},
            now.head = now.head + V3{1.5f * breath, 7 * std::sin(turn), 3 * std::sin(turn + .7f)};
        now.left.at += V3{0, .010f, .010f} * breath, now.right.at += V3{0, .010f, .010f} * std::sin(turn - .7f),
            jaw += 3 * breath;
    } else if (act == "walk" || act == "run") {
        const bool running = act == "run";
        now = running ? q.run : q.walk;
        const float seconds = float(clip.count) / 10;
        const int cycles = std::max(1, int(std::lround(seconds / (running ? q.runTime : q.walkTime))));
        const float phase = u * float(cycles), planted = running ? .32f : .60f,
                    stride =
                        std::min((running ? q.runSpeed : q.walkSpeed) * seconds / float(cycles) * planted, 1.15f * s);
        for (int i = 0; i < 2; ++i) {
            const Tread t =
                tread(phase + .5f * float(i), stride, planted, (running ? q.lift * 1.5f : q.lift * .6f) * s);
            const float fold = std::sin(kPi * t.swing);
            feet[i] = t.at, rake[i] += -(running ? 34.f : 20.f) * fold - (running ? 40.f : 26.f) * t.push,
            curl[i] = (running ? 55.f : 34.f) * fold + (running ? 44.f : 30.f) * t.push;
        }
        const float a = kTau * phase, b = std::cos(2 * a - (running ? 1.4f : .6f));
        now.hips += V3{(running ? .010f : .022f) * std::cos(a - 1) * q.sway, (running ? -.030f : .014f) * b, 0};
        now.pelvis = now.pelvis + V3{(running ? 3.f : 1.f) * b, -(running ? 9.f : 5.f) * std::cos(a),
                                     (running ? 3.f : 4.f) * std::cos(a - 1) * q.sway};
        now.chest = now.chest + V3{(running ? 4.f : 1.5f) * std::sin(2 * a), (running ? 15.f : 9.f) * std::cos(a),
                                   -(running ? 3.f : 4.f) * std::cos(a - 1) * q.sway};
        now.head = now.head + V3{2 * b, 2 * std::cos(a), 0};
        now.left.at += q.swing * V3{std::cos(a), .5f - .5f * std::cos(2 * a), -std::cos(a)},
            now.right.at += q.swing * V3{std::cos(a), .5f - .5f * std::cos(2 * a), std::cos(a)};
        jaw += running ? 10.f : 0.f, tailLift = running ? -16.f : -4.f, tailTurns = float(cycles);
    } else if (act == "attack" || act == "leap" || act == "pain") {
        const auto &beats = act == "attack" ? q.attack : act == "leap" ? q.leap : q.pain;
        now = motion::blend(beats, key, &feet[0], &feet[1]);
        for (int i = 0; i < 2; ++i)
            curl[i] = std::max(0.f, feet[i].y) * 220, rake[i] -= std::max(0.f, feet[i].y) * 90, feet[i] = feet[i] * s;
        const auto &open = act == "pain" ? q.cry : q.bite;
        jaw = act == "leap"       ? q.jawRest + 26 * std::sin(kPi * std::min(1.f, u * 1.2f))
              : open.rows.empty() ? q.jawRest
                                  : open(key)[0];
    } else if (act == "death") {
        const auto k = q.death(u);
        limp = k[6], jaw = k[7];
        now.hips = {k[0], k[1], k[2]}, now.pelvis = {k[3], k[4], k[5]};
        now.head = now.head + V3{10 * limp, 0, 0};
    }
    p.shift[std::size_t(q.body)] = now.hips * s + V3{0, -q.crouch * s * (1 - limp), 0};
    const Quat trunk = turned(now.pelvis), bend = turned(now.chest);
    at(q.body) = trunk, at(q.hips) = slerp({}, conj(bend), .35f),
    at(q.chest) = slerp({}, bend, limp > 0 ? 1 - .5f * limp : 1.f);
    { // the head keeps its own bearing; the neck takes half of the difference
        const Quat want = slerp(turned(now.head), p.worldTurn(q.chest) * euler(14, 8, 10), limp),
                   diff = conj(p.worldTurn(q.chest)) * want;
        at(q.neck) = slerp({}, diff, .5f), at(q.head) = conj(at(q.neck)) * diff;
    }
    if (q.jaw >= 0)
        at(q.jaw) = euler(jaw);
    for (int side = 0; side < 2; ++side) {
        const Leg &l = q.leg[side];
        V3 goal = p.rig.head(l.toe) + feet[side];
        plant(p, l, goal, rake[side], 0, curl[side]);
        const motion::Grasp &g = side ? now.right : now.left;
        reach(p, q.arm[side], g.at * s, g.fingers, g.thumb, g.elbow);
        if (limp > 0) {
            const float out = side ? -1.f : 1.f, k = smooth(.15f, 1, limp);
            at(l.thigh) = slerp(at(l.thigh), euler(-18 + 16 * out, 0, 0), k),
            at(l.shank) = slerp(at(l.shank), euler(14, 0, 0), k), at(l.heel) = slerp(at(l.heel), euler(-6, 0, 0), k),
            at(l.toe) = slerp(at(l.toe), euler(30), k);
            const Arm &a = q.arm[side];
            at(a.upper) = slerp(at(a.upper), euler(-24 + 14 * out, 0, 0), k),
            at(a.fore) = slerp(at(a.fore), euler(-20, 0, 0), k), at(a.hand) = slerp(at(a.hand), euler(18), k);
        }
    }
    chain(p, q.tail, [&](int i) {
        const float swing = (6 + 3 * float(i)) * std::sin(turn * tailTurns - .8f * float(i));
        return V3{(i ? .45f : 1.f) * tailLift - (i ? 3.f : 8.f) * limp, swing * (1 - limp) + 7 * limp, 0};
    });
    if (q.extra)
        q.extra(p, clip, u);
}

} // namespace creature
