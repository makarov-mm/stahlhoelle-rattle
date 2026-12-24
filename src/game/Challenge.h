#pragma once
#include "core/Vec3.h"
#include <array>
#include <string>
#include <vector>

class Station;
struct Scene;
struct Loadout;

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

enum class Perk {
    Leech,
    Reload,
    Repair,
    Armour,
    Supply,
    Ward,
    Vampire,
    Salvage,
    Pact,
    Overdrive,
    Count
};

struct Challenge {
    GameType type = GameType::Campaign;
    unsigned seed{}, floor = 1, wave = 1, kills{}, cleared{}, credits{}, loot{};
    int stage{};
    double seconds{};
    float charge = 100.f;
    bool light = true, finished{}, victory{}, between{};
    std::array<Perk, 3> choices{};
    std::vector<Vec3> targets;
    unsigned relay{};
    std::string outcome;
    [[nodiscard]] bool active() const { return type != GameType::Campaign; }
    [[nodiscard]] bool arena() const { return type == GameType::Deathmatch || type == GameType::Infection; }
    [[nodiscard]] bool waves() const { return type == GameType::Survival || type == GameType::BossRush; }
    static constexpr float extractionLimit = 720.f;
    [[nodiscard]] bool lockdown() const { return type == GameType::Extraction && seconds >= extractionLimit - 60; }
    [[nodiscard]] bool field() const { return type == GameType::Extraction || type == GameType::Blackout; }
    [[nodiscard]] static unsigned today();
    [[nodiscard]] static int dailyLevel(unsigned day);
    [[nodiscard]] static std::string dailyRule(unsigned day);
    bool shopping{}, siren{};
    Vec3 kiosk{};
    bool openShop(const Scene &, Vec3);
    void environment(Station &, Scene &, Vec3, float);
    bool rewardReady() const { return between && (type != GameType::Survival || shopping); }
    void begin(Station &, Scene &, Modifier);
    void nextFloor(Station &);
    void update(Station &, float dt);
    void catchUp(Station &, double skipped);
    bool interact(const Scene &, Vec3 feet);
    void end(bool won, std::string reason);
    [[nodiscard]] Vec3 target(Vec3 feet) const;
    [[nodiscard]] std::string hint(const Scene &, Vec3 feet) const;
    [[nodiscard]] std::string status(const Station &) const;
    [[nodiscard]] std::vector<std::string> offers() const;
    bool choose(int index, Station &, Scene &, Vec3 feet);
    [[nodiscard]] unsigned score() const;
    [[nodiscard]] std::vector<std::string> results() const;

private:
    void beginField(Station &);
    static void supply(Loadout &);
    void offerPerks();
    unsigned previousKills_{}, leech_{}, repair_{}, haste_{};
    float bonusTime_{}, hazardClock_{}, nextSiren_{};
    unsigned curses_{}, salvage_{}, event_{}, lastWave_{};
    Vec3 strike_{};
    void waveEvent(Station &);
};
