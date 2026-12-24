#include "game/Effects.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace {
    constexpr float kGravity = 9.8f; // m/s^2
    constexpr float kPuffDrag = 2.6f, kLift = 1.3f; // 1/s; hot gas rises, m/s
    constexpr float kBounce = .42f; // of the speed that wreckage keeps when it lands
    constexpr float kTracerSpeed = 130.f, kStreak = .025f; // m/s; a spark is as long as its way in this time, seconds
    constexpr unsigned kShell = 6, kSplinter = 7; // pictures of the wreckage
}

float Effects::random() {
    seed_ ^= seed_ << 13;
    seed_ ^= seed_ >> 17;
    seed_ ^= seed_ << 5;
    return static_cast<float>(seed_ >> 8) / 16777216.f;
}

Vec3 Effects::scatter(const float up) {
    const float y = random() * 2 - 1, a = random() * 2 * std::numbers::pi_v<float>, r = std::sqrt(1 - y * y);

    return normalize(Vec3 {
        .x = r * std::cos(a), 
        .y = y + up, 
        .z = r * std::sin(a)
    });
}

void Effects::puff(const Puff &puff) {
    puffs_[puffHead_++ % puffs_.size()] = puff;
}

void Effects::smoke(Vec3 at, float size) {
    puff({
        .at = at, 
        .velocity = scatter(.5f) * .3f,
        .age = 0, 
        .life = .7f,
        .size = size, 
        .growth = size, 
        .from = .62f
    });
}

void Effects::sparks(Vec3 at, Vec3 normal, unsigned count) {
    for (unsigned i = 0; i < count; ++i)
        sparks_[sparkHead_++ % sparks_.size()] = {
            .at = at,
            .velocity = normalize(normal + scatter(0) * .8f) * (3 + 6 * random()),
            .life = .25f + .3f * random()
        };
}

void Effects::ember(Vec3 at) {
    sparks_[sparkHead_++ % sparks_.size()] = {
        .at = at + Vec3{0, .17f, 0} + scatter(0) * .14f,
        .velocity = Vec3{0, 4.f + 1.4f * random(), 0} + scatter(0) * .82f,
        .life = .32f + .24f * random()
    };
}

void Effects::ricochet(Vec3 at, Vec3 direction) {
    // The bright streak follows the outgoing game ray. Shorter fragments fan out behind it.
    sparks(at, direction, 5);
    sparks_[sparkHead_++ % sparks_.size()] = {at, direction * 24.f, .14f};
}

void Effects::tracer(Vec3 muzzle, Vec3 target) {
    // The streak starts and ends with its whole length between the two.
    constexpr float half = .5f * kTracerSpeed * kStreak;
    const float way = length(target - muzzle) - 2 * half;
    if (way < 1)
        return;
    const Vec3 direction = normalize(target - muzzle);
    sparks_[sparkHead_++ % sparks_.size()] = {muzzle + direction * half, direction * kTracerSpeed, way / kTracerSpeed};
}

void Effects::splinter(Vec3 at, Vec3 normal, unsigned count) {
    for (unsigned i = 0; i < count; ++i)
        chunks_[chunkHead_++ % chunks_.size()] = {
            .at = at,
            .velocity = normalize(normal + scatter(.4f) * .7f) * (1.5f + 3 * random()),
            .life = .7f + .5f * random(),
            .turn = 6 * random(),
            .spin = 14 * random(),
            .frame = kSplinter};
}

void Effects::eject(Vec3 at, Vec3 velocity) {
    chunks_[chunkHead_++ % chunks_.size()] = {
        .at = at,
        .velocity = velocity + scatter(0) * .35f,
        .life = 2.2f + .6f * random(),
        .turn = 6 * random(),
        .spin = 11 + 9 * random(),
        .frame = kShell};
}

