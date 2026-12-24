#pragma once

// Zero-based order used by saves, level tables and the arena selector.
namespace levels {
enum Id : int { Base, Foundry, Temple, Glacier, Orbital, Inferno, Reservoir, Archive, Citadel, Count };
} // namespace levels

inline constexpr int kLevels = levels::Count;
