#include "tests/CampaignCheck.h"
#include "app/CommandLine.h"
#include "app/Controls.h"
#include "app/GameLoop.h"
#include "app/GameSession.h"
#include "app/GpuHealth.h"
#include "app/Menu.h"
#include "app/PhotoMode.h"
#include "app/Settings.h"
#include "assets/AssetCache.h"
#include "assets/Model.h"
#include "assets/Skin.h"
#include "game/Player.h"
#include "game/Simulation.h"
#include "game/Station.h"
#include "levels/BuildLevel.h"
#include "levels/Campaign.h"
#include "levels/Objectives.h"
#include "platform/RattleLink.h"
#include "render/Bvh.h"
#include "render/Hud.h"
#include "storage/Checkpoint.h"
#include "storage/Records.h"
#include "storage/SaveSlots.h"
#include "world/Builder.h"
#include "world/Scene.h"

#include <algorithm>
#include <bit>
#include <chrono>
#include <cstring>
#include <format>
#include <fstream>
#include <limits>
#include <map>
#include <print>
#include <random>
#include <ranges>
#include <stdexcept>
#include <tuple>

// Lets something happen in a game that only these checks ask for.
struct StationCheck {
    static void explode(Station &game, Scene &scene, Vec3 centre, float radius, float damage) {
        auto request = game.about(scene, Station::Event::Blast);
        request(centre, radius, damage);
        game.consult(scene, request);
    }
    // A fighter of a match, or nobody if `shooter` is negative, wounds another one.
    static void harm(Station &game, Scene &scene, int victim, int shooter, float damage) {
        auto request = game.about(scene, Station::Event::Harm);
        request(victim, shooter + 1, damage);
        game.consult(scene, request);
    }
    static void hear(Station &game, Scene &scene, int source, Vec3 at, float range) {
        auto request = game.about(scene, Station::Event::Hear);
        request(source, at, range);
        game.consult(scene, request);
    }
    // Puts a fighter somewhere, without anything on his mind. The times are those for which he is away, can't shoot
    // or stays where he is.
    static void arrange(Station &game, Scene &scene, int who, Vec3 feet, float yaw, float away, float reload,
                        float hold) {
        auto request = game.about(scene, Station::Event::Arrange);
        request(who, feet, yaw, away, reload, hold);
        game.consult(scene, request);
    }
    // The worker's answer about what is on the fighters' minds.
    static rattle::Bytes minds(const Station &game) {
        rattle::Writer request(rattle::Request::Minds);
        request(game.game_->id());
        return rattle::exchange(request.bytes);
    }
};

