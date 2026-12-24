#pragma once
// What an explosion looks like: balls of fire that swell, rise and turn to smoke, sparks and wreckage that
// fly, fall and bounce.

#include "game/Wound.h"
#include "world/Scene.h"

#include <array>
#include <cstdint>

class Effects {
public:
    void crackCapsule(Scene &scene, Vec3 hit, Vec3 normal, bool mature);
    void breachCapsule(Scene &scene, Vec3 frontFace, Vec3 outward, bool mature);
    // A fireball of about `radius` metres with sparks, wreckage and the smoke that is left of it.
    void burst(Vec3 centre, float radius);
    // A wisp of smoke, as behind a rocket.
    void smoke(Vec3 at, float size);
    // A few sparks off a surface with normal `normal`.
    void sparks(Vec3 at, Vec3 normal, unsigned count);
    void ricochet(Vec3 at, Vec3 direction);
    // The streak of a round on its way from the muzzle to where it strikes.
    void tracer(Vec3 muzzle, Vec3 target);
    // Bits of a wall with normal `normal` that a shot knocks out of it.
    void splinter(Vec3 at, Vec3 normal, unsigned count);
    // An empty shell that the weapon throws out.
    void eject(Vec3 at, Vec3 velocity);
    void ember(Vec3 at);
    void tick(Scene &scene, float dt);
    void bleed(Vec3 wound, Vec3 direction, WoundFluid fluid = WoundFluid::Blood);
    void track(Scene &, Vec3 feet, Vec3 velocity, float dt);

private:
    friend class Checkpoint;
    struct Puff {
        Vec3 at{}, velocity{};
        float age = 1, life = 0; // seconds; nothing is drawn once the age has reached the life
        float size{}, growth{};  // metres across, and metres per second
        float from{}, to = 1;    // stages of the fire it passes through: 0 white heat .. 1 thin smoke
    };
    struct Spark {
        Vec3 at, velocity;
        float life{};
    };
    struct Drop {
        Vec3 at, velocity;
        float life{};
        WoundFluid fluid{};
    };
    struct Stain {
        Vec3 point{}, normal{};
        int prop = -1;
        float size{};
        bool print{};
        std::size_t collider = ~std::size_t{};
        Vec3 surfaceOrigin{};
        Vec3 heading{};
        WoundFluid fluid{};
    };
    unsigned mark(Scene &, Vec3 point, Vec3 normal, float size, bool print, int prop, std::size_t collider,
                  WoundFluid fluid);
    void showStain(Scene &, unsigned index) const;
    void bloodStep(Scene &, float dt);
    std::array<Stain, kStains> stains_{};
    std::array<Drop, kDrops> drops_{};
    unsigned stainHead_{}, dropHead_{}, steps_{};
    float tread_{}, stride_{};
    WoundFluid treadFluid_{};
    struct Chunk {
        Vec3 at, velocity;
        float life{}, turn{}, spin{};
        unsigned frame{};
    };
    [[nodiscard]] float random();         // 0 .. 1
    [[nodiscard]] Vec3 scatter(float up); // a random direction, raised by `up`
    void puff(const Puff &puff);

    std::array<Puff, kPuffs> puffs_{};
    std::array<Spark, kSparks> sparks_{};
    std::array<Chunk, kDebris> chunks_{};
    unsigned puffHead_{}, sparkHead_{}, chunkHead_{};
    std::uint32_t seed_ = 0x2545f491u;
};
