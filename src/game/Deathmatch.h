#pragma once
// A match against bots. The Rattle worker keeps the match and decides what the bots do: contest.rs, bot.rs and the
// files around them in rattle/stahl/src. This side knows what can be seen of it.

#include "game/Loadout.h"
#include "game/ai/Garrison.h"

#include <array>
#include <optional>
#include <string>
#include <vector>

class Station;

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

    // Everybody appears in the first tick.
    Deathmatch(Scene &, int level, unsigned seed, bool infection = false, ArenaRules rules = {});
    void tick(Station &, Scene &, Vec3 player, float dt);
    // Takes time off the clock that the game has skipped.
    void skip(double seconds) { skipped_ += static_cast<float>(seconds); }
    // Somebody has made a noise that carries as far as `range`.
    void hear(Scene &, int source, Vec3 at, float range);
    void damage(Station &, Scene &, int victim, int shooter, float amount, std::optional<Vec3> from = {});
    // Distance at which a shot meets somebody who is no ally, or `reach`.
    [[nodiscard]] float trace(Vec3 eye, Vec3 dir, float reach, int shooter, int &victim) const;

    [[nodiscard]] int size() const { return static_cast<int>(fighters_.size()); }
    [[nodiscard]] Vec3 position(int id) const { return fighters_[id].feet; }
    [[nodiscard]] bool alive(int id) const { return fighters_[id].alive; }
    [[nodiscard]] bool infected(int id) const { return fighters_[id].infected; }
    [[nodiscard]] int frags(int id) const { return fighters_[id].frags; }
    [[nodiscard]] int humans() const;
    [[nodiscard]] bool allies(int a, int b) const {
        return infection_ && a >= 0 && b >= 0 && infected(a) == infected(b);
    }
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
    struct News;
    // Tells the worker what has happened, and takes over what can be seen of the match after that.
    News consult(Scene &, rattle::Writer request);
    // Lets the rest of the game know, and carries out the bots' shots.
    void report(Station &, Scene &, const News &);
    [[nodiscard]] std::vector<int> standings() const;

    bool infection_;
    float remaining_{}, transformation_{}, skipped_{};
    std::vector<Fighter> fighters_;
};
