#include "app/Settings.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cerrno>
#include <format>
#include <fstream>
#include <locale>
#include <sstream>
#include <string_view>
#include <system_error>

namespace fs = std::filesystem;

namespace {
    struct SettingRange {
        int minimum, maximum, step;

        [[nodiscard]] int snap(int value) const {
            const int offset = std::clamp(value, minimum, maximum) - minimum;
            return std::min(maximum, minimum + ((offset + step / 2) / step) * step);
        }

        [[nodiscard]] int adjust(int value, int steps) const {
            const auto next = value + static_cast<long long>(steps) * step;
            return static_cast<int>(std::clamp<long long>(next, minimum, maximum));
        }
    };

    constexpr SettingRange kSensitivity {
        .minimum = 10, 
        .maximum = 300, 
        .step = 5
    };

    constexpr SettingRange kFieldOfView {
        .minimum = 80,
        .maximum = 120, 
        .step = 5
    };

    constexpr SettingRange kVolume {
        .minimum = 0,
        .maximum = 100,
        .step = 10
    };

    constexpr SettingRange kBrightness {
        .minimum = 50, 
        .maximum = 150,
        .step = 10
    };

    struct ScalePreset {
        int percent;
        std::string_view label;
    };

    constexpr std::array kScales{
        ScalePreset {
            .percent = 50, 
            .label = "PERF 50%"
        }, 
        ScalePreset {
            .percent = 58,
            .label = "BALANCED 58%"
        },
        ScalePreset {
            .percent = 67, 
            .label = "QUALITY 67%"
        },
        ScalePreset {
            .percent = 100,
            .label = "NATIVE 100%"
        }
    };

    auto nearest_scale(int value) {
        value = std::clamp(value, 50, 100);

        return std::ranges::min_element(kScales, {}, [value](const ScalePreset &preset) {
            return std::abs(static_cast<long long>(value) - preset.percent);
        });
    }

    int adjust_volume(const int value, const int delta) {
        if (delta)
            return kVolume.adjust(value, delta);
        return value > kVolume.minimum ? kVolume.minimum : kVolume.maximum;
    }

    template <class Choice> Choice cycle(Choice value, const int direction, Choice last) {
        const int count = static_cast<int>(last) + 1;
        return static_cast<Choice>((static_cast<int>(value) + direction + count) % count);
    }

    std::string_view crosshair_name(const Crosshair style) {
        switch (style) {
        case Crosshair::Dot:
            return "DOT";
        case Crosshair::Off:
            return "OFF";
        default:
            return "CROSS";
        }
    }

    std::string_view aa_name(const AntiAliasing mode) {
        switch (mode) {
        case AntiAliasing::Off:
            return "OFF";
        case AntiAliasing::Fxaa:
            return "FXAA";
        default:
            return "TAA";
        }
    }
}

void Settings::clamp() {
    uiScale = std::clamp(uiScale, 75, 150);
    language = std::clamp(language, Language::English, kLastLanguage);
    mouseSensitivity = kSensitivity.snap(mouseSensitivity);
    fov = kFieldOfView.snap(fov);
    soundVolume = kVolume.snap(soundVolume);
    musicVolume = kVolume.snap(musicVolume);
    renderScale = nearest_scale(renderScale)->percent;
    brightness = kBrightness.snap(brightness);
    antiAliasing = std::min(antiAliasing, AntiAliasing::Taa);

    if (crosshair > Crosshair::Off)
        crosshair = Crosshair::Cross;
}

