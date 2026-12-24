#include "assets/Actors.h"
#include "assets/AssetCache.h"
#include "assets/CharacterModel.h"
#include "core/Parallel.h"
#include "game/Breeds.h"
#include "game/Deathmatch.h"
#include "game/Items.h"
#include "game/Wound.h"
#include "world/Builder.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <map>
#include <optional>
#include <ranges>
#include <span>
#include <stdexcept>
#include <string>
#include <tuple>

namespace {

constexpr float kSkinGain = 1.5f; // Quake skins are painted dark
// Skin upscaling factors and PN-triangle subdivision levels:
// held first-person weapons sit 20 cm from the eye and get 8x skins + 2 subdivision passes (16x triangles);
// single-frame pickups/ordnance get 4x skins + 2 passes. Characters come ready made: 1 stands for the full version and
// 0 for the light one.
constexpr unsigned kWeaponSkin = 8, kFineSkin = 4, kCoarseSkin = 4;
constexpr unsigned kCharacterSubdiv = 1, kDetailSubdiv = 2;
static_assert(CharacterModel::kSteps == kSubFrames);

// Tensioned cubic Hermite (Catmull-Rom) interpolation at `t` in [0, 1] between `b` and `c` with neighbours `a` and `d`.
Mesh blendCubic(const Mesh &a, const Mesh &b, const Mesh &c, const Mesh &d, float t) {
    if (t <= 0.f || &b == &c)
        return b;
    const float t2 = t * t, t3 = t2 * t;
    const float h00 = 2.f * t3 - 3.f * t2 + 1.f;
    const float h10 = t3 - 2.f * t2 + t;
    const float h01 = -2.f * t3 + 3.f * t2;
    const float h11 = t3 - t2;
    constexpr float kTension = .35f; // gentle curvature without overshooting fast melee swings or floor contacts

    Mesh mesh = b;
    for (std::size_t i = 0; i < mesh.vertices.size(); ++i) {
        const Vertex &v0 = a.vertices[i], &v1 = b.vertices[i], &v2 = c.vertices[i], &v3 = d.vertices[i];
        const Vec3 m1 = (v2.position - v0.position) * kTension;
        const Vec3 m2 = (v3.position - v1.position) * kTension;
        mesh.vertices[i].position = v1.position * h00 + m1 * h10 + v2.position * h01 + m2 * h11;

        const Vec3 nm1 = (v2.normal - v0.normal) * kTension;
        const Vec3 nm2 = (v3.normal - v1.normal) * kTension;
        mesh.vertices[i].normal = normalize(v1.normal * h00 + nm1 * h10 + v2.normal * h01 + nm2 * h11);
    }
    return mesh;
}

// Break the grounded pose into patches. Faces in one patch keep their relative
// positions as it settles and shrinks. All skins and bodies reuse the same frames.
Mesh crumble(const Mesh &rest, float time) {
    Mesh mesh = rest;
    constexpr float cell = .23f;
    const auto &triangles = rest.triangles();
    for (std::size_t i = 0; i < triangles.size(); i += 3) {
        const auto a = triangles[i], b = triangles[i + 1], c = triangles[i + 2];
        const Vec3 centre =
            (rest.vertices[a].position + rest.vertices[b].position + rest.vertices[c].position) * (1.f / 3);
        const Vec3 pivot{(std::floor(centre.x / cell) + .5f) * cell, 0, (std::floor(centre.z / cell) + .5f) * cell};
        const float noise = std::sin(pivot.x * 17.1f + pivot.z * 41.3f);
        const float t = std::clamp((time - .16f * (1 + noise)) / .68f, 0.f, 1.f);
        const float scale = std::max(.001f, 1.f - t * t * (3 - 2 * t));
        const Vec3 scatter =
            normalize(Vec3{pivot.x + .08f * noise, 0, pivot.z}) * (.24f * t) + Vec3{0, .20f * t * (1 - t), 0};
        for (auto v : {a, b, c})
            mesh.vertices[v].position = pivot + (rest.vertices[v].position - pivot) * scale + scatter;
    }
    return mesh;
}

// Adds the meshes and instances of everything that moves, one placement each: enemies, items, the player's
// weapons, projectiles, scorch marks, fuel barrels and explosions.
class Cast {
  public:
    Cast(Scene &scene, const std::filesystem::path &assets, bool smoothCharacters, AssetCache &cache)
        : scene_{scene}, cache_{cache}, models_{assets / "models"}, palette_{assets / "palette.lmp"},
          characterSubdiv_{smoothCharacters ? kCharacterSubdiv : 0u},
          detailSubdiv_{smoothCharacters ? kDetailSubdiv : 1u} {}

