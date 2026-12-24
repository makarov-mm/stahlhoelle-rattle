#include "app/Controls.h"
#include "platform/windows/Window.h"

#include <Xinput.h> // needs <windows.h>, which Window.h provides

#pragma comment(lib, "xinput9_1_0.lib")

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <cmath>
#include <format>
#include <fstream>

namespace {
enum Button : unsigned {
    A = 1,
    B = 2,
    X = 4,
    Y = 8,
    Start = 16,
    Up = 32,
    South = 64,
    West = 128,
    East = 256,
    LB = 512,
    RB = 1024,
    Trigger = 2048,
    Select = 4096,
    Slow = 8192
};
struct Pad {
    unsigned buttons{};
    float x{}, y{}, lookX{}, lookY{};
};
Pad poll(Window &window) {
    Pad p;
    if (GetForegroundWindow() != window.handle())
        return p;
    XINPUT_STATE state{};
    static ULONGLONG retryAt{};
    const auto now = GetTickCount64();
    if (now < retryAt)
        return p;
    if (XInputGetState(0, &state) != ERROR_SUCCESS) {
        retryAt = now + 1000;
        return p;
    }
    const auto &g = state.Gamepad;
    constexpr unsigned mask[]{XINPUT_GAMEPAD_A,
                              XINPUT_GAMEPAD_B,
                              XINPUT_GAMEPAD_X,
                              XINPUT_GAMEPAD_Y,
                              XINPUT_GAMEPAD_START,
                              XINPUT_GAMEPAD_DPAD_UP,
                              XINPUT_GAMEPAD_DPAD_DOWN,
                              XINPUT_GAMEPAD_DPAD_LEFT,
                              XINPUT_GAMEPAD_DPAD_RIGHT,
                              XINPUT_GAMEPAD_LEFT_SHOULDER,
                              XINPUT_GAMEPAD_RIGHT_SHOULDER};
    for (unsigned i = 0; i < std::size(mask); ++i)
        if (g.wButtons & mask[i])
            p.buttons |= 1u << i;
    if (g.bRightTrigger > 40)
        p.buttons |= Trigger;
    if (g.bLeftTrigger > 40)
        p.buttons |= Slow;
    if (g.wButtons & XINPUT_GAMEPAD_BACK)
        p.buttons |= Select;
    p.x = g.sThumbLX / 32768.f;
    p.y = g.sThumbLY / 32768.f;
    p.lookX = g.sThumbRX / 32768.f;
    p.lookY = -g.sThumbRY / 32768.f;
    return p;
}
bool validKey(int k) {
    return (k >= 'A' && k <= 'Z' && k != 'R' && k != 'F' && k != 'M') || k == 9 || k == 32 || k == Controls::shift ||
           k == Controls::mouse;
}
std::string keyName(int k) {
    switch (k) {
    case 1:
        return "MOUSE 1";
    case 9:
        return "TAB";
    case 16:
        return "SHIFT";
    case 32:
        return "SPACE";
    default:
        return std::string(1, char(k));
    }
}
} // namespace
bool Controls::assign(int action, int code) {
    if (action < 0 || action >= Count || !validKey(code))
        return false;
    auto it = std::ranges::find(keys_, code);
    if (it != keys_.end())
        std::swap(*it, keys_[action]);
    else
        keys_[action] = code;
    return true;
}
void Controls::defaults() { keys_ = standard; }
void Controls::load(const std::filesystem::path &dir) {
    std::ifstream in(dir / "controls.cfg");
    auto keys = standard;
    for (auto i = keys.begin(); i != keys.end(); ++i)
        if (!(in >> *i) || !validKey(*i) || std::find(keys.begin(), i, *i) != i)
            return;
    keys_ = keys;
}
bool Controls::save(const std::filesystem::path &dir) const {
    if (dir.empty())
        return false;
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    if (ec)
        return false;
    const auto path = dir / "controls.cfg";
    static std::atomic_uint64_t serial{};
    std::filesystem::path tmp;
    std::ofstream out;
    do {
        tmp = path;
        tmp += std::format(".{}.tmp", serial.fetch_add(1, std::memory_order_relaxed));
        errno = 0;
        out.open(tmp, std::ios::binary | std::ios::noreplace);
    } while (!out && errno == EEXIST);
    if (!out)
        return false;
    for (int k : keys_)
        out << k << ' ';
    out.close();
    if (out) {
        std::filesystem::rename(tmp, path, ec);
        if (!ec)
            return true;
    }
    std::filesystem::remove(tmp, ec);
    return false;
}
std::vector<std::string> Controls::lines() const {
    constexpr std::array labels{"FORWARD", "BACKWARD", "LEFT",       "RIGHT", "MAP",    "WALK",
                                "JUMP",    "USE",      "QUICK SWAP", "FIRE",  "DESCEND"};
    std::vector<std::string> rows;
    for (int i = 0; i < Count; ++i)
        rows.push_back(std::format("{:<15}{:>10}", labels[i], keyName(keys_[i])));
    rows.emplace_back("RESET KEYS");
    rows.emplace_back("BACK");
    return rows;
}
std::string Controls::useKey() const { return keyName(keys_[Use]); }

