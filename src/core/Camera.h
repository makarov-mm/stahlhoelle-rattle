#pragma once
#include "core/Vec3.h"

#include <algorithm>
#include <cmath>
#include <numbers>

// `right` and `up` are scaled by the tangent of the half field of view, so a
// primary ray is forward + right * u + up * v for u, v in [-1, 1].
struct CameraView {
    Vec3 eye, forward, right, up;
};

inline constexpr float kEyeHeight = 1.54f;  // above the feet
inline constexpr float kTanHalfFov = .665f; // vertical
inline constexpr float kMaxPitch = 1.48f; // radians

inline void turnCamera(float &yaw, float &pitch, float dx, float dy, float sensitivity, bool invertY) {
    constexpr float kMouseSensitivity = .00205f; // radians per count
    const float step = kMouseSensitivity * sensitivity;
    const float pitchDelta = invertY ? dy : -dy;
    yaw = std::remainder(yaw + dx * step, 2.f * std::numbers::pi_v<float>);
    pitch = std::clamp(pitch + pitchDelta * step, -kMaxPitch, kMaxPitch);
}
