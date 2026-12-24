#pragma once
#include "game/Items.h"

struct Loadout {
    float health = kMaxHealth, armour = 0;
    std::array<int, static_cast<std::size_t>(Ammo::Count)> ammo{}; // by Ammo
    std::array<bool, static_cast<std::size_t>(Weapon::Count)> owned{true}; // by Weapon
    unsigned keys{}; // one bit per level whose key has been found
    Weapon weapon = Weapon::Axe;

    [[nodiscard]] int &rounds(Ammo kind) {
        return ammo[static_cast<std::size_t>(kind)];
    }

    [[nodiscard]] bool usesAmmo(std::size_t kind) const {
        for (std::size_t i = 0; i < guns.size(); ++i)
            if (owned[i] && guns[i].perShot > 0 && static_cast<std::size_t>(guns[i].ammo) == kind)
                return true;
        return false;
    }

    [[nodiscard]] int ammunition() const {
        return ammo[static_cast<std::size_t>(gunOf(weapon).ammo)];
    }

    // Visits everything but the keys, in the order of the messages to the Rattle worker.
    void fields(auto &visit) {
        visit(health, armour);
        for (int &rounds : ammo)
            visit(rounds);
        for (bool &gun : owned)
            visit(gun);
        visit(weapon);
    }

    // True if the player has `gun` and the rounds for a shot from it.
    [[nodiscard]] bool ready(Weapon gun) const {
        return owned[static_cast<std::size_t>(gun)] &&
               ammo[static_cast<std::size_t>(gunOf(gun).ammo)] >= gunOf(gun).perShot;
    }
};
