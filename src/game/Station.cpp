#include "game/Station.h"

#include "game/Player.h"
#include "levels/Objectives.h"
#include "world/Scene.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <utility>

namespace {
constexpr float kMessageLife = 3.5f;                                // seconds
constexpr float kGunRight = .37f, kGunLift = .04f, kGunAhead = .2f; // metres from the eye to the origin of the weapon
constexpr float kGunYaw = .21f, kGunPitch = .07f;                   // radians it is turned to the right and upwards
constexpr Vec3 kExhaust{7, 3, .8f};

// The numbers of `message` and `take` in session.rs, and of arms.rs.
enum class Message : unsigned {
    None,
    Briefing,
    Rounds,
    Weapon,
    Health,
    Armour,
    Ward,
    Key,
    Backpack,
    Breach,
    StartPour,
    Guards,
    FindKey,
    Locked,
    Spoil,
    Turned,
    Fell,
    Fragged,
    Surge,
    PowerFailure,
    Supplies
};
static_assert(int(Take::Health) == 0 && int(Take::Armour) == 1 && int(Take::Ammo) == 2 && int(Take::Weapon) == 3 &&
              int(Take::Key) == 4 && int(Take::Ward) == 5 && int(Take::Count) == 6);
// MISSILES, PACKS and EXHIBITS in session.rs, MOST_SHOTS in enemies.rs, and `exhibit` in hazards.rs.
static_assert(kRockets == 6 && kPacks == 12 && Scene::exhibitCount == 16 && kBolts == 8);
static_assert(int(Exhibit::Shop) == 0 && int(Exhibit::Generator) == 1 && int(Exhibit::Container) == 2 &&
              int(Exhibit::Ring) == 3 && int(Exhibit::Column) == 4 && int(Exhibit::Spark) == 5 &&
              int(Exhibit::Debris) == 6 && int(Exhibit::Count) == 7);
static_assert([] {
    constexpr std::array ammo{0, 0, 0, 1, 1, 2, 2, 3}, rounds{0, 1, 2, 1, 2, 1, 1, 1};
    constexpr std::array reload{.48f, .7f, .9f, .1f, .1f, .6f, .85f, .1f};
    constexpr std::array damage{16.f, 28.f, 30.f, 9.f, 18.f, 100.f, 110.f, 30.f};
    for (std::size_t i = 0; i < guns.size(); ++i)
        if (int(guns[i].ammo) != ammo[i] || guns[i].perShot != rounds[i] || guns[i].reload != reload[i] ||
            guns[i].damage != damage[i])
            return false;
    constexpr std::array box{20, 50, 5, 24}, most{100, 200, 50, 120};
    for (std::size_t i = 0; i < supplies.size(); ++i)
        if (supplies[i].box != box[i] || supplies[i].most != most[i])
            return false;
    return kMaxHealth == 100 && kArmourSuit == 100;
}());

Placement readPlacement(rattle::Reader &from) {
    Placement placement;
    from(placement.shown, placement.frame);
    placement.room = static_cast<int>(from.below(sectors.size() + 1)) - 1;
    from(placement.origin, placement.x, placement.y, placement.z);
    return placement;
}
} // namespace

// The numbers of `effect` in session.rs. `at`, `way` and `value` mean something else for each kind.
struct Station::Sight {
    enum class Kind {
        Blood,
        Sparks,
        Splinters,
        Smoke,
        Ricochet,
        Tracer,
        Arc,
        Burst,
        Shell,
        Crack,
        Breach,
        Flash,
        Scorch,
        Glow,
        Count
    };
    Kind kind;
    Vec3 at, way;
    float value;
};

DoorSet Station::openDoors() const {
    DoorSet mask;
    for (std::size_t i = 0; i < lift.size(); ++i)
        mask.set(i, lift[i] > 0);
    return mask;
}

DoorSet Station::lockedDoors() const {
    DoorSet mask;
    if (match) return mask;
    for (std::size_t level = 0; level < objectives.size(); ++level)
        if (!((loadout.keys >> level) & 1u))
            mask.set(objectives[level].lock);
    return mask;
}

// ---- Messages to the worker ----

