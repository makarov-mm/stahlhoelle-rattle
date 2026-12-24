#include "app/CommandLine.h"
#include "app/PhotoMode.h"
#include "levels/LevelId.h"

#include <algorithm>
#include <cerrno>
#include <cmath>
#include <cwchar>
#include <format>
#include <limits>
#include <numbers>
#include <stdexcept>
#include <string>
#include <string_view>

namespace {
constexpr long kMaxCaptureFrames = 8192;
const std::string kUsage =
    std::format("Use --capture FILE.bmp [--level 1..{}] [--seed N] [--pt] [--compute] [--indirect on|off] "
                "[--frames N] [--benchmark] [--clean] [--menu main|pause|modes|records|settings|calendar|controls] [--language "
                "en|ru|de|fr|it|es|uk|pl] [--ui-scale 75..150] [--size W H] "
                "[--camera X Y Z YAW PITCH FOV] or --check-campaign or "
                "--check-deathmatch",
                kLevels);
} // namespace

std::filesystem::path Options::capturePath(std::size_t shot) const {
    if (cameras.size() <= 1 && menus.size() <= 1 && benchmarkLevels.size() <= 1)
        return capture;
    auto file = capture.stem();
    file += std::format("-{:02}", shot + 1);
    file += capture.extension();
    return capture.parent_path() / file;
}

Options parseOptions(std::span<const wchar_t *const> args) {
    Options opts;
    bool sized = false;
    for (std::size_t i = 1; i < args.size(); i++) {
        const std::wstring_view arg = args[i];
        const bool hasValue = i + 1 < args.size();
        if (arg == L"--capture" && hasValue) {
            opts.capture = args[++i];
            if (opts.capture.empty())
                throw std::runtime_error(kUsage);
        } else if (arg == L"--language" && hasValue) {
            const std::wstring_view value = args[++i];
            const auto language = std::ranges::find(kLanguages, value, &LanguageInfo::code);
            if (language == kLanguages.end())
                throw std::runtime_error(kUsage);
            opts.language = static_cast<Language>(language - kLanguages.begin());
        } else if (arg == L"--ui-scale" && hasValue) {
            wchar_t *end = nullptr;
            const long percent = std::wcstol(args[++i], &end, 10);
            if (*end || percent < 75 || percent > 150)
                throw std::runtime_error(kUsage);
            opts.captureUiScale = static_cast<int>(percent);
        } else if (arg == L"--indirect" && hasValue) {
            const std::wstring_view choice = args[++i];
            if (choice != L"on" && choice != L"off")
                throw std::runtime_error(kUsage);
            opts.indirectLight = choice == L"on";
        } else if (arg == L"--menu" && hasValue) {
            const std::wstring_view page = args[++i];
            if (page == L"main")
                opts.menus.push_back(Options::MenuPage::Main);
            else if (page == L"pause")
                opts.menus.push_back(Options::MenuPage::Pause);
            else if (page == L"modes")
                opts.menus.push_back(Options::MenuPage::Modes);
            else if (page == L"settings")
                opts.menus.push_back(Options::MenuPage::Settings);
            else if (page == L"calendar")
                opts.menus.push_back(Options::MenuPage::Calendar);
            else if (page == L"controls")
                opts.menus.push_back(Options::MenuPage::Controls);
            else if (page == L"records")
                opts.menus.push_back(Options::MenuPage::Records);
            else
                throw std::runtime_error(kUsage);
        } else if (arg == L"--size" && i + 2 < args.size()) {
            const auto dimension = [&] {
                wchar_t *end = nullptr;
                const long n = std::wcstol(args[++i], &end, 10);
                if (*end || n < 320 || n > 4096)
                    throw std::runtime_error(kUsage);
                return static_cast<int>(n);
            };
            sized = true;
            opts.width = dimension();
            opts.height = dimension();
        } else if (arg == L"--camera" && i + 6 < args.size()) {
            const auto number = [&] {
                const auto text = args[++i];
                wchar_t *end = nullptr;
                const float value = std::wcstof(text, &end);
                if (text == end || *end || !std::isfinite(value))
                    throw std::runtime_error(kUsage);
                return value;
            };
            const Vec3 eye{number(), number(), number()};
            const float yaw = number(), pitch = number(), fov = number();
            if (std::abs(pitch) >= 90 || fov < PhotoMode::kMinFov || fov > PhotoMode::kMaxFov || fov != std::trunc(fov))
                throw std::runtime_error(kUsage);
            constexpr float radians = std::numbers::pi_v<float> / 180;
            opts.cameras.push_back({eye, yaw * radians, pitch * radians, static_cast<int>(fov)});
        } else if (arg == L"--level" && hasValue) {
            wchar_t *end = nullptr;
            const long n = std::wcstol(args[++i], &end, 10);
            if (*end || n < 1 || n > kLevels)
                throw std::runtime_error(kUsage);
            opts.captureLevel = static_cast<int>(n - 1);
            opts.benchmarkLevels.push_back(opts.captureLevel);
        } else if (arg == L"--seed" && hasValue) {
            wchar_t *end = nullptr;
            const auto digits = args[++i];
            errno = 0;
            const unsigned long value = std::wcstoul(digits, &end, 10);
            if (value > std::numeric_limits<unsigned>::max() || end == digits || *digits == L'-' || *end ||
                errno == ERANGE)
                throw std::runtime_error(kUsage);
            opts.seed = value;
        } else if (arg == L"--frames" && hasValue) {
            const wchar_t *text = args[++i];
            wchar_t *end = nullptr;
            errno = 0;
            const long frames = std::wcstol(text, &end, 10);
            if (end == text || *end != L'\0' || errno == ERANGE)
                throw std::runtime_error(kUsage);
            opts.frames = static_cast<int>(std::clamp(frames, 1L, kMaxCaptureFrames));
        } else if (arg == L"--benchmark")
            opts.benchmark = true;
        else if (arg == L"--check-campaign")
            opts.checkCampaign = true;
        else if (arg == L"--check-deathmatch")
            opts.checkDeathmatch = true;
        else if (arg == L"--pt")
            opts.pt = true;
        else if (arg == L"--compute")
            opts.compute = true;
        else if (arg == L"--clean")
            opts.clean = true;
        else
            throw std::runtime_error(kUsage);
    }
    if (!opts.benchmark)
        opts.benchmarkLevels.clear();
    else if (!opts.benchmarkLevels.empty()) {
        opts.captureLevel = opts.benchmarkLevels.front();
        if (opts.benchmarkLevels.size() > 1 && (!opts.menus.empty() || !opts.cameras.empty()))
            throw std::runtime_error(kUsage);
    }
    if (!opts.menus.empty() && (!opts.cameras.empty() || opts.clean))
        throw std::runtime_error(kUsage);
    if (opts.capture.empty() && (opts.benchmark || sized || opts.captureUiScale || !opts.menus.empty() || !opts.cameras.empty() ||
                                 (opts.captureLevel && !opts.checkDeathmatch)))
        throw std::runtime_error(kUsage);
    return opts;
}
