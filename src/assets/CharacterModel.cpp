#include "assets/CharacterModel.h"
#include "assets/Lz4.h"
#include "core/Parallel.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>
#include <format>
#include <stdexcept>

#ifdef _MSC_VER
#pragma warning(push, 0)
#else
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#endif
#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_STATIC
#define STBI_ONLY_JPEG
#define STBI_NO_STDIO
#include "third_party/stb_image.h"
#ifdef _MSC_VER
#pragma warning(pop)
#pragma warning(disable : 4505) // the parts of the decoder that JPEG images do not need
#else
#pragma GCC diagnostic pop
#endif

namespace {

// The file: this header, one LZ4 block and up to four JPEG images. The block holds, one after another, for every
// vertex its position, normal, skin coordinates, four bones and four weights, then the two triangle lists, then a
// turn, a shift and a scale of every bone in every pose.
struct Header {
    char magic[4];
    std::uint32_t vertexCount, indexCount, coarseCount, boneCount, poseCount, side;
    float low[3], size[3];           // range of the positions
    float shiftLow[3], shiftSize[3]; // range of the shifts
    std::uint32_t packedBytes;
    std::uint32_t imageBytes[4]; // colour; normal and roughness; metalness, openness and glow; uniform mask
};
static_assert(sizeof(Header) == 96);
constexpr std::uint32_t kMaxVertices = 65'535, kMaxIndices = 393'216, kMaxBones = 255, kMaxPoses = 3072,
                        kMaxSide = 4096;
constexpr std::size_t kVertexBytes = 24, kBoneBytes = 20;

// Little-endian numbers from a block whose size has been checked.
class Numbers {
  public:
    explicit Numbers(const std::uint8_t *at) : at_{at} {}
    std::uint8_t byte() { return *at_++; }
    std::uint16_t word() {
        const auto value = static_cast<std::uint16_t>(at_[0] | at_[1] << 8);
        at_ += 2;
        return value;
    }
    float share() { return static_cast<float>(word()) / 65535.f; }                           // 0..1
    float sign() { return static_cast<float>(static_cast<std::int16_t>(word())) / 32767.f; } // -1..1

  private:
    const std::uint8_t *at_;
};

struct Picture {
    std::unique_ptr<stbi_uc, decltype([](stbi_uc *p) { stbi_image_free(p); })> texels;
};

std::size_t mipOffset(std::size_t side, unsigned level) { // texels before a level
    return (side * side - (side >> level) * (side >> level)) / 3 * 4;
}

} // namespace

bool CharacterModel::recognises(std::span<const std::uint8_t> file) {
    return file.size() >= 4 && std::memcmp(file.data(), "SMD3", 4) == 0;
}

