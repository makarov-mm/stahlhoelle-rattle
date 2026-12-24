#pragma once
#include "platform/Input.h"
#include <array>
#include <filesystem>
#include <string>
#include <vector>

class Window;
class Controls {
  public:
    enum Action { Forward, Backward, Left, Right, Map, Walk, Jump, Use, Swap, Fire, Down, Count };
    static constexpr int reset = Count, back = Count + 1;
    static constexpr int shift = 16, ctrl = 17, mouse = 1;
    void read(Window &, Input &, float dt, bool playing);
    bool held(HeldKey key) const;
    bool assign(int action, int code);
    void defaults();
    void load(const std::filesystem::path &);
    bool save(const std::filesystem::path &) const;
    std::vector<std::string> lines() const;
    std::array<std::string, 8> manual() const;
    std::string useKey() const;
    bool listening{};
    float strafe{}, advance{};

  private:
    static constexpr std::array<int, Count> standard{'W', 'S', 'A', 'D', 9, shift, 32, 'E', 'Q', mouse, 'C'};
    std::array<int, Count> keys_ = standard;
    std::array<bool, Count> down_{};
    unsigned previous_{};
};
