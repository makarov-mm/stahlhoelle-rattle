#include "levels/ScenePlan.h"
#include "game/ai/Garrison.h"
#include "levels/Objectives.h"
#include "platform/RattleLink.h"
#include "world/Builder.h"
#include "world/SceneryMotion.h"
#include "world/Twin.h"

#include <algorithm>
#include <bit>
#include <span>
#include <stdexcept>
#include <string>

namespace {
// The files in rattle/stahl/src repeat these numbers.
static_assert(Wall == 0 && Iron == 1 && Gunmetal == 2 && Walkway == 3 && Copper == 4 && Stripe == 5 && Water == 6 &&
              Ivory == 7 && Jade == 8 && Amber == 9 && Red == 10 && Violet == 11 && Mark == 12 && Tile == 13 &&
              Black == 14 && RotorSteel == 15 && RotorCopper == 16 && Glass == 17 && Silver == 18 && Pearl == 19 &&
              Slate == 20 && Olive == 21 && Crimson == 22 && Enamel == 23 && Panel == 24 && BasinTile == 25 &&
              Coolant == 26 && Interlock == 27 && Planet == 28 && Dawn == 29 && Starfield == 30 && Rift == 31 &&
              Arc == 32 && Brick == 33 && Soot == 34 && Planks == 35 && Timber == 36 && Rust == 37 && Cobble == 38 &&
              Plaster == 39 && Ember == 40 && Sandstone == 41 && Marble == 42 && Mossy == 43 && Gold == 44 &&
              Lava == 45 && Snow == 46 && Ice == 47 && Basalt == 48 && Flesh == 49 && Blood == 50);
static_assert(int(Motion::Fixed) == 0 && int(Motion::Rotor) == 2 && int(Motion::Fan) == 3 && int(Motion::Lift) == 4 &&
              int(Motion::SpikeRotor) == 5 && int(Motion::Pendant) == 6 && int(Motion::Cable) == 7 &&
              int(Motion::Capsule) == 8 && int(Motion::BreachedCapsule) == 9 && int(Motion::Decoration) == 10 &&
              int(Motion::PumpWater) == 11 && int(Motion::PumpGate) == 12 && int(Motion::PourSurface) == 13 &&
              int(Motion::PourBarrier) == 14 && int(Motion::PourStream) == 15 && int(Motion::Door) == 16);
static_assert(int(SceneLoop::IncubatorA) == 0 && int(SceneLoop::IncubatorB) == 1 && int(SceneLoop::Monitor) == 2 &&
              int(SceneLoop::Observer) == 3 && int(SceneLoop::Foundry) == 4 && int(SceneLoop::Scales) == 5 &&
              int(SceneLoop::Ice) == 6 && int(SceneLoop::Orbit) == 7 && int(SceneLoop::Heart) == 8 &&
              int(SceneLoop::Chains) == 9 && int(SceneLoop::Reservoir) == 10 && int(SceneLoop::Archive) == 11 &&
              int(SceneLoop::Crown) == 12 && int(SceneLoop::FirstPortal) == 13);
static_assert(int(Prop::Kind::Fuel) == 0 && int(Prop::Kind::Drum) == 1 && int(Prop::Kind::Crate) == 2);
static_assert(floorY == 1.2f && storeyPitch == 10.4f && doorHeight == 3.5f && doorHalfWidth == 1.9f &&
              kPortalHeight == 2.8f && Scene::kMaxPods == 64);
static_assert(kTurbineHub == Vec3{0, 4.95f, -16.95f} && gpu::kPoolHalfX == 6.f && gpu::kPoolHalfZ == 17.333333f &&
              gpu::kWaterY == .26f && scenery::kSparks == 64);

// The kinds of parts, in the order of canvas.rs.
enum class Part {
    Room,
    Group,
    Still,
    Box,
    Solid,
    Wall,
    Block,
    HiddenWall,
    Tube,
    Quad,
    Triangle,
    Ring,
    Oval,
    Bend,
    Label,
    Plaque,
    Model,
    Specimen,
    Light,
    Decoration,
    Emitter,
    Hearth,
    Pool,
    Ladder,
    Lift,
    Rotor,
    Pod,
    Terminal,
    Rig,
    Door,
    Casting,
    Pump
};

// Reads the parts of a level and gives them to a builder.
class PartReader {
    Builder &b_;
    Scene &scene_ = b_.scene;
    std::span<const unsigned> words_;

