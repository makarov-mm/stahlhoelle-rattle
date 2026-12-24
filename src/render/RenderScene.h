#pragma once
#include "render/Hud.h"
#include "world/Scene.h"
#include <optional>
#include <span>

struct MeshRange {
    std::uint32_t firstVertex, vertexCount, firstIndex, indexCount;
};
struct RenderGeometry {
    explicit RenderGeometry(const Scene &scene);
    std::vector<Vertex> vertices;
    std::vector<std::uint32_t> indices;
    std::vector<MeshRange> meshes;
    std::vector<gpu::InstanceData> instanceData;
};

struct InstancePose {
    unsigned index;
    struct Transform {
        float matrix[3][4];
        bool operator==(const Transform &) const = default;
    } transform{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}}};
    bool operator==(const InstancePose &) const = default;
};

struct RenderScene {
    struct PoseInputs {
        unsigned revision, brokenLights;
        std::uint64_t openPods;
        int room;
        float time, rotorAngle, machineTime, cableAngle;
        Vec3 playerEye;
        std::array<float, doorCount> doors;
        bool operator==(const PoseInputs &) const = default;
    };

    explicit RenderScene(const Scene &scene);
    [[nodiscard]] PoseInputs poseInputs(const FrameState &state) const;
    std::vector<InstancePose> visibleInstances(const FrameState &state) const;
    // An engaged (possibly empty) span replaces the compute tracer's resident TLAS.
    std::optional<std::span<const InstancePose>> changedSoftwarePoses(const FrameState &);
    static std::array<bool, sector::count> sectorsInView(const FrameState &state);
    gpu::FrameConstants constants(const CameraView &, const FrameState &, unsigned samples, unsigned frame,
                                  unsigned wave) const;
    std::vector<gpu::Lamp> lamps;

  private:
    const Scene &level_;
    std::optional<PoseInputs> softwareInputs_;
    std::vector<InstancePose> softwarePoses_;
    std::array<unsigned, sector::count + 1> lampOffsets_{};
    std::array<unsigned, sector::count> ownLamps_{};
    std::vector<unsigned> scenery_;
    std::vector<std::vector<std::vector<unsigned>>> pictures_;
};
