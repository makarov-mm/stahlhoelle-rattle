#include "world/Builder.h"
#include "levels/Terminal.h"
#include "shaders/lettering.h"

#include <algorithm>
#include <cmath>
#include <iterator>

namespace {

using namespace gpu;

struct FinishData {
    Vec3 color;
    float gloss;
    unsigned material, mask;
};
// Opaque geometry casts shadows; water, glazing and luminous volumes transmit light.
constexpr FinishData finishes[]{
    {{.245f, .229f, .19f}, .025f, kConcrete, 1}, // Wall
    {{.19f, .23f, .22f}, .16f, kSteel, 1},       // Iron
    {{.09f, .125f, .13f}, .26f, kSteel, 1},      // Gunmetal
    {{.29f, .32f, .30f}, .15f, kDeck, 1},        // Walkway
    {{.49f, .19f, .065f}, .22f, kOxide, 1},      // Copper
    {{.8f, .48f, .075f}, .12f, kHazard, 1},      // Stripe
    {{.08f, .36f, .39f}, .9f, kWater, 2},        // Water
    {{3.8f, 3.55f, 2.8f}, 0, kEmitter, 4},       // Ivory
    {{.09f, 3.4f, 3.1f}, 0, kEmitter, 4},        // Jade
    {{5.0f, 1.25f, .17f}, 0, kEmitter, 4},       // Amber
    {{4.1f, .13f, .035f}, 0, kEmitter, 4},       // Red
    {{1.55f, .33f, 3.7f}, 0, kEmitter, 4},       // Violet
    {{.86f, .82f, .64f}, .04f, kPaint, 1},       // Mark
    {{.12f, .22f, .18f}, .11f, kCeramic, 1},     // Tile
    {{.045f, .058f, .06f}, .08f, kSteel, 1},     // Black
    {{.13f, .145f, .14f}, .27f, kSteel, 1},      // RotorSteel
    {{.43f, .15f, .04f}, .32f, kOxide, 1},       // RotorCopper
    {{.52f, .88f, .93f}, 0, kGlass, 8},          // Glass
    {{.92f, .95f, .98f}, 1, kMirror, 1},         // Silver
    {{.66f, .62f, .5f}, .13f, kSteel, 1},        // Pearl
    {{.145f, .20f, .214f}, .015f, kPaint, 1},    // Slate
    {{.17f, .20f, .10f}, .03f, kPaint, 1},       // Olive
    {{.40f, .055f, .04f}, .10f, kPaint, 1},      // Crimson
    {{.38f, .54f, .61f}, .5f, kSteel, 1},        // Enamel
    {{.82f, .85f, .82f}, .035f, kPanel, 1},      // Panel
    {{.18f, .42f, .37f}, .10f, kBasinTile, 1},   // BasinTile
    {{1, 1, 1}, 0, kCoolant, 4},                 // Coolant
    {{1, 1, 1}, 0, kInterlock, 4},               // Interlock
    {{1, 1, 1}, 0, kPlanet, 4},                  // Planet
    {{1, 1, 1}, 0, kDawn, 4},                    // Dawn
    {{1, 1, 1}, 0, kStarfield, 4},               // Starfield
    {{1, 1, 1}, 0, kPortal, 4},                  // Rift
    {{2.2f, 5.5f, 11.f}, 0, kEmitter, 4},        // Arc
    {{.55f, .24f, .17f}, .02f, kBrick, 1},       // Brick
    {{.24f, .17f, .15f}, .02f, kBrick, 1},       // Soot
    {{.38f, .25f, .14f}, .04f, kWood, 1},        // Planks
    {{.20f, .12f, .07f}, .04f, kWood, 1},        // Timber
    {{.42f, .30f, .22f}, .04f, kRust, 1},        // Rust
    {{.36f, .34f, .31f}, .04f, kCobble, 1},      // Cobble
    {{.74f, .69f, .58f}, .02f, kPlaster, 1},     // Plaster
    {{11.f, 2.6f, .35f}, 0, kEmitter, 4},        // Ember
    {{.76f, .62f, .42f}, .02f, kSandstone, 1},   // Sandstone
    {{.84f, .82f, .78f}, .2f, kMarble, 1},       // Marble
    {{.46f, .47f, .40f}, .02f, kMossy, 1},       // Mossy
    {{1.f, .70f, .24f}, .42f, kPaint, 1},        // Gold
    {{1, 1, 1}, 0, kLava, 4},                    // Lava
    {{.9f, .92f, .95f}, .03f, kSnow, 1},         // Snow
    {{.42f, .68f, .8f}, .3f, kIce, 1},           // Ice
    {{.13f, .12f, .13f}, .04f, kBasalt, 1},      // Basalt
    {{.55f, .17f, .17f}, .1f, kFlesh, 1},        // Flesh
    {{.27f, .008f, .009f}, .035f, kPaint, 1},    // Blood
    {{.2f, .8f, .59f}, 0, kTerminal, 1},         // Terminal
};
static_assert(std::size(finishes) == Count);

} // namespace

