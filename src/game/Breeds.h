#pragma once
// The enemies of the base: their models and their bodies. The Rattle worker decides what they do.

#include "levels/Level.h"
#include "levels/Population.h"

#include <array>
#include <cstddef>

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
[[nodiscard]] inline SpecimenProfile specimenProfile(int room, bool mature) {
    const unsigned variant = mature ? 1u : room == sector::intake ? 2u : kCrawler;
    return {variant, kSpecimenBreeds[variant - 1].health * enemyHealthScale()};
}

// The numbers of breeds.rs and battle.rs.
static_assert(int(Act::Stand) == 0 && int(Act::Walk) == 1 && int(Act::Run) == 2 && int(Act::Attack) == 3 &&
              int(Act::Pain) == 4 && int(Act::Death) == 5 && int(Act::Count) == 6);
static_assert(kSubFrames == 3 && kFramesPerSecond == 10 && kSpecimenLeapClip.count == 6 && kCrawler == 3);
