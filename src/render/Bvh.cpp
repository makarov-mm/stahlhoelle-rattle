#include "render/Bvh.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace {

constexpr float kBoundsPad = 1e-4f;
constexpr int kSahBins = 8;
constexpr std::uint32_t kMaxTrisPerLeaf = 4;
// Below this depth splits are balanced, so no tree can outgrow the fixed traversal stacks of shaders/bvh.comp.
constexpr int kSahDepthLimit = 18;

struct Aabb {
    Vec3 lo{std::numeric_limits<float>::max(), std::numeric_limits<float>::max(), std::numeric_limits<float>::max()};
    Vec3 hi{std::numeric_limits<float>::lowest(), std::numeric_limits<float>::lowest(),
            std::numeric_limits<float>::lowest()};

    void grow(Vec3 p) {
        lo = {std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z)};
        hi = {std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z)};
    }

    void grow(const Aabb &other) {
        lo = {std::min(lo.x, other.lo.x), std::min(lo.y, other.lo.y), std::min(lo.z, other.lo.z)};
        hi = {std::max(hi.x, other.hi.x), std::max(hi.y, other.hi.y), std::max(hi.z, other.hi.z)};
    }

    [[nodiscard]] float area() const {
        const Vec3 d{std::max(0.f, hi.x - lo.x), std::max(0.f, hi.y - lo.y), std::max(0.f, hi.z - lo.z)};
        return 2.f * (d.x * d.y + d.y * d.z + d.z * d.x);
    }

    [[nodiscard]] Aabb padded() const {
        return {lo - Vec3{kBoundsPad, kBoundsPad, kBoundsPad}, hi + Vec3{kBoundsPad, kBoundsPad, kBoundsPad}};
    }
};

float axisValue(Vec3 v, int axis) { return axis == 0 ? v.x : axis == 1 ? v.y : v.z; }

struct BuildItem {
    Aabb bounds;
    Vec3 centroid{};
    std::uint32_t index = 0;
};

