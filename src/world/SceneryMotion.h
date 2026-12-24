#pragma once
#include "world/Scene.h"

#include <cstddef>

namespace scenery {
// The worker sends the numbers of these motions. canvas.rs has them in the same order.
inline constexpr std::size_t kMotions = 17;
[[nodiscard]] Decoration::Sample motion(std::size_t number);

// How many sparks share the time of one round. exhibits.rs has as many.
inline constexpr int kSparks = 64;
} // namespace scenery
