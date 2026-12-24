//! The player's body: an upright cylinder that slides along whatever stands in its way.

use crate::geometry::{Obstacle, Vec3, between, cos, exp, high, magnitude, sin, vec3};
use crate::intake;
use crate::place::Place;

const RADIUS: f32 = 0.26;
const HEIGHT: f32 = 1.65;
const STEP: f32 = 0.25; // The highest one that the feet take without a jump.
const TOLERANCE: f32 = 0.0002;

// Speeds in metres a second.
const RUN: f32 = 7.3;
const WADE: f32 = 2.8;
const SNEAK: f32 = 1.65;
const CLIMB: f32 = 2.8;
const JUMP: f32 = 6.8;
const WET_JUMP: f32 = 6.0;
const LONGEST_FALL: f32 = 20.0;
const HARDEST_SHOVE: f32 = 11.0;

const GRAVITY: f32 = 18.0;
// The legs need a moment to get going and to stop. In the air he can only steer, and drifts on.
const GAIN: f32 = 95.0;
const BRAKE: f32 = 80.0;
const STEER: f32 = 30.0;
const DRAG: f32 = 9.0;
// The seconds before a landing, or after walking off an edge, in which he can already or still jump.
const JUMP_MEMORY: f32 = 0.12;
const EDGE_GRACE: f32 = 0.09;

const LADDER: f32 = 3.16; // Metres.

/// What the player wants to do. The speeds to the right and ahead are between -1 and 1.
#[derive(Clone, Copy)]
pub struct Wish {
    pub strafe: f32,
    pub advance: f32,
    pub jump: bool,
    pub sneak: bool,
}

#[derive(Clone, Copy)]
pub struct Walker {
    pub feet: Vec3,
    pub yaw: f32,
    /// His speed upwards and over the ground.
    pub rise: f32,
    pub drift: Vec3,
    pub grounded: bool,
    /// Whether he has left the ground with a jump, not just walked off an edge.
    pub airborne: bool,
    pub wading: bool,
    /// Which key takes him up the ladder that he is on: 1 the one ahead, -1 the one back. Otherwise 0.
    pub ladder: f32,
    /// How far the eye still lags behind on a stair.
    pub lag: f32,
    /// The seconds for which a press of the key still counts, and those since he stood somewhere.
    pub eager: f32,
    pub adrift: f32,
    /// Whether he has jumped since the game has asked, and how fast he has come down since then.
    pub leapt: bool,
    pub landing: f32,
}

/// Whether a body at `p` is above, below or in a box.
fn over(p: Vec3, it: &Obstacle) -> bool {
    p.x + RADIUS > it.lo.x && p.x - RADIUS < it.hi.x && p.z + RADIUS > it.lo.z && p.z - RADIUS < it.hi.z
}

fn inside(p: Vec3, it: &Obstacle) -> bool {
    over(p, it) && p.y + HEIGHT > it.lo.y + TOLERANCE && p.y < it.hi.y - TOLERANCE
}

/// What somebody in a room can touch: walls and furniture, and then the enemies of the level.
fn around(place: &Place, room: usize) -> Vec<Obstacle> {
    let mut near = Vec::new();
    for id in &place.solids[room] {
        near.push(place.obstacles[*id as usize]);
    }
    for id in &place.patrols[place.sectors[room].level] {
        near.push(place.bodies[*id]);
    }
    near
}

fn sign(a: f32) -> f32 {
    if a > 0.0 {
        1.0
    } else if a < 0.0 {
        -1.0
    } else {
        0.0
    }
}

impl Walker {
    /// Throws him by a change of his speed.
    pub fn shove(&mut self, by: Vec3) {
        let speed = by.length();
        if speed == 0.0 {
            return;
        }
        let by = if speed > HARDEST_SHOVE { by.scale(HARDEST_SHOVE / speed) } else { by };
        self.drift = self.drift.plus(by.x, 0.0, by.z);
        if by.y > 0.0 {
            self.rise = high(self.rise, by.y);
            self.grounded = false;
            self.airborne = true;
        }
    }