// Recursively builds a binary SAH BVH where every internal node stores its two children at `left` and `left + 1`.
void subdivide(std::vector<gpu::BvhNode> &nodes, std::span<BuildItem> items, std::uint32_t nodeIdx,
               std::uint32_t firstOffset, std::uint32_t leafLimit, int depth, int &maxDepth) {
    maxDepth = std::max(maxDepth, depth);
    Aabb nodeBounds;
    Aabb centroidBounds;
    for (const BuildItem &it : items) {
        nodeBounds.grow(it.bounds);
        centroidBounds.grow(it.centroid);
    }
    const Aabb padded = nodeBounds.padded();

    const auto makeLeaf = [&] {
        nodes[nodeIdx] = {
            .loX = padded.lo.x,
            .loY = padded.lo.y,
            .loZ = padded.lo.z,
            .leftOrFirst = firstOffset,
            .hiX = padded.hi.x,
            .hiY = padded.hi.y,
            .hiZ = padded.hi.z,
            .primCount = static_cast<std::uint32_t>(items.size()),
        };
    };

    if (items.size() <= leafLimit) {
        makeLeaf();
        return;
    }

    int bestAxis = -1;
    int bestSplit = -1;
    float bestCost = static_cast<float>(items.size()) * std::max(nodeBounds.area(), 1e-8f);

    for (int axis = 0; axis < 3 && depth < kSahDepthLimit; ++axis) {
        const float cMin = axisValue(centroidBounds.lo, axis);
        const float cMax = axisValue(centroidBounds.hi, axis);
        if (cMax - cMin < 1e-5f)
            continue;

        struct Bin {
            Aabb bounds;
            std::uint32_t count = 0;
        };
        std::array<Bin, kSahBins> bins{};
        const float scale = static_cast<float>(kSahBins) / (cMax - cMin);
        for (const BuildItem &it : items) {
            const int b = std::clamp(static_cast<int>((axisValue(it.centroid, axis) - cMin) * scale), 0, kSahBins - 1);
            bins[b].bounds.grow(it.bounds);
            ++bins[b].count;
        }

        std::array<float, kSahBins - 1> leftArea{}, rightArea{};
        std::array<std::uint32_t, kSahBins - 1> leftCount{}, rightCount{};
        Aabb leftBox, rightBox;
        std::uint32_t lSum = 0, rSum = 0;
        for (int i = 0; i < kSahBins - 1; ++i) {
            lSum += bins[i].count;
            leftCount[i] = lSum;
            if (bins[i].count > 0)
                leftBox.grow(bins[i].bounds);
            leftArea[i] = lSum > 0 ? leftBox.area() : 0.f;

            const int r = kSahBins - 1 - i;
            rSum += bins[r].count;
            rightCount[r - 1] = rSum;
            if (bins[r].count > 0)
                rightBox.grow(bins[r].bounds);
            rightArea[r - 1] = rSum > 0 ? rightBox.area() : 0.f;
        }

        const float parentArea = std::max(nodeBounds.area(), 1e-8f);
        for (int i = 0; i < kSahBins - 1; ++i) {
            if (leftCount[i] == 0 || rightCount[i] == 0)
                continue;
            const float cost =
                .5f * parentArea + static_cast<float>(leftCount[i]) * leftArea[i] +
                static_cast<float>(rightCount[i]) * rightArea[i];
            if (cost < bestCost) {
                bestCost = cost;
                bestAxis = axis;
                bestSplit = i;
            }
        }
    }

    std::size_t mid = items.size() / 2;
    if (bestAxis >= 0) {
        const float cMin = axisValue(centroidBounds.lo, bestAxis);
        const float cMax = axisValue(centroidBounds.hi, bestAxis);
        const float scale = static_cast<float>(kSahBins) / (cMax - cMin);
        const auto pivot = std::partition(items.begin(), items.end(), [&](const BuildItem &it) {
            const int b =
                std::clamp(static_cast<int>((axisValue(it.centroid, bestAxis) - cMin) * scale), 0, kSahBins - 1);
            return b <= bestSplit;
        });
        mid = static_cast<std::size_t>(pivot - items.begin());
        if (mid == 0 || mid == items.size()) {
            mid = items.size() / 2;
            std::nth_element(items.begin(), items.begin() + static_cast<std::ptrdiff_t>(mid), items.end(),
                             [&](const BuildItem &a, const BuildItem &b) {
                                 return axisValue(a.centroid, bestAxis) < axisValue(b.centroid, bestAxis);
                             });
        }
    } else if (items.size() > leafLimit) {
        const Vec3 span = centroidBounds.hi - centroidBounds.lo;
        const int axis = (span.x >= span.y && span.x >= span.z) ? 0 : (span.y >= span.z ? 1 : 2);
        std::nth_element(items.begin(), items.begin() + static_cast<std::ptrdiff_t>(mid), items.end(),
                         [&](const BuildItem &a, const BuildItem &b) {
                             return axisValue(a.centroid, axis) < axisValue(b.centroid, axis);
                         });
    }

    const auto leftChild = static_cast<std::uint32_t>(nodes.size());
    nodes.emplace_back();
    nodes.emplace_back();
    nodes[nodeIdx] = {
        .loX = padded.lo.x,
        .loY = padded.lo.y,
        .loZ = padded.lo.z,
        .leftOrFirst = leftChild,
        .hiX = padded.hi.x,
        .hiY = padded.hi.y,
        .hiZ = padded.hi.z,
        .primCount = 0u,
    };
    subdivide(nodes, items.first(mid), leftChild, firstOffset, leafLimit, depth + 1, maxDepth);
    subdivide(nodes, items.subspan(mid), leftChild + 1, firstOffset + static_cast<std::uint32_t>(mid), leafLimit,
              depth + 1, maxDepth);
}

