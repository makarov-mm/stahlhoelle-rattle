#pragma once
// The echo of the room around the player: eight delay lines that feed one another, so that a sound comes back ever
// more often and ever more faintly.

#include "audio/SceneryAudio.h"

#include <array>
#include <cstddef>
#include <vector>

struct Sector;

// What a room does to sound.
struct Acoustics {
    float seconds = .8f; // until the echo has died away, by 60 dB
    float share = .15f;  // of the sound that the walls send back
    float dull = .35f;   // how fast the high notes are lost, 0 .. 1

    // By the rule of Sabine: the larger the room, the longer it rings.
    [[nodiscard]] static Acoustics of(const Sector &room);
};

class Reverb {
  public:
    explicit Reverb(int sampleRate);
    // The room to sound like; the change takes a moment, as the door between two rooms is open.
    void enter(const Acoustics &room) { room_ = room; }
    // The echo of everything that has been put in, one sample at a time.
    Stereo sample(float input);

  private:
    struct Line {
        std::vector<float> samples;
        std::size_t at{};
        // Puts a sample in, and takes out the one from the length of the line ago.
        float turn(float in);
    };
    static constexpr std::size_t kLines = 8, kDiffusers = 4, kUpdate = 64; // samples between two looks at the room

    int rate_;
    Acoustics room_, now_;
    std::array<Line, kDiffusers> diffusers_; // blur a click into a wash before it starts to go round
    std::array<Line, kLines> lines_;
    std::array<float, kLines> returned_{}, damped_{}, feedback_{};
    float level_{};
    std::size_t clock_{};
};
