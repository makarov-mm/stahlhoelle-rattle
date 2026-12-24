#pragma once
#include <array>
#include <cstddef>
#include <string>
#include <vector>

enum class MenuAction { Resume, Photo, NewGame, Modes, Load, Settings, Records, About, EndMatch, Quit, Count };

// A label can change independently of the action it invokes.
class MainMenu {
  public:
    MainMenu(bool inMatch, bool begun, bool canPhoto);
    [[nodiscard]] MenuAction action(int row) const { return actions_[row]; }
    [[nodiscard]] int row_of(MenuAction action) const;
    [[nodiscard]] std::vector<std::string> labels() const;

  private:
    std::array<MenuAction, static_cast<std::size_t>(MenuAction::Count)> actions_{};
    int count_ = 0;
};

enum class ResultAction { Rematch, NewLayout, MainMenu };
inline constexpr std::array kResultLabels{"REMATCH", "NEW LAYOUT", "MAIN MENU"};
[[nodiscard]] std::string result_buttons(int selected);
