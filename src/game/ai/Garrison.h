#pragma once
// The enemies of the base. They stand guard or walk a beat until they notice the player, then hunt him across
// the sectors and attack each in its own way. The game keeps their state, and the Rattle worker decides what they do.

#include "game/Wound.h"
#include "levels/Population.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <optional>
#include <vector>

#include "shaders/shared.h"

namespace rattle {
class Reader;
class Writer;
} // namespace rattle
struct Scene;

struct Clip {
    unsigned first, count; // key frames of the model
};

// What an enemy can be seen doing; every act has a clip.
enum class Act { Stand, Walk, Run, Attack, Pain, Death, Count };

// Models are drawn at 30 pictures per second: the loader blends two pictures in between every pair of the
// ten key frames per second that Quake models are animated with.
inline constexpr unsigned kSubFrames = 3;
inline constexpr float kFramesPerSecond = 10;

// What all enemies of one kind have in common. rattle/stahl/src/breeds.rs has the way they move and fight.
struct Breed {
    const char *model;                                            // file in assets/models
    std::array<Clip, static_cast<std::size_t>(Act::Count)> clips; // by Act
    float health;
    float halfWidth, height; // of the collision box, metres

    // Number of the first picture of `act`, counting the pictures of all clips in order.
    [[nodiscard]] constexpr unsigned first(Act act) const {
        unsigned sum = 0;
        for (std::size_t i = 0; i < static_cast<std::size_t>(act); ++i)
            sum += clips[i].count * kSubFrames;
        return sum;
    }
    [[nodiscard]] constexpr unsigned pictures() const { return first(Act::Count); }
    [[nodiscard]] constexpr Clip clip(Act act) const { return clips[static_cast<std::size_t>(act)]; }
};

// The player's own body, which only mirrors show: standing, and running. Both clips repeat.
inline constexpr std::array<Clip, 2> kBodyClips{{{12, 5}, {6, 6}}};

// The clips by key frame: stand, walk, run, attack, pain, death. tools/forge poses the models to match.
// clang-format off
inline constexpr std::array<Breed, static_cast<std::size_t>(Kind::Count)> breeds{{
    // model, clips, health, half width, height
    {"enforcer.mdl", {{{0, 7}, {7, 16}, {23, 8}, {31, 10}, {66, 4}, {41, 14}}}, 80, .38f, 1.75f},
    {"dog.mdl", {{{69, 9}, {78, 8}, {48, 12}, {0, 8}, {26, 6}, {8, 9}}}, 25, .36f, .95f},
    {"soldier.mdl", {{{0, 8}, {90, 24}, {73, 8}, {81, 9}, {40, 6}, {8, 10}}}, 30, .36f, 1.75f},
    {"knight.mdl", {{{0, 9}, {53, 14}, {9, 8}, {42, 11}, {28, 3}, {76, 10}}}, 75, .4f, 1.8f},
    {"ogre.mdl", {{{0, 9}, {9, 16}, {25, 8}, {61, 6}, {67, 5}, {112, 14}}}, 200, .5f, 2.1f},
    {"fiend.mdl", {{{0, 13}, {13, 8}, {21, 6}, {54, 15}, {39, 6}, {45, 9}}}, 180, .5f, 1.6f},
    {"hellknight.mdl", {{{0, 9}, {9, 20}, {29, 8}, {155, 11}, {37, 5}, {42, 12}}}, 160, .42f, 1.9f},
    {"shambler.mdl", {{{0, 17}, {17, 12}, {29, 6}, {65, 12}, {77, 6}, {83, 11}}}, 450, .75f, 3.3f},
    {"shalrath.mdl", {{{35, 12}, {23, 12}, {47, 8}, {0, 11}, {11, 5}, {16, 7}}}, 360, .65f, 1.9f},
    {"wizard.mdl", {{{0, 15}, {15, 14}, {15, 14}, {29, 13}, {42, 4}, {46, 8}}}, 95, .42f, 2.f},
    {"zombie.mdl", {{{0, 15}, {15, 19}, {34, 18}, {52, 13}, {91, 12}, {162, 10}}}, 115, .42f, 1.6f},
    {"tarbaby.mdl", {{{71, 12}, {0, 12}, {25, 12}, {50, 6}, {56, 4}, {61, 10}}}, 85, .38f, 1.f},
    {"fish.mdl", {{{39, 18}, {39, 18}, {39, 18}, {0, 18}, {57, 9}, {18, 21}}}, 24, .31f, .65f},
    {"boss.mdl", {{{17, 12}, {17, 12}, {17, 12}, {57, 23}, {80, 10}, {48, 9}}}, 820, 2.2f, 5.6f},
    {"oldone.mdl", {{{0, 24}, {0, 24}, {0, 24}, {67, 15}, {82, 8}, {54, 13}}}, 720, 1.9f, 4.6f},
}};
// clang-format on
[[nodiscard]] constexpr const Breed &breedOf(Kind kind) { return breeds[static_cast<std::size_t>(kind)]; }

