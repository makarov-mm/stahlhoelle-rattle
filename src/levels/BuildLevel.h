#pragma once
#include "world/Scene.h"

#include <filesystem>
#include <functional>

struct AssetCache;
struct LevelView {
    int level = -1;
    AssetCache *cache{};
};

// Builds the level; the models of its garrison are read from `assets`.
// `progress`, if given, is called now and then with the share of the work that is done, 0 .. 1.
// `smoothCharacters` is the high model detail: characters with all their triangles, about twice those of the whole
// scene, and full skins; weapons and pickups with a second subdivision pass.
[[nodiscard]] Scene buildBase(const std::filesystem::path &assets, const std::function<void(float)> &progress = {},
                              int arenaLevel = -1, bool smoothCharacters = true, LevelView view = {});

// Replace only the resources that depend on the loaded level. Placements, physical bodies, doors
// and all other mutable world state keep their indices.
void loadLevelView(Scene &scene, const std::filesystem::path &assets, const std::function<void(float)> &progress,
                   bool smoothCharacters, LevelView view);