    // Subdivision passes of the held weapons and the single-frame models: one fewer at low model detail.
    [[nodiscard]] unsigned detailSubdiv() const { return detailSubdiv_; }

    struct Loaded {
        std::vector<std::uint32_t> pictures;
        Skin skin;
        float gain = kSkinGain;
        float reflectivity = .04f;
    };
    // Reads the clips of a model as pictures: every key frame, and after each kSubFrames - 1 cubic spline blends
    // towards the next one. The first `repeating` clips run in a circle, the others stop at their last key frame.
    Loaded load(const char *file, Stance stance, std::span<const Clip> clips, std::size_t repeating,
                unsigned detail = kFineSkin, std::optional<unsigned> meshSubdiv = {}) {
        const unsigned subdivision = meshSubdiv.value_or(characterSubdiv_);
        AssetCache::Key key{file, stance, detail, subdivision, repeating, {}};
        for (const Clip clip : clips)
            key.clips.emplace_back(clip.first, clip.count);
        if (const auto character = characters_.find(key); character != characters_.end())
            return character->second;
        auto it = cache_.models.find(key);
        if (it == cache_.models.end()) {
            auto fresh = prepare(file, stance, clips, repeating, detail, subdivision);
            // The poses and skins of characters are large and quick to unpack again: only the scene keeps them.
            if (!fresh.skin.surface.empty())
                return characters_.emplace(std::move(key), bind(fresh)).first->second;
            it = cache_.models.emplace(std::move(key), std::move(fresh)).first;
        }
        if (const auto bound = bound_.find(&it->second); bound != bound_.end())
            return bound->second;
        return bound_.emplace(&it->second, bind(it->second)).first->second;
    }

    // Characters that stand, walk and run in circles. Unpacking them takes most of the loading time, so it is done
    // for several at once.
    struct Role {
        const char *file;
        std::span<const Clip> clips;
        Loaded *body;
    };
    void loadTogether(std::span<const Role> roles, const std::function<void(float)> &progress) {
        constexpr std::size_t kAtOnce = 4; // each takes about 100 MB in the meantime
        for (std::size_t first = 0; first < roles.size(); first += kAtOnce) {
            progress(static_cast<float>(first) / static_cast<float>(roles.size()));
            const auto group = roles.subspan(first, std::min(kAtOnce, roles.size() - first));
            std::array<AssetCache::Animation, kAtOnce> fresh;
            parallelFor(group.size(), [&](std::size_t i) {
                fresh[i] = prepare(group[i].file, Stance::Standing, group[i].clips,
                                   static_cast<std::size_t>(Act::Run) + 1, kFineSkin, characterSubdiv_);
            });
            if (first == 0) // room for all of their skins, and some for those that follow
                scene_.texels.reserve(scene_.texels.size() + (roles.size() + 3) * 2 * fresh[0].skin.texels.size());
            for (std::size_t i = 0; i < group.size(); ++i)
                *group[i].body = bind(fresh[i]);
        }
    }

  private:
    // Adds the meshes and the skin of a model to the scene.
    Loaded bind(const AssetCache::Animation &animation) {
        Loaded loaded{animation.pictures, animation.skin.append(scene_), animation.gain, animation.reflectivity};
        const auto base = static_cast<std::uint32_t>(scene_.meshes.size());
        for (auto &picture : loaded.pictures)
            picture += base;
        scene_.meshes.append_range(animation.meshes);
        return loaded;
    }