    unsigned word() {
        if (words_.empty())
            throw std::runtime_error("Truncated level from the Rattle worker");
        const unsigned value = words_.front();
        words_ = words_.subspan(1);
        return value;
    }
    unsigned below(std::size_t limit) {
        const unsigned value = word();
        if (value >= limit)
            throw std::runtime_error("Number out of range in a level from the Rattle worker");
        return value;
    }
    bool flag() { return below(2) != 0; }
    float real() { return std::bit_cast<float>(word()); }
    Vec3 vector() {
        const float x = real(), y = real(), z = real();
        return {x, y, z};
    }
    template <std::size_t N> std::array<Vec3, N> vectors() {
        std::array<Vec3, N> all;
        for (Vec3 &v : all)
            v = vector();
        return all;
    }
    Finish finish() { return static_cast<Finish>(below(Finish::Count)); }
    int room() { return static_cast<int>(below(sectors.size())); }
    int sides() {
        const unsigned value = word();
        if (value < 3 || value > 256)
            throw std::runtime_error("Unsupported outline from the Rattle worker");
        return static_cast<int>(value);
    }
    Frame frame() {
        const auto [origin, normal] = vectors<2>();
        return facing(origin, normal);
    }
    // Four characters to a word. A text without any stands for the name of a room.
    std::string text() {
        const unsigned length = word();
        if (length == 0)
            return std::string(sectors[room()].name);
        std::string text;
        for (unsigned i = 0, four = 0; i < length; ++i, four >>= 8) {
            if (i % 4 == 0)
                four = word();
            text.push_back(static_cast<char>(four & 255));
        }
        return text;
    }

    // Starts a group that moves with thing number `slot` of its kind.
    void group() {
        const auto motion = static_cast<Motion>(below(static_cast<std::size_t>(Motion::Placed)));
        const int other = room();
        const unsigned slot = word();
        const std::size_t things = motion == Motion::Lift              ? scene_.lifts.size()
                                   : motion == Motion::SpikeRotor      ? scene_.rotors.size()
                                   : motion == Motion::Decoration      ? scene_.decorations.size()
                                   : motion == Motion::Capsule         ? scene_.pods.size()
                                   : motion == Motion::BreachedCapsule ? scene_.pods.size()
                                                                       : doorCount;
        if (slot >= things)
            throw std::runtime_error("Number out of range in a level from the Rattle worker");
        b_.group(b_.room, motion, other, slot, vector());
    }

    void box(bool solid) {
        const Finish f = finish();
        const auto [centre, size] = vectors<2>();
        b_.box(f, centre, size, solid);
    }

    void block() {
        const auto [a, b] = vectors<2>();
        b_.block(a, b);
    }

