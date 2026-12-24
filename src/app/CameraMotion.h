#pragma once
// What the body does to the eye: the stride, the landing, the lean of a sidestep, wounds and nearby explosions.
// At rest it comes to a complete stop, so that the path tracer can gather its samples.

#include "core/Camera.h"

#include <optional>

class CameraMotion {
  public:
    struct Walk {
        Vec3 velocity; // m/s
        bool grounded{};
        float gait{}; // radians; a foot comes down at every multiple of pi
    };
    void update(const CameraView &, const Walk &, float dt);
    // The feet have met the ground at `speed` m/s.
    void land(float speed);
    // A wound of `damage` points, from `source` if it came from somewhere.
    void flinch(const CameraView &, float damage, std::optional<Vec3> source);
    // An explosion `distance` metres away.
    void rumble(float distance);
    [[nodiscard]] CameraView apply(CameraView view) const;

  private:
    float weight_{}, gait_{};  // how much of the stride shows, 0 .. 1; radians
    float dip_{}, dipSpeed_{}; // of the eye below its height, metres
    float lean_{};             // radians
    float nod_{}, tilt_{};     // what a wound has turned the head by, radians
    float shake_{}, time_{};   // 0 .. 1; seconds since it began
};
