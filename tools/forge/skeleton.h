#pragma once
// Bones and poses. Every bone is axis-aligned in the bind pose, so a pose is one turn per bone about its head.

#include "maths.h"

#include <stdexcept>
#include <string>
#include <string_view>

struct Bone {
    std::string name;
    int parent;
    V3 head; // bind pose
};

struct Skeleton {
    std::vector<Bone> bones;
    int add(std::string name, int parent, V3 head) {
        bones.push_back({std::move(name), parent, head});
        return int(bones.size()) - 1;
    }
    [[nodiscard]] int operator[](std::string_view name) const {
        for (std::size_t i = 0; i < bones.size(); ++i)
            if (bones[i].name == name)
                return int(i);
        throw std::runtime_error("no bone called " + std::string(name));
    }
    [[nodiscard]] V3 head(int bone) const { return bones[std::size_t(bone)].head; }
};

// How a bone moves the skin that was bound to it: x' = turn * (x * scale) + shift.
struct Moved {
    Quat turn;
    V3 shift, scale{1, 1, 1};
    [[nodiscard]] V3 operator()(V3 p) const { return rotate(turn, p * scale) + shift; }
};

class Pose {
  public:
    explicit Pose(const Skeleton &s)
        : rig{s}, turn(s.bones.size()), shift(s.bones.size()), scale(s.bones.size(), V3{1, 1, 1}) {}
    const Skeleton &rig;
    std::vector<Quat> turn; // relative to the parent, in the axes of the bind pose
    std::vector<V3> shift;  // extra movement of the head, in the axes of the parent
    std::vector<V3> scale;  // of the skin of this bone alone; children do not inherit it

    [[nodiscard]] Quat worldTurn(int b) const {
        Quat q = turn[std::size_t(b)];
        for (int p = rig.bones[std::size_t(b)].parent; p >= 0; p = rig.bones[std::size_t(p)].parent)
            q = turn[std::size_t(p)] * q;
        return q;
    }
    [[nodiscard]] V3 at(int b) const { // where the head of the bone is
        const Bone &bone = rig.bones[std::size_t(b)];
        if (bone.parent < 0)
            return bone.head + shift[std::size_t(b)];
        return at(bone.parent) +
               rotate(worldTurn(bone.parent), bone.head - rig.head(bone.parent) + shift[std::size_t(b)]);
    }
    // Where a point bound rigidly to `b` is now.
    [[nodiscard]] V3 carry(int b, V3 bound) const { return at(b) + rotate(worldTurn(b), bound - rig.head(b)); }
    // Sets the turn of a bone so that it faces `world` whatever its parents do.
    void face(int b, Quat world) {
        const int p = rig.bones[std::size_t(b)].parent;
        turn[std::size_t(b)] = normalize(p < 0 ? world : conj(worldTurn(p)) * world);
    }
    // Bends the chain upper-lower so that the head of `end` reaches `goal`; the joint between them leans towards
    // `pole`.
    void reach(int upper, int lower, int end, V3 goal, V3 pole, V3 bindPole) {
        const V3 root = at(upper), a0 = rig.head(upper), b0 = rig.head(lower), c0 = rig.head(end);
        const float l1 = length(b0 - a0), l2 = length(c0 - b0);
        V3 to = goal - root;
        const float d = std::clamp(length(to), std::fabs(l1 - l2) + .002f, l1 + l2 - .0015f);
        to = normalize(to);
        const float c = std::clamp((l1 * l1 + d * d - l2 * l2) / (2 * l1 * d), -1.f, 1.f), s = std::sqrt(1 - c * c);
        V3 side = pole - to * dot(pole, to);
        side = normalize(dot(side, side) < 1e-8f ? cross(to, {1, 0, 0}) : side);
        const V3 knee = root + (to * c + side * s) * l1, foot = root + to * d;
        // The plane of the bend carries the twist of both bones.
        face(upper, frameOf(knee - root, side) * conj(frameOf(b0 - a0, bindPole)));
        face(lower, frameOf(foot - knee, side) * conj(frameOf(c0 - b0, bindPole)));
    }
    [[nodiscard]] std::vector<Moved> skin() const {
        std::vector<Moved> out(rig.bones.size());
        for (std::size_t i = 0; i < out.size(); ++i) {
            const Quat q = worldTurn(int(i));
            const V3 h = rig.bones[i].head;
            out[i] = {q, at(int(i)) - rotate(q, h * scale[i]), scale[i]};
        }
        return out;
    }
};
