#include "game/Challenge.h"

#include "game/Station.h"
#include "platform/RattleLink.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <format>
#include <string_view>

namespace {
constexpr unsigned kBossRounds = 5;
constexpr unsigned kExtractionLimit = 720; // seconds
// The numbers of challenge.rs and hazards.rs.
constexpr std::array kDailyRules{"NO MEDKITS", "DOUBLE ENEMY HEALTH", "QUICK RELOAD", "SLOW RELOAD"};
constexpr std::array kPerks{
    "LIFE STEAL", "FAST RELOAD",    "ARMOUR REGEN",   "ARMOUR PLATE",        "AMMO CRATE",
    "WARD",       "RARE - VAMPIRE", "RARE - SALVAGE", "CURSED - BLOOD PACT", "CURSED - OVERDRIVE"};
constexpr std::array kOutcomes{"",         "YOU FELL",        "NO SAFE SPAWN",  "NO ACCESSIBLE LOCKS",
                               "LOCKDOWN", "BOSSES DEFEATED", "DAILY COMPLETE", "EVACUATED"};
constexpr std::array kEvents{"", " SURGE", " DARK", " CACHE"};
static_assert(int(GameType::Survival) == 0 && int(GameType::Blackout) == 1 && int(GameType::Expedition) == 2 &&
              int(GameType::Daily) == 3 && int(GameType::BossRush) == 4 && int(GameType::Extraction) == 5);
static_assert(int(Modifier::Standard) == 0 && int(Modifier::Leech) == 1 && int(Modifier::FastHands) == 2 &&
              int(Modifier::IronSkin) == 3);

std::string clockText(float time) {
    const auto seconds = static_cast<unsigned>(std::max(0.f, time));
    return std::format("{}:{:02}", seconds / 60, seconds % 60);
}
} // namespace

unsigned Challenge::today() {
    using namespace std::chrono;
    return static_cast<unsigned>(std::chrono::floor<days>(system_clock::now()).time_since_epoch().count());
}

int Challenge::dailyLevel(unsigned day) { return static_cast<int>((day * 2654435761u) % kLevels); }

std::string Challenge::dailyRule(unsigned day) { return kDailyRules[day % kDailyRules.size()]; }

void Challenge::read(rattle::Reader &from) {
    seed = from.word();
    stage = static_cast<int>(from.below(kLevels));
    from(floor, wave, kills, cleared, credits, loot, score, seconds);
    outcome = kOutcomes[from.below(kOutcomes.size())];
    finished = !outcome.empty();
    from(victory, between, halted);
    for (unsigned &choice : choices_)
        choice = from.below(kPerks.size());
    from(curses_, relays_, targets_, charge_, light, dark, lockdown);
    event_ = from.below(kEvents.size());
    from(reload);
    siren |= from.flag();
    from(advice_, goal, distance_, home_);
}

void Challenge::giveUp() {
    finished = true;
    victory = false;
    outcome = "RUN ENDED";
}

std::string Challenge::hint() const {
    switch (advice_) {
    case Advice::OpenShop:
        return "E - OPEN SHOP";
    case Advice::ToShop:
        return std::format("SHOP  {} M", distance_);
    case Advice::Move:
        return "MOVE INTO VIEW";
    case Advice::Evacuate:
        return "E - EVACUATE";
    case Advice::Return:
        return std::format("RETURN TO ENTRY  {} M", home_);
    case Advice::Relay:
        return "E - POWER RELAY";
    case Advice::ToRelay:
        return std::format("RELAY {} M   E - LIGHT", distance_);
    case Advice::Sample:
        return "E - SECURE SAMPLE";
    case Advice::ToSample:
        return std::format("SAMPLE {} M   EXIT {} M", distance_, home_);
    case Advice::Lockdown:
        return std::format("LOCKDOWN - EXIT {} M", home_);
    default:
        return {};
    }
}

std::string Challenge::status(const Station &s) const {
    switch (type) {
    case GameType::Survival:
        if (between)
            return std::format("RETURN TO SHOP   {} CR", credits);
        return std::format("WAVE {}{}  {} REMAIN  {} CR", wave, wave % 5 == 0 ? " BOSS" : kEvents[event_],
                           s.remaining(), credits);
    case GameType::BossRush:
        return std::format("BOSS {} OF {}   {}%  {}  {}", wave, kBossRounds, int(std::ceil(s.bossHealth() * 100)),
                           s.bossHealth() > .5f ? "PHASE 1"
                           : s.bossHealth() > 0 ? "RAGE"
                                                : "ESCORT",
                           clockText(seconds));
    case GameType::Expedition:
        return std::format("FLOOR {}   {} KILLS   {} CURSES", floor, kills, curses_);
    case GameType::Daily:
        return std::format("DAILY  {}   {}", dailyRule(seed), clockText(seconds));
    case GameType::Blackout:
        return std::format("POWER {} OF {}   LIGHT {}%", relays_, targets_, int(charge_));
    case GameType::Extraction:
        return std::format("LOOT {}   LOCKDOWN {}", loot, clockText(kExtractionLimit - seconds));
    default:
        return {};
    }
}

std::vector<std::string> Challenge::offers() const {
    if (type == GameType::Expedition)
        return {kPerks[choices_[0]], kPerks[choices_[1]], kPerks[choices_[2]]};
    if (type == GameType::BossRush)
        return {"HEAL 30", "REPLENISH AMMO", "ARMOUR 40"};
    return {"HEAL 30 - 30 CR", "AMMO - 40 CR", "ARMOUR - 50 CR", "NEW GUN - 100 CR", "NEXT WAVE"};
}

std::vector<std::string> Challenge::results() const {
    return {outcome,
            kModes[static_cast<unsigned>(type)],
            "",
            std::format("SCORE  {}", score),
            std::format("KILLS  {}", kills),
            std::format("TIME  {}", clockText(seconds)),
            type == GameType::Extraction ? std::format("LOOT BANKED  {}", victory ? loot : 0)
                                         : std::format("STAGES CLEARED  {}", cleared)};
}
