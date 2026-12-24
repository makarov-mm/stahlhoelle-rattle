#include "game/Challenge.h"
#include "game/Station.h"
#include "levels/Objectives.h"
#include "world/Scene.h"
#include <algorithm>
#include <cmath>
#include <format>

namespace {
constexpr float kUseRange = 3.f;
bool accessible(const Scene &scene, Vec3 feet, Vec3 point) {
    const Vec3 delta = point - feet;
    const float distance = length(delta);
    if (distance > kUseRange)
        return false;
    // The marker is centred on a door. Allow the last few centimetres inside its panel.
    return distance <= .15f ||
           scene.castRay(feet + Vec3{0, 1.4f, 0}, delta * (1.f / distance), distance) >= distance - .15f;
}

// Breadth-first traversal guarantees each marked threshold is reachable without campaign keys.
std::vector<Vec3> locks(int stage, const DoorSet &locked, std::size_t count) {
    std::vector<Vec3> points;
    std::vector<int> rooms{sectorAt(kArrivals[stage].feet)};
    for (std::size_t head = 0; head < rooms.size(); ++head) {
        for (std::size_t i = 0; i < doors.size(); ++i) {
            const Door &door = doors[i];
            if (locked[i] || (door.a != rooms[head] && door.b != rooms[head]))
                continue;
            const int next = door.a == rooms[head] ? door.b : door.a;
            if (sectors[next].level != stage || std::ranges::find(rooms, next) != rooms.end())
                continue;
            rooms.push_back(next);
            // Stand beside the jamb, on the approachable side of the door.
            Vec3 at{door.x, door.base, door.z};
            const auto centre = sectors[rooms[head]].centre();
            if (door.alongX) {
                at.x += 1.55f;
                at.z += std::copysign(1.f, centre.z - door.z);
            } else {
                at.z += 1.55f;
                at.x += std::copysign(1.f, centre.x - door.x);
            }
            if (!sectors[rooms[head]].contains(at.x, at.z, -.5f))
                at = {door.x, door.base, door.z};
            points.push_back(at);
            if (points.size() == count)
                return points;
        }
    }
    return points;
}
} // namespace

void Challenge::beginField(Station &s) {
    s.fieldMission = true;
    s.blackout = type == GameType::Blackout;
    targets = locks(stage, s.lockedDoors(), s.blackout ? 3 : 8);
    if (targets.empty())
        end(false, "NO ACCESSIBLE LOCKS");
}

Vec3 Challenge::target(Vec3 feet) const {
    const Vec3 exit = kArrivals[stage].feet;
    if (relay >= targets.size() || (loot && length(feet - exit) <= kUseRange))
        return exit;
    return targets[relay];
}

bool Challenge::openShop(const Scene &scene, Vec3 feet) {
    if (type != GameType::Survival || !between || !accessible(scene, feet, kiosk))
        return false;
    shopping = true;
    return true;
}

bool Challenge::interact(const Scene &scene, Vec3 feet) {
    if (!field() || finished)
        return false;
    const bool home = accessible(scene, feet, kArrivals[stage].feet);
    if (home && (loot || relay == targets.size())) {
        end(true, "EVACUATED");
    } else if (relay < targets.size() && length(feet - targets[relay]) <= kUseRange) {
        if (!accessible(scene, feet, targets[relay]))
            return false;
        ++relay;
        if (type == GameType::Extraction)
            loot += 100 * relay;
        else
            charge = 100;
    } else if (type == GameType::Blackout && charge >= 5)
        light = !light;
    else
        return false;
    return true;
}

std::string Challenge::hint(const Scene &scene, Vec3 feet) const {
    if (!field())
        return {};
    const int distance = int(std::ceil(length(target(feet) - feet)));
    const int home = int(std::ceil(length(kArrivals[stage].feet - feet)));
    if (distance <= kUseRange && !accessible(scene, feet, target(feet)))
        return "MOVE INTO VIEW";
    if (relay >= targets.size() || (loot && home <= kUseRange))
        return home <= kUseRange ? "E - EVACUATE" : std::format("RETURN TO ENTRY  {} M", home);
    if (distance <= kUseRange)
        return type == GameType::Blackout ? "E - POWER RELAY" : "E - SECURE SAMPLE";
    if (type == GameType::Blackout)
        return std::format("RELAY {} M   E - LIGHT", distance);
    if (lockdown() && loot)
        return std::format("LOCKDOWN - EXIT {} M", home);
    return std::format("SAMPLE {} M   EXIT {} M", distance, home);
}
