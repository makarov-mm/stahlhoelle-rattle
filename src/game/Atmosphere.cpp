#include "game/Station.h"
#include "world/Scene.h"
#include <algorithm>
#include <cmath>

bool Station::breachPod(Scene &scene, unsigned index, bool forceBreak) {
    if (index >= scene.pods.size() || index >= Scene::kMaxPods || (openPods_ & (1ull << index)))
        return false;
    const auto &pod = scene.pods[index];
    if (!garrison_.releaseSpecimen(scene, index, combat) && !forceBreak)
        return false;
    scene.openPods = openPods_ |= (1ull << index);
    ++scene.revision;
    const Vec3 outward =
        std::hypot(pod.forward.x, pod.forward.z) > .01f ? normalize(Vec3{pod.forward.x, 0, pod.forward.z}) : Vec3{1, 0, 0};
    // For sealed-bay intake capsules, emit just inside the gallery (-10.825) so shards & audio aren't blocked by the wall.
    const Vec3 breach = pod.centre + outward * (pod.behindWall ? 1.53f : .96f) + Vec3{0, 1.55f, 0};
    flash(breach, pod.mature ? Vec3{.8f, 9.5f, 7.8f} : Vec3{7.2f, 2.2f, 10.5f}, .55f);
    effects_.breachCapsule(scene, breach, outward, pod.mature);
    combat.heard.push_back({Noise::Breach, breach});
    notify("CONTAINMENT BREACH");
    return true;
}

void Station::updateRig(Scene &scene, Vec3 feet, Vec3 velocity, float dt) {
    scene.brokenLights = brokenLights_;
    scene.openPods = openPods_;
    const Vec3 delta = feet - scene.rigs[level()].lamp + Vec3{.86f, 0, 0};
    const float falloff = std::max(0.f, 1.f - std::hypot(delta.x, delta.z) / 2.f);
    const float impulse = falloff * std::clamp(velocity.x + .4f * velocity.z, -6.f, 6.f);
    const float step = std::min(dt, .05f);
    swingRate_ += (impulse * 2.f - 14.f * swing_ - 1.65f * swingRate_) * step;
    swing_ = std::clamp(swing_ + swingRate_ * step, -.72f, .72f);
    scene.cableAngle = swing_;
    const auto &rig = scene.rigs[level()];
    if (dt > 0 && !complete && !dead) {
        const auto due = [&](float rate, float phase = 0.f) {
            return std::floor(elapsed * rate + phase) != std::floor((elapsed + dt) * rate + phase);
        };
        const int room = sectorAt(feet);
        if ((brokenLights_ & (1u << level())) && rig.room == room && due(1.7f)) {
            const Vec3 socket = rig.lamp + Vec3{-.67f, -.06f, 0};
            effects_.sparks(socket, {0, -1, 0}, 4);
            flash(socket, {3.8f, 5.2f, 9.f}, .085f);
        }
        for (const auto &fire : scene.hearths)
            if (fire.room == room && due(3.5f, fire.origin.x * .31f + fire.origin.z * .57f))
                effects_.ember(fire.origin);
    }
    if (match || waves || fieldMission || dead || complete || dt <= 0)
        return;
    const int playerRoom = sectorAt(feet);
    unsigned candidate = Scene::kMaxPods;
    for (unsigned id = 0; id < scene.pods.size(); ++id) {
        if (openPods_ & (1ull << id))
            continue;
        const auto &pod = scene.pods[id];
        // The second intake specimen is optional. Only a deliberate breach wakes it.
        if (pod.room == sector::intake && id != 0)
            continue;
        if (pod.room != playerRoom)
            continue;
        const float distance = length(pod.landing - feet);
        if (distance >= 2.1f && distance <= 11.f) {
            candidate = id;
            break;
        }
    }
    if (candidate >= scene.pods.size())
        return;
    constexpr float interval = 10.f;
    incubation_ += dt;
    if (incubation_ < interval)
        return;
    incubation_ = 0;
    breachPod(scene, candidate);
}
