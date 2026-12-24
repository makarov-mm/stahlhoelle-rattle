//! Shots of the player and of the bots: what they hit, and what that does to it.

use crate::arms::{Fire, GUNS, weapon};
use crate::battle::Action;
use crate::canvas::Pool;
use crate::contest::{self, Wound};
use crate::enemies::noise;
use crate::geometry::{Vec3, high, magnitude, vec3};
use crate::intake;
use crate::play::Play;
use crate::session::{MISSILES, Missile, effect};

const REACH: f32 = 120.0; // Metres.
const ARM: f32 = 1.8;
const BEAM: f32 = 22.0;
const SPREAD: f32 = 0.035; // Between the barrels of the super shotgun, in radians.
const AT_THE_HIP: f32 = 0.37; // Metres to the right of the eye.
const WATER: f32 = 1.333; // How much more slowly light goes there than in air.
const FLASH: f32 = 0.07; // Seconds.

const ROCKET_SPEED: f32 = 26.0;
const ROCKET_LIFE: f32 = 6.0;
const GRENADE_SPEED: f32 = 15.0;
const GRENADE_FUSE: f32 = 2.5;

const STILL: Vec3 = vec3(0.0, 0.0, 0.0);
const MUZZLE: Vec3 = vec3(22.0, 13.0, 5.0); // Colours of light.
const LIGHTNING: Vec3 = vec3(6.0, 12.0, 26.0);
const IMPACT: Vec3 = vec3(6.0, 4.0, 1.5);
const BLOOD: Vec3 = vec3(16.0, 2.2, 1.4);
const ACID: Vec3 = vec3(4.0, 16.0, 0.65);

/// Where somebody aims from, and the directions of his view.
#[derive(Clone, Copy)]
pub struct Aim {
    pub eye: Vec3,
    pub forward: Vec3,
    pub right: Vec3,
    pub up: Vec3,
}

/// A shot on its way.
#[derive(Clone, Copy)]
pub struct Ray {
    pub from: Vec3,
    pub way: Vec3,
    pub reach: f32,
    pub damage: f32,
    pub shooter: usize,
    /// Whether it can go on from a wall.
    pub bounces: bool,
}

impl Ray {
    /// The same shot when it goes on in another direction from some point.
    fn bent(&self, from: Vec3, way: Vec3, reach: f32) -> Ray {
        Ray { from, way, reach, damage: self.damage, shooter: self.shooter, bounces: false }
    }
}

/// What stops a shot before it meets anybody.
#[derive(Clone, Copy)]
struct Stop {
    distance: f32,
    normal: Vec3,
    /// How far away the first obstacle is.
    wall: f32,
    /// The number of a loose thing, or else of an obstacle.
    thing: Option<usize>,
    obstacle: Option<usize>,
}

/// How far a ray gets before it goes down into some water, if it does.
fn dips(ray: &Ray, water: &Pool) -> Option<f32> {
    let distance = (water.centre.y - ray.from.y) / ray.way.y;
    let point = ray.from.add(ray.way.scale(distance));
    let inside = magnitude(point.x - water.centre.x) < water.x && magnitude(point.z - water.centre.z) < water.z;
    if distance < 0.02 || distance >= ray.reach || !inside { None } else { Some(distance) }
}

