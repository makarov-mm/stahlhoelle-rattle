#pragma once
#include "core/Camera.h"

#include <filesystem>
#include <string>

class Station;
struct Scene;

struct PhotoMode {
    static constexpr int kMinFov = 30, kMaxFov = 120;
    Vec3 eye{};
    float yaw{}, pitch{};
    float focus = 5.f;
    int fov = 90;
    bool pathTraced = true;
    bool hudHidden = false;
    std::string notice;
    float noticeLife{};

    [[nodiscard]] CameraView view(float aspect) const;
    [[nodiscard]] float aperture() const;
    [[nodiscard]] std::string lensLabel() const;
    bool changeAperture(int steps);
    bool changeFocus(int steps);
    bool zoom(int steps);
    void autofocus(const Scene &scene, const Station &station, Vec3 playerFeet, Vec3 direction);
    void move(const Scene &scene, const Station &station, Vec3 delta);
    [[nodiscard]] bool outsidePlayer(Vec3 horizontalOrigin, float floorHeight) const;

  private:
    int apertureIndex = 2; // F/4
};

[[nodiscard]] std::filesystem::path nextPhotoScreenshotPath(const std::filesystem::path &saveDir, int &outNumber);
