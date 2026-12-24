#pragma once
struct GameSession;
struct Movement;
struct Scene;

enum class StepResult { Playing, Reward, RunOver, MatchOver };

class GameLoop {
  public:
    static constexpr float maxFrameSeconds = .10f;
    [[nodiscard]] float interpolation() const;
    [[nodiscard]] StepResult advance(GameSession &, Scene &, Movement, bool jump, float dt, double skipped);

  private:
    float stepClock{};
    bool jumping{};
};
