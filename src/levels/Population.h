#pragma once
#include "levels/Level.h"

enum class Kind {
    Enforcer,
    Dog,
    Grunt,
    Knight,
    Ogre,
    Fiend,
    HellKnight,
    Shambler,
    Shalrath,
    Scrag,
    Zombie,
    Tarspawn,
    Rotfish,
    Chthon,
    OldOne,
    Count
};

struct Spawn {
    Kind kind;
    Vec3 post, beat;
    bool portalGuard{};
    bool crawler{};
};

enum class Item {
    Shotgun,
    Health,
    Shells,
    Nails,
    Rockets,
    Cells,
    Armour,
    SuperShotgun,
    Nailgun,
    SuperNailgun,
    GrenadeLauncher,
    RocketLauncher,
    Thunderbolt,
    Ward,
    Keycard,
    Count
};

struct Pickup {
    Item item;
    Vec3 at; // on the floor
};

// The numbers of enemies and items are the same in every campaign.
inline constexpr std::size_t enemyCount = 1020, pickupCount = 362;
inline std::vector<Spawn> spawns(enemyCount);
inline std::vector<Pickup> pickups(pickupCount);

inline std::vector<int> spawnRooms(enemyCount);
inline std::array<int, pickupCount> pickupRooms{};
inline std::array<std::vector<std::size_t>, kLevels> levelPatrols;