    /// Whether he stands in water, also in that of the very first room.
    fn slowed(&self) -> bool {
        let channel = intake::CHANNEL;
        self.wading
            || (self.feet.y < channel.centre.y - 0.03
                && magnitude(self.feet.x) < channel.x
                && magnitude(self.feet.z) < channel.z)
    }

    pub fn walk(&mut self, place: &Place, wish: Wish, dt: f32) {
        self.wading = false;
        for pool in &place.pools {
            self.wading = self.wading || pool.1.covers(self.feet);
        }
        self.ride(place);
        let before = self.feet.y;
        let way = self.hurry(wish, dt);
        if self.climb(place, wish, way, dt) {
            return;
        }
        let near = around(place, place.room_at(self.feet));
        let travel = self.drift.scale(dt);
        // A wall takes away the speed towards it, and leaves the one along it.
        if !self.slide(&near, vec3(travel.x, 0.0, 0.0)) {
            self.drift.x = 0.0;
        }
        if !self.slide(&near, vec3(0.0, 0.0, travel.z)) {
            self.drift.z = 0.0;
        }
        let stepped = self.feet.y - before;
        self.rise_and_fall(&near, wish.jump, stepped, dt);
    }

    /// Goes with the lift that he stands on. One that comes up below him while he is in the air catches him.
    fn ride(&mut self, place: &Place) {
        for i in 0..place.lifts.len() {
            let (platform, ride) = (place.obstacles[place.lifts[i].obstacle], place.rides[i]);
            if !over(self.feet, &platform) {
                continue;
            }
            let before = platform.hi.y - ride.rise;
            if self.grounded && magnitude(self.feet.y - before) < 0.018 {
                self.feet = self.feet.plus(ride.drift, ride.rise, 0.0);
            } else if self.feet.y >= before - TOLERANCE && self.feet.y < platform.hi.y {
                self.feet.y = platform.hi.y;
            }
        }
    }

    /// Changes the speed over the ground towards the one that he wants. Returns the direction of that.
    fn hurry(&mut self, wish: Wish, dt: f32) -> Vec3 {
        let (s, c) = (sin(self.yaw), cos(self.yaw));
        let mut way = vec3(s, 0.0, -c).scale(wish.advance).add(vec3(c, 0.0, s).scale(wish.strafe));
        if way.length() > 1.0 {
            way = way.unit();
        }
        let idle = way.length() < 0.01;
        let speed = if wish.sneak {
            SNEAK
        } else if self.slowed() {
            WADE
        } else {
            RUN
        };
        let force = if self.grounded {
            if idle { BRAKE } else { GAIN }
        } else if idle {
            DRAG
        } else {
            STEER
        };
        let change = way.scale(speed).sub(self.drift);
        let most = dt * force;
        self.drift = self.drift.add(if change.length() <= most { change } else { change.unit().scale(most) });
        way
    }

    /// Climbs a ladder. He gets on it by walking into its foot or over its upper end, and stays on it until
    /// he reaches one of them. Returns whether he is on one.
    fn climb(&mut self, place: &Place, wish: Wish, way: Vec3, dt: f32) -> bool {
        for foot in &place.ladders {
            let d = self.feet.sub(*foot);
            if magnitude(d.x) > 0.52 || magnitude(d.z) > 0.91 || d.y < -0.08 || d.y > LADDER + 0.09 {
                continue;
            }
            if self.ladder == 0.0 {
                let below = d.y < 0.32 && magnitude(d.z) < 0.64 && way.z < -0.25;
                let above = d.y > LADDER - 0.26 && way.z > 0.25;
                if wish.advance == 0.0 || (!below && !above) {
                    continue;
                }
                self.ladder = sign(wish.advance) * if above { -1.0 } else { 1.0 };
            }
            let climb = sign(wish.advance) * self.ladder;
            self.feet.z = foot.z + 0.10;
            self.feet.y = between(self.feet.y + climb * dt * CLIMB, foot.y, foot.y + LADDER);
            if climb > 0.0 && self.feet.y >= foot.y + LADDER - 0.01 {
                self.feet.z = foot.z - 0.79;
                self.ladder = 0.0;
            }
            if climb < 0.0 && self.feet.y <= foot.y + 0.02 {
                self.feet.z = foot.z + 0.92;
                self.ladder = 0.0;
            }
            self.rise = 0.0;
            self.drift = vec3(0.0, 0.0, 0.0);
            self.grounded = true;
            self.airborne = false;
            return true;
        }
        self.ladder = 0.0;
        false
    }

