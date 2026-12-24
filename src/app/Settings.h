#pragma once
// Player preferences persisted to settings.cfg in the save folder, separate from campaign checkpoints.

#include "core/Camera.h"
#include "ui/Localization.h"

#include <cmath>
#include <cstdint>
#include <filesystem>
#include <numbers>
#include <optional>
#include <string>
#include <vector>

enum class Crosshair : std::uint32_t { Cross = 0, Dot = 1, Off = 2 };
enum class AntiAliasing : std::uint32_t { Off = 0, Fxaa = 1, Taa = 2 };

// What the running machine can actually do; the menu only offers options that work.
struct RenderCaps {
    bool hardwareRt = true;
    bool ampleVideoMemory = true;       // room for the full characters
    bool smoothCharactersLoaded = true; // what the scene in memory was built with
    bool hardwareRtBlocked = false;     // hardware RT failed before on this driver; the player may ask for a retry
    bool hardwareRtRetry = false;       // a retry is due at the next launch
    bool indirectLight = true;          // the renderer can trace the light between surfaces in Live RT
};

struct Settings {
    enum Row : int {
        MouseSensitivity,
        InvertY,
        FieldOfView,
        CameraSway,
        SoundVolume,
        MusicVolume,
        Fullscreen,
        Vsync,
        RayTracer,
        RenderMode,
        IndirectLight,
        AntiAliasingMode,
        Upscaling,
        CharacterDetail,
        Brightness,
        CrosshairStyle,
        ShowFps,
        InterfaceLanguage,
        UiScale,
        Bindings,
        ResetDefaults,
        Back,
        RowCount
    };

    int mouseSensitivity = 100; // 10 .. 300 (%)
    bool invertY = false;
    int fov = 100;              // 80 .. 120 (horizontal degrees on 16:9)
    bool cameraMotion = true;   // the eye sways with the stride and is shaken by landings, wounds and explosions
    int soundVolume = 100;      // 0 .. 100 (%)
    int musicVolume = 100;      // 0 .. 100 (%)
    bool fullscreen = true;
    bool vsync = true;
    bool computeBvh = false;    // prefer the software BVH compute tracer even where hardware RT works
    bool pathTraced = false;
    // Live RT follows the light from surface to surface instead of estimating it. Unset: on with hardware ray tracing.
    std::optional<bool> indirectLight;
    AntiAliasing antiAliasing = AntiAliasing::Taa;
    int renderScale = 100;      // 50, 58, 67 or 100 (%) of the output pixels on each axis
    // High model detail: subdivided, de-quantized character meshes and a second subdivision pass for weapons and
    // pickups; about twice the triangles of the whole scene and 1 GB more video memory.
    // Unset: on where the GPU has ample video memory. Takes effect when the levels are next built.
    std::optional<bool> smoothCharacters;
    int brightness = 100;       // 50 .. 150 (%)
    Crosshair crosshair = Crosshair::Cross;
    bool showFps = true;
    Language language{};
    int uiScale = 100;

    static constexpr int kRowCount = RowCount;
    static constexpr int kResetRow = ResetDefaults;
    static constexpr int kBackRow = Back;

    void clamp();

    [[nodiscard]] float mouseScale() const { return static_cast<float>(mouseSensitivity) * .01f; }
    [[nodiscard]] float sfxGain() const { return static_cast<float>(soundVolume) * .01f; }
    [[nodiscard]] float musicGain() const { return static_cast<float>(musicVolume) * .01f; }
    // The tracer that will actually run: hardware only where it is both chosen and working.
    [[nodiscard]] bool usesComputeBvh(const RenderCaps &caps) const { return computeBvh || !caps.hardwareRt; }
    [[nodiscard]] bool usesSmoothCharacters(const RenderCaps &caps) const {
        return smoothCharacters.value_or(caps.ampleVideoMemory);
    }
    [[nodiscard]] bool usesIndirectLight(const RenderCaps &caps) const {
        return caps.indirectLight && indirectLight.value_or(!usesComputeBvh(caps));
    }
    [[nodiscard]] bool canAdjustAA() const { return !pathTraced && renderScale == 100; }
    // Temporal upscaling (<100% scale) in Live RT always engages the temporal resolver.
    [[nodiscard]] AntiAliasing effectiveAa() const {
        if (pathTraced)
            return AntiAliasing::Off;
        return renderScale < 100 ? AntiAliasing::Taa : antiAliasing;
    }

    // Preserves the exact default frustum at 100 degrees while scaling smoothly across 80 .. 120.
    [[nodiscard]] float tanHalfVerticalFov() const {
        if (fov == 100)
            return kTanHalfFov;
        constexpr float degToHalfRad = std::numbers::pi_v<float> / 360.f;
        return kTanHalfFov * std::tan(static_cast<float>(fov) * degToHalfRad) / std::tan(100.f * degToHalfRad);
    }

    // Adjusts row `row` by `delta` (-1 left, +1 right); `toggle` handles Enter on boolean/enum rows.
    // Rows whose only working value is the current one do not change. Returns true if any value changed.
    bool change(int row, int delta, bool toggle = false, const RenderCaps &caps = {});

    // Formatted menu rows for the HUD shader, with `< VALUE >` framing on the active row when it can change.
    [[nodiscard]] std::vector<std::string> menu_lines(int chosen, const RenderCaps &caps = {}) const;

    [[nodiscard]] static std::filesystem::path filePath(const std::filesystem::path &directory);
    bool load(const std::filesystem::path &directory);
    bool save(const std::filesystem::path &directory) const;

    bool operator==(const Settings &) const = default;
};
