#include "levels/Campaign.h"
#include "game/Breeds.h"
#include "game/Items.h"
#include "levels/Objectives.h"
#include "platform/RattleLink.h"
#include "world/Scene.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace {
// rattle/stahl/src/model.rs repeats the numbers of levels, styles, enemies and items.
static_assert(kLevels == 9 && levels::Foundry == 1 && levels::Glacier == 3 && levels::Reservoir == 6);
static_assert(int(Chamber::Workshop) == 0 && int(Chamber::Gallery) == 1 && int(Chamber::Loft) == 2 &&
              int(Chamber::Machinery) == 3 && int(Chamber::Vault) == 4 && int(Chamber::Tanks) == 5 &&
              int(Chamber::Stacks) == 6 && int(Chamber::Arena) == 7 && int(Chamber::Portal) == 8 &&
              int(Chamber::Pool) == 9 && int(Chamber::Ferry) == 10 && int(Chamber::Count) == 11);
static_assert(int(Kind::Enforcer) == 0 && int(Kind::Dog) == 1 && int(Kind::Grunt) == 2 && int(Kind::Knight) == 3 &&
              int(Kind::Ogre) == 4 && int(Kind::Fiend) == 5 && int(Kind::HellKnight) == 6 &&
              int(Kind::Shambler) == 7 && int(Kind::Shalrath) == 8 && int(Kind::Scrag) == 9 &&
              int(Kind::Zombie) == 10 && int(Kind::Tarspawn) == 11 && int(Kind::Rotfish) == 12 &&
              int(Kind::Chthon) == 13 && int(Kind::OldOne) == 14 && int(Kind::Count) == 15);
static_assert(int(Item::Shotgun) == 0 && int(Item::Health) == 1 && int(Item::Shells) == 2 && int(Item::Nails) == 3 &&
              int(Item::Rockets) == 4 && int(Item::Cells) == 5 && int(Item::Armour) == 6 &&
              int(Item::SuperShotgun) == 7 && int(Item::Nailgun) == 8 && int(Item::SuperNailgun) == 9 &&
              int(Item::GrenadeLauncher) == 10 && int(Item::RocketLauncher) == 11 && int(Item::Thunderbolt) == 12 &&
              int(Item::Ward) == 13 && int(Item::Keycard) == 14 && int(Item::Count) == 15);

// The first room of a level, the guard hall and the room with the portal have names of their own.
struct Landmarks {
    std::string_view start, guardHall, portalRoom;
};
constexpr std::array<Landmarks, kLevels> landmarks{{
    {"INTAKE", "CARGO DEPOT", "GATEWAY"},
    {"CELLAR", "STABLES", "CRYPT"},
    {"ANTECHAMBER", "LIBRARY", "SANCTUM"},
    {"LANDING", "DRILL HALL", "ICE VAULT"},
    {"AIRLOCK", "ENGINE ROOM", "JUMP GATE"},
    {"THRESHOLD", "CATHEDRAL", "THRONE"},
    {"SPILLWAY", "PENSTOCK", "OUTFALL"},
    {"RECEIVING", "CUSTODIANS", "MEMORY GATE"},
    {"BREACH", "PRAETORIANS", "LAST GATE"},
}};
// The others are called after their style.
constexpr std::array<std::string_view, static_cast<std::size_t>(Chamber::Count)> styleNames{
    "WORKSHOP", "CROSS GALLERY", "FREIGHT LOFT", "VENTILATION",     "STRONGROOM",    "CISTERN",
    "STACKS",   "WATCH HALL",    "PORTAL",       "WATER TREATMENT", "TRANSFER DOCK",
};

template <class Enum> Enum readEnum(rattle::Reader &from) {
    return static_cast<Enum>(from.below(static_cast<std::size_t>(Enum::Count)));
}

RoomRect readRect(rattle::Reader &from) {
    const float x0 = from.real(), x1 = from.real(), z0 = from.real(), z1 = from.real();
    return {x0, x1, z0, z1};
}

Sector readSector(rattle::Reader &from) {
    Sector room{};
    room.style = readEnum<Chamber>(from);
    const RoomRect outline = readRect(from);
    room.x0 = outline.x0;
    room.x1 = outline.x1;
    room.z0 = outline.z0;
    room.z1 = outline.z1;
    room.roof = from.real();
    room.level = static_cast<int>(from.below(kLevels));
    room.bay = readRect(from);
    room.plots = static_cast<int>(from.below(room.hallPlots.size() + 1));
    room.mainSection = readRect(from);
    for (RoomRect &plot : room.hallPlots)
        plot = readRect(from);
    room.base = from.real();
    room.storey = static_cast<int>(from.word());
    room.stairwell = from.flag();
    room.name = room.stairwell ? "STAIRWELL" : styleNames[static_cast<std::size_t>(room.style)];
    return room;
}

