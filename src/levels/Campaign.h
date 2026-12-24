#pragma once
#include "levels/Level.h"

// Fills the tables of rooms, doors, objectives, enemies and items. The Rattle worker generates them from the
// seed alone, so a saved game only has to keep its seed.
void generateCampaign(unsigned seed, Difficulty skill);
