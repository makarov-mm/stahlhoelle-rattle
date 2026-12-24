#pragma once
#include "levels/Level.h"

// The way through a level. Its key opens a hall, whose guards hold the only door to the portal.
struct Objective {
    int start{}, guardHall{}, portalRoom{}; // rooms
    std::size_t lock{};                     // the door that stays shut until the key is found
    Vec3 portal{};                          // on the floor; the level ends for whoever steps in
};
inline std::array<Objective, kLevels> objectives;
inline constexpr float kPortalRadius = 2.f;
inline constexpr float kPortalHeight = 2.8f; // of its middle, over the floor

// What the player is told with the key, and at the locked door without it.
inline constexpr std::string_view kKeyFound = "KEY ACCEPTED - GUARD HALL UNLOCKED";
inline constexpr std::array<std::string_view, kLevels> kKeyMissing{
    "KEYCARD REQUIRED",  "SILVER KEY REQUIRED", "GOLD KEY REQUIRED",  "KEYCARD REQUIRED",  "KEYCARD REQUIRED",
    "GOLD KEY REQUIRED", "VAULT KEY REQUIRED",  "VAULT KEY REQUIRED", "VAULT KEY REQUIRED",
};

struct Arrival {
    Vec3 feet;
    float yaw;               // radians; 0 looks north
    std::string_view notice; // what the player is told on arriving
};
inline constexpr std::array<Arrival, kLevels> kArrivals{{
    {{-4.9f, floorY, 13.18f}, .18f, "FIND THE KEYCARD AND REACH THE PORTAL"},
    {{30, floorY, 112}, 1.5708f, "THE FOUNDRY - FIND THE SILVER KEY"},
    {{64, floorY, 226}, 3.14159f, "THE TEMPLE - FIND THE GOLD KEY"},
    {{64, floorY, 366}, 3.14159f, "THE GLACIER - FIND THE KEYCARD"},
    {{64, floorY, 526}, 3.14159f, "THE ORBITAL - FIND THE KEYCARD"},
    {{64, floorY, 676}, 3.14159f, "THE INFERNO - FIND THE GOLD KEY"},
    {{40, floorY, 852}, 1.5708f, "THE RESERVOIR - FIND THE VAULT KEY"},
    {{40, floorY, 985}, 1.5708f, "THE ARCHIVE - FIND THE VAULT KEY"},
    {{40, floorY, 1140}, 1.5708f, "THE CITADEL - FIND THE VAULT KEY"},
}};
