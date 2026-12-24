#include "assets/SceneryModels.h"
#include "assets/AssetCache.h"
#include "assets/CharacterModel.h"
#include "assets/Lz4.h"
#include "shaders/shared.h"
#include "world/Scene.h"

#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

constexpr std::uint32_t kMaxVertices = 262'144;
constexpr std::uint32_t kMaxIndices = 1'048'576;
constexpr std::uint32_t kMaxSkinDim = 2048;
constexpr std::uint32_t kMaxCompressedBytes = 32 * 1024 * 1024;

struct Header {
    char magic[4];
    std::uint32_t vertexCount;
    std::uint32_t indexCount;
    std::uint32_t skinWidth;
    std::uint32_t skinHeight;
    float minX, minY, minZ;
    float extX, extY, extZ;
    std::uint32_t compressedBytes;
};
static_assert(sizeof(Header) == 48);

std::uint16_t readU16(const std::uint8_t *p) {
    return static_cast<std::uint16_t>(p[0]) | static_cast<std::uint16_t>(static_cast<std::uint16_t>(p[1]) << 8);
}

std::int16_t readI16(const std::uint8_t *p) { return static_cast<std::int16_t>(readU16(p)); }

std::uint32_t readU32(const std::uint8_t *p) {
    return static_cast<std::uint32_t>(p[0]) | (static_cast<std::uint32_t>(p[1]) << 8) |
           (static_cast<std::uint32_t>(p[2]) << 16) | (static_cast<std::uint32_t>(p[3]) << 24);
}

AssetCache::SceneryModel loadSceneryFile(const std::filesystem::path &path, bool light) {
    std::ifstream file(path, std::ios::binary);
    if (!file)
        throw std::runtime_error("Cannot open scenery model " + path.filename().string());

    Header h{};
    if (file.read(h.magic, sizeof h.magic) && std::memcmp(h.magic, "SMD3", 4) == 0) { // a character on display
        std::vector<std::uint8_t> bytes(static_cast<std::size_t>(std::filesystem::file_size(path)));
        if (!file.seekg(0).read(reinterpret_cast<char *>(bytes.data()), static_cast<std::streamsize>(bytes.size())))
            throw std::runtime_error("Cannot read " + path.filename().string());
        CharacterModel body(bytes, path.filename().string(), light);
        auto mesh = std::make_shared<Mesh>(body.pose(0));
        const auto turned = [](Vec3 v) { return Vec3{-v.z, v.y, v.x}; }; // characters look along +X, exhibits along +Z
        for (Vertex &vertex : mesh->vertices)
            vertex.position = turned(vertex.position), vertex.normal = turned(vertex.normal);
        return {std::move(mesh), {body.side(), body.side(), body.takeColour(), body.takeSurface()}};
    }
    if (!file.seekg(0) || !file.read(reinterpret_cast<char *>(&h), sizeof(h)) || std::memcmp(h.magic, "SMD1", 4) != 0)
        throw std::runtime_error("Invalid scenery model header in " + path.filename().string());

    if (h.vertexCount < 3 || h.vertexCount > kMaxVertices || h.indexCount < 3 || h.indexCount > kMaxIndices ||
        h.indexCount % 3 != 0 || !h.skinWidth || h.skinWidth > kMaxSkinDim || !h.skinHeight ||
        h.skinHeight > kMaxSkinDim || !std::isfinite(h.minX) || !std::isfinite(h.minY) || !std::isfinite(h.minZ) ||
        !std::isfinite(h.extX) || !std::isfinite(h.extY) || !std::isfinite(h.extZ) || h.extX < 0.f || h.extY < 0.f ||
        h.extZ < 0.f || h.compressedBytes > kMaxCompressedBytes)
        throw std::runtime_error("Out-of-range scenery model dimensions in " + path.filename().string());

    const bool shortIndices = h.vertexCount <= 65'535u;
    const std::size_t vertexBytes = std::size_t(h.vertexCount) * 16;
    const std::size_t indexBytes = std::size_t(h.indexCount) * (shortIndices ? 2 : 4);
    const std::size_t texelCount = std::size_t(h.skinWidth) * h.skinHeight;
    const std::size_t texelBytes = texelCount * 4;
    const std::size_t payloadBytes = vertexBytes + indexBytes + texelBytes;

    std::vector<std::uint8_t> payload;
    if (h.compressedBytes == 0) {
        payload.resize(payloadBytes);
        if (!file.read(reinterpret_cast<char *>(payload.data()), static_cast<std::streamsize>(payloadBytes)))
            throw std::runtime_error("Truncated scenery model payload in " + path.filename().string());
    } else {
        std::vector<std::uint8_t> compressed(h.compressedBytes);
        if (!file.read(reinterpret_cast<char *>(compressed.data()), static_cast<std::streamsize>(h.compressedBytes)))
            throw std::runtime_error("Truncated compressed scenery model in " + path.filename().string());
        payload = decompressLz4(compressed, payloadBytes, path.filename().string());
    }
    if (file.peek() != std::char_traits<char>::eof())
        throw std::runtime_error("Trailing bytes in scenery model " + path.filename().string());

    auto mesh = std::make_shared<Mesh>();
    mesh->vertices.resize(h.vertexCount);
    const std::uint8_t *vp = payload.data();
    constexpr float kInvU16 = 1.f / 65535.f;
    constexpr float kInvI16 = 1.f / 32767.f;
    for (std::uint32_t i = 0; i < h.vertexCount; ++i, vp += 16) {
        const Vec3 pos{h.minX + h.extX * (float(readU16(vp)) * kInvU16),
                       h.minY + h.extY * (float(readU16(vp + 2)) * kInvU16),
                       h.minZ + h.extZ * (float(readU16(vp + 4)) * kInvU16)};
        const float u = float(readU16(vp + 6)) * kInvU16;
        const float v = float(readU16(vp + 8)) * kInvU16;
        const Vec3 rawN{float(readI16(vp + 10)) * kInvI16, float(readI16(vp + 12)) * kInvI16,
                        float(readI16(vp + 14)) * kInvI16};
        const Vec3 n = dot(rawN, rawN) > 1e-12f ? normalize(rawN) : Vec3{0, 1, 0};
        mesh->vertices[i] = {pos, n, u, v};
    }

    mesh->indices.resize(h.indexCount);
    const std::uint8_t *ip = payload.data() + vertexBytes;
    if (shortIndices) {
        for (std::uint32_t i = 0; i < h.indexCount; ++i, ip += 2) {
            const std::uint32_t idx = readU16(ip);
            if (idx >= h.vertexCount)
                throw std::runtime_error("Out-of-bounds triangle index in " + path.filename().string());
            mesh->indices[i] = idx;
        }
    } else {
        for (std::uint32_t i = 0; i < h.indexCount; ++i, ip += 4) {
            const std::uint32_t idx = readU32(ip);
            if (idx >= h.vertexCount)
                throw std::runtime_error("Out-of-bounds triangle index in " + path.filename().string());
            mesh->indices[i] = idx;
        }
    }

    std::vector<std::uint32_t> texels(texelCount);
    const std::uint8_t *tp = payload.data() + vertexBytes + indexBytes;
    for (std::size_t i = 0; i < texelCount; ++i, tp += 4)
        texels[i] = readU32(tp);

    return {std::move(mesh), {h.skinWidth, h.skinHeight, std::move(texels), {}}};
}

} // namespace

