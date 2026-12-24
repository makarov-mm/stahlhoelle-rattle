#include "game/Props.h"

#include "game/Items.h"
#include "world/Scene.h"

#include <algorithm>
#include <cmath>

namespace {

    using physics::Body;
    using physics::Vec2;

    constexpr float kGravity = 9.8f; // m/s^2
    constexpr double kDrag = 5.5; // deceleration of a body sliding on the deck, m/s^2
    constexpr double kSpinDrag = 3.5; // 1/s
    constexpr float kFuse = .14f; // seconds from one barrel to the next
    constexpr float kShotPush = 2.2f; // kg m/s for each point of damage
    constexpr float kBlastPush = 9.f;
    constexpr float kReach = 1.6f; // metres from a walker at which a sleeping prop wakes up
    constexpr std::uint32_t kWallIds = 1u << 20, kWalkerIds = 1u << 24;

    Body wall(const Box &box, const std::uint32_t id) {
        Body body;
        body.p = {
            .x = (box.lo.x + box.hi.x) * .5, 
            .z = (box.lo.z + box.hi.z) * .5
        };
        body.halfW = (box.hi.x - box.lo.x) * .5;
        body.halfH = (box.hi.z - box.lo.z) * .5;
        body.height = (box.lo.y + box.hi.y) * .5;
        body.verticalExtent = box.hi.y - box.lo.y;
        body.friction = .5;
        body.id = id;
        return body;
    }
}

Vec3 Props::middle(const std::size_t i) const {
    const Item &item = items_[i];
    return {
        .x = static_cast<float>(item.body.p.x), 
        .y = item.y + scene_->props[i].height * .5f, 
        .z = static_cast<float>(item.body.p.z)
    };
}

void Props::prepare(const Scene &scene) {
    scene_ = &scene;
    items_.resize(scene.props.size());

    for (std::size_t i = 0; i < items_.size(); ++i) {
        const Prop &prop = scene.props[i];
        Item &item = items_[i];
        item.y = prop.base.y;
        item.health = kBarrelHealth;
        Body &body = item.body;
        body.p = {prop.base.x, prop.base.z};
        body.circle = prop.kind != Prop::Kind::Crate;
        body.radius = body.halfW = body.halfH = prop.half;
        body.angle = prop.kind == Prop::Kind::Crate ? std::fmod(static_cast<double>(i) * .7, .5) - .25 : 0;
        body.setMass(prop.kind == Prop::Kind::Crate ? 90. * prop.half * prop.half * 4 * prop.height : prop.kind == Prop::Kind::Fuel ? 90. : 45.);
        body.friction = .5;
        body.restitution = .05;
        body.sleeping = true;
        body.id = static_cast<std::uint32_t>(i + 1);
    }

    // Everything that stands still: the collision boxes of the level, door panels among them.
    for (std::size_t i = 0; i < scene.firstMovingBox; ++i) {
        walls_.push_back(wall(scene.collision[i], kWallIds + static_cast<std::uint32_t>(i)));
    }
}