rattle::Writer Station::about(Scene &scene, Event event) {
    const bool fresh = !game_ || std::exchange(renewed_, false);
    if (!game_)
        game_ = std::make_unique<rattle::Ticket>(rattle::Ticket::next());
    rattle::Writer to(rattle::Request::Play);
    to(game_->id(), scene.twin->id(), fresh, std::exchange(scene.game, game_->id()) != game_->id());
    status(to);
    // Where the player looks only counts in a match.
    const Vec3 ahead = match ? scene.placements[scene.slots.body].x : Vec3{};
    to(difficulty, std::atan2(ahead.z, ahead.x), event == Event::Tick ? std::exchange(skipped_, 0.f) : 0.f, event);
    return to;
}

unsigned Station::consult(Scene &scene, const rattle::Writer &request, Player *player, float dt) {
    const bool over = complete || dead, left = complete;
    const auto reply = rattle::exchange(request.bytes);
    auto from = rattle::Reader::reply(reply);
    const auto answer = from.word();
    status(from);
    readTally(from);
    readFate(from, over);
    if (complete && !left)
        message = std::format("ENEMIES {} OF {}    TIME {}:{:02}", tally_.fallen, tally_.all,
                              static_cast<int>(elapsed) / 60, static_cast<int>(elapsed) % 60);
    if (from.flag())
        run.read(from);
    const auto sights = readSights(from);
    readScene(from, scene);
    if (from.flag())
        player->follow(from, dt);
    if (from.flag())
        match.value().read(from);
    from.finish();
    for (const Sight &sight : sights)
        present(scene, sight);
    return answer;
}

void Station::readTally(rattle::Reader &from) {
    from(tally_.all, tally_.fallen, tally_.standing, tally_.guards, tally_.fallenAnywhere, portalReady_);
    boss_.reset();
    bossHealth_ = 0;
    if (from.flag()) {
        boss_ = from.below(spawns.size());
        from(bossHealth_);
    }
}

// What has happened to the player. The last message fades unless the game was already over.
void Station::readFate(rattle::Reader &from, bool over) {
    const float damage = from.real();
    combat.damage += damage;
    score.wounds += damage;
    if (from.flag())
        combat.damageFrom = from.vector();
    combat.scalded |= from.flag();
    combat.struck |= from.flag();
    combat.felled |= from.flag();
    recoil += from.real();
    kills += from.word();
    score.items += from.word();
    if (const auto door = from.below(doorCount + 1))
        refused = static_cast<int>(door) - 1;
    if (const auto text = from.word(), detail = from.word(); text)
        announce(text, detail);
    else if (messageLife_ <= 0 && !over)
        message.clear();
    // Another weapon is raised into the picture.
    if (from.flag())
        equip_ = 1;
    if (const auto stowed = from.below(guns.size() + 1))
        previousWeapon_ = static_cast<Weapon>(stowed - 1);
    if (from.flag()) {
        match.value().playerSpawn = feet_;
        sinceShot_ = 10;
        recoil = 0;
    }
    for (auto left = from.count(); left > 0; --left)
        from(taken.emplace_back());
}

std::vector<Station::Sight> Station::readSights(rattle::Reader &from) {
    for (auto left = from.count(5); left > 0; --left) {
        auto &heard = combat.heard.emplace_back();
        from(heard.noise, heard.at, heard.voice);
    }
    for (auto left = from.count(4); left > 0; --left) {
        auto &step = combat.steps.emplace_back();
        from(step.at, step.heavy);
    }
    for (auto left = from.count(4); left > 0; --left) {
        auto &[weapon, at] = botReports.emplace_back();
        from(weapon, at);
    }
    for (auto left = from.count(4); left > 0; --left) {
        auto &[surface, at] = botSteps.emplace_back();
        from(surface, at);
    }
    std::vector<Sight> sights(from.count(8));
    for (auto &[kind, at, way, value] : sights)
        from(kind, at, way, value);
    return sights;
}