// Animated bio-engineered incubator mutants (A-07 brute, A-08 feral ghoul & A-09 chimera hound) that leap from shattered capsules.
inline constexpr Clip kSpecimenLeapClip{50, 6};
inline constexpr std::array<Clip, 7> kSpecimenClips{{
    {0, 8}, {8, 10}, {18, 8}, {26, 10}, {36, 5}, {41, 9}, kSpecimenLeapClip,
}};
inline constexpr unsigned kCrawler = 3; // one-based
// clang-format off
inline constexpr std::array<Breed, 3> kSpecimenBreeds{{
    {"specimen_a07_combat.mdl", {{{0, 8}, {8, 10}, {18, 8}, {26, 10}, {36, 5}, {41, 9}}}, 285, .40f, 1.82f},
    {"specimen_a08_combat.mdl", {{{0, 8}, {8, 10}, {18, 8}, {26, 10}, {36, 5}, {41, 9}}}, 165, .35f, 1.05f},
    {"specimen_a09_combat.mdl", {{{0, 8}, {8, 10}, {18, 8}, {26, 10}, {36, 5}, {41, 9}}}, 195, .43f, .84f},
}};
// clang-format on
[[nodiscard]] constexpr const Breed &patrolBreed(const Spawn &spawn) {
    return spawn.crawler ? kSpecimenBreeds[kCrawler - 1] : breedOf(spawn.kind);
}
inline constexpr unsigned kSpecimenPictures = kSpecimenBreeds[0].pictures() + kSpecimenLeapClip.count * kSubFrames;
[[nodiscard]] constexpr unsigned specimenPictureBase(Kind original, unsigned pod) {
    return breedOf(original).pictures() + pod * kSpecimenPictures;
}

// What a capsule holds. rattle/stahl/src/capsule.rs has the same rule.
struct SpecimenProfile {
    unsigned variant; // one-based
    float health;
};
[[nodiscard]] SpecimenProfile specimenProfile(int room, bool mature);

// Something that can be heard in a fight.
enum class Noise { Attack, Pain, Death, Alert, Blast, Bounce, Ricochet, Breach, Count };

// What a tick or a shot did, for the sound and for the player.
struct Combat {
    struct Fall {
        Kind kind;
        Vec3 at;
    };
    struct Heard {
        Noise noise;
        Vec3 at;
        Kind kind{}; // whose voice it is, if an enemy's
        int voice = -1;
    };
    struct BlastWound {
        Vec3 at;
        WoundFluid fluid;
    };
    struct Grenade {
        Vec3 at;
        float damage;
    };
    float damage{};                 // dealt to the player
    bool scalded{};                 // some of it by hot metal
    std::optional<Vec3> damageFrom; // world-space origin of directional damage, if any
    std::vector<Heard> heard;       // what made a noise, and where
    std::vector<BlastWound> blastWounds;
    std::vector<Grenade> grenades; // where grenades have landed
    std::vector<Fall> falls;       // who has fallen, and where
};

