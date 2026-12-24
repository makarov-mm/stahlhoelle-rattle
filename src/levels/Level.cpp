#include "levels/Level.h"

#include <algorithm>
#include <cmath>
#include <limits>

float Door::distance(Vec3 p) const {
    const float along = std::max(0.f, std::abs(alongX ? p.x - x : p.z - z) - doorHalfWidth);
    return std::hypot(alongX ? p.z - z : p.x - x, along);
}

int sectorAt(Vec3 p) {
    int nearest = 0, contained = -1;
    float best = std::numeric_limits<float>::max(), bestContainedY = std::numeric_limits<float>::max();
    for (int i = 0; i < std::ssize(sectors); ++i) {
        const Sector &s = sectors[i];
        const float yLo = s.base - 1.55f, yHi = s.roof + .55f;
        const float dy = p.y < yLo ? (yLo - p.y) : p.y > yHi ? (p.y - yHi) : 0.f;
        if (s.contains(p.x, p.z)) {
            if (dy == 0.f)
                return i;
            if (dy < bestContainedY) {
                bestContainedY = dy;
                contained = i;
            }
        }
        const auto distance = [&](RoomRect rect) {
            const float dx = std::max({rect.x0 - p.x, 0.f, p.x - rect.x1}),
                        dz = std::max({rect.z0 - p.z, 0.f, p.z - rect.z1});
            return dx * dx + dz * dz;
        };
        const float d =
            (s.compound() ? std::min(distance(s.hall()), distance(s.bay)) : distance(s.hall())) + dy * dy * 4.f;
        if (d < best) {
            best = d;
            nearest = i;
        }
    }
    return contained >= 0 && bestContainedY < 2.5f ? contained : nearest;
}

bool adjoining(int from, int to) { return from == to || neighbours[from].test(to); }
