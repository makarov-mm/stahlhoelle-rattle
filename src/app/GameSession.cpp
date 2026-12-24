#include "app/GameSession.h"
#include "levels/Objectives.h"
#include <algorithm>

void GameSession::reset(Scene &scene) {
    player = Player{};
    station = Station{};
    countedKills = 0;
    scene.freezeFx = false;
    scene.brokenLights = 0;
    scene.openPods = 0;
    scene.cableAngle = 0;
    scene.machineTime = 0;
    scene.rippleClock = 0;
    scene.setPumpDepth(0);
    scene.setPour(0);

    for (Scene::Lift &platform : scene.lifts) {
        auto &[lo, hi] = scene.collision[platform.collider];
        lo.x -= platform.shift;
        hi.x -= platform.shift;
        lo.y -= platform.offset;
        hi.y -= platform.offset;
        platform.offset = platform.delta = platform.shift = platform.stepX = 0;
    }

    for (std::size_t i = 0; i < doors.size(); ++i) {
        Box &panel = scene.collision[scene.doorColliders[i]];
        panel.lo.y = doors[i].base;
        panel.hi.y = panel.lo.y + doorHeight;
    }
    scene.exhibits = {};
    scene.ripples = {};
    scene.rippleHead = 0;
    scene.flashes.clear();
    scene.activeTerminal = {};

    for (unsigned slot = 0; slot < scene.placements.size(); slot++)
        scene.place(slot, {});

    // The entire actor roster is hidden, including enemies outside the next tick's level.
    std::fill(scene.collision.begin() + scene.firstMovingBox, scene.collision.end(), Box{{0, -100, 0}, {0, -100, 0}});
    ++scene.revision;
}

void GameSession::start(Scene &scene, Modifier modifier) {
    run.begin(station, scene, modifier);

    if (run.arena())
        station.match.emplace(scene, run.stage, run.seed, run.type == GameType::Infection, arenaRules);

    const auto &arrival = kArrivals[run.stage];
    station.tick(scene, arrival.feet, 0);

    if (station.match)
        player.arrive(*station.match->playerSpawn, arrival.yaw);
    else
        player.arrive(arrival.feet, arrival.yaw);

    if (station.match)
        station.match->playerSpawn.reset();
}

void GameSession::countKills() {
    if (station.kills > countedKills) {
        records.kills += station.kills - countedKills;
        countedKills = station.kills;
        records.dirty = true;
    }
}

void GameSession::record_result() {
    if (station.match) {
        const Deathmatch &match = *station.match;
        const bool infection = run.type == GameType::Infection;
        const bool won = match.playerWon();
        const unsigned points = static_cast<unsigned>(std::max(0, match.frags(0))) + (infection && won ? 100u : 0u);
        records.record(run, points, won);
    } else
        records.record(run, run.score(), run.victory);
}
