#include "app/GameFeedback.h"
#include "audio/Sound.h"
#include "game/Station.h"
#include "levels/LevelThemes.h"
#include "render/Hud.h"
#include <algorithm>
#include <cmath>
#include <utility>
namespace {
constexpr float kEarshot = 10;     // metres at which a noise is half as loud
constexpr float kPainEvery = .45f; // seconds between two cries of the player
constexpr float kArcHum = .55f;    // seconds that the hum of the thunderbolt lasts
// Where a door is heard from.
constexpr Vec3 doorway(const Door &door) { return {door.x, door.base + 1.5f, door.z}; }
constexpr std::array reports{Cue::Swing, Cue::Shot, Cue::Boom,   Cue::Nail,
                             Cue::Nail,  Cue::Lob,  Cue::Launch, Cue::Arc}; // by Weapon
} // namespace

Cue GameFeedback::stepCue(StepSurface surface) {
    return surface == StepSurface::Metal ? Cue::MetalStep : surface == StepSurface::Water ? Cue::WadeStep : Cue::Step;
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
    const auto hear = [&](Cue cue, Vec3 at, int variant = 0) {
        const Vec3 to = at - v.eye;
        const float distance = length(to);
        const float gain =
            station.soundTransmission(scene, at, v.eye) / (1 + distance * distance / (kEarshot * kEarshot));
        if (gain > .015f)
            sound.play(cue, distance > .5f ? dot(to, normalize(v.right)) / distance : 0, gain, variant);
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
    // Of several noises of one kind in a frame only the nearest is played, except for attacks.
    std::ranges::sort(combat.heard, {}, [&](const Combat::Heard &heard) { return length(heard.at - v.eye); });
    std::array<bool, static_cast<std::size_t>(Noise::Count)> played{};
    for (const Combat::Heard &heard : combat.heard) {
        constexpr std::array cues{Cue::Attack, Cue::Pain,   Cue::Fall,     Cue::Sight,
                                  Cue::Blast,  Cue::Bounce, Cue::Ricochet, Cue::Breach}; // by Noise
        const auto noise = static_cast<std::size_t>(heard.noise);
        if (!std::exchange(played[noise], heard.noise != Noise::Attack && heard.noise != Noise::Breach))
            hear(cues[noise], heard.at, heard.voice >= 0 ? heard.voice : static_cast<int>(heard.kind));
    }
    const auto level = static_cast<std::size_t>(station.level());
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
        if (sincePain > kPainEvery && !station.dead) {
            sound.play(combat.scalded ? Cue::Burn : Cue::Hurt);
            sincePain = 0;
        }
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

void GameFeedback::damageIndicator(FrameState &state, const CameraView &playerView, bool photoMode) const {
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
