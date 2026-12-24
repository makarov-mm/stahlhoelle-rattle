#pragma once
// Two-level Surface Area Heuristic BVH for the compute ray-tracing fallback (and CPU verification).

#include "render/RenderScene.h"
#include "shaders/shared.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

struct BvhTraceHit {
    float t = -1.f;
    std::uint32_t instanceCustomIndex = 0;
    std::uint32_t primitiveId = 0;
    float u = 0.f, v = 0.f;
};

struct BvhFrameTlas {
    std::vector<gpu::BvhNode> nodes;
    std::vector<gpu::BvhInstance> instances;
    std::uint32_t root = gpu::kInvalidBvhIndex; // index in combined node buffer (blasNodes.size() + localRoot)
    int maxDepth = 0;
};

// Reserve room for transient instances and both children of each internal node.
struct TlasCapacity {
    std::size_t instances, nodes;
};

[[nodiscard]] constexpr TlasCapacity tlasCapacity(std::size_t instanceCount) {
    constexpr std::size_t kExtraInstances = 64, kMinInstances = 256;
    const auto instances = std::max(instanceCount + kExtraInstances, kMinInstances);
    return {instances, 2 * instances};
}

class BvhScene {
  public:
    BvhScene() = default;
    explicit BvhScene(std::span<const SharedMesh> meshes);

    [[nodiscard]] const std::vector<gpu::BvhNode> &blasNodes() const { return blasNodes_; }
    [[nodiscard]] const std::vector<gpu::BvhTri> &triangles() const { return triangles_; }
    [[nodiscard]] int blasMaxDepth() const { return blasMaxDepth_; }

    // Builds the per-frame top-level BVH over `poses` (from RenderScene::visibleInstances).
    [[nodiscard]] BvhFrameTlas buildTlas(const Scene &scene, std::span<const InstancePose> poses) const;

    // Reference traversal matching shaders/bvh.comp for automated tests.
    [[nodiscard]] BvhTraceHit traceClosest(const BvhFrameTlas &tlas, Vec3 origin, Vec3 direction, std::uint32_t mask,
                                           float tMin = .002f, float tMax = 140.f) const;
    [[nodiscard]] bool visible(const BvhFrameTlas &tlas, Vec3 origin, Vec3 direction, float distance,
                               std::uint32_t mask = 33u, float tMin = .002f) const;

  private:
    struct MeshBounds {
        Vec3 lo{}, hi{};
        std::uint32_t root = 0;
        bool valid = false;
    };

    std::vector<gpu::BvhNode> blasNodes_;
    std::vector<gpu::BvhTri> triangles_;
    std::vector<MeshBounds> meshes_;
    int blasMaxDepth_ = 0;
};
