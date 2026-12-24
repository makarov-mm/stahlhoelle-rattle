// The parts of a level that move under the rules of the game.
#include "world/Scene.h"

#include <algorithm>
#include <cmath>

Placement Decoration::pose(float seconds, Vec3 playerEye) const {
    const auto local = sample(seconds, frame.toLocal(playerEye - frame.origin), phase);
    return {.origin = frame.origin + frame.toWorld(local.origin),
            .x = frame.toWorld(local.x),
            .y = frame.toWorld(local.y),
            .z = frame.toWorld(local.z)};
}

Placement Scene::SpikeRotor::pose(float time) const {
    Placement p;
    p.stand(hub, phase + time * 1.55f);
    return p;
}

Vec3 Scene::SpikeRotor::lamp(const Placement &p) const { return p.origin + p.toWorld({1.60f, .26f, 0}); }

bool Scene::SpikeRotor::touches(Vec3 feet, float time) const {
    if (feet.y > hub.y + .22f || feet.y + 1.6f < hub.y - .22f)
        return false;
    const auto local = pose(time).toLocal(feet - hub);
    const float x = std::abs(local.x), z = std::abs(local.z);
    return std::min(x, z) <= .44f && std::max(x, z) < 2.73f;
}

void Scene::setPour(float amount) {
    if (casting.room < 0 || amount == casting.depth)
        return;
    casting.depth = amount;
    auto &box = collision[casting.barrier];
    box = casting.closed;
    box.lo.y += 1.88f * amount;
    box.hi.y += 1.88f * amount;
    ++revision;
}

void Scene::setPumpDepth(float depth) {
    if (pump.room < 0 || arenaLevel >= 0 || depth == pump.depth)
        return;
    ++revision;
    pump.depth = depth;
    pools[pump.pool].center.y = sectors[pump.room].base - .35f - depth;
    auto &gate = collision[pump.gate];
    gate = pump.closed;
    gate.lo.y -= depth * 3.3f;
    gate.hi.y -= depth * 3.3f;
}
