#include "audio/SceneryAudio.h"

#include <algorithm>
#include <cmath>
#include <numbers>

float SceneEmitter::attenuation(float distance) const {
    const float d = distance / halfDistance;
    // Keep an inverse-square tail nearby and ease it to silence before the next hall.
    const float fade = std::clamp(3.f - d, 0.f, 1.f);
    return fade * fade * (3 - 2 * fade) / (1 + d * d);
}

void SceneryMix::add(SceneLoop loop, float gain, float pan) {
    constexpr float trim = .56f;
    const float side = .85f * std::clamp(pan, -1.f, 1.f);
    auto &g = gains[static_cast<std::size_t>(loop)];
    g.left += trim * gain * std::sqrt(1 - side);
    g.right += trim * gain * std::sqrt(1 + side);
}

// Generate short seamless loops at load time. All partials and modulation rates
// complete an integer number of cycles over the four-second buffer.
void SceneryAudio::synthesizePortals() {
    struct Voice { int bass, partial, pulse; };

    for (int i = 0; i < kLevels; ++i) {
        constexpr std::array<Voice, kLevels> voices{{
            {.bass = 55, .partial = 222, .pulse = 3},
            {.bass = 48, .partial = 143, .pulse = 7},
            {.bass = 73, .partial = 438, .pulse = 2},
            {.bass = 82, .partial = 659, .pulse = 5},
            {.bass = 62, .partial = 371, .pulse = 1},
            {.bass = 37, .partial = 112, .pulse = 6},
            {.bass = 51, .partial = 203, .pulse = 4},
            {.bass = 65, .partial = 329, .pulse = 2},
            {.bass = 43, .partial = 258, .pulse = 3}}};

        constexpr unsigned rate = 8000;
        constexpr unsigned duration = 4;
        Track &track = tracks_[static_cast<unsigned>(portalLoop(i))];
        track.rate = rate;
        track.samples.resize(rate * duration);
        const auto [bass, partial, pulse] = voices[i];

        for (unsigned j = 0; j < track.samples.size(); ++j) {
            const double t = 2 * std::numbers::pi * j / rate;
            const double swell = .7 + .3 * std::cos(t * pulse / duration);
            track.samples[j] = static_cast<float>(.066 * std::sin(t * bass) + swell * (.042 * std::sin((bass * 2 + .5) * t) + .014 * std::sin(t * partial + 1.7 * std::sin(t * pulse))));
        }
    }
}

float SceneryAudio::Track::sample(double seconds) const {
    const double position = seconds * rate;
    const auto index = static_cast<std::size_t>(position);
    const std::size_t i = index % samples.size();
    return std::lerp(samples[i], samples[i + 1 == samples.size() ? 0 : i + 1], static_cast<float>(position - static_cast<double>(index)));
}

void SceneryAudio::render(const SceneryMix &target, std::span<Stereo> output, int sampleRate) {
    std::ranges::fill(output, Stereo{});

    // Run at the device rate between game frames. Crossfade after a pause or a clock reset
    // instead of jumping waveforms or changing pitch with the frame rate.
    constexpr double maxDrift = .06;
    const bool seek = std::abs(cursor_ - target.seconds) > maxDrift;
    const double start = seek ? target.seconds : cursor_;

    for (std::size_t i = 0; i < tracks_.size(); ++i) {
        auto &track = tracks_[i];
        const Stereo from = track.previous, to = target.gains[i];

        if (track.samples.empty() || (from.left == 0 && from.right == 0 && to.left == 0 && to.right == 0))
            continue;

        for (std::size_t j = 0; j < output.size(); ++j) {
            const float blend = static_cast<float>(j + 1) / static_cast<float>(output.size());
            const double elapsed = static_cast<double>(j) / sampleRate;
            const float next = track.sample(start + elapsed);
            const float old = seek ? track.sample(cursor_ + elapsed) : next;
            output[j].left += std::lerp(old * from.left, next * to.left, blend);
            output[j].right += std::lerp(old * from.right, next * to.right, blend);
        }

        track.previous = to;
    }

    cursor_ = start + static_cast<double>(output.size()) / sampleRate;
}