bool invertAffine3x4(const float (&m)[3][4], gpu::vec4 &r0, gpu::vec4 &r1, gpu::vec4 &r2) {
    const float a00 = m[0][0], a01 = m[0][1], a02 = m[0][2];
    const float a10 = m[1][0], a11 = m[1][1], a12 = m[1][2];
    const float a20 = m[2][0], a21 = m[2][1], a22 = m[2][2];

    const float c00 = a11 * a22 - a12 * a21;
    const float c01 = a02 * a21 - a01 * a22;
    const float c02 = a01 * a12 - a02 * a11;
    const float det = a00 * c00 + a10 * c01 + a20 * c02;
    if (!std::isfinite(det) || std::abs(det) < 1e-12f)
        return false;

    const float invDet = 1.f / det;
    const float i00 = c00 * invDet, i01 = c01 * invDet, i02 = c02 * invDet;
    const float i10 = (a12 * a20 - a10 * a22) * invDet;
    const float i11 = (a00 * a22 - a02 * a20) * invDet;
    const float i12 = (a02 * a10 - a00 * a12) * invDet;
    const float i20 = (a10 * a21 - a11 * a20) * invDet;
    const float i21 = (a01 * a20 - a00 * a21) * invDet;
    const float i22 = (a00 * a11 - a01 * a10) * invDet;

    const float tx = m[0][3], ty = m[1][3], tz = m[2][3];
    r0 = {i00, i01, i02, -(i00 * tx + i01 * ty + i02 * tz)};
    r1 = {i10, i11, i12, -(i10 * tx + i11 * ty + i12 * tz)};
    r2 = {i20, i21, i22, -(i20 * tx + i21 * ty + i22 * tz)};
    return true;
}

Vec3 safeInvDir(Vec3 d) {
    constexpr float huge = 1e30f;
    const auto inv = [](float v) { return std::abs(v) > 1e-8f ? 1.f / v : (v >= 0.f ? huge : -huge); };
    return {inv(d.x), inv(d.y), inv(d.z)};
}

float hitAabb(const gpu::BvhNode &node, Vec3 o, Vec3 invD, float tMin, float tMax) {
    const float tx0 = (node.loX - o.x) * invD.x, tx1 = (node.hiX - o.x) * invD.x;
    const float ty0 = (node.loY - o.y) * invD.y, ty1 = (node.hiY - o.y) * invD.y;
    const float tz0 = (node.loZ - o.z) * invD.z, tz1 = (node.hiZ - o.z) * invD.z;
    const float enter = std::max({tMin, std::min(tx0, tx1), std::min(ty0, ty1), std::min(tz0, tz1)});
    const float exit = std::min({tMax, std::max(tx0, tx1), std::max(ty0, ty1), std::max(tz0, tz1)});
    return enter <= exit ? enter : -1.f;
}

} // namespace

BvhScene::BvhScene(std::span<const SharedMesh> meshes) {
    static_assert(sizeof(gpu::BvhNode) == 32);
    static_assert(sizeof(gpu::BvhTri) == 48);
    static_assert(sizeof(gpu::BvhInstance) == 112);

    std::size_t indexCount = 0;
    for (const auto &mesh : meshes)
        indexCount += mesh->triangles().size();
    meshes_.resize(meshes.size());
    blasNodes_.reserve(indexCount / 2 + 64);
    triangles_.reserve(indexCount / 3);

    std::vector<BuildItem> items;
    std::vector<gpu::BvhTri> rawTris;

    for (std::size_t m = 0; m < meshes.size(); ++m) {
        const Mesh &mesh = *meshes[m];
        const auto &triangles = mesh.triangles();
        const auto triCount = static_cast<std::uint32_t>(triangles.size() / 3);
        if (triCount == 0)
            continue;

        items.clear();
        rawTris.clear();
        items.reserve(triCount);
        rawTris.reserve(triCount);

        Aabb meshBox;
        for (std::uint32_t t = 0; t < triCount; ++t) {
            const std::uint32_t base = 3u * t;
            const Vec3 p0 = mesh.vertices[triangles[base]].position;
            const Vec3 p1 = mesh.vertices[triangles[base + 1]].position;
            const Vec3 p2 = mesh.vertices[triangles[base + 2]].position;

            Aabb triBox;
            triBox.grow(p0);
            triBox.grow(p1);
            triBox.grow(p2);
            meshBox.grow(triBox);

            items.push_back({
                .bounds = triBox,
                .centroid = (p0 + p1 + p2) * (1.f / 3.f),
                .index = t,
            });
            const Vec3 e1 = p1 - p0, e2 = p2 - p0;
            rawTris.push_back({
                .v0x = p0.x,
                .v0y = p0.y,
                .v0z = p0.z,
                .primId = t,
                .e1 = {e1.x, e1.y, e1.z, 0.f},
                .e2 = {e2.x, e2.y, e2.z, 0.f},
            });
        }

        const auto root = static_cast<std::uint32_t>(blasNodes_.size());
        blasNodes_.emplace_back();
        const auto firstTri = static_cast<std::uint32_t>(triangles_.size());
        subdivide(blasNodes_, items, root, firstTri, kMaxTrisPerLeaf, 0, blasMaxDepth_);

        for (const BuildItem &it : items)
            triangles_.push_back(rawTris[it.index]);

        meshes_[m] = {.lo = meshBox.lo, .hi = meshBox.hi, .root = root, .valid = true};
    }

    if (blasNodes_.size() >= 0x7FFFFFFFu || triangles_.size() >= 0x7FFFFFFFu)
        throw std::runtime_error("BVH exceeds 32-bit index range");
}