std::array<std::string, 8> Controls::manual() const {
    const auto name = [&](Action action) {
        return keys_[action] == mouse ? std::string("LMB") : keyName(keys_[action]);
    };
    return {"FIELD MANUAL",
            "MOUSE - LOOK          ESC - MENU",
            std::format("{} {} {} {} - RUN  {} - WALK  {} - MAP", name(Forward), name(Left), name(Backward),
                        name(Right), name(Walk), name(Map)),
            std::format("{} - JUMP    {}, {} - CLIMB", name(Jump), name(Forward), name(Backward)),
            std::format("{} - FIRE   1-8, WHEEL, {} - WEAPON", name(Fire), name(Swap)),
            "F2 - RT OR PT         F3 - HUD",
            "F4 - FPS   F5 - PHOTO   F11 - FULL SCREEN",
            std::format("{} - USE    M - SOUND    R - RESTART", name(Use))};
}
bool Controls::held(HeldKey key) const {
    constexpr Action map[]{Forward, Backward, Left, Right, Map, Fire, Walk, Jump, Down};
    return down_[map[static_cast<int>(key)]];
}
void Controls::read(Window &window, Input &input, float dt, bool playing) {
    if (input.fire)
        input.press(mouse);
    for (int i = 0; i < Count; ++i) {
        down_[i] = window.keyHeld(keys_[i]);
    }
    down_[Down] |= window.keyHeld(ctrl);
    input.jump = input.pressed[keys_[Jump]];
    input.use = input.pressed[keys_[Use]];
    input.quickSwap = input.pressed[keys_[Swap]];
    input.fire = input.pressed[keys_[Fire]];
    const auto pad = poll(window);
    const auto edge = pad.buttons & ~previous_;
    previous_ = pad.buttons;
    auto axis = [](float v) {
        constexpr float dead = .20f;
        return std::copysign(std::max(0.f, std::abs(v) - dead) / (1 - dead), v);
    };
    strafe = axis(pad.x);
    advance = axis(pad.y);
    constexpr float speed = 1250.f;
    input.dx += axis(pad.lookX) * dt * speed;
    input.dy += axis(pad.lookY) * dt * speed;
    input.back |= (edge & (B | Start)) != 0;
    input.accept |= (edge & A) != 0;
    if (!playing) {
        if (edge & (Up | South))
            input.step = edge & Up ? -1 : 1;
        if (edge & (West | East))
            input.adjust = edge & West ? -1 : 1;
    }
    input.jump |= (edge & A) != 0;
    input.use |= (edge & X) != 0;
    input.quickSwap |= (edge & Y) != 0;
    if (edge & (LB | RB))
        input.wheel = edge & LB ? -1 : 1;
    input.fire |= (edge & Trigger) != 0;
    down_[Fire] |= (pad.buttons & Trigger) != 0;
    down_[Map] |= (pad.buttons & Select) != 0;
    down_[Walk] |= (pad.buttons & Slow) != 0;
}
