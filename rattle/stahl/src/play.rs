//! What a tick does to a game, in the order in which it happens: machines, enemies or bots, everything that
//! flies or slides, what the player picks up, and the doors.

use crate::arms::{GUNS, weapon};
use crate::enemies::{Heard, Placement};
use crate::geometry::{Vec3, between, flat, high, low, magnitude, vec3};
use crate::machines::risen;
use crate::model::stage;
use crate::place::Place;
use crate::session::{Effect, Orders, Report, Session, Status, Terms, effect, message};
use crate::walker::{Walker, Wish};

const MESSAGE: f32 = 3.5; // The seconds for which a message stands.
const FADING: f32 = 1.8; // Those in which the picture goes dark.
const SPARE_SHELL: f32 = 2.5; // Those until somebody without a round finds one.
const POUR_RATE: f32 = 0.65;
const PUMP_CYCLE: f32 = 22.0; // Seconds.
const GATE_SHUTS: f32 = 3.5; // Those before the pump stops in which the gate comes up.

const OPEN_WITHIN: f32 = 3.4; // Metres from which a door opens, and those from which it stays open.
const STAY_WITHIN: f32 = 4.6;
const OPEN_RATE: f32 = 1.36; // Of the whole way in a second.
const CLOSE_RATE: f32 = 1.04;
const STOREY: f32 = 3.0; // A door ignores whoever is on a deck above it.
const PORTAL: f32 = 2.0; // Metres.

pub const CHEST: Vec3 = vec3(0.0, 0.9, 0.0);
const BURN: f32 = 12.0; // The damage of hot metal and of a rotor,
const BURN_EVERY: f32 = 0.3; // and the seconds until the next one.
const SPIKE_EVERY: f32 = 0.6;

/// How far the water has gone down so many seconds before the pump stops.
pub fn drained(pumping: f32) -> f32 {
    between(low((PUMP_CYCLE - pumping) / 2.0, pumping / GATE_SHUTS), 0.0, 1.0)
}

/// A game while a request is carried out.
pub struct Play<'a> {
    pub place: &'a mut Place,
    pub now: &'a mut Session,
    pub status: Status,
    pub terms: Terms,
    pub done: Report,
}

