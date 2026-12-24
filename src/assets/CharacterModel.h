#pragma once
// Characters made by tools/forge (SMD3): a skinned mesh, its poses at thirty per second and a skin with
// physically based materials.

#include "world/Scene.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

class CharacterModel {
  public:
    static constexpr unsigned kSteps = 3; // poses per key frame: kSubFrames of the game

    [[nodiscard]] static bool recognises(std::span<const std::uint8_t> file);
    // `light` takes the coarse triangles and half the resolution of the skin. `uniform` is the sRGB colour of the
    // painted plates of an arena fighter.
    CharacterModel(std::span<const std::uint8_t> file, std::string_view name, bool light,
                   const std::array<std::uint8_t, 3> *uniform = nullptr);

    [[nodiscard]] std::size_t steps() const { return poses_.size() / std::max<std::size_t>(1, bones_); }
    [[nodiscard]] Mesh pose(std::size_t step) const;

    // The skin is a square with all its mip levels one after another, the largest first, in two pictures:
    //  colour:  0xEEBBGGRR, sRGB with openness to ambient light in the low five bits of E and glow in the high three;
    //  surface: 0xMMSSYYXX, the tangent-space normal, roughness S and metalness M.
    // They are large, so they are handed over; the poses do not need them.
    [[nodiscard]] std::uint32_t side() const { return side_; }
    [[nodiscard]] std::vector<std::uint32_t> takeColour() { return std::move(colour_); }
    [[nodiscard]] std::vector<std::uint32_t> takeSurface() { return std::move(surface_); }

  private:
    struct Bound { // a vertex in the bind pose
        Vec3 position, normal;
        float u, v;
        std::array<std::uint8_t, 4> bone;
        std::array<float, 4> weight;
    };
    struct Bone { // rows of the matrix from the bind pose to a pose
        Vec3 x, y, z, shift;
    };
    void addMipLevels();

    std::vector<Bound> vertices_;
    std::shared_ptr<const std::vector<std::uint32_t>> triangles_;
    std::size_t bones_{};
    std::vector<Bone> poses_; // bones_ of them per step
    std::uint32_t side_{};
    std::vector<std::uint32_t> colour_, surface_;
};