void Effects::burst(Vec3 centre, float radius) {
    // The core reaches the damage boundary, then dissipates into the longer-lived plumes.
    puff({
        .at = centre, 
        .age = 0,
        .life = .38f, 
        .size = radius * .35f,
        .growth = radius * 1.65f
    });

    for (int i = 0; i < 6; ++i) {
        const Vec3 way = scatter(.35f);

        puff({
            .at = centre + way * (radius * .12f),
            .velocity = way * (radius * (.65f + .35f * random())),
            .age = 0,
            .life = .75f + .5f * random(),
            .size = radius * .28f,
            .growth = radius * (.52f + .24f * random()),
            .from = .04f * static_cast<float>(i)
        });
    }

    for (int i = 0; i < 3; ++i)
        puff({
            .at = centre + scatter(.6f) * (radius * .2f),
            .velocity = Vec3{0, .6f + random(), 0},
            .age = -.15f * static_cast<float>(i + 1),
            .life = 1.9f + .5f * random(),
            .size = radius * .35f,
            .growth = radius * .32f,
            .from = .58f
        });

    for (int i = 0; i < 16; ++i)
        sparks_[sparkHead_++ % sparks_.size()] = {
            .at = centre,
            .velocity = scatter(.4f) * (5 + 9 * random()),
            .life = .45f + .5f * random()
        };

    for (int i = 0; i < 7; ++i)
        chunks_[chunkHead_++ % chunks_.size()] = {
            .at = centre,
            .velocity = scatter(.7f) * (4 + 6 * random()),
            .life = 2.2f + random(),
            .turn = 6 * random(),
            .spin = 6 + 9 * random()
        };
}

void Effects::crackCapsule(Scene &scene, Vec3 hit, Vec3 normal, bool mature) {
    const Vec3 dir = normalize(normal);
    for (int i = 0; i < 6; ++i) {
        const bool gel = i >= 4;
        const Vec3 vel = normalize(dir * 1.1f + scatter(.35f) * .85f) * (2.6f + 3.8f * random());
        chunks_[chunkHead_++ % chunks_.size()] = {.at = hit + dir * .04f,
                                                  .velocity = vel,
                                                  .life = (gel ? 1.1f : 1.7f) + .7f * random(),
                                                  .turn = 6.28f * random(),
                                                  .spin = 9.f + 12.f * random(),
                                                  .frame = gel ? (mature ? 4u : 5u) : 3u};
    }
    sparks(hit, dir, 10);
    puff({.at = hit + dir * .08f,
          .velocity = dir * (1.5f + 1.2f * random()),
          .age = 0,
          .life = .55f + .3f * random(),
          .size = .22f,
          .growth = .52f,
          .from = .74f,
          .to = .98f});
    tick(scene, 0.f);
}

void Effects::breachCapsule(Scene &scene, Vec3 frontFace, Vec3 outward, bool mature) {
    const Vec3 dir = normalize(outward);
    const Vec3 side{-dir.z, 0, dir.x};
    // Flying refractive glass cylinder shards (frame 3) and glowing bio-gel globules (frame 4 = A-07, frame 5 = A-08)
    for (int i = 0; i < 15; ++i) {
        const bool gel = i >= 11;
        const float lat = (random() * 2.f - 1.f) * .88f;
        const float vert = -.35f + random() * 1.45f;
        const Vec3 spawnAt = frontFace + side * (lat * .72f) + Vec3{0, (random() * 2.f - 1.f) * 1.05f, 0};
        const Vec3 vel = normalize(dir * (1.15f + .6f * random()) + side * lat + Vec3{0, .28f + .65f * vert, 0}) *
                         (gel ? (3.4f + 4.2f * random()) : (4.8f + 6.4f * random()));
        chunks_[chunkHead_++ % chunks_.size()] = {.at = spawnAt,
                                                  .velocity = vel,
                                                  .life = (gel ? 1.8f : 2.6f) + 1.1f * random(),
                                                  .turn = 6.28f * random(),
                                                  .spin = 8.f + 14.f * random(),
                                                  .frame = gel ? (mature ? 4u : 5u) : 3u};
    }
    // Pressurized bio-fluid splash droplets that arc onto the intake walkway and leave wet splatters
    for (int i = 0; i < 16; ++i) {
        const float lat = (random() * 2.f - 1.f) * .95f;
        const Vec3 spawnAt = frontFace + side * (lat * .55f) + Vec3{0, (random() - .5f) * 1.3f, 0};
        const Vec3 vel =
            normalize(dir * (1.1f + .5f * random()) + side * lat + Vec3{0, .15f + .55f * random(), 0}) *
            (3.6f + 5.4f * random());
        drops_[dropHead_++ % drops_.size()] = {
            .at = spawnAt, .velocity = vel, .life = 1.1f + .6f * random(), .fluid = WoundFluid::Acid};
    }
    // Ruptured collar electrical sparks
    for (int i = 0; i < 22; ++i) {
        const float collarY = (i % 2 ? 1.15f : -1.05f) + (random() - .5f) * .25f;
        const float lat = (random() * 2.f - 1.f) * .75f;
        sparks_[sparkHead_++ % sparks_.size()] = {
            .at = frontFace + side * lat + Vec3{0, collarY, 0},
            .velocity = normalize(dir + scatter(.15f) * .85f) * (4.5f + 7.5f * random()),
            .life = .35f + .45f * random()};
    }
    // Billowing pressurized bio-vapor mist plumes gushing out of the shattered drum
    for (int i = 0; i < 7; ++i) {
        const Vec3 way = normalize(dir * 1.25f + scatter(.12f) * .65f);
        puff({.at = frontFace + way * .18f + Vec3{0, (float(i) - 3.f) * .28f, 0},
              .velocity = way * (2.4f + 2.2f * random()),
              .age = 0,
              .life = 1.05f + .65f * random(),
              .size = .42f + .16f * random(),
              .growth = .95f + .45f * random(),
              .from = .70f,
              .to = .98f});
    }
    tick(scene, 0.f);
}

