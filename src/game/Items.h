#pragma once
// What lies about the base to be picked up, and the player's weapons.

#include "levels/Population.h"

#include "shaders/shared.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

enum class Ammo {
    Shells,
    Nails,
    Rockets,
    Cells,
    Count
};

enum class Weapon {
    Axe,
    Shotgun,
    SuperShotgun,
    Nailgun,
    SuperNailgun,
    GrenadeLauncher,
    RocketLauncher,
    Thunderbolt,
    Count
};

// What picking something up sounds like.
inline constexpr std::array weaponItems{
    Item::Shotgun,
    Item::SuperShotgun,
    Item::Nailgun,
    Item::SuperNailgun,
    Item::GrenadeLauncher,
    Item::RocketLauncher,
    Item::Thunderbolt
};

inline std::size_t collectibleCount() {
    return weaponItems.size() + std::ranges::count_if(pickups, [](const Pickup &p) {
        return std::ranges::find(weaponItems, p.item) == weaponItems.end();
    });
}

enum class Take {
    Health,
    Armour,
    Ammo,
    Weapon,
    Key,
    Ward
};

inline constexpr int kHealthKit = 25, kArmourSuit = 100, kMaxHealth = 100;
inline constexpr float kArmourShare = .6f; // of every wound that armour takes

// One box of each kind of ammunition, and the most that can be carried.
struct Supply {
    std::string_view name;
    int box, most;
};

inline constexpr std::array<Supply, static_cast<std::size_t>(Ammo::Count)> supplies{{
    {.name = "SHELLS", .box = 20, .most = 100},
    {.name = "NAILS", .box = 50, .most = 200},
    {.name = "ROCKETS", .box = 5, .most = 50},
    {.name = "CELLS", .box = 24, .most = 120},
}};

enum class Fire {
    Melee,
    Ray,     // one shot along the sight line
    TwinRay, // two, slightly apart
    Grenade, // a grenade that bounces and bursts after a while, or on an enemy
    Rocket,  // a rocket that bursts where it lands
    Beam     // lightning for as long as the trigger is held
};

// The pictures of a weapon are numbered from a multiple of this, so that one placement can show any of them.
inline constexpr unsigned kGunPictures = 64;

struct Gun {
    std::string_view name;
    const char *model;  // file in assets/models
    unsigned frames;    // key frames: at rest, then the shot
    float reload;       // seconds between shots
    float damage, kick; // health; radians of recoil
    bool automatic;     // fires for as long as the trigger is held
    Ammo ammo;
    int perShot;
    Fire fire;
};

inline constexpr std::array<Gun, static_cast<std::size_t>(Weapon::Count)> guns{{
    {"AXE", "v_axe.mdl", 6, .48f, 16, .015f, false, Ammo::Shells, 0, Fire::Melee},
    {"SHOTGUN", "shotgun.mdl", 7, .7f, 28, .045f, false, Ammo::Shells, 1, Fire::Ray},
    {"SUPER SHOTGUN", "supershotgun.mdl", 7, .9f, 30, .08f, false, Ammo::Shells, 2, Fire::TwinRay},
    {"NAILGUN", "nailgun.mdl", 9, .1f, 9, .008f, true, Ammo::Nails, 1, Fire::Ray},
    {"SUPER NAILGUN", "supernailgun.mdl", 9, .1f, 18, .012f, true, Ammo::Nails, 2, Fire::Ray},
    {"GRENADE LAUNCHER", "grenadelauncher.mdl", 7, .6f, 100, .05f, false, Ammo::Rockets, 1, Fire::Grenade},
    {"ROCKET LAUNCHER", "rocketlauncher.mdl", 7, .85f, 110, .06f, false, Ammo::Rockets, 1, Fire::Rocket},
    {"THUNDERBOLT", "thunderbolt.mdl", 5, .1f, 30, .004f, true, Ammo::Cells, 1, Fire::Beam},
}};

[[nodiscard]] constexpr const Gun &gunOf(Weapon weapon) {
    return guns[static_cast<std::size_t>(weapon)];
}

static_assert(guns.size() == gpu::kWeapons);

inline constexpr float kGrenadeSpeed = 15, kGrenadeFuse = 2.5f, kBeamReach = 22;    // m/s, seconds, metres
inline constexpr float kRocketSpeed = 26, kRocketRadius = 4.f;                      // m/s, metres
inline constexpr float kBarrelHealth = 50, kBarrelRadius = 3.6f, kBarrelDamage = 90; // a barrel takes two shells
inline constexpr float kGrenadeRadius = 2.7f;
inline constexpr float kLavaBurn = 12, kLavaEvery = .3f; // health lost in hot metal, and how often, seconds

// A fallen enemy leaves a backpack with rounds; the oldest one goes when there are too many.
inline constexpr unsigned kPacks = 12;
// With every weapon empty, a shell turns up in the player's pockets this often, seconds.
inline constexpr float kSpareShell = 2.5f;