namespace {
void require(bool condition, const char *message) {
    if (!condition)
        throw std::runtime_error(message);
}
// Every floor at once. The light characters keep the casts of all floors within reach of a test machine.
Scene buildCampaign(const std::filesystem::path &assets) { return buildBase(assets, {}, -1, false); }
// The shortest way between two places in the Rattle worker, without its start, or nothing.
std::vector<Vec3> route(const Scene &scene, Vec3 from, Vec3 to, float radius = 0) {
    rattle::Writer request(rattle::Request::Route);
    request(scene.twin->id(), from, to, radius);
    const auto reply = rattle::exchange(request.bytes);
    auto answer = rattle::Reader::reply(reply);
    std::vector<Vec3> way(answer.count(3));
    for (Vec3 &point : way)
        answer(point);
    return way;
}

// Hides whatever the last game has left in a scene.
void clear(Scene &scene) { GameSession{}.reset(scene); }

// Kills every enemy who is there.
void slay(Station &game, Scene &scene) {
    for (std::size_t i = 0; i < spawns.size(); ++i) {
        const Box body = scene.collision[scene.firstMovingBox + i];
        if (body.hi.y > body.lo.y)
            StationCheck::explode(game, scene, (body.lo + body.hi) * .5f, .5f, 100000);
    }
}

// Which specimen an enemy has become, or 0 if it is an ordinary one.
unsigned specimenOf(const Scene &scene, std::size_t enemy) {
    const Placement &pose = scene.placements[scene.slots.enemies + enemy];
    const unsigned own = breedOf(spawns[enemy].kind).pictures();
    return pose.shown && pose.frame >= own ? 1 + (pose.frame - own) / kSpecimenPictures : 0;
}

// Breaks a capsule. Returns the number of the enemy that comes out, if there is room for one.
std::optional<std::size_t> release(Station &game, Scene &scene, const Scene::Pod &pod) {
    StationCheck::explode(game, scene, pod.centre + Vec3{0, 1.85f, 0}, .1f, 100);
    for (std::size_t i = 0; i < spawns.size(); ++i)
        if (specimenOf(scene, i) && !spawns[i].crawler)
            return i;
    return {};
}

// Whether nothing stands between two places. A way over the grid is up to 8% longer than the straight line.
bool clearWay(const Scene &scene, Vec3 from, Vec3 to) {
    const auto way = route(scene, from, to);
    float walked = 0;
    for (Vec3 at = from; const Vec3 point : way) {
        walked += std::hypot(point.x - at.x, point.z - at.z);
        at = point;
    }
    return !way.empty() && walked < 1.09f * std::hypot(to.x - from.x, to.z - from.z) + .8f;
}

void checkTerminals(const Scene &scene) {
    constexpr unsigned pageWords = gpu::kTerminalColumns * gpu::kTerminalRows / 4;
    for (const Instance &part : scene.instances) {
        if (part.material != gpu::kTerminal)
            continue;
        const auto offset = part.motionIndex;
        require(offset + 2 * pageWords <= scene.texels.size(), "Missing terminal pages");
        const auto words = std::span{scene.texels}.subspan(offset, 2 * pageWords);
        require(!std::ranges::equal(words.first(pageWords), words.last(pageWords)), "Duplicate terminal pages");
        std::string heading;
        for (unsigned i = 0; i < gpu::kTerminalColumns; ++i)
            heading += char((words[i / 4] >> (8 * (i % 4))) & 255);
        const auto &room = sectors[part.firstRoom];
        require(heading.substr(0, heading.find_last_not_of(' ') + 1) == room.name, "Wrong terminal sector");
    }
}
void checkSceneryAudio(const Scene &scene, const std::filesystem::path &assets) {
    SceneryAudio audio;
    audio.load(assets / "sounds" / "scenery");
    std::array<Stereo, 882> block{};
    std::array<bool, kSceneLoops> heard{};
    for (const auto &source : scene.emitters) {
        const float range = source.halfDistance;
        require(range > 0 && source.attenuation(0) == 1 && source.attenuation(range) == .5f &&
                    source.attenuation(2 * range) < .5f && source.attenuation(3 * range) == 0,
                "Incorrect scenery falloff");
        SceneryMix mix{};
        mix.add(source.loop, source.attenuation(range), 1);
        audio.render(mix, block, 44100);
        float left = 0, right = 0;
        for (auto sample : block) {
            left += std::abs(sample.left);
            right += std::abs(sample.right);
        }
        require(right > left && left > 0, "Missing or incorrectly panned scenery loop");
        heard[static_cast<std::size_t>(source.loop)] = true;
        audio.render({}, block, 44100);
        require(block.back().left == 0 && block.back().right == 0, "Scenery did not fade out on pause");
    }
    require(std::ranges::all_of(heard, [](bool value) { return value; }), "Missing scenery sound source");
}

void checkDecorations(const Scene &scene, RenderScene &renderer) {
    const auto revision = scene.revision;
    for (const Objective &level : objectives) {
        FrameState state{};
        state.room = level.start;
        const auto start = renderer.visibleInstances(state);
        state.time = .13f;
        const auto next = renderer.visibleInstances(state);
        require(start.size() == next.size(), "Animation changed the instance count");
        bool moved = false;
        for (std::size_t i = 0; i < start.size(); ++i) {
            require(start[i].index == next[i].index, "Animation reordered the TLAS");
            if (scene.instances[start[i].index].motion == Motion::Decoration && start[i] != next[i])
                moved = true;
        }
        require(moved, "Missing entrance animation");
        require(next == renderer.visibleInstances(state), "Decoration changed while the clock was stopped");
    }
    for (const auto &part : scene.decorations) {
        for (int i = 0; i < 120; ++i) {
            const auto pose = part.pose(i * .067f, part.frame.origin);
            const float det = dot(cross(pose.x, pose.y), pose.z);
            require(std::isfinite(dot(pose.origin, pose.origin)) && std::isfinite(det) && det > 0,
                    "Invalid decoration transform");
        }
    }
    FrameState gaze{};
    gaze.room = sector::intake;
    gaze.playerEye = {0, 3, -2};
    renderer.changedSoftwarePoses(gaze);
    gaze.playerEye.z = 5;
    require(renderer.changedSoftwarePoses(gaze).has_value(), "Observer ignored a moving player");
    require(!renderer.changedSoftwarePoses(gaze), "Observer drifted while the player stood still");
    require(scene.revision == revision, "Decorations invalidated gameplay state");
}

struct TestSlot {
    std::filesystem::path dir =
        std::filesystem::temp_directory_path() /
        std::format("Stahlhoelle-check-{}", std::chrono::steady_clock::now().time_since_epoch().count());
    TestSlot() { require(std::filesystem::create_directory(dir), "Cannot create isolated test slot"); }
    ~TestSlot() {
        std::error_code ec;
        for (const auto file : {"base.sav", "base.sav.bak", "base.sav.tmp", "base.lock", "settings.cfg",
                                "settings.cfg.tmp", "gpu_health.cfg", "gpu_health.cfg.tmp", "gpu_health.lock", "rt_probe.lock",
                                "base.sav.damaged", "base.sav.bak.damaged"})
            std::filesystem::remove(dir / file, ec);
        std::filesystem::remove(dir, ec);
    }
};

// Enough of the floor plan to tell two campaigns apart.
std::vector<Vec3> doorPlaces() {
    std::vector<Vec3> places;
    for (const Door &door : doors)
        places.push_back({door.x, door.base, door.z});
    return places;
}

// Count reachable rooms on the generated graph, including all optional branches.
SectorSet explore(int from, const DoorSet &closed) {
    SectorSet seen;
    seen.set(from);
    std::vector queue{from};
    for (std::size_t n = 0; n < queue.size(); ++n) {
        const int room = queue[n];
        for (auto index : roomDoors[room]) {
            if (closed[index])
                continue;
            const auto &d = doors[index];
            const int next = d.a == room ? d.b : d.a;
            if (!seen[next]) {
                seen.set(next);
                queue.push_back(next);
            }
        }
    }
    return seen;
}

using Connections = std::vector<std::pair<int, int>>;
auto checkPlan() {
    std::array<Connections, kLevels> connections;
    // Number rooms by physical location so a mere reshuffle of IDs cannot pass the diversity test.
    std::array<int, sector::count> order{}, rank{};
    for (int id = 0; id < sector::count; ++id)
        order[id] = id;
    std::ranges::sort(order, {}, [](int id) {
        const auto &s = sectors[id];
        return std::tuple{s.level, s.x0, s.z0, s.base};
    });
    for (int i = 0; i < sector::count; ++i)
        rank[order[i]] = i;
    for (const auto &d : doors) {
        const auto &a = sectors[d.a], &b = sectors[d.b];
        const Vec3 at{d.x, d.base, d.z};
        const Vec3 normal = d.alongX ? Vec3{0, 0, .1f} : Vec3{.1f, 0, 0};
        const auto left = sectorAt(at - normal), right = sectorAt(at + normal);
        require(a.level == b.level && ((left == d.a && right == d.b) || (left == d.b && right == d.a)),
                "Door does not join the two rooms on its faces");
        const Vec3 jamb = d.alongX ? Vec3{doorHalfWidth, 0, 0} : Vec3{0, 0, doorHalfWidth};
        for (float sign : {-1.f, 1.f}) {
            const auto corner = at + jamb * sign;
            require(a.contains(corner.x, corner.z, .01f) && b.contains(corner.x, corner.z, .01f),
                    "Door frame extends into a missing room corner");
        }
        connections[a.level].emplace_back(std::min(rank[d.a], rank[d.b]), std::max(rank[d.a], rank[d.b]));
    }
    for (std::size_t i = 0; i < sectors.size(); ++i)
        for (const auto &b : std::span(sectors).subspan(i + 1)) {
            const auto &a = sectors[i];
            if (a.level != b.level || a.roof <= b.base || b.roof <= a.base)
                continue;
            for (auto left : {a.hall(), a.bay})
                for (auto right : {b.hall(), b.bay})
                    require(std::min(left.x1, right.x1) - std::max(left.x0, right.x0) < .01f ||
                                std::min(left.z1, right.z1) - std::max(left.z0, right.z0) < .01f,
                            "Overlapping campaign rooms");
        }
    std::array<unsigned, sector::count> suppliesByRoom{};
    std::array<unsigned, sector::count> medkits{};
    for (std::size_t i = 0; i < pickups.size(); ++i) {
        const int room = pickupRooms[i];
        require(++suppliesByRoom[room] <= 2, "Excess pickups in one room");
        if (pickups[i].item == Item::Health)
            require(++medkits[room] == 1, "Duplicate medkit in one room");
    }
    for (int stage = 0; stage < kLevels; ++stage) {
        float x0 = 1e5f, x1 = -x0, z0 = x0, z1 = -x0;
        for (const Sector &s : sectors) {
            if (s.level != stage)
                continue;
            x0 = std::min(x0, s.x0);
            x1 = std::max(x1, s.x1);
            z0 = std::min(z0, s.z0);
            z1 = std::max(z1, s.z1);
        }
        if (x1 - x0 > 2.2f * (z1 - z0))
            throw std::runtime_error(std::format("Elongated floor {} ({} by {}, seed {})", stage+1, x1-x0, z1-z0, campaignSeed));
        auto &edges = connections[stage];
        std::ranges::sort(edges);
        require(std::ssize(edges) - std::ranges::count(sectors, stage, &Sector::level) + 1 >= 6,
                "Too few independent routes");
        require(std::ranges::adjacent_find(edges) == edges.end(), "Repeated doorway");
        const int start = sectorAt(kArrivals[stage].feet);
        const auto &[first, guard, exit, lock, portal] = objectives[stage];
        const auto all = explore(start, {}), beforeKey = explore(start, DoorSet{}.set(lock));
        require(first == start && all.count() == static_cast<std::size_t>(std::ranges::count(sectors, stage, &Sector::level)) &&
                    all.count() == beforeKey.count() + 2 && !beforeKey[guard] && !beforeKey[exit] &&
                    sectorAt(portal) == exit && neighbours[exit].count() == 1 && neighbours[exit][guard],
                "Disconnected rooms or a route around the portal guard");
        int keys = 0;
        for (std::size_t i = 0; i < pickups.size(); ++i)
            if (pickups[i].item == Item::Keycard && sectors[pickupRooms[i]].level == stage) {
                require(beforeKey[pickupRooms[i]] && pickupRooms[i] != start, "Key behind its own lock");
                ++keys;
            }
        require(keys == 1, "Expected one reachable key per level");
    }
    return connections;
}
// The open edge between the two sections of a room with a bay.
struct Join {
    bool alongX;
    Vec3 middle, normal;
};
Join joinOf(const Sector &s) {
    const RoomRect hall = s.hall(), bay = s.bay;
    if (hall.z1 == bay.z0 || hall.z0 == bay.z1) {
        const float x = (std::max(hall.x0, bay.x0) + std::min(hall.x1, bay.x1)) * .5f;
        return {true, {x, 0, std::min(hall.z1, bay.z1)}, {0, 0, 1}};
    }
    const float z = (std::max(hall.z0, bay.z0) + std::min(hall.z1, bay.z1)) * .5f;
    return {false, {std::min(hall.x1, bay.x1), 0, z}, {1, 0, 0}};
}
void checkCompoundRooms(const Scene &scene) {
    std::array<int, kLevels> merged{};
    for (int id = 0; id < std::ssize(sectors); ++id) {
        const auto &s = sectors[id];
        if (!s.compound())
            continue;
        if (s.plots > 1) {
            ++merged[s.level];
            require(s.hall().x1 - s.hall().x0 >= 25.f && s.bay.z1 - s.bay.z0 >= 21.f, "Lost a complete plot");
        } else
            require(s.x1 - s.x0 <= 30.001f && s.z1 - s.z0 <= 25.001f && s.hall().x1 - s.hall().x0 >= 17.999f,
                    "Compound footprint outside compact room budget");
        const auto hall = s.hall();
        const auto middle = s.bay.centre() + Vec3{0, s.base, 0};
        const auto join = joinOf(s);
        const auto seam = join.middle + Vec3{0, s.base, 0};
        const auto normal = join.normal;
        require(sectorAt(middle) == id && sectorAt(s.centre() + Vec3{0, s.base, 0}) == id &&
                    s.contains(seam.x, seam.z, -.4f),
                "A bay changed the logical room at its join");
        for (float x : {s.x0 + .5f, s.x1 - .5f})
            for (float z : {s.z0 + .5f, s.z1 - .5f})
                require(s.contains(x, z) == (hall.contains(x, z) || s.bay.contains(x, z)), "Incorrect room corner");
        require(clearWay(scene, seam - normal, seam + normal), "Solid wall or missing floor at the join");
        // Walls and doors close the outline wherever a step out of one section doesn't lead into the other.
        const auto closed = [&](Vec3 edge, Vec3 out) {
            const Vec3 beyond = edge + out * .5f;
            require(s.contains(beyond.x, beyond.z) || scene.castRay(edge - out, out, 1.f) < 1.f,
                    "Gap in the outline of a room with a bay");
        };
        const float eye = s.base + 1.5f;
        for (const RoomRect &part : {hall, s.bay}) {
            for (float x = part.x0 + .5f; x < part.x1 - .4f; x += .5f) {
                closed({x, eye, part.z0}, {0, 0, -1});
                closed({x, eye, part.z1}, {0, 0, 1});
            }
            for (float z = part.z0 + .5f; z < part.z1 - .4f; z += .5f) {
                closed({part.x0, eye, z}, {-1, 0, 0});
                closed({part.x1, eye, z}, {1, 0, 0});
            }
        }
        if (s.plots > 1) {
            // Cross the demolished wall on both sides of its midpoint, well beyond a doorway's width.
            for (float dz : {-5.f, 5.f}) {
                const auto p = seam + (join.alongX ? Vec3{dz, 0, 0} : Vec3{0, 0, dz});
                require(sectorAt(p) == id && clearWay(scene, p - normal, p + normal),
                        "Former partition blocks the merged hall");
            }
        }
        FrameState state{};
        state.room = id;
        CameraView view{};
        view.eye = middle;
        const auto packet = hudPacket(view, state, scene);
        state.flags |= kMapOverview;
        const auto overview = hudPacket(view, state, scene);
        require(packet.map.x == middle.x && packet.map.y == middle.z && packet.map.z >= 1.5f &&
                    overview.map.z > packet.map.z && overview.counts.x == packet.counts.x,
                "Local map lost player scale or overview lost rooms");
        int selected = 0;
        for (unsigned j = 0; j < packet.counts.x; ++j) {
            if (packet.visits[j].x != 2)
                continue;
            ++selected;
            require(packet.visits[j].z == 1 && packet.nodes[j].x == hall.x0 && packet.nodes[j].z == hall.x1 &&
                        packet.bays[j].x == s.bay.x0 && packet.bays[j].w == s.bay.z1,
                    "Wrong compound outline on HUD");
        }
        require(selected == 1 && packet.counts.x == std::ranges::count(sectors, s.level, &Sector::level),
                "Map counted one room twice or truncated this level");
    }
    require(std::ranges::all_of(merged, [](int n) { return n >= 1 && n <= 5; }), "Missing multi-plot rooms");

    std::println("Open floor joins and single-room HUD outlines: PASS");
}
void checkVerticalPlay(Scene &scene) {
    // Verify 4 stacked horizontal storeys (-1, 0, +1, +2) with normal room heights and 3D navigation across all levels.
    for (int stage = 0; stage < kLevels; ++stage) {
        std::array<int, 4> storeyRooms{};
        int stackedPairs = 0;
        const Vec3 arrival = kArrivals[stage].feet;
        for (int id = 0; id < std::ssize(sectors); ++id) {
            const auto &s = sectors[id];
            if (s.level != stage)
                continue;
            require(s.storey >= -1 && s.storey <= 2, "Sector storey out of range -1..+2");
            if (!s.stairwell) {
                ++storeyRooms[static_cast<std::size_t>(s.storey + 1)];
                if (id != sector::intake)
                    require(s.roof - s.base >= 4.5f && s.roof - s.base <= 10.6f,
                            "Non-stairwell room has inflated multi-storey height");
            }
            for (int other = id + 1; other < std::ssize(sectors); ++other) {
                const auto &t = sectors[other];
                if (t.level != stage || s.stairwell || t.stairwell || s.storey == t.storey)
                    continue;
                const float ox0 = std::max(s.hall().x0, t.hall().x0), ox1 = std::min(s.hall().x1, t.hall().x1);
                const float oz0 = std::max(s.hall().z0, t.hall().z0), oz1 = std::min(s.hall().z1, t.hall().z1);
                if (ox1 - ox0 > 6.f && oz1 - oz0 > 6.f) {
                    const float mx = (ox0 + ox1) * .5f, mz = (oz0 + oz1) * .5f;
                    require(sectorAt({mx, s.base + 1.f, mz}) == id && sectorAt({mx, t.base + 1.f, mz}) == other,
                            "Stacked storeys did not resolve by 3D height");
                    ++stackedPairs;
                }
            }
        }
        require(std::ranges::all_of(storeyRooms, [](int n) { return n >= 4; }), "Missing rooms on one of storeys -1..+2");
        require(stackedPairs >= 4, "Storeys do not stack over a shared footprint");
        for (int targetStorey : {-1, 1, 2}) {
            bool routed = false;
            for (int id = 0; id < std::ssize(sectors) && !routed; ++id) {
                const auto &s = sectors[id];
                if (s.level != stage || s.stairwell || s.storey != targetStorey || id == objectives[stage].portalRoom)
                    continue;
                const Vec3 dest = s.hall().centre() + Vec3{0, s.base, 0};
                const auto way = route(scene, arrival, dest);
                routed = !way.empty() && std::abs(way.back().y - s.base) < .15f;
            }
            if (!routed)
                throw std::runtime_error(
                    std::format("No walkable route from arrival to floor {} on level {}", targetStorey, stage + 1));
        }
    }

    // Walk both flights in both directions in every stairwell.
    for (int stairRoom = sector::firstStairwell; stairRoom < sector::count; ++stairRoom) {
        const auto &st = sectors[stairRoom];
        require(st.stairwell, "Unexpected stairwell index");
        const Vec3 c = st.centre();
        const float y0 = st.base, yMid = y0 + storeyPitch * .5f, y1 = y0 + storeyPitch;
        int lower = 0, upper = 0, crawlers = 0;
        for (auto i : levelPatrols[st.level]) {
            if (spawnRooms[i] != stairRoom)
                continue;
            const auto &spawn = spawns[i];
            lower += std::abs(spawn.post.y - y0) < .01f;
            upper += std::abs(spawn.post.y - y1) < .01f;
            crawlers += spawn.crawler;
            require(std::abs(spawn.post.x - c.x) >= 7.f && spawn.beat.x == spawn.post.x &&
                        spawn.post != spawn.beat && !spawn.portalGuard, "Unsafe stair patrol");
        }
        require(lower == 1 && upper == 1 && crawlers == 1, "Missing stair patrol");
        Player walker;
        const Vec3 lowLanding{c.x - 2.45f, y0, c.z - 5.5f};
        walker.arrive(lowLanding, 0);
        FrameState hudState{};
        hudState.room = stairRoom;
        const auto lowHud = hudPacket(walker.view(1), hudState, scene);
        require(std::abs(lowHud.storey.x - st.storey) < .01f && std::abs(lowHud.storey.z + 1.f) < .01f &&
                    std::abs(lowHud.storey.w - 2.f) < .01f,
                "3D HUD map did not report lower floor and range -1..+2");

        const auto walkTo = [&](Vec3 goal) {
            for (int tick = 0; tick < 650; ++tick) {
                const Vec3 d = goal - walker.position();
                if (std::hypot(d.x, d.z) < .08f)
                    break;
                walker.move(scene, {.strafe = d.x, .advance = -d.z}, kPhysicsStep);
            }
            if (length(goal - walker.position()) > .22f)
                throw std::runtime_error(std::format("Stairwell walk blocked at ({:.2f}, {:.2f}, {:.2f})",
                                                     walker.position().x - c.x, walker.position().y - y0,
                                                     walker.position().z - c.z));
        };
        walkTo({c.x - 2.45f, yMid, c.z + 4.4f});
        walkTo({c.x + 2.45f, yMid, c.z + 4.4f});
        walkTo({c.x + 2.45f, y1, c.z - 5.5f});
        const auto highHud = hudPacket(walker.view(1), hudState, scene);
        require(std::abs(highHud.storey.x - (st.storey + 1)) < .01f &&
                    std::abs(highHud.storey.y - (st.storey + 1)) < .05f,
                "3D HUD map did not switch to upper floor");
        walkTo({c.x + 2.45f, yMid, c.z + 4.4f});
        walkTo({c.x - 2.45f, yMid, c.z + 4.4f});
        walkTo(lowLanding);
    }

    FrameState state{};
    for (std::size_t i = 0; i < pickups.size(); ++i) {
        if (pickups[i].item != Item::Keycard)
            continue;
        const auto room = pickupRooms[i];
        state = {};
        state.room = sectorAt(kArrivals[sectors[room].level].feet);
        scene.place(scene.slots.items + unsigned(i), {.shown = true, .room = room});
        require(hudPacket({}, state, scene).keyPin.w == 0, "Undiscovered key leaked onto the map");
        state.visited.set(room);
        const auto map = hudPacket({}, state, scene);
        require(map.keyPin.w > 0 && map.keyPin.x == pickups[i].at.x && map.keyPin.y == pickups[i].at.z &&
                    std::abs(map.keyPin.z - float(sectors[room].storey)) < .01f,
                "Unclaimed key lost after leaving its room");
        require(std::ranges::count_if(map.visits, [](auto v) { return v.x > 2.5f; }) == 1, "Wrong key room highlighted");
        scene.place(scene.slots.items + unsigned(i), {});
        require(hudPacket({}, state, scene).keyPin.w == 0, "Collected key still highlighted");
    }

    Station sentries;
    for (const auto &arrival : kArrivals)
        sentries.tick(scene, arrival.feet, 0);
    for (std::size_t i = 0; i < spawns.size(); ++i)
        require(specimenOf(scene, i) == (spawns[i].crawler ? kCrawler : 0), "Missing free-roaming stair crawlers");
    bool climbed = false, inverted = false, landed = false;
    for (const auto &pod : scene.pods) {
        if (pod.room == sector::intake || pod.mature)
            continue;
        clear(scene);
        Station game;
        const auto target = pod.landing + pod.forward * 2.f;
        game.tick(scene, target, 0);
        const auto enemy = release(game, scene, pod);
        if (!enemy)
            continue;
        require(specimenOf(scene, *enemy) == kCrawler, "Expected a four-legged specimen");
        const float roomBase = sectors[pod.room].base;
        game.protection = 30;
        for (int j = 0; j < 8 * kPhysicsHz; ++j) {
            game.tick(scene, target, kPhysicsStep);
            const auto &pose = scene.placements[scene.slots.enemies + *enemy];
            climbed |= pose.x.y > .9f && std::abs(pose.y.y) < .1f;
            if (climbed && pose.y.y < -.9f && pose.origin.y > roomBase + 3.f) {
                const auto &box = scene.collision[scene.firstMovingBox + *enemy];
                const Vec3 torso = pose.origin + pose.y * .42f;
                require(length((box.lo + box.hi) * .5f - torso) < .12f, "Inverted target detached from hit box");
                inverted = true;
            }
            if (inverted && pose.y.y > .95f && std::abs(pose.origin.y - roomBase) < .15f) {
                landed = true;
                break;
            }
        }
        if (landed)
            break;
    }
    clear(scene);
    require(climbed && inverted && landed, "Crawler did not complete wall, ceiling and landing route");
    std::println("Layered storeys -1..+2, stairwell traversal, 3D map selection, key memory and crawler traversal: PASS");
}

void checkNearMiss(Scene &scene) {
    // Find a clear firing lane in this seed, with room for a sidestep on the far side of the shot.
    for (std::size_t i = 0; i < spawns.size(); ++i) {
        if (spawns[i].kind != Kind::Grunt)
            continue;
        const Vec3 start = spawns[i].post;
        const int room = spawnRooms[i];
        for (const Vec3 direction : {Vec3{1, 0, 0}, Vec3{-1, 0, 0}, Vec3{0, 0, 1}, Vec3{0, 0, -1}}) {
            const Vec3 side{-direction.z, 0, direction.x};
            const Vec3 player = start - direction * 5.f - side * .8f;
            const Vec3 eye = player + Vec3{0, breedOf(Kind::Grunt).height * .55f, 0};
            if (sectorAt(player) != room || !clearWay(scene, start, player) ||
                !clearWay(scene, start, start + side * 1.8f) || scene.castRay(eye, direction, 6) < 6)
                continue;
            clear(scene);
            Station game;
            game.loadout.owned.fill(true);
            game.loadout.ammo.fill(50);
            game.loadout.weapon = Weapon::Shotgun;
            game.protection = 30;
            game.tick(scene, kArrivals[sectors[room].level].feet, 0);
            require(game.fire(scene, {.eye = eye, .forward = direction, .right = side, .up = {0, 1, 0}}),
                    "Test shot failed");
            const auto &pose = scene.placements[scene.slots.enemies + i];
            for (int tick = 0; tick < 5; ++tick)
                game.tick(scene, player, 1.f / 60);
            if (length(pose.origin - start) > .01f)
                continue;
            for (int tick = 0; tick < 19; ++tick)
                game.tick(scene, player, 1.f / 60);
            const Vec3 movement = pose.origin - start;
            if (dot(movement, side) > .7f && std::abs(dot(movement, direction)) < .05f) {
                clear(scene);
                std::println("Near miss: delayed lateral dodge in sector {}: PASS", room);
                return;
            }
        }
    }
    throw std::runtime_error("No grunt evaded a near miss in the generated campaign");
}

// Rapid fire stops an enemy now and then, but it pins one down only on easy.
void checkPoise(Scene &scene) {
    const auto find = [](Kind kind) {
        return static_cast<std::size_t>(
            std::ranges::find_if(spawns, [&](const Spawn &spawn) { return spawn.kind == kind && !spawn.crawler; }) -
            spawns.begin());
    };
    const auto middle = [&](std::size_t i) {
        const Box &body = scene.collision[scene.firstMovingBox + i];
        return (body.lo + body.hi) * .5f;
    };
    const auto cries = [&](Difficulty skill, int rounds) {
        const Difficulty before = std::exchange(difficulty, skill);
        const std::size_t i = find(Kind::Ogre);
        const Vec3 player = kArrivals[sectors[spawnRooms[i]].level].feet;
        clear(scene);
        Station game;
        game.loadout.owned.fill(true);
        game.loadout.ammo.fill(50);
        game.loadout.weapon = Weapon::Nailgun;
        game.run.reload = .5f;
        game.protection = 30;
        game.tick(scene, player, 0);
        for (int round = 0; round < rounds; ++round) {
            game.combat.struck = false;
            require(game.fire(scene, {.eye = middle(i) + Vec3{0, 0, 1.5f},
                                      .forward = {0, 0, -1},
                                      .right = {1, 0, 0},
                                      .up = {0, 1, 0}}) &&
                        game.combat.struck,
                    "Test round missed the ogre");
            for (int tick = 0; tick < kPhysicsHz / 10; ++tick)
                game.tick(scene, player, kPhysicsStep);
        }
        difficulty = before;
        return std::ranges::count(game.combat.heard, Noise::Pain, &Combat::Heard::noise);
    };
    const auto easy = cries(Difficulty::Easy, 12), normal = cries(Difficulty::Normal, 18);
    require(easy == 12, "On easy a wound did not stop the enemy");
    require(normal >= 1 && normal <= 2, "Rapid fire never stops an ogre, or pins it down");

    // The sight tells of a hit, and of the last one.
    const std::size_t i = find(Kind::Grunt);
    clear(scene);
    Station station;
    station.loadout.owned.fill(true);
    station.loadout.ammo.fill(50);
    station.loadout.weapon = Weapon::Shotgun;
    station.tick(scene, kArrivals[sectors[spawnRooms[i]].level].feet, 0);
    CameraView view = Player{}.view(1);
    view.forward = {0, 0, -1};
    view.eye = middle(i) + Vec3{0, 0, 1.2f};
    require(station.fire(scene, view) && station.combat.struck && !station.combat.felled, "A hit was not reported");
    station.combat = {};
    for (int tick = 0; tick < kPhysicsHz; ++tick)
        station.tick(scene, kArrivals[sectors[spawnRooms[i]].level].feet, kPhysicsStep);
    require(!station.combat.struck, "A hit was reported without a shot");
    view.eye = middle(i) + Vec3{0, 0, 1.2f};
    require(station.fire(scene, view) && station.combat.struck && station.combat.felled, "A kill was not reported");

    clear(scene);
    Station quiet;
    quiet.protection = 30;
    for (int tick = 0; tick < 6 * kPhysicsHz; ++tick)
        quiet.tick(scene, kArrivals[0].feet, kPhysicsStep);
    require(!quiet.combat.steps.empty(), "The patrols walk without a sound");
    clear(scene);
    std::println("Poise under rapid fire ({} and {} stops), hit reports and footsteps: PASS", easy, normal);
}

// A shot that grazes the wall of a room goes on from there, once.
void checkRicochet(Scene &scene) {
    constexpr float grazing = .4f;
    struct Lane {
        Vec3 eye, normal, along; // the normal of the wall, and a direction along it
        [[nodiscard]] Vec3 graze() const { return normalize(along - normal * grazing); }
    };
    clear(scene);
    // Looks for a stretch of wall in every hall, straight ahead from its middle, without a door or anything else there.
    const auto lanes = [&] {
        std::vector<Lane> found;
        for (const Sector &room : sectors) {
            if (room.level != 0 || room.stairwell || room.compound())
                continue;
            const Vec3 middle = room.centre() + Vec3{0, room.base + 1.9f, 0};
            for (const Vec3 normal : {Vec3{1, 0, 0}, Vec3{-1, 0, 0}, Vec3{0, 0, 1}, Vec3{0, 0, -1}}) {
                const float reach = scene.castRay(middle, -normal, 60);
                const Lane lane{middle - normal * (reach - 1.5f), normal, {-normal.z, 0, normal.x}};
                const auto wall = [&](Vec3 way) {
                    const auto hit = scene.strike(lane.eye, way, 60);
                    const Vec3 at = lane.eye + way * hit.distance;
                    // The faces of the walls are .275 m from the outline of a room.
                    const float gap = normal.x > 0   ? at.x - room.x0
                                      : normal.x < 0 ? room.x1 - at.x
                                      : normal.z > 0 ? at.z - room.z0
                                                     : room.z1 - at.z;
                    return hit.normal == normal && std::abs(gap - .275f) < .01f &&
                           std::ranges::none_of(roomDoors[&room - sectors.data()],
                                                [&](std::size_t id) { return doors[id].distance(at) < 1; });
                };
                if (wall(-normal) && wall(lane.graze()))
                    found.push_back(lane);
            }
        }
        return found;
    }();
    const auto shoot = [&](const Lane &lane, Vec3 direction, Weapon weapon) -> std::optional<int> {
        clear(scene);
        Station station;
        station.loadout.owned.fill(true);
        station.loadout.ammo.fill(10);
        station.loadout.weapon = weapon;
        station.tick(scene, lane.eye - Vec3{0, 1.9f, 0}, 0);
        const CameraView view{
            .eye = lane.eye, .forward = direction, .right = cross(direction, {0, 1, 0}), .up = {0, 1, 0}};
        require(station.fire(scene, view), "Test shot failed");
        require(station.score.shots == 1 && station.loadout.ammunition() == 10 - gunOf(weapon).perShot,
                "Rebound counted as another shot");
        const auto marks = std::span(scene.placements).subspan(scene.slots.marks, kMarks);
        const auto count = std::ranges::count_if(marks, &Placement::shown);
        const auto sounds = std::ranges::count(station.combat.heard, Noise::Ricochet, &Combat::Heard::noise);
        // Somebody or something loose may be in the way.
        if (!marks[0].shown || (sounds && count < 2))
            return {};
        require(count == 1 + sounds, "A rebound left no mark, or one too many");
        if (sounds) {
            const Vec3 way = marks[1].origin - marks[0].origin;
            const Vec3 expected = direction - lane.normal * (2 * dot(direction, lane.normal));
            require(dot(way, expected) > 0 && length(cross(way, expected)) < .03f, "The reflected ray went astray");
        }
        return static_cast<int>(sounds);
    };
    unsigned bounced = 0;
    for (const Lane &lane : lanes) {
        const auto grazed = shoot(lane, lane.graze(), Weapon::Shotgun);
        if (!grazed)
            continue;
        require(*grazed == 1, "A grazing shot did not go on from the wall");
        ++bounced;
        require(shoot(lane, -lane.normal, Weapon::Shotgun).value_or(0) == 0, "A shot straight at a wall came back");
        require(shoot(lane, lane.graze(), Weapon::Thunderbolt).value_or(0) == 0, "Lightning bounced");
        // The floor and the furniture are no walls.
        const Vec3 down = normalize(lane.along - Vec3{0, grazing, 0});
        if (const auto floor = scene.strike(lane.eye, down, 60); floor.normal.y > 0)
            require(shoot(lane, down, Weapon::Nailgun).value_or(0) == 0, "A nail bounced off the floor");
    }
    require(bounced > 0, "No wall to graze on the first level");
    clear(scene);
    std::println("Rebounds off {} walls: PASS", bounced);
}

void checkFreezeAndReset(Scene &scene) {
    GameSession session;
    session.reset(scene);
    auto &station = session.station;
    const auto feet = kArrivals[0].feet;
    session.player.arrive(feet, kArrivals[0].yaw);
    station.pumpSeconds = 2.f;
    station.pourProgress = .3f;
    station.tick(scene, feet, 0);
    const auto actors = std::span{scene.collision}.subspan(scene.firstMovingBox);
    const auto active = [](const Box &box) { return box.hi.y > box.lo.y; };
    require(std::ranges::any_of(actors, active), "No active actors before reset");

    GameLoop loop;
    const auto revision = scene.revision;
    const float pump = scene.pump.depth, pour = scene.casting.depth;
    scene.freezeFx = true;
    station.tick(scene, feet, kPhysicsStep);
    require(loop.advance(session, scene, {.advance = 1}, false, 1.5f * kPhysicsStep, 0) == StepResult::Playing &&
                loop.interpolation() == 0 && session.player.position() == feet,
            "Frozen capture advanced the player or the physics clock");
    require(station.pumpSeconds == 2.f && station.pourProgress == .3f && scene.revision == revision &&
                scene.pump.depth == pump && scene.casting.depth == pour,
            "Frozen capture advanced the pump or the casting floor");
    scene.freezeFx = false;
    require(loop.advance(session, scene, {}, false, kPhysicsStep, 0) == StepResult::Playing &&
                station.pumpSeconds < 2.f && station.pourProgress > .3f && scene.pump.depth < pump &&
                scene.casting.depth > pour,
            "Simulation did not resume after capture");

    scene.freezeFx = true;
    session.reset(scene);
    require(!scene.freezeFx && scene.pump.depth == 0 && scene.casting.depth == 0 &&
                std::ranges::all_of(actors, [](const Box &box) { return box.lo == box.hi && box.hi.y < 0; }),
            "Reset left frozen simulation, machinery or actor collisions behind");
    session.station.tick(scene, feet, 0);
    require(std::ranges::any_of(actors, active), "Reset prevented actors from spawning");
}

// The feel of running and jumping, on level ground at `at`.
void checkFootwork(Scene &scene, Vec3 at) {
    Player player;
    const auto move = [&](Movement input, int ticks = 1) {
        for (int tick = 0; tick < ticks; ++tick)
            player.move(scene, input, kPhysicsStep);
    };
    const auto speed = [&] { return length(player.velocity()); };
    player.arrive(at, 0);
    move({.advance = 1}, 4);
    require(speed() > 2 && speed() < Player::kRunSpeed, "The legs do not need a moment to get going");
    move({.advance = 1}, 8);
    require(speed() > Player::kRunSpeed - .01f, "Running does not reach full speed within a tenth of a second");
    move({}, 12);
    require(speed() == 0, "Running does not come to a stop within a tenth of a second");
    player.arrive(at, 0);
    move({.advance = .5f}, 12);
    require(std::abs(speed() - .5f * Player::kRunSpeed) < .01f, "Half a stick does not give half the speed");

    player.arrive(at, 0);
    move({.jump = true});
    require(player.takeLeap() && !player.takeLeap() && !player.grounded(), "A jump did not leave the ground once");
    int airborne = 1;
    for (; !player.grounded() && airborne < kPhysicsHz; ++airborne)
        move({});
    const float landing = player.takeLanding();
    require(landing > 6 && landing < 8 && player.takeLanding() == 0, "A landing was not reported once");
    player.arrive(at, 0);
    move({.jump = true});
    move({}, airborne - 9);
    require(!player.grounded() && player.takeLeap(), "The second jump was not pressed in the air");
    move({.jump = true});
    move({}, 14);
    require(player.takeLeap() && !player.grounded(), "A jump pressed just before landing was lost");

    // Off the ground for a moment without having jumped, as over an edge: the jump still counts.
    player.arrive(at + Vec3{0, 1, 0}, 0);
    move({}, 6);
    require(!player.grounded(), "Nothing to fall from");
    move({.jump = true});
    require(player.takeLeap() && player.verticalSpeed() > 6, "A jump just past an edge was refused");
    player.arrive(at + Vec3{0, 1, 0}, 0);
    move({}, 16);
    move({.jump = true});
    require(!player.takeLeap(), "A jump in the middle of a fall was granted");

    // However many explosions there are at a time.
    player.arrive(at, 0);
    Station game;
    game.tick(scene, at, 0);
    for (int blast = 0; blast < 3; ++blast)
        StationCheck::explode(game, scene, at + Vec3{-.4f, .5f, 0}, 4, 1);
    game.tick(scene, player, {}, kPhysicsStep);
    require(!player.grounded() && speed() > 5 && speed() < 11.1f, "An explosion does not throw the player, or too far");
}

void checkPhysicsAndEffects(Scene &scene) {
    constexpr float step = kPhysicsStep;
    // Some lifts go up, others along X. All of them wait at the other end after six seconds.
    Station station;
    station.elapsed = 6;
    station.tick(scene, kArrivals[0].feet, 0);
    const auto &platform = *std::ranges::find_if(scene.lifts, [](const auto &l) { return l.offset > 0; });
    const auto &ferry = *std::ranges::find_if(scene.lifts, [](const auto &l) { return l.shift > 0; });
    station = Station{};
    station.tick(scene, kArrivals[0].feet, 0);
    Player rider;
    const auto &box = scene.collision[platform.collider];
    const Vec3 at{(box.lo.x + box.hi.x) * .5f, box.hi.y, (box.lo.z + box.hi.z) * .5f};
    for (const Movement input : {Movement{.advance = 1}, Movement{.strafe = 1, .advance = 1}}) {
        rider.arrive(at, 0);
        constexpr int start = 12, ticks = 15;
        for (int tick = 0; tick < start; ++tick)
            rider.move(scene, input, step);
        const Vec3 from = rider.position();
        for (int tick = 0; tick < ticks; ++tick)
            rider.move(scene, input, step);
        const auto displacement = rider.position() - from;
        const float speed = std::hypot(displacement.x, displacement.z) / (ticks * step);
        require(std::abs(speed - Player::kRunSpeed) < .02f, "Default ground movement must use full run speed");
    }
    checkFootwork(scene, at);
    rider.arrive(at, 0);
    station = Station{};
    station.tick(scene, at, 0);
    slay(station, scene); // Their grenades would throw the rider off.
    for (int tick = 0; tick < 200; ++tick)
        station.tick(scene, rider, {}, step);
    require(rider.position().y > at.y + .8f && std::abs(rider.position().y - box.hi.y) < .03f,
            "Lift did not carry rider");

    station.elapsed = 3.1f;
    station.tick(scene, rider.position(), 0);
    const float landing = platform.offset;
    const auto &top = scene.collision[platform.collider];
    rider.arrive({(top.lo.x + top.hi.x) * .5f, top.hi.y, (top.lo.z + top.hi.z) * .5f}, 0);
    station.elapsed = 5.7f;
    station.tick(scene, rider.position(), 0);
    require(std::abs(platform.offset - 2.95f) < .005f && platform.offset == landing,
            "Lift failed to dwell at the upper landing");
    for (int tick = 0; tick < kPhysicsHz && rider.position().x > top.lo.x - .6f; ++tick)
        rider.move(scene, {.strafe = -1}, step);
    require(rider.position().x < top.lo.x - .3f && std::abs(rider.position().y - top.hi.y) < .04f,
            "Cannot walk off raised lift");
    station.elapsed = 10;
    station.tick(scene, rider.position(), 0);
    station.tick(scene, rider.position(), 0);
    const auto &raft = scene.collision[ferry.collider];
    const auto &ferrySector = sectors[sectorAt({ferry.startX, raft.lo.y, raft.lo.z})];
    const auto c = ferrySector.centre();
    rider.arrive(c + Vec3{-7, ferrySector.base, -3.3f}, 0);
    const auto raftCentre = (raft.lo + raft.hi) * .5f;
    for (int tick = 0; tick < 2 * kPhysicsHz && rider.position().z > raftCentre.z; ++tick)
        rider.move(scene, {.advance = 1}, step);
    require(rider.position().y > ferrySector.base + 3.f, "Transfer dock ladder failed");
    for (int tick = 0; tick < kPhysicsHz && rider.position().x < raftCentre.x; ++tick)
        rider.move(scene, {.strafe = 1}, step);
    if (rider.position().x <= raft.lo.x || rider.position().x >= raft.hi.x)
        throw std::runtime_error(std::format(
            "Cannot board horizontal platform at ({:.1f},{:.1f},{:.1f}), deck x {:.1f}..{:.1f}, z {:.1f}..{:.1f}",
            rider.position().x, rider.position().y, rider.position().z, raft.lo.x, raft.hi.x, raft.lo.z, raft.hi.z));
    // Run the actual carrier and walker through a trip, then step onto the reward deck.
    station.tick(scene, rider.position(), 0);
    slay(station, scene);
    for (int tick = 0; tick < 630; ++tick)
        station.tick(scene, rider, {}, step);
    for (int tick = 0; tick < kPhysicsHz && rider.position().x < c.x + 7.f; ++tick)
        rider.move(scene, {.strafe = 1}, step);
    require(rider.position().x > c.x + 6 && rider.position().y > ferrySector.base + 3, "Cannot reach reward deck on ferry");

    clear(scene);
    Effects effects;
    // Use the fixed intake bridge. A generated room can put a prop or a wall under the spray.
    constexpr Vec3 floor{-2.5f, floorY, 12.8f};
    const auto visible = [&](unsigned slot, unsigned count) {
        return std::ranges::count_if(std::span(scene.placements).subspan(slot, count), &Placement::shown);
    };
    for (int shot = 0; shot < 16; ++shot) {
        effects.bleed(floor + Vec3{0, .23f, 0}, {0, -1, 0});
        for (int tick = 0; tick < 65; ++tick)
            effects.tick(scene, step);
    }
    require(visible(scene.slots.stains, kStains) == kStains, "Blood decal pool did not saturate");
    const auto previous = scene.placements[scene.slots.stains];
    require(previous.frame == static_cast<unsigned>(WoundFluid::Blood), "Ordinary wounds produced acid");
    constexpr unsigned acid = static_cast<unsigned>(WoundFluid::Acid);
    const auto stains = std::span(scene.placements).subspan(scene.slots.stains, kStains);
    const std::vector<Placement> before(stains.begin(), stains.end());
    for (int shot = 0; shot < 8; ++shot) {
        effects.bleed(floor + Vec3{2, .23f, 0}, {0, -1, 0}, WoundFluid::Acid);
        effects.tick(scene, step);
        const auto drops = std::span(scene.placements).subspan(scene.slots.drops, kDrops);
        require(std::ranges::any_of(drops, [](const Placement &p) { return p.shown && p.frame == acid; }),
                "Acid was not visible in flight");
        for (int tick = 1; tick < 65; ++tick)
            effects.tick(scene, step);
    }
    require(visible(scene.slots.stains, kStains) == kStains, "Replacing a stain left an empty slot");
    for (unsigned i = 0; i < kStains; ++i)
        require(stains[i].frame == (stains[i].origin == before[i].origin ? before[i].frame : acid),
                "Replacing a stain changed the wrong fluid");
    const auto splash = std::ranges::find(stains, acid, &Placement::frame);
    require(splash != stains.end() && std::ranges::find(stains, previous.frame, &Placement::frame) != stains.end(),
            "Blood and acid must coexist in the same decal pool");
    const Vec3 sole = splash->origin;
    for (int tick = 0; tick < 25; ++tick)
        effects.track(scene, sole, {4, 0, 0}, step);
    const auto boot = std::ranges::find_if(stains, [](const Placement &p) { return length(p.z) < .6f * length(p.y); });
    require(boot != stains.end() && boot->frame == acid, "Acid was not transferred to a footprint");

    constexpr float radius = 3.6f;
    Effects blast;
    blast.burst(floor + Vec3{0, 1, 0}, radius);
    float peak = 0;
    float lastStage = 0;
    for (int tick = 0; tick < 55; ++tick) {
        blast.tick(scene, step);
        const auto &core = scene.placements[scene.slots.puffs];
        const auto packet = hudPacket({}, {}, scene);
        require(packet.puffCount == visible(scene.slots.puffs, kPuffs), "Missing or stale fire volumes");
        if (core.shown) {
            const auto sphere = packet.puffSphere[0];
            require(Vec3{sphere.x, sphere.y, sphere.z} == core.origin && sphere.w == length(core.x) * .5f,
                    "Fire volume does not follow the expanding core");
            require(packet.puffStage[0] > lastStage && packet.puffStage[0] <= 1, "Fire cooling stalled");
            lastStage = packet.puffStage[0];
            peak = std::max(peak, sphere.w);
        }
    }
    require(peak <= radius + .001f && peak > radius * .98f, "Fireball scale disagrees with physical radius");
    require(lastStage > .95f, "Core disappeared before fading");
    blast.tick(scene, 4.f);
    require(hudPacket({}, {}, scene).puffCount == 0, "Expired smoke still obscures the room");
    std::println("Moving platform, bounded blood decals, footprints and explosion radius: PASS");
}
void checkInventory(Scene &scene, const std::filesystem::path &assets) {
    constexpr std::array firstStage{0, 0, 1, 2, 3, 5, 6};
    constexpr std::array weapons{Item::Shotgun,         Item::SuperShotgun,   Item::Nailgun,    Item::SuperNailgun,
                                 Item::GrenadeLauncher, Item::RocketLauncher, Item::Thunderbolt};
    for (std::size_t i = 0; i < weapons.size(); ++i)
        for (int stage = 0; stage < kLevels; ++stage) {
            const auto count = std::ranges::count_if(pickups, [&](const Pickup &p) {
                return p.item == weapons[i] && sectors[sectorAt(p.at)].level == stage;
            });
            require(stage < firstStage[i] ? count == 0 : count >= 1, "Weapon introduction or repeat cache is missing");
        }
    for (std::size_t i = 0; i < pickups.size(); ++i) {
        const int stage = sectors[pickupRooms[i]].level;
        const auto type = pickups[i].item;
        require(!(type == Item::Nails && stage < 1) && !(type == Item::Rockets && stage < 3) &&
                    !(type == Item::Cells && stage < 6),
                "Ammunition appears before its weapon");
    }
    Station game;
    Player player;
    require(game.loadout.weapon == Weapon::Axe && !game.loadout.owned[1], "Initial loadout");
    const auto ward = std::ranges::find(pickups, Item::Ward, &Pickup::item);
    const auto gun = std::ranges::find(pickups, Item::Shotgun, &Pickup::item);
    game.tick(scene, gun->at, 0);
    require(game.loadout.weapon == Weapon::Shotgun && game.loadout.ammunition() > 0, "Shotgun pickup");
    game.tick(scene, gun->at, 0);
    for (std::size_t i = 0; i < pickups.size(); ++i)
        if (pickups[i].item == Item::Shotgun && sectors[pickupRooms[i]].level == game.level())
            require(!scene.placements[scene.slots.items + i].shown, "Owned shotgun still displayed");
    game.tick(scene, ward->at, 0);
    require(game.protection == 30, "Ward pickup");
    const auto bay = std::ranges::find_if(sectors | std::views::reverse,
                                          [](const Sector &s) { return s.level == 7 && s.compound(); });
    player.arrive(bay->bay.centre() + Vec3{0, bay->base, 0}, kArrivals[7].yaw);
    const int savedRoom = sectorAt(player.position());
    game.tick(scene, player.position(), 0);
    game.loadout.keys |= 1u << 7;
    // Save mid-encounter with active AI, recoil, transient effects and a moving lift.
    for (int tick = 0; tick < 36; ++tick)
        game.tick(scene, player.position(), kPhysicsStep);
    const auto camera = player.view(1);
    require(game.fire(scene, camera), "Cannot fire before snapshot");
    game.loadout.health = 73;
    TestSlot temp;
    bool rebuilt = false;
    Checkpoint slot(temp.dir, [&](unsigned seed, Difficulty skill, Vec3) {
        generateCampaign(seed, skill);
        scene = Scene{};
        scene = buildCampaign(assets);
        rebuilt = true;
    });
    require(slot.load(player, game, scene) == Checkpoint::Resume::fresh && !rebuilt && game.loadout.health == 73,
            "An empty slot changed the active game");
    SaveSlots slots;
    slots.refresh(temp.dir);
    constexpr unsigned pixel = 0xff558899;
    slots.current.sample(&pixel, 1, 1, 4, false);
    require(slots.write(2, player, game, scene) && slots.write(1, player, game, scene), "Manual and quick saves");
    slots.refresh(temp.dir);
    require(!slots.occupied(0) && slots.occupied(1) && slots.preview(2) && slots.preview(2)->pixels.back() == pixel,
            "Slot preview");
    Controls keys;
    require(keys.assign(Controls::Forward, 'S') && !keys.assign(Controls::Jump, 'R') && keys.save(temp.dir),
            "Key bindings");
    Controls loadedKeys;
    loadedKeys.load(temp.dir);
    require(keys.lines() == loadedKeys.lines() && keys.lines()[1].back() == 'W', "Rebind conflict swap");
    std::string use = "E - OPEN SHOP";
    require(loadedKeys.assign(Controls::Use, 'G'), "Interaction binding");
    use = translateHint(use, Language::English, loadedKeys.useKey());
    require(use == "G - OPEN SHOP" && loadedKeys.manual().back().starts_with("G - USE"), "Rebound hint");
    for (std::size_t i = 1; i < kLanguages.size(); ++i) {
        const auto language = static_cast<Language>(i);
        for (auto mode : {GameType::Blackout, GameType::Extraction}) {
            const auto hint = kModeHints[static_cast<unsigned>(mode)];
            auto expected = translate(hint, language);
            require(expected != hint && expected.starts_with("E - "), "Missing localized mode prompt");
            expected.replace(0, 1, loadedKeys.useKey());
            require(translateHint(hint, language, loadedKeys.useKey()) == expected, "Partial interaction translation");
        }
        require(translateHint("EVACUATION POINT - E TO EXIT", language, "SHIFT").contains(" SHIFT "),
                "Localized multi-character key missing");
    }
    require(translateHint("RELAY 3 M   E - LIGHT", Language::English, "TAB") == "RELAY 3 M   TAB - LIGHT",
            "Embedded interaction binding");
    require(slot.requestSave(player, game, scene), "Checkpoint save");
    game.loadout.health = 88;
    require(slot.requestSave(player, game, scene), "Checkpoint rotation");
    game.loadout.health = 92; // Neither queued snapshot may observe subsequent gameplay.
    const auto originalLayout = doorPlaces();
    const auto originalSeed = campaignSeed;
    const auto originalActors = scene.placements;
    generateCampaign(originalSeed + 1, Difficulty::Hell);
    require(doorPlaces() != originalLayout, "New campaigns produced identical configurations");
    Player again;
    Station restored;
    require(slot.load(again, restored, scene) == Checkpoint::Resume::loaded && restored.level() == 7 &&
                restored.loadout.health == 88 && restored.loadout.weapon == Weapon::Shotgun &&
                restored.loadout.keys == game.loadout.keys && restored.protection == game.protection &&
                restored.visited == game.visited && restored.visited[savedRoom] &&
                again.position() == player.position() && sectorAt(again.position()) == savedRoom,
            "Checkpoint round trip");
    require(rebuilt && campaignSeed == originalSeed && difficulty == Difficulty::Normal &&
                doorPlaces() == originalLayout && originalActors == scene.placements,
            "Loading changed the world configuration or actor poses");
    TestSlot copy;
    Checkpoint mirror(copy.dir);
    require(mirror.save(again, restored, scene), "Cannot re-save a restored campaign");
    const auto contents = [](const std::filesystem::path &p) {
        std::ifstream in(p, std::ios::binary);
        return std::string(std::istreambuf_iterator<char>(in), {});
    };
    require(contents(temp.dir / "base.sav") == contents(copy.dir / "base.sav"),
            "Full simulation snapshot changed after cold load");
    const float savedHealth = std::exchange(restored.loadout.health, std::numeric_limits<float>::quiet_NaN());
    require(!mirror.save(again, restored, scene) && contents(temp.dir / "base.sav") == contents(copy.dir / "base.sav"),
            "A game that has gone wrong replaced the last good slot");
    restored.loadout.health = savedHealth;
    // Nothing can be written where a folder has the name of the new file.
    const auto obstacle = copy.dir / "base.sav.tmp";
    std::filesystem::create_directory(obstacle);
    require(mirror.requestSave(again, restored, scene) && !mirror.finishSaves() &&
                contents(temp.dir / "base.sav") == contents(copy.dir / "base.sav"),
            "A failed background save replaced the last good slot");
    require(!mirror.pollSave(), "The same failed write was reported twice");
    require(mirror.requestSave(again, restored, scene) &&
                mirror.load(again, restored, scene) == Checkpoint::Resume::loaded &&
                mirror.pollSave() == std::optional<bool>{false} && !mirror.pollSave(),
            "Opening a slot discarded the background write error");
    std::filesystem::remove(obstacle);
    std::ofstream(temp.dir / "base.sav", std::ios::trunc) << "damaged";
    require(slot.load(again, restored, scene) == Checkpoint::Resume::backup && restored.loadout.health == 73,
            "Backup restore");
    // Save a checksummed but incompatible world image, then try it from a different live map.
    scene.placements.front().room = static_cast<int>(sectors.size());
    require(slot.save(again, restored, scene), "Cannot create incompatible snapshot for recovery test");
    std::ofstream(temp.dir / "base.sav.bak", std::ios::trunc) << "damaged";
    generateCampaign(originalSeed + 1, Difficulty::Hard);
    scene = Scene{};
    scene = buildCampaign(assets);
    Player activePlayer;
    Station activeGame;
    activeGame.tick(scene, activePlayer.position(), 0);
    activeGame.loadout.health = 57;
    const auto liveActors = scene.placements;
    const auto liveLayout = doorPlaces();
    const auto livePosition = activePlayer.position();
    require(slot.load(activePlayer, activeGame, scene) == Checkpoint::Resume::damaged &&
                campaignSeed == originalSeed + 1 && difficulty == Difficulty::Hard && doorPlaces() == liveLayout &&
                scene.placements == liveActors && activePlayer.position() == livePosition && activeGame.loadout.health == 57,
            "An incompatible snapshot changed the active campaign");
    require(slot.owned() && !slot.writable() && slot.setAsideDamaged() && slot.writable() &&
                std::filesystem::exists(temp.dir / "base.sav.damaged") &&
                std::filesystem::exists(temp.dir / "base.sav.bak.damaged") &&
                slot.save(activePlayer, activeGame, scene),
            "A damaged save kept blocking the slot or was lost");
    std::println("Weapon introductions, repeat caches, ammunition, ward and checkpoint recovery: PASS");
}
double millisecondsSince(std::chrono::steady_clock::time_point start) {
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
}

// Tells how long something has usually taken, and how long it can take.
std::string summary(std::vector<double> milliseconds) {
    std::ranges::sort(milliseconds);
    return std::format("{:.2f} ms, 99% within {:.2f} ms, longest {:.2f} ms", milliseconds[milliseconds.size() / 2],
                       milliseconds[milliseconds.size() * 99 / 100], milliseconds.back());
}

void checkLevelViews(Scene &scene, const std::filesystem::path &assets, AssetCache &cache, unsigned seed) {
    scene = {};
    generateCampaign(seed, Difficulty::Normal);
    scene = buildBase(assets, {}, -1, true, {0, &cache});
    const auto originalMeshCount = scene.meshes.size();
    const auto originalInstances = scene.instances.size();
    const auto originalLayout = doorPlaces();
    const auto &weapon = cache.models.begin()->second;
    const auto sharedFrame = weapon.meshes.front();
    Station station;
    Player player;
    station.tick(scene, player.position(), 0);
    for (int level = 0; level < kLevels; ++level) {
        if (level) {
            station.advance();
            const auto &arrival = kArrivals[level];
            player.arrive(arrival.feet, arrival.yaw);
        }
        const auto placements = scene.placements;
        const auto started = std::chrono::steady_clock::now();
        loadLevelView(scene, assets, {}, true, {level, &cache});
        checkTerminals(scene);
        const double elapsed = millisecondsSince(started);
        require(scene.loadedLevel == level && doorPlaces() == originalLayout && scene.placements == placements,
                "Loading another floor overwrote the running campaign");
        require(std::ranges::all_of(scene.instances,
                                    [&](const Instance &part) {
                                        return part.mesh < scene.meshes.size() &&
                                               (part.motion == Motion::Placed || part.motion == Motion::Mission ||
                                                scene.includes(part.firstRoom) || scene.includes(part.lastRoom));
                                    }),
                "Level contains foreign or missing geometry");
        station.tick(scene, player.position(), kPhysicsStep);
        FrameState state{};
        state.room = sectorAt(player.position());
        require(station.level() == level && !RenderScene(scene).visibleInstances(state).empty(), "Empty arrival hall");
        std::println("Level {} view: {:.1f} ms, {} instances", level + 1, elapsed, scene.instances.size());
    }
    loadLevelView(scene, assets, {}, true, {0, &cache});
    require(scene.meshes.size() == originalMeshCount && scene.instances.size() == originalInstances &&
                std::ranges::find(scene.meshes, sharedFrame) != scene.meshes.end(),
            "Revisiting the first level did not reuse the original meshes");
    std::println("All campaign views and shared animation cache: PASS");
}

// Notes how long the worker takes for each tick.
class TurnTimes {
    rattle::Exchange worker_ = rattle::connect({});

