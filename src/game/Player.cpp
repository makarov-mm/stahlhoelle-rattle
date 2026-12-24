#include "game/Player.h"

#include "platform/RattleLink.h"

#include <algorithm>
#include <cmath>

void Player::look(float dx, float dy, float sensitivity, bool invertY) {
    turnCamera(yaw_, pitch_, dx, dy, sensitivity, invertY);
}

void Player::move(const Scene &scene, const Movement &input, float dt) {
    rattle::Writer to(rattle::Request::Walk);
    to(scene.twin->id());
    fields(to);
    input.fields(to);
    to(dt);
    const auto reply = rattle::exchange(to.bytes);
    auto from = rattle::Reader::reply(reply);
    follow(from, dt);
    from.finish();
}

void Player::follow(rattle::Reader &from, float dt) {
    punch_ *= std::exp(-9.f * dt);
    previousEyeBase_ = eyeBase();
    fields(from);
}

bool Player::wading() const {
    return poolWading_ || (feet_.y < gpu::kWaterY - .03f && std::abs(feet_.x) < gpu::kPoolHalfX &&
                           std::abs(feet_.z) < gpu::kPoolHalfZ);
}

CameraView Player::view(float aspect, float alpha, float tanHalfFov) const {
    // Recoil must not tip the view over the vertical, where the right vector would flip.
    const float pitch = std::clamp(pitch_ + punch_, -kMaxPitch, kMaxPitch + .08f);
    const Vec3 f{std::sin(yaw_) * std::cos(pitch), std::sin(pitch), -std::cos(yaw_) * std::cos(pitch)};
    const Vec3 r = normalize(cross(f, {0, 1, 0}));
    const Vec3 base = previousEyeBase_ + (eyeBase() - previousEyeBase_) * std::clamp(alpha, 0.f, 1.f);
    return {.eye = base + Vec3{0, kEyeHeight, 0},
            .forward = f,
            .right = r * (tanHalfFov * aspect),
            .up = cross(r, f) * tanHalfFov};
}
