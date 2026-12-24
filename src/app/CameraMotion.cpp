#include "app/CameraMotion.h"

#include <algorithm>
#include <cmath>

namespace {
constexpr float kFullSpeed = 7.3f;                        // m/s at which the stride shows in full
constexpr float kBob = .022f, kSwing = .008f;             // metres, up and down and from side to side
constexpr float kRock = .0022f;                           // radians
constexpr float kLean = .015f, kLeanRate = 9.f;           // radians at full speed; 1/s
constexpr float kKnees = 210.f, kKneeLoss = 19.f;         // the spring that takes up a landing, 1/s^2 and 1/s
constexpr float kSoftLanding = 4.5f, kMaxDipSpeed = 1.5f; // m/s
constexpr float kFlinch = .045f, kFlinchFade = 8.f;       // radians; 1/s
constexpr float kRumbleReach = 17.f;                      // metres
constexpr float kShake = .03f, kShakeFade = 1.9f;         // radians; 1/s
constexpr float kSteepest = kMaxPitch + .08f;             // short of the vertical, where the horizon has no direction

float settled(float v) { return std::abs(v) < 1e-5f ? 0.f : v; }

// Uneven but smooth: three waves that do not meet again.
float wander(float t, float seed) {
    return .5f * std::sin(31 * t + seed) + .3f * std::sin(47.3f * t + 2.1f * seed) +
           .2f * std::sin(71.9f * t + .7f * seed);
}

Vec3 rotated(Vec3 v, Vec3 axis, float angle) {
    return v * std::cos(angle) + cross(axis, v) * std::sin(angle) + axis * (dot(axis, v) * (1 - std::cos(angle)));
}
} // namespace

void CameraMotion::update(const CameraView &view, const Walk &walk, float dt) {
    if (dt <= 0)
        return;
    const float speed = std::hypot(walk.velocity.x, walk.velocity.z);
    const float stride = walk.grounded && speed > .3f ? std::min(1.f, speed / kFullSpeed) : 0.f;
    weight_ = settled(weight_ + (stride - weight_) * (1 - std::exp(-9 * dt)));
    gait_ = walk.gait;

    dipSpeed_ -= (kKnees * dip_ + kKneeLoss * dipSpeed_) * std::min(dt, .02f);
    dip_ = std::clamp(dip_ + dipSpeed_ * dt, -.03f, .16f);
    if (std::abs(dip_) < 1e-4f && std::abs(dipSpeed_) < 1e-3f)
        dip_ = dipSpeed_ = 0;

    const float sideways = std::clamp(dot(walk.velocity, normalize(view.right)) / kFullSpeed, -1.f, 1.f);
    lean_ = settled(lean_ + (kLean * sideways - lean_) * (1 - std::exp(-kLeanRate * dt)));
    nod_ = settled(nod_ * std::exp(-kFlinchFade * dt));
    tilt_ = settled(tilt_ * std::exp(-kFlinchFade * dt));
    shake_ = std::max(0.f, shake_ - kShakeFade * std::max(.35f, shake_) * dt);
    time_ = shake_ > 0 ? time_ + dt : 0.f;
}

void CameraMotion::land(float speed) {
    if (speed > kSoftLanding)
        dipSpeed_ += std::min(kMaxDipSpeed, (speed - .6f * kSoftLanding) * .19f);
}

void CameraMotion::flinch(const CameraView &view, float damage, std::optional<Vec3> source) {
    // The head is thrown away from the blow.
    const float force = kFlinch * std::clamp(damage / 40, .25f, 1.f);
    const Vec3 ahead = normalize(view.forward), blow = source ? normalize(*source - view.eye) : ahead;
    nod_ = std::clamp(nod_ + .7f * force * dot(blow, ahead), -kFlinch, kFlinch);
    tilt_ = std::clamp(tilt_ - force * dot(blow, normalize(view.right)), -kFlinch, kFlinch);
}

void CameraMotion::rumble(float distance) {
    const float closeness = std::clamp(1 - distance / kRumbleReach, 0.f, 1.f);
    shake_ = std::min(1.f, shake_ + closeness * closeness);
}

CameraView CameraMotion::apply(CameraView view) const {
    const float low = std::cos(gait_) * std::cos(gait_), side = std::sin(gait_);
    const Vec3 right = normalize(view.right);
    view.eye = view.eye + right * (kSwing * weight_ * side) + Vec3{0, kBob * weight_ * (.5f - low) - dip_, 0};

    const float force = kShake * shake_ * shake_;
    const float pitch = nod_ + force * wander(time_, 1), yaw = force * wander(time_, 4);
    const float roll = lean_ + tilt_ + kRock * weight_ * side + .8f * force * wander(time_, 9);
    if (pitch == 0 && yaw == 0 && roll == 0)
        return view;
    const float climb = std::asin(std::clamp(normalize(view.forward).y, -1.f, 1.f));
    const float nod = std::clamp(climb + pitch, -kSteepest, kSteepest) - climb;
    for (Vec3 *const axis : {&view.forward, &view.right, &view.up})
        *axis = rotated(rotated(*axis, right, nod), {0, 1, 0}, -yaw);
    const Vec3 ahead = normalize(view.forward);
    view.right = rotated(view.right, ahead, roll);
    view.up = rotated(view.up, ahead, roll);
    return view;
}
