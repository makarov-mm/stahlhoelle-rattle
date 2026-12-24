#pragma once

#include "core/Vec3.h"
#include "levels/LevelId.h"

#include <array>
#include <filesystem>
#include <span>
#include <vector>

enum class SceneLoop {
    IncubatorA,
    IncubatorB,
    Monitor,
    Observer,
    Foundry,
    Scales,
    Ice,
    Orbit,
    Heart,
    Chains,
    Reservoir,
    Archive,
    Crown,
    FirstPortal,
    Count = FirstPortal + kLevels
};
constexpr SceneLoop portalLoop(int level) {
    return static_cast<SceneLoop>(static_cast<int>(SceneLoop::FirstPortal) + level);
}
inline constexpr auto kSceneLoops = static_cast<std::size_t>(SceneLoop::Count);

struct Stereo {
    float left{}, right{};
};

struct SceneEmitter {
    SceneLoop loop;
    Vec3 position;
    float halfDistance; // metres
    int podId = -1;
    [[nodiscard]] float attenuation(float distance) const;
};

// Only this snapshot crosses the thread boundary. No scene pointers survive a level change.
struct SceneryMix {
    double seconds{};
    std::array<Stereo, kSceneLoops> gains{};
    void add(SceneLoop loop, float gain, float pan);
};

class SceneryAudio {
public:
    void load(const std::filesystem::path &directory);
    void render(const SceneryMix &target, std::span<Stereo> output, int sampleRate);

private:
    void synthesizePortals();

    struct Track {
        std::vector<float> samples;
        float rate{};
        Stereo previous{};
        [[nodiscard]] float sample(double seconds) const;
    };

    std::array<Track, kSceneLoops> tracks_;
    double cursor_{};
};
