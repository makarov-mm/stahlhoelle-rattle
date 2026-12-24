#pragma once
// The state of the game apart from the player's body: doors, enemies, items, weapons, loose props,
// explosions and the mission.

#include "core/Camera.h"
#include "game/Deathmatch.h"
#include "game/Effects.h"
#include "game/ai/Garrison.h"
#include "game/Items.h"
#include "levels/Level.h"
#include "game/Props.h"

#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

struct Scene;

[[nodiscard]] bool portalOpen(int stage, unsigned keys, const Garrison &garrison);

class Station {
  public:
    std::array<float, doorCount> lift{}; // how far each door has risen
    SectorSet visited = 1;                  // one bit per sector
    Loadout loadout;
    // Transient challenge rules never enter campaign snapshots.
    bool waves{}, fieldMission{}, noMedkits{}, blackout{};
    float reloadFactor = 1.f;
    unsigned kills{};
    void setEnemyHealth(float factor) { garrison_.healthFactor = factor; }
    void setVisibility(float factor) { garrison_.sightFactor = factor; }
    unsigned startWave(Scene &, Vec3 player, int stage, unsigned number, bool rush);
    [[nodiscard]] float bossHealth() const { return garrison_.bossHealth(); }
    [[nodiscard]] unsigned remaining() const { return garrison_.remaining(level()); }
    std::optional<Deathmatch> match;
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
    [[nodiscard]] unsigned fallen() const { return garrison_.fallen(); }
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
    [[nodiscard]] bool portalReady() const;
    [[nodiscard]] unsigned guardsLeft() const { return garrison_.guardsLeft(level()); }
    static constexpr float pumpCycle = 22.f;
    float pumpSeconds{}, pourProgress{};
    [[nodiscard]] bool atPourControl(const Scene &, const CameraView &) const;
    bool startPour(const Scene &, const CameraView &);
    [[nodiscard]] float pumpDepth() const;
    [[nodiscard]] bool atPump(const Scene &, const CameraView &) const;
    bool usePump(const Scene &, const CameraView &);
    float protection{}; // seconds of invulnerability left
    // Advances doors, enemies, items, props and effects by `dt` for a player standing at `feet`.
    void tick(Scene &scene, Vec3 feet, float dt);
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
    // Puts the weapon into the picture: at the right hip of the camera.
    void hold(Scene &scene, const CameraView &view, bool showWeapon = true);

  private:
    friend class Checkpoint;
    friend class Deathmatch;
    friend struct Challenge;
    struct Flash {
        Vec3 at, rgb;
        float life{}, span = 1; // seconds left; seconds it lasts
    };
    struct Missile { // a rocket or a grenade of the player
        Vec3 position, velocity;
        float life{};  // seconds left; not flying at zero
        float trail{}; // seconds until the next wisp of smoke
        bool grenade{};
        int owner{}; // participant in a deathmatch
    };
    struct Pack { // what a fallen enemy has left
        Vec3 at;
        Kind kind{};
        bool lies{};
    };
    void notify(std::string_view text);
    void collect(Scene &scene, Vec3 feet);
    // Leaves a backpack where each of `falls` fell, and empties the list.
    void drop(std::vector<Combat::Fall> &falls);
    void flash(Vec3 at, Vec3 rgb, float span);
    void hurt(float damage, std::optional<Vec3> from = {});
    // One shot along `direction` as far as `reach`: it wounds an enemy, knocks a prop or leaves a mark.
    // Returns how far it went.
    float shot(Scene &scene, Vec3 eye, Vec3 direction, float damage, float reach, int shooter, bool canBounce = false);
    float nearestFighter(const Scene &, Vec3 eye, Vec3 direction, float reach, int shooter) const;
    void discharge(Scene &, const CameraView &, Weapon weapon, int shooter);
    // `share` is the part of the damage that reaches the player.
    void explode(Scene &scene, Vec3 centre, float radius, float damage, float share = 1, int owner = -1);
    void fly(Scene &scene, float dt);

    std::array<bool, doorCount> opening_{};
    std::array<float, doorCount> phase_{}; // 0 shut .. 1 open
    Garrison garrison_;
    Props props_;
    Effects effects_;
    std::array<bool, pickupCount> taken_{};
    std::array<int, pickupCount> remaining_{}; // rounds left in a partly collected ammunition box
    std::array<Flash, 6> flashes_{};
    std::array<Missile, kRockets> missiles_{};
    std::array<Pack, kPacks> packs_{};
    std::vector<Vec3> detonations_;
    // Transient contact lists, reused between physics steps and excluded from checkpoint data.
    std::vector<Props::Walker> walkers_;
    std::vector<Garrison::Body> standing_;
    std::vector<Vec3> trodden_; // where the enemies stood a tick ago
    Vec3 feet_{}, beamFrom_{}, beamEnd_{};
    void updateRig(Scene &, Vec3 feet, Vec3 velocity, float dt);
    bool breachPod(Scene &, unsigned index, bool forceBreak = false);
    unsigned brokenLights_{};
    std::uint64_t openPods_{};
    std::array<float, 64> podDamage_{};
    float swing_{}, swingRate_{}, incubation_{};
    unsigned marks_{}, shots_{}, flashHead_{}, packHead_{};
    float sinceShot_ = 10, messageLife_{}, spin_{}; // seconds; seconds; radians
    float speed_{};                                 // of the player over the ground, m/s
    float scald_{};                                 // seconds until hot metal or a rotor hurts again
    float spare_{};                                 // seconds without a round for any weapon
    bool briefed_{}, placed_{};
    // Transient viewmodel feel & quick-switch state (not part of save files).
    Weapon previousWeapon_ = Weapon::Axe;
    float swayX_{}, swayY_{}, bobPhase_{}, bobWeight_{};
    float kickBack_{}, landDip_{}, airLift_{}, lastVertical_{}, equip_{};
    bool wasGrounded_ = true;
};
