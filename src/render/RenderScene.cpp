#include "render/RenderScene.h"
#include <algorithm>
#include <cmath>
#include <numeric>
#include <unordered_map>

namespace {
gpu::vec4 toVec4(Vec3 v, float w = 0) { return {v.x, v.y, v.z, w}; }
} // namespace

RenderGeometry::RenderGeometry(const Scene &scene) {
    std::size_t vertexCount = 0, indexCount = 0;
    std::unordered_map<const void *, std::uint32_t> sharedLists; // the poses of a model use one list of triangles
    for (const auto &data : scene.meshes) {
        const Mesh &mesh = *data;
        vertexCount += mesh.vertices.size();
        if (!mesh.shared || sharedLists.emplace(mesh.shared.get(), 0).second)
            indexCount += mesh.triangles().size();
    }
    sharedLists.clear();
    vertices.reserve(vertexCount);
    indices.reserve(indexCount);
    meshes.reserve(scene.meshes.size());
    instanceData.reserve(scene.instances.size());
    for (const auto &data : scene.meshes) {
        const Mesh &mesh = *data;
        const auto &triangles = mesh.triangles();
        auto firstIndex = static_cast<std::uint32_t>(indices.size());
        bool known = false;
        if (mesh.shared) {
            const auto [list, added] = sharedLists.try_emplace(mesh.shared.get(), firstIndex);
            firstIndex = list->second;
            known = !added;
        }
        meshes.push_back({static_cast<std::uint32_t>(vertices.size()), static_cast<std::uint32_t>(mesh.vertices.size()),
                          firstIndex, static_cast<std::uint32_t>(triangles.size())});
        vertices.append_range(mesh.vertices);
        if (!known)
            indices.append_range(triangles);
    }

    for (const Instance &instance : scene.instances) {
        const MeshRange &mesh = meshes.at(instance.mesh);
        const std::uint32_t motionTag =
            instance.mask == 16u ? 1u : (instance.motion != Motion::Fixed ? 2u : 0u);
        instanceData.push_back({.albedo = toVec4(instance.albedo, instance.reflectivity),
                                .geometry = {instance.material, mesh.firstIndex, mesh.firstVertex,
                                             uint32_t(instance.motion == Motion::Lift || instance.motion == Motion::PumpGate)},
                                .skin = {instance.skin.first, instance.skin.width, instance.skin.height, motionTag}});
        if (instance.skin.surface) // models never ride on a deck by themselves, which frees this field
            instanceData.back().geometry.w = instance.skin.surface;
        // A door lamp carries the number of its door instead of a colour, a window onto the sky its centre.
        const std::uint32_t m = instance.material;
        gpu::InstanceData &data = instanceData.back();
        if (m == gpu::kInterlock)
            data.albedo.x = float(instance.motionIndex);
        // A terminal carries its centre and the text offset in place of colour and reflectivity.
        if (m == gpu::kTerminal)
            data.albedo = toVec4(instance.pivot, float(instance.motionIndex));
        if (m == gpu::kPlanet || m == gpu::kDawn || m == gpu::kStarfield)
            data.albedo = toVec4(instance.pivot);
    }
}

RenderScene::RenderScene(const Scene &scene) : level_(scene) {
    // From any sector only its own lamps and those of its neighbours are lit, so every sector
    // gets its own contiguous copy of the lamps it can see, its own first.
    std::array<std::size_t, sector::count + 1> sourceOffsets{};
    std::partial_sum(scene.lightCounts.begin(), scene.lightCounts.end(), sourceOffsets.begin() + 1);
    const auto roomLamps = [&](int room) {
        return std::span{scene.lamps}.subspan(sourceOffsets[room], scene.lightCounts[room]);
    };
    std::vector<std::pair<int, std::size_t>> gates;
    for (int r = 0; r < std::ssize(sectors); r++) {
        lamps.append_range(roomLamps(r));
        ownLamps_[r] = scene.lightCounts[r];
        gates.clear();
        for (const auto id : roomDoors[r]) {
            const Door &door = doors[id];
            const int neighbour = door.a == r ? door.b : door.a;
            if (neighbour != r)
                gates.emplace_back(neighbour, id);
        }
        // Keep shader summation order stable. Parallel doors use the first door in the campaign list.
        std::ranges::sort(gates);
        int previous = -1;
        for (const auto &[neighbour, id] : gates) {
            if (neighbour == previous)
                continue;
            previous = neighbour;
            for (auto lamp : roomLamps(neighbour)) {
                lamp.gate.x = 1u + static_cast<unsigned>(id);
                lamps.push_back(lamp);
            }
        }
        lampOffsets_[r + 1] = static_cast<unsigned>(lamps.size());
    }
    pictures_.resize(scene.placements.size());
    for (unsigned i = 0; const Instance &instance : scene.instances) {
        if (instance.motion == Motion::Placed) {
            auto &frames = pictures_[instance.motionIndex];
            if (frames.size() <= instance.frame)
                frames.resize(instance.frame + 1);
            frames[instance.frame].push_back(i);
        } else
            scenery_.push_back(i);
        ++i;
    }
}