void addSceneryModels(Scene &scene, const std::filesystem::path &assets, bool light, AssetCache &cache) {
    if (scene.sceneryMounts.empty())
        return;

    std::map<std::string, Skin, std::less<>> boundSkins;
    std::map<std::string, std::uint32_t, std::less<>> boundDirectMeshes;

    for (const auto &mount : scene.sceneryMounts) {
        auto it = cache.scenery.find(mount.model);
        if (it == cache.scenery.end()) {
            auto loaded = loadSceneryFile(assets / "models" / (mount.model + ".smdl"), light);
            it = cache.scenery.emplace(mount.model, std::move(loaded)).first;
        }
        const auto &entry = it->second;

        Skin skin{};
        if (auto sit = boundSkins.find(mount.model); sit != boundSkins.end()) {
            skin = sit->second;
        } else {
            skin = entry.skin.append(scene);
            boundSkins.emplace(mount.model, skin);
        }

        std::uint32_t meshId{};
        if (mount.motion == Motion::Decoration) {
            if (auto mit = boundDirectMeshes.find(mount.model); mit != boundDirectMeshes.end()) {
                meshId = mit->second;
            } else {
                meshId = static_cast<std::uint32_t>(scene.meshes.size());
                scene.meshes.push_back(entry.mesh);
                boundDirectMeshes.emplace(mount.model, meshId);
            }
        } else {
            auto transformed = std::make_shared<Mesh>(*entry.mesh);
            for (auto &v : transformed->vertices) {
                v.position = mount.frame.origin + mount.frame.toWorld(v.position);
                v.normal = normalize(mount.frame.toWorld(v.normal));
            }
            meshId = static_cast<std::uint32_t>(scene.meshes.size());
            scene.meshes.push_back(std::move(transformed));
        }

        scene.instances.push_back({.mesh = meshId,
                                   .albedo = mount.albedo,
                                   .reflectivity = .05f,
                                   .material = gpu::kPaint,
                                   .mask = 1,
                                   .motion = mount.motion,
                                   .firstRoom = mount.firstRoom,
                                   .lastRoom = mount.lastRoom,
                                   .motionIndex = mount.motionIndex,
                                   .skin = skin});
    }
}