bool Settings::change(int row, int delta, bool toggle, const RenderCaps &caps) {
    if (delta == 0 && !toggle)
        return false;

    const Settings before = *this;
    const int dir = delta < 0 ? -1 : 1;

    switch (row) {
    case MouseSensitivity:
        if (delta != 0)
            mouseSensitivity = kSensitivity.adjust(mouseSensitivity, delta);
        break;
    case InvertY:
        invertY = !invertY;
        break;
    case FieldOfView:
        if (delta != 0)
            fov = kFieldOfView.adjust(fov, delta);
        break;
    case CameraSway:
        cameraMotion = !cameraMotion;
        break;
    case SoundVolume:
        soundVolume = adjust_volume(soundVolume, delta);
        break;
    case MusicVolume:
        musicVolume = adjust_volume(musicVolume, delta);
        break;
    case Fullscreen:
        fullscreen = !fullscreen;
        break;
    case Vsync:
        vsync = !vsync;
        break;
    case RayTracer:
        // Without working hardware ray tracing the compute tracer is the only choice.
        if (caps.hardwareRt)
            computeBvh = !computeBvh;
        break;
    case RenderMode:
        pathTraced = !pathTraced;
        break;
    case IndirectLight:
        if (caps.indirectLight && !pathTraced)
            indirectLight = !usesIndirectLight(caps);
        break;
    case AntiAliasingMode:
        // Path tracing accumulates stochastic subpixel rays directly; temporal upscaling requires TAA.
        if (canAdjustAA())
            antiAliasing = cycle(antiAliasing, dir, AntiAliasing::Taa);
        break;
    case Upscaling: {
        const ptrdiff_t index = nearest_scale(renderScale) - kScales.begin();
        constexpr ptrdiff_t count = std::ssize(kScales);
        const long long next = (index + (delta == 0 ? -1 : dir) + count) % count;
        renderScale = kScales[next].percent;
        break;
    }
    case CharacterDetail:
        smoothCharacters = !usesSmoothCharacters(caps);
        break;
    case Brightness:
        if (delta != 0)
            brightness = kBrightness.adjust(brightness, delta);
        break;
    case CrosshairStyle:
        crosshair = cycle(crosshair, dir, Crosshair::Off);
        break;
    case ShowFps:
        showFps = !showFps;
        break;
    case InterfaceLanguage:
        language = cycle(language, dir, kLastLanguage);
        break;
    case UiScale:
        uiScale = std::clamp(uiScale + dir * 5, 75, 150);
        break;
    case ResetDefaults:
        if (toggle)
            *this = Settings{};
        break;
    default:
        break;
    }

    clamp();
    return *this != before;
}

std::vector<std::string> Settings::menu_lines(int chosen, const RenderCaps &caps) const {
    const auto entry = [&](const int index, std::string_view label, std::string_view value, const bool adjustable = true) {
        const std::string framed = index == chosen && adjustable 
            ? std::format("< {} >", value) 
            : std::format("  {}  ", value);

        return std::format("{:<18}{:>16}", label, framed);
    };

    const auto percent = [](int v) { return std::format("{}%", v); };
    const auto on_off = [](bool on) -> std::string_view { return on ? "ON" : "OFF"; };
    const std::string_view aaLabel = pathTraced ? "PT ACCUM" : (renderScale < 100 ? "TAA" : aa_name(antiAliasing));

    std::vector<std::string> rows;
    rows.reserve(kRowCount);
    rows.push_back(entry(MouseSensitivity, "MOUSE SENSITIVITY", percent(mouseSensitivity)));
    rows.push_back(entry(InvertY, "INVERT MOUSE Y", on_off(invertY)));
    rows.push_back(entry(FieldOfView, "FIELD OF VIEW", std::format("{} DEG", fov)));
    rows.push_back(entry(CameraSway, "CAMERA MOTION", on_off(cameraMotion)));
    rows.push_back(entry(SoundVolume, "SOUND VOLUME", percent(soundVolume)));
    rows.push_back(entry(MusicVolume, "MUSIC VOLUME", percent(musicVolume)));
    rows.push_back(entry(Fullscreen, "FULL SCREEN", on_off(fullscreen)));
    rows.push_back(entry(Vsync, "VSYNC", on_off(vsync)));
    rows.push_back(entry(RayTracer, "RAY TRACING",
                         caps.hardwareRtRetry   ? "HARDWARE (RESTART)"
                         : usesComputeBvh(caps) ? "COMPUTE"
                                                : "HARDWARE",
                         !caps.hardwareRtRetry && (caps.hardwareRt || caps.hardwareRtBlocked)));
    rows.push_back(entry(RenderMode, "RENDER MODE", pathTraced ? "PATH TRACE" : "LIVE RT"));
    rows.push_back(entry(IndirectLight, "INDIRECT LIGHT", on_off(pathTraced || usesIndirectLight(caps)),
                         caps.indirectLight && !pathTraced));
    rows.push_back(entry(AntiAliasingMode, "ANTI-ALIASING", aaLabel, canAdjustAA()));
    rows.push_back(entry(Upscaling, "UPSCALING", nearest_scale(renderScale)->label));
    // The levels in memory keep the meshes they were built with until they are built again.
    const bool smooth = usesSmoothCharacters(caps);
    rows.push_back(entry(CharacterDetail, "MODEL DETAIL",std::format("{}{}", smooth ? "HIGH" : "LOW", smooth != caps.smoothCharactersLoaded ? " (RESTART)" : "")));
    rows.push_back(entry(Brightness, "BRIGHTNESS", percent(brightness)));
    rows.push_back(entry(CrosshairStyle, "CROSSHAIR", crosshair_name(crosshair)));
    rows.push_back(entry(ShowFps, "SHOW FPS", on_off(showFps)));
    rows.push_back(entry(InterfaceLanguage, "LANGUAGE", kLanguages[static_cast<unsigned>(language)].name));
    rows.push_back(entry(UiScale, "UI SCALE", percent(uiScale)));
    rows.emplace_back("CONTROLS");
    rows.emplace_back("RESET DEFAULTS");
    rows.emplace_back("BACK");
    return rows;
}