// The sectors that can be seen: the one the player is in, and those behind its doors that are not shut.
std::array<bool, sector::count> RenderScene::sectorsInView(const FrameState &state) {
    std::array<bool, sector::count> inView{};
    inView[static_cast<std::size_t>(state.room)] = true;
    for (const auto i : roomDoors[state.room])
        if (state.lift[i] > 0)
            inView[static_cast<std::size_t>(doors[i].a)] = inView[static_cast<std::size_t>(doors[i].b)] = true;
    return inView;
}

std::vector<InstancePose> RenderScene::visibleInstances(const FrameState &state) const {
    std::vector<InstancePose> visible;
    visible.reserve(512);
    const auto inView = sectorsInView(state);
    const auto seen = [&](int room) { return inView[static_cast<std::size_t>(room)]; };
    for (const unsigned i : scenery_) {
        const Instance &part = level_.instances[i];
        InstancePose e{i};
        if (part.motion != Motion::Mission && !seen(part.firstRoom) && !seen(part.lastRoom))
            continue;
        const Vec3 p = part.pivot;
        switch (part.motion) {
        case Motion::Rotor: { // about the turbine shaft, which runs along Z
            const float c = std::cos(state.rotorAngle), s = std::sin(state.rotorAngle);
            e.transform = {{{c, -s, 0, s * kTurbineHub.y}, {s, c, 0, (1 - c) * kTurbineHub.y}, {0, 0, 1, 0}}};
            break;
        }
        case Motion::Fan: { // every blower turns at its own speed and phase
            const float a = state.time * (2.5f + .24f * float(part.firstRoom % 5)) + p.x;
            const float c = std::cos(a), s = std::sin(a);
            e.transform = {{{c, -s, 0, p.x}, {s, c, 0, p.y}, {0, 0, 1, p.z}}};
            break;
        }
        case Motion::PourSurface:
            e.transform.matrix[1][3] = .44f * level_.casting.depth;
            break;
        case Motion::PourStream:
            if (level_.casting.depth <= 0)
                continue;
            e.transform.matrix[1][1] = level_.casting.depth;
            e.transform.matrix[1][3] = p.y * (1.f - level_.casting.depth);
            break;
        case Motion::PourBarrier:
            e.transform.matrix[1][3] = 1.88f * level_.casting.depth;
            break;
        case Motion::PumpWater:
            e.transform.matrix[1][3] = -level_.pump.depth;
            break;
        case Motion::PumpGate:
            e.transform.matrix[1][3] = -3.3f * level_.pump.depth;
            break;
        case Motion::Capsule:
            if (level_.openPods & (1ull << part.motionIndex))
                continue;
            break;
        case Motion::BreachedCapsule:
            if (!(level_.openPods & (1ull << part.motionIndex)))
                continue;
            break;
        case Motion::Pendant:
            if (level_.brokenLights & (1u << part.motionIndex))
                continue;
            break;
        case Motion::Cable: {
            const float a = .04f * std::sin(state.time * 1.65f) + level_.cableAngle;
            const float c = std::cos(a), s = std::sin(a);
            e.transform = {{{c, -s, 0, p.x}, {s, c, 0, p.y}, {0, 0, 1, p.z}}};
            break;
        }
        case Motion::Mission: {
            const auto &pose = level_.exhibits[part.motionIndex];
            if (!pose.shown || pose.frame != part.frame || pose.room < 0 || !seen(pose.room))
                continue;
            e.transform = {{{pose.x.x, pose.y.x, pose.z.x, pose.origin.x},
                            {pose.x.y, pose.y.y, pose.z.y, pose.origin.y},
                            {pose.x.z, pose.y.z, pose.z.z, pose.origin.z}}};
            break;
        }
        case Motion::SpikeRotor:
        case Motion::Decoration: {
            if (part.motion == Motion::Decoration && (level_.decorations[part.motionIndex].podMask & level_.openPods))
                continue;
            const auto pose = part.motion == Motion::Decoration
                                  ? level_.decorations[part.motionIndex].pose(state.time, state.playerEye)
                                  : level_.rotors[part.motionIndex].pose(level_.machineTime);
            e.transform = {{{pose.x.x, pose.y.x, pose.z.x, pose.origin.x},
                            {pose.x.y, pose.y.y, pose.z.y, pose.origin.y},
                            {pose.x.z, pose.y.z, pose.z.z, pose.origin.z}}};
            break;
        }
        case Motion::Lift:
            e.transform.matrix[0][3] = level_.lifts[part.motionIndex].shift;
            e.transform.matrix[1][3] = level_.lifts[part.motionIndex].offset;
            break;
        case Motion::Door:
            e.transform.matrix[1][3] = state.lift[part.motionIndex];
            break;
        case Motion::Fixed:
        case Motion::Placed:
            break;
        }
        visible.push_back(e);
    }
    for (std::size_t slot = 0; slot < pictures_.size(); ++slot) {
        const auto &p = level_.placements[slot];
        if (!p.shown || (p.room >= 0 && !seen(p.room)) || p.frame >= pictures_[slot].size())
            continue;
        for (const unsigned i : pictures_[slot][p.frame]) {
            InstancePose e{i};
            e.transform = {{{p.x.x, p.y.x, p.z.x, p.origin.x},
                            {p.x.y, p.y.y, p.z.y, p.origin.y},
                            {p.x.z, p.y.z, p.z.z, p.origin.z}}};
            visible.push_back(e);
        }
    }
    return visible;
}

