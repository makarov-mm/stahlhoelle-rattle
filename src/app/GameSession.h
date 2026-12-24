#pragma once
#include "game/Player.h"
#include "game/Station.h"
#include "storage/Records.h"

struct GameSession {
    Player player;
    Station station;
    ArenaRules arenaRules;
    Records records;

    void reset(Scene &);
    // Begins the next campaign of an expedition, whose run goes on.
    void renew(Scene &);
    // Begins a challenge or a match.
    void start(Scene &, const Trial &chosen, Modifier);
    void countKills();
    void record_result();
    void restored() { countedKills = station.kills; }

  private:
    void clear(Scene &);

    unsigned countedKills{};
};