// Where everything is now that has moved.
void Station::readScene(rattle::Reader &from, Scene &scene) {
    if (scene.brokenLights != brokenLights_ || scene.openPods != openPods_) {
        scene.brokenLights = brokenLights_;
        scene.openPods = openPods_;
        ++scene.revision;
    }
    scene.setPour(pourProgress);
    scene.setPumpDepth(from.real());
    for (auto left = from.count(2); left > 0; --left) {
        const auto door = from.below(doorCount);
        lift[door] = from.real();
        scene.raiseDoor(door, lift[door]);
    }
    if (from.count(2) != scene.lifts.size())
        throw std::runtime_error("Lifts of another level from the Rattle worker");
    for (auto &platform : scene.lifts) {
        const float up = from.real();
        scene.moveLift(platform, up, from.real());
    }
    for (auto left = from.count(7); left > 0; --left) {
        Box &box = scene.collision.at(scene.firstMovingBox + from.below(spawns.size()));
        from(box.lo, box.hi);
    }
    // The groups of session.rs. The exhibits of a challenge come last.
    const auto &slots = scene.slots;
    const std::array<unsigned, 8> groups{slots.enemies, slots.infected, slots.corpses, slots.items,
                                         slots.packs,   slots.props,    slots.rockets, slots.bolts};
    for (auto left = from.count(17); left > 0; --left) {
        const auto group = from.below(groups.size() + 1);
        if (group == groups.size()) {
            const auto exhibit = from.below(scene.exhibits.size());
            scene.exhibits[exhibit] = readPlacement(from);
            ++scene.revision;
            continue;
        }
        const unsigned slot = groups[group] + from.below(scene.placements.size());
        const Placement placement = readPlacement(from);
        if (slot >= scene.placements.size())
            throw std::runtime_error("Number out of range in a reply from the Rattle worker");
        scene.place(slot, placement);
    }
}

void Station::tick(Scene &scene, Vec3 feet, float dt) { tick(scene, feet, dt, nullptr, {}); }

void Station::tick(Scene &scene, Player &player, const Movement &input, float dt) {
    tick(scene, player.position(), dt, &player, input);
}

void Station::tick(Scene &scene, Vec3 feet, float dt, Player *player, const Movement &input) {
    if (scene.freezeFx)
        return;
    const Vec3 walked = placed_ && dt > 0 ? (feet - feet_) * (1 / dt) : Vec3{};
    speed_ = std::hypot(walked.x, walked.z);
    visited.set(sectorAt(feet));
    sinceShot_ += dt;
    updateRig(scene, feet, walked, dt);
    glows_.clear();
    // Ripples and footprints hold still after the mission, but whatever flies about when the player falls comes down.
    const bool live = !complete && (!dead || match), falls = dead && !match;
    auto request = about(scene, Event::Tick);
    request(dt, feet, player != nullptr);
    if (player) {
        player->fields(request);
        input.fields(request);
    }
    consult(scene, request, player, dt);
    if (live)
        scene.rippleClock = std::fmod(scene.rippleClock + dt, 7200.f);
    if (live || falls)
        effects_.tick(scene, dt);
    if (live)
        effects_.track(scene, feet, walked, dt);
    light(scene, feet, dt);
}

void Station::show(Scene &scene) { consult(scene, about(scene, Event::Show)); }

void Station::startRun(Scene &scene, const Trial &chosen, Modifier modifier, unsigned wave) {
    run = Challenge(chosen);
    auto request = about(scene, Event::Begin);
    request(chosen.type, chosen.seed, chosen.stage, modifier, wave - 1, kArrivals[chosen.stage].feet);
    consult(scene, request);
}

Station::Used Station::use(Scene &scene, Vec3 feet) {
    auto request = about(scene, Event::Use);
    request(feet);
    return static_cast<Used>(consult(scene, request));
}

bool Station::choose(Scene &scene, int index, Vec3 feet) {
    auto request = about(scene, Event::Choose);
    request(index, feet);
    return consult(scene, request) != 0;
}

void Station::renew() {
    Station next;
    next.game_ = std::move(game_);
    next.renewed_ = true;
    next.run = std::move(run);
    next.loadout = loadout;
    next.loadout.keys = 0;
    next.protection = protection;
    *this = std::move(next);
}

void Station::startMatch(Scene &scene, int level, unsigned seed, bool infection, ArenaRules rules) {
    match.emplace(infection);
    auto request = about(scene, Event::Start);
    request(level, seed, infection, std::clamp(rules.minutes, 1, 30) - 1,
            std::clamp(rules.bots, 1, Deathmatch::botCount) - 1, std::clamp(rules.skill, 0, 2), kArrivals[level].feet);
    consult(scene, request);
}