BvhFrameTlas BvhScene::buildTlas(const Scene &scene, std::span<const InstancePose> poses) const {
    BvhFrameTlas out;
    if (poses.empty())
        return out;

    std::vector<BuildItem> items;
    std::vector<gpu::BvhInstance> rawInstances;
    items.reserve(poses.size());
    rawInstances.reserve(poses.size());

    for (const InstancePose &pose : poses) {
        const Instance &part = scene.instances[pose.index];
        if (part.mesh >= meshes_.size() || !meshes_[part.mesh].valid)
            continue;
        gpu::BvhInstance gpuInst{};
        if (!invertAffine3x4(pose.transform.matrix, gpuInst.worldToObj0, gpuInst.worldToObj1, gpuInst.worldToObj2))
            continue;

        const auto &m = pose.transform.matrix;
        gpuInst.objToWorld0 = {m[0][0], m[0][1], m[0][2], m[0][3]};
        gpuInst.objToWorld1 = {m[1][0], m[1][1], m[1][2], m[1][3]};
        gpuInst.objToWorld2 = {m[2][0], m[2][1], m[2][2], m[2][3]};
        gpuInst.info = {meshes_[part.mesh].root, pose.index, part.mask, 0u};

        const MeshBounds &mb = meshes_[part.mesh];
        Aabb worldBox;
        for (int corner = 0; corner < 8; ++corner) {
            const Vec3 local{
                (corner & 1) ? mb.hi.x : mb.lo.x,
                (corner & 2) ? mb.hi.y : mb.lo.y,
                (corner & 4) ? mb.hi.z : mb.lo.z,
            };
            const Vec3 world{
                m[0][0] * local.x + m[0][1] * local.y + m[0][2] * local.z + m[0][3],
                m[1][0] * local.x + m[1][1] * local.y + m[1][2] * local.z + m[1][3],
                m[2][0] * local.x + m[2][1] * local.y + m[2][2] * local.z + m[2][3],
            };
            worldBox.grow(world);
        }

        items.push_back({
            .bounds = worldBox,
            .centroid = (worldBox.lo + worldBox.hi) * .5f,
            .index = static_cast<std::uint32_t>(rawInstances.size()),
        });
        rawInstances.push_back(gpuInst);
    }

    if (items.empty())
        return out;

    out.nodes.reserve(items.size() * 2);
    out.nodes.emplace_back();
    subdivide(out.nodes, items, 0u, 0u, 2u, 0, out.maxDepth);

    const auto baseOffset = static_cast<std::uint32_t>(blasNodes_.size());
    for (gpu::BvhNode &node : out.nodes) {
        if (node.primCount == 0u)
            node.leftOrFirst += baseOffset;
    }

    out.instances.reserve(items.size());
    for (const BuildItem &it : items)
        out.instances.push_back(rawInstances[it.index]);

    out.root = baseOffset;
    return out;
}

