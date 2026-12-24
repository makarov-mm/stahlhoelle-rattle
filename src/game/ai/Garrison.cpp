// The Rattle worker moves the enemies: battle.rs and the files around it in rattle/stahl/src. This side keeps their
// state and tells the rest of the game about it.
#include "game/ai/Garrison.h"
#include "game/Items.h"
#include "platform/RattleLink.h"
#include "world/Scene.h"
#include "world/Twin.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace {
// What can happen to the enemies. rattle/stahl/src has these numbers in dispatch.rs, breeds.rs and enemies.rs.
enum class Action { Tick = 1, Wound, React, Blast, BreakOut, Call };
static_assert(int(Act::Stand) == 0 && int(Act::Walk) == 1 && int(Act::Run) == 2 && int(Act::Attack) == 3 &&
              int(Act::Pain) == 4 && int(Act::Death) == 5 && int(Act::Count) == 6);
static_assert(int(Noise::Attack) == 0 && int(Noise::Pain) == 1 && int(Noise::Death) == 2 && int(Noise::Alert) == 3);
static_assert(kSubFrames == 3 && kFramesPerSecond == 10 && kSpecimenLeapClip.count == 6 && kCrawler == 3);

constexpr float kLongestLeap = .62f; // LEAP_SECONDS in battle.rs

template <class... Values> rattle::Writer about(Action action, const Values &...values) {
    rattle::Writer request(rattle::Request::Dispatch);
    request(action, values...);
    return request;
}

void readEvents(rattle::Reader &from, Combat &combat) {
    combat.damage += from.real();
    if (from.flag())
        combat.damageFrom = from.vector();
    for (auto left = from.count(6); left > 0; --left) {
        auto &heard = combat.heard.emplace_back();
        from(heard.noise, heard.at, heard.kind, heard.voice);
    }
    for (auto left = from.count(4); left > 0; --left) {
        auto &grenade = combat.grenades.emplace_back();
        from(grenade.at, grenade.damage);
    }
    for (auto left = from.count(4); left > 0; --left) {
        auto &fall = combat.falls.emplace_back();
        from(fall.kind, fall.at);
    }
    for (auto left = from.count(4); left > 0; --left) {
        auto &wound = combat.blastWounds.emplace_back();
        from(wound.at, wound.fluid);
    }
}

// The box of a living fish follows its model.
Box fishBox(const Scene &scene, const Placement &fish) {
    const auto &[lo, hi] = scene.fishFrames.at(fish.frame);
    const Vec3 middle = fish.origin + fish.toWorld((lo + hi) * .5f), half = (hi - lo) * .5f;
    const Vec3 extent{std::abs(fish.x.x) * half.x + std::abs(fish.z.x) * half.z, half.y * fish.y.y,
                      std::abs(fish.x.z) * half.x + std::abs(fish.z.z) * half.z};
    return {middle - extent, middle + extent};
}
} // namespace

SpecimenProfile specimenProfile(int room, bool mature) {
    const unsigned variant = mature ? 1u : room == sector::intake ? 2u : kCrawler;
    return {variant, kSpecimenBreeds[variant - 1].health * enemyHealthScale()};
}

void Garrison::writeState(rattle::Writer &to, int level) {
    static_assert(int(Mode::Duty) == 0 && int(Mode::Hunt) == 1 && int(Mode::Attack) == 2 && int(Mode::Pain) == 3 &&
                  int(Mode::Dying) == 4 && int(Mode::Dead) == 5 && int(Mode::Evade) == 6 && int(Mode::Traverse) == 7 &&
                  int(Mode::Count) == 8);
    to(waves_, boss_ ? *boss_ + 1 : 0, bossMax_, levelPatrols[level].size());
    for (const auto i : levelPatrols[level]) {
        Enemy &enemy = enemies_[i];
        enemy.fields(to);
        to(enemy.way.size());
        for (const Vec3 &point : enemy.way)
            to(point);
    }
    for (Projectile &shot : projectiles_)
        shot.fields(to);
}

