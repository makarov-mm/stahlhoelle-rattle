#include "world/Scene.h"
#include <span>

#include <algorithm>
#include <cmath>
#include <ranges>

StepSurface Scene::foot_surface(Vec3 feet) const {
    const int room = sectorAt(feet);
    const bool wet =
        (std::abs(feet.x) < gpu::kPoolHalfX && std::abs(feet.z) < gpu::kPoolHalfZ && feet.y < gpu::kWaterY) ||
        std::ranges::any_of(pools, [&](const PoolSurface &p) {
            return p.room == room && std::abs(feet.x - p.center.x) < p.w && std::abs(feet.z - p.center.z) < p.d &&
                   feet.y < p.center.y;
        });

    if (wet)
        return StepSurface::Water;

    float closest = .19f;
    auto surface = StepSurface::Air;

    for (unsigned long long i : solids[room]) {
        const auto &[lo, hi] = collision[i];
        const float gap = std::abs(feet.y - hi.y);

        if (gap >= closest || feet.x < lo.x - .06f || feet.x > hi.x + .06f || feet.z < lo.z - .06f || feet.z > hi.z + .06f)
            continue;

        closest = gap;
        surface = std::ranges::binary_search(metalDecks, i) ? StepSurface::Metal : StepSurface::Concrete;
    }

    return surface;
}

void Scene::disturb(const Vec3 point, float strength) {
    ripples[rippleHead++ % ripples.size()] = {
        .x = point.x, 
        .y = point.z, 
        .z = rippleClock, 
        .w = strength
    };
}

void Scene::place(unsigned slot, const Placement &placement) {
    if (placements[slot] == placement)
        return;

    placements[slot] = placement;
    ++revision;
}

void Placement::stand(Vec3 at, float yaw) {
    const float c = std::cos(yaw), s = std::sin(yaw);
    origin = at;
    x = {c, 0, s};
    y = {0, 1, 0};
    z = {-s, 0, c};
}

void Placement::aim(Vec3 at, Vec3 direction) {
    origin = at;
    x = normalize(direction);
    z = normalize(cross(x, std::abs(x.y) > .95f ? Vec3{1, 0, 0} : Vec3{0, 1, 0}));
    y = cross(z, x);
}

float Box::enteredBy(Vec3 origin, Vec3 direction, float limit) const {
    float enter = 0, leave = limit;

    const auto slab = [&](float o, float d, float a, float b) {
        if (std::abs(d) < 1e-6f)
            return o >= a && o <= b;

        const float t1 = (a - o) / d, t2 = (b - o) / d;
        enter = std::max(enter, std::min(t1, t2));
        leave = std::min(leave, std::max(t1, t2));
        return enter < leave;
    };

    return slab(origin.x, direction.x, lo.x, hi.x) && slab(origin.y, direction.y, lo.y, hi.y) && slab(origin.z, direction.z, lo.z, hi.z)
        ? enter
        : limit;
}

namespace {
// Short particle flights, footsteps and nearby sight lines stay inside one convex sector.
template <class Visit> void rayObstacles(const Scene &scene, Vec3 origin, Vec3 direction, float reach, Visit visit) {
    const int room = sectorAt(origin);
    const Vec3 end = origin + direction * reach;
    const Sector &s = sectors[room];
    if (s.contains(origin.x, origin.z) && s.contains(end.x, end.z) && origin.y >= s.base - 2.f &&
        origin.y <= s.roof + 1.f && end.y >= s.base - 2.f && end.y <= s.roof + 1.f) {
        for (const auto i : scene.solids[room])
            if (i < scene.firstMovingBox)
                visit(i);
    } else {
        for (std::size_t i = 0; i < scene.firstMovingBox; ++i)
            visit(i);
    }
}
} // namespace
float Scene::castRay(Vec3 origin, Vec3 direction, float limit) const {
    rayObstacles(*this, origin, direction, limit,
                 [&](std::size_t i) { limit = collision[i].enteredBy(origin, direction, limit); });
    return limit;
}

