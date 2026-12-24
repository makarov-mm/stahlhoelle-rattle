#pragma once
#include "game/Challenge.h"
#include <filesystem>

struct Records {
    std::array<unsigned, kModes.size()> best{};
    unsigned kills{}, waves{}, floors{}, victories{}, day{}, dailyBest{};
    struct Day {
        unsigned date{}, score{}, attempts{}, wins{};
    };
    std::array<Day, 31> history{};
    std::vector<std::string> calendar() const;
    struct Summary {
        unsigned completed{}, won{};
    };
    std::array<Summary, kModes.size()> totals{};
    std::vector<std::string> statistics() const;
    bool dirty{};
    void load(const std::filesystem::path &directory);
    bool save(const std::filesystem::path &directory);
    void record(const Challenge &, unsigned score, bool won, bool finalResult = true);
    [[nodiscard]] std::vector<std::string> lines() const;
    [[nodiscard]] bool unlocked(Modifier mod) const;
    [[nodiscard]] Modifier cycle(Modifier mod, int step) const;
};