CharacterModel::CharacterModel(std::span<const std::uint8_t> file, std::string_view name, bool light,
                               const std::array<std::uint8_t, 3> *uniform) {
    Header h{};
    if (file.size() < sizeof h || !recognises(file))
        throw std::runtime_error(std::format("{} is not a character model", name));
    std::memcpy(&h, file.data(), sizeof h);
    const auto finite = [](const float (&v)[3]) {
        return std::isfinite(v[0]) && std::isfinite(v[1]) && std::isfinite(v[2]);
    };
    std::size_t total = sizeof h + std::size_t{h.packedBytes};
    for (const std::uint32_t bytes : h.imageBytes)
        total += bytes;
    if (h.vertexCount < 3 || h.vertexCount > kMaxVertices || h.indexCount < 3 || h.indexCount > kMaxIndices ||
        h.indexCount % 3 || h.coarseCount < 3 || h.coarseCount > kMaxIndices || h.coarseCount % 3 || !h.boneCount ||
        h.boneCount > kMaxBones || !h.poseCount || h.poseCount > kMaxPoses || h.side < 64 || h.side > kMaxSide ||
        !std::has_single_bit(h.side) || !finite(h.low) || !finite(h.size) || !finite(h.shiftLow) ||
        !finite(h.shiftSize) || !h.imageBytes[0] || !h.imageBytes[1] || !h.imageBytes[2] || total != file.size())
        throw std::runtime_error(std::format("{} has an implausible character header", name));

    // ---- Geometry and poses ----
    const std::size_t bytes = h.vertexCount * kVertexBytes + (std::size_t{h.indexCount} + h.coarseCount) * 2 +
                              std::size_t{h.poseCount} * h.boneCount * kBoneBytes;
    const auto block = decompressLz4(file.subspan(sizeof h, h.packedBytes), bytes, name);
    Numbers in{block.data()};
    vertices_.resize(h.vertexCount);
    for (Bound &v : vertices_)
        v.position = {h.low[0] + in.share() * h.size[0], h.low[1] + in.share() * h.size[1],
                      h.low[2] + in.share() * h.size[2]};
    for (Bound &v : vertices_)
        v.normal = {in.sign(), in.sign(), in.sign()};
    for (Bound &v : vertices_)
        v.u = in.share(), v.v = in.share();
    for (Bound &v : vertices_)
        for (auto &bone : v.bone)
            if ((bone = in.byte()) >= h.boneCount)
                throw std::runtime_error(std::format("{} refers to a bone it does not have", name));
    for (Bound &v : vertices_)
        for (auto &weight : v.weight)
            weight = static_cast<float>(in.byte()) / 255.f;
    const auto list = [&](std::uint32_t count) {
        auto indices = std::make_shared<std::vector<std::uint32_t>>(count);
        for (auto &index : *indices)
            if ((index = in.word()) >= h.vertexCount)
                throw std::runtime_error(std::format("{} refers to a vertex it does not have", name));
        return indices;
    };
    const auto full = list(h.indexCount), coarse = list(h.coarseCount);
    triangles_ = light ? coarse : full;
    if (light) { // vertices that only the full version has are left out
        constexpr std::uint32_t kUnused = ~0u;
        std::vector<std::uint32_t> places(vertices_.size(), kUnused);
        std::vector<Bound> used;
        for (std::uint32_t &index : *coarse) {
            if (places[index] == kUnused) {
                places[index] = static_cast<std::uint32_t>(used.size());
                used.push_back(vertices_[index]);
            }
            index = places[index];
        }
        vertices_ = std::move(used);
    }
    bones_ = h.boneCount;
    poses_.resize(std::size_t{h.poseCount} * bones_);
    for (Bone &bone : poses_) {
        float x = in.sign(), y = in.sign(), z = in.sign(), w = in.sign();
        const float scale = 1.f / std::max(std::sqrt(x * x + y * y + z * z + w * w), 1e-6f);
        x *= scale, y *= scale, z *= scale, w *= scale;
        bone.shift = {h.shiftLow[0] + in.share() * h.shiftSize[0], h.shiftLow[1] + in.share() * h.shiftSize[1],
                      h.shiftLow[2] + in.share() * h.shiftSize[2]};
        const Vec3 s = Vec3{in.share(), in.share(), in.share()} * 4.f;
        bone.x = {(1 - 2 * (y * y + z * z)) * s.x, 2 * (x * y - w * z) * s.y, 2 * (x * z + w * y) * s.z};
        bone.y = {2 * (x * y + w * z) * s.x, (1 - 2 * (x * x + z * z)) * s.y, 2 * (y * z - w * x) * s.z};
        bone.z = {2 * (x * z - w * y) * s.x, 2 * (y * z + w * x) * s.y, (1 - 2 * (x * x + y * y)) * s.z};
    }

    // ---- Skin ----
    std::array<Picture, 4> pictures;
    parallelFor(pictures.size(), [&](std::size_t i) {
        if (!h.imageBytes[i] || (i == 3 && !uniform))
            return;
        std::size_t at = sizeof h + std::size_t{h.packedBytes};
        for (std::size_t k = 0; k < i; ++k)
            at += h.imageBytes[k];
        int width = 0, height = 0, channels = 0;
        pictures[i].texels.reset(stbi_load_from_memory(file.data() + at, static_cast<int>(h.imageBytes[i]), &width,
                                                       &height, &channels, i == 3 ? 1 : 3));
        if (width != static_cast<int>(h.side) || height != width)
            pictures[i].texels.reset();
    });
    if (!pictures[0].texels || !pictures[1].texels || !pictures[2].texels)
        throw std::runtime_error(std::format("{} has a damaged skin", name));
    side_ = h.side;
    const std::size_t texels = std::size_t{side_} * side_;
    colour_.resize(mipOffset(side_, static_cast<unsigned>(std::bit_width(side_)) - 1) + 1);
    surface_.resize(colour_.size());
    parallelFor(side_, [&](std::size_t row) {
        for (std::size_t i = row * side_; i < (row + 1) * side_; ++i) {
            const stbi_uc *c = pictures[0].texels.get() + i * 3, *s = pictures[1].texels.get() + i * 3,
                          *e = pictures[2].texels.get() + i * 3;
            std::array<std::uint32_t, 3> rgb{c[0], c[1], c[2]};
            if (const stbi_uc *mask = pictures[3].texels.get(); mask && mask[i] > 6) {
                const float light = std::clamp(
                    (.299f * float(rgb[0]) + .587f * float(rgb[1]) + .114f * float(rgb[2])) / 170.f, .12f, 1.45f);
                for (std::size_t k = 0; k < 3; ++k)
                    rgb[k] = static_cast<std::uint32_t>(std::clamp(
                        std::lerp(float(rgb[k]), float((*uniform)[k]) * light, float(mask[i]) / 255.f), 0.f, 255.f));
            }
            // Compression leaves faint noise where nothing glows.
            const auto glow = static_cast<std::uint32_t>(std::clamp((int(e[2]) - 24) * 8 / 216, 0, 7));
            colour_[i] = rgb[0] | rgb[1] << 8 | rgb[2] << 16 | (std::uint32_t{e[1]} >> 3 | glow << 5) << 24;
            surface_[i] =
                std::uint32_t{s[0]} | std::uint32_t{s[1]} << 8 | std::uint32_t{s[2]} << 16 | std::uint32_t{e[0]} << 24;
        }
    });
    addMipLevels();
    if (light) { // the largest level is left out
        const auto dropped = static_cast<std::ptrdiff_t>(texels);
        colour_.erase(colour_.begin(), colour_.begin() + dropped);
        surface_.erase(surface_.begin(), surface_.begin() + dropped);
        side_ /= 2;
    }
}