  public:
    std::vector<double> times; // milliseconds
    TurnTimes() {
        rattle::connect([this](std::span<const std::uint8_t> request) {
            const auto start = std::chrono::steady_clock::now();
            auto reply = worker_(request);
            if (request[4] == static_cast<int>(rattle::Request::Play))
                times.push_back(millisecondsSince(start));
            return reply;
        });
    }
    ~TurnTimes() { rattle::connect(std::move(worker_)); }
    TurnTimes(const TurnTimes &) = delete;
    TurnTimes &operator=(const TurnTimes &) = delete;
};

// Runs to the key and to the portal without a shot, so whoever notices the player hunts him through the level.
void checkPursuit(Scene &scene) {
    const int level = scene.loadedLevel;
    std::size_t key = 0;
    while (pickups[key].item != Item::Keycard || sectors[pickupRooms[key]].level != level)
        ++key;
    TurnTimes turns;
    std::vector<double> ticks;
    Station game;
    Vec3 feet = kArrivals[level].feet;
    for (const Vec3 goal : {pickups[key].at, objectives[level].portal})
        for (const Vec3 point : route(scene, feet, goal))
            while (feet != point) {
                const Vec3 left = point - feet;
                constexpr float stride = 7.f * kPhysicsStep;
                feet = length(left) > stride ? feet + normalize(left) * stride : point;
                game.loadout.health = kMaxHealth;
                const auto start = std::chrono::steady_clock::now();
                game.tick(scene, feet, kPhysicsStep);
                ticks.push_back(millisecondsSince(start));
            }
    require(game.score.wounds > 0 && game.visited.test(objectives[level].portalRoom), "Nobody hunted a running player");
    std::println("Pursuit through level {}: {} ticks of {}; the worker's part {}: PASS", level + 1, ticks.size(),
                 summary(ticks), summary(turns.times));
}

// Resumes on the fifth level from the first level of another campaign, as the game does.
void checkResume(Scene &scene, const std::filesystem::path &assets, unsigned seed, AssetCache &cache) {
    const auto rebuild = [&](unsigned worldSeed, Difficulty skill, Vec3 feet) {
        generateCampaign(worldSeed, skill);
        scene = Scene{};
        scene = buildBase(assets, {}, -1, true, {sectors[sectorAt(feet)].level, &cache});
    };
    constexpr int level = levels::Orbital;
    rebuild(seed, Difficulty::Hard, kArrivals[level].feet);
    Player player;
    Station game;
    player.arrive(kArrivals[level].feet, kArrivals[level].yaw);
    game.tick(scene, player.position(), kPhysicsStep);
    const auto actors = scene.placements;
    const auto layout = doorPlaces();
    TestSlot temp;
    Checkpoint slot(temp.dir, rebuild);
    require(slot.save(player, game, scene), "Cannot save on a later level");
    rebuild(seed + 1, Difficulty::Easy, kArrivals[0].feet);
    require(slot.load(player, game, scene) == Checkpoint::Resume::loaded && scene.loadedLevel == level &&
                difficulty == Difficulty::Hard && doorPlaces() == layout && scene.placements == actors &&
                player.position() == kArrivals[level].feet,
            "Resuming on another level changed the campaign or its actors");

    // Nothing but the version number tells an older file from this one.
    const auto path = temp.dir / "base.sav";
    std::ifstream input(path, std::ios::binary);
    std::string bytes(std::istreambuf_iterator<char>(input), {});
    input.close();
    const auto version = bytes.find(' ') + 1;
    const int current = std::stoi(bytes.substr(version));
    bytes.replace(version, bytes.find(' ', version) - version, std::to_string(current - 1));
    std::ofstream(path, std::ios::binary | std::ios::trunc) << bytes;
    require(slot.load(player, game, scene) == Checkpoint::Resume::damaged && scene.placements == actors,
            "Accepted a file from an older version");
    std::println("Resuming on another level and refusing an older version: PASS");
}

// A place from which a wall hides something that is not far away.
std::optional<Vec3> hiddenFrom(const Scene &scene, Vec3 goal) {
    for (int i = 0; i < 64; ++i) {
        const float angle = tau * i / 32, distance = i < 32 ? 2.8f : 1.6f;
        const Vec3 feet = goal + Vec3{std::cos(angle), 0, std::sin(angle)} * distance;
        if (scene.castRay(feet + Vec3{0, 1.4f, 0}, normalize(goal - feet), distance) < distance - .2f)
            return feet;
    }
    return {};
}

void checkSurvival(Scene &scene, int level) {
    const auto start = kArrivals[level].feet;
    clear(scene);
    Station s;
    const Challenge &run = s.run;
    s.startRun(scene, {.type = GameType::Survival, .seed = campaignSeed, .stage = level}, Modifier::Standard);
    s.tick(scene, start, kPhysicsStep);
    require(s.use(scene, start) == Station::Used::Nothing && !s.choose(scene, 0, start), "Opened the shop too early");
    slay(s, scene);
    s.tick(scene, start, kPhysicsStep);
    require(run.between && !run.halted && run.cleared == 1 && run.credits == 40, "A wave without an end");
    require(scene.exhibits[0].shown && length(scene.exhibits[0].origin - run.goal) < .01f, "No kiosk");
    require(s.use(scene, start) == Station::Used::Shop && run.halted, "Unreachable survival kiosk");
    require(!s.choose(scene, 2, start) && !s.choose(scene, 3, start), "Shop allowed debt");
    const auto ammo = s.loadout.ammo;
    for (std::size_t i = 0; i < supplies.size(); ++i)
        s.loadout.ammo[i] = supplies[i].most;
    require(!s.choose(scene, 1, start) && run.credits == 40, "Full inventory charged for ammo");
    s.loadout.ammo = ammo;
    require(s.choose(scene, 1, start) && !run.credits && run.between && s.loadout.ammo != ammo,
            "Supply purchase failed");
    require(s.choose(scene, 4, start) && run.wave == 2 && !run.halted && s.remaining() > 0, "Cannot start next wave");

    // A late hit can still end the run on the way to the shop, once the picture has gone dark.
    s.tick(scene, start, kPhysicsStep);
    slay(s, scene);
    s.tick(scene, start, kPhysicsStep);
    require(run.between, "The second wave has no end");
    s.dead = true;
    s.fade = .5f;
    s.tick(scene, start, kPhysicsStep);
    require(!run.halted, "Skipped the intermission death fade");
    s.fade = 1;
    s.tick(scene, start, kPhysicsStep);
    require(run.finished && !run.victory && run.outcome == "YOU FELL",
            "Death before reaching the kiosk did not end Survival");
}

void checkBossRush(Scene &scene, int level) {
    const auto start = kArrivals[level].feet;
    clear(scene);
    Station s;
    const Challenge &run = s.run;
    s.startRun(scene, {.type = GameType::BossRush, .seed = campaignSeed, .stage = level}, Modifier::Standard);
    for (unsigned wave = 1; wave <= 5; ++wave) {
        s.tick(scene, start, kPhysicsStep);
        require(run.wave == wave && !run.halted && s.remaining() > 0 && s.bossHealth() == 1 && !s.portalReady(),
                "Empty or unsealed boss wave");
        require(scene.exhibits[8].shown, "No pillars around a boss");
        slay(s, scene);
        s.tick(scene, start, kPhysicsStep);
        require(run.halted && run.finished == (wave == 5), "Wrong end of a boss wave");
        // The player may be in the middle of a jump.
        require(wave == 5 || s.choose(scene, 0, start + Vec3{0, wave == 2 ? 1.25f : 0, 0}), "Cannot start next wave");
    }
    require(run.victory && run.outcome == "BOSSES DEFEATED" && run.score > 10000, "Boss rush without a victory");
}

// Returns whether something close to a target was hidden behind a wall.
bool checkMission(Scene &scene, int level, GameType type) {
    const auto start = kArrivals[level].feet;
    clear(scene);
    Station s;
    const Challenge &run = s.run;
    s.startRun(scene, {.type = type, .seed = campaignSeed, .stage = level}, Modifier::Standard);
    require(!run.finished, "No viable mission");
    s.protection = 1000;
    s.tick(scene, start, kPhysicsStep);
    require(scene.exhibits[0].shown && length(scene.exhibits[0].origin - run.goal) < .01f && !s.portalReady(),
            "Missing mission prop");
    if (type == GameType::Blackout) {
        for (int second = 0; second < 63; ++second)
            s.tick(scene, start, 1);
        require(!run.light && s.use(scene, start) == Station::Used::Nothing, "Battery did not drain");
        for (int second = 0; second < 2; ++second)
            s.tick(scene, start, 1);
        require(s.use(scene, start) == Station::Used::Mission && run.light, "Battery did not recover");
    }
    const auto hidden = hiddenFrom(scene, run.goal);
    require(!hidden || s.use(scene, *hidden) == Station::Used::Nothing, "A wall did not block an objective");
    int uses = 0;
    for (; !run.finished && uses < 10; ++uses)
        require(s.use(scene, run.goal) == Station::Used::Mission, "Objective could not be activated");
    require(uses >= 4 && run.victory && run.outcome == "EVACUATED", "Evacuation failed");
    require(type != GameType::Extraction || run.score > run.loot, "Loot without a score");
    return hidden.has_value();
}

// Runs through more floors than a campaign has.
Challenge checkExpedition(Scene &scene) {
    clear(scene);
    Station s;
    const Challenge &run = s.run;
    s.startRun(scene, {.type = GameType::Expedition, .seed = 7}, Modifier::Standard);
    for (unsigned floor = 1; floor <= 40; ++floor) {
        s.complete = true;
        s.fade = 1;
        s.tick(scene, kArrivals[0].feet, kPhysicsStep);
        const auto offers = run.offers();
        require(run.halted && !run.finished && run.cleared == floor && offers.size() == 3 && offers[0] != offers[1] &&
                    offers[1] != offers[2] && offers[0] != offers[2],
                "Perks must be distinct");
        const auto faster = std::ranges::find(offers, "FAST RELOAD");
        require(run.reload > .45f || faster == offers.end(), "Capped perk offered");
        const int choice = faster == offers.end() ? 0 : static_cast<int>(faster - offers.begin());
        require(s.choose(scene, choice, {}) && !run.halted && run.floor == floor + 1 &&
                    run.stage == static_cast<int>(floor % kLevels) && run.seed == 7 + floor / kLevels,
                "Floor lost");
    }
    require(run.reload == .45f, "Forty floors did not cap the fast reload");
    return run;
}

Challenge checkDaily(Scene &scene) {
    const auto type = GameType::Daily;
    const Trial choice{.type = type, .seed = 20000, .stage = Challenge::dailyLevel(20000)};
    const auto medkit = std::ranges::find(pickups, Item::Health, &Pickup::item);
    const auto treated = [&](Station &game) {
        game.loadout.health = 50;
        game.tick(scene, medkit->at, kPhysicsStep);
        return game.loadout.health > 50;
    };
    clear(scene);
    Station campaign;
    require(treated(campaign), "A medkit that doesn't help");
    clear(scene);
    Station s;
    s.startRun(scene, choice, Modifier::Leech);
    require(Challenge::dailyRule(20000) == "NO MEDKITS" && !treated(s), "Daily challenge rules changed");
    const float before = s.run.seconds;
    s.skip(1.25);
    s.tick(scene, medkit->at, 0);
    require(s.run.seconds == before + 1.25f, "Long frame lost challenge time");
    return s.run;
}

void checkChallenges(Scene &scene) {
    bool blocked = false;
    for (int level = 0; level < kLevels; ++level) {
        checkSurvival(scene, level);
        checkBossRush(scene, level);
        blocked |= checkMission(scene, level, GameType::Blackout);
        blocked |= checkMission(scene, level, GameType::Extraction);
    }
    require(blocked, "No objective beside a wall");
    const Challenge expedition = checkExpedition(scene), daily = checkDaily(scene);
    TestSlot dir;
    Records progress;
    progress.kills = 25;
    auto firstFloor = expedition;
    firstFloor.cleared = 1;
    progress.record(firstFloor, 50, false, false);
    progress.record(daily, 100, true);
    require(progress.save(dir.dir), "Cannot save records");
    progress.record(daily, 60, false);
    require(progress.save(dir.dir), "Cannot update records");
    Records loaded;
    loaded.load(dir.dir);
    const auto &dailyTotals = loaded.totals[unsigned(GameType::Daily)];
    require(dailyTotals.completed == 2 && dailyTotals.won == 1 &&
                loaded.totals[unsigned(GameType::Expedition)].completed == 0 &&
                loaded.history[daily.seed % loaded.history.size()].attempts == 2 &&
                loaded.statistics().size() <= gpu::kMenuRows,
            "Mode history lost or intermediate reward counted twice");
    require(loaded.dailyBest == 100 && loaded.victories == 1 && loaded.unlocked(Modifier::Leech) &&
                loaded.cycle(Modifier::Standard, -1) == Modifier::Leech,
            "Records or unlocks lost");
    loaded.record(expedition, 100, false, false);
    require(loaded.unlocked(Modifier::IronSkin) && loaded.cycle(Modifier::Standard, -1) == Modifier::IronSkin,
            "Expedition milestones did not unlock");
    std::filesystem::remove(dir.dir / "records.cfg");
    require(loaded.lines().size() <= gpu::kMenuRows && kModes.size() <= gpu::kMenuRows,
            "Menu rows truncated by HUD packet");
    std::println("Challenges on all nine levels, progression, daily rules and records: PASS");
}
} // namespace