bool Station::fire(Scene &scene, const CameraView &view) {
    const Gun &gun = gunOf(loadout.weapon);
    if (complete || dead || sinceShot_ < gun.reload * run.reload || !loadout.ready(loadout.weapon))
        return false;
    auto request = about(scene, Event::Fire);
    request(view.eye, view.forward, view.right, view.up);
    if (!consult(scene, request))
        return false;
    sinceShot_ = 0;
    ++shots_;
    ++score.shots;
    recoil += gun.kick;
    kickBack_ = std::min(.085f, kickBack_ + .018f + gun.kick * .85f);
    return true;
}

// ---- What the player is told and shown ----

void Station::notify(std::string_view text) {
    message = text;
    messageLife_ = kMessageLife;
}

void Station::announce(unsigned text, unsigned detail) {
    const auto name = [](unsigned fighter) { return Deathmatch::names.at(fighter); };
    switch (static_cast<Message>(text)) {
    case Message::Briefing:
        message = kArrivals.at(detail).notice;
        break;
    case Message::Rounds:
        message = supplies.at(detail).name;
        break;
    case Message::Weapon:
        message = std::format("{} - KEY {}", guns.at(detail).name, detail + 1);
        break;
    case Message::Health:
        message = "HEALTH";
        break;
    case Message::Armour:
        message = "ARMOUR";
        break;
    case Message::Ward:
        message = "INVULNERABILITY - 30 SECONDS";
        break;
    case Message::Key:
        message = kKeyFound;
        break;
    case Message::Backpack:
        message = "BACKPACK";
        break;
    case Message::Breach:
        message = "CONTAINMENT BREACH";
        break;
    case Message::StartPour:
        message = "START THE POUR AT THE AMBER CONTROL";
        break;
    case Message::Guards:
        message = "PORTAL SEALED - DEFEAT THE GUARDS";
        break;
    case Message::FindKey:
        message = "PORTAL SEALED - FIND THE KEY";
        break;
    case Message::Locked:
        message = kKeyMissing.at(detail);
        break;
    case Message::Spoil: {
        const auto item = static_cast<Item>(detail);
        const auto weapon = std::ranges::find(weaponItems, item);
        message = weapon != weaponItems.end() ? guns[1 + (weapon - weaponItems.begin())].name
                  : item == Item::Armour      ? "ARMOUR"
                  : item == Item::Health      ? "HEALTH"
                                              : "AMMO";
        break;
    }
    case Message::Turned:
        message = std::format("{} TURNED - SURVIVE", name(detail));
        break;
    case Message::Fell:
        message = std::format("{} FELL", name(detail));
        break;
    case Message::Fragged:
        message = std::format("{} FRAGGED {}", name(detail / 8), name(detail % 8));
        break;
    case Message::Surge:
        message = "SURGE - ARMOURED PACK";
        break;
    case Message::PowerFailure:
        message = "POWER FAILURE";
        break;
    case Message::Supplies:
        message = "SUPPLY DROP";
        break;
    default:
        throw std::runtime_error("Unknown message from the Rattle worker");
    }
}

void Station::flash(Vec3 at, Vec3 rgb, float span) { flashes_[flashHead_++ % flashes_.size()] = {at, rgb, span, span}; }

void Station::present(Scene &scene, const Sight &sight) {
    const auto &[kind, at, way, value] = sight;
    const auto count = static_cast<unsigned>(value);
    switch (kind) {
    case Sight::Kind::Blood:
        return effects_.bleed(at, way, value > 0 ? WoundFluid::Acid : WoundFluid::Blood);
    case Sight::Kind::Sparks:
        return effects_.sparks(at, way, count);
    case Sight::Kind::Splinters:
        return effects_.splinter(at, way, count);
    case Sight::Kind::Smoke:
        return effects_.smoke(at, value);
    case Sight::Kind::Ricochet:
        return effects_.ricochet(at, way);
    case Sight::Kind::Tracer:
        return effects_.tracer(at, way);
    case Sight::Kind::Arc:
        beamFrom_ = at;
        beamEnd_ = way;
        return;
    case Sight::Kind::Burst:
        return effects_.burst(at, value);
    case Sight::Kind::Shell:
        return effects_.eject(at, way);
    case Sight::Kind::Crack:
        return effects_.crackCapsule(scene, at, way, value > 0);
    case Sight::Kind::Breach:
        return effects_.breachCapsule(scene, at, way, value > 0);
    case Sight::Kind::Flash:
        return flash(at, way, value);
    case Sight::Kind::Scorch: {
        Placement mark{.shown = true, .room = sectorAt(at)};
        mark.aim(at, way);
        mark.y = mark.y * value;
        mark.z = mark.z * value;
        return scene.place(scene.slots.marks + scene.decal_slot(scene.slots.marks, kMarks, marks_, at), mark);
    }
    case Sight::Kind::Glow:
        glows_.emplace_back(at, way);
        return;
    case Sight::Kind::Count:
        return;
    }
}

