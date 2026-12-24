#pragma once
#include "levels/ScenePlan.h"

#include <filesystem>
#include <span>

struct AssetCache;
void addWallPanels(Scene &scene, const std::filesystem::path &assets, std::span<const Picture> pictures,
                   AssetCache &cache);