void checkCampaign(const std::filesystem::path &assets, unsigned seed) {
    // Exercise every difficulty on a range of layouts before building the full collision mesh.
    std::array<Connections, kLevels> previous;
    std::array<std::bitset<6>, kLevels> hallCounts{}, hallSizes{};
    std::bitset<2> steppedOrientations;
    for (unsigned n = 0; n < 16; ++n)
        for (auto skill : {Difficulty::Easy, Difficulty::Normal, Difficulty::Hard, Difficulty::Hell}) {
            generateCampaign(seed + n, skill);
            if (skill == Difficulty::Easy) {
                std::array<int, kLevels> count{};
                for (const Sector &room : sectors) {
                    if (room.plots == 1)
                        continue;
                    require(room.plots >= 2 && room.plots <= 5, "Invalid merged hall size");
                    for (int i = 0; i < room.plots; ++i) {
                        const auto plot = room.hallPlots[i];
                        require(std::ranges::any_of(spawns,
                                                    [&](const Spawn &spawn) {
                                                        return plot.contains(spawn.post.x, spawn.post.z, -1.f) &&
                                                               plot.contains(spawn.beat.x, spawn.beat.z, -1.f);
                                                    }),
                                "Unused patrol area in a merged hall");
                    }
                    ++count[room.level];
                    hallSizes[room.level].set(room.plots);
                    const auto h = room.hall(), b = room.bay;
                    const auto join = joinOf(room);
                    const auto stepped = [](float a0, float a1, float b0, float b1) {
                        return (a0 < b0 && a1 < b1) || (a0 > b0 && a1 > b1);
                    };
                    if (join.alongX ? stepped(h.x0, h.x1, b.x0, b.x1) : stepped(h.z0, h.z1, b.z0, b.z1))
                        steppedOrientations.set(join.alongX);
                }
                for (int stage = 0; stage < kLevels; ++stage) {
                    require(count[stage] >= 1 && count[stage] <= 5, "Merged hall count outside generation budget");
                    hallCounts[stage].set(count[stage]);
                }
                auto current = checkPlan();
                for (int stage = 0; stage < kLevels; ++stage)
                    require(current[stage] != previous[stage], "Consecutive campaigns repeated a level graph");
                previous = std::move(current);
            }
        }
    for (int stage = 0; stage < kLevels; ++stage)
        require(hallCounts[stage].count() > 1 && hallSizes[stage].count() > 1,
                "Repeated hall count or size across campaigns");
    require(steppedOrientations.all(), "Missing stepped outlines across the seed sample");
    generateCampaign(seed, Difficulty::Normal);
    auto scene = buildCampaign(assets);
    checkTerminals(scene);
    checkSceneryAudio(scene, assets);
    checkVerticalPlay(scene);
    for (int level = 0; level < kLevels; ++level) {
        const Vec3 goal = objectives[level].portal;
        const int portalRoom = objectives[level].portalRoom;
        const float expectedPortalY = sectors[portalRoom].base + kPortalHeight;
        const auto mounted = [&](const SceneEmitter &source) {
            return source.loop == portalLoop(level) && std::abs(source.position.x - goal.x) < .01f &&
                   std::abs(source.position.z - goal.z) < .01f &&
                   std::abs(source.position.y - expectedPortalY) < .01f;
        };
        require(std::ranges::count_if(scene.emitters, mounted) == 1, "Missing or duplicate portal ambience");
        FrameState state{};
        state.room = portalRoom;
        for (bool powered : {false, true}) {
            state.portalReady = powered;
            const auto gate = hudPacket(Player{}.view(1.f), state, scene).portal;
            require(gate.x == goal.x && std::abs(gate.z - expectedPortalY) < .01f && gate.y == float(level) &&
                        gate.w == float(powered),
                    "Portal appearance disagrees with the active level or guard state");
        }
    }
    {
        // The three observation bays must stay behind the old west wall collision plane.
        for (float z : {12.f, 6.f, 0.f}) {
            const Vec3 eye{-8, floorY + kEyeHeight, z};
            require(std::abs(scene.castRay(eye, {-1, 0, 0}, 6) - 2.825f) < .001f,
                    "Laboratory changes the intake gallery clearance");
        }
        // Every arrival hall keeps its exterior collision plane, with fixed scenery visible beyond it.
        for (int level = levels::Foundry; level < kLevels; ++level) {
            const int room = objectives[level].start;
            const Sector &hall = sectors[room];
            const bool west = level == levels::Foundry || level == levels::Citadel;
            constexpr float kWall = .275f; // on each side of a boundary
            const Vec3 middle = hall.centre(), inward = west ? Vec3{1, 0, 0} : Vec3{0, 0, 1};
            const Vec3 face = west ? Vec3{hall.x0 + kWall, 0, middle.z} : Vec3{middle.x, 0, hall.z0 + kWall};
            const Vec3 eye = face + inward * .5f + Vec3{0, floorY + kEyeHeight, 0};
            require(std::abs(scene.castRay(eye, -inward, 2) - .5f) < .001f, "Opening in arrival hall collision");
            require(std::ranges::any_of(scene.instances, [&](const Instance &part) {
                        if (part.firstRoom != room || part.motion != Motion::Fixed)
                            return false;
                        return std::ranges::any_of(scene.meshes[part.mesh]->vertices, [&](const Vertex &v) {
                            return dot(v.position - face, inward) < -1.f;
                        });
                    }),
                    "Missing scenery beyond arrival hall wall");
        }
        constexpr const wchar_t *args[]{L"game", L"--benchmark", L"--capture", L"lab.bmp", L"--camera", L"-7",
                                        L"3",    L"12",          L"-90",       L"0",       L"84",       L"--camera",
                                        L"-8",   L"4",           L"6",         L"-90",     L"-12",      L"60"};
        const auto shots = parseOptions(args);
        require(shots.benchmark && shots.cameras.size() == 2 && shots.capturePath(0) == "lab-01.bmp" &&
                    shots.capturePath(1) == "lab-02.bmp" && std::abs(shots.cameras[0].yaw + tau / 4) < .0001f &&
                    shots.cameras[1].fov == 60,
                "Scripted camera positions or output names changed");
        constexpr const wchar_t *tour[]{L"game",    L"--capture", L"tour.bmp", L"--level", L"1",
                                        L"--level", L"9",         L"--level",  L"1",       L"--benchmark"};
        const auto benchmark = parseOptions(tour);
        require(benchmark.benchmarkLevels == std::vector<int>{0, 8, 0} && benchmark.captureLevel == 0 &&
                    benchmark.capturePath(2) == "tour-03.bmp",
                "Benchmark did not preserve the requested order of levels");
    }
    {
        const auto &hall = scene.pump;
        require(hall.room >= 0, "Missing campaign pump");
        Player walker;
        const Vec3 bank = hall.control + Vec3{0, -1.25f, -1.15f};
        walker.arrive(bank, tau / 2);
        Station pump;
        pump.tick(scene, bank, 0);
        const Vec3 eye = walker.view(1).eye;
        const CameraView panel{.eye = eye, .forward = normalize(hall.control - eye)};
        require(pump.usePump(scene, panel) && !pump.usePump(scene, panel), "Pump control failed");
        for (int i = 0; i < 130; ++i)
            pump.tick(scene, bank, 1.f / 60);
        require(hall.depth == 1 && scene.collision[hall.gate].hi.y < floorY - 1.2f &&
                    scene.pools[hall.pool].center.y < floorY - 1.2f,
                "Channel did not open");
        TestSlot dir;
        Checkpoint save(dir.dir);
        const float left = pump.pumpSeconds;
        require(save.save(walker, pump, scene), "Cannot save active pump");
        pump.pumpSeconds = 0;
        scene.setPumpDepth(0);
        require(save.load(walker, pump, scene) == Checkpoint::Resume::loaded &&
                    std::abs(pump.pumpSeconds - left) < .001f && hall.depth == 1,
                "Pump checkpoint lost");
        const Vec3 under{hall.overlook.x, floorY - 1.2f, hall.overlook.z};
        for (int i = 0; i < 1250; ++i)
            pump.tick(scene, under, 1.f / 60);
        require(hall.depth == 1, "Gate closed on player");
        for (int i = 0; i < 220; ++i)
            pump.tick(scene, bank, 1.f / 60);
        require(pump.pumpSeconds == 0.f && hall.depth == 0.f && scene.collision[hall.gate].hi == hall.closed.hi,
                "Channel did not refill");
        std::println("Reservoir pump, active checkpoint, occupied gate and refill: PASS");
    }
    {
        const auto &bed = scene.casting;
        require(bed.room == objectives[levels::Foundry].portalRoom, "Missing casting floor");
        Player walker;
        const Vec3 bank = bed.control + Vec3{0, -1.3f, 1.3f};
        walker.arrive(bank, 0);
        Station game;
        game.tick(scene, bank, 0);
        const Vec3 eye = walker.view(1).eye;
        require(game.startPour(scene, {.eye = eye, .forward = normalize(bed.control - eye)}),
                "Pour control unreachable");
        for (int i = 0; i < 40; ++i)
            game.tick(scene, bank, 1.f / 60);
        TestSlot dir;
        Checkpoint save(dir.dir);
        const float amount = game.pourProgress;
        require(save.save(walker, game, scene), "Pour save failed");
        game.pourProgress = 0;
        scene.setPour(0);
        require(save.load(walker, game, scene) == Checkpoint::Resume::loaded && std::abs(bed.depth - amount) < .001f,
                "Pour state lost on reload");
        for (int i = 0; i < 100; ++i)
            game.tick(scene, bank, 1.f / 60);
        const float towardsPortal = bed.across.x * tau / 4;
        const Vec3 crossing{bed.farStair.x, floorY, bed.control.z + 2.f};
        walker.arrive(crossing, towardsPortal);
        for (int i = 0; i < 200; ++i)
            walker.move(scene, {0, 1}, kPhysicsStep);
        require(std::abs(walker.position().x - (bed.closed.lo.x + bed.closed.hi.x) * .5f) < .8f,
                "Hot floor crossing still open");
        const float health = game.loadout.health + game.loadout.armour;
        game.tick(scene, walker.position(), .02f);
        require(game.combat.scalded && game.loadout.health + game.loadout.armour < health,
                "Casting bed failed to burn");
        walker.arrive(bed.farStair, bed.ascent.z>0 ? tau/2 : 0);
        for (int i = 0; i < 87; ++i)
            walker.move(scene, {0, 1}, kPhysicsStep);
        require(std::abs(walker.position().y - floorY - 2.2f) < .1f, "Casting gallery stairs blocked");
        walker.arrive(walker.position(), towardsPortal);
        for (int i = 0; i < 171; ++i)
            walker.move(scene, {0, 1}, kPhysicsStep);
        require(std::abs(walker.position().x - bed.nearStair.x) < .45f &&
                    std::abs(walker.position().y - floorY - 2.2f) < .1f,
                "Cannot cross gallery over molten metal");
        walker.arrive(walker.position(),bed.ascent.z>0 ? 0 : tau/2);
        for (int i = 0; i < 100; ++i)
            walker.move(scene, {0, 1}, kPhysicsStep);
        require(std::abs(walker.position().y - floorY) < .15f, "Cannot descend to the portal bank");
        scene.setPour(0);
        std::println("Foundry pour, checkpoint, hot floor, closed crossing and gallery escape: PASS");
    }
    require(!scene.rotors.empty(), "No spike rotor in campaign");
    for (const auto &rotor : scene.rotors) {
        const auto initial = rotor.pose(0);
        require(length(rotor.lamp(initial) - rotor.lamp(rotor.pose(2))) > .01f, "Rotor light is stationary");
        const auto feet = rotor.hub + initial.toWorld({2.f, -1.04f, 0});
        const auto hits = [&](Vec3 at, float time) {
            Station game;
            game.elapsed = time;
            game.tick(scene, at, 0);
            return game.combat.damage > 0;
        };
        require(hits(feet, 0) && !hits(feet, .5f) && !hits(feet + Vec3{0, 2, 0}, 0),
                "Rotor hit differs from its moving arms");
    }
    std::println("Spike rotors: PASS");
    for (const auto &d : doors) {
        for (const auto &prop : scene.props)
            require(std::abs(prop.base.y - d.base) > 3 || d.distance(prop.base) >= 3.2f + prop.half - .02f, "Prop in a door approach");
        Vec3 n = d.alongX ? Vec3{0, 0, 1} : Vec3{1, 0, 0};
        const Vec3 at = {d.x, d.base, d.z};
        for (float t : {-2.f, -1.f, 1.f, 2.f}) {
            const auto p = at + n * t;
            bool ground = false, obstacle = false;
            for (auto id : scene.solids[sectorAt(p)]) {
                if (id >= scene.firstMovingBox)
                    continue;
                const auto &b = scene.collision[id];
                if (p.x + .24f < b.lo.x || p.x - .24f > b.hi.x || p.z + .24f < b.lo.z || p.z - .24f > b.hi.z)
                    continue;
                obstacle |= b.lo.y < d.base + 1.6f && b.hi.y > d.base + .4f;
                ground |= std::abs(b.hi.y - d.base) < .4f;
            }
            if (!ground || obstacle)
                throw std::runtime_error(std::format("Obstructed doorway {} -> {} at {:.1f}, {:.1f}", sectors[d.a].name,
                                                     sectors[d.b].name, p.x, p.z));
        }
    }
    for (const Sector &room : sectors) {
        if (room.plots == 1)
            continue;
        const auto &solids = scene.solids[&room - sectors.data()];
        for (const RoomRect &plot : std::span(room.hallPlots).first(room.plots))
            require(std::ranges::any_of(solids,
                                        [&](std::size_t id) {
                                            if (id >= scene.firstMovingBox)
                                                return false;
                                            const auto &box = scene.collision[id];
                                            const auto centre = (box.lo + box.hi) * .5f;
                                            return plot.contains(centre.x, centre.z, -3.f) &&
                                                   box.lo.y < room.base + 1.6f && box.hi.y > room.base + .4f;
                                        }),
                    "Empty interior in a merged hall plot");
    }
    bool passed = true;
    for (int stage = 0; stage < kLevels; ++stage) {
        const auto key = std::ranges::find_if(pickups, [&](const Pickup &p) {
            return p.item == Item::Keycard && sectors[sectorAt(p.at)].level == stage;
        });
        if (key == pickups.end())
            throw std::runtime_error("Missing campaign key");
        // The grid ignores every door, so the way to the key must not lead through the locked rooms.
        const auto in = route(scene, kArrivals[stage].feet, key->at);
        const bool beforeLock = std::ranges::none_of(in, [&](Vec3 p) {
            const int room = sectorAt(p);
            return room == objectives[stage].guardHall || room == objectives[stage].portalRoom;
        });
        const Vec3 portal = objectives[stage].portal;
        const auto out = route(scene, key->at, portal);
        Station game;
        game.tick(scene, portal, 0);
        const bool blocksWithoutKey = !game.complete;
        game.loadout.keys |= 1u << stage;
        game.tick(scene, portal, 0);
        const bool blocksWithLivingGuards = !game.complete && !game.portalReady();
        const int hall = objectives[stage].guardHall;
        std::vector<std::size_t> guardIds;
        for (std::size_t i = 0; i < spawns.size(); ++i)
            if (spawns[i].portalGuard && spawnRooms[i] == hall)
                guardIds.push_back(i);
        clear(scene);
        Station assault;
        assault.pourProgress = 1; // nothing but the guards and the key in the foundry, too
        assault.loadout.keys = 1u << stage;
        assault.tick(scene, key->at, 0);
        bool heldUntilLast = guardIds.size() >= 2;
        for (const auto i : guardIds) {
            heldUntilLast &= !assault.portalReady();
            const auto &spawn = spawns[i];
            StationCheck::explode(assault, scene, spawn.post + Vec3{0, breedOf(spawn.kind).height * .5f, 0}, .2f,
                                  10000);
        }
        const bool withKey = assault.portalReady();
        assault.loadout.keys = 0;
        assault.show(scene);
        const bool opens = heldUntilLast && withKey && !assault.portalReady();
        const bool ok =
            opens && !in.empty() && beforeLock && !out.empty() && blocksWithoutKey && blocksWithLivingGuards;
        std::println("Level {}: {} cells to key, {} to exit, {} guards, last kill {}: {}", stage + 1, in.size(),
                     out.size(), guardIds.size(), opens ? "unlocks" : "FAILED", ok ? "PASS" : "FAIL");
        passed &= ok;
    }
    {
        Station game;
        const auto fish = std::ranges::find(spawns, Kind::Rotfish, &Spawn::kind) - spawns.begin();
        game.tick(scene, spawns[fish].post, 0);
        const auto &box = scene.collision[scene.firstMovingBox + fish];
        const Vec3 target = (box.lo + box.hi) * .5f;
        game.loadout.owned[1] = true;
        game.loadout.weapon = Weapon::Shotgun;
        game.loadout.rounds(Ammo::Shells) = 20;
        CameraView view{};
        view.eye = target + Vec3{0, 3, 0};
        view.forward = {0, -1, 0};
        view.right = {1, 0, 0};
        require(game.fire(scene, view) && game.fallen() == 1, "Shot through water failed to kill intake fish");
    }
    checkNearMiss(scene);
    checkPoise(scene);
    checkCompoundRooms(scene);
    checkInventory(scene, assets);
    checkRicochet(scene);
    checkFreezeAndReset(scene);
    checkPhysicsAndEffects(scene);
    {
        TestSlot slot;
        const MainMenu startMenu{false, false, false};
        const MainMenu pauseMenu{false, true, true};
        const MainMenu matchMenu{true, true, false};
        require(startMenu.action(0) == MenuAction::NewGame && pauseMenu.action(0) == MenuAction::Resume &&
                    pauseMenu.action(1) == MenuAction::Photo && pauseMenu.row_of(MenuAction::Settings) == 5 &&
                    matchMenu.action(2) == MenuAction::EndMatch && matchMenu.labels().back() == "QUIT",
                "Main menu actions lost their rows");
        require(startMenu.labels().size() == 7 && pauseMenu.labels().size() == 9 &&
                    startMenu.action(startMenu.row_of(MenuAction::Modes)) == MenuAction::Modes &&
                    startMenu.action(startMenu.row_of(MenuAction::Records)) == MenuAction::Records,
                "Main menu no longer groups challenges");
        const std::array shot{L"game", L"--capture", L"menu.bmp", L"--menu", L"pause", L"--size", L"800", L"600"};
        const auto menuCapture = parseOptions(shot);
        require(menuCapture.menus.size() == 1 && menuCapture.menus.front() == Options::MenuPage::Pause && menuCapture.width == 800 &&
                    menuCapture.height == 600,
                "Menu capture resolution ignored");
        Settings cfg;
        Settings limits;
        limits.renderScale = std::numeric_limits<int>::min();
        limits.clamp();
        require(limits.renderScale == 50 && limits.change(Settings::Upscaling, -1) && limits.renderScale == 100,
                "Invalid render scale or preset wraparound");
        require(limits.change(Settings::FieldOfView, std::numeric_limits<int>::max()) && limits.fov == 120,
                "Large FOV adjustment overflowed");
        require(cfg.tanHalfVerticalFov() == kTanHalfFov && cfg.mouseScale() == 1.f, "Default settings mismatch");
        require(cfg.change(Settings::MouseSensitivity, 3) && cfg.mouseSensitivity == 115, "Sensitivity step failed");
        require(cfg.change(Settings::InvertY, 0, true) && cfg.invertY, "Invert Y toggle failed");
        require(cfg.change(Settings::FieldOfView, -1) && cfg.fov == 95 && cfg.tanHalfVerticalFov() < kTanHalfFov,
                "FOV step failed");
        require(cfg.change(Settings::CameraSway, 0, true) && !cfg.cameraMotion, "Camera motion toggle failed");
        require(cfg.change(Settings::SoundVolume, -1) && cfg.soundVolume == 90, "Sound volume step failed");
        require(cfg.change(Settings::MusicVolume, -2) && cfg.musicVolume == 80, "Music volume step failed");
        require(cfg.change(Settings::Fullscreen, 1) && !cfg.fullscreen, "Fullscreen toggle failed");
        require(cfg.change(Settings::Vsync, 1) && !cfg.vsync, "VSync toggle failed");
        require(cfg.change(Settings::RayTracer, 1, false, {.hardwareRt = true}) && cfg.computeBvh,
                "Ray tracer toggle failed");
        require(cfg.change(Settings::AntiAliasingMode, -1) && cfg.antiAliasing == AntiAliasing::Fxaa,
                "Anti-aliasing step failed");
        require(cfg.change(Settings::Upscaling, -1) && cfg.renderScale == 67 && cfg.effectiveAa() == AntiAliasing::Taa,
                "Upscaling step failed");
        // While upscaling (<100%) or path tracing is active, manual AA selection is locked to the working resolver.
        require(!cfg.change(Settings::AntiAliasingMode, 1), "AA changed while temporal upscaling was active");
        require(cfg.change(Settings::RenderMode, 1) && cfg.pathTraced && cfg.effectiveAa() == AntiAliasing::Off &&
                    !cfg.change(Settings::AntiAliasingMode, 1),
                "Render mode toggle or PT AA lock failed");
        {
            // Indirect light follows the tracer until the player decides, and the path tracer always has it.
            Settings light;
            const RenderCaps hardware{.hardwareRt = true}, none{.hardwareRt = true, .indirectLight = false};
            require(light.usesIndirectLight(hardware) && !light.usesIndirectLight({.hardwareRt = false}) &&
                        !light.usesIndirectLight(none) && !light.change(Settings::IndirectLight, 1, true, none),
                    "Indirect light has the wrong default");
            require(light.change(Settings::IndirectLight, 1, true, hardware) && light.indirectLight == false &&
                        !light.usesIndirectLight(hardware) &&
                        light.change(Settings::IndirectLight, 1, true, {.hardwareRt = false}) &&
                        light.usesIndirectLight({.hardwareRt = false}),
                    "Indirect light toggle failed");
            light.pathTraced = true;
            require(!light.change(Settings::IndirectLight, 1, true, hardware), "Path tracing let go of indirect light");
        }
        cfg.indirectLight = false;
        require(cfg.change(Settings::Brightness, 1) && cfg.brightness == 110, "Brightness step failed");
        require(cfg.change(Settings::CrosshairStyle, 1) && cfg.crosshair == Crosshair::Dot, "Crosshair step failed");
        require(cfg.change(Settings::ShowFps, 0, true) && !cfg.showFps, "Show FPS toggle failed");
        // Character detail follows the video memory until the player chooses; the levels in memory keep their meshes.
        const RenderCaps smallGpu{.ampleVideoMemory = false, .smoothCharactersLoaded = false};
        require(Settings{}.usesSmoothCharacters({}) && !Settings{}.usesSmoothCharacters(smallGpu),
                "Character detail default ignores video memory");
        require(cfg.change(Settings::CharacterDetail, 1, false, smallGpu) && cfg.smoothCharacters == true &&
                    cfg.menu_lines(0, smallGpu)[Settings::CharacterDetail].find("HIGH (RESTART)") != std::string::npos,
                "Character detail toggle failed");
        require(cfg.change(Settings::InterfaceLanguage, 1) && cfg.language == Language::Russian &&
                    cfg.change(Settings::UiScale, 1) && cfg.uiScale == 105,
                "UI preferences ignored");
        Settings preferences;
        for (std::size_t i = 0; i < kLanguages.size(); ++i) {
            const auto language = static_cast<Language>(i);
            const wchar_t *languageArgs[]{L"Stahlhoelle", L"--language", kLanguages[i].code.data()};
            require(parseOptions(languageArgs).language == language && preferences.language == language,
                    "Language selection mismatch");
            Settings loaded;
            require(preferences.save(slot.dir) && loaded.load(slot.dir) && loaded.language == language,
                    "Language preference not restored");
            const auto checkRow = [&](std::string_view text) {
                unsigned length = 0;
                while (!text.empty()) {
                    require(readGlyph(text) != '?', "Unsupported letter in localized interface");
                    ++length;
                }
                require(length <= 4 * gpu::kTextRowWords, "Localized row exceeds the HUD width");
            };
            for (const auto &row : preferences.menu_lines(Settings::InterfaceLanguage))
                checkRow(translate(row, language));
            for (auto hint : kModeHints)
                checkRow(translateHint(hint, language, "SHIFT"));
            for (auto hint : {"LEFT RIGHT - SAVE / LOAD    ENTER - CHOOSE", "ARROWS - CHANGE    ENTER - TOGGLE    ESC - BACK",
                              "F / LMB AUTOFOCUS   WHEEL FOCUS   ARROWS DOF", "- + FOV  F2 PT  F3 HUD  F12 SAVE  ESC EXIT"})
                checkRow(translate(hint, language));
            require(preferences.change(Settings::InterfaceLanguage, 1), "Could not cycle language");
        }
        require(preferences.language == Language::English && preferences.change(Settings::InterfaceLanguage, -1) &&
                    preferences.language == kLastLanguage, "Language cycle does not wrap");
        std::println("Language selection, storage, key hints and HUD text width: PASS");
        require(cfg.save(slot.dir), "Settings save failed");

        Settings restored;
        require(restored.load(slot.dir) && restored == cfg, "Settings round-trip failed");
        {
            // A stream held open without delete sharing prevents replacing the destination on Windows.
            const auto path = Settings::filePath(slot.dir);
            std::ifstream held(path, std::ios::binary);
            const std::string before(std::istreambuf_iterator<char>{held}, {});
            require(!before.empty() && !Settings{}.save(slot.dir), "Expected settings replacement failure");
            held.close();
            std::ifstream after(path, std::ios::binary);
            require(std::string(std::istreambuf_iterator<char>{after}, {}) == before, "Failed save lost settings");
        }
        require(Settings{}.save(slot.dir), "Could not replace existing settings");
        Settings fresh;
        require(fresh.load(slot.dir) && fresh == Settings{}, "Replacement settings did not match defaults");
        {
            TestSlot blocked;
            const auto destination = Settings::filePath(blocked.dir);
            std::filesystem::create_directory(destination);
            require(!cfg.save(blocked.dir) && std::filesystem::is_directory(destination),
                    "Settings writer removed the destination after a failed rename");
        }
        {
            std::ofstream malformed(Settings::filePath(slot.dir), std::ios::trunc);
            malformed << "mouse_sensitivity 9999\nfov 10\nsound_volume -20\nanti_aliasing 99\nrender_scale 61\n"
                         "brightness 500\ncrosshair 99\n";
        }
        require(restored.load(slot.dir) && restored.mouseSensitivity == 300 && restored.fov == 80 &&
                    restored.soundVolume == 0 && restored.antiAliasing == AntiAliasing::Taa &&
                    restored.renderScale == 58 && restored.brightness == 150 && restored.crosshair == Crosshair::Off,
                "Settings clamping failed");
        require(restored.change(Settings::kResetRow, 0, true) && restored == Settings{}, "Settings reset failed");

        // When hardware RT is unavailable or has failed, only the working compute tracer can be selected.
        const RenderCaps noHwRt{.hardwareRt = false};
        require(restored.usesComputeBvh(noHwRt) && !restored.change(Settings::RayTracer, 1, true, noHwRt) &&
                    !restored.change(Settings::RayTracer, -1, false, noHwRt),
                "Broken hardware RT remained selectable");
        const auto lockedRows = restored.menu_lines(Settings::RayTracer, noHwRt);
        require(lockedRows[Settings::RayTracer].find("COMPUTE") != std::string::npos &&
                    lockedRows[Settings::RayTracer].find('<') == std::string::npos,
                "Locked ray tracer row still showed adjustment arrows");

        // Crash-probe and runtime fault persistence per GPU/driver key.
        {
            GpuHealth probeRun(slot.dir);
            require(!probeRun.recover_from_crash(), "Unexpected crash recovery on clean slot");
            probeRun.begin_probe("10de:2684:0001");
        }
        {
            GpuHealth afterCrash(slot.dir);
            require(afterCrash.recover_from_crash() && afterCrash.hardwareBlocked("10de:2684:0001") &&
                        !afterCrash.hardwareBlocked("10de:2684:0002"),
                    "Crash probe did not block the failing driver");
            afterCrash.begin_probe("10de:2684:0002");
            afterCrash.confirm();
        }
        {
            GpuHealth verified(slot.dir);
            require(!verified.recover_from_crash() && verified.verdict("10de:2684:0002") == GpuHealth::Verdict::Good &&
                        verified.hardwareBlocked("10de:2684:0001"),
                    "Confirmed GPU driver state was not persisted");
            verified.begin_probe("10de:2684:0003");
            GpuHealth second(slot.dir);
            require(!second.recover_from_crash() && !second.allow_retry("10de:2684:0001"),
                    "A second instance took over the GPU probe of the first");
            verified.end_session();
            require(verified.allow_retry("10de:2684:0001"), "Cannot store the hardware RT retry");
        }
        {
            GpuHealth retried(slot.dir);
            require(!retried.recover_from_crash() && !retried.hardwareBlocked("10de:2684:0001"),
                    "Hardware RT stayed blocked after a retry was requested");
        }

        FrameState hudState{};
        hudState.screen = Screen::Settings;
        hudState.lines = cfg.menu_lines(0);
        hudState.chosen = 0;
        require(hudState.lines.size() == Settings::kRowCount && hudState.lines.size() <= gpu::kMenuRows,
                "Settings row count exceeds HUD packet");
        for (const auto &row : hudState.lines)
            require(row.size() <= gpu::kTextRowWords * 4, "Settings row overflows HUD text width");
        const auto packet = hudPacket(Player{}.view(16.f / 9.f), hudState, scene);
        const auto &title = packet.text[gpu::kTitleRow * gpu::kTextRowWords + 1];
        require(title.x == 'L' && title.y == 'H' && title.z == 91 && title.w == 'L',
                "The title must encode Ö as a single glyph");
        require(packet.screen.y == float(Screen::Settings) && packet.screen.w == float(Settings::kRowCount) &&
                    packet.lengths[0].y == 8u,
                "Settings HUD packet header mismatch");
        hudState.language = Language::Russian;
        hudState.uiScale = 1.35f;
        const auto russian = hudPacket(Player{}.view(1.f), hudState, scene);
        require(russian.uiScale == 1.35f && russian.text[gpu::kSectorRow * gpu::kTextRowWords].x == 105u &&
                    russian.lengths[0].y == 9u && translate("GAME MODES", Language::German) == "SPIELMODI",
                "Localized HUD glyphs");
        Player looker;
        looker.arrive({0, 1.2f, 0}, 0);
        const float basePitch = looker.view(1.f).forward.y;
        looker.look(0, 100, 1.f, false);
        const float normalPitch = looker.view(1.f).forward.y;
        looker.arrive({0, 1.2f, 0}, 0);
        looker.look(0, 100, 1.f, true);
        const float invertedPitch = looker.view(1.f).forward.y;
        require(normalPitch < basePitch && invertedPitch > basePitch, "Invert Y camera pitch mismatch");

        // Software BVH ray tracer: check tree depth bounds, ray masks, floor hits and shadow occlusion.
        const BvhScene bvh(scene.meshes);
        require(!bvh.blasNodes().empty() && !bvh.triangles().empty() && bvh.blasMaxDepth() < gpu::kBvhStackSize,
                "Invalid BLAS BVH");
        RenderScene renderScene(scene);
        checkDecorations(scene, renderScene);
        // The shader sums the room's own lamps first, then neighbours in sector order.
        std::size_t nextLamp = 0;
        std::vector<std::size_t> firstLamp{0};
        for (auto count : scene.lightCounts)
            firstLamp.push_back(firstLamp.back() + count);
        const auto checkLamps = [&](int room, unsigned gate) {
            for (auto lamp : std::span{scene.lamps}.subspan(firstLamp[room], scene.lightCounts[room])) {
                if (gate)
                    lamp.gate.x = gate;
                require(nextLamp < renderScene.lamps.size() &&
                            std::memcmp(&lamp, &renderScene.lamps[nextLamp], sizeof(lamp)) == 0,
                        "Room lighting order or gate changed");
                ++nextLamp;
            }
        };
        for (int room = 0; room < std::ssize(sectors); ++room) {
            checkLamps(room, 0);
            for (int neighbour = 0; neighbour < std::ssize(sectors); ++neighbour) {
                if (room == neighbour)
                    continue;
                const auto gate = std::ranges::find_if(doors, [&](const Door &d) {
                    return (d.a == room && d.b == neighbour) || (d.b == room && d.a == neighbour);
                });
                if (gate != doors.end())
                    checkLamps(neighbour, 1u + static_cast<unsigned>(gate - doors.begin()));
            }
        }
        require(nextLamp == renderScene.lamps.size(), "Unexpected lamps after last sector");
        Station bvhStation;
        Player bvhPlayer;
        bvhPlayer.arrive(kArrivals[0].feet, kArrivals[0].yaw);
        bvhStation.tick(scene, bvhPlayer.position(), 0);
        const CameraView cam = bvhPlayer.view(16.f / 9.f);
        bvhStation.hold(scene, cam);
        FrameState bvhState{};
        bvhState.room = sectorAt(cam.eye);
        bvhState.lift = bvhStation.lift;
        bvhState.revision = scene.revision;
        const auto poses = renderScene.changedSoftwarePoses(bvhState);
        require(poses.has_value(), "Missing initial compute TLAS");
        const BvhFrameTlas tlas = bvh.buildTlas(scene, *poses);
        for (unsigned sample = 1; sample < 32; ++sample) {
            bvhState.photoSamples = sample;
            require(!renderScene.changedSoftwarePoses(bvhState), "Still frame rebuilt the compute TLAS");
        }
        auto openDoor = roomDoors[bvhState.room].front();
        bvhState.lift[openDoor] = 1.f;
        require(renderScene.changedSoftwarePoses(bvhState).has_value(), "Opening a door kept a stale TLAS");
        bvhState.lift[openDoor] = 0.f;
        require(renderScene.changedSoftwarePoses(bvhState).has_value(), "Closing a door kept a stale TLAS");
        require(tlas.root != gpu::kInvalidBvhIndex && tlas.maxDepth < gpu::kBvhStackSize, "Invalid TLAS BVH");
        const BvhTraceHit downHit = bvh.traceClosest(tlas, cam.eye, {0, -1, 0}, 23u);
        require(downHit.t > 1.f && std::abs(downHit.t - (cam.eye.y - bvhPlayer.position().y)) < .06f,
                "BVH downward ray missed arrival floor");
        const Vec3 bodyCenter = bvhPlayer.position() + Vec3{0, .9f, 0};
        const Vec3 bodyProbe = bodyCenter + Vec3{0, 0, -1.2f};
        const BvhTraceHit withBody = bvh.traceClosest(tlas, bodyProbe, {0, 0, 1}, 15u, .002f, 2.f);
        const BvhTraceHit withoutBody = bvh.traceClosest(tlas, bodyProbe, {0, 0, 1}, 23u, .002f, 2.f);
        require(withBody.t > 0.f && withBody.t < 1.5f && (withoutBody.t < 0.f || withoutBody.t > withBody.t + .2f),
                "BVH ray mask did not separate player body from primary view");
        const Vec3 probeAboveFloor = bvhPlayer.position() + Vec3{0, .6f, -1.5f};
        const BvhTraceHit floorCheck = bvh.traceClosest(tlas, probeAboveFloor, {0, -1, 0}, 23u);
        require(floorCheck.t > .4f && !bvh.visible(tlas, probeAboveFloor, {0, -1, 0}, floorCheck.t + .4f) &&
                    bvh.visible(tlas, probeAboveFloor, {0, -1, 0}, floorCheck.t * .5f) &&
                    !bvh.visible(tlas, bodyProbe, {0, 0, 1}, 2.f),
                "BVH shadow visibility mismatch");
        std::println("Settings, GPU fault fallback and software BVH ray tracer (BLAS depth {}, TLAS depth {}): PASS",
                     bvh.blasMaxDepth(), tlas.maxDepth);

        // Combat feel polish & Photo Mode showcase checks.
        Station feelStation;
        Player feelPlayer;
        feelPlayer.arrive(kArrivals[0].feet, kArrivals[0].yaw);
        feelStation.loadout.owned[static_cast<std::size_t>(Weapon::Shotgun)] = true;
        feelStation.loadout.owned[static_cast<std::size_t>(Weapon::SuperShotgun)] = true;
        feelStation.loadout.owned[static_cast<std::size_t>(Weapon::RocketLauncher)] = true;
        feelStation.loadout.owned[static_cast<std::size_t>(Weapon::Nailgun)] = true; // owned, 0 nails -> skipped
        feelStation.loadout.rounds(Ammo::Shells) = 10;
        feelStation.loadout.rounds(Ammo::Rockets) = 3;
        require(feelStation.loadout.weapon == Weapon::Axe, "Expected Axe at start");
        require(feelStation.cycleWeapon(1) && feelStation.loadout.weapon == Weapon::Shotgun,
                "Wheel forward failed to select Shotgun");
        require(feelStation.cycleWeapon(1) && feelStation.loadout.weapon == Weapon::SuperShotgun,
                "Wheel forward failed to select Super Shotgun");
        require(feelStation.cycleWeapon(1) && feelStation.loadout.weapon == Weapon::RocketLauncher,
                "Wheel forward failed to skip empty Nailgun");
        require(feelStation.cycleWeapon(1) && feelStation.loadout.weapon == Weapon::Axe,
                "Wheel forward failed to wrap back to Axe");
        require(feelStation.cycleWeapon(-1) && feelStation.loadout.weapon == Weapon::RocketLauncher,
                "Wheel backward failed to wrap to Rocket Launcher");
        require(feelStation.select(Weapon::Shotgun) && feelStation.loadout.weapon == Weapon::Shotgun,
                "Direct select failed");
        require(feelStation.quickSwitch() && feelStation.loadout.weapon == Weapon::RocketLauncher,
                "Quick-switch failed to return to previous weapon");
        require(feelStation.quickSwitch() && feelStation.loadout.weapon == Weapon::Shotgun,
                "Second quick-switch failed to toggle back");

        // Viewmodel sway, recoil kickback and Photo Mode weapon hiding.
        for (int s = 0; s < 40; ++s)
            feelStation.sway(0.f, 0.f, 1.f / 60.f, true, 0.f);
        const CameraView restView = feelPlayer.view(16.f / 9.f);
        feelStation.hold(scene, restView, true);
        const Vec3 restOrigin = scene.placements[scene.slots.weapon].origin;
        require(scene.placements[scene.slots.weapon].shown, "Held weapon should be visible in gameplay");
        feelStation.sway(140.f, -80.f, kPhysicsStep, true, 0.f);
        feelStation.hold(scene, restView, true);
        const Vec3 swayedOrigin = scene.placements[scene.slots.weapon].origin;
        require(length(swayedOrigin - restOrigin) > .005f && feelStation.viewmodelMoving(),
                "Mouse look did not displace viewmodel");
        for (int s = 0; s < 120; ++s)
            feelStation.sway(0.f, 0.f, 1.f / 60.f, true, 0.f);
        require(!feelStation.viewmodelMoving(), "Viewmodel sway did not settle back to rest");
        require(feelStation.fire(scene, restView), "Test shot failed");
        feelStation.hold(scene, restView, true);
        const Vec3 kickedOrigin = scene.placements[scene.slots.weapon].origin;
        require(dot(restOrigin - kickedOrigin, normalize(restView.forward)) > .015f,
                "Firing did not kick viewmodel backward");
        feelStation.hold(scene, restView, false);
        require(!scene.placements[scene.slots.weapon].shown && scene.placements[scene.slots.body].shown,
                "Photo Mode hold must hide floating weapon while keeping 3rd-person body");

        // Directional damage origin on blast hit.
        feelStation.select(Weapon::RocketLauncher);
        feelStation.tick(scene, feelPlayer.position(), 1.f);
        CameraView downView = restView;
        downView.forward = {0.f, -1.f, 0.f};
        downView.right = {1.f, 0.f, 0.f};
        downView.up = {0.f, 0.f, 1.f};
        feelStation.combat = {};
        require(feelStation.fire(scene, downView), "Rocket self-splash shot failed");
        for (int s = 0; s < 20 && feelStation.combat.damage <= 0.f; ++s)
            feelStation.tick(scene, feelPlayer.position(), 1.f / 60.f);
        require(feelStation.combat.damage > 0.f && feelStation.combat.damageFrom.has_value(),
                "Rocket blast did not record directional damageFrom");

        // Photo Mode & directional hit HUD packet packing and glyph safety.
        PhotoMode camera;
        require(camera.zoom(-1) && camera.changeAperture(1), "Photo camera controls did not adjust the lens");
        camera.focus = 4.7f;
        require(camera.lensLabel() == "FOV 85   DOF F/2.8   FOCUS 4.7 M", "Photo lens label mismatch");
        FrameState photoState{};
        photoState.room = sectorAt(restView.eye);
        photoState.flags = kPathTraced | kPhotoHud | kPhotoBodyShown;
        photoState.hurt = .8f;
        photoState.hurtX = .6f;
        photoState.hurtY = -.8f;
        photoState.dofAperture = camera.aperture();
        photoState.dofFocus = camera.focus;
        photoState.photoSamples = 128;
        photoState.photoLens = camera.lensLabel();
        photoState.prompt = "- + FOV  F2 PT  F3 HUD  F12 SAVE  ESC EXIT";
        const auto photoPacket = hudPacket(restView, photoState, scene);
        require(std::abs(photoPacket.cameraFx.x - .6f) < 1e-5f && std::abs(photoPacket.cameraFx.y + .8f) < 1e-5f &&
                    std::abs(photoPacket.cameraFx.z - .024f) < 1e-5f &&
                    std::abs(photoPacket.cameraFx.w - 4.7f) < 1e-5f,
                "cameraFx packet mismatch");
        require(photoPacket.lengths[0].x == 10u && photoPacket.lengths[0].y == photoState.photoLens.size(),
                "Photo Mode HUD title or lens line length mismatch");
        for (std::size_t wordIdx = 0; wordIdx < std::size(photoPacket.text); ++wordIdx) {
            const gpu::uvec4 w = photoPacket.text[wordIdx];
            for (const std::uint32_t ch : {w.x, w.y, w.z, w.w})
                require(ch == 0u || (ch >= 32u && ch <= 91u), "HUD text contains unsupported typeface glyph");
        }
        const BvhTraceHit hideSelfHit = bvh.traceClosest(tlas, bodyProbe, {0, 0, 1}, 7u, .002f, 2.f);
        require(hideSelfHit.t < 0.f || hideSelfHit.t > withBody.t + .2f,
                "Photo Mode mask 7 failed to hide player body when camera is inside head");
        std::println("Weapon wheel/quick-switch, viewmodel inertia, directional hit origin and Photo Mode DoF HUD: PASS");

        // Model & texture quality pipeline checks: 32-bit BVH indices, watertight PN-triangles, smooth tubes/balls,
        // perceptual skin/panel upscaling and fullbright isolation.
        require(bvh.triangles().size() < 20'000'000u && bvh.blasNodes().size() < 20'000'000u,
                "BVH buffer size exceeded expected geometry budget");
        const auto soldier = loadModel(assets / "models/soldier.mdl", assets / "palette.lmp", Stance::Standing, 4, 10);
        require(soldier.width >= 512 && soldier.height >= 512 && soldier.frames.size() == 10 &&
                    soldier.frames[0].triangles().size() >= 3000 &&
                    std::ranges::any_of(soldier.texels, [](std::uint32_t px) { return (px >> 31) != 0; }),
                "Soldier model or emissive optics missing");
        require(soldier.surface.size() == soldier.texels.size() && soldier.body,
                "Soldier lost its relief or its bones");
        for (const auto file : {"soldier.mdl", "enforcer.mdl", "knight.mdl", "hellknight.mdl", "player.mdl"}) {
            const auto actor = loadModel(assets / "models" / file, assets / "palette.lmp", Stance::Standing, 1, 200);
            const auto &bind = actor.frames.front();
            require(std::ranges::all_of(bind.triangles(), [&](unsigned i) { return i < bind.vertices.size(); }),
                    "Invalid character triangle index");
            if (std::string_view{file} == "player.mdl") {
                const auto bot = loadModel(assets / "models" / file, assets / "palette.lmp", Stance::Standing, 1, 1, 208);
                require(bot.width == actor.width && bot.height == actor.height && bot.texels != actor.texels &&
                            bot.frames.front().vertices.size() == bind.vertices.size(),
                        "Arena uniform and player skin layouts diverged");
            }
            for (const auto &frame : actor.frames) {
                require(frame.vertices.size() == bind.vertices.size() && frame.triangles() == bind.triangles(),
                        "Equipment changed topology during animation");
                require(std::ranges::all_of(frame.vertices, [](const Vertex &v) {
                    return std::isfinite(length(v.position)) && std::abs(length(v.normal) - 1.f) < .01f &&
                           v.u >= 0 && v.u <= 1 && v.v >= 0 && v.v <= 1;
                }), "Invalid animated accessory position, normal or skin coordinate");
            }
        }
        const auto heldShotgun = loadModel(assets / "models/shotgun.mdl", assets / "palette.lmp", Stance::Held, 8, 8);
        require(heldShotgun.width >= 768 && heldShotgun.height >= 768 && heldShotgun.frames.size() == 8 &&
                    heldShotgun.frames[0].vertices[0].position != heldShotgun.frames[2].vertices[0].position,
                "Upgraded SMD2 held shotgun skin or recoil animation missing");
        const auto basePlayer = loadModel(assets / "models/player.mdl", assets / "palette.lmp", Stance::Standing, 4, 1, -1);
        const auto cobaltPlayer = loadModel(assets / "models/player.mdl", assets / "palette.lmp", Stance::Standing, 4, 1, 208);
        require(basePlayer.texels.size() == cobaltPlayer.texels.size() && basePlayer.texels != cobaltPlayer.texels,
                "Deathmatch shirt mask recoloring failed");

        // Also verify legacy Quake IDPO v6 loader, stain remapping and watertight PN-triangle subdivision on a fixture.
        TestSlot mdlDir;
        const auto legacyMdl = mdlDir.dir / "soldier.mdl";
        {
            std::ofstream out(legacyMdl, std::ios::binary);
            const auto put32 = [&](std::int32_t v) { out.write(reinterpret_cast<const char *>(&v), 4); };
            const auto putF = [&](float v) { out.write(reinterpret_cast<const char *>(&v), 4); };
            put32(0x4f504449); // "IDPO"
            put32(6);
            for (float f : {1.f, 1.f, 1.f, 0.f, 0.f, 0.f, 1.f, 0.f, 0.f, 0.f})
                putF(f);
            for (std::int32_t n : {1, 4, 4, 5, 2, 1, 0, 0})
                put32(n);
            putF(0.f);
            put32(0); // single skin, 4x4 with stain (66), glowing stain (224) and muzzle flash (240)
            const std::array<std::uint8_t, 16> skinBytes{66, 66, 224, 180, 180, 180, 180, 180,
                                                         180, 180, 180, 180, 180, 180, 180, 240};
            out.write(reinterpret_cast<const char *>(skinBytes.data()), skinBytes.size());
            // 5 skin vertices (verts 1 and 4 are UV-seam twins at identical 3D coordinates)
            const std::int32_t sv[5][3]{{0, 0, 0}, {1, 2, 0}, {0, 0, 2}, {0, 3, 3}, {1, 2, 1}};
            out.write(reinterpret_cast<const char *>(sv), sizeof(sv));
            const std::int32_t tris[2][4]{{1, 0, 1, 2}, {0, 4, 3, 2}};
            out.write(reinterpret_cast<const char *>(tris), sizeof(tris));
            put32(0); // single frame
            char frameHdr[24]{};
            out.write(frameHdr, sizeof(frameHdr));
            const std::uint8_t pv[5][4]{{10, 10, 10, 0}, {30, 10, 10, 0}, {20, 30, 10, 0}, {40, 30, 20, 0}, {30, 10, 10, 0}};
            out.write(reinterpret_cast<const char *>(pv), sizeof(pv));
        }
        const auto rawGun = loadModel(legacyMdl, assets / "palette.lmp", Stance::Held, 1, 1, -1, 0);
        const auto sub1Gun = loadModel(legacyMdl, assets / "palette.lmp", Stance::Held, 4, 1, -1, 1);
        const auto sub2Gun = loadModel(legacyMdl, assets / "palette.lmp", Stance::Held, 8, 1, -1, 2);
        require(!(rawGun.texels[0] >> 31) && !(rawGun.texels[2] >> 31) && (rawGun.texels[15] >> 31),
                "Legacy soldier stain remap or emissive bit failed");
        require(sub1Gun.frames[0].indices.size() == rawGun.frames[0].indices.size() * 4 &&
                    sub2Gun.frames[0].indices.size() == rawGun.frames[0].indices.size() * 16 &&
                    sub2Gun.width == rawGun.width * 8 && sub2Gun.height == rawGun.height * 8,
                "PN-triangle subdivision or weapon 8x skin scale mismatch");
        const auto countOpenEdges = [](const Mesh &m) {
            using QPos = std::tuple<int, int, int>;
            const auto q = [](Vec3 p) -> QPos {
                return {static_cast<int>(std::lround(p.x * 100000.f)), static_cast<int>(std::lround(p.y * 100000.f)),
                        static_cast<int>(std::lround(p.z * 100000.f))};
            };
            std::map<std::pair<QPos, QPos>, int> edgeUse;
            for (std::size_t idx = 0; idx + 2 < m.indices.size(); idx += 3) {
                const std::array pts{q(m.vertices[m.indices[idx]].position), q(m.vertices[m.indices[idx + 1]].position),
                                     q(m.vertices[m.indices[idx + 2]].position)};
                for (int k = 0; k < 3; ++k) {
                    const auto a = pts[k], b = pts[(k + 1) % 3];
                    if (a != b)
                        ++edgeUse[{std::min(a, b), std::max(a, b)}];
                }
            }
            std::size_t boundary = 0;
            for (const auto &[edge, count] : edgeUse)
                if (count == 1)
                    ++boundary;
            return boundary;
        };
        // Every single boundary edge of the original mesh splits into 2^subdiv boundary edges; any crack along an
        // interior or UV-seam edge would inflate `countOpenEdges` above `rawBoundary * (1 << subdiv)`.
        const std::size_t rawBoundary = countOpenEdges(rawGun.frames[0]);
        require(countOpenEdges(sub1Gun.frames[0]) == rawBoundary * 2 &&
                    countOpenEdges(sub2Gun.frames[0]) == rawBoundary * 4,
                "PN-triangle subdivision introduced a mesh crack across an interior or UV-seam edge");

        Builder shapeBuilder;
        shapeBuilder.tube(Iron, {0, 0, 0}, {0, 1, 0}, .25f, 20);
        shapeBuilder.ball(Crimson, {2, 0, 0}, .4f);
        const Scene shapeScene = shapeBuilder.finish();
        bool foundSmoothTubeQuad = false, foundSmoothSphereTri = false;
        for (const auto &mesh : shapeScene.meshes) {
            const Mesh &m = *mesh;
            for (std::size_t idx = 0; idx + 2 < m.indices.size(); idx += 3) {
                const Vec3 n0 = m.vertices[m.indices[idx]].normal;
                const Vec3 n1 = m.vertices[m.indices[idx + 1]].normal;
                const Vec3 n2 = m.vertices[m.indices[idx + 2]].normal;
                if (dot(n0, n1) < .995f && std::abs(n0.y) < .01f && std::abs(n1.y) < .01f)
                    foundSmoothTubeQuad = true;
                if (dot(n0, n1) < .995f && dot(n1, n2) < .995f && std::abs(n0.y) > .05f)
                    foundSmoothSphereTri = true;
            }
        }
        require(foundSmoothTubeQuad && foundSmoothSphereTri, "Procedural tube or ball is missing smooth radial normals");

        std::array<std::uint8_t, 768> testPalette{};
        for (int p = 0; p < 256; ++p) {
            const auto v = static_cast<std::uint8_t>(p);
            testPalette[p * 3] = testPalette[p * 3 + 1] = testPalette[p * 3 + 2] = v;
        }
        // 4x4 image with a shaded diagonal ramp and one isolated fullbright pixel (index 240).
        const std::array<std::uint8_t, 16> testIdx{
            20, 20,  90, 96,
            20, 88,  94, 20,
            86, 92,  20, 20,
            20, 20,  20, 240,
        };
        const auto refinedSkin = refineSkin(testIdx, 4, 4, testPalette, 4);
        require(refinedSkin.size() == 256, "refineSkin 4x output size mismatch");
        unsigned insideGlow = 0, outsideGlow = 0;
        for (unsigned y = 0; y < 16; ++y)
            for (unsigned x = 0; x < 16; ++x) {
                const unsigned g = refinedSkin[y * 16 + x] >> 31;
                if (x >= 12 && y >= 12)
                    insideGlow += g;
                else
                    outsideGlow += g;
            }
        require(outsideGlow == 0 && insideGlow >= 12 && insideGlow <= 16,
                "Fullbright glow bit bled outside its 4x4 upscaled block or was lost");
        const std::array<std::uint32_t, 4> panelIn{0xff202020u, 0xffe0e0e0u, 0xff202020u, 0xffe0e0e0u};
        const auto refinedPanel = refineRgba(panelIn, 2, 2, 4);
        require(refinedPanel.size() == 64 && ((refinedPanel[7] >> 24) & 127u) > ((refinedPanel[0] >> 24) & 127u) + 15u,
                "refineRgba wall panel height relief mismatch");
        std::println("PN-triangle watertight meshes ({} BVH tris), smooth tubes/spheres and perceptual skin/panel upscaling: PASS",
                     bvh.triangles().size());
    }
    checkChallenges(scene);
    require(scene.pods.size() >= 2, "Missing specimens for wound test");
    for (unsigned id = 0; id < 2; ++id) {
        clear(scene);
        Station game;
        const auto &pod = scene.pods[id];
        const Vec3 aside = kArrivals[0].feet;
        game.tick(scene, aside, 0);
        const auto enemy = release(game, scene, pod);
        require(enemy.has_value(), "Cannot release specimen for wound test");
        const auto bleeds = [&](WoundFluid fluid) {
            return std::ranges::any_of(std::span(scene.placements).subspan(scene.slots.drops, kDrops),
                                       [&](const Placement &p) { return p.shown && p.frame == unsigned(fluid); });
        };
        // The capsule itself sprays for a while.
        game.protection = 30;
        for (int tick = 0; tick < 2 * kPhysicsHz || bleeds(WoundFluid::Acid); ++tick)
            game.tick(scene, aside, kPhysicsStep);
        game.loadout.owned.fill(true);
        game.loadout.ammo.fill(50);
        game.loadout.weapon = Weapon::Nailgun;
        const auto middle = [&] {
            const auto &box = scene.collision[scene.firstMovingBox + *enemy];
            return (box.lo + box.hi) * .5f;
        };
        const std::array sides{Vec3{1, 0, 0}, Vec3{-1, 0, 0}, Vec3{0, 0, 1}, Vec3{0, 0, -1}};
        const auto side = std::ranges::find_if(sides, [&](Vec3 way) { return scene.castRay(middle(), way, 1) >= 1; });
        require(side != sides.end(), "No room beside a specimen");
        require(game.fire(
                    scene,
                    {.eye = middle() + *side, .forward = -*side, .right = cross(-*side, {0, 1, 0}), .up = {0, 1, 0}}) &&
                    game.combat.struck && !game.combat.felled,
                "Cannot wound a specimen");
        game.tick(scene, aside, kPhysicsStep);
        require(bleeds(WoundFluid::Acid) && !bleeds(WoundFluid::Blood), "Specimen hit produced blood");
        StationCheck::explode(game, scene, middle(), 1.f, 10000.f);
        require(game.fallen() == 1, "A blast did not kill a specimen");
        game.tick(scene, aside, kPhysicsStep);
        require(!bleeds(WoundFluid::Blood), "Lethal blast produced blood for a specimen");
    }
    clear(scene);
    {
        Station station;
        const auto start = kArrivals[0].feet;
        station.tick(scene, start, 0);
        const auto lamp = scene.rigs[0].lamp;
        CameraView view = Player{}.view(1.f);
        view.eye = lamp - Vec3{0, 1.1f, 1.1f};
        view.forward = normalize(lamp - view.eye);
        FrameState rigState{};
        rigState.room = sector::intake;
        const auto intact = hudPacket(view, rigState, scene);
        require(intact.shaft.w > 0 && intact.cloudCount && intact.clouds[intact.cloudCount - 1].particles.z == gpu::kSteamCloud,
                "Lamp or steam missing at intake");
        require(station.fire(scene, view) && (scene.brokenLights & 1u), "Suspended light cannot break");
        const auto broken = hudPacket(view, rigState, scene);
        require(broken.shaft.w == 0 && broken.cloudCount == intact.cloudCount + 1 &&
                    broken.clouds[broken.cloudCount - 1].particles.z == gpu::kFireCloud,
                "Broken pendant did not switch from light shaft to fire");
        station.protection = 30;
        const auto guards = station.guardsLeft();
        for (int i = 0; i < 11 * kPhysicsHz && !scene.openPods; ++i)
            station.tick(scene, start, kPhysicsStep);
        require(scene.openPods == 1 && guards == station.guardsLeft(), "Incubator release changed guards or failed");
        for (int i = 0; i < 11 * kPhysicsHz; ++i)
            station.tick(scene, start, kPhysicsStep);
        require(scene.openPods == 1, "Second intake pod should require a manual breach");
        require(scene.pods.size() >= 18, "Mutant incubator pods were not distributed across campaign rooms");
        // Verify two-shot capsule breach: 1st shotgun blast cracks glass, 2nd blast shatters pod 1 and releases A-08.
        {
            station.loadout.owned[static_cast<std::size_t>(Weapon::Shotgun)] = true;
            station.loadout.rounds(Ammo::Shells) = 10;
            require(station.select(Weapon::Shotgun), "Could not equip shotgun for capsule test");
            const auto &pod1 = scene.pods[1];
            CameraView podShot = Player{}.view(1.f);
            podShot.eye = {-7.4f, start.y + 1.5f, pod1.centre.z};
            podShot.forward = normalize((pod1.centre + Vec3{0, 1.65f, 0}) - podShot.eye);
            station.tick(scene, start, 1.f);
            require(station.fire(scene, podShot) && (scene.openPods & 2ull) == 0,
                    "First shotgun shot should crack capsule without breaching");
            station.tick(scene, start, 1.f);
            require(station.fire(scene, podShot) && (scene.openPods & 2ull) != 0,
                    "Second shotgun shot failed to shatter capsule and release specimen");
            // Also verify shooting a freestanding room capsule outside INTAKE (`behindWall == false`).
            for (unsigned pid = 2; pid < scene.pods.size(); ++pid) {
                const auto &rpod = scene.pods[pid];
                if (!rpod.behindWall) {
                    const Vec3 out = normalize(Vec3{rpod.forward.x, 0, rpod.forward.z});
                    CameraView roomShot = Player{}.view(1.f);
                    roomShot.eye = rpod.centre + out * 2.1f + Vec3{0, 1.6f, 0};
                    roomShot.forward = normalize((rpod.centre + Vec3{0, 1.65f, 0}) - roomShot.eye);
                    station.tick(scene, rpod.landing, 1.f);
                    require(station.fire(scene, roomShot) && !(scene.openPods & (1ull << pid)),
                            "First shot prematurely breached room capsule");
                    station.tick(scene, rpod.landing, 1.f);
                    require(station.fire(scene, roomShot) && (scene.openPods & (1ull << pid)),
                            "Second shot failed to shatter freestanding room capsule");
                    // Restore openPods == 3 before checkpoint round-trip check below
                    break;
                }
            }
        }
        const auto expectedPods = scene.openPods;
        TestSlot dir;
        Checkpoint store(dir.dir);
        Player player;
        player.arrive(start, kArrivals[0].yaw);
        require(store.save(player, station, scene), "Cannot store damaged environment");
        station = Station{};
        station.tick(scene, start, 0);
        require(!scene.brokenLights && !scene.openPods, "Damage leaked into a new game");
        require(store.load(player, station, scene) == Checkpoint::Resume::loaded && scene.openPods == expectedPods &&
                    scene.brokenLights == 1,
                "Damaged environment did not survive load");
        station.tick(scene, start, kPhysicsStep);
        const auto drops = std::span(scene.placements).subspan(scene.slots.drops, kDrops);
        require(std::ranges::any_of(drops, [](const Placement &p) {
                    return p.shown && p.frame == static_cast<unsigned>(WoundFluid::Acid);
                }),
                "Capsule spray lost its acid material after loading");
    }
    AssetCache cache;
    checkLevelViews(scene, assets, cache, seed);
    checkPursuit(scene);
    checkResume(scene, assets, seed, cache);
    if (!passed)
        throw std::runtime_error("Campaign route or portal check failed");
}

