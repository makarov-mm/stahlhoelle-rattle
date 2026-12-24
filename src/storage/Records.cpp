#include "storage/Records.h"
#include <algorithm>
#include <chrono>
#include <format>
#include <fstream>

void Records::load(const std::filesystem::path &directory) {
    if (directory.empty())
        return;
    std::ifstream file(directory / "records.cfg");
    Records data;
    std::string header;
    if (!(file >> header >> data.kills >> data.waves >> data.floors >> data.victories >> data.day >> data.dailyBest) ||
        header != "STAHLHOELLE-1")
        return;
    for (auto &value : data.best)
        if (!(file >> value))
            return;
    unsigned date, score, attempts, wins;
    if (data.day)
        data.history[data.day % data.history.size()] = {data.day, data.dailyBest, 1, 0};
    while (file >> date >> score >> attempts >> wins) {
        // Date zero is reserved for per-mode totals. Older readers ignore these rows.
        if (wins > attempts)
            continue;
        if (!date) {
            if (score < data.totals.size())
                data.totals[score] = {attempts, wins};
            continue;
        }
        data.history[date % data.history.size()] = {date, score, attempts, wins};
    }
    *this = data;
}

bool Records::save(const std::filesystem::path &directory) {
    if (!dirty)
        return true;
    if (directory.empty())
        return false;
    std::error_code ec;
    std::filesystem::create_directories(directory, ec);
    if (ec)
        return false;
    const auto temp = directory / "records.tmp";
    std::ofstream out(temp, std::ios::trunc);
    out << "STAHLHOELLE-1 " << kills << ' ' << waves << ' ' << floors << ' ' << victories << ' ' << day << ' '
        << dailyBest;
    for (unsigned value : best)
        out << ' ' << value;
    out << '\n';
    for (const auto &d : history)
        if (d.date)
            out << d.date << ' ' << d.score << ' ' << d.attempts << ' ' << d.wins << '\n';
    for (std::size_t i = 0; i < totals.size(); ++i)
        out << 0 << ' ' << i << ' ' << totals[i].completed << ' ' << totals[i].won << '\n';
    out.close();
    if (!out)
        return false;
    std::filesystem::rename(temp, directory / "records.cfg", ec);
    if (ec)
        return false;
    dirty = false;
    return true;
}

void Records::record(const Challenge &run, unsigned score, bool won, bool finalResult) {
    if (!run.active())
        return;
    if (run.type == GameType::Survival)
        waves = std::max(waves, run.cleared);
    if (run.type == GameType::Expedition)
        floors = std::max(floors, run.cleared);
    if (finalResult) {
        auto &total = totals[static_cast<unsigned>(run.type)];
        ++total.completed;
        total.won += won;
        victories += won;
    }
    if (finalResult && run.type == GameType::Daily) {
        auto &entry = history[run.seed % history.size()];
        if (entry.date != run.seed)
            entry = {run.seed};
        ++entry.attempts;
        entry.wins += won;
        entry.score = std::max(entry.score, score);
        if (run.seed >= day) {
            day = run.seed;
            dailyBest = entry.score;
        }
    }
    auto &high = best[static_cast<unsigned>(run.type)];
    high = std::max(high, score);
    dirty = true;
}

bool Records::unlocked(Modifier mod) const {
    switch (mod) {
    case Modifier::Leech:
        return kills >= 25;
    case Modifier::FastHands:
        return waves >= 3;
    case Modifier::IronSkin:
        return floors >= 2;
    default:
        return true;
    }
}

Modifier Records::cycle(Modifier mod, int step) const {
    constexpr int n = static_cast<int>(kModifiers.size());
    do {
        mod = static_cast<Modifier>((int(mod) + n + (step < 0 ? -1 : 1)) % n);
    } while (!unlocked(mod));
    return mod;
}

std::vector<std::string> Records::lines() const {
    std::vector<std::string> rows{"PERSONAL BESTS"};
    for (std::size_t i = 0; i < best.size(); ++i)
        rows.push_back(std::format("{:<20}{:>9}", kModes[i], best[i]));
    rows.push_back(std::format("TODAY UTC {:>19}", day == Challenge::today() ? dailyBest : 0));
    rows.push_back(std::format("KILLS {}   WINS {}", kills, victories));
    rows.push_back(std::format("WAVES {}   FLOORS {}", waves, floors));
    rows.emplace_back("ACHIEVEMENTS / MODIFIERS");
    const std::array goals{"KILLS 25", "WAVES 3", "FLOORS 2"};
    for (int i = 1; i < int(kModifiers.size()); ++i)
        rows.push_back(std::format("{:<14} {:>12}", kModifiers[i], unlocked(Modifier(i)) ? "UNLOCKED" : goals[i - 1]));
    return rows;
}

std::vector<std::string> Records::calendar() const {
    using namespace std::chrono;
    std::vector<std::string> rows;
    const unsigned today = Challenge::today();
    for (unsigned i = 0; i < 14; ++i) {
        const unsigned date = today - i;
        const year_month_day ymd{sys_days{days{date}}};
        const auto &d = history[date % history.size()];
        rows.push_back(std::format("{:02}.{:02}   L{}   {:>6}   {}", unsigned(ymd.day()), unsigned(ymd.month()),
                                   Challenge::dailyLevel(date) + 1, d.date == date ? std::to_string(d.score) : "-",
                                   d.date == date ? std::format("{}/{}", d.wins, d.attempts) : "-"));
    }
    return rows;
}

std::vector<std::string> Records::statistics() const {
    std::vector<std::string> rows{"STATISTICS    COMPLETED / WINS"};
    for (std::size_t i = 0; i < totals.size(); ++i)
        rows.push_back(std::format("{:<18}{:>5} / {:<5}", kModes[i], totals[i].completed, totals[i].won));
    rows.emplace_back("ACHIEVEMENTS");
    auto badge = [&](std::string_view name, bool achieved) {
        rows.push_back(std::format("{:<21} {}", name, achieved ? "UNLOCKED" : "LOCKED"));
    };
    badge("FIRST VICTORY", victories > 0);
    badge("VETERAN - KILLS 100", kills >= 100);
    badge("DAILY VICTORY", totals[unsigned(GameType::Daily)].won != 0);
    badge("BOSS HUNTER", totals[unsigned(GameType::BossRush)].won != 0);
    badge("ALL MODES", std::ranges::all_of(totals, [](const Summary &r) { return r.completed > 0; }));
    return rows;
}