class Garrison {
  public:
    struct ActiveSpecimen {
        int slot;
        unsigned variant; // one-based
    };
    // Lets the specimen out of a capsule. It takes the place of a patrol that is far away or has fallen. False if
    // there is none.
    bool releaseSpecimen(Scene &, unsigned pod, Combat &);
    [[nodiscard]] std::vector<ActiveSpecimen> activeSpecimens() const;
    // Whether the specimens can be like this in the present campaign. The state may come from a file.
    [[nodiscard]] bool plausible() const;
    // A wave reuses this level's preloaded model slots and leaves all other patrols dormant. Returns its size.
    unsigned wave(Scene &, Vec3 player, int level, unsigned number, bool bossRush);
    [[nodiscard]] unsigned remaining(int level) const;
    [[nodiscard]] float bossHealth() const { return boss_ ? std::max(0.f, enemies_[*boss_].health / bossMax_) : 0.f; }
    float healthFactor = 1.f;
    float sightFactor = 1.f;
    float noiseTime{};
    // Advances every enemy and projectile by `dt`; `player` is where the player's feet are.
    void tick(Scene &scene, Vec3 player, float dt, Combat &combat);
    // Returns the fluid of the wounded enemy, or no value on a miss.
    std::optional<WoundFluid> shoot(Scene &scene, Vec3 eye, Vec3 direction, float reach, float damage, Combat &combat);
    // A round has already travelled this far. Nearby mobile enemies can react to its passage.
    void reactToShot(Scene &scene, Vec3 origin, Vec3 direction, float distance, Combat &combat);
    // Distance at which the ray meets an enemy, or `limit`.
    [[nodiscard]] float nearest(const Scene &scene, Vec3 origin, Vec3 direction, float limit) const;
    // Wounds everybody within `radius` of an explosion, the more the nearer.
    void blast(Scene &scene, Vec3 centre, float radius, float damage, Combat &combat);
    // True if an enemy on the hunt stands within `distance` of `door`.
    [[nodiscard]] bool hunting(const Door &door, float distance) const;
    // Adds the glow of the projectiles in flight.
    void glow(std::vector<gpu::Lamp> &lamps) const;
    [[nodiscard]] unsigned fallen() const;
    [[nodiscard]] unsigned guardsLeft(int level) const;
    // How many of the enemies of a level have fallen, and how many it has.
    struct Tally {
        unsigned fallen, all;
    };
    [[nodiscard]] Tally tally(int level) const;
    // Where the enemies that are on their feet stand, for whatever they may push aside.
    struct Body {
        Vec3 feet;
        float radius, height;
    };
    void appendStanding(int level, std::vector<Body> &bodies) const;

  private:
    friend class Checkpoint;
    enum class Mode { Duty, Hunt, Attack, Pain, Dying, Dead, Evade, Traverse, Count };
    [[nodiscard]] static bool alive(Mode mode) { return mode != Mode::Dying && mode != Mode::Dead; }
    // Saved games and the messages to the worker have the fields in the order in which `fields` visits them.
    struct Enemy {
        Mode mode = Mode::Duty;
        Vec3 position;
        float yaw{};
        unsigned picture{};
        bool placed{}, outbound = true, moving{}, aware{};
        float clock{};    // seconds into the current clip
        float rest{};     // rest on patrol, or recovery before another evasive step in combat
        float cooldown{}; // seconds until the next attack
        float replan{};   // seconds until the route is looked up again
        float health{};
        float struck{};      // seconds left of the start that a wound gives the body
        unsigned strikes{};  // of the current attack
        unsigned specimen{}; // 0: patrol breed, 1: A-07, 2: A-08, 3: A-09
        float leap{};        // seconds remaining in capsule-breach leap arc
        Vec3 leapFrom{};
        std::vector<Vec3> way; // comes after the others

        void fields(auto &visit) {
            visit(mode, position, yaw, picture, placed, outbound, moving, aware, clock, rest, cooldown, replan, health,
                  struck, strikes, specimen, leap, leapFrom);
        }
    };
    struct Projectile {
        Vec3 position, velocity;
        float life{}; // seconds left; not flying at zero
        float damage{};
        bool grenade{};
        Kind owner{};

        void fields(auto &visit) { visit(position, velocity, life, damage, grenade, owner); }
    };

    [[nodiscard]] const Breed &activeBreed(std::size_t i) const {
        return enemies_[i].specimen ? kSpecimenBreeds[enemies_[i].specimen - 1] : breedOf(spawns[i].kind);
    }
    [[nodiscard]] bool standing(std::size_t i) const { return enemies_[i].placed && alive(enemies_[i].mode); }
    // Asks the worker what becomes of the enemies of a level. The request begins with what happens to them. Returns
    // the worker's answer.
    unsigned dispatch(Scene &, int level, rattle::Writer request, Combat &);
    void writeState(rattle::Writer &, int level);
    void readState(rattle::Reader &, Scene &, int level);

    unsigned state_{}; // Copies share the number of this state until something happens to one of them.
    bool waves_{};
    std::optional<std::size_t> boss_;
    float bossMax_ = 1;
    std::vector<Enemy> enemies_ = std::vector<Enemy>(spawns.size());
    std::array<Projectile, 8> projectiles_{};
};
