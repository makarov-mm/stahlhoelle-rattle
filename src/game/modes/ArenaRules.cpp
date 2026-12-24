#include "game/Deathmatch.h"
#include <algorithm>
#include <format>

void ArenaRules::change(int row, int direction) {
    if (row == 0)
        minutes = std::clamp(minutes + direction, 1, 30);
    if (row == 1)
        bots = std::clamp(bots + direction, 1, Deathmatch::botCount);
    if (row == 2)
        skill = (skill + direction + 3) % 3;
}
std::vector<std::string> ArenaRules::lines() const {
    constexpr std::array names{"EASY", "NORMAL", "HARD"};
    return {std::format("MINUTES   < {} >", minutes), std::format("BOTS   < {} >", bots),
            std::format("DIFFICULTY   < {} >", names[skill]), "START MATCH"};
}