// Seconds for which a bot is away, can't shoot or stays where it is.
struct Pause {
    float away{}, reload{}, hold{};
};

// Isolate a duel inside the generated geometry; movement, weapon reports and decisions run normally.
struct DeathmatchCheck {
    static constexpr float step = 1.f / 60;

    // What is on somebody's mind, as the Rattle worker tells it.
    struct Mind {
        int target; // -1: nobody
        float memory;
        Vec3 contact, goal;
        float health, reload;
        bool covered{};
        float sheltered{}; // seconds behind the cover
        bool peeking{};
    };
    static std::vector<Mind> minds(const Station &game) {
        const auto reply = StationCheck::minds(game);
        auto from = rattle::Reader::reply(reply);
        std::vector<Mind> all(from.count(11));
        for (Mind &it : all) {
            it.target = static_cast<int>(from.below(Deathmatch::participants + 1)) - 1;
            from(it.memory, it.contact, it.goal, it.health, it.reload, it.covered);
            if (it.covered)
                from(it.sheltered, it.peeking);
        }
        from.finish();
        return all;
    }

    // Puts a bot somewhere, without anything on its mind and without the others.
    static void isolate(Station &game, Scene &scene, int bot, Vec3 feet, float yaw, Pause pause = {}) {
        for (int id = 1; id < game.match->size(); ++id) {
            const Pause it = id == bot ? pause : Pause{.away = 60};
            StationCheck::arrange(game, scene, id, feet, yaw, it.away, it.reload, it.hold);
        }
    }

