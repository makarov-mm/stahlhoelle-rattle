#include "game/Station.h"
#include "world/Scene.h"
#include <algorithm>
#include <cmath>

void Station::updateRig(Scene &scene, Vec3 feet, Vec3 velocity, float dt) {
    const int room = sectorAt(feet);
    const unsigned level = static_cast<unsigned>(sectors[room].level);
    const auto &rig = scene.rigs[level];
    const Vec3 delta = feet - rig.lamp + Vec3{.86f, 0, 0};
    const float falloff = std::max(0.f, 1.f - std::hypot(delta.x, delta.z) / 2.f);
    const float impulse = falloff * std::clamp(velocity.x + .4f * velocity.z, -6.f, 6.f);
    const float step = std::min(dt, .05f);
    swingRate_ += (impulse * 2.f - 14.f * swing_ - 1.65f * swingRate_) * step;
    swing_ = std::clamp(swing_ + swingRate_ * step, -.72f, .72f);
    scene.cableAngle = swing_;
    if (dt <= 0 || complete || dead)
        return;
    const auto due = [&](float rate, float phase = 0.f) {
        return std::floor(elapsed * rate + phase) != std::floor((elapsed + dt) * rate + phase);
    };
    if ((brokenLights_ & (1u << level)) && rig.room == room && due(1.7f)) {
        const Vec3 socket = rig.lamp + Vec3{-.67f, -.06f, 0};
        effects_.sparks(socket, {0, -1, 0}, 4);
        flash(socket, {3.8f, 5.2f, 9.f}, .085f);
    }
    for (const auto &fire : scene.hearths)
        if (fire.room == room && due(3.5f, fire.origin.x * .31f + fire.origin.z * .57f))
            effects_.ember(fire.origin);
}
