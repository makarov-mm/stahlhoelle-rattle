#pragma once
#include <filesystem>

struct Scene;
struct AssetCache;
// `light` takes the smaller skins of characters on display.
void addSceneryModels(Scene &scene, const std::filesystem::path &assets, bool light, AssetCache &cache);