    // Starts a match in the reservoir with the player in some place and no bots.
    static Deathmatch &begin(Station &game, Scene &scene, unsigned seed, Vec3 player) {
        game.startMatch(scene, levels::Reservoir, seed);
        game.tick(scene, player, 0);
        game.match->playerSpawn.reset();
        isolate(game, scene, 0, {}, 0);
        game.tick(scene, player, 0);
        return *game.match;
    }

    // The middle of a room of the arena that can't be seen from the pump hall.
    static Vec3 hiding(const Scene &scene) {
        for (int room = 0; room < std::ssize(sectors); ++room)
            if (scene.arenaRooms[room] && !adjoining(room, scene.pump.room))
                return sectors[room].centre() + Vec3{0, sectors[room].base, 0};
        throw std::runtime_error("No room of the arena is far from the pump hall");
    }

    static void infection(Scene &scene, int level, unsigned seed) {
        Station game;
        game.startMatch(scene, level, seed);
        game.match->remaining_ = 0;
        game.match->fighters_[1].deaths = 1;
        require(game.match->playerWon(), "Tie break ignored the player");
        game.match->fighters_[0].deaths = 2;
        require(!game.match->playerWon(), "Tie break ignored fewer deaths");
        game.startMatch(scene, level, seed, true);
        auto &m = *game.match;
        game.tick(scene, kArrivals[level].feet, 0);
        const auto at = *m.playerSpawn;
        m.playerSpawn.reset();
        require(m.humans() == 6, "Outbreak started too early");
        game.skip(m.incubation);
        game.tick(scene, at, .01f);
        require(m.humans() == 5 && !m.infected(0), "No carrier");
        int carrier = 1;
        while (!m.infected(carrier))
            ++carrier;
        require(scene.placements[scene.slots.infected + carrier - 1].shown &&
                    !scene.placements[scene.slots.enemies + carrier - 1].shown,
                "Carrier model did not change");
        while (game.protection > 0)
            game.tick(scene, at, .05f);
        StationCheck::harm(game, scene, 0, carrier, 1000);
        require(m.infected(0) && !m.alive(0), "Player did not switch teams");
        while (!m.playerSpawn && !m.finished())
            game.tick(scene, at, .05f);
        require(game.loadout.weapon == Weapon::Axe && !game.dead, "Infected player has wrong loadout");
        for (int i = 0; i < 100 && !m.finished(); ++i) {
            for (int id = 1; id < m.participants; ++id)
                StationCheck::harm(game, scene, id, 0, 1000);
            game.tick(scene, at, .05f);
        }
        require(m.finished() && m.humans() == 0, "Outbreak did not finish");
        clear(scene);
        std::println("Infection teams, carrier, player conversion and ending: PASS");
    }