BvhTraceHit BvhScene::traceClosest(const BvhFrameTlas &tlas, Vec3 origin, Vec3 direction, std::uint32_t mask,
                                   float tMin, float tMax) const {
    BvhTraceHit best;
    if (tlas.root == gpu::kInvalidBvhIndex)
        return best;

    const auto nodeAt = [&](std::uint32_t idx) -> const gpu::BvhNode & {
        return idx < blasNodes_.size() ? blasNodes_[idx] : tlas.nodes[idx - blasNodes_.size()];
    };

    float closestT = tMax;
    const Vec3 worldInvD = safeInvDir(direction);
    std::array<std::uint32_t, gpu::kBvhStackSize> tlasStack{};
    int tlasTop = 0;
    std::uint32_t tlasCur = tlas.root;
    if (hitAabb(nodeAt(tlasCur), origin, worldInvD, tMin, closestT) < 0.f)
        return best;

    for (;;) {
        const gpu::BvhNode &tnode = nodeAt(tlasCur);
        const std::uint32_t tCount = tnode.primCount;
        if (tCount > 0u) {
            const std::uint32_t firstInst = tnode.leftOrFirst;
            for (std::uint32_t k = 0; k < tCount; ++k) {
                const gpu::BvhInstance &inst = tlas.instances[firstInst + k];
                if ((inst.info.z & mask) == 0u)
                    continue;
                const Vec3 oObj{
                    inst.worldToObj0.x * origin.x + inst.worldToObj0.y * origin.y + inst.worldToObj0.z * origin.z +
                        inst.worldToObj0.w,
                    inst.worldToObj1.x * origin.x + inst.worldToObj1.y * origin.y + inst.worldToObj1.z * origin.z +
                        inst.worldToObj1.w,
                    inst.worldToObj2.x * origin.x + inst.worldToObj2.y * origin.y + inst.worldToObj2.z * origin.z +
                        inst.worldToObj2.w,
                };
                const Vec3 dObj{
                    inst.worldToObj0.x * direction.x + inst.worldToObj0.y * direction.y +
                        inst.worldToObj0.z * direction.z,
                    inst.worldToObj1.x * direction.x + inst.worldToObj1.y * direction.y +
                        inst.worldToObj1.z * direction.z,
                    inst.worldToObj2.x * direction.x + inst.worldToObj2.y * direction.y +
                        inst.worldToObj2.z * direction.z,
                };
                const Vec3 objInvD = safeInvDir(dObj);
                std::uint32_t bCur = inst.info.x;
                if (hitAabb(blasNodes_[bCur], oObj, objInvD, tMin, closestT) < 0.f)
                    continue;

                std::array<std::uint32_t, gpu::kBvhStackSize> blasStack{};
                int blasTop = 0;
                for (;;) {
                    const gpu::BvhNode &bnode = blasNodes_[bCur];
                    const std::uint32_t bCount = bnode.primCount;
                    if (bCount > 0u) {
                        const std::uint32_t firstTri = bnode.leftOrFirst;
                        for (std::uint32_t j = 0; j < bCount; ++j) {
                            const gpu::BvhTri &tri = triangles_[firstTri + j];
                            const Vec3 v0{tri.v0x, tri.v0y, tri.v0z};
                            const Vec3 e1{tri.e1.x, tri.e1.y, tri.e1.z};
                            const Vec3 e2{tri.e2.x, tri.e2.y, tri.e2.z};
                            const Vec3 h = cross(dObj, e2);
                            const float det = dot(e1, h);
                            if (std::abs(det) < 1e-8f)
                                continue;
                            const float invDet = 1.f / det;
                            const Vec3 s = oObj - v0;
                            const float u = dot(s, h) * invDet;
                            if (u < 0.f || u > 1.f)
                                continue;
                            const Vec3 q = cross(s, e1);
                            const float v = dot(dObj, q) * invDet;
                            if (v < 0.f || u + v > 1.f)
                                continue;
                            const float t = dot(e2, q) * invDet;
                            if (t >= tMin && t < closestT) {
                                closestT = t;
                                best = {
                                    .t = t,
                                    .instanceCustomIndex = inst.info.y,
                                    .primitiveId = tri.primId,
                                    .u = u,
                                    .v = v,
                                };
                            }
                        }
                    } else {
                        const std::uint32_t left = bnode.leftOrFirst;
                        const auto right = left + 1u;
                        const float tL = hitAabb(blasNodes_[left], oObj, objInvD, tMin, closestT);
                        const float tR = hitAabb(blasNodes_[right], oObj, objInvD, tMin, closestT);
                        if (tL >= 0.f && tR >= 0.f) {
                            const bool leftFirst = tL <= tR;
                            if (blasTop < static_cast<int>(blasStack.size()))
                                blasStack[blasTop++] = leftFirst ? right : left;
                            bCur = leftFirst ? left : right;
                            continue;
                        }
                        if (tL >= 0.f || tR >= 0.f) {
                            bCur = tL >= 0.f ? left : right;
                            continue;
                        }
                    }
                    if (blasTop == 0)
                        break;
                    bCur = blasStack[--blasTop];
                    if (hitAabb(blasNodes_[bCur], oObj, objInvD, tMin, closestT) < 0.f) {
                        while (blasTop > 0) {
                            bCur = blasStack[--blasTop];
                            if (hitAabb(blasNodes_[bCur], oObj, objInvD, tMin, closestT) >= 0.f)
                                goto nextBlas;
                        }
                        break;
                    }
                nextBlas:;
                }
            }
        } else {
            const std::uint32_t left = tnode.leftOrFirst;
            const auto right = left + 1u;
            const float tL = hitAabb(nodeAt(left), origin, worldInvD, tMin, closestT);
            const float tR = hitAabb(nodeAt(right), origin, worldInvD, tMin, closestT);
            if (tL >= 0.f && tR >= 0.f) {
                const bool leftFirst = tL <= tR;
                if (tlasTop < static_cast<int>(tlasStack.size()))
                    tlasStack[tlasTop++] = leftFirst ? right : left;
                tlasCur = leftFirst ? left : right;
                continue;
            }
            if (tL >= 0.f || tR >= 0.f) {
                tlasCur = tL >= 0.f ? left : right;
                continue;
            }
        }
        if (tlasTop == 0)
            break;
        tlasCur = tlasStack[--tlasTop];
        if (hitAabb(nodeAt(tlasCur), origin, worldInvD, tMin, closestT) < 0.f) {
            while (tlasTop > 0) {
                tlasCur = tlasStack[--tlasTop];
                if (hitAabb(nodeAt(tlasCur), origin, worldInvD, tMin, closestT) >= 0.f)
                    goto nextTlas;
            }
            break;
        }
    nextTlas:;
    }
    return best;
}

