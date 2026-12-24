#pragma once
// The game modes. The Rattle worker plays the challenges by their rules: challenge.rs, missions.rs and hazards.rs in
// rattle/stahl/src. This side knows how a run stands, and puts that into words.

#include "core/Vec3.h"

#include <array>
#include <string>
#include <vector>

class Station;

namespace rattle {
class Reader;
}

enum class GameType {
    Survival,
    Blackout,
    Expedition,
    Daily,
    BossRush,
    Extraction,
    Infection,
    Deathmatch,
    Campaign
};

inline constexpr std::array kModes {
    "SURVIVAL",
    "BLACKOUT",
    "EXPEDITION",
    "DAILY CHALLENGE",
    "BOSS RUSH",
    "EXTRACTION",
    "INFECTION",
    "DEATHMATCH"
};

inline constexpr std::array kModeHints {
    "HOLD THE HALL - BUY SUPPLIES BETWEEN WAVES",
    "E - SWITCH LIGHT OR RESTORE THREE RELAYS",
    "CLEAR FLOORS - CHOOSE A PERK - ONE LIFE",
    "ONE UTC MAP AND RULE SET FOR EVERYONE",
    "FIVE ENCOUNTERS - ONE LIFE",
    "E - LOOT LOCKS AND RETURN IN 12 MINUTES",
    "SURVIVE OR INFECT THE CREW IN THREE MINUTES",
    "CHOOSE TIME, BOTS AND DIFFICULTY"
};

static_assert(kModes.size() == static_cast<unsigned>(GameType::Campaign) && kModeHints.size() == kModes.size());

enum class Modifier {
    Standard,
    Leech,
    FastHands,
    IronSkin
};

inline constexpr std::array kModifiers {
    "STANDARD",
    "LIFE STEAL",
    "FAST RELOAD",
    "ARMOUR REGEN"
};

// What the player has chosen in the menu.
struct Trial {
    GameType type = GameType::Campaign;
    unsigned seed{};
    int stage{}; // the level

    [[nodiscard]] bool active() const { return type != GameType::Campaign; }
    [[nodiscard]] bool arena() const { return type == GameType::Deathmatch || type == GameType::Infection; }
    [[nodiscard]] bool waves() const { return type == GameType::Survival || type == GameType::BossRush; }
    [[nodiscard]] bool field() const { return type == GameType::Extraction || type == GameType::Blackout; }
};

// How that stands. An expedition goes on to other levels and seeds.
struct Challenge : Trial {
    unsigned floor = 1, wave = 1, kills{}, cleared{}, credits{}, loot{}, score{};
    float seconds{};
    bool light = true, dark{}; // whether the player's lamp is on, and whether he needs it
    bool finished{}, victory{};
    bool between{};   // the next wave or floor hasn't begun
    bool halted{};    // the run is over, or the player has to choose something
    bool lockdown{};  // the last minute of an extraction
    bool siren{};     // it has gone off since the caller last cleared this
    float reload = 1; // what the rules multiply the time to reload with
    Vec3 goal{};      // where the player should go next
    std::string outcome;

    Challenge() = default;
    explicit Challenge(const Trial &chosen) : Trial(chosen) {}

    [[nodiscard]] bool shopOpen() const { return type == GameType::Survival && between; }

    [[nodiscard]] static unsigned today();
    [[nodiscard]] static int dailyLevel(unsigned day);
    [[nodiscard]] static std::string dailyRule(unsigned day);

    // Takes over how the run stands from the worker.
    void read(rattle::Reader &);
    void giveUp();
    // What the player should do in a mission or on his way to the shop.
    [[nodiscard]] std::string hint() const;
    [[nodiscard]] std::string status(const Station &) const;
    [[nodiscard]] std::vector<std::string> offers() const;
    [[nodiscard]] std::vector<std::string> results() const;

  private:
    // The numbers of missions.rs.
    enum class Advice {
        Nothing,
        OpenShop,
        ToShop,
        Move,
        Evacuate,
        Return,
        Relay,
        ToRelay,
        Sample,
        ToSample,
        Lockdown,
        Count
    };
    std::array<unsigned, 3> choices_{}; // the perks after a floor
    unsigned curses_{}, relays_{}, targets_{}, event_{};
    float charge_ = 100; // percent
    Advice advice_{};
    unsigned distance_{}, home_{}; // metres to the goal and to the way out
};