Door readDoor(rattle::Reader &from) {
    Door door{};
    door.a = static_cast<int>(from.below(sector::count));
    door.b = static_cast<int>(from.below(sector::count));
    door.x = from.real();
    door.z = from.real();
    door.alongX = from.flag();
    door.base = from.real();
    return door;
}

Objective readObjective(rattle::Reader &from) {
    Objective objective{};
    objective.start = static_cast<int>(from.below(sector::count));
    objective.guardHall = static_cast<int>(from.below(sector::count));
    objective.portalRoom = static_cast<int>(from.below(sector::count));
    objective.lock = from.below(doorCount);
    objective.portal = from.vector();
    return objective;
}

Spawn readSpawn(rattle::Reader &from) {
    Spawn spawn{};
    spawn.kind = readEnum<Kind>(from);
    spawn.post = from.vector();
    spawn.beat = from.vector();
    spawn.portalGuard = from.flag();
    spawn.crawler = from.flag();
    return spawn;
}

Pickup readPickup(rattle::Reader &from) {
    const auto item = readEnum<Item>(from);
    return {item, from.vector()};
}

template <class T>
std::vector<T> readList(rattle::Reader &from, std::size_t words, std::size_t expected, T (*read)(rattle::Reader &)) {
    std::vector<T> list(from.count(words));
    if (list.size() != expected)
        throw std::runtime_error("Campaign of the wrong size from the Rattle worker");
    for (T &entry : list)
        entry = read(from);
    return list;
}

// Everything that follows from the generated tables.
void indexCampaign() {
    neighbours.fill({});
    for (auto &list : roomDoors)
        list.clear();
    for (std::size_t id = 0; id < doors.size(); ++id) {
        const Door &door = doors[id];
        roomDoors[door.a].push_back(id);
        roomDoors[door.b].push_back(id);
        neighbours[door.a].set(door.b);
        neighbours[door.b].set(door.a);
    }
    std::ranges::transform(spawns, spawnRooms.begin(), [](const Spawn &s) { return sectorAt(s.post); });
    for (auto &level : levelPatrols)
        level.clear();
    for (std::size_t i = 0; i < spawns.size(); ++i)
        levelPatrols[sectors[spawnRooms[i]].level].push_back(i);
    std::ranges::transform(pickups, pickupRooms.begin(), [](const Pickup &p) { return sectorAt(p.at); });
}
} // namespace

void generateCampaign(unsigned seed, Difficulty skill) {
    rattle::Writer request(rattle::Request::Campaign);
    request.word(seed);
    const auto reply = rattle::exchange(request.bytes);

    auto from = rattle::Reader::reply(reply);
    auto rooms = readList(from, 39, sector::count, readSector);
    auto links = readList(from, 6, doorCount, readDoor);
    std::array<Objective, kLevels> ways;
    for (int level = 0; level < kLevels; ++level) {
        const Objective &way = ways[level] = readObjective(from);
        rooms[way.start].name = landmarks[level].start;
        rooms[way.guardHall].name = landmarks[level].guardHall;
        rooms[way.portalRoom].name = landmarks[level].portalRoom;
    }
    auto enemies = readList(from, 9, enemyCount, readSpawn);
    auto items = readList(from, 4, pickupCount, readPickup);
    from.finish();

    campaignSeed = seed;
    sectors = std::move(rooms);
    doors = std::move(links);
    objectives = ways;
    spawns = std::move(enemies);
    pickups = std::move(items);
    indexCampaign();
    setDifficulty(skill);
}

void setDifficulty(Difficulty skill, const Scene *scene) {
    constexpr float kSupplyMargin = 1.65f;
    constexpr float kShellDamage = gunOf(Weapon::Shotgun).damage;
    constexpr int kMinimumShells = supplies[static_cast<std::size_t>(Ammo::Shells)].box;
    difficulty = skill;
    for (int stage = 0; stage < kLevels; ++stage) {
        float health = 0;
        int boxes = 0;
        for (const auto i : levelPatrols[stage])
            health += std::ceil(patrolBreed(spawns[i]).health * enemyHealthScale() / kShellDamage) * kShellDamage;
        for (std::size_t i = 0; i < pickups.size(); ++i)
            if (pickups[i].item == Item::Shells && sectors[pickupRooms[i]].level == stage)
                ++boxes;
        // A breached pod can reuse an already fallen patrol slot. Budget every possible
        // release so neither a manual breach nor late backtracking can exhaust the reserve.
        if (scene && scene->arenaLevel < 0)
            for (const auto &pod : scene->pods)
                if (sectors[pod.room].level == stage)
                    health += std::ceil(specimenProfile(pod.room, pod.mature).health / kShellDamage) * kShellDamage;
        const float needed = kSupplyMargin * health / (kShellDamage * float(std::max(boxes, 1)));
        shellBox[stage] = std::max(kMinimumShells, static_cast<int>(std::ceil(needed)));
    }
}