bool BvhScene::visible(const BvhFrameTlas &tlas, Vec3 origin, Vec3 direction, float distance, std::uint32_t mask,
                       float tMin) const {
    if (tlas.root == gpu::kInvalidBvhIndex)
        return true;
    const float tMax = std::max(tMin, distance - .02f);
    const auto nodeAt = [&](std::uint32_t idx) -> const gpu::BvhNode & {
        return idx < blasNodes_.size() ? blasNodes_[idx] : tlas.nodes[idx - blasNodes_.size()];
    };

    const Vec3 worldInvD = safeInvDir(direction);
    std::array<std::uint32_t, gpu::kBvhStackSize> tlasStack{};
    int tlasTop = 0;
    std::uint32_t tlasCur = tlas.root;
    if (hitAabb(nodeAt(tlasCur), origin, worldInvD, tMin, tMax) < 0.f)
        return true;

    for (;;) {
        const gpu::BvhNode &tnode = nodeAt(tlasCur);
        const std::uint32_t tCount = tnode.primCount;
        if (tCount > 0u) {
            const std::uint32_t firstInst = tnode.leftOrFirst;
            for (std::uint32_t k = 0; k < tCount; ++k) {
                const gpu::BvhInstance &inst = tlas.instances[firstInst + k];
                if ((inst.info.z & mask) == 0u)
                    continue;
                const Vec3 oObj{
                    inst.worldToObj0.x * origin.x + inst.worldToObj0.y * origin.y + inst.worldToObj0.z * origin.z +
                        inst.worldToObj0.w,
                    inst.worldToObj1.x * origin.x + inst.worldToObj1.y * origin.y + inst.worldToObj1.z * origin.z +
                        inst.worldToObj1.w,
                    inst.worldToObj2.x * origin.x + inst.worldToObj2.y * origin.y + inst.worldToObj2.z * origin.z +
                        inst.worldToObj2.w,
                };
                const Vec3 dObj{
                    inst.worldToObj0.x * direction.x + inst.worldToObj0.y * direction.y +
                        inst.worldToObj0.z * direction.z,
                    inst.worldToObj1.x * direction.x + inst.worldToObj1.y * direction.y +
                        inst.worldToObj1.z * direction.z,
                    inst.worldToObj2.x * direction.x + inst.worldToObj2.y * direction.y +
                        inst.worldToObj2.z * direction.z,
                };
                const Vec3 objInvD = safeInvDir(dObj);
                std::uint32_t bCur = inst.info.x;
                if (hitAabb(blasNodes_[bCur], oObj, objInvD, tMin, tMax) < 0.f)
                    continue;

                std::array<std::uint32_t, gpu::kBvhStackSize> blasStack{};
                int blasTop = 0;
                for (;;) {
                    const gpu::BvhNode &bnode = blasNodes_[bCur];
                    const std::uint32_t bCount = bnode.primCount;
                    if (bCount > 0u) {
                        const std::uint32_t firstTri = bnode.leftOrFirst;
                        for (std::uint32_t j = 0; j < bCount; ++j) {
                            const gpu::BvhTri &tri = triangles_[firstTri + j];
                            const Vec3 v0{tri.v0x, tri.v0y, tri.v0z};
                            const Vec3 e1{tri.e1.x, tri.e1.y, tri.e1.z};
                            const Vec3 e2{tri.e2.x, tri.e2.y, tri.e2.z};
                            const Vec3 h = cross(dObj, e2);
                            const float det = dot(e1, h);
                            if (std::abs(det) < 1e-8f)
                                continue;
                            const float invDet = 1.f / det;
                            const Vec3 s = oObj - v0;
                            const float u = dot(s, h) * invDet;
                            if (u < 0.f || u > 1.f)
                                continue;
                            const Vec3 q = cross(s, e1);
                            const float v = dot(dObj, q) * invDet;
                            if (v < 0.f || u + v > 1.f)
                                continue;
                            const float t = dot(e2, q) * invDet;
                            if (t >= tMin && t <= tMax)
                                return false;
                        }
                    } else {
                        const std::uint32_t left = bnode.leftOrFirst;
                        const auto right = left + 1u;
                        const float tL = hitAabb(blasNodes_[left], oObj, objInvD, tMin, tMax);
                        const float tR = hitAabb(blasNodes_[right], oObj, objInvD, tMin, tMax);
                        if (tL >= 0.f && tR >= 0.f) {
                            const bool leftFirst = tL <= tR;
                            if (blasTop < static_cast<int>(blasStack.size()))
                                blasStack[blasTop++] = leftFirst ? right : left;
                            bCur = leftFirst ? left : right;
                            continue;
                        }
                        if (tL >= 0.f || tR >= 0.f) {
                            bCur = tL >= 0.f ? left : right;
                            continue;
                        }
                    }
                    if (blasTop == 0)
                        break;
                    bCur = blasStack[--blasTop];
                }
            }
        } else {
            const std::uint32_t left = tnode.leftOrFirst;
            const auto right = left + 1u;
            const float tL = hitAabb(nodeAt(left), origin, worldInvD, tMin, tMax);
            const float tR = hitAabb(nodeAt(right), origin, worldInvD, tMin, tMax);
            if (tL >= 0.f && tR >= 0.f) {
                const bool leftFirst = tL <= tR;
                if (tlasTop < static_cast<int>(tlasStack.size()))
                    tlasStack[tlasTop++] = leftFirst ? right : left;
                tlasCur = leftFirst ? left : right;
                continue;
            }
            if (tL >= 0.f || tR >= 0.f) {
                tlasCur = tL >= 0.f ? left : right;
                continue;
            }
        }
        if (tlasTop == 0)
            break;
        tlasCur = tlasStack[--tlasTop];
    }
    return true;
}
