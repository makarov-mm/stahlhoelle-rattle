#include "game/Challenge.h"
#include "game/Station.h"
#include "levels/Objectives.h"
#include "world/Scene.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <format>

namespace {
constexpr unsigned kBossRounds = 5;
constexpr std::array kDailyRules{"NO MEDKITS", "DOUBLE ENEMY HEALTH", "QUICK RELOAD", "SLOW RELOAD"};
std::string clockText(double time) {
    const auto seconds = static_cast<unsigned>(std::max(0., time));
    return std::format("{}:{:02}", seconds / 60, seconds % 60);
}

} // namespace

unsigned Challenge::today() {
    using namespace std::chrono;
    return static_cast<unsigned>(std::chrono::floor<days>(system_clock::now()).time_since_epoch().count());
}

int Challenge::dailyLevel(unsigned day) { return static_cast<int>((day * 2654435761u) % kLevels); }

std::string Challenge::dailyRule(unsigned day) { return kDailyRules[day % kDailyRules.size()]; }

void Challenge::begin(Station &s, Scene &scene, Modifier mod) {
    if (type == GameType::Daily) {
        stage = dailyLevel(seed);
        mod = Modifier::Standard;
        switch (seed % kDailyRules.size()) {
        case 0:
            s.noMedkits = true;
            break;
        case 1:
            s.setEnemyHealth(2);
            break;
        case 2:
            s.reloadFactor = .6f;
            break;
        case 3:
            s.reloadFactor = 1.4f;
            break;
        }
    }
    if (arena())
        return;
    if (mod == Modifier::Leech)
        leech_ = 1;
    if (mod == Modifier::FastHands)
        haste_ = 1;
    if (mod == Modifier::IronSkin)
        repair_ = 1;
    if (type != GameType::Daily)
        nextFloor(s);
    auto &kit = s.loadout;
    kit.owned[1] = true;
    kit.weapon = Weapon::Shotgun;
    kit.rounds(Ammo::Shells) = type == GameType::Blackout ? 10 : 30;
    if (waves()) {
        kiosk = kArrivals[stage].feet + Vec3{1.5f, 0, 0};
        if (type == GameType::BossRush) {
            kit.owned.fill(true);
            kit.weapon = Weapon::SuperShotgun;
            supply(kit);
            supply(kit);
        }
        if (!s.startWave(scene, kArrivals[stage].feet, stage, wave, type == GameType::BossRush))
            end(false, "NO SAFE SPAWN");
    }
    if (field())
        beginField(s);
}

void Challenge::end(bool won, std::string reason) {
    finished = true;
    victory = won;
    outcome = std::move(reason);
}

// Only deadlines use the part of a long frame discarded by the physics step limit.
void Challenge::catchUp(Station &s, double skipped) {
    if (skipped <= 0 || !active() || finished || between)
        return;
    if (s.match)
        s.match->skip(skipped);
    else if (!s.dead && !s.complete)
        seconds += skipped;
}

void Challenge::update(Station &s, float dt) {
    // Survival stays live until the player reaches the kiosk. A late hit can still end the run.
    if (!active() || arena() || finished || (between && !s.dead))
        return;
    const unsigned delta = s.kills - previousKills_;
    previousKills_ = s.kills;
    kills += delta;
    if (s.dead) {
        if (s.fade >= 1)
            end(false, "YOU FELL");
        return;
    }
    if (!s.complete)
        seconds += dt;
    if (salvage_ && delta && kills / 4 != (kills - delta) / 4)
        for (unsigned i = 0; i < salvage_; ++i)
            supply(s.loadout);
    if (leech_ && delta)
        s.loadout.health = std::min(100.f, s.loadout.health + float(leech_ * 3 * delta));
    if (repair_ && (bonusTime_ += dt) >= 1) {
        bonusTime_ -= 1;
        s.loadout.armour = std::min(100.f, s.loadout.armour + float(repair_));
    }
    if (type == GameType::Blackout) {
        charge = std::clamp(charge + (light ? -1.6f : 3.2f) * dt, 0.f, 100.f);
        if (charge <= 0)
            light = false;
        s.setVisibility(light ? 1.f : .32f);
    }
    if (type == GameType::Extraction) {
        if (seconds >= extractionLimit)
            end(false, "LOCKDOWN");
        if (lockdown())
            s.setVisibility(2.f);
    }
    if (waves() && s.remaining() == 0) {
        cleared = wave;
        credits += 30 + 10 * wave;
        if (type == GameType::BossRush && wave == kBossRounds)
            end(true, "BOSSES DEFEATED");
        else
            between = true;
    }
    if (s.complete && s.fade >= 1) {
        if (type == GameType::Daily)
            end(true, "DAILY COMPLETE");
        if (type == GameType::Expedition) {
            cleared = floor;
            between = true;
            offerPerks();
        }
    }
}

std::string Challenge::status(const Station &s) const {
    switch (type) {
    case GameType::Survival:
        if (between)
            return std::format("RETURN TO SHOP   {} CR", credits);
        return std::format("WAVE {}{}  {} REMAIN  {} CR", wave,
                           wave % 5 == 0 ? " BOSS" : std::array{"", " SURGE", " DARK", " CACHE"}[event_], s.remaining(),
                           credits);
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
        return std::format("POWER {} OF {}   LIGHT {}%", relay, targets.size(), int(charge));
    case GameType::Extraction:
        return std::format("LOOT {}   LOCKDOWN {}", loot, clockText(extractionLimit - seconds));
    default:
        return {};
    }
}

unsigned Challenge::score() const {
    const unsigned timeBonus = victory ? 10000u - std::min(9999u, unsigned(seconds)) : 0u;
    return 10 * kills + 100 * cleared + (victory ? loot : 0) + timeBonus;
}

std::vector<std::string> Challenge::results() const {
    return {outcome,
            kModes[static_cast<unsigned>(type)],
            "",
            std::format("SCORE  {}", score()),
            std::format("KILLS  {}", kills),
            std::format("TIME  {}", clockText(seconds)),
            type == GameType::Extraction ? std::format("LOOT BANKED  {}", victory ? loot : 0)
                                         : std::format("STAGES CLEARED  {}", cleared)};
}
