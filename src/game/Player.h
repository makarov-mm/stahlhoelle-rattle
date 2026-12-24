#pragma once
// The player's head, and his body: an upright cylinder that the Rattle worker moves through a level. See walker.rs in
// rattle/stahl/src.

#include "core/Camera.h"
#include "world/Scene.h"

#include <utility>

namespace rattle {
class Reader;
}

// Input of one physics step; strafe and advance are in [-1, 1]. A stick that is pushed halfway gives half the speed.
struct Movement {
    float strafe{}, advance{};
    bool jump{}, walk{};

    // In the order of the messages to the worker.
    void fields(auto &visit) const { visit(strafe, advance, jump, walk); }
};

class Player {
public:
    static constexpr float kRunSpeed = 7.3f; // m/s

    // Turns the head by a mouse movement in counts.
    void look(float dx, float dy, float sensitivity = 1.f, bool invertY = false);
    // One step on his own, for the checks. Station::tick includes it for the game.
    void move(const Scene &, const Movement &, float dt);
    // Takes over a step of `dt` seconds from the worker.
    void follow(rattle::Reader &, float dt);

    // Kicks the view up by `radians`; the kick wears off by itself.
    void punch(const float radians) {
        punch_ += radians;
    }

    // `alpha` blends from the previous physics step (0) to the current one (1).
    [[nodiscard]] CameraView view(float aspect, float alpha = 1.f, float tanHalfFov = kTanHalfFov) const;

    // True while standing in the water of the intake channel.
    [[nodiscard]] bool wading() const;
    [[nodiscard]] Vec3 position() const { return feet_; }
    [[nodiscard]] bool grounded() const { return grounded_; }
    [[nodiscard]] float verticalSpeed() const { return vertical_; }
    // Over the ground, m/s.
    [[nodiscard]] Vec3 velocity() const { return drift_; }
    // Whether a jump has left the ground since the last call, and how fast the player has come down since, m/s.
    [[nodiscard]] bool takeLeap() { return std::exchange(leapt_, false); }
    [[nodiscard]] float takeLanding() { return std::exchange(landing_, 0.f); }
    [[nodiscard]] float yaw() const { return yaw_; }
    [[nodiscard]] float pitch() const { return pitch_; }

    // Sets the player down at `feet`, looking along `yaw`.
    void arrive(Vec3 feet, float yaw) {
        *this = {};
        feet_ = previousEyeBase_ = feet;
        yaw_ = yaw;
    }

    // His body, in the order of the messages to the worker.
    void fields(auto &visit) {
        visit(feet_, yaw_, vertical_, drift_, grounded_, airborne_, poolWading_, ladder_, stairOffset_, jumpWish_,
              sinceGround_, leapt_, landing_);
    }

private:
    friend class Checkpoint;

    // Where the eye is, without its height over the feet.
    [[nodiscard]] Vec3 eyeBase() const { return feet_ + Vec3{0, stairOffset_, 0}; }

    Vec3 feet_{
        .x = -4.90f,
        .y = 1.20f,
        .z = 13.18f
    };

    float yaw_ = .18f, pitch_ = -.038f, vertical_ = 0;
    float ladder_{}; // sign of W while attached, zero off the ladder
    bool grounded_ = true;
    Vec3 previousEyeBase_ = feet_;
    float stairOffset_{}; // eases the camera over steps
    bool poolWading_{};
    float punch_{};       // recoil, radians
    Vec3 drift_{};        // velocity over the ground, m/s
    float jumpWish_{};    // seconds for which a press of the jump key is still remembered
    float sinceGround_{}; // seconds
    bool airborne_{};     // because of a jump, not of walking off an edge
    bool leapt_{};
    float landing_{}; // m/s
};