impl<'a> Play<'a> {
    pub fn new(place: &'a mut Place, now: &'a mut Session, status: Status, orders: Orders) -> Play<'a> {
        let terms = Terms::new(orders, &now.run);
        let mut play = Play { place, now, status, terms, done: Report::new() };
        play.arrange();
        play
    }

    /// Puts everything that moves where this game has it.
    fn arrange(&mut self) {
        if self.place.guest != self.now.id {
            self.place.guest = self.now.id;
            self.place.navigator.abandon();
            self.place.bodies = self.now.bodies.clone();
        }
        for i in 0..self.now.doors.len() {
            self.place.raise_door(i, risen(self.now.doors[i].part));
        }
        for i in 0..self.now.rides.len() {
            self.place.move_lift(i, self.now.rides[i]);
        }
        self.place.drain(drained(self.status.pumping));
        self.place.pour(self.status.pouring);
    }

    pub fn feet(&self) -> Vec3 {
        match self.status.feet {
            Some(feet) => feet,
            None => vec3(0.0, 0.0, 0.0),
        }
    }

    /// The level that the player is on.
    pub fn level(&self) -> usize {
        self.place.sectors[self.place.room_at(self.feet())].level
    }

    pub fn in_match(&self) -> bool {
        self.now.arena.is_some()
    }

    /// Whether the player has something else to do than to get to the portal.
    pub fn busy(&self) -> bool {
        self.in_match() || self.terms.waves || self.terms.mission
    }

    // What the game shows.

    pub fn show(&mut self, kind: u32, at: Vec3, way: Vec3, value: f32) {
        self.done.effects.push(Effect { kind, at, way, value });
    }

    pub fn flash(&mut self, at: Vec3, colour: Vec3, seconds: f32) {
        self.show(effect::FLASH, at, colour, seconds);
    }

    pub fn sound(&mut self, noise: u32, at: Vec3) {
        self.done.heard.push(Heard { noise, at, voice: 0 });
    }

    pub fn tell(&mut self, message: u32, detail: usize) {
        self.done.message = Some((message, detail as u32));
        self.status.message = MESSAGE;
    }

    /// Notes how something is drawn from now on, if that is new.
    pub fn draw(&mut self, group: usize, number: usize, placement: Placement) {
        let placement = Some(placement);
        if self.now.drawn.placements[group][number] != placement {
            self.now.drawn.placements[group][number] = placement;
            self.done.drawn.push((group, number));
        }
    }

    // A tick.

    pub fn tick(&mut self, feet: Vec3, dt: f32) {
        self.run_machines(feet, dt);
        self.now.pace = match self.status.feet {
            Some(before) if dt > 0.0 => feet.sub(before).scale(1.0 / dt),
            _ => vec3(0.0, 0.0, 0.0),
        };
        self.status.feet = Some(feet);
        self.incubate(feet, dt);
        if !self.busy() && !self.now.briefed {
            self.now.briefed = true;
            let level = self.level();
            self.tell(message::BRIEFING, level);
        }
        self.status.message = high(0.0, self.status.message - dt);
        if self.status.complete || self.status.dead {
            self.status.fade = low(1.0, self.status.fade + dt / FADING);
        }
        self.put_away();
        if !self.status.complete && (!self.status.dead || self.in_match()) {
            self.live(feet, dt);
        }
        self.move_doors(feet, dt);
    }

    fn run_machines(&mut self, feet: Vec3, dt: f32) {
        if self.status.pouring > 0.0 && self.status.pouring < 1.0 {
            self.status.pouring = low(1.0, self.status.pouring + dt * POUR_RATE);
            self.place.pour(self.status.pouring);
        }
        let gate = match self.place.gate {
            Some(gate) if self.status.pumping > 0.0 && !self.in_match() => gate.closed,
            _ => return,
        };
        // The gate waits for somebody who stands under it.
        let blocked = feet.x >= gate.lo.x - 0.45
            && feet.x <= gate.hi.x + 0.45
            && feet.z >= gate.lo.z - 0.45
            && feet.z <= gate.hi.z + 0.45
            && feet.y < gate.hi.y
            && feet.y + 1.8 > gate.lo.y;
        let left = self.status.pumping;
        if !blocked || left > GATE_SHUTS {
            self.status.pumping = high(if blocked { GATE_SHUTS } else { 0.0 }, left - dt);
        }
        self.place.drain(drained(self.status.pumping));
    }

    /// Changes an empty weapon for the strongest of the weaker ones that has rounds, or failing that for the
    /// weakest of the stronger ones.
    fn put_away(&mut self) {
        let held = self.status.kit.weapon;
        if self.status.kit.ready(held) {
            return;
        }
        self.done.raised = true;
        self.status.kit.weapon = weapon::AXE;
        for step in 1..weapon::COUNT {
            let next = if step < held { held - step } else { step + 1 };
            if next >= weapon::COUNT {
                return;
            }
            if self.status.kit.ready(next) {
                self.status.kit.weapon = next;
                return;
            }
        }
    }

    /// Nobody is left without a single round: shells turn up one by one.
    fn find_shells(&mut self, dt: f32) {
        let kit = &mut self.status.kit;
        let mut armed = false;
        for weapon in 0..weapon::COUNT {
            armed = armed || (GUNS[weapon].rounds > 0 && kit.ready(weapon));
        }
        self.now.helpless = if armed { 0.0 } else { self.now.helpless + dt };
        if self.now.helpless >= SPARE_SHELL {
            if kit.owned[weapon::SHOTGUN] {
                kit.rounds[GUNS[weapon::SHOTGUN].ammo] += 1;
            }
            self.now.helpless = 0.0;
        }
    }

    /// Everything that stands still after the mission.
    fn live(&mut self, feet: Vec3, dt: f32) {
        self.status.elapsed += dt;
        for i in 0..self.now.rides.len() {
            let ride = self.now.rides[i].next(&self.place.lifts[i], self.status.elapsed);
            self.now.rides[i] = ride;
            self.place.move_lift(i, ride);
        }
        self.status.protection = high(0.0, self.status.protection - dt);
        self.find_shells(dt);
        self.now.spin = (self.now.spin + dt) % 2000.0;
        if self.in_match() {
            self.compete(feet, dt);
        } else {
            self.skirmish(feet, dt);
        }
        self.fly(dt);
        self.set_off();
        self.push_things(feet, dt);
        if !self.in_match() {
            self.collect(feet);
        }
        self.burn(feet, dt);
        self.leave(feet);
    }

    // The player.

    pub fn hurt(&mut self, damage: f32, from: Option<Vec3>) {
        if self.status.dead || self.status.protection > 0.0 || damage <= 0.0 {
            return;
        }
        let damage = damage * self.terms.pain;
        self.show(effect::BLOOD, self.feet().add(CHEST), vec3(0.0, 0.6, 0.0), 0.0);
        self.status.kit.suffer(damage);
        self.status.dead = self.status.kit.health <= 0.0;
        self.done.damage += damage;
        if from.is_some() {
            self.done.from = from;
        }
    }

    /// Hot metal burns whoever stands in it, and the arms of a rotor hit whoever is in their way.
    fn burn(&mut self, feet: Vec3, dt: f32) {
        self.now.scald = high(0.0, self.now.scald - dt);
        if self.now.scald > 0.0 {
            return;
        }
        if let Some(it) = self.place.casting {
            let bed = it.0.channel;
            if self.status.pouring > 0.38
                && feet.x > bed.lo.x
                && feet.x < bed.hi.x
                && feet.z > bed.lo.z
                && feet.z < bed.hi.z
                && feet.y < bed.hi.y
            {
                self.hurt(BURN, None);
                self.done.scalded = true;
                self.now.scald = BURN_EVERY;
                return;
            }
        }
        let room = self.place.room_at(feet);
        for i in 0..self.place.rotors.len() {
            let rotor = self.place.rotors[i];
            if rotor.room == room && rotor.touches(feet, self.status.elapsed) {
                self.hurt(BURN, Some(rotor.hub));
                self.now.scald = SPIKE_EVERY;
                return;
            }
        }
    }

    /// Lets him take a step after a tick, unless he has fallen or just appeared somewhere else, or everything
    /// stands still. Explosions have thrown him.
    pub fn walk(&mut self, body: &mut Walker, wish: Wish, dt: f32) {
        let halts = match &self.now.run {
            Some(run) => run.halts(),
            None => false,
        };
        if self.done.started || halts {
            return;
        }
        body.shove(self.now.shove);
        if !self.status.dead {
            body.walk(self.place, wish, dt);
        }
    }

    // The portal and the doors.

    fn has_key(&self, level: usize) -> bool {
        (self.status.keys >> level as u32) & 1 == 1
    }

    /// Whether the portal of a level is open: with its key and without its guards.
    fn unlocked(&self, level: usize) -> bool {
        self.has_key(level) && self.count(level).guards == 0
    }

    pub fn portal_ready(&self, level: usize) -> bool {
        !self.busy() && (level != stage::FOUNDRY || self.status.pouring >= 1.0) && self.unlocked(level)
    }

    /// Lets the player step into the portal, or tells him what he still has to do.
    fn leave(&mut self, feet: Vec3) {
        let level = self.level();
        let way = feet.sub(self.place.goals[level]);
        if self.busy() || self.status.dead || flat(way) >= PORTAL || magnitude(way.y) >= 1.5 {
            return;
        }
        if self.portal_ready(level) {
            self.status.complete = true;
        } else if self.status.message <= 0.0 {
            let dry = level == stage::FOUNDRY && self.place.casting.is_some() && self.status.pouring == 0.0;
            if dry && self.unlocked(level) {
                self.tell(message::START_POUR, 0);
            } else {
                self.tell(if self.has_key(level) { message::GUARDS } else { message::FIND_KEY }, 0);
            }
        }
    }

    pub fn locked(&self, door: usize) -> bool {
        if self.in_match() {
            return false;
        }
        for level in 0..self.place.locks.len() {
            if self.place.locks[level] == door && !self.has_key(level) {
                return true;
            }
        }
        false
    }

    /// Doors open for the player and for an enemy on the hunt, unless they are locked.
    fn move_doors(&mut self, feet: Vec3, dt: f32) {
        let level = self.level();
        for i in 0..self.now.doors.len() {
            let (door, mut leaf) = (self.place.doors[i], self.now.doors[i]);
            if self.place.sectors[door.a].level != level && !leaf.opening && leaf.part == 0.0 {
                continue;
            }
            let within = if leaf.opening { STAY_WITHIN } else { OPEN_WITHIN };
            let near = magnitude(feet.y - door.base) < STOREY && door.distance(feet) < within;
            let locked = self.locked(i);
            if near && locked && !leaf.opening && self.status.message <= 0.0 {
                self.tell(message::LOCKED, level);
                self.done.refused = Some(i);
            }
            leaf.opening = if self.terms.waves {
                false
            } else if self.in_match() {
                self.place.open[door.a] && self.place.open[door.b]
            } else {
                !locked && (near || self.hunted(&door, within))
            };
            let rate = if leaf.opening { OPEN_RATE } else { -CLOSE_RATE };
            leaf.part = between(leaf.part + rate * dt, 0.0, 1.0);
            self.now.doors[i] = leaf;
            self.place.raise_door(i, risen(leaf.part));
        }
    }
}
