#pragma once
// The level as the renderer and the player see it: meshes grouped into instances, collision boxes and lamps.

#include "audio/SceneryAudio.h"
#include "shaders/shared.h"
#include "levels/Level.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace rattle {
class Ticket;
}

struct Vertex {
    Vec3 position, normal;
    float u{}, v{}; // position on the skin of a model, 0..1
};
static_assert(sizeof(Vertex) == gpu::kVertexStride * sizeof(float));

struct Mesh {
    std::vector<Vertex> vertices;
    std::vector<std::uint32_t> indices;
    std::shared_ptr<const std::vector<std::uint32_t>> shared; // used instead of `indices` by the poses of one model

    [[nodiscard]] const std::vector<std::uint32_t> &triangles() const { return shared ? *shared : indices; }
};

using SharedMesh = std::shared_ptr<const Mesh>;

// The picture stretched over a model: `width` x `height` texels starting at Scene::texels[first].
// The skins of characters continue with their mip levels and have a second picture at `surface`.
struct Skin {
    std::uint32_t first{}, width{}, height{}, surface{};
};

// How the renderer places an instance every frame.
enum class Motion {
    Fixed,
    Mission,
    Rotor, // the intake turbine
    Fan,   // spins about the Z axis through Instance::pivot
    Lift,
    SpikeRotor,
    Pendant,
    Cable,
    Capsule,
    BreachedCapsule,
    Decoration, // render-only motion in the local frame of an exhibit
    PumpWater,
    PumpGate,
    PourSurface,
    PourBarrier,
    PourStream,
    Door,  // rises by the lift of door Instance::motionIndex
    Placed // follows Scene::placements[Instance::motionIndex] and shows only while that shows Instance::frame
};

struct Instance {
    std::uint32_t mesh;
    Vec3 albedo;
    float reflectivity;
    std::uint32_t material; // gpu::k* material id
    std::uint32_t mask;     // ray visibility mask
    Motion motion;
    int firstRoom, lastRoom; // drawn while the player is in or next to one of these sectors
    unsigned motionIndex{};  // door or placement number
    Vec3 pivot{};            // fan hub, or the centre of a window onto the sky
    unsigned frame{};        // key frame of a placed model
    Skin skin{};             // none for procedural geometry
};

// Where the game has put something that moves: an enemy, an item, the weapon, a bolt, a scorch mark.
struct Placement {
    bool shown{};
    unsigned frame{}; // key frame on show
    int room = -1;    // drawn from this sector and its neighbours; negative: from everywhere
    Vec3 origin{}, x{1, 0, 0}, y{0, 1, 0}, z{0, 0, 1}; // where the local axes point

    // Upright, with local +X turned by `yaw` about Y: X goes to (cos yaw, 0, sin yaw).
    void stand(Vec3 at, float yaw);
    [[nodiscard]] Vec3 toLocal(Vec3 v) const {
        return {dot(v, x) / dot(x, x), dot(v, y) / dot(y, y), dot(v, z) / dot(z, z)};
    }
    [[nodiscard]] Vec3 toWorld(Vec3 v) const { return x * v.x + y * v.y + z * v.z; }
    // With local +X along `direction` and the other two axes anywhere across it.
    void aim(Vec3 at, Vec3 direction);
    friend bool operator==(const Placement &, const Placement &) = default;
};

struct Decoration {
    using Sample = Placement (*)(float seconds, Vec3 localPlayer, float phase);
    Placement frame;
    Sample sample;
    float phase;
    std::uint64_t podMask{};
    [[nodiscard]] Placement pose(float seconds, Vec3 playerEye) const;
};

// Axis-aligned collision box.
struct Box {
    Vec3 lo, hi;

    // Distance at which the ray enters the box, or `limit` if it does not before that.
    [[nodiscard]] float enteredBy(Vec3 origin, Vec3 direction, float limit) const;
};

// Something loose that the physics pushes about: a barrel of fuel (which blows up when shot), an empty
// drum or a crate.
struct Prop {
    enum class Kind { Fuel, Drum, Crate };
    Kind kind;
    Vec3 base;    // middle of its underside, where it stands at the start
    float half;   // radius of a barrel, half the side of a crate
    float height; // metres
};

// A decorative water surface that answers to shots and footsteps.
struct PoolSurface {
    int room;
    Vec3 center; // on the surface
    float w, d;  // half extents along X and Z
};

// Groups of Scene::placements; each number is the first placement of its group.
struct Slots {
    unsigned enemies{}, items{}, weapon{}, bolts{}, marks{}, props{}, rockets{}, puffs{}, sparks{}, debris{}, beam{},
        body{}, infected{}, corpses{}, packs{}, stains{}, drops{};
};
inline constexpr unsigned kStains = 64, kDrops = 32;
inline constexpr unsigned kBolts = 8, kMarks = 24, kRockets = 6, kPuffs = gpu::kPuffs, kSparks = 32, kDebris = 16;
// Puff placements encode cooling in the frame number, independently of mesh animation.
inline constexpr unsigned kPuffAges = 256;

