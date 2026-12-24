#include "ui/MenuPage.h"
#include "app/GameSession.h"
#include "app/Menu.h"
#include "levels/LevelThemes.h"
#include "render/Hud.h"
#include <cmath>
#include <format>
#include <utility>

void MenuPage::present(FrameState &state, const MainMenu &menu, const GameSession &session,
                       std::vector<std::string> lines, const std::string &notice) const {
    const auto &station = session.station;
    const auto &run = session.run;
    const auto &records = session.records;
    const bool playing = mode == Mode::Playing, photoMode = mode == Mode::Photo;
    state.menuHeading.clear();
    if (mode == Mode::Ending) {
        // The game is over: what it came to, until Enter goes back to the menu.
        const int seconds = static_cast<int>(station.elapsed);
        const auto row = [](std::string_view what, const std::string &value) {
            return std::format("{:<16}{:>12}", what, value);
        };
        lines = {"THE GAME IS COMPLETE",
                 "",
                 row("TIME", std::format("{}:{:02}:{:02}", seconds / 3600, seconds / 60 % 60, seconds % 60)),
                 row("ENEMIES KILLED", std::format("{} OF {}", station.fallen(), spawns.size())),
                 row("ITEMS FOUND", std::format("{} OF {}", station.score.items, collectibleCount())),
                 row("SHOTS FIRED", std::format("{}", station.score.shots)),
                 row("WOUNDS TAKEN", std::format("{}", static_cast<int>(station.score.wounds))),
                 row("HEALTH LEFT", std::format("{}", static_cast<int>(std::ceil(station.loadout.health))))};
    } else if (mode == Mode::About) {
        lines = {"ABOUT STAHLHÖLLE",           "MODELS / PANELS / SFX - LIBREQUAKE", "SFX - FREEDOOM AND BLASPHEMER",
                 "MUSIC DECODER - STB VORBIS", "LICENCES IN ASSETS/NOTICES.TXT",     "",
                 "2026 MYKHAILO MAKAROV"};
    } else if (mode == Mode::Modes) {
        lines.assign(kModes.begin(), kModes.end());
        state.menuHeading = "GAME MODES";
    } else if (mode == Mode::Menu) {
        lines = menu.labels();
        if (begun && !run.active())
            lines[menu.row_of(MenuAction::Load)] = "SAVE / LOAD";
        state.menuHeading = begun ? "PAUSED" : "MAIN MENU";
        if (run.active() && !station.match)
            lines[menu.row_of(MenuAction::EndMatch)] = "END RUN";
    } else if (mode == Mode::Records) {
        lines = chosen ? records.statistics() : records.lines();
        state.menuHeading = chosen ? "STATISTICS" : "RECORDS";
    } else if (mode == Mode::RunResults) {
        lines = run.results();
    } else if (mode == Mode::Reward) {
        lines = run.offers();
        state.menuHeading = run.type == GameType::Survival   ? std::format("SUPPLIES   {} CR", run.credits)
                            : run.type == GameType::BossRush ? "CHOOSE SUPPLIES"
                                                             : "CHOOSE A PERK";
    } else if (mode == Mode::ArenaLevel) {
        state.menuHeading = kModes[static_cast<unsigned>(pending)];
        lines.clear();
        for (int i = 0; i < kLevels; ++i)
            lines.push_back(std::format("{}  {}", i + 1, kLevelThemes[i].name));
    } else if (mode == Mode::Skill) {
        state.menuHeading = "NEW CAMPAIGN";
        lines = {"EASY", "NORMAL", "HARD", "HELL"};
    }
    state.screen = mode == Mode::Records || mode == Mode::RunResults ? Screen::About
                   : mode == Mode::Reward || mode == Mode::Modes     ? Screen::Menu
                   : mode == Mode::Results                           ? Screen::About
                   : mode == Mode::Settings                          ? Screen::Settings
                   : mode == Mode::ArenaLevel                        ? Screen::Menu
                   : mode == Mode::Skill                             ? Screen::Menu
                   : mode == Mode::Menu                              ? Screen::Menu
                   : mode == Mode::About                             ? Screen::About
                   : mode == Mode::Ending                            ? Screen::Ending
                                                                     : Screen::Game;
    if (mode == Mode::Results) {
        lines = station.match->results();
        lines.push_back(result_buttons(chosen));
    }
    if (mode == Mode::Slots || mode == Mode::Controls)
        state.screen = Screen::Menu;
    state.lines = std::move(lines);
    state.chosen = chosen;
    state.prompt = photoMode                  ? "- + FOV  F2 PT  F3 HUD  F12 SAVE  ESC EXIT"
                   : mode == Mode::ArenaLevel ? "CHOOSE LEVEL    ESC - BACK"
                   : mode == Mode::Modes      ? kModeHints[chosen]
                   : mode == Mode::Records    ? "LEFT RIGHT - STATISTICS    ESC - BACK"
                   : mode == Mode::RunResults ? "ENTER OR ESC - BACK"
                   : mode == Mode::Reward     ? (!notice.empty() ? notice : "ENTER - CHOOSE   ESC - END RUN")
                   : mode == Mode::Settings   ? "ARROWS - CHANGE    ENTER - TOGGLE    ESC - BACK"
                   : mode == Mode::Results    ? "ARROWS - CHOOSE    ENTER - CONFIRM"
                   : station.match && station.dead && playing    ? "BACK IN THE FIGHT SHORTLY"
                   : mode == Mode::Skill                         ? "CHOOSE DIFFICULTY"
                   : mode == Mode::About || mode == Mode::Ending ? "ENTER OR ESC - BACK"
                   : mode == Mode::Menu ? (!notice.empty() ? notice : "ARROWS - CHOOSE     ENTER - CONFIRM")
                   : station.fade >= 1  ? "PRESS ENTER"
                                        : "";
    if (mode == Mode::Calendar) {
        state.screen = Screen::Menu;
        state.menuHeading = "DAILY   UTC   BEST   WINS / TRIES";
        state.lines = records.calendar();
        state.prompt = std::format("{}   ENTER - PLAY", Challenge::dailyRule(Challenge::today() - chosen));
    }
    if (mode == Mode::ArenaRules) {
        state.screen = Screen::Menu;
        state.menuHeading = "DEATHMATCH";
        state.lines = session.arenaRules.lines();
        state.prompt = "ARROWS - CHANGE   ENTER - CHOOSE";
    }
    if (mode == Mode::Modes && chosen == int(GameType::Daily))
        state.menuHeading = std::format("UTC - {}", Challenge::dailyRule(Challenge::today()));
    else if (mode == Mode::Modes && chosen < int(GameType::Infection) && records.cycle(modifier, 1) != modifier)
        state.menuHeading = std::format("< {} >", kModifiers[int(modifier)]);
}