    AssetCache::Animation prepare(const char *file, Stance stance, std::span<const Clip> clips, std::size_t repeating,
                                  unsigned detail, unsigned subdivision) const {
        const unsigned needed =
            std::ranges::max(clips | std::views::transform([](Clip c) { return c.first + c.count; }));
        // An animated character unless the caller says otherwise.
        Model model = loadModel(models_ / file, palette_, stance, detail, needed, -1, subdivision);
        AssetCache::Animation loaded;
        loaded.skin = {model.width, model.height, std::move(model.texels), std::move(model.surface)};
        loaded.gain = model.gain;
        loaded.reflectivity = model.reflectivity;
        std::map<std::tuple<unsigned, unsigned, unsigned, unsigned, unsigned>, std::uint32_t> generated;
        // The pictures are numbered here in order and filled in afterwards, side by side.
        struct Picture {
            std::uint32_t mesh;
            unsigned f0, from, to, f3, sub;
            bool keyframe;
        };
        std::vector<Picture> pending;

        for (std::size_t c = 0; c < clips.size(); ++c) {
            const Clip clip = clips[c];
            if (clip.first + clip.count > model.frames.size())
                throw std::runtime_error(std::string{"assets/models/"} + file +
                                         " has fewer key frames than the game uses");
            const bool loops = c < repeating;
            for (unsigned k = 0; k < clip.count; ++k) {
                const unsigned prev = loops ? (k + clip.count - 1) % clip.count : (k > 0 ? k - 1 : 0);
                const unsigned next = loops ? (k + 1) % clip.count : std::min(k + 1, clip.count - 1);
                const unsigned after = loops ? (next + 1) % clip.count : std::min(next + 1, clip.count - 1);
                const unsigned f0 = clip.first + prev, from = clip.first + k, to = clip.first + next,
                               f3 = clip.first + after;
                const unsigned steps = clips.size() == 1 && clip.count == 1 ? 1u : kSubFrames;
                for (unsigned sub = 0; sub < steps; ++sub) {
                    const bool keyframe = !sub || from == to;
                    const auto key =
                        keyframe ? std::tuple{from, from, from, from, 0u} : std::tuple{f0, from, to, f3, sub};
                    const auto [it, inserted] =
                        generated.try_emplace(key, static_cast<std::uint32_t>(loaded.meshes.size()));
                    if (inserted) {
                        loaded.meshes.emplace_back();
                        pending.push_back({it->second, f0, from, to, f3, sub, keyframe});
                    }
                    loaded.pictures.push_back(it->second);
                }
            }
        }
        parallelFor(pending.size(), [&](std::size_t i) {
            const Picture &p = pending[i];
            loaded.meshes[p.mesh] = std::make_shared<Mesh>(
                p.keyframe   ? model.frames[p.from]
                : model.body ? model.body->pose(std::size_t{p.from} * CharacterModel::kSteps + p.sub)
                             : blendCubic(model.frames[p.f0], model.frames[p.from], model.frames[p.to],
                                          model.frames[p.f3], float(p.sub) / float(kSubFrames)));
        });
        return loaded;
    }

