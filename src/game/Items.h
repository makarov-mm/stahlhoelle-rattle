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
    Ward,
    Count
};

inline constexpr int kArmourSuit = 100, kMaxHealth = 100;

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
};

inline constexpr std::array<Gun, static_cast<std::size_t>(Weapon::Count)> guns{{
    {"AXE", "v_axe.mdl", 6, .48f, 16, .015f, false, Ammo::Shells, 0},
    {"SHOTGUN", "shotgun.mdl", 7, .7f, 28, .045f, false, Ammo::Shells, 1},
    {"SUPER SHOTGUN", "supershotgun.mdl", 7, .9f, 30, .08f, false, Ammo::Shells, 2},
    {"NAILGUN", "nailgun.mdl", 9, .1f, 9, .008f, true, Ammo::Nails, 1},
    {"SUPER NAILGUN", "supernailgun.mdl", 9, .1f, 18, .012f, true, Ammo::Nails, 2},
    {"GRENADE LAUNCHER", "grenadelauncher.mdl", 7, .6f, 100, .05f, false, Ammo::Rockets, 1},
    {"ROCKET LAUNCHER", "rocketlauncher.mdl", 7, .85f, 110, .06f, false, Ammo::Rockets, 1},
    {"THUNDERBOLT", "thunderbolt.mdl", 5, .1f, 30, .004f, true, Ammo::Cells, 1},
}};

[[nodiscard]] constexpr const Gun &gunOf(Weapon weapon) {
    return guns[static_cast<std::size_t>(weapon)];
}

static_assert(guns.size() == gpu::kWeapons);

// A fallen enemy leaves a backpack with rounds; the oldest one goes when there are too many.
inline constexpr unsigned kPacks = 12;
