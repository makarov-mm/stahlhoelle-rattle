#include "levels/Objectives.h"
#include "game/Station.h"

#include "world/Scene.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <utility>

namespace {

constexpr float kOpenWithin = 3.4f, kStayOpenWithin = 4.6f;         // metres; the gap between them prevents chatter
constexpr float kOpenRate = 1.36f, kCloseRate = 1.04f;              // of the full travel per second
constexpr float kStorey = 3.f;                                      // a door ignores somebody on a deck above it
constexpr float kGrab = .9f;                                        // metres at which an item is picked up
constexpr float kReach = 120.f;                                     // of a shot, metres
constexpr float kMessageLife = 3.5f, kFlashLife = .07f;             // seconds
constexpr float kGunRight = .37f, kGunLift = .04f, kGunAhead = .2f; // metres from the eye to the origin of the weapon
constexpr float kGunYaw = .21f, kGunPitch = .07f;                   // radians it is turned to the right and upwards
constexpr float kSpread = .035f;                                    // between the barrels of the super shotgun, radians
constexpr float kRocketLife = 6, kBlastLife = .45f;                 // seconds
constexpr float kOwnShare = .5f;                                    // of his own rocket that the player suffers
constexpr float kFadeTime = 1.8f;                                   // seconds for the picture to go dark in the portal
constexpr float kPlayerRadius = .42f, kPlayerHeight = 1.7f;         // of the body that pushes props aside
constexpr float kGrenadeBounce = .45f, kGravity = 9.8f;
constexpr Vec3 kMuzzleFlash{22, 13, 5}, kImpactFlash{6, 4, 1.5f}, kBlastFlash{110, 52, 14}, kExhaust{7, 3, .8f},
    kArcFlash{6, 12, 26}, kWoundFlash{16, 2.2f, 1.4f}, kAcidFlash{4.f, 16.f, .65f};
constexpr Vec3 kChest{0, .9f, 0};

// The rounds in the backpack of each kind of enemy, by Ammo; a dog carries nothing.
constexpr std::array<std::array<int, static_cast<std::size_t>(Ammo::Count)>, breeds.size()> kPackRounds{{
    {4, 0, 0, 6},    // Enforcer
    {},              // Dog
    {6, 0, 0, 0},    // Grunt
    {4, 10, 0, 0},   // Knight
    {4, 0, 2, 0},    // Ogre
    {6, 15, 0, 0},   // Fiend
    {6, 15, 0, 0},   // HellKnight
    {8, 15, 2, 8},   // Shambler
    {10, 25, 3, 12}, // Shambler
}};

} // namespace

