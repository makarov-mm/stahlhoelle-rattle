#include "game/Deathmatch.h"
#include "game/Station.h"
#include "levels/Objectives.h"
#include "platform/RattleLink.h"
#include "world/Scene.h"
#include "world/Twin.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <numeric>
#include <utility>

namespace {
// What can happen in a match. rattle/stahl/src has these numbers in bout.rs, arms.rs and contest.rs.
enum class Action { Start = 1, Tick, Hear, Harm, Fall };
static_assert(Deathmatch::participants == 6 && Deathmatch::bodiesPerFighter == 2 && Deathmatch::deathClip.count == 9 &&
              Deathmatch::crumbleFrames == 20 && kBodyClips[0].count == 5 && kBodyClips[1].count == 6 &&
              Deathmatch::evacuation == 180 && Deathmatch::incubation == 8);
static_assert(int(StepSurface::Air) == 0 && int(StepSurface::Concrete) == 1 && int(StepSurface::Metal) == 2 &&
              int(StepSurface::Water) == 3 && int(StepSurface::Count) == 4);
// The numbers of arms.rs.
static_assert([] {
    constexpr std::array ammo{0, 0, 0, 1, 1, 2, 2, 3}, rounds{0, 1, 2, 1, 2, 1, 1, 1};
    constexpr std::array reload{.48f, .7f, .9f, .1f, .1f, .6f, .85f, .1f};
    for (std::size_t i = 0; i < guns.size(); ++i)
        if (int(guns[i].ammo) != ammo[i] || guns[i].perShot != rounds[i] || guns[i].reload != reload[i])
            return false;
    constexpr std::array box{20, 50, 5, 24}, most{100, 200, 50, 120};
    for (std::size_t i = 0; i < supplies.size(); ++i)
        if (supplies[i].box != box[i] || supplies[i].most != most[i])
            return false;
    return kHealthKit == 25 && kMaxHealth == 100 && kArmourSuit == 100 && kArmourShare == .6f;
}());

template <class... Values> rattle::Writer about(Action action, const Values &...values) {
    rattle::Writer request(rattle::Request::Bout);
    request(action, values...);
    return request;
}

constexpr Vec3 eyes{0, 1.5f, 0};
constexpr Vec3 bodyLow{-.32f, 0, -.32f}, bodyHigh{.32f, 1.72f, .32f}; // around the feet
} // namespace

struct Deathmatch::News {
    struct Fall {
        int victim, shooter; // -1: nobody
    };
    struct Shot {
        int shooter;
        Weapon weapon;
        Vec3 feet, forward, right;
    };
    float damage{}; // to the player
    std::optional<Vec3> from;
    int carrier = -1;
    std::vector<Fall> falls;
    std::vector<std::pair<StepSurface, Vec3>> steps;
    std::vector<Item> items; // that the player has picked up
    std::vector<Shot> shots;
    std::optional<float> protection; // seconds, if the player has appeared
    std::optional<Loadout> kit;      // his new one
};

Deathmatch::Deathmatch(Scene &scene, int level, unsigned seed, bool infection, ArenaRules rules)
    : infection_(infection) {
    consult(scene,
            about(Action::Start, level, seed, infection, std::clamp(rules.minutes, 1, 30) - 1,
                  std::clamp(rules.bots, 1, botCount) - 1, std::clamp(rules.skill, 0, 2), kArrivals[level].feet));
}

Deathmatch::News Deathmatch::consult(Scene &scene, rattle::Writer request) {
    writePlace(request, scene);
    const auto reply = rattle::exchange(request.bytes);
    rattle::Reader from(reply);

    News news;
    from(news.damage);
    if (from.flag())
        news.from = from.vector();
    const auto fighter = [&] { return static_cast<int>(from.below(participants + 1)) - 1; };
    news.carrier = fighter();
    news.falls.resize(from.count(2));
    for (auto &[victim, shooter] : news.falls) {
        victim = static_cast<int>(from.below(participants));
        shooter = fighter();
    }
    news.steps.resize(from.count(4));
    for (auto &[surface, at] : news.steps)
        from(surface, at);
    news.items.resize(from.count());
    for (Item &item : news.items)
        from(item);
    news.shots.resize(from.count(11));
    for (auto &[shooter, weapon, feet, forward, right] : news.shots)
        from(shooter, weapon, feet, forward, right);
    if (from.flag())
        news.protection = from.real();
    if (from.flag())
        news.kit.emplace().fields(from);

    from(remaining_, transformation_);
    fighters_.resize(from.count(7));
    for (Fighter &it : fighters_)
        from(it.feet, it.alive, it.infected, it.frags, it.deaths);
    const std::array<std::pair<unsigned, std::size_t>, 4> groups{
        {{scene.slots.enemies, botCount},
         {scene.slots.infected, botCount},
         {scene.slots.corpses, participants * bodiesPerFighter},
         {scene.slots.items, pickupCount}}};
    for (auto left = from.count(17); left > 0; --left) {
        const auto [first, count] = groups[from.below(groups.size())];
        const unsigned slot = first + from.below(count);
        scene.place(slot, readPlacement(from));
    }
    from.finish();
    return news;
}