  public:
    // A model that does not move within itself.
    Loaded load(const char *file) {
        constexpr Clip still{0, 1};
        return load(file, Stance::Held, {&still, 1}, 0, kCoarseSkin, detailSubdiv_);
    }
    // One instance per picture; placement `slot` shows the one numbered `first` + its index.
    // `mask` says which rays meet it: 1 all of them, 8 all but those from the eye, 16 only those from the eye.
    void show(const Loaded &model, unsigned slot, unsigned first = 0, std::uint32_t mask = 1) {
        for (unsigned picture = 0; picture < model.pictures.size(); ++picture)
            scene_.instances.push_back({.mesh = model.pictures[picture],
                                        .albedo = {model.gain, model.gain, model.gain},
                                        .reflectivity = model.reflectivity,
                                        .material = gpu::kPaint,
                                        .mask = mask,
                                        .motion = Motion::Placed,
                                        .firstRoom = 0,
                                        .lastRoom = 0,
                                        .motionIndex = slot,
                                        .frame = first + picture,
                                        .skin = model.skin});
    }
    // Procedural parts: what `build` adds to a Builder around the origin.
    struct Parts {
        std::vector<Instance> instances;
    };
    template <typename Build> Parts make(Build build) {
        Builder builder;
        build(builder);
        Scene part = builder.finish();
        Parts parts{std::move(part.instances)};
        for (Instance &instance : parts.instances) {
            instance.mesh += static_cast<std::uint32_t>(scene_.meshes.size());
            instance.motion = Motion::Placed;
        }
        scene_.meshes.insert(scene_.meshes.end(), std::make_move_iterator(part.meshes.begin()),
                             std::make_move_iterator(part.meshes.end()));
        return parts;
    }
    void show(const Parts &parts, unsigned slot, unsigned frame = 0) {
        for (Instance instance : parts.instances) {
            instance.frame = frame;
            instance.motionIndex = slot;
            scene_.instances.push_back(instance);
        }
    }
    unsigned slot() {
        scene_.placements.emplace_back();
        return static_cast<unsigned>(scene_.placements.size() - 1);
    }
    // The first of `count` new placements that all show `what`.
    template <typename What> unsigned slots(const What &what, std::size_t count) {
        const auto first = static_cast<unsigned>(scene_.placements.size());
        for (std::size_t i = 0; i < count; ++i)
            show(what, slot());
        return first;
    }

  private:
    Scene &scene_;
    AssetCache &cache_;
    std::map<const AssetCache::Animation *, Loaded> bound_;
    std::map<AssetCache::Key, Loaded> characters_;
    std::filesystem::path models_, palette_;
    unsigned characterSubdiv_, detailSubdiv_;
};

// The things of the other game modes that have no model of their own.
void buildExhibit(Builder &b, Exhibit kind) {
    switch (kind) {
    case Exhibit::Ring:
        for (int i = 0; i < 32; ++i) {
            const auto point = [](int n) {
                const float a = n * .19634954f;
                return Vec3{std::cos(a), .045f, std::sin(a)};
            };
            b.tube(Ember, point(i), point(i + 1), .027f, 10);
        }
        break;
    case Exhibit::Spark:
        b.tube(Arc, {0, 0, 0}, {.04f, .14f, .02f}, .016f);
        break;
    case Exhibit::Debris:
        b.box(Rust, {}, {.3f, .21f, .54f});
        b.box(Gunmetal, {0, .12f, 0}, {.1f, .08f, .62f});
        break;
    default:
        break;
    }
}

} // namespace

