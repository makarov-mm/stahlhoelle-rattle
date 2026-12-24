//! What moves in a level without being pushed: doors, lifts, the gate and the barrier of two machines, and
//! the arms of the spiked rotors.

use crate::battle::standing;
use crate::canvas::{Lift, Rotor};
use crate::enemies::Placement;
use crate::geometry::{DOOR_HEIGHT, Vec3, between, high, low, magnitude};
use crate::place::Place;

const DOOR_TRAVEL: f32 = 3.82; // Metres that a panel rises.
const LIFT_CYCLE: f32 = 12.0; // Seconds.
const LIFT_TRAVEL: f32 = 2.95;
const LIFT_HALF_WIDTH: f32 = 1.4;
const LIFT_THICKNESS: f32 = 0.2;
const GATE_TRAVEL: f32 = 3.3;
const BARRIER_TRAVEL: f32 = 1.88;
const TURN_RATE: f32 = 1.55; // Of a rotor, in radians a second.

/// The way that something has gone after a part of the time, if it starts and stops gently.
fn ease(part: f32) -> f32 {
    part * part * (3.0 - 2.0 * part)
}

/// How far a door's panel has risen when it is open to some part.
pub fn risen(part: f32) -> f32 {
    DOOR_TRAVEL * ease(part)
}

/// How far a lift has gone up or along X, and how far of that in the last tick.
#[derive(Clone, Copy)]
pub struct Ride {
    pub up: f32,
    pub along: f32,
    pub rise: f32,
    pub drift: f32,
}

impl Ride {
    pub fn start() -> Ride {
        Ride { up: 0.0, along: 0.0, rise: 0.0, drift: 0.0 }
    }

    /// Goes on to where a lift is after some seconds of play. It waits at both ends.
    pub fn next(self, lift: &Lift, elapsed: f32) -> Ride {
        let cycle = elapsed % LIFT_CYCLE;
        let part = if cycle < 6.0 { cycle / 3.0 } else { (9.0 - cycle) / 3.0 };
        let way = ease(between(part, 0.0, 1.0));
        let up = if lift.slide != 0.0 { 0.0 } else { LIFT_TRAVEL * way };
        let along = lift.slide * way;
        Ride { up, along, rise: up - self.up, drift: along - self.along }
    }
}

impl Rotor {
    fn pose(&self, elapsed: f32) -> Placement {
        standing(self.hub, self.phase + elapsed * TURN_RATE)
    }

    /// Whether one of the four arms hits somebody.
    pub fn touches(&self, feet: Vec3, elapsed: f32) -> bool {
        if feet.y > self.hub.y + 0.22 || feet.y + 1.6 < self.hub.y - 0.22 {
            return false;
        }
        let (pose, way) = (self.pose(elapsed), feet.sub(self.hub));
        let (x, z) = (magnitude(way.dot(pose.x)), magnitude(way.dot(pose.z)));
        low(x, z) <= 0.44 && high(x, z) < 2.73
    }
}

impl Place {
    pub fn raise_door(&mut self, door: usize, lift: f32) {
        let foot = self.doors[door].base + lift;
        let panel = &mut self.obstacles[self.panels[door]];
        panel.lo.y = foot;
        panel.hi.y = foot + DOOR_HEIGHT;
    }

    pub fn move_lift(&mut self, number: usize, ride: Ride) {
        let lift = &self.lifts[number];
        let platform = &mut self.obstacles[lift.obstacle];
        platform.lo.x = lift.start + ride.along - LIFT_HALF_WIDTH;
        platform.hi.x = lift.start + ride.along + LIFT_HALF_WIDTH;
        platform.lo.y = lift.base + ride.up;
        platform.hi.y = platform.lo.y + LIFT_THICKNESS;
        self.rides[number] = ride;
    }

    /// Lets the water out of the pump hall's race and opens the gate in there, both to some part.
    pub fn drain(&mut self, part: f32) {
        if let Some(gate) = self.gate {
            let sunk = part * GATE_TRAVEL;
            let it = &mut self.obstacles[gate.barrier.obstacle];
            it.lo.y = gate.closed.lo.y - sunk;
            it.hi.y = gate.closed.hi.y - sunk;
            let base = self.sectors[gate.barrier.room].base;
            for i in 0..self.pools.len() {
                if self.pools[i].0 == gate.barrier.room {
                    self.pools[i].1.centre.y = base - 0.35 - part;
                }
            }
        }
    }

    /// Closes the way over the casting bed to some part.
    pub fn pour(&mut self, part: f32) {
        if let Some(it) = self.casting {
            let (barrier, closed) = (it.1.barrier, it.1.closed);
            self.obstacles[barrier.obstacle].lo.y = closed.lo.y + BARRIER_TRAVEL * part;
            self.obstacles[barrier.obstacle].hi.y = closed.hi.y + BARRIER_TRAVEL * part;
        }
    }
}