void Deathmatch::report(Station &s, Scene &scene, const News &news) {
    if (news.carrier >= 0)
        s.notify(std::format("{} TURNED - SURVIVE", names[news.carrier]));
    for (const auto &[victim, shooter] : news.falls)
        s.notify(shooter < 0 || shooter == victim ? std::format("{} FELL", names[victim])
                                                  : std::format("{} FRAGGED {}", names[shooter], names[victim]));
    s.botSteps.append_range(news.steps);
    if (news.protection) {
        s.protection = *news.protection;
        s.dead = false;
        s.fade = s.recoil = 0;
        s.sinceShot_ = 10;
        s.feet_ = position(0);
        playerSpawn = position(0);
    }
    for (const Item item : news.items) {
        const auto weapon = std::ranges::find(weaponItems, item);
        const bool arms = weapon != weaponItems.end();
        s.taken.push_back(arms                   ? Take::Weapon
                          : item == Item::Armour ? Take::Armour
                          : item == Item::Health ? Take::Health
                                                 : Take::Ammo);
        s.notify(arms                   ? guns[1 + (weapon - weaponItems.begin())].name
                 : item == Item::Armour ? "ARMOUR"
                 : item == Item::Health ? "HEALTH"
                                        : "AMMO");
    }
    if (news.kit) {
        // Everybody starts with a shotgun.
        const Weapon before = news.protection ? Weapon::Shotgun : s.loadout.weapon;
        if (!news.items.empty() && news.kit->weapon != before) {
            s.previousWeapon_ = before;
            s.equip_ = 1.f;
        }
        s.loadout = *news.kit;
    }
    if (news.damage > 0)
        s.hurt(news.damage, news.from);
    for (const auto &[shooter, weapon, feet, forward, right] : news.shots) {
        s.botReports.emplace_back(weapon, feet);
        s.discharge(scene, {.eye = feet + eyes, .forward = forward, .right = right, .up = {0, 1, 0}}, weapon, shooter);
    }
}

void Deathmatch::tick(Station &s, Scene &scene, Vec3 player, float dt) {
    const Vec3 ahead = scene.placements[scene.slots.body].x;
    auto request = about(Action::Tick, dt, std::exchange(skipped_, 0.f), playerSpawn.value_or(player),
                         std::atan2(ahead.z, ahead.x), s.dead);
    s.loadout.fields(request);
    report(s, scene, consult(scene, std::move(request)));
}

void Deathmatch::hear(Scene &scene, int source, Vec3 at, float range) {
    consult(scene, about(Action::Hear, source, at, range));
}

void Deathmatch::damage(Station &s, Scene &scene, int victim, int shooter, float amount, std::optional<Vec3> from) {
    const bool lived = !s.dead;
    auto request = about(Action::Harm, victim, shooter + 1, amount, from.has_value());
    if (from)
        request(*from);
    report(s, scene, consult(scene, std::move(request)));
    if (lived && s.dead)
        report(s, scene, consult(scene, about(Action::Fall, shooter + 1)));
}

float Deathmatch::trace(Vec3 eye, Vec3 dir, float reach, int shooter, int &victim) const {
    victim = -1;
    for (int i = 0; i < size(); ++i) {
        if (i == shooter || allies(i, shooter) || !alive(i))
            continue;
        const Box body{position(i) + bodyLow, position(i) + bodyHigh};
        if (const float hit = body.enteredBy(eye, dir, reach); hit < reach) {
            reach = hit;
            victim = i;
        }
    }
    return reach;
}

int Deathmatch::humans() const { return static_cast<int>(std::ranges::count(fighters_, false, &Fighter::infected)); }

std::string Deathmatch::status() const {
    const int seconds = static_cast<int>(std::ceil(remaining_));
    if (infection_) {
        if (humans() == size())
            return std::format("OUTBREAK IN {} S", seconds - (evacuation - incubation));
        return std::format("{}  {}:{:02}  HUMANS {}", infected(0) ? "INFECT" : "SURVIVE", seconds / 60, seconds % 60,
                           humans());
    }
    return std::format("DEATHMATCH  {}:{:02}   FRAGS {}", seconds / 60, seconds % 60, frags(0));
}

// The fighters by frags, and those with as many by their deaths.
std::vector<int> Deathmatch::standings() const {
    std::vector<int> order(fighters_.size());
    std::iota(order.begin(), order.end(), 0);
    std::ranges::stable_sort(order, {}, [&](int id) { return std::pair(-frags(id), fighters_[id].deaths); });
    return order;
}

bool Deathmatch::playerWon() const {
    return finished() && (infection_ ? infected(0) == (humans() == 0) : standings().front() == 0);
}

std::vector<std::string> Deathmatch::results() const {
    std::vector<std::string> lines{"DEATHMATCH RESULTS", "NAME           FRAGS   DEATHS"};
    if (infection_) {
        lines[0] = humans() ? "SURVIVORS EVACUATED" : "INFECTION SPREAD";
        lines[1] = "CREW             STATUS";
        for (const int i : standings())
            lines.push_back(std::format("{:<12} {:>10}", names[i], infected(i) ? "INFECTED" : "HUMAN"));
        return lines;
    }
    for (const int i : standings())
        lines.push_back(std::format("{:<12} {:>5} {:>8}", names[i], frags(i), fighters_[i].deaths));
    return lines;
}
