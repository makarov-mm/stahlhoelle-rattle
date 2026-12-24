#include "game/Challenge.h"
#include "game/Station.h"
#include "levels/Objectives.h"
#include "world/Scene.h"
#include <algorithm>
#include <cmath>
#include <random>

namespace {
constexpr float tau = 6.283185307f;
Vec3 circle(float a, float r) { return {std::cos(a) * r, 0, std::sin(a) * r}; }
void glow(Scene &scene, Vec3 at, Vec3 colour) {
    if (scene.flashes.size() < gpu::kFlashes)
        scene.flashes.push_back({{at.x, at.y, at.z, .13f}, {colour.x, colour.y, colour.z, 0}, {}});
}
} // namespace
void Challenge::waveEvent(Station &s) {
    lastWave_ = wave;
    hazardClock_ = 0;
    if (type != GameType::Survival)
        return;
    std::mt19937 events(seed ^ (wave * 0x9e3779b9u));
    event_ = wave == 1 || wave % 5 == 0 ? 0 : wave % 3 == 0 ? 1 : events() % 3 == 0 ? 2 : events() % 2 == 0 ? 3 : 0;
    if (event_ == 1)
        s.notify("SURGE - ARMOURED PACK");
    if (event_ == 2)
        s.notify("POWER FAILURE");
    if (event_ == 3) {
        supply(s.loadout);
        s.notify("SUPPLY DROP");
    }
}

void Challenge::environment(Station &s, Scene &scene, Vec3 feet, float dt) {
    if (!field() && !waves())
        return;
    if (finished || s.dead)
        return;
    scene.exhibits = {};
    ++scene.revision;
    auto place = [&](unsigned slot, Exhibit kind, Vec3 at, float angle = 0.f) -> Placement & {
        auto &pose = scene.exhibits[slot];
        pose = {.shown = true, .frame = unsigned(kind), .room = sectorAt(at)};
        pose.stand(at, angle);
        return pose;
    };
    const float t = s.elapsed;
    if (waves() && lastWave_ != wave)
        waveEvent(s);
    if (type == GameType::Survival) {
        s.blackout = !between && event_ == 2;
        if (between) {
            place(0, Exhibit::Shop, kiosk);
            glow(scene, kiosk + Vec3{0, 1.9f, 0}, {.4f, 5, 3});
        }
        return;
    }
    if (field()) {
        for (unsigned i = relay; i < targets.size(); ++i)
            place(i, type == GameType::Blackout ? Exhibit::Generator : Exhibit::Container, targets[i], 0);
        if (relay < targets.size()) {
            const auto target = targets[relay];
            if (sectorAt(target) == sectorAt(feet) || length(target - feet) < 10) {
                const auto top = target + Vec3{0, type == GameType::Blackout ? 1.6f : 1.f, 0};
                glow(scene, top, type == GameType::Blackout ? Vec3{5, .4f, .1f} : Vec3{.1f, 3, 1});
                if (type == GameType::Blackout && std::sin(t * 7.f) > .35f) {
                    for (int i = 0; i < 6; ++i) {
                        const float u = std::fmod(t * 3.f + i * .17f, 1.f);
                        place(8 + i, Exhibit::Spark,
                              top + circle(i * 2.4f, u * .7f) + Vec3{0, 1.3f * u - 1.6f * u * u, 0}, float(i));
                    }
                    glow(scene, top + Vec3{0, .23f, 0}, {3, 6, 16});
                }
            }
        }
        if (type == GameType::Extraction && seconds > extractionLimit * .65) {
            const float failure = std::clamp(float((seconds / extractionLimit - .65) / .35), 0.f, 1.f);
            nextSiren_ -= dt;
            if (nextSiren_ <= 0) {
                siren = true;
                nextSiren_ = lockdown() ? 2.5f : 12.f;
            }
            const auto &room = sectors[sectorAt(feet)];
            const auto centre = room.centre() + Vec3{0, room.base, 0};
            const unsigned fallen = 1 + unsigned(failure * 7);
            for (unsigned i = 0; i < fallen; ++i) {
                const float age = std::max(0.f, failure * 7.f - i);
                auto at = centre + circle(i * 2.4f, 2.f + .67f * i);
                at.y = room.base + .17f + std::max(0.f, 6.f - age * age * 23000);
                place(8 + i, Exhibit::Debris, at, 2.4f * i);
            }
            if (std::sin(t * 6) > 0)
                glow(scene, feet + Vec3{0, 2.7f, 0}, {5.f + 12.f * failure, .15f, .03f});
        }
        return;
    }
    if (type != GameType::BossRush || between || s.bossHealth() <= 0)
        return;
    const auto centre = kArrivals[stage].feet;
    const bool rage = s.bossHealth() < .5f;
    constexpr float period = 5.2f, enragedPeriod = 3.4f, lead = 1.5f;
    constexpr float alertAt = period - lead;
    const int count = wave == 1 ? 1 : wave == 2 ? 2 : wave == 3 ? 3 : wave == 4 ? 4 : 6;
    for (int i = 0; i < count; ++i) {
        auto &pillar = place(8 + i, Exhibit::Column, centre + circle(i * tau / count + t * .14f, 5.f + std::sin(t)), t);
        pillar.y.y = (rage ? 3.f : 1.6f) + .6f * std::sin(t * 2 + i);
    }
    // Only accelerate recovery. Enraging mid-cycle must never skip the warning.
    if (hazardClock_ < alertAt) {
        hazardClock_ += dt * (rage ? alertAt / (enragedPeriod - lead) : 1.f);
        if (hazardClock_ < alertAt)
            return;
        hazardClock_ = alertAt;
        strike_ = feet;
        siren = true;
    } else
        hazardClock_ += dt;
    const float radius = wave == 1 ? 1.65f : wave == 5 ? 2.3f : 1.45f;
    bool caught = false;
    for (int i = 0; i < count; ++i) {
        const auto at = i == 0      ? strike_
                        : wave == 2 ? centre
                        : wave == 3 ? strike_ + Vec3{i == 1 ? 3.f : -3.f, 0, 0}
                                    : strike_ + circle(i * tau / (count - 1), 3.7f);
        auto &ring = place(i, Exhibit::Ring, at);
        ring.x.x = ring.z.z = radius;
        glow(scene, at + Vec3{0, .3f, 0}, {6, .2f, 0});
        caught |= std::hypot(feet.x - at.x, feet.z - at.z) < radius && std::abs(feet.y - at.y) < .8f;
    }
    if (hazardClock_ >= period) {
        hazardClock_ = 0;
        if (caught)
            s.hurt(scene, 8.f + wave * 2.f, strike_);
    }
}
