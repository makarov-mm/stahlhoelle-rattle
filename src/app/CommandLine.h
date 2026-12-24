#pragma once
#include "core/Vec3.h"
#include "ui/Localization.h"

#include <filesystem>
#include <optional>
#include <span>
#include <vector>

struct CaptureCamera {
    Vec3 eye;
    float yaw, pitch; // radians
    int fov;          // horizontal degrees, as in Photo Mode
};

struct Options {
    std::filesystem::path capture; // base filename for the last frame of each view
    std::optional<unsigned> seed;
    std::vector<CaptureCamera> cameras;
    bool benchmark{}, checkCampaign{}, checkDeathmatch{};
    std::optional<Language> language;
    std::optional<int> captureUiScale;
    enum class MenuPage { Main, Pause, Modes, Records, Settings, Calendar, Controls };
    std::vector<MenuPage> menus;
    int width = 1920, height = 1080;
    int captureLevel = 0;
    std::vector<int> benchmarkLevels;
    int frames = 48;
    bool pt = false, clean = false; // start path traced; hide the HUD
    bool compute = false;           // use the software BVH compute tracer even where hardware ray tracing works
    std::optional<bool> indirectLight;

    [[nodiscard]] std::filesystem::path capturePath(std::size_t shot) const;
};

[[nodiscard]] Options parseOptions(std::span<const wchar_t *const> args);
