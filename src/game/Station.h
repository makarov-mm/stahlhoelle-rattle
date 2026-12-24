#pragma once
// A game apart from the player's body: doors, enemies, items, weapons, loose props, explosions and the mission. The
// Rattle worker plays it by its rules: play.rs and the files around it in rattle/stahl/src. This side tells it what
// the player does, and shows what comes of that.

#include "core/Camera.h"
#include "game/Challenge.h"
#include "game/Combat.h"
#include "game/Deathmatch.h"
#include "game/Effects.h"
#include "game/Loadout.h"
#include "levels/Level.h"
#include "platform/RattleLink.h"

#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

struct Movement;
class Player;

class Station {
  public:
    std::array<float, doorCount> lift{}; // how far each door has risen
    SectorSet visited = 1;               // one bit per sector
    Loadout loadout;
    unsigned kills{};
    [[nodiscard]] float bossHealth() const { return bossHealth_; }

    // ---- Game modes. Neither of them enters a saved game ----
    Challenge run;
    std::optional<Deathmatch> match;
    // Begins a challenge. Only the checks begin with a later wave.
    void startRun(Scene &, const Trial &chosen, Modifier, unsigned wave = 1);
    // Everybody appears in the first tick after this.
    void startMatch(Scene &, int level, unsigned seed, bool infection = false, ArenaRules rules = {});
    // Lets a player at `feet` use whatever is in front of him in a challenge.
    enum class Used : unsigned { Nothing, Shop, Mission };
    Used use(Scene &, Vec3 feet);
    // Takes one of the offers of a challenge; true if the player gets it.
    bool choose(Scene &, int index, Vec3 feet);
    // Seconds that the game skips. They still count for deadlines.
    void skip(double seconds) { skipped_ += static_cast<float>(seconds); }
    // The next campaign of an expedition: everything begins again but the run, the weapons and the ward.
    void renew();

    std::vector<std::pair<Weapon, Vec3>> botReports;
    std::vector<std::pair<StepSurface, Vec3>> botSteps;
    [[nodiscard]] float soundTransmission(const Scene &, Vec3 source, Vec3 listener) const;
    Combat combat;           // what has happened since the caller last cleared it
    std::vector<Take> taken; // what has been picked up since the caller last cleared it
    int refused = -1;        // a door that stayed locked before the player since the caller last cleared it
    float recoil{};          // radians of kick since the caller last cleared it
    std::string message;     // the latest notice for the player; empty when it has faded
    bool complete{};         // a portal has been entered
    bool dead{};             // the player has been killed
    float fade{};            // 0 .. 1: how far the picture has gone dark after either
    float elapsed{};         // seconds of play

    // One bit per door that is not shut, and per door that is locked.
    [[nodiscard]] DoorSet openDoors() const;
    [[nodiscard]] DoorSet lockedDoors() const;
    // What the whole game has come to so far.
    struct Score {
        unsigned shots{}, items{};
        float wounds{}; // health and armour lost
    };
    Score score;
    // The level the player is in, counted from 0.
    [[nodiscard]] int level() const { return sectors[static_cast<std::size_t>(sectorAt(feet_))].level; }
    // After a portal that is not the last: play goes on in the next level, and the caller sets the player
    // down where it begins.
    void advance();
    [[nodiscard]] bool portalReady() const { return portalReady_; }
    // The enemies of the level who are on their feet, those of them who guard the portal, and all who have fallen
    // on any level.
    [[nodiscard]] unsigned remaining() const { return tally_.standing; }
    [[nodiscard]] unsigned guardsLeft() const { return tally_.guards; }
    [[nodiscard]] unsigned fallen() const { return tally_.fallenAnywhere; }
    static constexpr float pumpCycle = 22.f;
    float pumpSeconds{}, pourProgress{};
    [[nodiscard]] bool atPourControl(const Scene &, const CameraView &) const;
    bool startPour(const Scene &, const CameraView &);
    [[nodiscard]] bool atPump(const Scene &, const CameraView &) const;
    bool usePump(const Scene &, const CameraView &);
    float protection{}; // seconds of invulnerability left
    // Advances the game by `dt` for a player standing at `feet`.
    void tick(Scene &scene, Vec3 feet, float dt);
    // The same with the player's next step after it.
    void tick(Scene &scene, Player &player, const Movement &input, float dt);
    // Tells a scene that has been built anew where everything is.
    void show(Scene &scene);
    // Pulls the trigger; true if a shot went off.
    bool fire(Scene &scene, const CameraView &view);
    // Changes to `weapon` if the player has it and rounds for it; true if the held weapon changed.
    bool select(Weapon weapon);
    // Cycles forward (>0) or backward (<0) through ready weapons; true if the held weapon changed.
    bool cycleWeapon(int steps);
    // Swaps to the previously held ready weapon (or strongest alternative); true if the held weapon changed.
    bool quickSwitch();
    // Updates viewmodel sway, stride bob, landing dip, equip raise and recoil recovery.
    void sway(float dx, float dy, float dt, bool grounded, float verticalSpeed);
    [[nodiscard]] bool viewmodelMoving() const;
    // How far the player's legs have come, radians: a foot comes down at every multiple of pi.
    [[nodiscard]] float gait() const { return bobPhase_; }
    // Puts the weapon into the picture: at the right hip of the camera.
    void hold(Scene &scene, const CameraView &view, bool showWeapon = true);

