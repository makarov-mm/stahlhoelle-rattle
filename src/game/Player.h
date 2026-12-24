#pragma once
// First-person walker: an upright cylinder that slides along the scene's collision boxes.

#include "core/Camera.h"
#include "world/Scene.h"

// Input of one physics step; strafe and advance are in [-1, 1].
struct Movement {
    float strafe{}, advance{};
    bool jump{}, walk{};
};

class Player {
public:
    static constexpr float kRunSpeed = 7.3f, kWadeSpeed = 2.8f; // m/s

    // Turns the head by a mouse movement in counts.
    void look(float dx, float dy, float sensitivity = 1.f, bool invertY = false);
    void move(const Scene &, Movement, float dt);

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
    [[nodiscard]] float yaw() const { return yaw_; }
    [[nodiscard]] float pitch() const { return pitch_; }

    // Sets the player down at `feet`, looking along `yaw`.
    void arrive(Vec3 feet, float yaw) {
        *this = {};
        feet_ = previousEyeBase_ = feet;
        yaw_ = yaw;
    }

private:
    friend class Checkpoint;

    Vec3 feet_{
        .x = -4.90f,
        .y = 1.20f,
        .z = 13.18f
    };

    float yaw_ = .18f, pitch_ = -.038f, vertical_ = 0;
    int ladderDirection_{}; // sign of W while attached, zero off the ladder
    bool grounded_ = true;
    Vec3 previousEyeBase_ = feet_;
    float stairOffset_{}; // eases the camera over steps
    bool poolWading_{};
    float punch_{}; // recoil, radians
};