void Station::light(Scene &scene, Vec3 feet, float dt) {
    // ---- The arc of the thunderbolt lasts as long as its last discharge ----
    const bool arcing = loadout.weapon == Weapon::Thunderbolt && sinceShot_ < .13f && !complete && !dead;
    Placement arc{.shown = arcing};
    if (arcing) {
        arc.aim(beamFrom_, beamEnd_ - beamFrom_);
        arc.x = arc.x * length(beamEnd_ - beamFrom_);
        // It writhes: the cross-section changes from tick to tick.
        const float wobble = 1 + .8f * std::sin(elapsed * 97);
        arc.y = arc.y * wobble;
        arc.z = arc.z * (2 - wobble);
    }
    scene.place(scene.slots.beam, arc);

    // ---- Lights of the fight: flashes fade, rockets, bosses and enemy fire glow ----
    scene.flashes.clear();
    for (Flash &flash : flashes_) {
        if (flash.life <= 0)
            continue;
        const Vec3 rgb = flash.rgb * (flash.life / flash.span);
        flash.life -= dt;
        scene.flashes.push_back({{flash.at.x, flash.at.y, flash.at.z, .12f}, {rgb.x, rgb.y, rgb.z, 0}, {}});
    }
    const auto glow = [&](const gpu::Lamp &lamp) {
        if (scene.flashes.size() < gpu::kFlashes)
            scene.flashes.push_back(lamp);
    };
    for (const Placement &rocket : std::span(scene.placements).subspan(scene.slots.rockets, kRockets))
        if (rocket.shown && rocket.frame == 0)
            glow({{rocket.origin.x, rocket.origin.y, rocket.origin.z, .1f},
                  {kExhaust.x, kExhaust.y, kExhaust.z, 0},
                  {}});
    if (boss_ && bossHealth_ > 0) {
        const Vec3 at = scene.placements[scene.slots.enemies + *boss_].origin;
        glow({{at.x, at.y + 1.3f, at.z, .35f},
              bossHealth_ > .5f ? gpu::vec4{2, 4, 9, 0} : gpu::vec4{18, .4f, .1f, 0},
              {.y = 1}});
    }
    for (const Placement &bolt : std::span(scene.placements).subspan(scene.slots.bolts, kBolts))
        if (bolt.shown)
            glow({{bolt.origin.x, bolt.origin.y, bolt.origin.z, .1f}, {5, 1.5f, .3f, 0}, {}});
    scene.machineTime = elapsed;
    const int room = sectorAt(feet);
    for (const auto &rotor : scene.rotors)
        if (rotor.room == room) {
            const Vec3 at = rotor.lamp(rotor.pose(elapsed));
            glow({{at.x, at.y, at.z, .19f}, {12, 3.8f, .8f, 0}, {.y = 1}});
        }
    for (const auto &[at, rgb] : glows_)
        glow({{at.x, at.y, at.z, .13f}, {rgb.x, rgb.y, rgb.z, 0}, {}});
}

float Station::soundTransmission(const Scene &scene, Vec3 source, Vec3 listener) const {
    const int from = sectorAt(source), to = sectorAt(listener);
    if (sectors[from].level != sectors[to].level)
        return 0.f;
    if (from == to) {
        const Vec3 delta = source - listener;
        const float distance = length(delta);
        return distance < .1f || scene.castRay(listener, normalize(delta), distance) >= distance - .15f ? 1.f : .62f;
    }
    float best = 0.f;
    const auto through = [&](std::size_t i) { return .24f + .66f * std::clamp(lift[i] / doorHeight, 0.f, 1.f); };
    for (auto i : roomDoors[from]) {
        const auto &door = doors[i];
        const int next = door.a == from ? door.b : door.a;
        if (next == to)
            best = std::max(best, through(i));
        else if (neighbours[next][to]) {
            for (auto j : roomDoors[next])
                if (doors[j].a == to || doors[j].b == to)
                    best = std::max(best, .55f * through(i) * through(j));
        }
    }
    return best;
}

