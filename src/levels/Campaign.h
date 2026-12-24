#pragma once
#include "levels/Level.h"

struct Scene;

// Fills the tables of rooms, doors, objectives, enemies and items. The Rattle worker generates them from the
// seed alone, so a saved game only has to keep its seed.
void generateCampaign(unsigned seed, Difficulty skill);
// Sets the difficulty and adapts the size of shell boxes. The specimens in the pods of a scene count, too.
void setDifficulty(Difficulty skill, const Scene *scene = nullptr);
