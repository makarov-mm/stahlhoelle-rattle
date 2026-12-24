#pragma once
#include <filesystem>

void checkCampaign(const std::filesystem::path &assets, unsigned seed);

void checkDeathmatch(const std::filesystem::path &assets, unsigned seed, int level);
