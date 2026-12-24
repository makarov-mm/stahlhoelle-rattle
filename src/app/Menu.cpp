#include "app/Menu.h"

#include <format>
#include <iterator>

MainMenu::MainMenu(bool inMatch, bool begun, bool canPhoto) {
    if (begun)
        actions_[count_++] = MenuAction::Resume;

    if (canPhoto)
        actions_[count_++] = MenuAction::Photo;

    if (!inMatch) {
        actions_[count_++] = MenuAction::NewGame;
        actions_[count_++] = MenuAction::Modes;
        actions_[count_++] = MenuAction::Load;
    }

    actions_[count_++] = MenuAction::Settings;

    if (!inMatch)
        actions_[count_++] = MenuAction::Records;

    actions_[count_++] = inMatch ? MenuAction::EndMatch : MenuAction::About;
    actions_[count_++] = MenuAction::Quit;
}

int MainMenu::row_of(const MenuAction action) const {
    for (int row = 0; row < count_; ++row)
        if (actions_[row] == action)
            return row;

    return 0;
}

std::vector<std::string> MainMenu::labels() const {
    constexpr std::array labels{
        "RESUME",
        "PHOTO MODE",
        "NEW CAMPAIGN",
        "GAME MODES",
        "LOAD GAME",
        "SETTINGS",
        "RECORDS",
        "ABOUT",
        "END MATCH",
        "QUIT"
    };

    static_assert(labels.size() == static_cast<std::size_t>(MenuAction::Count));
    std::vector<std::string> result;
    result.reserve(count_);

    for (int row = 0; row < count_; ++row)
        result.emplace_back(labels[static_cast<std::size_t>(actions_[row])]);

    return result;
}

std::string result_buttons(const int selected) {
    std::string buttons;

    for (int i = 0; i < std::ssize(kResultLabels); ++i)
        buttons += std::format("{}{}{} ", i == selected ? ">" : " ", kResultLabels[i], i == selected ? "<" : " ");

    return buttons;
}
