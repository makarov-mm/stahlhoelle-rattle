#include "app/GameFeedback.h"
#include "audio/Sound.h"
#include "game/Player.h"
#include "game/Station.h"
#include "levels/LevelThemes.h"
#include "render/Hud.h"
#include <algorithm>
#include <cmath>
#include <numbers>
#include <utility>
namespace {
constexpr float kEarshot = 10;     // metres at which a noise is half as loud
constexpr float kStepReach = 24;   // metres from which the steps of an enemy are heard
constexpr float kPainEvery = .45f; // seconds between two cries of the player
constexpr float kArcHum = .55f;    // seconds that the hum of the thunderbolt lasts
constexpr float kHeavyStep = 3.f;  // m/s at which the feet are heard to land
constexpr float kBonus = .4f;      // seconds for which the picture lights up with something picked up
constexpr float kFaint = 30.f;     // health below which the heart is heard
constexpr float kHitMark = .22f, kKillMark = .5f; // seconds for which the sight tells of a hit
// Where a door is heard from.
constexpr Vec3 doorway(const Door &door) { return {door.x, door.base + 1.5f, door.z}; }
constexpr std::array reports{Cue::Swing, Cue::Shot, Cue::Boom,   Cue::Nail,
                             Cue::Nail,  Cue::Lob,  Cue::Launch, Cue::Arc}; // by Weapon

Cue stepCue(StepSurface surface) {
    return surface == StepSurface::Metal ? Cue::MetalStep : surface == StepSurface::Water ? Cue::WadeStep : Cue::Step;
}
} // namespace

bool GameFeedback::walk(Sound &sound, const Scene &scene, Player &player, const Station &station,
                        const CameraView &view, bool quiet, float dt) {
    motion.update(view, {player.velocity(), player.grounded(), station.gait()}, dt);
    const auto tread = [&](float gain) {
        if (const auto surface = scene.foot_surface(player.position()); surface != StepSurface::Air)
            sound.play(stepCue(surface), 0, gain);
    };
    if (player.takeLeap())
        sound.play(Cue::Jump);
    if (const float speed = player.takeLanding(); speed > kHeavyStep) {
        motion.land(speed);
        tread(1);
        sound.play(Cue::Land, 0, std::min(1.f, speed / 12));
    }
    const int count = static_cast<int>(station.gait() / std::numbers::pi_v<float>);
    const bool step = std::exchange(steps, count) != count && player.grounded();
    if (step)
        tread(quiet ? .24f : 1.f);
    return step;
}

