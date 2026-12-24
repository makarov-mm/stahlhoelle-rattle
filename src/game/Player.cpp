#include "game/Player.h"

#include <algorithm>
#include <cmath>

namespace {
    constexpr float radius = .26f, height = 1.65f, stepHeight = .25f, tolerance = .0002f;
    constexpr float kGravity = 18.f, kTerminalSpeed = 20.f, kJumpSpeed = 6.8f, kWetJumpSpeed = 6.0f;

    // True if the player's cylinder at `p` overlaps `b` in plan.
    bool footprint(const Vec3& p, const Box &b) {
        return p.x + radius > b.lo.x && p.x - radius < b.hi.x && p.z + radius > b.lo.z && p.z - radius < b.hi.z;
    }

    bool inside(Vec3 p, const Box &b) {
        return footprint(p, b) && p.y + height > b.lo.y + tolerance && p.y < b.hi.y - tolerance;
    }
}

void Player::look(float dx, float dy, float sensitivity, bool invertY) {
    turnCamera(yaw_, pitch_, dx, dy, sensitivity, invertY);
}

bool Player::wading() const {
    return poolWading_ || (feet_.y < gpu::kWaterY - .03f && std::abs(feet_.x) < gpu::kPoolHalfX &&
                           std::abs(feet_.z) < gpu::kPoolHalfZ);
}

