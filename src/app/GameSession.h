#pragma once
#include "game/Player.h"
#include "game/Station.h"
#include "storage/Records.h"

struct GameSession {
    Player player;
    Station station;
    Challenge run;
    ArenaRules arenaRules;
    Records records;

    void reset(Scene &);
    void start(Scene &, Modifier);
    void countKills();
    void record_result();
    void restored() { countedKills = station.kills; }

  private:
    unsigned countedKills{};
};
