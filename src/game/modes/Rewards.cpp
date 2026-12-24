#include "game/Challenge.h"
#include "game/Station.h"
#include "levels/Objectives.h"
#include "world/Scene.h"
#include <algorithm>
#include <cmath>
#include <format>
#include <random>

namespace {
constexpr std::array kPerks{
    "LIFE STEAL", "FAST RELOAD",    "ARMOUR REGEN",   "ARMOUR PLATE",        "AMMO CRATE",
    "WARD",       "RARE - VAMPIRE", "RARE - SALVAGE", "CURSED - BLOOD PACT", "CURSED - OVERDRIVE"};
constexpr std::array kPrices{30u, 40u, 50u, 100u, 0u};

constexpr float kMinReloadFactor = .45f, kReloadStep = .15f;
float reloadFactor(unsigned stacks) { return std::max(kMinReloadFactor, 1.f - float(stacks) * kReloadStep); }

} // namespace

void Challenge::supply(Loadout &kit) {
    for (std::size_t i = 0; i < supplies.size(); ++i)
        kit.ammo[i] = std::min(supplies[i].most, kit.ammo[i] + supplies[i].box);
}

void Challenge::nextFloor(Station &s) {
    previousKills_ = s.kills;
    s.reloadFactor = reloadFactor(haste_);
    s.noMedkits = curses_ > 0;
    if (type == GameType::Expedition)
        s.setEnemyHealth(1.f + .12f * float(floor - 1) + .15f * curses_);
}

void Challenge::offerPerks() {
    std::vector pool{Perk::Leech, Perk::Reload, Perk::Repair, Perk::Armour, Perk::Supply, Perk::Ward};
    std::mt19937 rng(seed ^ (floor * 37u));
    if (rng() % 100 < 55)
        pool.push_back(rng() % 2 ? Perk::Vampire : Perk::Salvage);
    if (floor >= 2 && rng() % 100 < 50)
        pool.push_back(haste_ < 3 && rng() % 2 ? Perk::Overdrive : Perk::Pact);
    auto last = pool.end();
    if (reloadFactor(haste_) == kMinReloadFactor)
        last = std::remove(pool.begin(), last, Perk::Reload);
    std::shuffle(pool.begin(), last, rng);
    std::copy_n(pool.begin(), choices.size(), choices.begin());
}

std::vector<std::string> Challenge::offers() const {
    if (type == GameType::Expedition)
        return {kPerks[int(choices[0])], kPerks[int(choices[1])], kPerks[int(choices[2])]};
    if (type == GameType::BossRush)
        return {"HEAL 30", "REPLENISH AMMO", "ARMOUR 40"};
    return {"HEAL 30 - 30 CR", "AMMO - 40 CR", "ARMOUR - 50 CR", "NEW GUN - 100 CR", "NEXT WAVE"};
}

bool Challenge::choose(int index, Station &s, Scene &scene, Vec3 feet) {
    if (!between || index < 0 || index >= int(offers().size()))
        return false;
    auto &kit = s.loadout;
    if (type == GameType::Expedition) {
        switch (choices[index]) {
        case Perk::Leech:
            ++leech_;
            break;
        case Perk::Reload:
            ++haste_;
            break;
        case Perk::Repair:
            ++repair_;
            break;
        case Perk::Armour:
            kit.armour = 100;
            break;
        case Perk::Supply:
            supply(kit);
            supply(kit);
            break;
        case Perk::Vampire:
            leech_ += 2;
            break;
        case Perk::Salvage:
            ++salvage_;
            break;
        case Perk::Pact:
            ++curses_;
            leech_ += 3;
            repair_ += 2;
            break;
        case Perk::Overdrive:
            ++curses_;
            haste_ += 2;
            kit.armour = 100;
            break;
        case Perk::Ward:
            s.protection = 30;
            break;
        default:
            break;
        }
        ++floor;
        stage = (stage + 1) % kLevels;
    } else {
        const bool shop = type == GameType::Survival;
        if (shop && credits < kPrices[index])
            return false;
        if (index == 0) {
            if (shop && kit.health >= 100)
                return false;
            kit.health = std::min(100.f, kit.health + 30);
        }
        if (index == 1) {
            const auto before = kit.ammo;
            supply(kit);
            if (shop && kit.ammo == before)
                return false;
        }
        if (index == 2) {
            if (shop && kit.armour >= 100)
                return false;
            kit.armour = std::min(100.f, kit.armour + 40);
        }
        if (index == 3) {
            auto slot = std::ranges::find(kit.owned, false);
            if (slot == kit.owned.end())
                return false;
            *slot = true;
            kit.weapon = static_cast<Weapon>(slot - kit.owned.begin());
            supply(kit);
        }
        if (shop && index < 4) {
            credits -= kPrices[index];
            return true;
        }
        if (!s.startWave(scene, feet, stage, ++wave, !shop))
            end(false, "NO SAFE SPAWN");
    }
    shopping = false;
    between = false;
    return true;
}
