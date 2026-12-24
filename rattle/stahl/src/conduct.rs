//! How an enemy walks its beat, hunts the player and attacks him.

use crate::battle::{Battle, CHEST, GRAVITY, Moment, face};
use crate::breeds::{PICTURES, act, key_at, picture_at};
use crate::enemies::{Shot, Way, mode, noise};
use crate::geometry::{Vec3, cos, flat, high, low, magnitude, sin, vec3};
use crate::model::kind;
use crate::navigation::{CELL, STEP};

const PAUSE: f32 = 3.0; // Seconds at either end of a beat.
const PERSONAL_SPACE: f32 = 0.75; // Nobody walks into the player.
const AIM: f32 = 0.2; // Radians off target at which a guard opens fire.
const ENGAGE: f32 = 16.0; // A guard fires within this distance,
const HOLD: f32 = 8.0; // stops closing in at this one,
const YIELD: f32 = 3.8; // and steps back at this one.
const BITE: f32 = 1.35;
const REACH_UP: f32 = 1.2;
const SHOT_LIFE: f32 = 3.0; // Seconds.
const REPLAN: f32 = 0.4; // Seconds between two looks for a way.
const CLIMB_RATE: f32 = 4.0; // Over steps, in metres a second.
const ELBOW_ROOM: f32 = 0.08;

/// A step towards a goal.
#[derive(Clone, Copy)]
pub struct Stride {
    pub goal: Vec3,
    pub speed: f32,
    /// Whether to keep looking at the player.
    pub facing: bool,
    /// Whether to look for a way around whatever stands there.
    pub steering: bool,
}

/// Whether a step brings somebody too close to somebody else.
fn closing(from: Vec3, next: Vec3, other: Vec3, spacing: f32) -> bool {
    let gap = flat(next.sub(other));
    gap < spacing && gap < flat(from.sub(other))
}

fn sign(a: f32) -> f32 {
    if a < 0.0 { -1.0 } else { 1.0 }
}

