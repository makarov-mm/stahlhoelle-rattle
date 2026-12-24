#include "app/PhotoMode.h"
#include "game/Station.h"
#include "world/Scene.h"
#include "platform/windows/Window.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <format>
#include <numbers>
#include <string_view>

namespace {
    constexpr int kZoomStep = 5;
    constexpr float kNearFocus = .45f, kFarFocus = 60.f;
    constexpr float kFocusRatio = 1.10f;
    constexpr float kCameraRadius = .20f;
    constexpr float kTravelStep = kCameraRadius / 2;
    constexpr int kLastShotNumber = 9999;

    struct LensStop {
        std::string_view label;
        float radius; // thin-lens aperture radius in metres
    };

    constexpr std::array<LensStop, 6> kPhotoApertures{{
        {"OFF", 0.f},
        {"F/8", .006f},
        {"F/4", .014f},
        {"F/2.8", .024f},
        {"F/1.8", .040f},
        {"F/1.2", .065f},
    }};

    bool can_occupy_photo_eye(const Scene &scene, const Station &station, Vec3 cand) {
        const int room = sectorAt(cand);

        if (room < 0 || room >= std::ssize(sectors))
            return false;

        const bool allowed = station.match 
            ? scene.arenaRooms[static_cast<std::size_t>(room)]
            : station.visited[static_cast<std::size_t>(room)];

        if (!allowed)
            return false;

        const Sector &sec = sectors[static_cast<std::size_t>(room)];

        if (!sec.contains(cand.x, cand.z, -.14f) || cand.y > sec.roof - .18f || cand.y < sec.base - 3.5f)
            return false;

        for (const std::size_t id : scene.solids[static_cast<std::size_t>(room)]) {
            const auto &[lo, hi] = scene.collision[id];

            if (cand.x + kCameraRadius > lo.x && cand.x - kCameraRadius < hi.x && cand.y + kCameraRadius > lo.y &&
                cand.y - kCameraRadius < hi.y && cand.z + kCameraRadius > lo.z && cand.z - kCameraRadius < hi.z)
                return false;
        }

        return true;
    }
}

CameraView PhotoMode::view(float aspect) const {
    const float clampedFov = static_cast<float>(std::clamp(fov, kMinFov, kMaxFov));
    const float halfHoriz = clampedFov * (std::numbers::pi_v<float> / 360.f);
    const float tanHalfVert = std::tan(halfHoriz) / (16.f / 9.f);
    const Vec3 f{std::sin(yaw) * std::cos(pitch), std::sin(pitch), -std::cos(yaw) * std::cos(pitch)};
    const Vec3 r = normalize(cross(f, {0, 1, 0}));
    return {.eye = eye, .forward = f, .right = r * (tanHalfVert * aspect), .up = cross(r, f) * tanHalfVert};
}

float PhotoMode::aperture() const { return kPhotoApertures[apertureIndex].radius; }

std::string PhotoMode::lensLabel() const {
    return std::format("FOV {}   DOF {}   FOCUS {:.1f} M", fov, kPhotoApertures[apertureIndex].label, focus);
}

bool PhotoMode::changeAperture(int steps) {
    const int next = std::clamp(apertureIndex + steps, 0, static_cast<int>(kPhotoApertures.size()) - 1);

    if (next == apertureIndex)
        return false;

    apertureIndex = next;
    return true;
}

bool PhotoMode::changeFocus(int steps) {
    const float next = std::clamp(focus * std::pow(kFocusRatio, static_cast<float>(steps)), kNearFocus, kFarFocus);

    if (std::abs(next - focus) <= 1e-4f)
        return false;

    focus = next;
    return true;
}

bool PhotoMode::zoom(int steps) {
    const int next = std::clamp(fov + steps * kZoomStep, kMinFov, kMaxFov);

    if (next == fov)
        return false;

    fov = next;
    return true;
}

void PhotoMode::move(const Scene &scene, const Station &station, Vec3 delta) {
    const float dist = length(delta);

    if (dist < 1e-6f)
        return;

    const int steps = std::max(1, static_cast<int>(std::ceil(dist / kTravelStep)));
    const Vec3 step = delta * (1.f / static_cast<float>(steps));

    for (int s = 0; s < steps; ++s) {
        if (step.x != 0.f && can_occupy_photo_eye(scene, station, {eye.x + step.x, eye.y, eye.z}))
            eye.x += step.x;
        if (step.y != 0.f && can_occupy_photo_eye(scene, station, {eye.x, eye.y + step.y, eye.z}))
            eye.y += step.y;
        if (step.z != 0.f && can_occupy_photo_eye(scene, station, {eye.x, eye.y, eye.z + step.z}))
            eye.z += step.z;
    }
}

bool PhotoMode::outsidePlayer(Vec3 horizontalOrigin, float floorHeight) const {
    constexpr float kBodyCentre = 1.05f, kHorizontalClearance = .55f, kVerticalClearance = .95f;
    return std::hypot(eye.x - horizontalOrigin.x, eye.z - horizontalOrigin.z) >= kHorizontalClearance ||
           std::abs(eye.y - (floorHeight + kBodyCentre)) >= kVerticalClearance;
}

void PhotoMode::autofocus(const Scene &scene, const Station &station, Vec3 playerFeet, Vec3 dir) {
    float best = scene.castRay(eye, dir, kFarFocus);
    Vec3 dummyNormal{};

    for (std::size_t i = 0; i < scene.props.size(); ++i)
        (void)scene.strikeProp(i, eye, dir, best, dummyNormal);

    if (!station.dead && outsidePlayer(playerFeet, playerFeet.y)) {
        const Box body{playerFeet - Vec3{.28f, 0, .28f}, playerFeet + Vec3{.28f, 1.72f, .28f}};
        best = body.enteredBy(eye, dir, best);
    }

    if (station.match) {
        for (int id = 1; id < station.match->size(); ++id) {
            if (!station.match->alive(id))
                continue;
            const Vec3 feet = station.match->position(id);
            const Box bot{feet - Vec3{.32f, 0, .32f}, feet + Vec3{.32f, 1.72f, .32f}};
            best = bot.enteredBy(eye, dir, best);
        }
    }

    focus = std::clamp(best, kNearFocus, kFarFocus);
}

std::filesystem::path nextPhotoScreenshotPath(const std::filesystem::path &saveDir, int &outNumber) {
    namespace fs = std::filesystem;
    std::error_code ec;
    fs::path dir = resourceDirectory() / "screenshots";
    fs::create_directories(dir, ec);

    if (ec && !saveDir.empty()) {
        ec.clear();
        dir = saveDir / "screenshots";
        fs::create_directories(dir, ec);
    }

    for (int n = 1; n <= kLastShotNumber; ++n) {
        const fs::path candidate = dir / std::format("shot-{:04}.bmp", n);
        if (!fs::exists(candidate, ec)) {
            outNumber = n;
            return candidate;
        }
    }

    outNumber = kLastShotNumber;
    return dir / std::format("shot-{:04}.bmp", outNumber);
}
