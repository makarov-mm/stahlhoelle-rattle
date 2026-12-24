#pragma once
#include "core/Camera.h"
#include "levels/Level.h"
#include <optional>

class Sound;
class Station;
struct Scene;
struct FrameState;
enum class Cue;

class GameFeedback {
  public:
    void update(Sound &, Station &, const Scene &, const CameraView &, float dt, bool fired, bool playing,
                float beforePump, const std::array<float, doorCount> &beforeLifts);
    void damageIndicator(FrameState &, const CameraView &, bool photoMode) const;
    [[nodiscard]] bool takingDamage() const { return hurt > 0; }
    static Cue stepCue(StepSurface);

  private:
    std::array<int, doorCount> doorDirection{};
    bool wasDead{}, wasComplete{};
    float sinceArc = 10, sincePain = 10;
    float hurt{};
    std::optional<Vec3> hurtSource;
};
