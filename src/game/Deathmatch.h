#pragma once
// A match against bots. The Rattle worker keeps the match and decides what the bots do: contest.rs, bot.rs and the
// files around them in rattle/stahl/src. This side knows what can be seen of it.

#include "core/Vec3.h"
#include "game/Breeds.h"

#include <array>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace rattle {
class Reader;
}

struct ArenaRules {
    int minutes = 10, bots = 5, skill = 1;
    void change(int row, int direction);
    [[nodiscard]] std::vector<std::string> lines() const;
};

class Deathmatch {
  public:
    static constexpr int botCount = 5, participants = botCount + 1;
    // A fighter cannot die more than once every four seconds (respawn plus protection).
    static constexpr int bodiesPerFighter = 2;
    static constexpr Clip deathClip{41, 9};
    static constexpr unsigned crumbleFrames = 20;
    static constexpr std::array names{"YOU", "COBALT", "RUST", "JADE", "GOLD", "VIOLET"};
    static constexpr int evacuation = 180, incubation = 8; // seconds

    explicit Deathmatch(bool infection) : infection_(infection) {}
    // Takes over how the match stands from the worker.
    void read(rattle::Reader &);
    // Takes time off the clock that the game has skipped.
    void skip(double seconds) { skipped_ += static_cast<float>(seconds); }
    // The time that the worker doesn't know of yet, seconds.
    [[nodiscard]] float takeSkipped() { return std::exchange(skipped_, 0.f); }

    [[nodiscard]] int size() const { return static_cast<int>(fighters_.size()); }
    [[nodiscard]] Vec3 position(int id) const { return fighters_[id].feet; }
    [[nodiscard]] bool alive(int id) const { return fighters_[id].alive; }
    [[nodiscard]] bool infected(int id) const { return fighters_[id].infected; }
    [[nodiscard]] int frags(int id) const { return fighters_[id].frags; }
    [[nodiscard]] int humans() const;
    // Seconds that the player still takes to turn into a mutant.
    [[nodiscard]] float transformation() const { return transformation_; }
    [[nodiscard]] float remaining() const { return remaining_; } // seconds
    [[nodiscard]] bool finished() const { return remaining_ <= 0; }
    [[nodiscard]] bool playerWon() const;
    [[nodiscard]] std::string status() const;
    [[nodiscard]] std::vector<std::string> results() const;
    // Where the player has appeared, until the caller has set him down there.
    std::optional<Vec3> playerSpawn;

  private:
    friend struct DeathmatchCheck;
    struct Fighter {
        Vec3 feet;
        bool alive{}, infected{};
        int frags{}, deaths{};
    };
    [[nodiscard]] std::vector<int> standings() const;

    bool infection_;
    float remaining_{}, transformation_{}, skipped_{};
    std::vector<Fighter> fighters_;
};
