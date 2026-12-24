#include "ui/GameHud.h"
#include "app/GameSession.h"
#include "app/PhotoMode.h"
#include "levels/Objectives.h"
#include "render/Hud.h"
#include <algorithm>
#include <cmath>
#include <format>

void HudContext::present(FrameState &state, const GameSession &session, const Scene &scene, const PhotoMode &photo,
                         const std::string &notice) const {
    const auto &station = session.station;
    const auto &run = session.run;
    const Vec3 p = session.player.position();
    const auto level = static_cast<std::size_t>(station.level());
    state.room = room;
    state.lift = station.lift;
    state.openDoors = station.openDoors();
    state.visited = station.visited;
    state.portalReady = station.portalReady();
    state.revision = scene.revision;
    state.lockedDoors = station.lockedDoors();
    const Loadout &kit = station.loadout;
    state.health = std::max(0, static_cast<int>(std::ceil(kit.health)));
    state.armour = static_cast<int>(std::ceil(kit.armour));
    state.ammunition = kit.ammunition();
    state.ammoName =
        kit.weapon == Weapon::Axe ? "MELEE" : supplies[static_cast<std::size_t>(gunOf(kit.weapon).ammo)].name;
    state.weaponName = gunOf(kit.weapon).name;
    for (std::size_t i = 0; i < guns.size(); ++i) {
        const auto weapon = static_cast<Weapon>(i);
        state.arsenal[i] = !kit.owned[i] ? 0 : weapon == kit.weapon ? 3 : kit.ready(weapon) ? 2 : 1;
        state.rounds[i] = kit.ammo[static_cast<std::size_t>(guns[i].ammo)];
    }
    state.dead = station.dead;
    state.matchStatus = station.match ? station.match->status() : run.status(station);
    state.markObjective = run.field() && playing && !station.dead;
    if (state.markObjective) {
        const bool showExit = run.loot && ((state.flags & kMapOverview) || run.lockdown());
        state.objective = showExit ? kArrivals[run.stage].feet : run.target(p);
    }
    state.flags &= ~(kBlackout | kFlashlight | kLockdown);
    if (run.lockdown() && playing)
        state.flags |= kLockdown;
    if (station.blackout && (playing || photoMode))
        state.flags |= kBlackout | (run.light ? kFlashlight : 0u);
    state.message = photoMode ? (photo.noticeLife > 0 ? photo.notice : "")
                              : (station.complete || station.dead ? "" : station.message);
    if (!photoMode && state.message.empty() && station.protection > 0 && !station.complete && !station.dead)
        state.message = std::format("INVULNERABILITY  {} S", int(std::ceil(station.protection)));
    if (!photoMode && state.message.empty() && playing && !notice.empty())
        state.message = notice;
    const Objective &objective = objectives[level];
    if (!photoMode && state.message.empty() && room == scene.casting.room && !station.dead && !station.complete &&
        !station.pourProgress)
        state.message = atPour ? "E - START METAL POUR" : "FIND THE AMBER POUR CONTROL";
    if (!photoMode && !station.match && state.message.empty() &&
        (room == objective.guardHall || room == objective.portalRoom) && !station.complete)
        state.message = station.guardsLeft()    ? std::format("PORTAL GUARDS  {}", station.guardsLeft())
                        : station.portalReady() ? "PORTAL ACTIVE"
                                                : "FIND THE KEY";
    if (!photoMode && state.message.empty() && room == scene.pump.room && !station.match && !station.dead) {
        if (station.pumpSeconds > 0)
            state.message = std::format("CHANNEL REFILLS IN {} S", int(std::ceil(station.pumpSeconds)));
        else if (atPump)
            state.message = "E - DRAIN CHANNEL";
    }
    if (!photoMode && atTerminal && state.message.empty())
        state.message = "E - SWITCH TERMINAL PAGE";
    if (state.markObjective) {
        state.message = run.hint(scene, p);
        if (run.loot && (state.flags & kMapOverview))
            state.message = "EVACUATION POINT - E TO EXIT";
    }
    if (playing && run.type == GameType::Survival && run.between) {
        state.objective = run.kiosk;
        state.markObjective = true;
        state.message = length(p - run.kiosk) <= 3.f ? "E - OPEN SHOP"
                                                     : std::format("SHOP  {} M", int(std::ceil(length(p - run.kiosk))));
    }
    state.flags &= ~(kInfected | kTurning);
    if (station.match && station.match->infected(0)) {
        state.flags |= kInfected;
        if (station.match->transformation() > 0)
            state.flags |= kTurning;
    }
    state.fade = playing ? station.fade : 0;
    state.banner = station.match && station.dead ? "RESPAWNING" : station.dead ? "YOU ARE DEAD" : "LEVEL COMPLETE";
    state.summary = station.complete ? station.message : "";
}
