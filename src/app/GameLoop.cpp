#include "app/GameLoop.h"
#include "app/GameSession.h"
#include "game/Simulation.h"
#include "levels/Objectives.h"
#include <utility>

float GameLoop::interpolation() const {
    return stepClock / kPhysicsStep;
}

StepResult GameLoop::advance(GameSession &session, Scene &scene, Movement move, bool jump, float dt, double skipped) {
    // Keep both the player and the interpolated camera at the captured instant.
    if (scene.freezeFx)
        return StepResult::Playing;

    Station &station = session.station;
    const Challenge &run = station.run;
    Player &player = session.player;
    station.skip(skipped);
    jumping = dt > 0 && (jumping || jump);

    for (stepClock += dt; stepClock >= kPhysicsStep; stepClock -= kPhysicsStep) {
        move.jump = std::exchange(jumping, false);
        station.tick(scene, player, move, kPhysicsStep);

        if (run.halted) {
            stepClock = 0;
            return run.finished ? StepResult::RunOver : StepResult::Reward;
        }

        if (station.match && station.match->playerSpawn) {
            player.arrive(*station.match->playerSpawn, kArrivals[scene.arenaLevel].yaw);
            station.match->playerSpawn.reset();
        }

        if (station.match && station.match->finished()) {
            stepClock = 0;
            return StepResult::MatchOver;
        }
    }

    return StepResult::Playing;
}