std::vector<Vec3> Props::tick(Scene &scene, std::span<const Walker> walkers, float dt) {
    if (!scene_)
        prepare(scene);

    for (const size_t i : scene.doorColliders) {
        const Box &panel = scene.collision[i];
        walls_[i].height = (panel.lo.y + panel.hi.y) * .5;
    }

    for (const Scene::Lift &platform : scene.lifts) {
        const Box &box = scene.collision[platform.collider];
        walls_[platform.collider].p.x = (box.lo.x + box.hi.x) * .5;
        walls_[platform.collider].height = (box.lo.y + box.hi.y) * .5;
    }

    walkers_.resize(walkers.size());

    for (std::size_t k = 0; k < walkers.size(); ++k) {
        Body &body = walkers_[k];
        body.p = {
            .x = walkers[k].feet.x, 
            .z = walkers[k].feet.z
        };
        body.v = {
            .x = walkers[k].velocity.x, 
            .z = walkers[k].velocity.z
        };
        body.circle = true;
        body.radius = body.halfW = body.halfH = walkers[k].radius;
        body.height = walkers[k].feet.y + walkers[k].height * .5;
        body.verticalExtent = walkers[k].height;

        // Without mass a body is not moved by the solver, but what it meets is pushed at its speed.
        body.invMass = body.invI = 0;
        body.w = 0;
        body.id = kWalkerIds + static_cast<std::uint32_t>(k);

        // Whoever comes close wakes what he is about to walk into.
        for (Item &item : items_) {
            if (!item.gone && item.body.sleeping && body.v.length2() > .01 && (item.body.p - body.p).length() < kReach + body.radius && std::abs(body.height - item.body.height) < body.verticalExtent)
                item.body.wake();
        }
    }

    // The contact solver runs only while something is on the move
    bodies_.clear();
    SectorSet movingRooms;

    for (std::size_t i = 0; i < items_.size(); ++i) {
        Item &item = items_[i];
        if (item.gone)
            continue;
        Body &body = item.body;
        body.height = item.y + scene.props[i].height * .5;
        body.verticalExtent = scene.props[i].height * .9;
        if (!body.sleeping) {
            const auto room = sectorAt(middle(i));
            movingRooms.set(room);
            // A loose drum knocked into a door rolls back off the sill before it can come to rest.
            for (auto id : roomDoors[room]) {
                const auto &door = doors[id];
                const auto at = middle(i);
                if (door.distance(at) >= 2.2f + scene.props[i].half || item.y > door.base + 1.f)
                    continue;
                const double side = door.alongX ? at.z - door.z : at.x - door.x;
                double &speed = door.alongX ? body.v.z : body.v.x;
                const double outward = std::copysign(1., side);
                if (speed * outward < 1.6) {
                    speed += outward * 8. * dt;
                    body.wake();
                }
            }
            // The deck brakes whatever slides or spins on it.
            const double speed = body.v.length();
            body.v *= speed > 1e-6 ? std::max(0., speed - kDrag * dt) / speed : 0.;
            body.w *= std::exp(-kSpinDrag * dt);
        }
        bodies_.push_back(&body);
    }

    if (dt > 0 && movingRooms.any()) {
        for (Body &body : walkers_)
            bodies_.push_back(&body);
        // Only static boxes near an awake body can contribute a contact.
        wallIds_.clear();
        for (std::size_t r = 0; r < sectors.size(); ++r)
            if (movingRooms[r])
                for (const auto i : scene.solids[r])
                    if (i < scene.firstMovingBox)
                        wallIds_.push_back(i);
        std::ranges::sort(wallIds_);
        const auto duplicates = std::ranges::unique(wallIds_);
        wallIds_.erase(duplicates.begin(), duplicates.end());
        for (const auto i : wallIds_)
            bodies_.push_back(&walls_[i]);
        world_.step(bodies_, std::min(static_cast<double>(dt), .05));
    }

    std::vector<Vec3> blown;
    for (std::size_t i = 0; i < items_.size(); ++i) {
        Item &item = items_[i];
        const Prop &prop = scene.props[i];
        if (!item.gone && !item.body.sleeping) {
            // Under its middle is the deck, or the top of whatever it stands on.
            float ground = -40;
            const float x = static_cast<float>(item.body.p.x), z = static_cast<float>(item.body.p.z);
            for (const auto j : scene.solids[sectorAt(middle(i))]) {
                if (j >= scene.firstMovingBox)
                    continue;
                const Box &box = scene.collision[j];
                if (x > box.lo.x && x < box.hi.x && z > box.lo.z && z < box.hi.z && box.hi.y <= item.y + .3f)
                    ground = std::max(ground, box.hi.y);
            }
            if (item.y > ground || item.fall > 0) {
                item.fall -= kGravity * dt;
                item.y += item.fall * dt;
                if (item.y <= ground) {
                    item.y = ground;
                    item.fall = item.fall < -3 ? -.3f * item.fall : 0;
                }
                item.body.wake();
            }
        }
        if (!item.gone && item.fuse >= 0 && (item.fuse -= dt) <= 0) {
            item.gone = true;
            blown.push_back(middle(i));
        }
        Placement placement{.shown = !item.gone};
        placement.stand({float(item.body.p.x), item.y, float(item.body.p.z)}, float(item.body.angle));
        placement.room = sectorAt(placement.origin);
        if (prop.kind >= Prop::Kind::Crate) { // the model of a crate is a cube of one metre
            placement.x = placement.x * (prop.half * 2);
            placement.y = placement.y * prop.height;
            placement.z = placement.z * (prop.half * 2);
        }
        scene.place(scene.slots.props + static_cast<unsigned>(i), placement);
    }
    return blown;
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

float Props::nearest(Vec3 origin, Vec3 direction, float limit, std::size_t *which, Vec3 *normal) const {
    if (which)
        *which = kNone;
    for (std::size_t i = 0; i < items_.size(); ++i) {
        if (items_[i].gone)
            continue;
        Vec3 face;
        if (scene_->strikeProp(i, origin, direction, limit, face)) {
            if (normal)
                *normal = face;
            if (which)
                *which = i;
        }
    }
    return limit;
}

void Props::hit(std::size_t which, Vec3 point, Vec3 direction, float damage) {
    Item &item = items_[which];
    const Vec2 push = Vec2{direction.x, direction.z} * double(damage * kShotPush);
    const Vec3 lever = point - middle(which);
    item.body.applyImpulse(push, {lever.x, lever.z});
    if (scene_->props[which].kind == Prop::Kind::Fuel && (item.health -= damage) <= 0 && item.fuse < 0)
        item.fuse = 0;
}

void Props::blast(Vec3 centre, float radius, float damage) {
    for (std::size_t i = 0; i < items_.size(); ++i) {
        Item &item = items_[i];
        const Vec3 away = middle(i) - centre;
        const float part = 1 - length(away) / radius;
        if (item.gone || part <= 0)
            continue;
        const Vec2 flat{away.x, away.z};
        item.body.applyImpulse(flat.unit() * double(damage * kBlastPush * part), Vec2{.05, -.04});
        item.fall = std::max(item.fall, 4.5f * part);
        if (scene_->props[i].kind == Prop::Kind::Fuel && item.fuse < 0 && (item.health -= damage * part) <= 0)
            item.fuse = kFuse;
    }
}