static bool facesControl(const Scene &scene, const CameraView &view, int room, Vec3 point) {
    if (room < 0 || sectorAt(view.eye) != room)
        return false;
    const Vec3 delta = point - view.eye;
    const float range = length(delta);
    return range < 2.7f && dot(normalize(delta), view.forward) > .76f &&
           scene.castRay(view.eye, normalize(delta), range) >= range - .65f;
}

bool Station::atPump(const Scene &scene, const CameraView &view) const {
    return !match && !dead && !complete && facesControl(scene, view, scene.pump.room, scene.pump.control);
}

bool Station::atPourControl(const Scene &scene, const CameraView &view) const {
    return !match && !dead && !complete && facesControl(scene, view, scene.casting.room, scene.casting.control);
}

bool Station::startPour(const Scene &scene, const CameraView &view) {
    if (pourProgress > 0 || !atPourControl(scene, view))
        return false;
    pourProgress = .001f;
    notify("METAL POUR - RETURN BY UPPER GALLERY");
    return true;
}

bool Station::usePump(const Scene &scene, const CameraView &view) {
    if (pumpSeconds > 0 || !atPump(scene, view))
        return false;
    pumpSeconds = pumpCycle;
    notify("PUMP RUNNING - CHANNEL DRAINING");
    return true;
}

void Station::advance() {
    complete = false;
    fade = 0;
    placed_ = false;
    const Arrival &next = kArrivals[static_cast<std::size_t>(level() + 1)];
    feet_ = next.feet;
    notify(next.notice);
}

// ---- The weapon in the player's hands ----

bool Station::select(Weapon weapon) {
    if (complete || dead || weapon >= Weapon::Count || weapon == loadout.weapon || !loadout.ready(weapon))
        return false;
    previousWeapon_ = loadout.weapon;
    loadout.weapon = weapon;
    equip_ = 1.f;
    return true;
}

bool Station::cycleWeapon(int steps) {
    if (complete || dead || steps == 0)
        return false;
    constexpr int count = static_cast<int>(Weapon::Count);
    int current = static_cast<int>(loadout.weapon);
    const int dir = steps > 0 ? 1 : -1;
    for (int n = std::abs(steps); n > 0; --n) {
        for (int probe = 1; probe < count; ++probe) {
            const int candidate = (current + dir * probe + count * 4) % count;
            if (loadout.ready(static_cast<Weapon>(candidate))) {
                current = candidate;
                break;
            }
        }
    }
    return select(static_cast<Weapon>(current));
}

bool Station::quickSwitch() {
    if (complete || dead)
        return false;
    if (previousWeapon_ != loadout.weapon && loadout.ready(previousWeapon_))
        return select(previousWeapon_);
    for (int i = static_cast<int>(Weapon::Count) - 1; i >= 0; --i) {
        const auto candidate = static_cast<Weapon>(i);
        if (candidate != loadout.weapon && loadout.ready(candidate))
            return select(candidate);
    }
    return false;
}

void Station::sway(float dx, float dy, float dt, bool grounded, float verticalSpeed) {
    if (dt <= 0 || complete || dead)
        return;
    const auto snap = [](float v) { return std::abs(v) < 1e-4f ? 0.f : v; };
    swayX_ = snap(std::clamp(swayX_ - dx * .00028f, -.042f, .042f) * std::exp(-14.f * dt));
    swayY_ = snap(std::clamp(swayY_ + dy * .00022f, -.032f, .032f) * std::exp(-14.f * dt));

    const float targetBob = grounded && speed_ > .15f ? std::clamp(speed_ / 7.3f, 0.f, 1.f) : 0.f;
    bobWeight_ = snap(bobWeight_ + (targetBob - bobWeight_) * (1.f - std::exp(-10.f * dt)));
    if (grounded && speed_ > .15f)
        bobPhase_ = std::fmod(bobPhase_ + (3.2f + speed_ * .95f) * dt, 628.3185f);

    if (grounded && !wasGrounded_ && lastVertical_ < -1.f)
        landDip_ = std::clamp(landDip_ + std::min(.055f, -lastVertical_ * .0065f), -.04f, .065f);
    wasGrounded_ = grounded;
    lastVertical_ = verticalSpeed;
    landDip_ = snap(landDip_ * std::exp(-11.f * dt));

    const float targetAir = grounded ? 0.f : std::clamp(-verticalSpeed * .0035f, -.024f, .028f);
    airLift_ = snap(airLift_ + (targetAir - airLift_) * (1.f - std::exp(-12.f * dt)));
    kickBack_ = snap(kickBack_ * std::exp(-15.f * dt));
    equip_ = std::max(0.f, equip_ - dt * 5.2f);
}