void Builder::group(int next, Motion movement, int other, unsigned slot, Vec3 centre) {
    flush();
    room = next;
    lastRoom_ = other < 0 ? next : other;
    drawGroup_ = scene.includes(room) || scene.includes(lastRoom_);
    motion_ = movement;
    index_ = slot;
    pivot_ = centre;
}

void Builder::triangle(Finish f, Vec3 a, Vec3 b, Vec3 c, Vec3 n) {
    triangle(f, a, b, c, n, n, n);
}

void Builder::triangle(Finish f, Vec3 a, Vec3 b, Vec3 c, Vec3 na, Vec3 nb, Vec3 nc) {
    if (!drawGroup_)
        return;
    Mesh &mesh = batches_[f];
    const auto start = static_cast<std::uint32_t>(mesh.vertices.size());
    mesh.vertices.insert(mesh.vertices.end(), {{a, na}, {b, nb}, {c, nc}});
    mesh.indices.insert(mesh.indices.end(), {start, start + 1, start + 2});
}

void Builder::quad(Finish f, Vec3 a, Vec3 b, Vec3 c, Vec3 d) {
    if (!drawGroup_)
        return;
    Mesh &mesh = batches_[f];
    const auto start = static_cast<std::uint32_t>(mesh.vertices.size());
    const Vec3 n = normalize(cross(b - a, c - a));
    for (const Vec3 v : {a, b, c, d})
        mesh.vertices.push_back({v, n});
    mesh.indices.insert(mesh.indices.end(), {start, start + 1, start + 2, start, start + 2, start + 3});
}

void Builder::box(Finish f, Vec3 center, Vec3 size, bool solid) {
    const Vec3 l = center - size * .5f, h = center + size * .5f;
    if (solid)
        block(l, h);
    if (!drawGroup_)
        return;
    quad(f, {l.x, h.y, l.z}, {l.x, h.y, h.z}, {h.x, h.y, h.z}, {h.x, h.y, l.z});
    quad(f, {l.x, l.y, l.z}, {h.x, l.y, l.z}, {h.x, l.y, h.z}, {l.x, l.y, h.z});
    quad(f, {l.x, l.y, h.z}, {h.x, l.y, h.z}, {h.x, h.y, h.z}, {l.x, h.y, h.z});
    quad(f, {h.x, l.y, l.z}, {l.x, l.y, l.z}, {l.x, h.y, l.z}, {h.x, h.y, l.z});
    quad(f, {l.x, l.y, l.z}, {l.x, l.y, h.z}, {l.x, h.y, h.z}, {l.x, h.y, l.z});
    quad(f, {h.x, l.y, h.z}, {h.x, l.y, l.z}, {h.x, h.y, l.z}, {h.x, h.y, h.z});
}

