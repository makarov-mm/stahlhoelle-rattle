#pragma once
#include <string>

struct FrameState;
struct GameSession;
struct Scene;
struct PhotoMode;

struct HudContext {
    int room;
    bool playing, photoMode, atPour, atPump, atTerminal;
    void present(FrameState &, const GameSession &, const Scene &, const PhotoMode &, const std::string &notice) const;
};
