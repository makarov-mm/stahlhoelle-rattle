#pragma once
#include "levels/Level.h"
#include "levels/Population.h"
#include "world/Scene.h"

#include <memory>
#include <vector>

class Builder;

// A picture in the middle of a stretch of wall.
struct Picture {
    int room;
    Vec3 at, normal;
};

// A level as the Rattle worker has built it from the campaign's seed: a list of parts, and what stands among them.
class ScenePlan {
    std::vector<unsigned> parts_;
    std::vector<Pickup> pickups_;
    struct Patrol {
        Vec3 post, beat;
    };
    std::vector<Patrol> patrols_;

  public:
    SectorSet arenaRooms;
    std::vector<Picture> pictures;
    std::vector<Prop> props;
    std::vector<std::size_t> metalDecks;
    std::shared_ptr<const rattle::Ticket> twin;

    // The geometry of one level, or of all if `level` is negative. `arenaLevel` is the level of a deathmatch, or
    // negative.
    ScenePlan(int level, int arenaLevel);
    // Adds the rooms and doors of all levels.
    void build(Builder &b) const;
    // Moves the enemies and items of the campaign to their places among the furniture.
    void populate() const;
};