void GameFeedback::update(Sound &sound, Station &station, const Scene &scene, const CameraView &v, float dt, bool fired,
                          bool playing, float beforePump, const std::array<float, doorCount> &beforeLifts) {
    sinceArc += dt;
    if (fired) {
        // The thunderbolt strikes up once and then hums on, instead of sounding for every discharge.
        if (const Cue cue = reports[static_cast<std::size_t>(station.loadout.weapon)]; cue != Cue::Arc)
            sound.play(cue);
        else if (sinceArc > kArcHum)
            sound.play(cue, 0, 1, std::exchange(sinceArc, 0.f) > 3 * kArcHum ? 0 : 1);
    }
    // What happens somewhere is heard from there: to the side it lies on, fainter with the distance and
    // through a wall, fainter still through a shut door, and not at all from another level.
    const auto hear = [&](Cue cue, Vec3 at, int variant = 0, float loudness = 1) {
        const Vec3 to = at - v.eye;
        const float distance = length(to), clarity = station.soundTransmission(scene, at, v.eye);
        const float gain = loudness * clarity / (1 + distance * distance / (kEarshot * kEarshot));
        if (gain > .015f)
            sound.play(cue, distance > .5f ? dot(to, normalize(v.right)) / distance : 0, gain, variant, clarity);
    };
    if (station.pumpSeconds > beforePump)
        hear(Cue::Gate, scene.pump.control, kLevelThemes[levels::Reservoir].doorSound);
    if (beforePump > 0 && station.pumpSeconds <= 4 && std::ceil(beforePump) != std::ceil(station.pumpSeconds))
        hear(station.pumpSeconds > 0 ? Cue::MenuMove : Cue::Gate, scene.pump.control);
    for (const auto &[weapon, at] : station.botReports)
        hear(reports[static_cast<std::size_t>(weapon)], at);
    station.botReports.clear();
    for (const auto &[surface, at] : station.botSteps)
        hear(stepCue(surface), at + Vec3{0, .4f, 0});
    station.botSteps.clear();
    Combat combat = std::exchange(station.combat, {});
    for (const Combat::Step &step : combat.steps) {
        if (length(step.at - v.eye) > kStepReach)
            continue;
        if (const auto surface = scene.foot_surface(step.at); surface != StepSurface::Air)
            hear(stepCue(surface), step.at);
        if (step.heavy)
            hear(Cue::Land, step.at, 0, .6f);
    }
    // Of several noises of one kind in a frame only the nearest is played, except for attacks.
    std::ranges::sort(combat.heard, {}, [&](const Combat::Heard &heard) { return length(heard.at - v.eye); });
    std::array<bool, static_cast<std::size_t>(Noise::Count)> played{};
    for (const Combat::Heard &heard : combat.heard) {
        constexpr std::array cues{Cue::Attack, Cue::Pain,   Cue::Fall,     Cue::Sight,
                                  Cue::Blast,  Cue::Bounce, Cue::Ricochet, Cue::Breach}; // by Noise
        const auto noise = static_cast<std::size_t>(heard.noise);
        if (heard.noise == Noise::Blast)
            motion.rumble(length(heard.at - v.eye));
        if (!std::exchange(played[noise], heard.noise != Noise::Attack && heard.noise != Noise::Breach))
            hear(cues[noise], heard.at, heard.voice);
    }
    const auto level = static_cast<std::size_t>(station.level());
    bonus = station.taken.empty() ? std::max(0.f, bonus - dt / kBonus) : 1.f;
    for (const Take take : std::exchange(station.taken, {})) {
        constexpr std::array cues{Cue::Health, Cue::Armour, Cue::Ammo, Cue::Weapon, Cue::Key, Cue::Protect}; // by Take
        sound.play(cues[static_cast<std::size_t>(take)], 0, 1, kLevelThemes[level].lockSound);
    }
    if (const int door = std::exchange(station.refused, -1); door >= 0)
        hear(Cue::Locked, doorway(doors[static_cast<std::size_t>(door)]), kLevelThemes[level].lockSound);
    // A wound is cried out at, but not more often than a cry lasts.
    hurt = std::max(0.f, hurt - dt * 2.2f);
    sincePain += dt;
    if (combat.damage > 0) {
        hurt = 1;
        hurtSource = combat.damageFrom;
        motion.flinch(v, combat.damage, combat.damageFrom);
        if (sincePain > kPainEvery && !station.dead) {
            sound.play(combat.scalded ? Cue::Burn : Cue::Hurt);
            sincePain = 0;
        }
    }
    // A hit is confirmed at the sight, where the player is looking.
    hit = combat.struck ? 1.f : std::max(0.f, hit - dt / kHitMark);
    kill = combat.felled ? 1.f : std::max(0.f, kill - dt / kKillMark);
    if (combat.struck)
        sound.play(combat.felled ? Cue::Kill : Cue::Hit);
    // Close to death the heart is heard, faster and louder.
    const float weakness = playing && !station.dead ? std::clamp(1 - station.loadout.health / kFaint, 0.f, 1.f) : 0.f;
    faint += (weakness - faint) * (1 - std::exp(-4 * dt));
    beat = weakness > 0 ? beat + dt * (1 + .7f * weakness) : 1.f;
    if (weakness > 0 && beat >= 1) {
        beat = std::fmod(beat, 1.f);
        sound.play(Cue::Heartbeat, 0, .45f + .55f * weakness);
    }
    // Death and the rift are heard once, as they happen.
    if (std::exchange(wasDead, station.dead) != station.dead && station.dead)
        sound.play(Cue::Death);
    if (std::exchange(wasComplete, station.complete) != station.complete && playing)
        sound.play(Cue::Teleport);

    // A door sounds when it starts to move or reverses.
    for (std::size_t i = 0; i < doors.size(); i++) {
        const float delta = station.lift[i] - beforeLifts[i];
        const int direction = (delta > 0) - (delta < 0);
        if (direction && direction != doorDirection[i])
            hear(Cue::Gate, doorway(doors[i]), kLevelThemes[level].doorSound);
        doorDirection[i] = direction;
    }
}

void GameFeedback::present(FrameState &state, const CameraView &playerView, bool photoMode) const {
    state.hit = hit;
    state.kill = kill;
    state.bonus = photoMode ? 0.f : bonus;
    state.faint = photoMode ? 0.f : faint * (.5f + .5f * std::exp(-5 * beat));
    state.hurt = photoMode ? 0.f : hurt;
    state.hurtX = state.hurtY = 0.f;
    if (state.hurt > 0.f && hurtSource) {
        const Vec3 rel = *hurtSource - playerView.eye;
        const Vec3 hFwd = normalize(Vec3{playerView.forward.x, 0.f, playerView.forward.z});
        const Vec3 hRight = normalize(Vec3{playerView.right.x, 0.f, playerView.right.z});
        const float sx = dot(rel, hRight);
        const float sy = -dot(rel, hFwd);
        const float len = std::hypot(sx, sy);
        if (len > .05f) {
            state.hurtX = sx / len;
            state.hurtY = sy / len;
        }
    }
}
