#pragma once
// Movement shared by everything that walks on two legs. Feet are placed on the floor and hands on the weapon first;
// the joints in between follow. Planted feet travel exactly as fast as the game moves the character.

#include "human.h"

#include <functional>
#include <vector>

namespace motion {

// How a weapon is held, in its own axes: X left, Y up, Z to the muzzle, the origin in the middle of the grip.
struct Grip {
    V3 at, thumb, fingers, palm;
};
inline const Grip kPistol{{0, -.008f, -.002f}, {0, .975f, .222f}, {0, -.222f, .975f}, {1, 0, 0}}; // the right hand
Grip cradle(V3 at); // the left hand, from below

struct Figure {
    float size = 1;                      // relative to the 1.80 m body
    float walkSpeed = .9f, runSpeed = 4; // metres per second in the game
    float stance = .15f;                 // half the distance between the feet
    float crouch = .05f;                 // how far the hips stay below straight legs
    float lean = 7;                      // degrees
    float weight = 1;                    // heavier bodies bob and sway less but deeper
    float stagger = .13f;                // the left foot stands ahead of the right one by twice this
};

struct Foot {
    V3 ankle;
    float yaw = 0, pitch = 0, toe = 0; // degrees; pitch lifts the heel
};

// A pose of a biped with the helpers to fill it in.
class Biped {
  public:
    Biped(Pose &pose, const Figure &figure) : p{pose}, f{figure} {}
    Pose &p;
    const Figure &f;

    void hips(V3 offset, Quat turn); // offset from standing upright, metres of the scaled body
    void spine(Quat bend);           // shared out over the back; relative to the hips
    void chest(Quat world);          // turns the back until the chest faces `world`
    void look(Quat world);           // the head, half of it by the neck
    void foot(int side, const Foot &foot, V3 knee = {0, 0, 1});
    void wrist(int side, V3 at, V3 elbow, Quat hand); // `hand` turns the hand from its bind pose
    void hold(int side, Quat weapon, V3 at, const Grip &grip, V3 elbow);
    void weapon(Quat turn, V3 at); // places the weapon itself
    void weaponInHand(const Grip &grip);
    void settle(); // helper bones; call last
    [[nodiscard]] V3 local(V3 point) const { return point * f.size; }
};

// One cycle of a gait at `phase` 0..1 for the left foot; the right one is half a cycle behind.
struct Gait {
    float stride;  // metres a planted foot travels
    float planted; // share of the cycle on the floor
    float lift, bounce, sway, twist, lean;
    bool running;
};
Gait gait(const Figure &f, float speed, float seconds, bool running);
Foot step(const Figure &f, const Gait &g, float phase, int side);
void stride(Biped &b, const Gait &g, float phase); // hips and feet; leaves the arms and the back's lean to the caller
void plant(Biped &b, float breath);                // both feet on the floor in the fighting stance

// Falls: `u` runs from the blow (0) to rest (1).
enum class Fall { Back, Front, Side };
void fall(Biped &b, Fall how, float u, float girth = 1);

// Everything a character with a two-handed gun does.
struct Rifle {
    Figure figure;
    V3 ready{-.105f, 1.115f, .215f}, aim{-.085f, 1.175f, .245f}; // the grip, for the unscaled body
    Grip support = {};
    float fire = 5, keys = 10; // key frame of the shot in the attack clip, and their number
    Fall death = Fall::Back;
    float girth = 1; // of a body lying on the floor
};
void rifle(Pose &pose, const Clip &clip, float u, const Rifle &r);

// ---- Everyone else: clips made of postures ----------------------------------------------------------------------
// Where a hand is, in the axes of the chest as if it stood upright in the bind pose of the 1.80 m body.
struct Grasp {
    V3 at;             // the middle of the fist
    V3 thumb, fingers; // where the thumb points, and the knuckles seen from the wrist
    V3 elbow;          // where the elbow is drawn to
};
struct Posture {
    V3 hips;                // offset in metres of the unscaled body
    V3 pelvis, chest, head; // pitch, yaw, roll in degrees
    Grasp left, right;
};
struct Beat { // a posture at a key frame of a clip
    float key;
    Posture is;
    V3 step{}; // of the left foot, from the fighting stance
    V3 back{}; // and of the right one
};
inline const Grip kSword{{0, 0, 0}, {0, 0, 1}, {0, -1, 0}, {1, 0, 0}}; // blade along Z, the leading edge down

struct Fighter {
    Figure figure;
    Posture stand, walk, run;
    std::vector<Beat> attack, pain, leap;
    float breath = 1;        // how much the idle body moves
    V3 swing{0, .02f, .10f}; // how far the fists travel with the steps: sideways, up, forward
    Fall death = Fall::Back;
    float girth = 1;
    bool armed = false; // the weapon bone follows the right hand
    Grip grip = kSword;
    V3 rest{-.55f, .03f, .30f}; // where the weapon ends up, and how it lies
    Quat lying{};
    std::function<void(Biped &, const Clip &, float)> extra{}; // tails, jaws, capes: after everything else
};
void fighter(Pose &pose, const Clip &clip, float u, const Fighter &f);
void take(Biped &b, const Posture &posture); // hips, back, head and arms
[[nodiscard]] Posture blend(const std::vector<Beat> &beats, float key, V3 *step = nullptr, V3 *back = nullptr);

inline float ease(float t) { return smooth(0, 1, t); }
// A knock that starts at zero, peaks early and dies away.
inline float knock(float t, float rise = .035f, float decay = 9) {
    return t <= 0 ? 0 : smooth(0, rise, t) * std::exp(-decay * std::max(0.f, t - rise));
}

} // namespace motion