Scene::Hit Scene::strike(Vec3 origin, Vec3 direction, float limit) const {
    Hit hit {
        .distance = limit,
        .normal = {},
        .box = 0
    };

    const Box *struck = nullptr;

    rayObstacles(*this, origin, direction, limit, [&](const std::size_t i) {
        if (const float distance = collision[i].enteredBy(origin, direction, hit.distance); distance < hit.distance) {
            hit.distance = distance;
            hit.box = i;
            struck = &collision[i];
        }
    });

    if (!struck)
        return hit;

    // The face that was hit is the one the point of impact lies on.
    const auto [x, y, z] = origin + direction * hit.distance;

    const std::array gaps {
        x - struck->lo.x, 
        struck->hi.x - x, 
        y - struck->lo.y,
        struck->hi.y - y,
        z - struck->lo.z, 
        struck->hi.z - z
    };

    constexpr std::array<Vec3, 6> normals{
        {
            {.x = -1, .y = 0, .z = 0}, 
            {.x = 1, .y = 0, .z = 0},
            {.x = 0, .y = -1, .z = 0},
            {.x = 0, .y = 1, .z = 0},
            {.x = 0, .y = 0, .z = -1},
            {.x = 0, .y = 0, .z = 1}
        }};

    hit.normal = normals[static_cast<std::size_t>(
        std::ranges::min_element(gaps, {}, [](float g) { return std::abs(g); }) - gaps.begin())];
    return hit;
}

// In model coordinates crates have unit sides; drum meshes are round and unscaled.
bool Scene::strikeProp(std::size_t i, Vec3 at, Vec3 way, float &distance, Vec3 &normal) const {
    const auto &p = placements[slots.props + i];
    if (!p.shown)
        return false;
    const auto &prop = props[i];
    const Vec3 o = p.toLocal(at - p.origin), d = p.toLocal(way);
    const bool crate = prop.kind >= Prop::Kind::Crate;
    const float r = crate ? .5f : prop.half, h = crate ? 1.f : prop.height;
    const Box bounds{{-r, 0, -r}, {r, h, r}};
    const float t = bounds.enteredBy(o, d, distance);
    if (t >= distance)
        return false;
    if (crate) {
        const Vec3 v = o + d * t;
        const float side = std::max(std::abs(v.x), std::abs(v.z));
        const Vec3 n = std::abs(v.y - .5f) > side      ? Vec3{0, v.y > .5f ? 1.f : -1.f, 0}
                       : std::abs(v.x) > std::abs(v.z) ? Vec3{std::copysign(1.f, v.x), 0, 0}
                                                       : Vec3{0, 0, std::copysign(1.f, v.z)};
        distance = t;
        normal = normalize(p.toWorld(n));
        return true;
    }
    const float before = distance, a = d.x * d.x + d.z * d.z, b = o.x * d.x + o.z * d.z;
    const float disc = b * b - a * (o.x * o.x + o.z * o.z - r * r);
    if (a > 1.e-6f && disc >= 0) {
        const float side = (-b - std::sqrt(disc)) / a;
        const Vec3 v = o + d * side;
        if (side >= 0 && side < distance && v.y >= 0 && v.y <= h) {
            distance = side;
            normal = normalize(p.toWorld({v.x, 0, v.z}));
        }
    }
    if (std::abs(d.y) > 1.e-6f) {
        const float cap = ((d.y < 0 ? h : 0) - o.y) / d.y;
        const Vec3 v = o + d * cap;
        if (cap >= 0 && cap < distance && v.x * v.x + v.z * v.z <= r * r) {
            distance = cap;
            normal = {0, d.y < 0 ? 1.f : -1.f, 0};
        }
    }
    return distance < before;
}

// Keep a small sample per visited level. All other slots still rotate in FIFO order.
unsigned Scene::decal_slot(unsigned base, unsigned capacity, unsigned &cursor, Vec3 at) const {
    const unsigned start = cursor++ % capacity;
    const std::span pool = std::span(placements).subspan(base, capacity);
    const int level = sectors[sectorAt(at)].level;

    auto owner = [](const Placement &p) {
        return sectors[p.room].level;
    };

    if (!pool[start].shown || pool[start].room < 0 || owner(pool[start]) == level)
        return start;

    std::array<unsigned, kLevels> count{};

    for (const Placement &p : pool)
        if (p.shown && p.room >= 0)
            ++count[owner(p)];

    for (unsigned n = 0; n < capacity; ++n) {
        const unsigned i = (start + n) % capacity;

        if (const Placement &p = pool[i]; !p.shown || p.room < 0 || owner(p) == level || count[owner(p)] > capacity / (2 * kLevels)) {
            cursor += n;
            return i;
        }
    }

    return start;
}