void Garrison::readState(rattle::Reader &from, Scene &scene, int level) {
    from(waves_);
    const unsigned boss = from.below(enemies_.size() + 1);
    boss_ = boss ? std::optional<std::size_t>(boss - 1) : std::nullopt;
    from(bossMax_);
    for (const auto i : levelPatrols[level]) {
        Enemy &enemy = enemies_[i];
        enemy.fields(from);
        // Either a new way, or the length of what is left of the old one.
        if (from.flag()) {
            enemy.way.resize(from.count(3));
            for (Vec3 &point : enemy.way)
                from(point);
        } else
            enemy.way.erase(enemy.way.begin(), enemy.way.end() - from.below(enemy.way.size() + 1));
        // How it is drawn, and the box that shots hit, unless both are as before.
        if (!from.flag())
            continue;
        const Placement placement = readPlacement(from);
        Box &box = scene.collision[scene.firstMovingBox + i];
        from(box.lo, box.hi);
        if (spawns[i].kind == Kind::Rotfish && !enemy.specimen && alive(enemy.mode))
            box = fishBox(scene, placement);
        scene.place(scene.slots.enemies + static_cast<unsigned>(i), placement);
    }
    for (std::size_t k = 0; k < projectiles_.size(); ++k) {
        projectiles_[k].fields(from);
        if (from.flag())
            scene.place(scene.slots.bolts + static_cast<unsigned>(k), readPlacement(from));
    }
}

unsigned Garrison::dispatch(Scene &scene, int level, rattle::Writer request, Combat &combat) {
    writePlace(request, scene);
    request(level, enemyHealthScale(), healthFactor, sightFactor, noiseTime);
    // Usually the state is still that of the worker's last reply.
    auto &memory = scene.twin->memory;
    const bool known = memory.state == state_ && memory.level == level;
    request(!known);
    if (!known)
        writeState(request, level);
    const auto reply = rattle::exchange(request.bytes);
    static unsigned states;
    state_ = ++states;
    memory = {state_, level};

    rattle::Reader from(reply);
    const unsigned answer = from.word();
    readEvents(from, combat);
    from(noiseTime);
    readState(from, scene, level);
    from.finish();
    return answer;
}

void Garrison::tick(Scene &scene, Vec3 player, float dt, Combat &combat) {
    dispatch(scene, sectors[sectorAt(player)].level, about(Action::Tick, player, dt), combat);
}

unsigned Garrison::wave(Scene &scene, Vec3 player, int level, unsigned number, bool bossRush) {
    Combat silence;
    return dispatch(scene, level, about(Action::Call, player, number, bossRush), silence);
}

bool Garrison::releaseSpecimen(Scene &scene, unsigned pod, Combat &combat) {
    const auto &[room, centre, forward, landing, mature, behindWall] = scene.pods[pod];
    return dispatch(scene, sectors[room].level, about(Action::BreakOut, room, centre, forward, landing, mature),
                    combat) != 0;
}

float Garrison::nearest(const Scene &scene, Vec3 origin, Vec3 direction, float limit) const {
    for (std::size_t i = 0; i < enemies_.size(); ++i)
        if (standing(i))
            limit = scene.collision[scene.firstMovingBox + i].enteredBy(origin, direction, limit);
    return limit;
}

std::optional<WoundFluid> Garrison::shoot(Scene &scene, Vec3 eye, Vec3 direction, float reach, float damage,
                                          Combat &combat) {
    std::optional<std::size_t> hit;
    for (std::size_t i = 0; i < enemies_.size(); ++i) {
        if (!standing(i))
            continue;
        const float distance = scene.collision[scene.firstMovingBox + i].enteredBy(eye, direction, reach);
        if (distance < reach) {
            reach = distance;
            hit = i;
        }
    }
    if (!hit)
        return std::nullopt;
    const int level = sectors[spawnRooms[*hit]].level;
    const auto &patrols = levelPatrols[level];
    const auto number = std::ranges::find(patrols, *hit) - patrols.begin();
    dispatch(scene, level, about(Action::Wound, number, damage), combat);
    return enemies_[*hit].specimen ? WoundFluid::Acid : WoundFluid::Blood;
}