void Builder::tube(Finish f, Vec3 a, Vec3 b, float radius, int sides) {
    if (!drawGroup_)
        return;
    const Vec3 axis = normalize(b - a);
    // Keep fine struts inexpensive while rounding exposed pipe ends and turbine housings.
    const int radial = radius >= .8f ? 64 : radius >= .35f ? 40 : radius >= .145f ? 28 : radius >= .065f ? 18 : 12;
    sides = std::max(sides, std::abs(axis.y) < .15f ? radial : 10);
    const Vec3 u = normalize(cross(axis, std::abs(axis.y) > .9f ? Vec3{1, 0, 0} : Vec3{0, 1, 0})) * radius;
    const Vec3 v = cross(axis, u);
    const auto rim = [&](int i) {
        const float t = tau * float(i) / float(sides);
        return u * std::cos(t) + v * std::sin(t);
    };
    Mesh &mesh = batches_[f];
    for (int i = 0; i < sides; ++i) {
        const Vec3 p = rim(i), q = rim(i + 1);
        const Vec3 np = normalize(p), nq = normalize(q);
        const auto start = static_cast<std::uint32_t>(mesh.vertices.size());
        mesh.vertices.insert(mesh.vertices.end(), {{a + p, np}, {a + q, nq}, {b + q, nq}, {b + p, np}});
        mesh.indices.insert(mesh.indices.end(), {start, start + 1, start + 2, start, start + 2, start + 3});
        // Cap triangles keep flat axial normals so cylinder rims stay crisp.
        triangle(f, a, a + q, a + p, -axis);
        triangle(f, b, b + p, b + q, axis);
    }
}

void Builder::ring(Finish f, const Frame &frame, Vec3 centre, float radius, float width, int sides) {
    for (int i = 0; i < sides; ++i) {
        const float a = tau * float(i) / float(sides), c = tau * float(i + 1) / float(sides);
        const Vec3 u{std::cos(a), std::sin(a), 0}, v{std::cos(c), std::sin(c), 0};
        quad(f, frame.at(centre + u * radius), frame.at(centre + v * radius), frame.at(centre + v * (radius - width)),
             frame.at(centre + u * (radius - width)));
    }
}

void Builder::oval(Finish f, const Frame &frame, Vec3 centre, Vec3 radii, int sides) {
    const int rings = sides / 2;
    // Inverse scale on the normals keeps very flat lenses and stains smooth, too.
    const auto vertex = [&](int i, int j) {
        const float a = tau * float(i % sides) / float(sides), t = tau * (.5f * float(j) / float(rings) - .25f);
        const Vec3 v{std::cos(a) * std::cos(t), std::sin(t), std::sin(a) * std::cos(t)};
        return Vertex{frame.at(centre + Vec3{v.x * radii.x, v.y * radii.y, v.z * radii.z}),
                      normalize(frame.direction({v.x / radii.x, v.y / radii.y, v.z / radii.z}))};
    };
    for (int j = 0; j < rings; ++j) {
        auto a = vertex(0, j), d = vertex(0, j + 1);
        for (int i = 1; i <= sides; ++i) {
            const auto c = vertex(i, j + 1), e = vertex(i, j);
            if (j > 0)
                triangle(f, a.position, c.position, e.position, a.normal, c.normal, e.normal);
            if (j + 1 < rings)
                triangle(f, a.position, d.position, c.position, a.normal, d.normal, c.normal);
            a = e;
            d = c;
        }
    }
}