bool Station::viewmodelMoving() const {
    return swayX_ != 0 || swayY_ != 0 || bobWeight_ != 0 || kickBack_ != 0 || landDip_ != 0 || airLift_ != 0 ||
           equip_ > 0;
}

void Station::hold(Scene &scene, const CameraView &view, bool showWeapon) {
    // The player's body stands under the eye and turns with it. The eye does not see it; mirrors do.
    {
        const std::size_t clip = speed_ > 1 ? 1 : 0;
        const unsigned count = kBodyClips[clip].count * kSubFrames;
        const auto step = static_cast<unsigned>(elapsed * (clip ? 1.4f : .6f) * kFramesPerSecond * kSubFrames);
        Placement body{.shown = !dead,
                       .frame = (clip ? kBodyClips[0].count * kSubFrames : 0) + step % count,
                       .room = sectorAt(feet_)};
        body.stand(feet_, std::atan2(view.forward.z, view.forward.x));
        scene.place(scene.slots.body, body);
    }
    const Gun &gun = gunOf(loadout.weapon);
    // Picture 0 is the weapon at rest. A shot plays the clip from its second key frame once; an automatic
    // weapon moves on by one key frame with every round.
    unsigned picture = 0;
    if (gun.automatic) {
        if (sinceShot_ < gun.reload * 1.5f) {
            const unsigned key = 1 + (shots_ + gun.frames - 2) % (gun.frames - 1);
            const auto sub = std::min(kSubFrames - 1, static_cast<unsigned>(sinceShot_ / gun.reload * kSubFrames));
            picture = key * kSubFrames + (key + 1 < gun.frames ? sub : 0);
        }
    } else if (const auto at = kSubFrames + static_cast<unsigned>(sinceShot_ * kFramesPerSecond * kSubFrames);
               at < gun.frames * kSubFrames)
        picture = at;
    // The weapon is carried to the right of the status bar. Moving it sideways alone hardly shifts its far
    // end on the screen, so it is also turned about the eye: to the right, and a little upwards.
    const float bobX = std::sin(bobPhase_) * .014f * bobWeight_;
    const float bobY = -std::abs(std::cos(bobPhase_)) * .013f * bobWeight_;
    const float dropY = -.15f * equip_ * equip_ - landDip_ + airLift_;
    const float yaw = kGunYaw - swayX_ * .85f;
    const float pitch = kGunPitch + swayY_ * .85f + kickBack_ * .9f - equip_ * .28f;
    const Vec3 ahead = normalize(view.forward), above = normalize(view.up), side = normalize(view.right);
    const Vec3 turned = ahead * std::cos(yaw) + side * std::sin(yaw);
    const Vec3 right = side * std::cos(yaw) - ahead * std::sin(yaw);
    const Vec3 forward = turned * std::cos(pitch) + above * std::sin(pitch);
    const Vec3 up = above * std::cos(pitch) - turned * std::sin(pitch);
    const Vec3 offset = side * (kGunRight + swayX_ + bobX) + above * (kGunLift + swayY_ + bobY + dropY) +
                        ahead * (kGunAhead - kickBack_);
    scene.place(scene.slots.weapon, {.shown = showWeapon && !complete && !dead,
                                     .frame = static_cast<unsigned>(loadout.weapon) * kGunPictures + picture,
                                     .origin = view.eye + offset,
                                     .x = forward,
                                     .y = up,
                                     .z = right});
}
