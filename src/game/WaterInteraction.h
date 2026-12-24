#pragma once
#include "core/Camera.h"

#include <optional>

struct Scene;
struct PoolSurface;

[[nodiscard]] std::optional<Vec3> aimAtPool(const Scene &scene, const CameraView &view);
bool disturbFromView(Scene &scene, const PoolSurface &pool, const CameraView &view);
