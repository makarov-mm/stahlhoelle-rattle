#pragma once
// Everyone in the game.

#include "sculpt.h"

#include <span>
#include <string_view>

Character player();
Character soldier();
Character enforcer();
Character knight();
Character hellknight();
Character ogre();
Character zombie();
Character dog();
Character fiend();
Character shambler();
Character shalrath();
Character wizard();
Character tarbaby();
Character fish();
Character chthon();
Character oldone();
Character specimenA07();
Character specimenA08();
Character specimenA09();
Character capsuleA07(); // the same animals asleep in their capsules
Character capsuleA08();
Character capsuleA09();

struct Role {
    std::string_view name;
    Character (*make)();
};
[[nodiscard]] std::span<const Role> cast();
