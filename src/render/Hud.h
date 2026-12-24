#pragma once
#include "ui/Localization.h"
// What the overlay shows in one frame, and how it is packed for the display shader.

#include "shaders/shared.h"
#include "core/Camera.h"
#include "levels/Level.h"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

struct Scene;
struct Thumbnail;

// Bits of FrameState::flags; the shaders read them as FrameConstants::state.x. kComputeBvh is read by the host only:
// it selects the software BVH compute tracer even where hardware ray tracing is available.
inline constexpr std::uint32_t kPathTraced = 1u << 0, kHelpShown = 1u << 1, kHudHidden = 1u << 2,
                               kMapOverview = 1u << 3, kComputeBvh = 1u << 4, kPhotoBodyShown = 1u << 5,
                               kPhotoHideSelf = 1u << 6, kPhotoHud = 1u << 7, kBlackout = 1u << 8,
                               kFlashlight = 1u << 9, kLockdown = 1u << 10, kInfected = 1u << 11, kTurning = 1u << 12,
                               kRayLight = 1u << 13;

enum class Screen { Game, Menu, About, Ending, Settings };

// Everything about the game that one frame depends on.
struct FrameState {
    float time{}; // animation clock, seconds; stands still while a path-traced image converges
    float seconds{}; // since the frame before
    float rotorAngle{}; // turbine
    Vec3 playerEye{}; // target for scenery, independent of the free camera
    int room{}; // sector of the camera
    std::array<float, doorCount> lift{};
    DoorSet openDoors{}; // Station::openDoors
    SectorSet visited{}; // Station::visited
    DoorSet lockedDoors{}; // Station::lockedDoors
    unsigned revision{}; // Scene::revision
    int framesPerSecond{}; // shown beside the mode; 0 to leave it out
    float hurt{}; // 1 right after a hit, fading to 0
    float hurtX{}, hurtY{}; // screen-space direction toward damage origin; (0,0) when nondirectional
    float hit{}, kill{}; // 1 right after the player has wounded or killed somebody, fading to 0
    float bonus{}; // the same after he has picked something up
    float faint{}; // 0 .. 1: the picture darkens at the rim when the player is close to death
    float dofAperture{}; // thin-lens aperture radius in metres; 0 disables depth of field
    float dofFocus = 5.f; // focal plane distance in metres
    std::uint32_t photoSamples{}; // accumulated samples per pixel shown in Photo Mode
    std::string photoLens; // FOV, aperture and focus readout in Photo Mode
    int health{}, armour{}, ammunition{};
    // Each weapon: 0 not owned, 1 out of rounds, 2 ready, 3 in hand; and the rounds left for it.
    std::array<int, gpu::kWeapons> arsenal{}, rounds{};
    bool portalReady{};
    bool dead{}; // the picture goes dark because the player has died
    std::string ammoName, weaponName;
    std::string matchStatus, menuHeading;
    Vec3 objective{};
    bool markObjective{};
    std::string message; // a notice below the top of the picture
    // The end of the level: how dark the picture has gone (0 .. 1) and what is written across it.
    float fade{};
    std::string banner, summary, prompt;
    std::string useKey = "E";
    std::array<std::string, gpu::kHelpRows> manual;
    // The menu, or the page about the game: its lines, and the one that is chosen.
    Screen screen = Screen::Game;
    std::vector<std::string> lines;
    int chosen{};
    const Thumbnail *preview{};
    Language language{};
    float uiScale = 1.f;
    gpu::vec4 splash{}; // x, z and strength of a new ripple in the intake channel
    std::uint32_t flags{};
    std::uint32_t brightness = 100;  // exposure percentage (50 .. 150)
    std::uint32_t crosshair = 0;     // 0 cross, 1 dot, 2 off
    std::uint32_t aaMode = 2;       // 0 off, 1 fxaa, 2 taa / temporal upscaling
    std::uint32_t renderScale = 100; // 50, 58, 67 or 100 (%)
    std::uint32_t waveSteps{}; // water simulation steps to run before this frame
};

[[nodiscard]] gpu::HudPacket hudPacket(const CameraView &view, const FrameState &state, const Scene &scene);