impl Play<'_> {
    /// The player pulls the trigger. Returns whether a shot goes off.
    pub fn fire(&mut self, aim: Aim) -> bool {
        let weapon = self.status.kit.weapon;
        if self.status.complete || self.status.dead || !self.status.kit.ready(weapon) {
            return false;
        }
        let gun = GUNS[weapon];
        self.status.kit.rounds[gun.ammo] -= gun.rounds;
        if self.terms.blackout && weapon != weapon::AXE {
            self.now.noise = 0.45;
        }
        self.discharge(aim, weapon, 0);
        true
    }

    /// Lets a shot go off.
    pub fn discharge(&mut self, aim: Aim, weapon: usize, shooter: usize) {
        if weapon != weapon::AXE && self.in_match() {
            let range = if weapon == weapon::NAILGUN { 32.0 } else { 47.0 };
            self.bout(contest::Action::Hear(shooter, aim.eye.sub(vec3(0.0, 1.5, 0.0)), range));
        }
        let gun = GUNS[weapon];
        let (way, right, up) = (aim.forward.unit(), aim.right.unit(), aim.up.unit());
        let aim = Aim { eye: aim.eye, forward: way, right, up };
        let muzzle = aim.eye.add(way.scale(0.8)).add(right.scale(AT_THE_HIP));
        let ray = Ray { from: aim.eye, way, reach: REACH, damage: gun.damage, shooter, bounces: false };
        self.smoke_and_fire(&aim, muzzle, weapon, shooter);
        match gun.fire {
            Fire::Melee => {
                self.shoot(ray.bent(aim.eye, way, ARM));
            }
            Fire::Ray => self.trace(&ray, way, muzzle),
            Fire::TwinRay => {
                for side in [-0.5, 0.5] {
                    self.trace(&ray, way.add(right.scale(side * SPREAD)).unit(), muzzle);
                }
            }
            Fire::Beam => {
                let end = aim.eye.add(way.scale(self.shoot(ray.bent(aim.eye, way, BEAM))));
                if shooter == 0 {
                    self.show(effect::ARC, muzzle.sub(up.scale(0.1)), end, 0.0);
                }
                self.flash(end.sub(way.scale(0.2)), LIGHTNING, 2.0 * FLASH);
            }
            Fire::Grenade | Fire::Rocket => self.launch(&aim, muzzle, weapon, shooter),
        }
    }

    /// What can be seen at the muzzle.
    fn smoke_and_fire(&mut self, aim: &Aim, muzzle: Vec3, weapon: usize, shooter: usize) {
        let gun = GUNS[weapon];
        let (way, right) = (aim.forward, aim.right);
        let light = match gun.fire {
            Fire::Melee => return,
            Fire::Beam => LIGHTNING,
            _ => MUZZLE,
        };
        self.flash(muzzle, light, FLASH);
        if !gun.automatic {
            self.show(effect::SMOKE, muzzle.add(way.scale(0.25)), STILL, 0.07);
        }
        if gun.ammo != 0 || shooter != 0 {
            return;
        }
        // The shells fly out to the right.
        let port = aim.eye.add(way.scale(0.45)).add(right.scale(0.3)).sub(aim.up.scale(0.12));
        let speed = self.now.pace.add(right.scale(1.7)).plus(0.0, 1.9, 0.0).sub(way.scale(0.3));
        for _ in 0..gun.rounds {
            self.show(effect::SHELL, port, speed, 0.0);
        }
    }

    /// A round that leaves a streak.
    fn trace(&mut self, ray: &Ray, way: Vec3, muzzle: Vec3) {
        let mut ray = ray.bent(ray.from, way, REACH);
        ray.bounces = true;
        let far = self.shoot(ray);
        self.show(effect::TRACER, muzzle, ray.from.add(way.scale(far)), 0.0);
    }

    fn launch(&mut self, aim: &Aim, muzzle: Vec3, weapon: usize, shooter: usize) {
        let mut free = MISSILES;
        for i in 0..MISSILES {
            if free == MISSILES && self.now.missiles[i].life <= 0.0 {
                free = i;
            }
        }
        if free == MISSILES {
            return;
        }
        let position = muzzle.sub(aim.up.scale(0.12));
        let grenade = weapon == weapon::GRENADE_LAUNCHER;
        let velocity = if grenade {
            // A little above the line of sight.
            aim.forward.plus(0.0, 0.18, 0.0).unit().scale(GRENADE_SPEED)
        } else {
            // From the muzzle towards what the sight is on.
            let wall = self.place.cast(aim.eye, aim.forward, REACH);
            let far = self.nearest(aim.eye, aim.forward, wall, shooter);
            aim.eye.add(aim.forward.scale(far)).sub(position).unit().scale(ROCKET_SPEED)
        };
        let life = if grenade { GRENADE_FUSE } else { ROCKET_LIFE };
        self.now.missiles[free] = Missile { position, velocity, life, trail: 0.0, grenade, owner: shooter };
    }

    /// How far a ray gets before it meets somebody whom the shooter wants to hit, or `limit`.
    pub fn nearest(&self, origin: Vec3, way: Vec3, limit: f32, shooter: usize) -> f32 {
        let found = if self.in_match() {
            self.first_fighter(origin, way, limit, shooter)
        } else {
            self.first_enemy(origin, way, limit)
        };
        match found {
            Some(found) => found.1,
            None => limit,
        }
    }

    /// Carries out a shot and returns how far it has gone. It wounds somebody, knocks something about or
    /// leaves a mark.
    pub fn shoot(&mut self, ray: Ray) -> f32 {
        // Under water it goes on along the line of sight, which bends there.
        if let Some(entry) = self.surface(&ray) {
            let (x, z) = (ray.way.x / WATER, ray.way.z / WATER);
            let way = vec3(x, -high(0.0, 1.0 - (x * x + z * z)).sqrt(), z);
            let from = ray.from.add(ray.way.scale(entry)).add(way.scale(0.012));
            return entry + self.strike(ray.bent(from, way, ray.reach - entry));
        }
        self.strike(ray)
    }

    /// How far a shot gets before it goes under water, if nothing stops it before that.
    fn surface(&self, ray: &Ray) -> Option<f32> {
        if ray.way.y >= -0.01 {
            return None;
        }
        let mut entry = dips(ray, &intake::CHANNEL);
        for pool in &self.place.pools {
            if let Some(distance) = dips(ray, &pool.1) {
                entry = match entry {
                    Some(other) if other <= distance => Some(other),
                    _ => Some(distance),
                };
            }
        }
        let entry = entry?;
        let stopped = self.place.cast(ray.from, ray.way, entry) < entry
            || self.now.clutter.first(self.place, ray.from, ray.way, entry).is_some()
            || self.nearest(ray.from, ray.way, entry, ray.shooter) < entry;
        if stopped { None } else { Some(entry) }
    }

    /// The first thing or obstacle in the way.
    fn stop(&self, ray: &Ray) -> Stop {
        let far = ray.reach;
        let mut stop = Stop { distance: far, normal: STILL, wall: far, thing: None, obstacle: None };
        if let Some(hit) = self.place.strike(ray.from, ray.way, far) {
            stop.distance = hit.distance;
            stop.wall = hit.distance;
            stop.normal = hit.normal;
            stop.obstacle = Some(hit.obstacle);
        }
        if let Some(mark) = self.now.clutter.first(self.place, ray.from, ray.way, stop.distance) {
            stop.distance = mark.distance;
            stop.normal = mark.normal;
            stop.thing = Some(mark.thing);
        }
        stop
    }

    fn strike(&mut self, ray: Ray) -> f32 {
        let stop = self.stop(&ray);
        let victim = if self.in_match() {
            self.first_fighter(ray.from, ray.way, stop.distance, ray.shooter)
        } else {
            self.first_enemy(ray.from, ray.way, stop.distance)
        };
        let far = match victim {
            Some(victim) => victim.1,
            None => stop.distance,
        };
        if let Some(lamp) = self.break_lamp(&ray, far) {
            return lamp;
        }
        if let Some(glass) = self.hit_glass(&ray, stop.wall, stop.distance, far) {
            return glass;
        }
        let level = self.place.sectors[self.place.room_at(ray.from)].level;
        if !self.in_match() && ray.reach > 2.0 && self.count(level).standing > 0 {
            self.fight(level, Action::React(ray.from, ray.way, far));
        }
        if let Some(victim) = victim {
            self.wound(&ray, victim.0, far);
            return far;
        }
        if stop.distance < ray.reach {
            self.impact(&ray, &stop);
        }
        stop.distance
    }

    /// The lamp over the first landing of a level breaks when somebody in there hits it.
    fn break_lamp(&mut self, ray: &Ray, limit: f32) -> Option<f32> {
        let (level, room) = (self.level(), self.place.room_at(ray.from));
        let rig = self.place.rigs[level];
        let bit: u32 = 1 << level as u32;
        if rig.0 != room || self.status.broken & bit != 0 {
            return None;
        }
        let way = rig.1.sub(ray.from);
        let along = ray.way.dot(way);
        let miss = way.sub(ray.way.scale(along));
        if along <= 0.0
            || along >= limit
            || magnitude(miss.x) >= 0.8
            || magnitude(miss.y) >= 0.2
            || magnitude(miss.z) >= 0.31
        {
            return None;
        }
        self.status.broken |= bit;
        self.show(effect::SPARKS, rig.1, vec3(0.0, -1.0, 0.0), 14.0);
        self.flash(rig.1, IMPACT, 0.12);
        self.sound(noise::RICOCHET, rig.1);
        Some(along)
    }

    fn wound(&mut self, ray: &Ray, victim: usize, far: f32) {
        let mut acid = false;
        if self.in_match() {
            let shooter = Some(ray.shooter);
            self.harm(Wound { victim, shooter, damage: ray.damage, from: None });
        } else {
            let level = self.level();
            let events = self.fight(level, Action::Wound(victim, ray.damage)).1;
            if let Some(troop) = &self.now.troops[level] {
                acid = troop.enemies[victim].mutant > 0;
            }
            self.credit(!events.falls.is_empty());
            self.strip(&events.falls);
        }
        self.show(effect::BLOOD, ray.from.add(ray.way.scale(far)), ray.way, if acid { 1.0 } else { 0.0 });
        let colour = if acid { ACID } else { BLOOD };
        self.flash(ray.from.add(ray.way.scale(far - 0.2)), colour, 2.0 * FLASH);
    }

    /// A shot that has met nobody leaves its mark on whatever has stopped it.
    fn impact(&mut self, ray: &Ray, stop: &Stop) {
        let normal = stop.normal;
        let at = ray.from.add(ray.way.scale(stop.distance)).add(normal.scale(0.012));
        let heavy = ray.damage > 20.0;
        self.flash(at.add(normal.scale(0.1)), IMPACT, FLASH);
        self.show(effect::SPARKS, at, normal, if heavy { 5.0 } else { 3.0 });
        self.show(effect::SPLINTERS, at, normal, if heavy { 2.0 } else { 1.0 });
        if let Some(thing) = stop.thing {
            let point = ray.from.add(ray.way.scale(stop.distance));
            self.now.clutter.hit(self.place, thing, point, ray.way, ray.damage);
            return;
        }
        self.show(effect::SCORCH, at, normal, 1.0);
        let incidence = -ray.way.dot(normal);
        let left = ray.reach - stop.distance;
        let wall = match stop.obstacle {
            Some(number) => self.place.wall[number],
            None => false,
        };
        let glances = normal.y == 0.0 && incidence > 0.0 && incidence < 0.5 && stop.distance > 0.02;
        if ray.bounces && wall && glances && left > 0.05 {
            let way = ray.way.add(normal.scale(2.0 * incidence));
            self.show(effect::RICOCHET, at, way, 0.0);
            self.sound(noise::RICOCHET, at);
            // It only does so once, with what is left of its reach.
            let mut rest = ray.bent(at, way, left);
            rest.damage = ray.damage * 0.5;
            self.shoot(rest);
        }
        self.show(effect::SMOKE, at.add(normal.scale(0.08)), STILL, 0.18);
    }
}
