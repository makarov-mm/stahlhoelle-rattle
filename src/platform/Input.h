#pragma once
#include <bitset>

// One-shot actions and relative mouse motion since the previous frame.
struct Input {
    float dx{}, dy{};
    int key{};
    std::bitset<128> pressed;
    void press(int code) {
        key = code;
        pressed.set(code);
    }
    bool quickSave{}, quickLoad{};
    bool audio{}, jump{}, path{}, help{}, hud{}, rate{}, reset{}, fire{}, use{};
    bool quickSwap{}, photo{}, snapshot{}, focusPick{};
    int weapon{};          // 1 to 8 if that key was pressed
    int wheel{};           // mouse wheel notches: >0 forward/up, <0 backward/down
    int zoom{};            // -1 narrower FOV, +1 wider FOV (Photo Mode)
    int step{};            // -1 for the up arrow, 1 for the down arrow
    int adjust{};          // -1 for the left arrow, 1 for the right arrow
    bool accept{}, back{}; // Enter; Esc
};

enum class HeldKey { Forward, Backward, Left, Right, Map, Fire, Walk, Ascend, Descend };
struct PixelSize {
    unsigned width{}, height{};
};
