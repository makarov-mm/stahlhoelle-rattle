#pragma once
// Floor plan of the base: sectors joined by sliding doors.

#include "core/Vec3.h"
#include "levels/LevelId.h"

#include <array>
#include <bitset>
#include <string_view>
#include <vector>

struct RoomRect {
    float x0{}, x1{}, z0{}, z1{};

    [[nodiscard]] constexpr Vec3 centre() const {
        return {
            .x = (x0 + x1) * .5f,
            .y = 0,
            .z = (z0 + z1) * .5f
        };
    }

    [[nodiscard]] constexpr bool contains(float x, float z, float margin = 0) const {
        return x >= x0 - margin && x <= x1 + margin && z >= z0 - margin && z <= z1 + margin;
    }
};

inline constexpr float floorY = 1.2f;
inline constexpr float storeyPitch = 10.4f;

// What a room is for. Its furniture depends on it.
enum class Chamber { Workshop, Gallery, Loft, Machinery, Vault, Tanks, Stacks, Arena, Portal, Pool, Ferry, Count };

// A logical room occupies its main hall and, optionally, a bay sharing an open edge.
struct Sector {
    std::string_view name;
    Chamber style{};
    float x0, x1, z0, z1;
    float roof;  // underside of the ceiling
    int level{}; // index into the campaign's arrivals and objectives

    RoomRect bay{};
    int plots = 1;                       // how many building plots the room takes up
    RoomRect mainSection{};              // its hall, if there are several plots
    std::array<RoomRect, 5> hallPlots{}; // these plots
    float base = floorY;                 // walkable floor of this sector
    int storey = 0;                      // building floor layer (-1, 0, 1, 2)
    bool stairwell = false;              // vertical stairwell core connecting storey and storey + 1
    [[nodiscard]] constexpr bool compound() const { return bay.x1 > bay.x0; }
    [[nodiscard]] constexpr RoomRect hall() const {
        if (mainSection.x0 < mainSection.x1)
            return mainSection;
        if (!compound())
            return {x0, x1, z0, z1};
        return bay.x0 == x0 ? RoomRect{bay.x1, x1, z0, z1} : RoomRect{x0, bay.x0, z0, z1};
    }
    [[nodiscard]] constexpr Vec3 centre() const { return hall().centre(); }
    [[nodiscard]] constexpr bool contains(float x, float z, float margin = 0) const {
        const auto core = hall();
        if (!compound())
            return core.contains(x, z, margin);
        if (margin >= 0)
            return core.contains(x, z, margin) || bay.contains(x, z, margin);
        for (float dx : {margin, -margin})
            for (float dz : {margin, -margin})
                if (!core.contains(x + dx, z + dz) && !bay.contains(x + dx, z + dz))
                    return false;
        return true;
    }
};

// Room numbers that are the same in every campaign. The stairwells come last.
namespace sector {
inline constexpr int intake = 0; // the very first room
inline constexpr int stairsPerLevel = 3;
inline constexpr int count = 335;
inline constexpr int firstStairwell = count - kLevels * stairsPerLevel;
} // namespace sector

// A sliding door in the wall between sectors `a` and `b`, centred on (x, z).
inline constexpr float doorHeight = 3.5f, doorHalfWidth = 1.9f, doorTravel = 3.82f; // metres
inline constexpr std::size_t doorCount = 381; // in every campaign

struct Door {
    int a, b;
    float x, z;
    bool alongX; // the panel spans X in a wall of constant Z; otherwise it spans Z

    float base = floorY;
    // Horizontal distance from `p` to the opening.
    [[nodiscard]] float distance(Vec3 p) const;
};

inline std::vector<Sector> sectors(sector::count);
inline std::vector<Door> doors(doorCount);
inline unsigned campaignSeed = 1;
enum class Difficulty : unsigned { Easy, Normal, Hard, Hell, Count };
inline Difficulty difficulty = Difficulty::Normal;
inline std::array<int, kLevels> shellBox{}; // how many shells a box holds, by level
inline float enemyHealthScale() { return std::array{.72f, 1.f, 1.22f, 1.48f}[static_cast<unsigned>(difficulty)]; }
enum class StepSurface { Air, Concrete, Metal, Water, Count };

using SectorSet = std::bitset<sector::count>;
inline std::array<SectorSet, sector::count> neighbours{};
inline std::array<std::vector<std::size_t>, sector::count> roomDoors{};
using DoorSet = std::bitset<doorCount>;

// The sector that contains `p`, or the nearest one.
[[nodiscard]] int sectorAt(Vec3 p);
// True for a sector and the sectors behind its doors: what is drawn and lit from inside it.
[[nodiscard]] bool adjoining(int from, int to);