RenderScene::PoseInputs RenderScene::poseInputs(const FrameState &state) const {
    return {state.revision, level_.brokenLights, level_.openPods,   state.room,
            state.time,     state.rotorAngle,    level_.machineTime, level_.cableAngle,
            state.playerEye, state.lift};
}

std::optional<std::span<const InstancePose>> RenderScene::changedSoftwarePoses(const FrameState &state) {
    // Scene revision covers placements, the pump and the pour. Machines, cables and platforms follow simulation time.
    const PoseInputs inputs = poseInputs(state);
    if (softwareInputs_ == inputs)
        return {};
    auto poses = visibleInstances(state);
    const bool unchanged = softwareInputs_.has_value() && poses == softwarePoses_;
    softwareInputs_ = inputs;
    if (unchanged)
        return {};
    softwarePoses_ = std::move(poses);
    return std::span<const InstancePose>{softwarePoses_};
}

gpu::FrameConstants RenderScene::constants(const CameraView &view, const FrameState &state, unsigned samples,
                                           unsigned frame, unsigned wave) const {
    return {
        .eye = toVec4(view.eye),
        .forward = toVec4(view.forward),
        .right = toVec4(view.right),
        .up = toVec4(view.up),
        .effects = {state.time, float(lampOffsets_[static_cast<std::size_t>(state.room)]), float(state.room),
                    state.hurt},
        .splash = state.splash,
        // Behind shut doors the lamps of the neighbours light nothing here.
        .counters = {samples, frame, wave,
                     std::ranges::count(sectorsInView(state), true) > 1
                         ? lampOffsets_[static_cast<std::size_t>(state.room) + 1]
                         : lampOffsets_[static_cast<std::size_t>(state.room)] +
                               ownLamps_[static_cast<std::size_t>(state.room)]},
        .state = {state.flags, state.brightness, state.crosshair, 0},
    };
}
