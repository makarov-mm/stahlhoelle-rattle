#pragma once
#include "world/Scene.h"

#include <filesystem>
#include <functional>
#include <vector>

struct AssetCache;

// Load models and allocate the scene slots for animated actors, pickups and effects. Returns the bounds of the fish in
// each of its poses, unless the scene has none.
[[nodiscard]] std::vector<Box> addActors(Scene &scene, const std::filesystem::path &assets, bool smoothCharacters,
                                         AssetCache &cache, const std::function<void(float)> &progress);
