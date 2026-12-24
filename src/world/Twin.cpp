#include "world/Twin.h"
#include "platform/RattleLink.h"
#include "world/Scene.h"

#include <atomic>
#include <stdexcept>
#include <vector>

unsigned Twin::nextId() {
    static std::atomic<unsigned> last{};
    return ++last;
}

Twin::~Twin() {
    try {
        rattle::Writer request(rattle::Request::Forget);
        request(id_);
        rattle::Reader(rattle::exchange(request.bytes)).finish();
    } catch (const std::exception &) {
        // The worker has stopped, and the level is gone anyway.
    }
}

void writePlace(rattle::Writer &to, const Scene &scene) {
    std::vector<std::size_t> moving;
    for (std::size_t i = 0; i < doors.size(); ++i)
        if (scene.includes(doors[i].a))
            moving.push_back(scene.doorColliders[i]);
    for (const auto &lift : scene.lifts)
        moving.push_back(lift.collider);
    for (const std::size_t machine : {scene.pump.gate, scene.casting.barrier})
        if (machine)
            moving.push_back(machine);
    to(scene.twin->id(), moving.size());
    for (const std::size_t i : moving)
        to(i, scene.collision[i].lo, scene.collision[i].hi);
}

Placement readPlacement(rattle::Reader &from) {
    Placement placement;
    from(placement.shown, placement.frame);
    placement.room = static_cast<int>(from.below(sectors.size() + 1)) - 1;
    from(placement.origin, placement.x, placement.y, placement.z);
    return placement;
}
