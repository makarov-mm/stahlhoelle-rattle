#pragma once
// A character: fields for its shape, paint for its surface, bones and clips for its motion; and the finished asset.

#include "field.h"
#include "skeleton.h"

#include <filesystem>
#include <string>

// The shape at a point: distance, the material found there and the bone that carries it.
struct Hit {
    float d = 1e9f;
    short mat = 0, bone = 0;
};
inline void join(Hit &h, float d, int mat, int bone) {
    if (d < h.d)
        h = {d, short(mat), short(bone)};
}
inline void join(Hit &h, float d, int mat, int bone, float k) { // with a fillet
    const float blended = blend(h.d, d, k);
    if (d < h.d)
        h.mat = short(mat), h.bone = short(bone);
    h.d = blended;
}

// A closed piece of the model. Pieces may pass through each other; hidden triangles are dropped.
struct Layer {
    std::string name;
    std::function<Hit(V3)> field;
    Bounds box;
    int bone = -1;      // rigid pieces follow one bone; soft ones blend the bones their field reports
    float cell = .004f; // finest feature of the mesh
    unsigned triangles = 1000;
    float share = 1;    // texels relative to its size
    bool apart = false; // modelled away from the body (a weapon): casts no occlusion on it
    float soft = .03f;  // how far the influence of bones reaches across a joint
};

struct Spot { // a point of the finished surface to be painted
    V3 p, n;
    float ao, curve; // openness 0..1; edges positive, creases negative
    int mat, layer;
};
struct Paint {
    V3 color{.5f, .5f, .5f}; // linear
    float rough = .6f, metal = 0, glow = 0;
    float tint = 0; // share of the uniform colour
};

struct Clip {
    const char *name;
    unsigned first, count; // key frames, ten per second
    bool loops;
};

struct Character {
    std::string file;
    Skeleton rig;
    std::vector<Layer> layers;
    std::function<Paint(const Spot &)> paint;
    std::function<float(V3, V3, int)> relief; // fine height at (point, normal, material), in metres
    std::vector<Clip> clips;
    std::function<void(Pose &, const Clip &, float)> animate; // clip and progress: 0..1, wrapping if it loops
    unsigned frames = 1;
    unsigned skin = 2048;
    float full = .42f, coarse = .17f; // shares of the triangle budgets that the model and its light version get
    float cellScale = 1;              // coarser previews
    bool draft = false;               // one sample per texel
};

inline constexpr unsigned kSteps = 3; // poses per key frame, as in the game

struct Vertex {
    V3 p, n;
    V2 uv;
    std::array<std::uint8_t, 4> bone{}, weight{};
};
// What a model file holds.
struct Asset {
    std::vector<Vertex> vertices;
    std::vector<std::uint32_t> indices, coarse;
    unsigned bones{}, side{};
    std::vector<std::vector<Moved>> poses;
    std::vector<std::uint8_t> color, surface, extra,
        tint; // RGB, normal XY + roughness, metal + openness + glow, one byte of tint
};

[[nodiscard]] Asset build(const Character &character);
[[nodiscard]] std::vector<std::vector<Moved>> poses(const Character &character);
void save(const Asset &asset, const std::filesystem::path &file);
[[nodiscard]] Asset load(const std::filesystem::path &file);

struct View {
    float yaw = 30, pitch = 6; // degrees
    int width = 720, height = 900;
    int pose = -1; // negative: bind pose
    V3 target{0, 0, 0};
    float span = 0;    // metres from top to bottom; 0 frames the whole model
    bool clay = false; // plain material
    bool wires = false;
    bool coarse = false; // the light version
};
// Renders the bare fields, before any mesh exists.
void renderFields(const Character &character, const View &view, const std::filesystem::path &png);
// Renders a finished asset with the lighting model of the game.
std::vector<std::uint8_t> render(const Asset &asset, const View &view);
void writePng(const std::filesystem::path &file, int w, int h, const std::vector<std::uint8_t> &rgb);