fs::path Settings::filePath(const fs::path &directory) {
    return directory.empty() ? fs::path{} : directory / L"settings.cfg";
}

bool Settings::load(const fs::path &directory) {
    const fs::path path = filePath(directory);

    if (path.empty())
        return false;

    std::ifstream in(path);

    if (!in)
        return false;

    in.imbue(std::locale::classic());
    Settings loaded = *this;
    std::string line;

    while (std::getline(in, line)) {
        std::istringstream row(line);
        row.imbue(std::locale::classic());
        std::string key;
        int value = 0;
        if (!(row >> key >> value))
            continue;
        if (key == "mouse_sensitivity")
            loaded.mouseSensitivity = value;
        else if (key == "invert_y")
            loaded.invertY = value != 0;
        else if (key == "fov")
            loaded.fov = value;
        else if (key == "camera_motion")
            loaded.cameraMotion = value != 0;
        else if (key == "sound_volume")
            loaded.soundVolume = value;
        else if (key == "music_volume")
            loaded.musicVolume = value;
        else if (key == "fullscreen")
            loaded.fullscreen = value != 0;
        else if (key == "vsync")
            loaded.vsync = value != 0;
        else if (key == "compute_bvh")
            loaded.computeBvh = value != 0;
        else if (key == "path_traced")
            loaded.pathTraced = value != 0;
        else if (key == "indirect_light")
            loaded.indirectLight = value != 0;
        else if (key == "anti_aliasing")
            loaded.antiAliasing = static_cast<AntiAliasing>(std::clamp(value, 0, static_cast<int>(AntiAliasing::Taa)));
        else if (key == "render_scale")
            loaded.renderScale = value;
        else if (key == "brightness")
            loaded.brightness = value;
        else if (key == "crosshair")
            loaded.crosshair = static_cast<Crosshair>(std::clamp(value, 0, static_cast<int>(Crosshair::Off)));
        else if (key == "show_fps")
            loaded.showFps = value != 0;
        else if (key == "language")
            loaded.language = static_cast<Language>(value);
        else if (key == "ui_scale")
            loaded.uiScale = value;
        else if (key == "smooth_characters")
            loaded.smoothCharacters = value != 0;
    }

    loaded.clamp();
    *this = loaded;
    return true;
}

bool Settings::save(const fs::path &directory) const {
    const fs::path path = filePath(directory);

    if (path.empty())
        return false;

    std::error_code ec;
    fs::create_directories(directory, ec);

    if (ec)
        return false;

    Settings clean = *this;
    clean.clamp();

    // Reserve a sibling exclusively so two game instances never truncate each other's pending settings.
    static std::atomic_uint64_t serial{};
    fs::path tmp;
    std::ofstream out;

    do {
        tmp = path;
        tmp += std::format(".{}.tmp", serial.fetch_add(1, std::memory_order_relaxed));
        errno = 0;
        out.open(tmp, std::ios::binary | std::ios::noreplace);
    } while (!out && errno == EEXIST);

    if (!out)
        return false;

    out << std::format(
        "mouse_sensitivity {}\n"
        "invert_y {}\n"
        "fov {}\n"
        "camera_motion {}\n"
        "sound_volume {}\n"
        "music_volume {}\n"
        "fullscreen {}\n"
        "vsync {}\n"
        "compute_bvh {}\n"
        "path_traced {}\n"
        "anti_aliasing {}\n"
        "render_scale {}\n"
        "brightness {}\n"
        "crosshair {}\n"
        "show_fps {}\n",
        clean.mouseSensitivity, clean.invertY ? 1 : 0,
        clean.fov,
        clean.cameraMotion ? 1 : 0,
        clean.soundVolume,
        clean.musicVolume,
        clean.fullscreen ? 1 : 0,
        clean.vsync ? 1 : 0,
        clean.computeBvh ? 1 : 0,
        clean.pathTraced ? 1 : 0,
        static_cast<unsigned>(clean.antiAliasing),
        clean.renderScale,
        clean.brightness,
        static_cast<unsigned>(clean.crosshair),
        clean.showFps ? 1 : 0);

    out << std::format("language {}\nui_scale {}\n", static_cast<int>(clean.language), clean.uiScale);

    // Left out while the GPU decides, so that a new GPU gets its own default.
    if (clean.indirectLight)
        out << std::format("indirect_light {}\n", *clean.indirectLight ? 1 : 0);
    if (clean.smoothCharacters)
        out << std::format("smooth_characters {}\n", *clean.smoothCharacters ? 1 : 0);

    out.close();

    if (out) {
        fs::rename(tmp, path, ec);
        if (!ec)
            return true;
    }

    fs::remove(tmp, ec);
    return false;
}
