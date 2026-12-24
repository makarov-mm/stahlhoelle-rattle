#pragma once
#include "levels/LevelId.h"

#include <array>
#include <string_view>

struct LevelTheme {
    std::string_view name;
    int doorSound;
    int lockSound;
    int wallPanel;
};

inline constexpr std::array<LevelTheme, kLevels> kLevelThemes{{
    {"THE BASE", 0, 0, 0},
    {"THE FOUNDRY", 1, 1, 1},
    {"THE TEMPLE", 2, 1, 2},
    {"THE GLACIER", 0, 0, 5},
    {"THE ORBITAL", 3, 0, 0},
    {"THE INFERNO", 2, 1, 4},
    {"THE RESERVOIR", 0, 1, 1},
    {"THE ARCHIVE", 1, 1, 3},
    {"THE CITADEL", 2, 1, 4},
}};