DoorSet Station::openDoors() const {
    DoorSet mask;
    for (std::size_t i = 0; i < phase_.size(); ++i)
        mask.set(i, phase_[i] > 0);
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

void Station::drop(std::vector<Combat::Fall> &falls) {
    kills += static_cast<unsigned>(falls.size());
    for (const Combat::Fall &fall : falls) {
        if (fall.kind == Kind::Tarspawn)
            detonations_.push_back(fall.at + Vec3{0, .45f, 0});
        const auto &rounds = kPackRounds[static_cast<std::size_t>(fall.kind)];
        for (std::size_t kind = 0; kind < rounds.size(); ++kind) {
            if (rounds[kind] <= 0)
                continue;
            if (!loadout.usesAmmo(kind) || loadout.ammo[kind] * 3 >= supplies[kind].most * 2)
                continue;
            packs_[packHead_++ % packs_.size()] = {fall.at, fall.kind, true};
            break;
        }
    }
    falls.clear();
}

void Station::notify(std::string_view text) {
    message = text;
    messageLife_ = kMessageLife;
}

void Station::flash(Vec3 at, Vec3 rgb, float span) { flashes_[flashHead_++ % flashes_.size()] = {at, rgb, span, span}; }

void Station::hurt(float damage, std::optional<Vec3> from) {
    if (dead || protection > 0 || damage <= 0)
        return;
    // Armour takes its share of every wound for as long as it lasts.
    damage *= std::array{.6f, 1.f, 1.35f, 1.8f}[static_cast<unsigned>(difficulty)];
    const float absorbed = std::min(loadout.armour, damage * kArmourShare);
    effects_.bleed(feet_ + kChest, {0, .6f, 0});
    loadout.armour -= absorbed;
    loadout.health -= damage - absorbed;
    combat.damage += damage;
    if (from)
        combat.damageFrom = *from;
    score.wounds += damage;
    dead = dead || loadout.health <= 0;
}

void Station::collect(Scene &scene, Vec3 feet) {
    const int stage = level();
    const auto stock = [&](Ammo kind, int *remainder = nullptr) {
        const Supply &supply = supplies[static_cast<std::size_t>(kind)];
        int &rounds = loadout.rounds(kind);
        if (rounds >= supply.most)
            return false;
        const int full = kind == Ammo::Shells ? shellBox[stage] : supply.box;
        const int available = remainder && *remainder > 0 ? *remainder : full;
        const int amount = std::min(supply.most - rounds, available);
        rounds += amount;
        if (remainder)
            *remainder = available - amount;
        notify(supply.name);
        return true;
    };
    const auto arm = [&](Weapon weapon, int boxes = 1) {
        if (loadout.owned[static_cast<std::size_t>(weapon)])
            return false;
        for (int b = 0; b < boxes; ++b)
            stock(gunOf(weapon).ammo);
        loadout.owned[static_cast<std::size_t>(weapon)] = true;
        if (loadout.weapon != weapon) {
            previousWeapon_ = loadout.weapon;
            equip_ = 1.f;
        }
        loadout.weapon = weapon;
        notify(std::format("{} - KEY {}", gunOf(weapon).name, static_cast<int>(weapon) + 1));
        return true;
    };
    for (std::size_t i = 0; i < pickups.size(); ++i) {
        const Pickup &pickup = pickups[i];
        if (sectors[pickupRooms[i]].level != stage)
            continue;
        if (pickupRooms[i] == scene.pump.room && pickup.at.y < sectors[scene.pump.room].base - 1.f &&
            scene.pump.depth < .8f) {
            scene.place(scene.slots.items + static_cast<unsigned>(i), {});
            continue;
        }
        const auto weaponItem = std::ranges::find(weaponItems, pickup.item);
        if (weaponItem != weaponItems.end() && loadout.owned[1 + (weaponItem - weaponItems.begin())]) {
            scene.place(scene.slots.items + static_cast<unsigned>(i), {});
            continue;
        }
        const Vec3 d = feet - pickup.at;
        bool take = !taken_[i] && std::hypot(d.x, d.z) < kGrab && std::abs(d.y) < 1.2f;
        if (take)
            switch (pickup.item) {
            case Item::Health:
                if ((take = !noMedkits && loadout.health < kMaxHealth)) {
                    loadout.health = std::min(float(kMaxHealth), loadout.health + kHealthKit);
                    notify("HEALTH");
                }
                break;
            case Item::Shells:
                take = stock(Ammo::Shells, &remaining_[i]) && remaining_[i] == 0;
                break;
            case Item::Nails:
                take = stock(Ammo::Nails, &remaining_[i]) && remaining_[i] == 0;
                break;
            case Item::Rockets:
                take = stock(Ammo::Rockets, &remaining_[i]) && remaining_[i] == 0;
                break;
            case Item::Cells:
                take = stock(Ammo::Cells, &remaining_[i]) && remaining_[i] == 0;
                break;
            case Item::Ward:
                protection = 30.f;
                notify("INVULNERABILITY - 30 SECONDS");
                break;
            case Item::Armour:
                if ((take = loadout.armour < kArmourSuit)) {
                    loadout.armour = kArmourSuit;
                    notify("ARMOUR");
                }
                break;
            case Item::Shotgun:
                take = arm(Weapon::Shotgun, pickupRooms[i] == sector::intake ? 2 : 1);
                break;
            case Item::SuperShotgun:
                take = arm(Weapon::SuperShotgun);
                break;
            case Item::Nailgun:
                take = arm(Weapon::Nailgun);
                break;
            case Item::SuperNailgun:
                take = arm(Weapon::SuperNailgun);
                break;
            case Item::GrenadeLauncher:
                take = arm(Weapon::GrenadeLauncher);
                break;
            case Item::RocketLauncher:
                take = arm(Weapon::RocketLauncher);
                break;
            case Item::Thunderbolt:
                take = arm(Weapon::Thunderbolt);
                break;
            case Item::Keycard:
                loadout.keys |= 1u << level();
                notify(kKeyFound);
                break;
            case Item::Count:
                break;
            }
        if (take) {
            taken_[i] = true;
            ++score.items;
            taken.push_back(pickup.item == Item::Shotgun                                  ? Take::Weapon
                            : pickup.item == Item::Ward                                   ? Take::Ward
                            : pickup.item == Item::Health                                 ? Take::Health
                            : pickup.item == Item::Armour                                 ? Take::Armour
                            : pickup.item == Item::Keycard                                ? Take::Key
                            : (pickup.item >= Item::Shells && pickup.item <= Item::Cells) ? Take::Ammo
                                                                                          : Take::Weapon);
        }
        // What is left turns slowly and bobs above the floor.
        Placement placement{.shown = !taken_[i], .room = pickupRooms[i]};
        if (placement.shown) {
            const bool key = pickup.item == Item::Keycard;
            const float bob =
                key ? .23f + .13f * std::sin(spin_ * 3.f) : .12f + .06f * std::sin(spin_ * 1.7f + float(i));
            placement.stand(pickup.at + Vec3{0, bob, 0}, spin_ + float(i));
        }
        scene.place(scene.slots.items + static_cast<unsigned>(i), placement);
    }
    // A backpack is taken if any of its rounds can still be carried.
    for (std::size_t i = 0; i < packs_.size(); ++i) {
        Pack &pack = packs_[i];
        if (const Vec3 d = feet - pack.at; pack.lies && std::hypot(d.x, d.z) < kGrab && std::abs(d.y) < 1.2f) {
            const auto &rounds = kPackRounds[static_cast<std::size_t>(pack.kind)];
            for (std::size_t kind = 0; kind < rounds.size(); ++kind)
                if (int &carried = loadout.ammo[kind]; rounds[kind] > 0 && carried < supplies[kind].most &&
                                                       loadout.usesAmmo(kind)) {
                    carried = std::min(supplies[kind].most, carried + rounds[kind]);
                    pack.lies = false;
                }
            if (!pack.lies) {
                notify("BACKPACK");
                taken.push_back(Take::Ammo);
            }
        }
        Placement placement{.shown = pack.lies, .room = sectorAt(pack.at)};
        if (placement.shown)
            placement.stand(pack.at + Vec3{0, .1f, 0}, spin_ + float(i));
        scene.place(scene.slots.packs + static_cast<unsigned>(i), placement);
    }
}

void Station::explode(Scene &scene, Vec3 centre, float radius, float damage, float share, int owner) {
    combat.heard.push_back({Noise::Blast, centre});
    if (match) {
        for (int id = 0; id < match->size(); ++id) {
            const float part = 1 - length(match->position(id) + kChest - centre) / radius;
            if (part > 0)
                match->damage(*this, scene, id, owner, damage * part * (owner == id ? share : 1.f), centre);
        }
    } else
        garrison_.blast(scene, centre, radius, damage, combat);
    for (const auto &[at, fluid] : combat.blastWounds)
        effects_.bleed(at, normalize(at - centre), fluid);
    combat.blastWounds.clear();
    drop(combat.falls);
    props_.blast(centre, radius, damage);
    if (!match) {
        constexpr float kPodBreakDamage = 32.f;
        for (unsigned id = 0; id < scene.pods.size(); ++id) {
            if (openPods_ & (1ull << id))
                continue;
            const Vec3 body = scene.pods[id].centre + Vec3{0, 1.85f, 0};
            const float dist = length(body - centre);
            if (dist < radius + .85f) {
                podDamage_[id] += damage * std::max(.25f, 1.f - dist / (radius + .85f));
                if (podDamage_[id] >= kPodBreakDamage)
                    breachPod(scene, id, true);
            }
        }
    }
    if (const float part = 1 - length(feet_ + kChest - centre) / radius; part > 0 && !match) {
        hurt(damage * share * part, centre);
        recoil += .05f * part; // the blast jolts the view
    }
    effects_.burst(centre, radius);
    flash(centre + Vec3{0, .3f, 0}, kBlastFlash, kBlastLife);
    // The deck below is left scorched.
    if (const Scene::Hit floor = scene.strike(centre, {0, -1, 0}, radius * .6f); floor.distance < radius * .6f) {
        Placement mark{.shown = true};
        mark.room = sectorAt(centre);
        mark.aim(centre + Vec3{0, .012f - floor.distance, 0}, floor.normal);
        mark.y = mark.y * (radius * 5);
        mark.z = mark.z * (radius * 5);
        scene.place(scene.slots.marks + scene.decal_slot(scene.slots.marks, kMarks, marks_, mark.origin), mark);
    }
}

void Station::fly(Scene &scene, float dt) {
    for (std::size_t i = 0; i < missiles_.size(); ++i) {
        Missile &missile = missiles_[i];
        if (missile.life > 0) {
            if (missile.grenade)
                missile.velocity.y -= kGravity * dt;
            const Vec3 direction = normalize(missile.velocity);
            const float reach = length(missile.velocity) * dt;
            const Scene::Hit wall = scene.strike(missile.position, direction, reach);
            const float prop = props_.nearest(missile.position, direction, wall.distance);
            const float enemy = nearestFighter(scene, missile.position, direction, prop, missile.owner);
            missile.life -= dt;
            // A rocket bursts on whatever it meets, a grenade on an enemy or a prop, or when its time is up.
            const bool burst =
                missile.life <= 0 || enemy < prop || prop < wall.distance || (!missile.grenade && enemy < reach);
            if (missile.grenade && !burst && wall.distance < reach) {
                // A grenade bounces off the level and loses speed.
                missile.position = missile.position + direction * std::max(0.f, wall.distance - .02f);
                missile.velocity =
                    (missile.velocity - wall.normal * (2 * dot(missile.velocity, wall.normal))) * kGrenadeBounce;
                combat.heard.push_back({Noise::Bounce, missile.position});
                if (length(missile.velocity) < .6f)
                    missile.velocity = {};
            } else
                missile.position = missile.position + direction * std::min(enemy, reach);
            if ((missile.trail -= dt) <= 0) {
                effects_.smoke(missile.position - direction * .3f, missile.grenade ? .16f : .28f);
                missile.trail = .035f;
            }
            if (burst) {
                missile.life = 0;
                const Gun &gun = gunOf(missile.grenade ? Weapon::GrenadeLauncher : Weapon::RocketLauncher);
                explode(scene, missile.position - direction * .1f, missile.grenade ? kGrenadeRadius : kRocketRadius,
                        gun.damage, kOwnShare, missile.owner);
            }
        }
        Placement placement{.shown = missile.life > 0, .frame = missile.grenade ? 1u : 0u};
        if (placement.shown)
            placement.aim(missile.position, length(missile.velocity) > .1f ? missile.velocity : Vec3{1, 0, 0});
        scene.place(scene.slots.rockets + static_cast<unsigned>(i), placement);
    }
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

float Station::pumpDepth() const {
    return std::clamp(std::min((pumpCycle - pumpSeconds) / 2.f, pumpSeconds / 3.5f), 0.f, 1.f);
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

void Station::tick(Scene &scene, Vec3 feet, float dt) {
    if (scene.freezeFx)
        return;
    if (pourProgress > 0 && pourProgress < 1) {
        pourProgress = std::min(1.f, pourProgress + dt * .65f);
        scene.setPour(pourProgress);
    }
    if (!match && pumpSeconds > 0) {
        const auto &gate = scene.pump.closed;
        const bool inGate = feet.x >= gate.lo.x - .45f && feet.x <= gate.hi.x + .45f && feet.z >= gate.lo.z - .45f &&
                            feet.z <= gate.hi.z + .45f && feet.y < gate.hi.y && feet.y + 1.8f > gate.lo.y;
        if (!(inGate && pumpSeconds <= 3.5f))
            pumpSeconds = std::max(inGate && pumpSeconds > 3.5f ? 3.5f : 0.f, pumpSeconds - dt);
        scene.setPumpDepth(pumpDepth());
    }
    const Vec3 walked = placed_ && dt > 0 ? (feet - feet_) * (1 / dt) : Vec3{};
    speed_ = std::hypot(walked.x, walked.z);
    placed_ = true;
    feet_ = feet;
    updateRig(scene, feet, walked, dt);
    visited.set(sectorAt(feet));
    if (!match && !waves && !fieldMission && !std::exchange(briefed_, true))
        notify(kArrivals[static_cast<std::size_t>(level())].notice);
    messageLife_ = std::max(0.f, messageLife_ - dt);
    if (messageLife_ <= 0 && !complete && !dead)
        message.clear();
    sinceShot_ += dt;
    if (dead && !match)
        effects_.tick(scene, dt);
    if (complete || dead)
        fade = std::min(1.f, fade + dt / kFadeTime);
    // An empty weapon is put away for the strongest of the weaker ones that has rounds, or failing that
    // for the weakest of the stronger ones.
    if (!loadout.ready(loadout.weapon)) {
        constexpr int count = static_cast<int>(Weapon::Count);
        const int held = static_cast<int>(loadout.weapon);
        loadout.weapon = Weapon::Axe;
        for (int step = 1; step < count; ++step) {
            const int next = step < held ? held - step : step + 1;
            if (next >= count)
                break;
            if (loadout.ready(static_cast<Weapon>(next))) {
                loadout.weapon = static_cast<Weapon>(next);
                break;
            }
        }
        equip_ = 1.f;
    }

    // Ripples, enemies and items hold still after the mission.
    if (!complete && (!dead || match)) {
        elapsed += dt;
        for (auto &platform : scene.lifts) {
            const float cycle = std::fmod(elapsed, 12.f);
            const float phase = std::clamp(cycle < 6.f ? cycle / 3.f : (9.f - cycle) / 3.f, 0.f, 1.f);
            const float position = phase * phase * (3.f - 2.f * phase);
            const float height = platform.slide != 0.f ? 0.f : 2.95f * position;
            platform.stepX = platform.slide * position - platform.shift;
            platform.shift = platform.slide * position;
            platform.delta = height - platform.offset;
            platform.offset = height;
            auto &box = scene.collision[platform.collider];
            box.lo.x = platform.startX + platform.shift - 1.4f;
            box.hi.x = platform.startX + platform.shift + 1.4f;
            box.lo.y = platform.base + height;
            box.hi.y = box.lo.y + .2f;
        }
        protection = std::max(0.f, protection - dt);
        // Nobody is left without a single round: shells turn up one by one.
        spare_ =
            std::ranges::any_of(guns,
                                [&](const Gun &gun) {
                                    return gun.perShot > 0 && loadout.ready(static_cast<Weapon>(&gun - guns.data()));
                                })
                ? 0
                : spare_ + dt;
        if (spare_ >= kSpareShell) {
            if (loadout.owned[static_cast<std::size_t>(Weapon::Shotgun)])
                ++loadout.rounds(Ammo::Shells);
            spare_ = 0;
        }
        spin_ = std::fmod(spin_ + dt, 2000.f);
        scene.rippleClock = std::fmod(scene.rippleClock + dt, 7200.f);
        Combat round;
        if (match)
            match->tick(*this, scene, feet, dt);
        else
            garrison_.tick(scene, feet, dt, round);
        drop(round.falls);
        combat.heard.append_range(round.heard);
        if (round.damage > 0)
            hurt(round.damage, round.damageFrom);
        for (const auto &[at, damage] : round.grenades)
            explode(scene, at, kGrenadeRadius, damage);
        fly(scene, dt);
        while (!detonations_.empty()) {
            const Vec3 at = detonations_.back();
            detonations_.pop_back();
            explode(scene, at, kGrenadeRadius, 45);
        }

        // ---- Whoever is on foot pushes the loose props aside ----
        auto &walkers = walkers_;
        auto &enemies = standing_;
        walkers.clear();
        enemies.clear();
        walkers.push_back({feet, walked, kPlayerRadius, kPlayerHeight});
        if (match) {
            for (int id = 1; id < match->size(); ++id)
                if (match->alive(id)) enemies.push_back({match->position(id), .32f, 1.72f});
        } else
            garrison_.appendStanding(level(), enemies);
        for (std::size_t i = 0; i < enemies.size(); ++i) {
            const Vec3 was = i < trodden_.size() ? trodden_[i] : enemies[i].feet;
            Vec3 speed = dt > 0 ? (enemies[i].feet - was) * (1 / dt) : Vec3{};
            if (length(speed) > 9) // the list has shifted because somebody fell
                speed = {};
            walkers.push_back({enemies[i].feet, speed, enemies[i].radius + .08f, enemies[i].height});
        }
        trodden_.resize(enemies.size());
        std::ranges::transform(enemies, trodden_.begin(), &Garrison::Body::feet);
        for (const Vec3 at : props_.tick(scene, walkers, dt))
            explode(scene, at, kBarrelRadius, kBarrelDamage);
        for (const auto &[point, ice] : props_.shards)
            effects_.shatter(point, ice);
        props_.shards.clear();
        effects_.tick(scene, dt);
        effects_.track(scene, feet, walked, dt);
        if (!match) collect(scene, feet);
        // The molten metal burns whoever stands in it.
        scald_ = std::max(0.f, scald_ - dt);
        const Box &bed = scene.casting.channel;
        if (scald_ <= 0 && scene.casting.depth > .38f && feet.x > bed.lo.x && feet.x < bed.hi.x && feet.z > bed.lo.z &&
            feet.z < bed.hi.z && feet.y < bed.hi.y) {
            hurt(kLavaBurn);
            combat.scalded = true;
            scald_ = kLavaEvery;
        }
        if (scald_ <= 0) {
            const int room = sectorAt(feet);
            for (const auto &rotor : scene.rotors)
                if (rotor.room == room && rotor.touches(feet, elapsed)) {
                    hurt(12.f, rotor.pose(elapsed).origin);
                    scald_ = .60f;
                    break;
                }
        }
        if (const Vec3 d = feet - objectives[static_cast<std::size_t>(level())].portal;
            !match && !waves && !fieldMission && std::hypot(d.x, d.z) < kPortalRadius && std::abs(d.y) < 1.5f) {
            if (portalReady() && !dead) {
                complete = true;
                const Garrison::Tally tally = garrison_.tally(level());
                message = std::format("ENEMIES {} OF {}    TIME {}:{:02}", tally.fallen, tally.all,
                                      static_cast<int>(elapsed) / 60, static_cast<int>(elapsed) % 60);
            } else if (!dead && messageLife_ <= 0) {
                notify(level()==1 && scene.casting.room>=0 && pourProgress == 0.f && portalOpen(level(),loadout.keys,garrison_)
                           ? "START THE POUR AT THE AMBER CONTROL" :
                       (loadout.keys & (1u << level())) ? "PORTAL SEALED - DEFEAT THE GUARDS"
                                                        : "PORTAL SEALED - FIND THE KEY");
            }
        }
    }

    // ---- The arc of the thunderbolt lasts as long as its last discharge ----
    {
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
    }

    // ---- Lights of the fight: flashes fade, rockets and enemy fire glow ----
    scene.flashes.clear();
    for (Flash &flash : flashes_) {
        if (flash.life <= 0)
            continue;
        const Vec3 rgb = flash.rgb * (flash.life / flash.span);
        flash.life -= dt;
        scene.flashes.push_back({{flash.at.x, flash.at.y, flash.at.z, .12f}, {rgb.x, rgb.y, rgb.z, 0}, {}});
    }
    for (const Missile &missile : missiles_)
        if (missile.life > 0 && !missile.grenade && scene.flashes.size() < gpu::kFlashes)
            scene.flashes.push_back({{missile.position.x, missile.position.y, missile.position.z, .1f},
                                     {kExhaust.x, kExhaust.y, kExhaust.z, 0}, {}});
    garrison_.glow(scene.flashes);
    scene.machineTime = elapsed;
    const int room = sectorAt(feet);
    for (const auto &rotor : scene.rotors) {
        if (scene.flashes.size() >= gpu::kFlashes)
            break;
        if (rotor.room == room) {
            const Vec3 at = rotor.lamp(rotor.pose(elapsed));
            scene.flashes.push_back({{at.x, at.y, at.z, .19f}, {12, 3.8f, .8f, 0}, {}});
        }
    }

    // ---- Doors: open for the player and for an enemy on the hunt, unless locked ----
    const DoorSet locks = lockedDoors();
    const int doorLevel = level();
    for (std::size_t i = 0; i < doors.size(); ++i) {
        if (sectors[doors[i].a].level != doorLevel && !opening_[i] && phase_[i] == 0)
            continue;
        const float within = opening_[i] ? kStayOpenWithin : kOpenWithin;
        const bool player = std::abs(feet.y - doors[i].base) < kStorey && doors[i].distance(feet) < within;
        const bool locked = locks.test(i);
        if (player && locked && !opening_[i] && messageLife_ <= 0) {
            notify(kKeyMissing[static_cast<std::size_t>(level())]);
            refused = static_cast<int>(i);
        }
        opening_[i] = waves   ? false
                      : match ? scene.arenaRooms[doors[i].a] && scene.arenaRooms[doors[i].b]
                              : (!locked && (player || garrison_.hunting(doors[i], within)));
        const float t = phase_[i] = std::clamp(phase_[i] + (opening_[i] ? kOpenRate : -kCloseRate) * dt, 0.f, 1.f);
        lift[i] = doorTravel * t * t * (3.f - 2.f * t);
        Box &panel = scene.collision[scene.doorColliders[i]];
        panel.lo.y = doors[i].base + lift[i];
        panel.hi.y = panel.lo.y + doorHeight;
    }
}

unsigned Station::startWave(Scene &scene, Vec3 player, int stage, unsigned number, bool rush) {
    waves = true;
    missiles_ = {};
    protection = 2.f;
    message.clear();
    return garrison_.wave(scene, player, stage, number, rush);
}

bool portalOpen(int stage, unsigned keys, const Garrison &garrison) {
    return (keys & (1u << stage)) && !garrison.guardsLeft(stage);
}

bool Station::portalReady() const {
    return !waves && !fieldMission && !match &&
           (level() != levels::Foundry || pourProgress >= 1.f) &&
           portalOpen(level(), loadout.keys, garrison_);
}

void Station::advance() {
    complete = false;
    fade = 0;
    placed_ = false;
    const Arrival &next = kArrivals[static_cast<std::size_t>(level() + 1)];
    feet_ = next.feet;
    notify(next.notice);
}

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

float Station::nearestFighter(const Scene &scene, Vec3 eye, Vec3 direction, float reach, int shooter) const {
    int victim;
    return match ? match->trace(eye, direction, reach, shooter, victim) : garrison_.nearest(scene, eye, direction, reach);
}

float Station::shot(Scene &scene, Vec3 eye, Vec3 direction, float damage, float reach, int shooter, bool canBounce) {
    // Follow the apparent sight line through the air/water boundary, just as the camera ray does.
    if (direction.y < -.01f) {
        const auto crosses = [&](const PoolSurface &water) {
            const float distance = (water.center.y - eye.y) / direction.y;
            const Vec3 point = eye + direction * distance;
            if (distance < .02f || distance >= reach || std::abs(point.x - water.center.x) >= water.w ||
                std::abs(point.z - water.center.z) >= water.d)
                return 0.f;
            return distance;
        };
        float entry = crosses({sector::intake, {0, gpu::kWaterY, 0}, gpu::kPoolHalfX, gpu::kPoolHalfZ});
        for (auto &water : scene.pools)
            if (float t = crosses(water); t > 0 && (entry == 0.f || t < entry))
                entry = t;
        if (entry > 0 && scene.castRay(eye, direction, entry) >= entry &&
            props_.nearest(eye, direction, entry) >= entry &&
            nearestFighter(scene, eye, direction, entry, shooter) >= entry) {
            const Vec3 tangent{direction.x / 1.333f, 0, direction.z / 1.333f};
            const Vec3 submerged = tangent + Vec3{0, -std::sqrt(std::max(0.f, 1.f - dot(tangent, tangent))), 0};
            return entry + shot(scene, eye + direction * entry + submerged * .012f, submerged, damage, reach - entry, shooter);
        }
    }
    const Scene::Hit wall = scene.strike(eye, direction, reach);
    std::size_t prop = Props::kNone;
    Vec3 normal = wall.normal;
    const float limit = props_.nearest(eye, direction, wall.distance, &prop, &normal);
    int victim = -1;
    const float enemy = match ? match->trace(eye, direction, limit, shooter, victim) : garrison_.nearest(scene, eye, direction, limit);
    const auto &rig = scene.rigs[level()];
    const unsigned bit = 1u << level();
    if (rig.room == sectorAt(eye) && !(brokenLights_ & bit)) {
        const Vec3 delta = rig.lamp - eye;
        const float t = dot(direction, delta);
        const Vec3 miss = delta - direction * t;
        if (t > 0 && t < enemy && std::abs(miss.x) < .8f && std::abs(miss.y) < .2f && std::abs(miss.z) < .31f) {
            brokenLights_ |= bit;
            scene.brokenLights = brokenLights_;
            ++scene.revision;
            effects_.sparks(rig.lamp, {0, -1, 0}, 14);
            flash(rig.lamp, kImpactFlash, .12f);
            combat.heard.push_back({Noise::Ricochet, rig.lamp});
            return t;
        }
    }
    if (!match) {
        constexpr float kPodHitRadius = .86f, kPodBreakDamage = 32.f;
        const float dirXZ2 = direction.x * direction.x + direction.z * direction.z;
        if (dirXZ2 > 1.e-5f) {
            unsigned bestPod = Scene::kMaxPods;
            float bestT = reach;
            Vec3 bestHit{}, bestNormal{};
            const Vec3 wallPt = eye + direction * wall.distance;
            for (unsigned id = 0; id < scene.pods.size(); ++id) {
                if (openPods_ & (1ull << id))
                    continue;
                const auto &pod = scene.pods[id];
                const float ox = eye.x - pod.centre.x, oz = eye.z - pod.centre.z;
                const float b = ox * direction.x + oz * direction.z;
                const float c = ox * ox + oz * oz - kPodHitRadius * kPodHitRadius;
                const float disc = b * b - dirXZ2 * c;
                if (disc < 0.f)
                    continue;
                const float root = std::sqrt(disc);
                float t = (-b - root) / dirXZ2;
                if (t < .05f)
                    t = (-b + root) / dirXZ2;
                if (t < .05f || t >= bestT)
                    continue;
                const Vec3 hit = eye + direction * t;
                if (hit.y < pod.centre.y + .45f || hit.y > pod.centre.y + 3.45f)
                    continue;
                if (pod.behindWall) {
                    if (limit < wall.distance - .02f || enemy < limit)
                        continue;
                    if (std::abs(wallPt.x - (-10.825f)) > .18f || std::abs(wallPt.z - pod.centre.z) > 2.4f ||
                        wallPt.y < pod.centre.y + .26f || wallPt.y > pod.centre.y + 3.88f)
                        continue;
                } else if (t >= limit || t >= enemy) {
                    continue;
                }
                bestPod = id;
                bestT = t;
                bestHit = pod.behindWall ? (eye + direction * std::max(.05f, wall.distance - .06f)) : hit;
                const Vec3 radial{hit.x - pod.centre.x, 0.f, hit.z - pod.centre.z};
                bestNormal = length(radial) > 1.e-4f ? normalize(radial) : -direction;
            }
            if (bestPod < scene.pods.size()) {
                const auto &pod = scene.pods[bestPod];
                podDamage_[bestPod] += damage;
                if (podDamage_[bestPod] >= kPodBreakDamage) {
                    breachPod(scene, bestPod, true);
                } else {
                    effects_.crackCapsule(scene, bestHit, bestNormal, pod.mature);
                    flash(bestHit + bestNormal * .12f,
                          pod.mature ? Vec3{.7f, 6.5f, 5.4f} : Vec3{5.2f, 1.6f, 7.6f}, .22f);
                    combat.heard.push_back({Noise::Ricochet, bestHit});
                }
                return pod.behindWall ? std::min(bestT, wall.distance) : bestT;
            }
        }
    }
    if (!match && reach > 2.f)
        garrison_.reactToShot(scene, eye, direction, enemy, combat);
    if (enemy < limit) {
        WoundFluid fluid = WoundFluid::Blood;
        if (match)
            match->damage(*this, scene, victim, shooter, damage);
        else if (const auto hit = garrison_.shoot(scene, eye, direction, limit, damage, combat))
            fluid = *hit;
        else
            return limit;
        effects_.bleed(eye + direction * enemy, direction, fluid);
        drop(combat.falls);
        const Vec3 tint = fluid == WoundFluid::Acid ? kAcidFlash : kWoundFlash;
        flash(eye + direction * (enemy - .2f), tint, kFlashLife * 2);
        return enemy;
    }
    if (limit >= reach)
        return reach;
    const Vec3 at = eye + direction * limit + normal * .012f;
    flash(at + normal * .1f, kImpactFlash, kFlashLife);
    effects_.sparks(at, normal, 3);
    if (prop != Props::kNone) {
        props_.hit(prop, eye + direction * limit, direction, damage);
        return limit;
    }
    // A miss leaves a scorch mark on whatever stopped it.
    Placement mark{.shown = true};
    mark.room = sectorAt(at);
    mark.aim(at, wall.normal);
    scene.place(scene.slots.marks + scene.decal_slot(scene.slots.marks, kMarks, marks_, mark.origin), mark);
    const float incidence = -dot(direction, normal);
    const float remaining = reach - limit;
    if (canBounce && normal.y == 0 && incidence > 0 && incidence < .5f && limit > .02f && remaining > .05f &&
        std::ranges::binary_search(scene.walls, wall.box)) {
        const Vec3 reflected = direction + normal * (2 * incidence);
        effects_.ricochet(at, reflected);
        combat.heard.push_back({Noise::Ricochet, at});
        // Only one rebound. Reuse normal hit handling and keep the original shooter and range budget.
        shot(scene, at, reflected, damage * .5f, remaining, shooter);
    }
    effects_.smoke(at + normal * .08f, .18f);
    return limit;
}

bool Station::fire(Scene &scene, const CameraView &view) {
    const Gun &gun = gunOf(loadout.weapon);
    int &rounds = loadout.rounds(gun.ammo);
    if (complete || dead || sinceShot_ < gun.reload * reloadFactor || rounds < gun.perShot)
        return false;
    rounds -= gun.perShot;
    sinceShot_ = 0;
    ++shots_;
    ++score.shots;
    if (blackout && loadout.weapon != Weapon::Axe)
        garrison_.noiseTime = .45f;
    recoil += gun.kick;
    kickBack_ = std::min(.085f, kickBack_ + .018f + gun.kick * .85f);
    discharge(scene, view, loadout.weapon, 0);
    return true;
}

void Station::discharge(Scene &scene, const CameraView &view, Weapon weapon, int shooter) {
    if (match && weapon != Weapon::Axe)
        match->hear(scene, shooter, view.eye - Vec3{0, 1.5f, 0}, weapon == Weapon::Nailgun ? 32.f : 47.f);
    const Gun &gun = gunOf(weapon);
    const Vec3 direction = normalize(view.forward), right = normalize(view.right);
    const Vec3 muzzle = view.eye + direction * .8f + right * kGunRight;
    if (gun.fire != Fire::Melee)
        flash(muzzle, gun.fire == Fire::Beam ? kArcFlash : kMuzzleFlash, kFlashLife);
    switch (gun.fire) {
    case Fire::Melee:
        shot(scene, view.eye, direction, gun.damage, 1.8f, shooter);
        break;
    case Fire::Ray:
        shot(scene, view.eye, direction, gun.damage, kReach, shooter, true);
        break;
    case Fire::TwinRay:
        for (const float side : {-.5f, .5f})
            shot(scene, view.eye, normalize(direction + right * (side * kSpread)), gun.damage, kReach, shooter, true);
        break;
    case Fire::Beam: {
        const auto end = view.eye + direction * shot(scene, view.eye, direction, gun.damage, kBeamReach, shooter);
        if (!shooter) {
            beamFrom_ = muzzle - normalize(view.up) * .1f;
            beamEnd_ = end;
        }
        flash(end - direction * .2f, kArcFlash, kFlashLife * 2);
        break;
    }
    case Fire::Grenade:
    case Fire::Rocket:
        if (const auto free = std::ranges::find_if(missiles_, [](const Missile &m) { return m.life <= 0; });
            free != missiles_.end()) {
            const Vec3 from = muzzle - normalize(view.up) * .12f;
            if (gun.fire == Fire::Grenade) {
                // Lobbed a little above the line of sight.
                *free = {from, normalize(direction + Vec3{0, .18f, 0}) * kGrenadeSpeed, kGrenadeFuse, 0, true, shooter};
            } else {
                // From the muzzle towards what the sight is on.
                const float wall = scene.castRay(view.eye, direction, kReach);
                const Vec3 target = view.eye + direction * nearestFighter(scene, view.eye, direction, wall, shooter);
                *free = {from, normalize(target - from) * kRocketSpeed, kRocketLife, 0, false, shooter};
            }
        }
        break;
    }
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
