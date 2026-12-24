#pragma once
#include <filesystem>
#include <functional>

struct Scene;
struct AssetCache;

// Load models and allocate the scene slots for animated actors, pickups and effects.
void addActors(Scene &scene, const std::filesystem::path &assets, bool smoothCharacters, AssetCache &cache,
               const std::function<void(float)> &progress);