void Player::move(const Scene &scene, Movement input, float dt) {
    poolWading_ = std::ranges::any_of(scene.pools, [&](const PoolSurface &water) {
        return feet_.y < water.center.y && std::abs(feet_.x - water.center.x) < water.w &&
               std::abs(feet_.z - water.center.z) < water.d;
    });
    punch_ *= std::exp(-9.f * dt);
    previousEyeBase_ = feet_ + Vec3{0, stairOffset_, 0};
    for (const auto &lift : scene.lifts) {
        const Box &platform = scene.collision[lift.collider];
        if (!scene.freezeFx && grounded_ && footprint(feet_, platform) &&
            std::abs(feet_.y - (platform.hi.y - lift.delta)) < .018f)
            feet_ = feet_ + Vec3{lift.stepX, lift.delta, 0};
    }
    const float startY = feet_.y;
    const bool startedGrounded = grounded_;
    const Vec3 forward{std::sin(yaw_), 0, -std::cos(yaw_)}, right{std::cos(yaw_), 0, std::sin(yaw_)};
    const Vec3 wish = normalize(forward * input.advance + right * input.strafe);
    const Vec3 travel = wish * ((input.walk ? 1.65f : wading() ? kWadeSpeed : kRunSpeed) * dt);

    // Only the boxes around the current room are tested.
    const auto &nearby = scene.solids[static_cast<std::size_t>(sectorAt(feet_))];
    // Attach by walking into the foot or walking over the lip. Once attached, looking around
    // and releasing the keys leave the player on the rung; reversing the key retraces the climb.
    for (const Vec3 bottom : scene.ladders) {
        constexpr float climbSpeed = 2.8f, heightAboveFloor = 3.16f;
        auto d = feet_ - bottom;
        if (std::abs(d.x) > .52f || std::abs(d.z) > .91f || d.y < -.08f || d.y > heightAboveFloor + .09f)
            continue;
        if (!ladderDirection_) {
            if (input.advance == 0)
                continue;
            bool enterBelow = d.y < .32f && std::abs(d.z) < .64f && wish.z < -.25f;
            bool enterAbove = d.y > heightAboveFloor - .26f && wish.z > .25f;
            if (!enterBelow && !enterAbove)
                continue;
            ladderDirection_ = (input.advance > 0 ? 1 : -1) * (enterAbove ? -1 : 1);
        }
        float climb = float((input.advance > 0) - (input.advance < 0)) * ladderDirection_;
        feet_.z = bottom.z + .10f;
        feet_.y = std::clamp(feet_.y + climb * dt * climbSpeed, bottom.y, bottom.y + heightAboveFloor);
        if (climb > 0 && feet_.y >= bottom.y + heightAboveFloor - .01f) {
            feet_.z = bottom.z - .79f;
            ladderDirection_ = 0;
        }
        if (climb < 0 && feet_.y <= bottom.y + .02f) {
            feet_.z = bottom.z + .92f;
            ladderDirection_ = 0;
        }
        vertical_ = 0;
        grounded_ = true;
        return;
    }
    ladderDirection_ = 0;

    // Moves along one axis unless something is in the way; low obstacles are stepped onto.
    const auto slide = [&](const Vec3 delta) {
        Vec3 next = feet_ + delta;
        float top = next.y;

        for (const std::size_t i : nearby) {
            if (const auto &b = scene.collision[i]; inside(next, b)) {
                top = std::max(top, b.hi.y);
            }
        }

        if (top > next.y && (!grounded_ || top - next.y > stepHeight))
            return;
        next.y = top;

        for (const std::size_t i : nearby) {
            if (inside(next, scene.collision[i])) {
                return;
            }
        }

        feet_ = next;
    };

    slide({travel.x, 0, 0});
    slide({0, 0, travel.z});
    float stepped = feet_.y - startY;

    if (input.jump && grounded_) {
        vertical_ = wading() ? kWetJumpSpeed : kJumpSpeed;
        grounded_ = false;
    }

    vertical_ = std::max(vertical_ - kGravity * dt, -kTerminalSpeed);
    float y = feet_.y + vertical_ * dt;
    grounded_ = false;

    for (const std::size_t i : nearby) {
        const Box &b = scene.collision[i];

        if (!footprint(feet_, b))
            continue;

        if (vertical_ <= 0 && feet_.y >= b.hi.y - tolerance && y <= b.hi.y + tolerance) {
            y = b.hi.y; // landed
            grounded_ = true;
        } else if (vertical_ > 0 && feet_.y + height <= b.lo.y + tolerance && y + height >= b.lo.y) {
            y = b.lo.y - height; // bumped the head
            vertical_ = 0;
        }
    }

    // Walking off a low edge keeps the feet on the ground instead of starting a fall.
    if (startedGrounded && !input.jump && !grounded_ && vertical_ <= 0) {
        float support = feet_.y - stepHeight - tolerance;
        for (auto i : nearby) {
            const auto &b = scene.collision[i];
            if (footprint(feet_, b) && b.hi.y <= feet_.y + tolerance && b.hi.y >= support) {
                support = b.hi.y;
                grounded_ = true;
            }
        }
        if (grounded_) {
            stepped += support - feet_.y;
            y = support;
        }
    }

    // Only step corrections are eased; gravity and the collision hull stay authoritative.
    stairOffset_ = std::clamp((stairOffset_ - stepped) * std::exp(-dt * 13.f), -.55f, .55f);

    if (std::abs(stairOffset_) < .0001f)
        stairOffset_ = 0;

    feet_.y = y;

    if (grounded_)
        vertical_ = 0;
}

CameraView Player::view(float aspect, float alpha, float tanHalfFov) const {
    // Recoil must not tip the view over the vertical, where the right vector would flip.
    const float pitch = std::clamp(pitch_ + punch_, -kMaxPitch, kMaxPitch + .08f);
    const Vec3 f{std::sin(yaw_) * std::cos(pitch), std::sin(pitch), -std::cos(yaw_) * std::cos(pitch)};
    const Vec3 r = normalize(cross(f, {0, 1, 0}));
    const Vec3 eyeBase =
        previousEyeBase_ + (feet_ + Vec3{0, stairOffset_, 0} - previousEyeBase_) * std::clamp(alpha, 0.f, 1.f);
    return {.eye = eyeBase + Vec3{0, kEyeHeight, 0},
            .forward = f,
            .right = r * (tanHalfFov * aspect),
            .up = cross(r, f) * tanHalfFov};
}