impl Battle<'_> {
    // Steps.

    /// Whether an enemy can move to a place, with nothing and nobody in the way.
    pub fn free(&self, k: usize, next: Vec3, player: Vec3) -> bool {
        let from = self.now.enemies[k].position;
        let build = self.breed(k).build;
        if self.spawn(k).kind != kind::ROTFISH && !self.place.walkable(from, next, 0.0) {
            return false;
        }
        // The grid assumes open doors and a slim walker, so test the actual body.
        if self.place.touches(next, build.half, build.height) {
            return false;
        }
        let space = high(PERSONAL_SPACE, build.half + 0.3);
        if magnitude(player.y - next.y) < build.height && closing(from, next, player, space) {
            return false;
        }
        for j in 0..self.now.enemies.len() {
            let other = &self.now.enemies[j];
            if j != k && other.stands() && magnitude(other.position.y - next.y) < 1.5 {
                let space = build.half + self.breed(j).build.half + ELBOW_ROOM;
                if closing(from, next, other.position, space) {
                    return false;
                }
            }
        }
        true
    }

    /// Takes a step in a direction, if that is possible.
    fn tread(&mut self, k: usize, direction: Vec3, length: f32, goal: Vec3, t: Moment) -> bool {
        let mut next = self.now.enemies[k].position.add(direction.scale(length));
        let floor = if self.spawn(k).kind == kind::ROTFISH { goal.y } else { self.place.ground(next) };
        let (rise, most) = (floor - next.y, CLIMB_RATE * t.dt);
        next.y += if rise < -most {
            -most
        } else if most < rise {
            most
        } else {
            rise
        };
        if !self.free(k, next, t.player) {
            next = match self.mount(k, next, direction, t) {
                Some(higher) => higher,
                None => return false,
            };
        }
        self.now.enemies[k].position = next;
        true
    }

    /// On the way upstairs, a body touches the next stair before the feet are there. Then it takes the step
    /// without sinking, or rises where it is until it can do that.
    fn mount(&self, k: usize, next: Vec3, direction: Vec3, t: Moment) -> Option<Vec3> {
        let (from, build) = (self.now.enemies[k].position, self.breed(k).build);
        if self.spawn(k).kind == kind::ROTFISH || !self.place.touches(next, build.half, build.height) {
            return None;
        }
        let level = vec3(next.x, from.y, next.z);
        if next.y < from.y && self.free(k, level, t.player) {
            return Some(level);
        }
        let stair = self.place.ground(next.add(direction.scale(build.half + 0.5 * CELL)));
        let top = vec3(next.x, low(stair, self.place.ground(next) + STEP), next.z);
        if from.y < top.y && self.free(k, top, t.player) {
            Some(from.plus(0.0, CLIMB_RATE * t.dt, 0.0))
        } else {
            None
        }
    }

    /// Moves towards a goal unless the player or another enemy is in the way. Returns whether it has
    /// moved.
    pub fn advance(&mut self, k: usize, stride: Stride, t: Moment) -> bool {
        let delta = stride.goal.sub(self.now.enemies[k].position);
        let distance = flat(delta);
        if distance < 0.015 || t.dt <= 0.0 {
            return false;
        }
        if !stride.facing && face(&mut self.now.enemies[k].yaw, delta, t.dt) > 0.6 {
            return false;
        }
        let forward = vec3(delta.x / distance, 0.0, delta.z / distance);
        let length = low(distance, stride.speed * t.dt);
        if self.tread(k, forward, length, stride.goal, t) {
            return true;
        }
        stride.steering && self.sidle(k, forward, length, stride.goal, t)
    }

    /// Slides along what is in the way, or else passes it on one side.
    fn sidle(&mut self, k: usize, forward: Vec3, length: f32, goal: Vec3, t: Moment) -> bool {
        if magnitude(forward.x) > 0.05 && magnitude(forward.z) > 0.05 {
            let (x, z) = (vec3(sign(forward.x), 0.0, 0.0), vec3(0.0, 0.0, sign(forward.z)));
            let (first, second) = if magnitude(forward.x) >= magnitude(forward.z) { (x, z) } else { (z, x) };
            if self.tread(k, first, length, goal, t) || self.tread(k, second, length, goal, t) {
                return true;
            }
        }
        let side = vec3(-forward.z, 0.0, forward.x);
        let hand = if self.ids[k] % 2 == 1 { 1.0 } else { -1.0 };
        for lateral in [hand, -hand] {
            let past = forward.scale(0.42).add(side.scale(0.9075 * lateral));
            if self.tread(k, past, length, goal, t) || self.tread(k, side.scale(lateral), length, goal, t) {
                return true;
            }
        }
        false
    }

    /// Shows an enemy that has just stood or moved.
    fn stepped(&mut self, k: usize, moving: bool, gait: usize) {
        let enemy = &mut self.now.enemies[k];
        if moving != enemy.moving {
            enemy.clock = 0.0;
        }
        enemy.moving = moving;
        self.show(k, if moving { gait } else { act::STAND });
    }

    // On duty.

    /// Walks its beat or stands at the end of it.
    pub fn duty(&mut self, k: usize, t: Moment) {
        let spawn = self.spawn(k);
        let enemy = &mut self.now.enemies[k];
        enemy.rest = high(0.0, enemy.rest - t.dt);
        let mut moving = false;
        if !spawn.waits() && enemy.rest <= 0.0 {
            let goal = if enemy.outbound { spawn.beat } else { spawn.post };
            let speed = self.breed(k).manner.walk;
            moving = self.advance(k, Stride { goal, speed, facing: false, steering: false }, t);
            let enemy = &mut self.now.enemies[k];
            if flat(goal.sub(enemy.position)) < 0.02 {
                enemy.outbound = !enemy.outbound;
                enemy.rest = PAUSE;
            }
        }
        self.stepped(k, moving, act::WALK);
    }

    // On the hunt.

    /// Closes in along the shortest way and attacks when it can.
    pub fn hunt(&mut self, k: usize, sees: bool, t: Moment) {
        let manner = self.breed(k).manner;
        let enemy = &mut self.now.enemies[k];
        let line = t.player.sub(enemy.position);
        let range = flat(line);
        enemy.cooldown = high(0.0, enemy.cooldown - t.dt);
        let bites = manner.bites();
        let near = if bites { range < BITE && magnitude(line.y) < REACH_UP } else { range < ENGAGE };
        let in_reach = sees && near;
        if in_reach && enemy.cooldown <= 0.0 && face(&mut enemy.yaw, line, t.dt) < AIM {
            enemy.mode = mode::ATTACK;
            enemy.clock = 0.0;
            enemy.strikes = 0;
            return;
        }
        if self.spawn(k).kind == kind::ROTFISH {
            self.swim(k, t);
            return;
        }
        let mut moving = false;
        if !bites && sees && range < HOLD && manner.run > 0.0 {
            moving = self.circle(k, line, range, t);
        } else if manner.run > 0.0 && (!bites || !in_reach) {
            moving = self.chase(k, sees, t);
        } else {
            face(&mut self.now.enemies[k].yaw, line, t.dt);
        }
        self.stepped(k, moving, act::RUN);
    }

    /// Patrols the flooded channel. A fish never pursues somebody onto the deck.
    fn swim(&mut self, k: usize, t: Moment) {
        let (spawn, breed) = (self.spawn(k), self.breed(k));
        let water = self.place.water(self.place.homes[self.ids[k]]);
        let c = water.centre;
        let wet = magnitude(t.player.x - c.x) < water.x && magnitude(t.player.z - c.z) < water.z;
        let enemy = &mut self.now.enemies[k];
        let mut goal = t.player;
        if !wet {
            goal = if enemy.outbound { spawn.beat } else { spawn.post };
            if flat(enemy.position.sub(goal)) < 0.2 {
                enemy.outbound = !enemy.outbound;
            }
        }
        let bank = |at: f32, middle: f32, half: f32| {
            let (lo, hi) = (middle - half + 0.45, middle + half - 0.45);
            if at < lo {
                lo
            } else if hi < at {
                hi
            } else {
                at
            }
        };
        let goal = vec3(bank(goal.x, c.x, water.x), spawn.post.y, bank(goal.z, c.z, water.z));
        let stride = Stride { goal, speed: breed.manner.run, facing: false, steering: false };
        let act = if self.advance(k, stride, t) { act::RUN } else { act::STAND };
        self.now.enemies[k].picture = breed.picture(act, self.now.enemies[k].clock);
    }

    /// Keeps aiming while it yields ground, or changes the angle between two volleys.
    fn circle(&mut self, k: usize, line: Vec3, range: f32, t: Moment) -> bool {
        let manner = self.breed(k).manner;
        let enemy = &mut self.now.enemies[k];
        face(&mut enemy.yaw, line, t.dt);
        if range >= YIELD && enemy.cooldown <= manner.pause * 0.35 {
            return false;
        }
        let radial = vec3(line.x, 0.0, line.z).unit();
        let side = vec3(-radial.z, 0.0, radial.x);
        let hand = if enemy.outbound { 1.0 } else { -1.0 };
        let retreat = if range < YIELD { radial.scale(-0.9) } else { vec3(0.0, 0.0, 0.0) };
        for sign in [hand, -hand] {
            let direction = retreat.add(side.scale(sign)).unit();
            let goal = self.now.enemies[k].position.add(direction);
            if self.advance(k, Stride { goal, speed: manner.run * 0.78, facing: true, steering: false }, t) {
                self.now.enemies[k].outbound = sign > 0.0;
                return true;
            }
        }
        false
    }

    fn chase(&mut self, k: usize, sees: bool, t: Moment) -> bool {
        let space = self.breed(k).build.half + ELBOW_ROOM;
        self.now.enemies[k].replan -= t.dt;
        if self.now.enemies[k].replan <= 0.0 {
            self.plan(k, sees, space, t.player);
        }
        let enemy = &mut self.now.enemies[k];
        let mut done = 0;
        while done < enemy.way.len() && reached(enemy.position, enemy.way.point(done)) {
            done += 1;
        }
        enemy.way.pass(done);
        if enemy.way.is_empty() {
            return false;
        }
        // Cut the corners that can be cut.
        let mut ahead = 0;
        for i in 1..enemy.way.len() {
            if i < 8 && self.place.walkable(enemy.position, enemy.way.point(i), space) {
                ahead = i;
            }
        }
        enemy.way.pass(ahead);
        let goal = enemy.way.point(0);
        let speed = self.breed(k).manner.run * if self.enraged(k) { 1.4 } else { 1.0 };
        self.advance(k, Stride { goal, speed, facing: false, steering: true }, t)
    }

    /// Looks for a way to the player, unless the present one still leads there. That can take some ticks, in
    /// which the enemy keeps to the old way.
    fn plan(&mut self, k: usize, sees: bool, space: f32, player: Vec3) {
        let (id, at) = (self.ids[k], self.now.enemies[k].position);
        if sees && self.place.walkable(at, player, space) {
            self.now.enemies[k].way = Way::new(vec![player]);
        } else if !self.leads(k, space, player) {
            match self.place.navigator.seek(id, at, player, space) {
                Some(way) => self.now.enemies[k].way = Way::new(way),
                None => return,
            }
        }
        let wait = if self.now.enemies[k].way.is_empty() { 2.5 } else { REPLAN };
        self.now.enemies[k].replan = wait + 0.07 * (id % 8) as f32;
    }

    fn leads(&self, k: usize, space: f32, player: Vec3) -> bool {
        let enemy = &self.now.enemies[k];
        if enemy.way.len() <= 1 {
            return false;
        }
        let end = enemy.way.point(enemy.way.len() - 1);
        flat(end.sub(player)) <= 0.9
            && magnitude(end.y - player.y) <= 0.55
            && self.place.walkable(enemy.position, enemy.way.point(0), space)
    }

    /// Steps aside after a moment, while it keeps looking at the player.
    pub fn evade(&mut self, k: usize, t: Moment) {
        let enemy = &mut self.now.enemies[k];
        let line = t.player.sub(enemy.position);
        face(&mut enemy.yaw, line, t.dt);
        let ready = enemy.clock >= 0.12;
        let mut moving = false;
        if ready && !enemy.way.is_empty() {
            let goal = enemy.way.point(0);
            let speed = self.breed(k).manner.run * 1.2;
            moving = self.advance(k, Stride { goal, speed, facing: true, steering: false }, t);
        }
        self.show(k, if moving { act::RUN } else { act::STAND });
        if (ready && !moving) || self.now.enemies[k].clock >= 0.52 {
            self.resume(k);
        }
    }

    // The attack.

    pub fn attack(&mut self, k: usize, t: Moment) {
        let (breed, base, enraged) = (self.breed(k), self.base(k), self.enraged(k));
        let enemy = &mut self.now.enemies[k];
        let line = t.player.sub(enemy.position);
        face(&mut enemy.yaw, line, t.dt);
        let step = key_at(enemy.clock);
        if step >= breed.steps() {
            enemy.mode = mode::HUNT;
            enemy.cooldown = breed.manner.pause * if enraged { 0.45 } else { 1.0 };
            enemy.outbound = !enemy.outbound;
            enemy.clock = 0.0;
            return;
        }
        if enemy.strikes < 2 && step >= breed.manner.release[enemy.strikes as usize] {
            enemy.strikes += 1;
            self.release(k, line, t.player);
        }
        // The pictures between two key frames run on towards the next one.
        let between = picture_at(self.now.enemies[k].clock) % PICTURES;
        self.now.enemies[k].picture = base + breed.first(act::ATTACK) + breed.key(step) * PICTURES + between;
    }

    /// Strikes once.
    fn release(&mut self, k: usize, line: Vec3, player: Vec3) {
        let manner = self.breed(k).manner;
        let at = self.now.enemies[k].position;
        if manner.bites() {
            self.cry(noise::ATTACK, k, at);
            if flat(line) < BITE + 0.25 && magnitude(line.y) < REACH_UP {
                self.events.damage += manner.damage;
                self.events.from = Some(at);
            }
            return;
        }
        for i in 0..self.now.shots.len() {
            if self.now.shots[i].life <= 0.0 {
                let shot = self.loose(k, player);
                self.now.shots[i] = shot;
                self.cry(noise::ATTACK, k, shot.position);
                return;
            }
        }
    }

    /// A bolt straight at the player, or a grenade that comes down at his feet.
    fn loose(&self, k: usize, player: Vec3) -> Shot {
        let (breed, enemy) = (self.breed(k), &self.now.enemies[k]);
        let manner = breed.manner;
        let lift = breed.build.height * 0.66;
        let muzzle = enemy.position.plus(cos(enemy.yaw) * 0.6, lift, sin(enemy.yaw) * 0.6);
        let mut velocity = player.plus(0.0, CHEST, 0.0).sub(muzzle).unit().scale(manner.speed);
        let grenade = manner.lobs();
        if grenade {
            let drop = player.sub(muzzle);
            let time = high(0.3, flat(drop) / manner.speed);
            velocity = vec3(drop.x / time, drop.y / time + 0.5 * GRAVITY * time, drop.z / time);
        }
        let owner = self.spawn(k).kind;
        Shot { position: muzzle, velocity, life: SHOT_LIFE, damage: manner.damage, grenade, owner }
    }
}

fn reached(at: Vec3, point: Vec3) -> bool {
    flat(point.sub(at)) < 0.22 && magnitude(point.y - at.y) < 0.5
}