    void part() {
        switch (const auto kind = static_cast<Part>(word()); kind) {
        case Part::Room:
            return b_.group(room());
        case Part::Group:
            return group();
        case Part::Still:
            return b_.group(b_.room);
        case Part::Box:
            return box(false);
        case Part::Wall:
            scene_.walls.push_back(scene_.collision.size());
            return box(true);
        case Part::Solid:
            return box(true);
        case Part::HiddenWall:
            scene_.walls.push_back(scene_.collision.size());
            return block();
        case Part::Block:
            return block();
        case Part::Tube: {
            const Finish f = finish();
            const auto [a, b] = vectors<2>();
            const float radius = real();
            return b_.tube(f, a, b, radius, sides());
        }
        case Part::Quad: {
            const Finish f = finish();
            const auto [a, b, c, d] = vectors<4>();
            return b_.quad(f, a, b, c, d);
        }
        case Part::Triangle: {
            const Finish f = finish();
            const auto [a, b, c] = vectors<3>();
            return b_.triangle(f, a, b, c);
        }
        case Part::Ring: {
            const Finish f = finish();
            const Frame at = frame();
            const Vec3 centre = vector();
            const float radius = real(), width = real();
            return b_.ring(f, at, centre, radius, width, sides());
        }
        case Part::Oval: {
            const Finish f = finish();
            const Frame at = frame();
            const auto [centre, radii] = vectors<2>();
            return b_.oval(f, at, centre, radii, sides());
        }
        case Part::Bend: {
            const Finish f = finish();
            const Frame at = frame();
            const auto [a, control, end] = vectors<3>();
            const float radius = real();
            return b_.bend(f, at, a, control, end, radius, real());
        }
        case Part::Label: {
            const Finish f = finish();
            const auto [centre, normal] = vectors<2>();
            const float pixel = real();
            return b_.label(f, text(), centre, normal, pixel);
        }
        case Part::Plaque: {
            const Frame wall = frame();
            const float y = real(), pixel = real();
            return b_.plaque(text(), wall, y, pixel);
        }
        case Part::Model: {
            const Frame at = frame();
            const float brightness = real();
            return b_.model(text(), at, brightness);
        }
        case Part::Specimen: {
            constexpr std::array models{"specimen_a07", "specimen_a08", "specimen_a09"};
            static_assert(models.size() == kSpecimenBreeds.size());
            const auto profile = specimenProfile(b_.room, scene_.pods.at(scene_.pods.size() - 1).mature);
            return b_.model(models[profile.variant - 1], frame(), .8f); // the lamps of the capsule are strong
        }
        case Part::Light: {
            const auto [at, colour] = vectors<2>();
            const float radius = real();
            return b_.light(at, colour, radius, flag());
        }
        default:
            return record(kind);
        }
    }

    // Things that the game has to know about. The next obstacle belongs to a lift or a door.
    void record(Part kind) {
        switch (kind) {
        case Part::Decoration: {
            const auto sample = scenery::motion(below(scenery::kMotions));
            const auto [origin, x, y, z] = vectors<4>();
            const float phase = real();
            const unsigned pod = below(Scene::kMaxPods + 1); // counted from 1
            scene_.decorations.push_back(
                {{.origin = origin, .x = x, .y = y, .z = z}, sample, phase, pod ? 1ull << (pod - 1) : 0});
            return;
        }
        case Part::Emitter: {
            const auto loop = static_cast<SceneLoop>(below(kSceneLoops));
            const Vec3 at = vector();
            const float halfDistance = real();
            scene_.emitters.push_back({loop, at, halfDistance, static_cast<int>(below(Scene::kMaxPods + 1)) - 1});
            return;
        }
        case Part::Hearth:
            scene_.hearths.push_back({b_.room, vector()});
            return;
        case Part::Pool: {
            const Vec3 centre = vector();
            const float halfX = real(), halfZ = real();
            scene_.pools.push_back({b_.room, centre, halfX, halfZ});
            return;
        }
        case Part::Ladder:
            scene_.ladders.push_back(vector());
            return;
        case Part::Lift: {
            const Vec3 base = vector();
            scene_.lifts.push_back({scene_.collision.size(), base.y, 0, 0, real(), base.x, 0, 0});
            return;
        }
        case Part::Rotor: {
            const Vec3 hub = vector();
            scene_.rotors.push_back({b_.room, hub, real()});
            return;
        }
        case Part::Pod: {
            const auto [centre, forward, landing] = vectors<3>();
            const bool mature = flag(), behindWall = flag();
            scene_.pods.push_back({b_.room, centre, forward, landing, mature, behindWall});
            return;
        }
        case Part::Terminal:
            return b_.terminal(frame());
        case Part::Rig:
            scene_.rigs[sectors[b_.room].level] = {b_.room, vector()};
            return;
        case Part::Door:
            scene_.doorColliders[below(doorCount)] = scene_.collision.size();
            return;
        case Part::Casting:
            return casting();
        case Part::Pump:
            return pump();
        default:
            throw std::runtime_error("Unknown part from the Rattle worker");
        }
    }

