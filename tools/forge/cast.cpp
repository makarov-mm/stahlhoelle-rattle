#include "cast.h"

std::span<const Role> cast() {
    static constexpr Role kCast[]{{"player", player},
                                  {"soldier", soldier},
                                  {"enforcer", enforcer},
                                  {"knight", knight},
                                  {"hellknight", hellknight},
                                  {"ogre", ogre},
                                  {"zombie", zombie},
                                  {"dog", dog},
                                  {"fiend", fiend},
                                  {"shambler", shambler},
                                  {"shalrath", shalrath},
                                  {"wizard", wizard},
                                  {"tarbaby", tarbaby},
                                  {"fish", fish},
                                  {"boss", chthon},
                                  {"oldone", oldone},
                                  {"a07", specimenA07},
                                  {"a08", specimenA08},
                                  {"a09", specimenA09},
                                  {"capsule_a07", capsuleA07},
                                  {"capsule_a08", capsuleA08},
                                  {"capsule_a09", capsuleA09}};
    return kCast;
}
