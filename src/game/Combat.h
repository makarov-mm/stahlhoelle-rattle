#pragma once
// What can be seen and heard of a fight, as the Rattle worker tells it: session.rs in rattle/stahl/src.

#include "core/Vec3.h"

#include <optional>
#include <vector>

enum class Noise { Attack, Pain, Death, Alert, Blast, Bounce, Ricochet, Breach, Count };
static_assert(int(Noise::Attack) == 0 && int(Noise::Pain) == 1 && int(Noise::Death) == 2 && int(Noise::Alert) == 3 &&
              int(Noise::Blast) == 4 && int(Noise::Bounce) == 5 && int(Noise::Ricochet) == 6 &&
              int(Noise::Breach) == 7 && int(Noise::Count) == 8);

// What has happened, for the sound and for the player.
struct Combat {
    struct Heard {
        Noise noise;
        Vec3 at;
        int voice{}; // of the enemy, if it is one's: its kind, or 15 and 16 for the specimens
    };
    struct Step {
        Vec3 at;
        bool heavy{};
    };
    float damage{};                 // dealt to the player
    bool struck{}, felled{};        // whether the player has wounded somebody, and killed somebody
    bool scalded{};                 // some of the damage by hot metal
    std::optional<Vec3> damageFrom; // world-space origin of directional damage, if any
    std::vector<Heard> heard;       // what made a noise, and where
    std::vector<Step> steps;        // where enemies have set their feet
};