// Render-only objects have no save-slot IDs. Their poses are rebuilt from mode rules.
enum class Exhibit : unsigned { Shop, Generator, Container, Ring, Column, Spark, Debris, Count };
struct Scene {
    struct ServiceRig {
        int room = -1;
        Vec3 lamp{};
    };
    struct Pod {
        int room = -1;
        Vec3 centre{};
        Vec3 forward{};
        Vec3 landing{};
        bool mature{};
        bool behindWall{};
    };
    static constexpr unsigned kMaxPods = 64;
    std::array<ServiceRig, kLevels> rigs{};
    std::vector<Pod> pods;
    unsigned brokenLights{};
    std::uint64_t openPods{};
    float cableAngle{};
    unsigned decal_slot(unsigned base, unsigned capacity, unsigned &cursor, Vec3 at) const;

    static constexpr unsigned exhibitCount = 16;
    std::array<Placement, exhibitCount> exhibits{};

    // ---- Things that move: written by the game every tick ----
    std::vector<Placement> placements;
    Slots slots;
    int arenaLevel = -1;
    // Negative only for whole-campaign verification and multi-level camera scripts.
    int loadedLevel = -1;
    [[nodiscard]] bool includes(int room) const { return loadedLevel < 0 || sectors[room].level == loadedLevel; }
    SectorSet arenaRooms = ~SectorSet{};
    struct PumpHall {
        int room = -1;
        Vec3 centre{}, control{}, overlook{}, lowerCache{}, firstLanding{}, secondLanding{};
        std::size_t pool{}, gate{};
        Box closed{};
        float depth{};
    } pump;
    struct CastingFloor {
        int room = -1;
        Vec3 control{}, nearStair{}, farStair{}, across{}, ascent{};
        Box channel{}, closed{};
        std::size_t barrier{};
        float depth{};
    } casting;
    void setPour(float amount);
    void setPumpDepth(float depth);
    std::vector<std::size_t> metalDecks; // collision indices in ascending order
    struct Hearth {
        int room;
        Vec3 origin;
    };
    std::vector<Hearth> hearths;
    [[nodiscard]] StepSurface foot_surface(Vec3 feet) const;
    unsigned revision{};            // counts the changes to `placements`
    std::vector<gpu::Lamp> flashes; // short-lived lights: muzzle flashes, bolts, impacts

    // Changes placement `slot` and counts the change.
    void place(unsigned slot, const Placement &placement);

    struct Hit {
        float distance;
        Vec3 normal;     // of the surface that was hit
        std::size_t box; // index in `collision`; meaningless if nothing was hit
    };
    // Distance along the ray to the nearest static obstacle, or `limit` if there is none before it.
    [[nodiscard]] float castRay(Vec3 origin, Vec3 direction, float limit) const;
    // The same with the surface normal; the normal is zero if nothing was hit.
    [[nodiscard]] Hit strike(Vec3 origin, Vec3 direction, float limit) const;
    // Whether the ray meets a loose prop before `distance`. Then `distance` becomes the one to the prop.
    [[nodiscard]] bool strikeProp(std::size_t, Vec3 origin, Vec3 direction, float &distance, Vec3 &normal) const;

    // ---- Effects ----
    std::array<gpu::vec4, 8> ripples{}; // ring buffer of x, z, start time, strength
    gpu::vec4 activeTerminal{};
    unsigned rippleHead{};
    float rippleClock{}; // stands still while a path-traced image converges
    bool freezeFx{};     // hold the simulation for a still capture

    // Starts a ripple on a decorative pool.
    void disturb(Vec3 point, float strength);

    // ---- Built once ----
    std::vector<PoolSurface> pools;
    std::array<std::vector<std::size_t>, sector::count> solids; // boxes that can be touched from each sector
    struct Lift {
        std::size_t collider;
        float base, startX;      // where its underside and its middle are at the start
        float offset{}, shift{}; // how far it has gone up, and along X
    };
    std::vector<Lift> lifts;
    // Puts a door's panel, or a lift, where it is now.
    void raiseDoor(std::size_t door, float height);
    void moveLift(Lift &, float up, float along);
    // Four arms with spikes that turn at knee height.
    struct SpikeRotor {
        int room;
        Vec3 hub;
        float phase;
        Placement pose(float time) const;
        Vec3 lamp(const Placement &pose) const;
    };
    std::vector<SpikeRotor> rotors;
    struct SceneryMount {
        std::string model;
        Vec3 albedo{1, 1, 1};
        Motion motion = Motion::Fixed;
        int firstRoom = 0, lastRoom = 0;
        unsigned motionIndex{};
        Placement frame{}; // not used by decorations, which have a moving frame of their own
    };
    std::vector<Decoration> decorations;
    std::vector<SceneryMount> sceneryMounts;
    std::vector<SceneEmitter> emitters;
    float machineTime{}; // station elapsed time, shared by geometry, contact and light
    std::vector<Vec3> terminals;
    std::vector<Prop> props;
    std::vector<SharedMesh> meshes;
    std::vector<Instance> instances;
    std::vector<std::uint32_t> texels; // the skins of all models, 0xAABBGGRR in sRGB
    std::vector<Box> collision;
    std::size_t firstMovingBox{};                 // the static boxes are followed by one box per enemy
    std::shared_ptr<const rattle::Ticket> twin;   // the same level in the Rattle worker
    unsigned game{};                              // the number there of the game that this shows
    // Lamps are sorted by sector; lightCounts[r] of them belong to sector r.
    std::vector<gpu::Lamp> lamps;
    std::array<unsigned, sector::count> lightCounts{};
    std::vector<std::size_t> doorColliders = std::vector<std::size_t>(doors.size()); // index of each door's box in `collision`
};

inline constexpr Vec3 kTurbineHub{0, 4.95f, -16.95f};
