#pragma once
#include "game/Challenge.h"

struct GameSession;
struct FrameState;
class MainMenu;

enum class Mode {
    Menu,
    Skill,
    Modes,
    Calendar,
    ArenaRules,
    ArenaLevel,
    Settings,
    Controls,
    Slots,
    Records,
    About,
    Playing,
    Photo,
    Ending,
    Results,
    Reward,
    RunResults
};

struct MenuPage {
    Mode mode;
    int chosen;
    bool begun;
    Modifier modifier;
    GameType pending;

    void present(FrameState &, const MainMenu &, const GameSession &, std::vector<std::string> lines, const std::string &notice) const;
};
