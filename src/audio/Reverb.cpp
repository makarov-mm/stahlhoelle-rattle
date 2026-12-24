#include "audio/Reverb.h"

#include "levels/Level.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace {
// Seconds; no two have a common measure, or the echo would whistle.
constexpr std::array kLineSeconds{.0253, .0301, .0353, .0407, .0459, .0521, .0587, .0661};
constexpr std::array kDiffuserSeconds{.0048, .0036, .0127, .0093};
constexpr std::array kDiffusion{.7f, .7f, .6f, .6f};
constexpr float kSettle = .004f; // of the way to a new room with every look at it
} // namespace

Acoustics Acoustics::of(const Sector &room) {
    const float wide = room.x1 - room.x0, deep = room.z1 - room.z0, high = std::max(2.5f, room.roof - room.base);
    const float volume = wide * deep * high, surface = 2 * (wide * deep + (wide + deep) * high);
    const float seconds = std::clamp(.72f * volume / surface, .35f, 2.4f);
    // A small room answers more loudly, and a large one with less of the high notes.
    return {seconds, .2f - .012f * seconds, .22f + .11f * seconds};
}

float Reverb::Line::turn(float in) {
    const float out = std::exchange(samples[at], in);
    at = at + 1 < samples.size() ? at + 1 : 0;
    return out;
}

Reverb::Reverb(int sampleRate) : rate_(sampleRate) {
    for (std::size_t i = 0; i < kDiffusers; ++i)
        diffusers_[i].samples.resize(static_cast<std::size_t>(kDiffuserSeconds[i] * rate_) | 1u);
    for (std::size_t i = 0; i < kLines; ++i)
        lines_[i].samples.resize(static_cast<std::size_t>(kLineSeconds[i] * rate_) | 1u);
}

Stereo Reverb::sample(float input) {
    if (clock_++ % kUpdate == 0) {
        const auto approach = [](float &value, float target) { value += kSettle * (target - value); };
        approach(now_.seconds, room_.seconds);
        approach(now_.share, room_.share);
        approach(now_.dull, room_.dull);
        float kept = 0;
        for (std::size_t i = 0; i < kLines; ++i) {
            feedback_[i] = static_cast<float>(std::pow(10., -3 * kLineSeconds[i] / now_.seconds));
            kept += feedback_[i] * feedback_[i] / kLines;
        }
        // A long echo is a sum of many rounds; it is not to be louder for that.
        level_ = now_.share * std::sqrt(1 - kept);
    }
    for (std::size_t i = 0; i < kDiffusers; ++i) {
        Line &line = diffusers_[i];
        const float held = line.samples[line.at], in = input + kDiffusion[i] * held;
        line.turn(in);
        input = held - kDiffusion[i] * in;
    }
    float sum = 0;
    for (std::size_t i = 0; i < kLines; ++i) {
        damped_[i] += (1 - now_.dull) * (returned_[i] - damped_[i]);
        sum += damped_[i] * feedback_[i];
    }
    // Every line passes on what it holds to all the others without gain or loss.
    Stereo out;
    for (std::size_t i = 0; i < kLines; ++i) {
        const float in = damped_[i] * feedback_[i] - 2.f / kLines * sum + input;
        returned_[i] = lines_[i].turn(in);
        (i % 2 ? out.right : out.left) += (i % 4 < 2 ? 1.f : -1.f) * returned_[i];
    }
    return {out.left * level_, out.right * level_};
}