void CharacterModel::addMipLevels() {
    std::array<float, 256> linear;
    for (std::size_t i = 0; i < linear.size(); ++i)
        linear[i] = std::pow(static_cast<float>(i) / 255.f, 2.2f);
    std::array<std::uint8_t, 1025> encoded; // by the square root of the light, which spreads the dark shades
    for (std::size_t i = 0; i < encoded.size(); ++i)
        encoded[i] = static_cast<std::uint8_t>(std::pow(static_cast<float>(i) / 1024.f, 2.f / 2.2f) * 255.f + .5f);
    for (unsigned level = 1; side_ >> level; ++level) {
        const std::size_t from = mipOffset(side_, level - 1), to = mipOffset(side_, level), size = side_ >> level;
        parallelFor(
            size,
            [&](std::size_t y) {
                for (std::size_t x = 0; x < size; ++x) {
                    float r = 0, g = 0, b = 0, metal = 0, rough = 0;
                    std::uint32_t open = 0, glow = 0;
                    Vec3 normal{};
                    for (std::size_t k = 0; k < 4; ++k) {
                        const std::size_t at = from + (y * 2 + (k >> 1)) * size * 2 + x * 2 + (k & 1);
                        const std::uint32_t c = colour_[at], s = surface_[at];
                        r += linear[c & 255u], g += linear[c >> 8 & 255u], b += linear[c >> 16 & 255u];
                        open += c >> 24 & 31u, glow += c >> 29;
                        const float nx = float(s & 255u) / 127.5f - 1.f, ny = float(s >> 8 & 255u) / 127.5f - 1.f;
                        normal = normal + Vec3{nx, ny, std::sqrt(std::max(0.f, 1.f - nx * nx - ny * ny))};
                        const float a = float(s >> 16 & 255u) / 255.f;
                        rough += a * a * a * a, metal += float(s >> 24);
                    }
                    const auto encode = [&](float v) {
                        return std::uint32_t{encoded[static_cast<std::size_t>(std::sqrt(v * .25f) * 1024.f + .5f)]};
                    };
                    colour_[to + y * size + x] =
                        encode(r) | encode(g) << 8 | encode(b) << 16 | ((open + 2) / 4 | (glow + 2) / 4 << 5) << 24;
                    // Relief too fine for this level roughens it, or distant armour would sparkle.
                    const float spread = length(normal) * .25f, bumps = (1.f - spread) / std::max(spread, .2f);
                    const float blurred =
                        std::sqrt(std::sqrt(std::min(1.f, rough * .25f + std::min(.35f, 1.6f * bumps))));
                    normal = normalize(normal);
                    const auto pack = [](float v) {
                        return static_cast<std::uint32_t>(std::clamp(v, 0.f, 1.f) * 255.f + .5f);
                    };
                    surface_[to + y * size + x] = pack(normal.x * .5f + .5f) | pack(normal.y * .5f + .5f) << 8 |
                                                  pack(blurred) << 16 |
                                                  static_cast<std::uint32_t>(metal * .25f + .5f) << 24;
                }
            },
            size < 128 ? 1u : 0u);
    }
}

Mesh CharacterModel::pose(std::size_t step) const {
    Mesh mesh;
    mesh.shared = triangles_;
    mesh.vertices.resize(vertices_.size());
    const Bone *bones = &poses_.at(step * bones_);
    for (std::size_t i = 0; i < vertices_.size(); ++i) {
        const Bound &v = vertices_[i];
        Vec3 position{}, normal{};
        for (std::size_t k = 0; k < 4 && v.weight[k] > 0; ++k) {
            const Bone &b = bones[v.bone[k]];
            position = position +
                       (Vec3{dot(b.x, v.position), dot(b.y, v.position), dot(b.z, v.position)} + b.shift) * v.weight[k];
            normal = normal + Vec3{dot(b.x, v.normal), dot(b.y, v.normal), dot(b.z, v.normal)} * v.weight[k];
        }
        mesh.vertices[i] = {position, normalize(normal), v.u, v.v};
    }
    return mesh;
}