void Effects::tick(Scene &scene, float dt) {
    bloodStep(scene, dt);
    for (std::size_t i = 0; i < puffs_.size(); ++i) {
        Puff &p = puffs_[i];
        Placement placement{};
        if (p.age < p.life) {
            p.age += dt;
            if (p.age > 0) {
                p.velocity = p.velocity * std::exp(-kPuffDrag * dt) + Vec3{0, kLift * dt, 0};
                p.at = p.at + p.velocity * dt;
                const float t = std::min(1.f, p.age / p.life);
                // It swells fast at first and ever more slowly.
                const float size = p.size + p.growth * (1 - (1 - t) * (1 - t));
                const float stage = p.from + (p.to - p.from) * t;
                placement = {.shown = t < 1,
                             .frame = std::min(kPuffAges - 1, static_cast<unsigned>(stage * float(kPuffAges))),
                             .origin = p.at,
                             .x = {size, 0, 0},
                             .y = {0, size, 0},
                             .z = {0, 0, size}};
            }
        }
        scene.place(scene.slots.puffs + static_cast<unsigned>(i), placement);
    }
    // Moves a point by its velocity under gravity; true if it struck something on the way.
    const auto fly = [&](Vec3 &at, Vec3 &velocity, float bounce) {
        velocity.y -= kGravity * dt;
        const float step = length(velocity) * dt;
        if (step < 1e-5f)
            return false;
        const Vec3 direction = velocity * (dt / step);
        const Scene::Hit hit = scene.strike(at, direction, step);
        if (hit.distance >= step) {
            at = at + velocity * dt;
            return false;
        }
        at = at + direction * std::max(0.f, hit.distance - .01f);
        velocity = (velocity - hit.normal * (2 * dot(velocity, hit.normal))) * bounce;
        return true;
    };
    for (std::size_t i = 0; i < sparks_.size(); ++i) {
        Spark &s = sparks_[i];
        Placement placement{.shown = s.life > 0};
        if (placement.shown) {
            s.life -= dt;
            fly(s.at, s.velocity, .5f);
            placement.aim(s.at, s.velocity);
            const float heat = std::clamp(s.life * 10.f, .15f, 1.f);
            placement.x = placement.x * (heat * std::max(.05f, length(s.velocity) * kStreak));
            placement.y = placement.y * heat;
            placement.z = placement.z * heat;
        }
        scene.place(scene.slots.sparks + static_cast<unsigned>(i), placement);
    }
    for (std::size_t i = 0; i < chunks_.size(); ++i) {
        Chunk &c = chunks_[i];
        Placement placement{.shown = c.life > 0, .frame = c.frame};
        if (placement.shown) {
            c.life -= dt;
            if (fly(c.at, c.velocity, kBounce))
                c.spin *= .5f;
            c.turn += c.spin * dt;
            // A shell tumbles through the air and comes to lie on its side.
            const float tumble = std::min(1.f, .6f * length(c.velocity)) * std::sin(2.3f * c.turn);
            if (c.frame == kShell)
                placement.aim(c.at, {std::cos(c.turn), tumble, std::sin(c.turn)});
            else
                placement.stand(c.at, c.turn);
        }
        scene.place(scene.slots.debris + static_cast<unsigned>(i), placement);
    }
}