    // The next obstacle keeps people off the bed.
    void casting() {
        const auto [control, nearStair, farStair, across, ascent, lo, hi] = vectors<7>();
        scene_.casting = {.room = b_.room,
                          .control = control,
                          .nearStair = nearStair,
                          .farStair = farStair,
                          .across = across,
                          .ascent = ascent,
                          .channel = {lo, hi},
                          .barrier = scene_.collision.size()};
    }

    // The next pool belongs to the hall, and the next obstacle is its gate.
    void pump() {
        const auto [centre, control, overlook, lowerCache, first, second, west, east] = vectors<8>();
        scene_.pump = {.room = b_.room,
                       .centre = centre,
                       .control = control,
                       .overlook = overlook,
                       .lowerCache = lowerCache,
                       .firstLanding = first,
                       .secondLanding = second,
                       .pool = scene_.pools.size(),
                       .channelExits = {west, east}};
        if (scene_.arenaLevel != levels::Reservoir)
            scene_.pump.gate = scene_.collision.size();
    }

  public:
    PartReader(Builder &b, std::span<const unsigned> words) : b_(b), words_(words) {}
    void readAll() {
        while (!words_.empty())
            part();
        if (scene_.casting.barrier)
            scene_.casting.closed = scene_.collision.at(scene_.casting.barrier);
        if (scene_.pump.gate)
            scene_.pump.closed = scene_.collision.at(scene_.pump.gate);
    }
};
} // namespace

ScenePlan::ScenePlan(int level, int arenaLevel) {
    const unsigned id = Twin::nextId();
    rattle::Writer to(rattle::Request::Build);
    to(campaignSeed, level + 1, arenaLevel + 1, id);
    for (const Arrival &arrival : kArrivals)
        to(arrival.feet, arrival.yaw);
    const auto build = [&](const Breed &breed) {
        for (const Clip &clip : breed.clips)
            to(clip.count);
        to(breed.health, breed.halfWidth, breed.height);
    };
    std::ranges::for_each(breeds, build);
    std::ranges::for_each(kSpecimenBreeds, build);
    const auto reply = rattle::exchange(to.bytes);

    rattle::Reader from(reply);
    parts_.resize(from.count());
    for (unsigned &word : parts_)
        word = from.word();
    metalDecks.resize(from.count());
    for (std::size_t &deck : metalDecks)
        deck = from.word();
    if (from.count() != sector::count)
        throw std::runtime_error("Level of the wrong size from the Rattle worker");
    for (std::size_t room = 0; room < sector::count; ++room)
        arenaRooms.set(room, from.flag());
    pictures.resize(from.count(7));
    for (Picture &picture : pictures) {
        picture.room = static_cast<int>(from.below(sector::count));
        picture.at = from.vector();
        picture.normal = from.vector();
    }
    props.resize(from.count(6));
    for (Prop &prop : props) {
        prop.kind = static_cast<Prop::Kind>(from.below(3));
        prop.base = from.vector();
        prop.half = from.real();
        prop.height = from.real();
    }
    pickups_.resize(from.count(4));
    for (Pickup &pickup : pickups_) {
        pickup.item = static_cast<Item>(from.below(static_cast<std::size_t>(Item::Count)));
        pickup.at = from.vector();
    }
    patrols_.resize(from.count(6));
    for (Patrol &patrol : patrols_) {
        patrol.post = from.vector();
        patrol.beat = from.vector();
    }
    if (pickups_.size() != pickupCount || patrols_.size() != enemyCount)
        throw std::runtime_error("Level of the wrong size from the Rattle worker");
    from.finish();
    twin = std::make_shared<const Twin>(id);
}

void ScenePlan::build(Builder &b) const { PartReader(b, parts_).readAll(); }

void ScenePlan::populate() const {
    pickups = pickups_;
    std::ranges::transform(pickups, pickupRooms.begin(), [](const Pickup &p) { return sectorAt(p.at); });
    for (std::size_t i = 0; i < spawns.size(); ++i) {
        spawns[i].post = patrols_[i].post;
        spawns[i].beat = patrols_[i].beat;
    }
}
