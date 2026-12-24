#pragma once
// Builds meshes, batched by surface finish, obstacles and lamps. The Rattle worker decides what a level consists of.

#include "world/Scene.h"

#include <algorithm>
#include <array>
#include <numbers>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

inline constexpr float tau = 2 * std::numbers::pi_v<float>;

// Surface finishes, in the order of Builder::finishes.
enum Finish {
    Wall,
    Iron,
    Gunmetal,
    Walkway,
    Copper,
    Stripe,
    Water,
    Ivory,
    Jade,
    Amber,
    Red,
    Violet,
    Mark,
    Tile,
    Black,
    RotorSteel,
    RotorCopper,
    Glass,
    Silver,
    Pearl,
    Slate,
    Olive,
    Crimson,
    Enamel,
    Panel,
    BasinTile,
    Coolant,
    Interlock,
    Planet,
    Dawn,
    Starfield,
    Rift,
    Arc,
    Brick,
    Soot,
    Planks,
    Timber,
    Rust,
    Cobble,
    Plaster,
    Ember,
    Sandstone,
    Marble,
    Mossy,
    Gold,
    Lava,
    Snow,
    Ice,
    Basalt,
    Flesh,
    Blood,
    Terminal,
    Count
};

// A local frame on a wall or in front of a thing: `u` runs to the right of somebody facing it, `n` points at them.
struct Frame {
    Vec3 origin, u, n;

    [[nodiscard]] Vec3 at(Vec3 p) const { return origin + u * p.x + n * p.z + Vec3{0, p.y, 0}; }
    [[nodiscard]] Vec3 direction(Vec3 v) const { return u * v.x + Vec3{0, v.y, 0} + n * v.z; }
    // Extents of an axis-aligned box from its extents in this frame.
    [[nodiscard]] Vec3 size(Vec3 s) const {
        return {std::abs(u.x) * s.x + std::abs(n.x) * s.z, s.y, std::abs(u.z) * s.x + std::abs(n.z) * s.z};
    }
};
// Frame of something at `origin` that faces along the axis `n`.
[[nodiscard]] constexpr Frame facing(Vec3 origin, Vec3 n) { return {origin, {n.z, 0, -n.x}, n}; }

// Collects geometry into one mesh per finish. group() closes the current set of meshes and starts
// the next, so that everything added between two calls shares a sector range and a motion.
class Builder {
  public:
    Scene scene;
    int room = 0;

    // `other` is the far sector of geometry that two sectors share; `slot` and `centre` feed the motion.
    void group(int next, Motion movement = Motion::Fixed, int other = -1, unsigned slot = 0, Vec3 centre = {});
    // Flat-shaded or smooth per-vertex-normal triangle; the normal follows the winding unless given.
    void triangle(Finish f, Vec3 a, Vec3 b, Vec3 c, Vec3 n);
    void triangle(Finish f, Vec3 a, Vec3 b, Vec3 c, Vec3 na, Vec3 nb, Vec3 nc);
    void triangle(Finish f, Vec3 a, Vec3 b, Vec3 c) { triangle(f, a, b, c, normalize(cross(b - a, c - a))); }
    void quad(Finish f, Vec3 a, Vec3 b, Vec3 c, Vec3 d);
    // Axis-aligned box; `solid` also makes it an obstacle.
    void box(Finish f, Vec3 center, Vec3 size, bool solid = false);
    // An obstacle without geometry of its own, between two opposite corners whichever way round they are given.
    void block(Vec3 p, Vec3 q) {
        scene.collision.push_back({{std::min(p.x, q.x), std::min(p.y, q.y), std::min(p.z, q.z)},
                                   {std::max(p.x, q.x), std::max(p.y, q.y), std::max(p.z, q.z)}});
    }
    // Closed cylinder between two end points with smooth radial wall normals; also used for truss members.
    // The minimum segment count increases with the radius of horizontal pipes.
    void tube(Finish f, Vec3 a, Vec3 b, float radius, int sides = 16);
    // Flat annulus parallel to the frame, with an open centre.
    void ring(Finish f, const Frame &frame, Vec3 centre, float radius, float width, int sides);
    // Smooth ellipsoid with its radii along the axes of the frame.
    void oval(Finish f, const Frame &frame, Vec3 centre, Vec3 radii, int sides);
    void ball(Finish f, Vec3 centre, float radius);
    // One continuous skin along a quadratic bend, which tapers from `radius` to `tip` for claws and horns.
    void bend(Finish f, const Frame &frame, Vec3 a, Vec3 control, Vec3 end, float radius, float tip);
    // Text centred on `centre` and facing `n`, in the 5 x 7 font shared with the HUD shader; `pixel` is the size of
    // one dot.
    void label(Finish f, std::string_view text, Vec3 centre, Vec3 n, float pixel);
    // The same on a black board that stands clear of a wall.
    void plaque(std::string_view text, const Frame &wall, float y, float pixel);
    // The screen of a desk, with a report on what the current sector is for.
    void terminal(const Frame &desk);
    // Spherical lamp of the current sector; `rgb` is its linear intensity. A flickering lamp has a failing ballast.
    void light(Vec3 p, Vec3 rgb, float radius, bool flicker = false);
    // Mounts a pre-baked `.smdl` scenery model in the current group.
    void model(std::string name, const Frame &frame, float brightness);
    [[nodiscard]] Scene finish();

  private:
    struct Placed {
        int room;
        gpu::Lamp lamp;
    };
    void flush();
    bool drawGroup_ = true;

    std::array<Mesh, Count> batches_;
    std::vector<Placed> lamps_;
    std::array<unsigned, sector::count> terminals_{}; // in each sector so far
    int lastRoom_ = 0;
    Motion motion_ = Motion::Fixed;
    unsigned index_ = 0;
    Vec3 pivot_{};
};