void Builder::ball(Finish f, Vec3 centre, float r) {
    constexpr int rings = 18, sides = 28;
    const auto dirAt = [&](int j, int k) -> Vec3 {
        const float p = std::numbers::pi_v<float> * (float(j) / rings - .5f), a = tau * float(k % sides) / sides;
        return {std::cos(p) * std::cos(a), std::sin(p), std::cos(p) * std::sin(a)};
    };
    for (int j = 0; j < rings; ++j)
        for (int k = 0; k < sides; ++k) {
            const Vec3 na = dirAt(j, k), nb = dirAt(j, k + 1), nc = dirAt(j + 1, k + 1), nd = dirAt(j + 1, k);
            const Vec3 a = centre + na * r, c = centre + nc * r;
            if (j > 0)
                triangle(f, a, c, centre + nb * r, na, nc, nb);
            if (j + 1 < rings)
                triangle(f, a, centre + nd * r, c, na, nd, nc);
        }
}

void Builder::bend(Finish f, const Frame &frame, Vec3 a, Vec3 control, Vec3 end, float radius, float tip) {
    constexpr int sides = 7, steps = 8;
    const Vec3 axis = normalize(cross(control - a, end - a));
    std::array<Vec3, sides> last{}, previousNormals{};
    for (int i = 0; i <= steps; ++i) {
        const float t = float(i) / steps, s = 1 - t;
        const Vec3 p = a * (s * s) + control * (2 * s * t) + end * (t * t);
        const Vec3 tangent = normalize((control - a) * s + (end - control) * t);
        const Vec3 across = cross(tangent, axis);
        std::array<Vec3, sides> rim, normals;
        const float speed = 2 * length((control - a) * s + (end - control) * t);
        const float taper = (radius - tip) / std::max(.0001f, speed);
        for (int j = 0; j < sides; ++j) {
            const float angle = tau * float(j) / sides;
            const Vec3 radial = axis * std::cos(angle) + across * std::sin(angle);
            rim[j] = frame.at(p + radial * (s * radius + t * tip));
            normals[j] = normalize(frame.direction(radial + tangent * taper));
        }
        if (i)
            for (int j = 0; j < sides; ++j) {
                const int k = (j + 1) % sides;
                triangle(f, last[j], last[k], rim[k], previousNormals[j], previousNormals[k], normals[k]);
                triangle(f, last[j], rim[k], rim[j], previousNormals[j], normals[k], normals[j]);
            }
        last = rim;
        previousNormals = normals;
    }
}

void Builder::label(Finish f, std::string_view text, Vec3 centre, Vec3 n, float pixel) {
    if (!drawGroup_)
        return;
    const Vec3 right{n.z, 0, -n.x}, down{0, -pixel, 0}, step = right * pixel;
    const float width = pixel * float(text.size() * 6 - 1);
    Vec3 topLeft = centre - right * (width * .5f) + Vec3{0, pixel * 3.5f, 0};
    for (const char c : text) {
        // The font starts at the space character; anything outside it is left blank.
        const auto glyph = static_cast<std::size_t>(static_cast<unsigned char>(c)) - ' ';
        const lettering::Pair bits =
            glyph < std::size(lettering::glyphs) ? lettering::glyphs[glyph] : lettering::Pair{};
        for (int y = 0; y < 7; ++y) {
            const unsigned row = ((y < 4 ? bits.x : bits.y) >> (5 * (y % 4))) & 31u;
            // Each run of lit dots becomes one quad.
            for (int x = 0; x < 5;) {
                if (!(row & (16u >> x))) {
                    ++x;
                    continue;
                }
                int end = x + 1;
                while (end < 5 && (row & (16u >> end)))
                    ++end;
                const Vec3 a = topLeft + step * float(x) + down * float(y), b = a + step * float(end - x);
                quad(f, a, a + down, b + down, b);
                x = end;
            }
        }
        topLeft = topLeft + step * 6.f;
    }
}

void Builder::plaque(std::string_view text, const Frame &wall, float y, float pixel) {
    const float width = pixel * float(text.size() * 6 - 1), height = pixel * 7;
    box(Black, wall.at({0, y, .36f}), wall.size({width + pixel * 6, height + pixel * 5, .06f}));
    label(Mark, text, wall.at({0, y, .40f}), wall.n, pixel);
}

