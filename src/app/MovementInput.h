#pragma once
#include "game/Player.h"
#include "platform/Input.h"

struct PhotoMode;
class Station;

struct MovementInput {
    Movement walker;
    float vertical;

    static MovementInput read(const auto &held) {
        const auto axis = [&](HeldKey plus, HeldKey minus) { return float(held(plus)) - float(held(minus)); };
        return {{.strafe = axis(HeldKey::Right, HeldKey::Left),
                 .advance = axis(HeldKey::Forward, HeldKey::Backward),
                 .walk = held(HeldKey::Walk)},
                axis(HeldKey::Ascend, HeldKey::Descend)};
    }
    void fly(PhotoMode &, const Scene &, const Station &, float aspect, float dt) const;
};
