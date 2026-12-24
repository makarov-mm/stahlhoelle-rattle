#pragma once
// The loose things of the base: barrels and crates slide and turn on the deck as rigid bodies, are pushed
// by whoever walks into them, thrown by explosions and stopped by walls. Barrels of fuel blow up.

#include "physics/ContactWorld.h"
#include "core/Vec3.h"

#include <cstddef>
#include <span>
#include <vector>

struct Scene;

class Props {
  public:
    // Somebody on foot: props make way for him.
    struct Walker {
        Vec3 feet, velocity;
        float radius, height;
    };
    inline static constexpr std::size_t kNone = ~std::size_t{};

    // Advances the bodies by `dt` and returns where barrels of fuel have just blown up.
    std::vector<Vec3> tick(Scene &scene, std::span<const Walker> walkers, float dt);
    // Distance at which the ray meets a prop, or `limit`; `which` receives its number or kNone.
    [[nodiscard]] float nearest(Vec3 origin, Vec3 direction, float limit, std::size_t *which = nullptr,
                                Vec3 *normal = nullptr) const;
    // A shot or a blow of `damage` along `direction`.
    std::vector<std::pair<Vec3, bool>> shards;
    void hit(std::size_t which, Vec3 point, Vec3 direction, float damage);
    // An explosion throws everything within `radius` outwards and sets off the fuel.
    void blast(Vec3 centre, float radius, float damage);

  private:
    friend class Checkpoint;
    struct Item {
        physics::Body body;
        float y{}, fall{}; // height of the underside; speed upwards, m/s
        float health{};    // of a barrel of fuel
        float fuse = -1;   // seconds until it blows up; negative while it is intact
        bool gone{};
    };
    void prepare(const Scene &scene);
    [[nodiscard]] Vec3 middle(std::size_t i) const;

    physics::ContactWorld world_;
    std::vector<Item> items_;                     // one per Scene::props
    std::vector<physics::Body> walls_, walkers_; // the collision boxes of the level; who is on foot
    std::vector<std::size_t> wallIds_;
    std::vector<physics::Body *> bodies_;
    const Scene *scene_{};
};
