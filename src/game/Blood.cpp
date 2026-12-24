#include "game/Effects.h"

#include <algorithm>
#include <cmath>

namespace {
    constexpr std::size_t noBox = ~std::size_t{};
}

void Effects::bleed(Vec3 wound, Vec3 direction, WoundFluid fluid) {
    for (int i = 0; i < 6; ++i)
        drops_[dropHead_++ % kDrops] = {
            .at = wound, 
            .velocity = (direction * .72f + scatter(.25f)) * (2.5f + random() * 3.4f),
            .life = 1.25f,
            .fluid = fluid
        };
}

unsigned Effects::mark(Scene &scene, Vec3 at, Vec3 normal, float size, bool print, int prop, std::size_t collider,
                       WoundFluid fluid) {
    const unsigned i = scene.decal_slot(scene.slots.stains, kStains, stainHead_, at);
    Stain &s = stains_[i];

    s = {
        .point = at + normal * .006f,
        .normal = normal,
        .prop = prop, 
        .size = size,
        .print = print,
        .collider = collider,
        .fluid = fluid
    };

    if (prop >= 0) {
        const auto &p = scene.placements[scene.slots.props + prop];
        s.point = p.toLocal(s.point - p.origin);
        s.normal = p.toLocal(normal);
    } else if (collider != noBox)
        s.surfaceOrigin = scene.collision[collider].lo;

    showStain(scene, i);
    return i;
}

void Effects::showStain(Scene &scene, unsigned i) const {
    const Stain &s = stains_[i];
    Vec3 at = s.point, n = s.normal;

    Placement decal{.shown = true, .frame = static_cast<unsigned>(s.fluid)};

    if (s.prop >= 0) {
        const auto &p = scene.placements[scene.slots.props + s.prop];
        decal.shown = p.shown;
        at = p.origin + p.toWorld(at);
        n = normalize(p.toWorld(n));
    } else if (s.collider != noBox)
        at = at + (scene.collision[s.collider].lo - s.surfaceOrigin);

    decal.room = sectorAt(at);
    decal.aim(at, n);

    if (s.print && length(s.heading) > .1f) {
        decal.y = normalize(s.heading - n * dot(n, s.heading));
        decal.z = normalize(cross(n, decal.y));
    }

    decal.y = decal.y * s.size;
    decal.z = decal.z * (s.size * (s.print ? .46f : 1.f));
    scene.place(scene.slots.stains + i, decal);
}

void Effects::bloodStep(Scene &scene, float dt) {
    for (unsigned i = 0; i < kStains; ++i)
        if (stains_[i].size > 0 && (stains_[i].prop >= 0 || stains_[i].collider != noBox))
            showStain(scene, i);

    for (unsigned i = 0; i < kDrops; ++i) {
        auto &[at, velocity, life, fluid] = drops_[i];
        Placement shape{};

        if (life > 0 && dt > 0) {
            life -= dt;
            velocity.y -= 9.8f * dt;
            const Vec3 way = normalize(velocity);
            const float reach = length(velocity) * dt;
            auto hit = scene.strike(at, way, reach);
            int prop = -1;

            for (std::size_t j = 0; j < scene.props.size(); ++j) {
                if (const Placement &p = scene.placements[scene.slots.props + j]; std::abs(p.origin.x - at.x) > 2.5f || std::abs(p.origin.z - at.z) > 2.5f)
                    continue;

                if (scene.strikeProp(j, at, way, hit.distance, hit.normal))
                    prop = static_cast<int>(j);
            }

            at = at + way * hit.distance;

            if (hit.distance < reach) {
                mark(scene, at, hit.normal, .55f + random() * .85f, false, prop, hit.box, fluid);
                life = 0;
            } else {
                shape.shown = true;
                shape.frame = static_cast<unsigned>(fluid);
                shape.room = sectorAt(at);
                shape.aim(at, way);
                if (fluid == WoundFluid::Acid) {
                    // Fast spray stretches into narrow streaks and rounds off as it slows.
                    const float speed = length(velocity);
                    const float width = .82f - .04f * std::min(speed, 9.f);
                    shape.x = shape.x * (.82f + .27f * speed);
                    shape.y = shape.y * width;
                    shape.z = shape.z * width;
                } else
                    shape.x = shape.x * 1.65f;
            }
        }

        scene.place(scene.slots.drops + i, shape);
    }
}

void Effects::track(Scene &scene, Vec3 feet, Vec3 velocity, float dt) {
    for (const Stain &s : stains_)
        if (s.size > 0 && !s.print && s.prop < 0 && s.normal.y > .8f && length(feet - s.point) < .37f) {
            tread_ = 1.f;
            treadFluid_ = s.fluid;
            break;
        }

    const float speed = std::hypot(velocity.x, velocity.z);

    if (tread_ <= .12f || speed < .5f)
        return;

    stride_ += speed * dt;

    if (stride_ < .78f)
        return;

    stride_ = 0;
    const float side = steps_++ % 2 ? .11f : -.11f;
    const Vec3 origin = feet + Vec3{-velocity.z / speed * side, .12f, velocity.x / speed * side};
    const auto [distance, normal, box] = scene.strike(origin, {0, -1, 0}, .22f);

    if (distance >= .22f || normal.y < .8f)
        return;

    const unsigned index = mark(scene, origin - Vec3{0, distance, 0}, normal, tread_, true, -1, box, treadFluid_);

    stains_[index].heading = {
        .x = velocity.x / speed, 
        .y = 0, 
        .z = velocity.z / speed
    };

    showStain(scene, index);
    tread_ *= .81f;
}