void Builder::terminal(const Frame &desk) {
    const Vec3 screen = desk.at({0, 1.24f, -.25f});
    scene.terminals.push_back(screen);
    // Fixed monitors use the group slot for their text offset. Store both pages with the level's
    // immutable textures, so switching pages needs only the selected screen in the HUD packet.
    const auto offset = static_cast<unsigned>(scene.texels.size());
    if (scene.includes(room)) {
        const auto report = terminal::report(room, terminals_[room]++);
        const std::array lines{sectors[room].name, report.status, report.detail,
                               report.heading,     report.note,   report.end};
        static_assert(lines.size() == 2 * gpu::kTerminalRows && gpu::kTerminalColumns % 4 == 0);
        for (auto line : lines) {
            for (unsigned x = 0; x < gpu::kTerminalColumns; x += 4) {
                unsigned word = 0;
                for (unsigned i = 0; i < 4; ++i) {
                    const unsigned ch = x + i < line.size() ? line[x + i] : ' ';
                    word |= ch << (8 * i);
                }
                scene.texels.push_back(word);
            }
        }
    }
    group(room, Motion::Fixed, -1, offset, screen);
    const Vec3 right = desk.u * .85f, up{0, .24f, 0};
    quad(Terminal, screen - right - up, screen + right - up, screen + right + up, screen - right + up);
    group(room);
}

void Builder::light(Vec3 p, Vec3 rgb, float radius, bool flicker) {
    // The flicker seed only has to differ from lamp to lamp.
    lamps_.push_back(
        {room, {{p.x, p.y, p.z, radius}, {rgb.x, rgb.y, rgb.z, flicker ? 1.f + float(lamps_.size()) : 0.f}, {}}});
}

void Builder::model(std::string name, const Frame &frame, float brightness) {
    if (!drawGroup_)
        return;
    const Placement place{.origin = frame.origin, .x = frame.u, .z = frame.n};
    const Vec3 albedo{brightness, brightness, brightness};
    scene.sceneryMounts.push_back({std::move(name), albedo, motion_, room, lastRoom_, index_, place});
}

void Builder::flush() {
    for (int i = 0; i < Count; ++i) {
        if (batches_[i].indices.empty())
            continue;
        if (motion_ == Motion::Decoration) {
            // Author in room coordinates, then store the mesh relative to its orthonormal pivot frame.
            const auto &frame = scene.decorations[index_].frame;
            for (auto &v : batches_[i].vertices) {
                v.position = frame.toLocal(v.position - frame.origin);
                v.normal = frame.toLocal(v.normal);
            }
        }
        const auto [color, gloss, material, mask] = finishes[i];
        scene.instances.push_back({static_cast<std::uint32_t>(scene.meshes.size()), color, gloss, material, mask,
                                   motion_, room, lastRoom_,
                                   index_, pivot_});
        scene.meshes.push_back(std::make_shared<Mesh>(std::exchange(batches_[i], {})));
    }
}

Scene Builder::finish() {
    flush();
    std::ranges::stable_sort(lamps_, {}, &Placed::room);
    for (const Placed &placed : lamps_) {
        ++scene.lightCounts[placed.room];
        scene.lamps.push_back(placed.lamp);
    }
    // Per-sector lists of the boxes a player in that sector can touch: everything within a metre of its floor plan.
    constexpr float margin = 1;
    for (int r = 0; r < std::ssize(sectors); ++r)
        for (std::size_t i = 0; i < scene.collision.size(); ++i) {
            const Box &b = scene.collision[i];
            const Sector &s = sectors[r];
            if (b.hi.x >= s.x0 - margin && b.lo.x <= s.x1 + margin && b.hi.z >= s.z0 - margin &&
                b.lo.z <= s.z1 + margin &&
                b.hi.y >= s.base - 2.5f && b.lo.y <= s.roof + 2.5f)
                scene.solids[r].push_back(i);
        }
    return std::move(scene);
}