    static void bridgeAmbush(Scene &scene, unsigned seed) {
        const auto &hall = scene.pump;
        for (bool quiet : {true, false}) {
            Station game;
            const Vec3 entry = hall.overlook - Vec3{0, 0, 3.f};
            auto &m = begin(game, scene, seed, entry);
            // A sentry watching the ramp while the player crosses behind him.
            isolate(game, scene, 4, hall.overlook + Vec3{0, 0, 1.8f}, tau / 4, {.hold = 4});
            Player player;
            player.arrive(entry, tau / 2);
            bool turned = false, shot = false;
            Vec3 ahead{0, 0, 1};
            for (int i = 0; i < 145; ++i) {
                if (player.position().z < entry.z + 1.6f)
                    player.move(scene, {.advance = 1, .walk = quiet}, step);
                const Vec3 before = ahead;
                game.tick(scene, player.position(), step);
                ahead = scene.placements[scene.slots.enemies + 3].x;
                require(dot(before, ahead) > std::cos(.067f), "Instant bot turn");
                const Vec3 toward = normalize(player.position() - m.position(4));
                const float alignment = dot(ahead, toward);
                if (alignment > -.94f && alignment < .75f && game.botReports.empty())
                    turned = true;
                if (!game.botReports.empty()) {
                    require(turned && alignment > .97f && sees(scene, m.position(4), player.position()),
                            "Shot before facing visible target");
                    shot = true;
                    break;
                }
            }
            if (quiet) {
                const Mind guard = minds(game)[4];
                require(!shot && !turned && guard.target < 0 && guard.memory <= 0 && game.fire(scene, player.view(1)),
                        "Quiet approach lost the first shot");
            } else
                require(shot && turned, "Running on the bridge did not draw aimed return fire");
        }
        // Keep the target and sight line identical and change only motion and facing.
        Station game;
        const Vec3 target = hall.overlook + Vec3{0, 0, 2}, hidden = hiding(scene);
        auto &m = begin(game, scene, seed, target);
        const auto notices = [&](float yaw, bool moving) {
            isolate(game, scene, 0, {}, 0);
            game.tick(scene, target - Vec3{moving ? .05f : 0.f, 0, 0}, step);
            isolate(game, scene, 1, hall.overlook, yaw);
            game.tick(scene, target, step);
            return minds(game)[1].target == 0;
        };
        require(!notices(.20f, false), "Stationary peripheral target acquired");
        require(notices(.20f, true), "Missed peripheral movement");
        require(!notices(-tau / 4, true), "Moving target seen behind model");
        require(notices(tau / 4, false), "Stationary target missed head-on");

        // Three bots look for somebody in ways of their own.
        const auto wait = [&](int id, float seconds) {
            for (float t = 0; t < seconds; t += step)
                game.tick(scene, hidden, step);
            return scene.placements[scene.slots.enemies + id - 1].x;
        };
        isolate(game, scene, 0, {}, 0);
        wait(1, step);
        isolate(game, scene, 1, hall.overlook, 0);
        StationCheck::hear(game, scene, 0, hall.lowerCache, 60);
        const Vec3 first = wait(1, 1.8f), second = wait(1, 1.5f);
        require(minds(game)[1].goal == hall.overlook && dot(first, second) < 0,
                "Cobalt failed to watch both channel exits");
        const Vec3 noise = hall.centre + Vec3{9, 0, 7};
        isolate(game, scene, 2, hall.centre + Vec3{4, 0, 7}, 0);
        StationCheck::hear(game, scene, 0, noise, 60);
        wait(2, .1f);
        const Vec3 flank = minds(game)[2].goal;
        wait(2, .4f);
        require(length(flank - noise) > 2.f && minds(game)[2].goal == flank, "Rust failed to pick a stable flank");
        const auto &door = doors[roomDoors[hall.room].front()];
        const Sector &next = sectors[door.a == hall.room ? door.b : door.a];
        isolate(game, scene, 3, hall.firstLanding, 0);
        while (minds(game)[3].health >= 60) // He may wear armour.
            StationCheck::harm(game, scene, 3, -1, 10);
        StationCheck::hear(game, scene, 0, next.centre() + Vec3{0, next.base, 0}, 400);
        const Vec3 look = wait(3, 1.f);
        const Vec3 approach = normalize(Vec3{door.x - m.position(3).x, 0, door.z - m.position(3).z});
        require(dot(look, approach) > .97f, "Jade failed to cover the approach");
        std::println("Bridge ambush: silent first shot, audible turn before retaliation, motion in peripheral vision "
                     "and three search styles: PASS");
    }