std::vector<Box> addActors(Scene &scene, const std::filesystem::path &assets, bool smoothCharacters, AssetCache &cache,
                           const std::function<void(float)> &progress) {
    Cast cast{scene, assets, smoothCharacters, cache};
    std::vector<Box> fish;
    // Animated character and weapon models dominate loading time.
    constexpr float animated = float(breeds.size() + guns.size());
    float loaded = 0;

    const auto exhibitModel = [](Exhibit kind) -> const char * {
        switch (kind) {
        case Exhibit::Shop:
            return "exhibit_shop.mdl";
        case Exhibit::Generator:
            return "exhibit_generator.mdl";
        case Exhibit::Container:
            return "exhibit_container.mdl";
        case Exhibit::Column:
            return "exhibit_column.mdl";
        default:
            return nullptr;
        }
    };
    for (unsigned frame = 0; frame < unsigned(Exhibit::Count); ++frame) {
        if (const char *file = exhibitModel(Exhibit(frame))) {
            const Cast::Loaded model = cast.load(file);
            for (unsigned slot = 0; slot < Scene::exhibitCount; ++slot)
                for (unsigned picture = 0; picture < model.pictures.size(); ++picture)
                    scene.instances.push_back({.mesh = model.pictures[picture],
                                               .albedo = {model.gain, model.gain, model.gain},
                                               .reflectivity = model.reflectivity,
                                               .material = gpu::kPaint,
                                               .mask = 1,
                                               .motion = Motion::Mission,
                                               .firstRoom = 0,
                                               .lastRoom = 0,
                                               .motionIndex = slot,
                                               .frame = frame,
                                               .skin = model.skin});
        } else {
            auto parts = cast.make([&](Builder &b) { buildExhibit(b, Exhibit(frame)); });
            for (unsigned slot = 0; slot < Scene::exhibitCount; ++slot) {
                for (auto part : parts.instances) {
                    part.motion = Motion::Mission;
                    part.motionIndex = slot;
                    part.frame = frame;
                    scene.instances.push_back(part);
                }
            }
        }
    }

    // ---- Enemies: a placement and a collision box each ----
    scene.firstMovingBox = scene.collision.size();
    scene.slots.enemies = static_cast<unsigned>(scene.placements.size());
    if (scene.arenaLevel >= 0) {
        auto body = cast.load("player.mdl", Stance::Standing, kBodyClips, kBodyClips.size());
        constexpr std::array colours{208, 96, 48, 192, 144}; // cobalt, rust, jade, gold, violet
        static_assert(colours.size() == Deathmatch::botCount);
        std::array<Skin, Deathmatch::participants> uniforms{body.skin};
        // Only the colours differ: relief and materials are those of the player.
        std::array<std::vector<std::uint32_t>, colours.size()> painted;
        parallelFor(painted.size(), [&](std::size_t i) {
            painted[i] = loadModel(assets / "models/player.mdl", assets / "palette.lmp", Stance::Standing, kFineSkin, 1,
                                   colours[i], smoothCharacters ? 1u : 0u)
                             .texels;
        });
        int id = 0;
        for (const auto &texels : painted) {
            body.skin.first = static_cast<unsigned>(scene.texels.size());
            scene.texels.append_range(texels);
            uniforms[++id] = body.skin;
            cast.show(body, cast.slot());
            for (std::size_t r = 0; r < sectors.size(); ++r)
                if (sectors[r].level == scene.arenaLevel)
                    scene.solids[r].push_back(scene.collision.size());
            scene.collision.push_back({{0, -100, 0}, {0, -100, 0}});
        }
        const auto &mutant = breedOf(Kind::Zombie);
        auto infected = cast.load(mutant.model, Stance::Standing, mutant.clips, static_cast<std::size_t>(Act::Run) + 1);
        scene.slots.infected = static_cast<unsigned>(scene.placements.size());
        for (int n = 0; n < Deathmatch::botCount; ++n)
            cast.show(infected, cast.slot());
        auto corpse = cast.load("player.mdl", Stance::Standing, {&Deathmatch::deathClip, 1}, 0, kCoarseSkin);
        const Mesh &rest = *scene.meshes[corpse.pictures.back()];
        for (unsigned frame = 1; frame <= Deathmatch::crumbleFrames; ++frame) {
            corpse.pictures.push_back(static_cast<unsigned>(scene.meshes.size()));
            scene.meshes.push_back(std::make_shared<Mesh>(crumble(rest, float(frame) / Deathmatch::crumbleFrames)));
        }
        scene.slots.corpses = static_cast<unsigned>(scene.placements.size());
        for (Skin uniform : uniforms) {
            corpse.skin = uniform;
            for (int n = 0; n < Deathmatch::bodiesPerFighter; ++n)
                cast.show(corpse, cast.slot());
        }
    } else {
        std::array<Cast::Loaded, breeds.size()> bodies;
        std::array<bool, breeds.size()> needed{};
        for (std::size_t i = 0; i < spawns.size(); ++i)
            if (scene.includes(spawnRooms[i]))
                needed[static_cast<std::size_t>(spawns[i].kind)] = true;
        std::array<Cast::Loaded, kSpecimenBreeds.size()> specimens;
        std::vector<Cast::Role> roles;
        for (std::size_t i = 0; i < breeds.size(); ++i)
            if (needed[i])
                roles.push_back({breeds[i].model, breeds[i].clips, &bodies[i]});
        for (std::size_t i = 0; i < specimens.size(); ++i)
            roles.push_back({kSpecimenBreeds[i].model, kSpecimenClips, &specimens[i]});
        cast.loadTogether(roles, [&](float done) { progress(done * float(breeds.size()) / animated); });
        loaded = float(breeds.size());
        for (auto mesh : bodies[static_cast<std::size_t>(Kind::Rotfish)].pictures) {
            const auto &vertices = scene.meshes[mesh]->vertices;
            Box b{vertices.front().position, vertices.front().position};
            for (auto &vertex : vertices) {
                const auto v = vertex.position;
                b.lo = {std::min(b.lo.x, v.x), std::min(b.lo.y, v.y), std::min(b.lo.z, v.z)};
                b.hi = {std::max(b.hi.x, v.x), std::max(b.hi.y, v.y), std::max(b.hi.z, v.z)};
            }
            fish.push_back(b);
        }
        for (std::size_t i = 0; i < spawns.size(); ++i) {
            const auto &spawn = spawns[i];
            const unsigned slot = cast.slot();
            if (scene.includes(spawnRooms[i])) {
                cast.show(bodies[static_cast<std::size_t>(spawn.kind)], slot);
                if (!spawn.portalGuard && spawn.kind != Kind::Rotfish)
                    for (unsigned pod = 0; pod < specimens.size(); ++pod)
                        cast.show(specimens[pod], slot, specimenPictureBase(spawn.kind, pod));
            }
            const int level = sectors[spawnRooms[i]].level;
            for (std::size_t r = 0; r < sectors.size(); ++r)
                if (sectors[r].level == level)
                    scene.solids[r].push_back(scene.collision.size());
            scene.collision.push_back({spawn.post, spawn.post});
        }
    }

    // ---- Items ----
    const Cast::Loaded health = cast.load("item_health.mdl"), shells = cast.load("ammo_shells.mdl"),
                       nails = cast.load("ammo_nails.mdl"), rockets = cast.load("ammo_rockets.mdl"),
                       cells = cast.load("ammo_cells.mdl"), keycard = cast.load("item_keycard.mdl");
    const auto locator = cast.make([](Builder &b) {
        // A broken halo marks the floor even when the revolving key is edge-on.
        for (int j = 0; j < 32; ++j) {
            const auto point = [](int i) {
                const float a = i * tau / 32;
                return Vec3{.42f * std::cos(a), .02f, .42f * std::sin(a)};
            };
            if (j % 8 != 0)
                b.tube(Amber, point(j), point(j + 1), .014f);
        }
        for (const Vec3 axis : {Vec3{1, 0, 0}, Vec3{0, 0, 1}})
            for (float side : {-1.f, 1.f})
                b.tube(Amber, {0, 1.01f, 0}, Vec3{0, 1.15f, 0} + axis * (side * .15f), .022f);
    });
    const auto shotgun = cast.load("g_shot1.mdl");
    const auto ward = cast.load("invulner.mdl");
    const Cast::Loaded armour = cast.load("armor.mdl"), superShotgun = cast.load("g_shot.mdl"),
                       nailgun = cast.load("g_nail.mdl"), superNailgun = cast.load("g_nail2.mdl"),
                       grenades = cast.load("g_rock.mdl"), launcher = cast.load("g_rock2.mdl"),
                       thunderbolt = cast.load("g_light.mdl"), silverKey = cast.load("m_s_key.mdl"),
                       goldKey = cast.load("m_g_key.mdl");
    scene.slots.items = static_cast<unsigned>(scene.placements.size());
    for (std::size_t i = 0; i < pickups.size(); ++i) {
        const unsigned slot = cast.slot();
        if (!scene.includes(pickupRooms[i]))
            continue;
        const auto &pickup = pickups[i];
        switch (pickup.item) {
        case Item::Health:
            cast.show(health, slot);
            break;
        case Item::Shells:
            cast.show(shells, slot);
            break;
        case Item::Nails:
            cast.show(nails, slot);
            break;
        case Item::Rockets:
            cast.show(rockets, slot);
            break;
        case Item::Cells:
            cast.show(cells, slot);
            break;
        case Item::SuperNailgun:
            cast.show(superNailgun, slot);
            break;
        case Item::GrenadeLauncher:
            cast.show(grenades, slot);
            break;
        case Item::Thunderbolt:
            cast.show(thunderbolt, slot);
            break;
        case Item::Ward:
            cast.show(ward, slot);
            break;
        case Item::Armour:
            cast.show(armour, slot);
            break;
        case Item::Shotgun:
            cast.show(shotgun, slot);
            break;
        case Item::SuperShotgun:
            cast.show(superShotgun, slot);
            break;
        case Item::Nailgun:
            cast.show(nailgun, slot);
            break;
        case Item::RocketLauncher:
            cast.show(launcher, slot);
            break;
        case Item::Keycard:
            cast.show(locator, slot);
            // A card where there are machines to read it, a silver key in the foundry, a gold one in the
            // temple and in the inferno.
            if (const int level = sectors[static_cast<std::size_t>(sectorAt(pickup.at))].level;
                level == levels::Base || level == levels::Glacier || level == levels::Orbital)
                cast.show(keycard, slot);
            else
                cast.show(level == levels::Foundry ? silverKey : goldKey, slot);
            break;
        case Item::Count:
            break;
        }
    }

    // ---- The backpacks that fallen enemies leave ----
    const Cast::Loaded pack = cast.load("backpack.mdl");
    scene.slots.packs = static_cast<unsigned>(scene.placements.size());
    for (unsigned i = 0; i < kPacks; ++i)
        cast.show(pack, cast.slot());

    // ---- The weapons in the player's hands share one placement; their shot runs back into the rest ----
    scene.slots.weapon = cast.slot();
    for (std::size_t i = 0; i < guns.size(); ++i) {
        progress(loaded++ / animated);
        const Clip shot{0, guns[i].frames};
        cast.show(cast.load(guns[i].model, Stance::Held, {&shot, 1}, 1, kWeaponSkin, cast.detailSubdiv()), scene.slots.weapon,
                  static_cast<unsigned>(i) * kGunPictures, 16);
    }

    // ---- The player himself, for mirrors ----
    scene.slots.body = cast.slot();
    cast.show(cast.load("player.mdl", Stance::Standing, kBodyClips, kBodyClips.size()), scene.slots.body, 0, 8 | 32);

    // ---- Enemy fire: picture 0 is a glowing bolt along +X, picture 1 a grenade ----
    const Cast::Loaded rod = cast.load("bolt_plasma.mdl"), grenade = cast.load("grenade.mdl"),
                       pod = cast.load("v_spike.mdl"), gib = cast.load("zom_gib.mdl");
    scene.slots.bolts = static_cast<unsigned>(scene.placements.size());
    for (unsigned i = 0; i < kBolts; ++i) {
        const unsigned slot = cast.slot();
        cast.show(rod, slot);
        cast.show(grenade, slot, 1);
        cast.show(pod, slot, 2);
        cast.show(gib, slot, 3);
    }

    // ---- Scorch marks: a dark disc facing +X ----
    scene.slots.marks = cast.slots(cast.make([](Builder &b) {
        b.tube(Black, {-.004f, 0, 0}, {0, 0, 0}, .07f, 10);
        b.tube(Black, {-.003f, 0, 0}, {.002f, 0, 0}, .03f, 8);
    }),
                                   kMarks);

    // Both fluids share the same meshes and placement pool. Only the active frame is drawn.
    const auto fluidSlots = [&](Cast::Parts parts, unsigned count) {
        const unsigned first = cast.slots(parts, count);
        for (auto &part : parts.instances) {
            part.albedo = {.18f, .92f, .012f};
            part.reflectivity = .13f;
        }
        for (unsigned i = 0; i < count; ++i)
            cast.show(parts, first + i, static_cast<unsigned>(WoundFluid::Acid));
        return first;
    };
    scene.slots.stains = fluidSlots(cast.make([](Builder &b) {
        b.tube(Blood, {-.002f, 0, 0}, {0, 0, 0}, .12f, 9);
        b.tube(Blood, {-.002f, .105f, .04f}, {0, .105f, .04f}, .065f, 7);
        b.tube(Blood, {-.002f, -.11f, -.095f}, {0, -.11f, -.095f}, .028f, 6);
    }),
                                    kStains);
    scene.slots.drops = fluidSlots(cast.make([](Builder &b) { b.ball(Blood, {}, .035f); }), kDrops);

    // ---- Loose props: a crate is a cube of one metre that its placement stretches to size ----
    const Cast::Loaded fuel = cast.load("prop_fuel.mdl"), drum = cast.load("prop_drum.mdl"),
                       box = cast.load("prop_crate.mdl");
    scene.slots.props = static_cast<unsigned>(scene.placements.size());
    for (const Prop &prop : scene.props) {
        const auto slot = cast.slot();
        // Props of other levels only keep their slot, so that placement numbers never change.
        if (scene.includes(sectorAt(prop.base)))
            cast.show(prop.kind == Prop::Kind::Fuel ? fuel : prop.kind == Prop::Kind::Drum ? drum : box, slot);
    }

    // ---- The player's rockets (picture 0) and grenades (picture 1) ----
    const Cast::Loaded missile = cast.load("missile.mdl");
    scene.slots.rockets = static_cast<unsigned>(scene.placements.size());
    for (unsigned i = 0; i < kRockets; ++i) {
        const unsigned slot = cast.slot();
        cast.show(missile, slot);
        cast.show(grenade, slot, 1);
    }

    // Keep the placement slots in checkpoint order. Fire and smoke are volumes, not mesh instances.
    scene.slots.puffs = static_cast<unsigned>(scene.placements.size());
    scene.placements.resize(scene.placements.size() + kPuffs);
    scene.slots.sparks =
        cast.slots(cast.make([](Builder &b) { b.tube(Amber, {-.5f, 0, 0}, {.5f, 0, 0}, .012f, 5); }), kSparks);
    scene.slots.debris = cast.slots(cast.make([](Builder &b) {
        b.box(Black, {}, {.16f, .1f, .12f});
        b.box(Gunmetal, {.05f, .03f, 0}, {.1f, .1f, .16f});
    }),
                                    kDebris);

    // Pictures 3 to 5 come out of a broken capsule.
    for (unsigned frame = 3; frame <= 5; ++frame) {
        auto shard = cast.make([&](Builder &b) {
            if (frame == 3) {
                // Curved tempered containment-glass shard
                const Vec3 a{-.11f, 0, -.04f}, c{.12f, .02f, -.03f}, d{.02f, .04f, .05f}, tip{-.02f, .28f, .02f};
                b.triangle(Glass, a, tip, c);
                b.triangle(Glass, c, tip, d);
                b.triangle(Glass, d, tip, a);
                b.triangle(Glass, a, c, d);
            } else {
                // Glowing pressurized bio-gel globule (Jade for A-07, Violet for A-08)
                b.ball(frame == 4 ? Jade : Violet, {0, .05f, 0}, .058f);
            }
        });
        for (unsigned n = 0; n < kDebris; ++n)
            cast.show(shard, scene.slots.debris + n, frame);
    }
    // Picture 6 is an empty shell, picture 7 a splinter of a wall.
    const auto shell = cast.make([](Builder &b) {
        b.tube(Gold, {-.034f, 0, 0}, {-.014f, 0, 0}, .0125f, 8);
        b.tube(Crimson, {-.014f, 0, 0}, {.034f, 0, 0}, .0115f, 8);
    });
    const auto splinter = cast.make([](Builder &b) {
        const Vec3 a{-.02f, 0, -.012f}, c{.022f, 0, -.008f}, d{0, .004f, .017f}, tip{.006f, .024f, 0};
        b.triangle(Cobble, a, tip, c);
        b.triangle(Cobble, c, tip, d);
        b.triangle(Cobble, d, tip, a);
        b.triangle(Cobble, a, c, d);
    });
    for (unsigned n = 0; n < kDebris; ++n) {
        cast.show(shell, scene.slots.debris + n, 6);
        cast.show(splinter, scene.slots.debris + n, 7);
    }
    // ---- The arc of the thunderbolt: one metre along +X, stretched to its length ----
    scene.slots.beam = cast.slot();
    cast.show(cast.make([](Builder &b) {
        b.tube(Arc, {}, {1, 0, 0}, .022f, 6);
        b.tube(Ivory, {}, {1, 0, 0}, .008f, 5);
    }),
              scene.slots.beam);
    return fish;
}
