#pragma once
#include "assets/Model.h"
#include <compare>
#include <map>
#include <string>
#include <utility>

// CPU assets shared by successive scenes. All indices in this cache are local,
// never offsets into a particular renderer or level.
struct AssetCache {
    struct Key {
        std::string file;
        Stance stance;
        unsigned detail, subdivision;
        std::size_t repeating;
        std::vector<std::pair<unsigned, unsigned>> clips;
        auto operator<=>(const Key &) const = default;
    };

    struct Surface {
        std::uint32_t width{}, height{};
        std::vector<std::uint32_t> texels, surface; // see Model
        Skin append(Scene &scene) const {
            const auto first = static_cast<std::uint32_t>(scene.texels.size());
            const Skin result{first, width, height,
                              surface.empty() ? 0u : first + static_cast<std::uint32_t>(texels.size())};
            scene.texels.append_range(texels);
            scene.texels.append_range(surface);
            return result;
        }
    };

    struct Animation {
        Surface skin;
        std::vector<SharedMesh> meshes;
        std::vector<std::uint32_t> pictures;
        float gain = 1.5f;
        float reflectivity = .04f;
    };

    struct SceneryModel {
        SharedMesh mesh;
        Surface skin;
    };

    std::map<Key, Animation> models;
    std::map<std::string, Surface> panels;
    std::map<std::string, SceneryModel, std::less<>> scenery;

    void prepare(const std::filesystem::path &root, bool smooth) {
        if (root != root_ || smooth != smooth_) {
            models.clear();
            panels.clear();
            scenery.clear();
            root_ = root;
            smooth_ = smooth;
        }
    }

private:
    std::filesystem::path root_;
    bool smooth_{};
};