    static unsigned coverMask(const Station &game) {
        unsigned mask = 0;
        const auto all = minds(game);
        for (std::size_t id = 1; id < all.size(); ++id)
            mask |= unsigned{all[id].covered} << id;
        return mask;
    }

    // Whether nothing stops a shot from somebody's eyes at somebody's chest.
    static bool sees(const Scene &scene, Vec3 from, Vec3 to) {
        const Vec3 eye = from + Vec3{0, 1.5f, 0}, ray = to + Vec3{0, .94f, 0} - eye;
        return scene.castRay(eye, normalize(ray), length(ray)) >= length(ray);
    }

    static void pumpCover(Scene &scene, unsigned seed) {
        for (bool flank : {false, true}) {
            Station game;
            const Vec3 bank = scene.pump.centre;
            const Vec3 start = bank + Vec3{10.4f, 0, 5.f}, post = bank + Vec3{4.45f, 0, 6.55f};
            auto &m = begin(game, scene, seed, start);
            isolate(game, scene, 4, post, std::atan2(start.z - post.z, start.x - post.x), {.reload = 1.75f});
            Player player;
            player.arrive(start, -tau / 4);
            auto view = player.view(1);
            view.forward = normalize(post + Vec3{0, 1, 0} - view.eye);
            game.select(Weapon::Shotgun);
            require(game.fire(scene, view) && minds(game)[4].health < kMaxHealth,
                    "Opening shot missed the pump bank defender");
            bool hidden = false, peeked = false, lostPlayer = false, returnedFire = false;
            Vec3 remembered{};
            for (int i = 0; i < 190; ++i) {
                if (flank && hidden && player.position().z > start.z - 2.1f)
                    player.move(scene, {.strafe = 1, .walk = true}, step);
                game.tick(scene, player.position(), step);
                const Mind guard = minds(game)[4];
                const bool blocked = !sees(scene, player.position(), m.position(4));
                if (guard.covered && guard.sheltered > 0 && !guard.peeking) {
                    require(blocked && game.botReports.empty(), "Exposed while waiting behind cabinet");
                    if (!hidden)
                        remembered = guard.contact;
                    hidden = true;
                }
                if (guard.peeking) {
                    require(hidden && (guard.reload <= 0 || peeked), "Peeked before weapon ready");
                    peeked = true;
                    if (flank && blocked && length(player.position() - start) > 1.f) {
                        require(length(guard.contact - remembered) < .1f && guard.target < 0,
                                "Tracked silent flank through cover");
                        lostPlayer = true;
                    }
                }
                if (!game.botReports.empty()) {
                    require(peeked && !blocked, "Fired from behind cabinet");
                    returnedFire = true;
                    break;
                }
                if (flank && peeked && !guard.covered && lostPlayer)
                    break;
            }
            require(hidden && peeked && (flank ? lostPlayer : returnedFire), "Incomplete pump cabinet duel");
        }
        std::println("Pump cabinet: took cover after a hit, peeked and returned fire; silent flank concealed: PASS");
    }

    static void bridgePursuit(Scene &scene, unsigned seed) {
        const auto &hall = scene.pump;
        require(scene.foot_surface(hall.overlook) == StepSurface::Metal &&
                    scene.foot_surface(hall.lowerCache) == StepSurface::Water &&
                    scene.foot_surface(hall.firstLanding) == StepSurface::Concrete,
                "Reservoir surface mismatch");
        const auto link = roomDoors[hall.room].front();
        const auto &door = doors[link];
        const Vec3 at{door.x, floorY + 1, door.z}, normal = door.alongX ? Vec3{0, 0, 1} : Vec3{1, 0, 0};
        Station acoustics;
        const float muffled = acoustics.soundTransmission(scene, at - normal, at + normal);
        acoustics.lift[link] = doorTravel;
        require(acoustics.soundTransmission(scene, at - normal, at + normal) > 2 * muffled && muffled > 0,
                "Door acoustics");
        for (bool run : {false, true}) {
            Station game;
            begin(game, scene, seed, hall.overlook);
            isolate(game, scene, 4, hall.overlook + Vec3{0, 0, -.8f}, 0);
            Player player;
            player.arrive(hall.overlook, 0);
            require(game.fire(scene, player.view(1)) && minds(game)[4].memory > 0, "Shot did not reach observer");
            const Vec3 heardShot = minds(game)[4].contact;
            const Vec3 landing{hall.overlook.x, floorY - 1.2f, hall.overlook.z - 1.6f};
            // Identical landing below the opaque deck. Only the second player runs through the water.
            player.arrive(landing, tau / 2);
            for (int i = 0; i < 78; ++i) {
                if (run && i < 52)
                    player.move(scene, {0, 1}, step);
                game.tick(scene, player.position(), step);
            }
            const Mind observer = minds(game)[4];
            require(observer.target < 0, "Observer saw through the bridge");
            if (run)
                require(observer.contact.y < floorY && length(observer.goal - observer.contact) < .2f &&
                            length(observer.contact - heardShot) > 2.f,
                        "Bot ignored the new splash");
            else {
                require(length(observer.goal - heardShot) < .2f && length(observer.contact - heardShot) < .2f,
                        "Silent player tracked through cover");
                const Vec3 hidden = hiding(scene);
                for (int i = 0; i < 260; ++i)
                    game.tick(scene, hidden, step);
                require(minds(game)[4].memory <= 0, "Hidden contact never expired");
            }
        }
        std::println(
            "Bridge pursuit: silent landing retained shot position; splashing redirected search below deck: PASS");
    }
};

void checkDeathmatch(const std::filesystem::path &assets, unsigned seed, int level) {
    generateCampaign(seed, Difficulty::Normal);
    Scene scene = buildBase(assets, {}, level, true, {level});
    DeathmatchCheck::infection(scene, level, seed);
    Station small;
    small.startMatch(scene, level, seed, false, {1, 2, 0});
    require(small.match->size() == 3 && small.match->remaining() == 60, "Custom match settings ignored");
    if (level == levels::Reservoir) {
        DeathmatchCheck::bridgeAmbush(scene, seed);
        DeathmatchCheck::bridgePursuit(scene, seed);
        DeathmatchCheck::pumpCover(scene, seed);
    }
    Station game;
    Player player;
    game.startMatch(scene, level, seed);
    auto &match = *game.match;
    game.tick(scene, kArrivals[level].feet, 0);
    // A weapon that no bot has taken at once.
    std::size_t item = 0;
    while (pickups[item].item < Item::SuperShotgun || pickups[item].item > Item::Thunderbolt ||
           !scene.placements[scene.slots.items + item].shown)
        require(++item < pickups.size(), "Missing arena weapon");
    const auto weapon = 1 + (std::ranges::find(weaponItems, pickups[item].item) - weaponItems.begin());
    if (level == levels::Reservoir) {
        const auto &hall = scene.pump;
        require(hall.room >= 0 && scene.arenaRooms.count() == 8 && scene.arenaRooms[hall.room],
                "Bad reservoir circuit");
        require(
            std::ranges::any_of(
                pickups, [&](const Pickup &p) { return p.item == Item::RocketLauncher && p.at == hall.lowerCache; }),
            "Missing lower rocket launcher");
        for (const Vec3 landing : {hall.firstLanding, hall.secondLanding}) {
            Player walker;
            walker.arrive(landing, landing.z > hall.centre.z ? 0.f : tau / 2);
            for (int i = 0; i < 110; ++i)
                walker.move(scene, {0, 1}, kPhysicsStep);
            require(std::abs(walker.position().y - hall.overlook.y) < .06f, "Unreachable reservoir bridge");
            require(!route(scene, landing, hall.overlook, .32f).empty(), "Bots cannot reach bridge");
        }
        Player swimmer;
        swimmer.arrive(hall.centre + Vec3{-10, 0, 0}, tau / 4);
        bool crossedWater = false;
        for (int i = 0; i < 750 && swimmer.position().x < hall.centre.x + 9.5f; ++i) {
            swimmer.move(scene, {0, 1}, kPhysicsStep);
            crossedWater |= swimmer.wading();
        }
        require(crossedWater && swimmer.position().x > hall.centre.x + 9.f, "Underpass is obstructed");
        std::println("Both bridge approaches and flooded underpass: PASS");
    }
    require(match.playerSpawn.has_value(), "No deathmatch spawn");
    player.arrive(*match.playerSpawn, 0);
    match.playerSpawn.reset();
    require(game.lockedDoors().none() && !game.portalReady(), "Campaign objectives on arena");
    TestSlot slot;
    Checkpoint checkpoint(slot.dir);
    require(!checkpoint.save(player, game, scene) && !std::filesystem::exists(slot.dir / "base.sav"),
            "Arena overwrote campaign");
    const auto itemSlot = scene.slots.items + static_cast<unsigned>(item);
    require(!game.loadout.owned[weapon], "Arena weapon already owned at spawn");
    player.arrive(pickups[item].at, 0);
    game.tick(scene, player.position(), .01f);
    require(game.loadout.owned[weapon] && !scene.placements[itemSlot].shown, "Arena pickup failed");
    bool refilled = false, respawned = false;
    int botFrags = 0, playerRespawns = 0;
    std::vector<Vec3> way;
    std::vector<int> traffic(sectors.size());
    std::vector<float> gaps;
    std::array<Vec3, Deathmatch::participants> lastBot{};
    std::array<int, Deathmatch::participants> still{};
    std::mt19937 tour(seed);
    float travelled = 0, gap = 0, dry = 0, live = 0;
    int seenSteps = 0, blockedSamples = 0, samples = 0, shots = 0, arms = 0, ammo = 0;
    unsigned previousCover = 0;
    int coverDashes = 0;
    int rethink = 0;
    std::vector<double> times;
    for (int tick = 0; tick < 12001 && !match.finished(); ++tick) {
        if (tick == 39) {
            StationCheck::harm(game, scene, 1, 0, 1000);
            require(match.frags(0) == 1 && !match.alive(1), "Player frag failed");
            StationCheck::harm(game, scene, 0, 2, 1000);
            require(game.dead && match.frags(2) >= 1, "Bot frag failed");
        }
        const auto start = std::chrono::steady_clock::now();
        game.tick(scene, player.position(), .05f);
        times.push_back(millisecondsSince(start));
        if (match.playerSpawn) {
            player.arrive(*match.playerSpawn, 0);
            match.playerSpawn.reset();
            require(!game.dead && game.loadout.health == kMaxHealth && sectorAt(player.position()) >= 0 &&
                        sectors[sectorAt(player.position())].level == level,
                    "Bad player respawn");
            ++playerRespawns;
            respawned = true;
        }
        if (tick > 110 && !game.dead) {
            const Vec3 from = player.position();
            auto view = player.view(1);
            Vec3 target{};
            float nearest = 32.f;
            for (int id = 1; id < Deathmatch::participants; ++id) {
                if (!match.alive(id))
                    continue;
                const Vec3 direction = match.position(id) + Vec3{0, 1, 0} - view.eye;
                const float range = length(direction);
                if (range < nearest && scene.castRay(view.eye, normalize(direction), range) >= range) {
                    nearest = range;
                    target = normalize(direction);
                }
            }
            live += .05f;
            if (nearest < 32.f) {
                if (gap > 0)
                    gaps.push_back(gap);
                gap = 0;
                ++seenSteps;
                view.forward = target;
                view.right = normalize(cross(target, {0, 1, 0}));
                shots += game.fire(scene, view);
                if (std::ranges::none_of(guns, [&](const Gun &gun) {
                        return gun.perShot && game.loadout.ready(static_cast<Weapon>(&gun - guns.data()));
                    }))
                    dry += .05f;
            } else
                gap += .05f;
            if (way.empty() || --rethink <= 0) {
                way.clear();
                rethink = 140;
                std::vector<Vec3> goals;
                for (std::size_t n = 0; n < pickups.size(); ++n)
                    if (sectors[pickupRooms[n]].level == level && scene.placements[scene.slots.items + n].shown &&
                        length(pickups[n].at - from) > 2)
                        goals.push_back(pickups[n].at);
                std::shuffle(goals.begin(), goals.end(), tour);
                // Approach one of several local supply points, then continue on foot.
                goals.resize(std::min(goals.size(), std::size_t{8}));
                std::ranges::sort(goals, {}, [&](Vec3 p) { return length(p - from); });
                for (auto dest : goals) {
                    way = route(scene, from, dest, .34f);
                    if (!way.empty())
                        break;
                }
            }
            while (!way.empty() && std::hypot(way.front().x - from.x, way.front().z - from.z) < .43f)
                way.erase(way.begin());
            if (!way.empty()) {
                auto delta = way.front() - from;
                delta.y = 0;
                delta = normalize(delta);
                const auto facing = player.view(1);
                const auto forward = normalize(Vec3{facing.forward.x, 0, facing.forward.z});
                player.move(scene, {.strafe = dot(delta, facing.right), .advance = dot(delta, forward)}, .05f);
                travelled += length(player.position() - from);
            }
            for (auto take : game.taken) {
                arms += take == Take::Weapon;
                ammo += take == Take::Ammo;
            }
        } else {
            way.clear();
            if (gap > 0)
                gaps.push_back(gap);
            gap = 0;
        }
        const unsigned inCover = DeathmatchCheck::coverMask(game);
        coverDashes += std::popcount(inCover & ~previousCover);
        previousCover = inCover;
        if (tick % 20 == 0) {
            for (int id = 1; id < Deathmatch::participants; ++id) {
                if (!match.alive(id)) {
                    still[id] = 0;
                    continue;
                }
                auto at = match.position(id);
                ++traffic[sectorAt(at)];
                ++samples;
                still[id] = length(at - lastBot[id]) < .4f ? still[id] + 1 : 0;
                if (still[id] >= 4)
                    ++blockedSamples;
                lastBot[id] = at;
            }
        }
        if (tick > 400 && scene.placements[itemSlot].shown)
            refilled = true;
        const auto &body = scene.placements[scene.slots.corpses + Deathmatch::bodiesPerFighter];
        if (tick == 43)
            require(body.shown && body.frame > 0, "Missing fall animation");
        if (tick == 110)
            require(match.alive(1) && body.shown && body.frame == Deathmatch::deathClip.count * kSubFrames - 1,
                    "Body must remain after its owner respawns");
        if (tick == 150)
            require(body.shown && body.frame >= Deathmatch::deathClip.count * kSubFrames, "Missing body decay");
        if (tick == 175)
            require(!body.shown, "Expired body still shown");
        game.botReports.clear();
        game.combat = {};
        game.taken.clear();
    }
    require(travelled > 10 && shots > 0 && live > 0 && samples > 0, "Arena traversal did not exercise combat");
    gaps.push_back(gap);
    std::ranges::sort(gaps);
    std::println(
        "Tour: {:.0f} m, visibility {:.0f}%, empty interval p90 {:.1f} s / max {:.1f} s, busiest room {:.0f}% of bot "
        "time, stationary 4s+ {:.1f}%, {} cover dashes, {} shots, {} weapon / {} ammo pickups, melee only in sight {:.1f} s",
        travelled, 5.f * seenSteps / live, gaps[(gaps.size() - 1) * 9 / 10], gaps.back(),
        100.f * std::ranges::max(traffic) / samples, 100.f * blockedSamples / samples, coverDashes, shots, arms, ammo, dry);
    for (int id = 1; id < Deathmatch::participants; ++id)
        botFrags += match.frags(id);
    require(match.finished() && respawned && refilled && botFrags > playerRespawns + 1 && !game.complete &&
                match.results().size() == Deathmatch::participants + 2,
            "Incomplete arena match");
    std::println("Deathmatch level {}, seed {}: 600 seconds in {} ticks of {}; pickup refill, respawns, {} bot frags, "
                 "final standings: PASS",
                 level + 1, seed, times.size(), summary(times), botFrags);
}
