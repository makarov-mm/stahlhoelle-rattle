#include "game/Deathmatch.h"
#include "levels/Level.h"
#include "platform/RattleLink.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <numeric>
#include <utility>

// The numbers of rivals.rs and contest.rs in rattle/stahl/src.
static_assert(Deathmatch::participants == 6 && Deathmatch::bodiesPerFighter == 2 && Deathmatch::deathClip.count == 9 &&
              Deathmatch::crumbleFrames == 20 && kBodyClips[0].count == 5 && kBodyClips[1].count == 6 &&
              Deathmatch::evacuation == 180 && Deathmatch::incubation == 8);
static_assert(int(StepSurface::Air) == 0 && int(StepSurface::Concrete) == 1 && int(StepSurface::Metal) == 2 &&
              int(StepSurface::Water) == 3 && int(StepSurface::Count) == 4);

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

void Deathmatch::read(rattle::Reader &from) {
    from(remaining_, transformation_);
    fighters_.resize(from.count(7));
    for (Fighter &it : fighters_)
        from(it.feet, it.alive, it.infected, it.frags, it.deaths);
}

int Deathmatch::humans() const { return static_cast<int>(std::ranges::count(fighters_, false, &Fighter::infected)); }

std::string Deathmatch::status() const {
    const int seconds = static_cast<int>(std::ceil(remaining_));
    if (infection_) {
        if (humans() == size())
            return std::format("OUTBREAK IN {} S", seconds - (evacuation - incubation));
        return std::format("{}  {}:{:02}  HUMANS {}", infected(0) ? "INFECT" : "SURVIVE", seconds / 60, seconds % 60,
                           humans());
    }
    return std::format("DEATHMATCH  {}:{:02}   FRAGS {}", seconds / 60, seconds % 60, frags(0));
}

// The fighters by frags, and those with as many by their deaths.
std::vector<int> Deathmatch::standings() const {
    std::vector<int> order(fighters_.size());
    std::iota(order.begin(), order.end(), 0);
    std::ranges::stable_sort(order, {}, [&](int id) { return std::pair(-frags(id), fighters_[id].deaths); });
    return order;
}

bool Deathmatch::playerWon() const {
    return finished() && (infection_ ? infected(0) == (humans() == 0) : standings().front() == 0);
}

std::vector<std::string> Deathmatch::results() const {
    std::vector<std::string> lines{"DEATHMATCH RESULTS", "NAME           FRAGS   DEATHS"};
    if (infection_) {
        lines[0] = humans() ? "SURVIVORS EVACUATED" : "INFECTION SPREAD";
        lines[1] = "CREW             STATUS";
        for (const int i : standings())
            lines.push_back(std::format("{:<12} {:>10}", names[i], infected(i) ? "INFECTED" : "HUMAN"));
        return lines;
    }
    for (const int i : standings())
        lines.push_back(std::format("{:<12} {:>5} {:>8}", names[i], frags(i), fighters_[i].deaths));
    return lines;
}
