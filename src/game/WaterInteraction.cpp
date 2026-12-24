#include "game/WaterInteraction.h"
#include "world/Scene.h"

#include <algorithm>
#include <cmath>

namespace {
constexpr float kMinDownwardAim = .015f;
constexpr float kSurfaceClearance = .015f;
constexpr float kRippleStrength = .38f;

// True if the ray from `eye` along `dir` enters the box before travelling `limit`.
bool hitBefore(Vec3 eye, Vec3 dir, const Box &b, float limit) {
    float lo = 0, hi = limit;
    const auto slab = [&](float x, float d, float a, float z) {
        if (std::abs(d) < .00001f)
            return x >= a && x <= z;
        const float t1 = (a - x) / d, t2 = (z - x) / d;
        lo = std::max(lo, std::min(t1, t2));
        hi = std::min(hi, std::max(t1, t2));
        return lo < hi;
    };
    return slab(eye.x, dir.x, b.lo.x, b.hi.x) && slab(eye.y, dir.y, b.lo.y, b.hi.y) &&
           slab(eye.z, dir.z, b.lo.z, b.hi.z);
}

} // namespace

// Point of the intake pool that the camera looks at, unless something stands in the way.
std::optional<Vec3> aimAtPool(const Scene &scene, const CameraView &v) {
    if (v.forward.y >= -kMinDownwardAim)
        return {};
    const float t = (gpu::kWaterY - v.eye.y) / v.forward.y;
    const Vec3 p = v.eye + v.forward * t;
    if (t <= 0 || std::abs(p.x) >= gpu::kPoolHalfX || std::abs(p.z) >= gpu::kPoolHalfZ)
        return {};
    for (const Box &box : scene.collision)
        if (hitBefore(v.eye, v.forward, box, t))
            return {};
    return p;
}

// Starts a ripple where the camera looks at a decorative pool; false if it looks elsewhere.
bool disturbFromView(Scene &scene, const PoolSurface &pool, const CameraView &view) {
    if (view.forward.y >= -kMinDownwardAim)
        return false;
    const float t = (pool.center.y - view.eye.y) / view.forward.y;
    const Vec3 hit = view.eye + view.forward * t;
    if (t <= 0 || std::abs(hit.x - pool.center.x) >= pool.w || std::abs(hit.z - pool.center.z) >= pool.d)
        return false;
    for (const std::size_t n : scene.solids[static_cast<std::size_t>(pool.room)])
        if (hitBefore(view.eye, view.forward, scene.collision[n], t - kSurfaceClearance))
            return false;
    scene.disturb(hit, kRippleStrength);
    return true;
}
