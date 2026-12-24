#pragma once
#include "app/CameraMotion.h"
#include "levels/Level.h"
#include <optional>

class Player;
class Sound;
class Station;
struct Scene;
struct FrameState;
enum class Cue;

class GameFeedback {
  public:
    // The player's own movement over `dt` seconds: steps, leaps and landings, heard and felt. True as a foot comes
    // down.
    bool walk(Sound &, const Scene &, Player &, const Station &, const CameraView &, bool quiet, float dt);
    // `view` as the walking, shaken or wounded player has it.
    [[nodiscard]] CameraView sway(const CameraView &view) const { return motion.apply(view); }
    void update(Sound &, Station &, const Scene &, const CameraView &, float dt, bool fired, bool playing,
                float beforePump, const std::array<float, doorCount> &beforeLifts);
    // What the picture shows of it: wounds given and taken, and how close death is.
    void present(FrameState &, const CameraView &, bool photoMode) const;
    [[nodiscard]] bool takingDamage() const { return hurt > 0; }

  private:
    CameraMotion motion;
    int steps{}; // half turns of the gait
    std::array<int, doorCount> doorDirection{};
    bool wasDead{}, wasComplete{};
    float sinceArc = 10, sincePain = 10;
    float hurt{};
    std::optional<Vec3> hurtSource;
    float hit{}, kill{};       // 1 as a shot of the player wounds or kills, fading to 0
    float bonus{};             // 1 as he picks something up, fading to 0
    float faint{}, beat = 1.f; // 0 in good health .. 1 dying; the way to the next heartbeat, 0 .. 1
};