  private:
    friend class Checkpoint;
    friend struct StationCheck;
    enum class Event : unsigned { Tick = 1, Fire, Begin, Start, Use, Choose, Show, Blast, Harm, Hear, Arrange };
    struct Flash {
        Vec3 at, rgb;
        float life{}, span = 1; // seconds left; seconds it lasts
    };
    struct Sight; // something that is shown for a moment

    // What both sides know, in the order of the messages to the worker.
    void status(auto &visit) {
        loadout.fields(visit);
        visit(protection, elapsed, fade, dead, complete, pumpSeconds, pourProgress, messageLife_, brokenLights_,
              openPods_, placed_, feet_);
    }
    // The beginning of a request about this game.
    [[nodiscard]] rattle::Writer about(Scene &, Event);
    // Sends a request and takes over what has come of it. The player may take a step of `dt` seconds with it.
    // Returns the worker's answer.
    unsigned consult(Scene &, const rattle::Writer &request, Player * = nullptr, float dt = 0);
    void readTally(rattle::Reader &);
    void readFate(rattle::Reader &, bool over);
    std::vector<Sight> readSights(rattle::Reader &);
    void readScene(rattle::Reader &, Scene &);
    void tick(Scene &, Vec3 feet, float dt, Player *, const Movement &);
    void present(Scene &, const Sight &);
    void announce(unsigned message, unsigned detail);
    void notify(std::string_view text);
    void flash(Vec3 at, Vec3 rgb, float span);
    // The arc of the thunderbolt, and the lights of the fight.
    void light(Scene &, Vec3 feet, float dt);
    // The swinging cable, the sparks of a broken lamp and the embers of a fire.
    void updateRig(Scene &, Vec3 feet, Vec3 velocity, float dt);

    std::unique_ptr<rattle::Ticket> game_; // in the worker, after the first request
    bool renewed_{};                       // whether another campaign has begun since the last request
    float skipped_{};                      // seconds that the worker doesn't know of yet
    struct Tally {
        unsigned all, fallen, standing, guards, fallenAnywhere;
    };
    Tally tally_{};
    bool portalReady_{};
    std::optional<std::size_t> boss_;
    float bossHealth_{};

    Effects effects_;
    std::array<Flash, 6> flashes_{};
    std::vector<std::pair<Vec3, Vec3>> glows_; // places and colours of the lights that last for a single tick
    Vec3 feet_{}, beamFrom_{}, beamEnd_{};
    unsigned brokenLights_{};
    std::uint64_t openPods_{};
    float swing_{}, swingRate_{};
    unsigned marks_{}, shots_{}, flashHead_{};
    float sinceShot_ = 10, messageLife_{}; // seconds
    float speed_{};                        // of the player over the ground, m/s
    bool placed_{};
    // Transient viewmodel feel & quick-switch state (not part of save files).
    Weapon previousWeapon_ = Weapon::Axe;
    float swayX_{}, swayY_{}, bobPhase_{}, bobWeight_{};
    float kickBack_{}, landDip_{}, airLift_{}, lastVertical_{}, equip_{};
    bool wasGrounded_ = true;
};