    /// Moves along one axis unless something is in the way. Returns whether he could.
    fn slide(&mut self, near: &[Obstacle], by: Vec3) -> bool {
        let mut next = self.feet.add(by);
        let mut top = next.y;
        for it in near {
            if inside(next, it) {
                top = high(top, it.hi.y);
            }
        }
        if top > next.y && (!self.grounded || top - next.y > STEP) {
            return false;
        }
        next.y = top;
        for it in near {
            if inside(next, it) {
                return false;
            }
        }
        self.feet = next;
        true
    }

    /// Jumps, falls and lands. He has already gone up or down some steps.
    fn rise_and_fall(&mut self, near: &[Obstacle], jump: bool, stepped: f32, dt: f32) {
        let stood = self.grounded;
        self.eager = if jump { JUMP_MEMORY } else { high(0.0, self.eager - dt) };
        self.adrift = if stood { 0.0 } else { self.adrift + dt };
        let jumps = self.eager > 0.0 && (stood || (!self.airborne && self.adrift < EDGE_GRACE));
        if jumps {
            self.rise = if self.slowed() { WET_JUMP } else { JUMP };
            self.airborne = true;
            self.leapt = true;
            self.eager = 0.0;
        }
        self.rise = high(self.rise - GRAVITY * dt, -LONGEST_FALL);
        let mut y = self.fly(near, self.feet.y + self.rise * dt);
        let mut stepped = stepped;
        // Walking off a low edge keeps the feet on the ground instead of starting a fall.
        if stood && !jumps && !self.grounded && self.rise <= 0.0 {
            if let Some(floor) = self.floor(near) {
                stepped += floor - self.feet.y;
                y = floor;
                self.grounded = true;
            }
        }
        // Only the steps are eased. The fall and the body are where they are.
        let lag = between((self.lag - stepped) * exp(-dt * 13.0), -0.55, 0.55);
        self.lag = if magnitude(lag) < 0.0001 { 0.0 } else { lag };
        self.feet.y = y;
        if self.grounded {
            if !stood {
                self.landing = high(self.landing, -self.rise);
            }
            self.rise = 0.0;
            self.airborne = false;
        }
    }

    /// Where his feet get to on the way to another height, on which he may land on something or bump his
    /// head.
    fn fly(&mut self, near: &[Obstacle], to: f32) -> f32 {
        let mut y = to;
        self.grounded = false;
        for it in near {
            if !over(self.feet, it) {
                continue;
            }
            if self.rise <= 0.0 && self.feet.y >= it.hi.y - TOLERANCE && y <= it.hi.y + TOLERANCE {
                y = it.hi.y;
                self.grounded = true;
            } else if self.rise > 0.0 && self.feet.y + HEIGHT <= it.lo.y + TOLERANCE && y + HEIGHT >= it.lo.y {
                y = it.lo.y - HEIGHT;
                self.rise = 0.0;
            }
        }
        y
    }

    /// The highest floor no more than a step below him.
    fn floor(&self, near: &[Obstacle]) -> Option<f32> {
        let mut best = self.feet.y - STEP - TOLERANCE;
        let mut found = None;
        for it in near {
            if over(self.feet, it) && it.hi.y <= self.feet.y + TOLERANCE && it.hi.y >= best {
                best = it.hi.y;
                found = Some(best);
            }
        }
        found
    }
}