void Garrison::reactToShot(Scene &scene, Vec3 origin, Vec3 direction, float distance, Combat &combat) {
    if (const int level = sectors[sectorAt(origin)].level; remaining(level))
        dispatch(scene, level, about(Action::React, origin, direction, distance), combat);
}

void Garrison::blast(Scene &scene, Vec3 centre, float radius, float damage, Combat &combat) {
    if (const int level = sectors[sectorAt(centre)].level; remaining(level))
        dispatch(scene, level, about(Action::Blast, centre, radius, damage), combat);
}

std::vector<Garrison::ActiveSpecimen> Garrison::activeSpecimens() const {
    std::vector<ActiveSpecimen> out;
    for (std::size_t i = 0; i < enemies_.size(); ++i)
        if (enemies_[i].specimen)
            out.push_back({static_cast<int>(i), enemies_[i].specimen});
    return out;
}

bool Garrison::plausible() const {
    for (std::size_t i = 0; i < enemies_.size(); ++i) {
        const Enemy &e = enemies_[i];
        if (e.specimen > kSpecimenBreeds.size() || e.leap < 0 || e.leap > kLongestLeap ||
            (e.specimen && (spawns[i].portalGuard || spawns[i].kind == Kind::Rotfish)) ||
            (e.mode == Mode::Traverse && (e.specimen != kCrawler || e.way.empty() || e.way.size() > 4)))
            return false;
    }
    return true;
}

bool Garrison::hunting(const Door &door, float distance) const {
    return std::ranges::any_of(levelPatrols[sectors[door.a].level], [&](std::size_t i) {
        const auto &enemy = enemies_[i];
        return enemy.aware && alive(enemy.mode) && std::abs(enemy.position.y - door.base) < 2.f &&
               door.distance(enemy.position) < distance;
    });
}

void Garrison::glow(std::vector<gpu::Lamp> &lamps) const {
    if (boss_ && bossHealth() > 0 && lamps.size() < gpu::kFlashes) {
        const auto p = enemies_[*boss_].position;
        lamps.push_back({{p.x, p.y + 1.3f, p.z, .35f},
                         bossHealth() > .5f ? gpu::vec4{2, 4, 9, 0} : gpu::vec4{18, .4f, .1f, 0},
                         {}});
    }
    for (const Projectile &shot : projectiles_)
        if (shot.life > 0 && lamps.size() < gpu::kFlashes)
            lamps.push_back({{shot.position.x, shot.position.y, shot.position.z, .1f}, {5, 1.5f, .3f, 0}, {}});
}

void Garrison::appendStanding(int level, std::vector<Body> &bodies) const {
    for (const auto i : levelPatrols[level])
        if (spawns[i].kind != Kind::Rotfish && standing(i) && enemies_[i].leap <= 0)
            bodies.push_back({enemies_[i].position, activeBreed(i).halfWidth, activeBreed(i).height});
}

unsigned Garrison::remaining(int level) const {
    return static_cast<unsigned>(std::ranges::count_if(levelPatrols[level], [&](auto i) { return standing(i); }));
}

unsigned Garrison::guardsLeft(int level) const {
    return static_cast<unsigned>(std::ranges::count_if(
        levelPatrols[level], [&](auto i) { return spawns[i].portalGuard && alive(enemies_[i].mode); }));
}

Garrison::Tally Garrison::tally(int level) const {
    Tally tally{};
    for (const auto i : levelPatrols[level]) {
        ++tally.all;
        tally.fallen += !alive(enemies_[i].mode);
    }
    return tally;
}

unsigned Garrison::fallen() const {
    return static_cast<unsigned>(std::ranges::count_if(enemies_, [](const Enemy &e) { return !alive(e.mode); }));
}
