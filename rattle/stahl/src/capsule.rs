//! What breaks out of an incubator takes the number of a patrol of the level that isn't needed.

use crate::battle::{Battle, LEAP_SECONDS, standing};
use crate::enemies::{Pose, mode, noise};
use crate::geometry::{Obstacle, Vec3, atan2, flat, vec3};
use crate::levels::ENTRANCES;
use crate::model::{CRAWLER, kind, stage};

/// Places next to the one where it should land.
const ASIDE: [(f32, f32); 7] =
    [(0.0, 0.0), (0.38, 0.0), (-0.32, 0.0), (0.22, 0.52), (0.22, -0.52), (0.75, 0.0), (-0.62, 0.0)];

/// An incubator that breaks.
#[derive(Clone, Copy)]
pub struct Capsule {
    pub room: usize,
    pub centre: Vec3,
    pub forward: Vec3,
    pub landing: Vec3,
    pub mature: bool,
}

/// Which mutant an incubator holds.
fn mutant(capsule: &Capsule) -> u32 {
    if capsule.mature {
        1
    } else if capsule.room == ENTRANCES[stage::BASE].start {
        2
    } else {
        CRAWLER
    }
}

impl Battle<'_> {
    /// Solid ground for a mutant, close to where it should land.
    fn landing(&self, capsule: &Capsule, forward: Vec3, half: f32) -> Vec3 {
        let side = vec3(-forward.z, 0.0, forward.x);
        for (along, across) in ASIDE {
            let mut at = capsule.landing.add(forward.scale(along)).add(side.scale(across));
            at.y = self.place.ground(at);
            let room = self.place.room_at(at);
            if self.place.sectors[room].level == self.now.level
                && self.place.walkable(at, at.add(forward.scale(0.32)), half)
            {
                return at;
            }
        }
        vec3(capsule.landing.x, self.place.ground(capsule.landing), capsule.landing.z)
    }

    /// Whether a patrol can give up its number. The first choices are those who are far away and have
    /// noticed nothing, then those who have fallen.
    fn spare(&self, k: usize, pass: u32, distance: f32) -> bool {
        let (spawn, enemy) = (self.spawn(k), &self.now.enemies[k]);
        if spawn.guard || spawn.kind == kind::ROTFISH || (spawn.crawler && !enemy.placed) {
            return false;
        }
        let idle = enemy.mutant == 0 && !enemy.aware && enemy.mode == mode::DUTY;
        match pass {
            0 => idle && distance >= 18.0,
            1 => idle && distance >= 6.5,
            2 => !enemy.alive(),
            _ => idle,
        }
    }

    /// The patrol whose number the mutant takes: the farthest one of the first choice that there is.
    fn substitute(&self, landing: Vec3) -> Option<usize> {
        for pass in 0..4 {
            let (mut farthest, mut found) = (-1.0, None);
            for k in 0..self.now.enemies.len() {
                let enemy = &self.now.enemies[k];
                let at = if enemy.placed { enemy.position } else { self.spawn(k).post };
                let distance = at.sub(landing).length();
                if self.spare(k, pass, distance) && distance > farthest {
                    farthest = distance;
                    found = Some(k);
                }
            }
            if found.is_some() {
                return found;
            }
        }
        None
    }

    /// Lets a mutant out of its incubator. Returns whether there was a number for it.
    pub fn break_out(&mut self, capsule: &Capsule) -> bool {
        let mutant = mutant(capsule);
        let build = self.place.breeds.of(0, mutant).build;
        let flat_forward = vec3(capsule.forward.x, 0.0, capsule.forward.z);
        let forward = if flat(capsule.forward) > 0.01 { flat_forward.unit() } else { vec3(1.0, 0.0, 0.0) };
        let landing = self.landing(capsule, forward, build.half);
        let k = match self.substitute(landing) {
            Some(k) => k,
            None => return false,
        };
        let health = build.health * self.rules.toughness * self.rules.vigour;
        let enemy = &mut self.now.enemies[k];
        enemy.placed = true;
        enemy.mutant = mutant;
        enemy.position = landing;
        enemy.leap_from = capsule.centre.plus(0.0, 1.28, 0.0);
        enemy.leap = LEAP_SECONDS;
        enemy.yaw = atan2(forward.z, forward.x);
        enemy.health = health;
        enemy.aware = true;
        enemy.cooldown = 0.45;
        enemy.strikes = 0;
        enemy.struck = 0.0;
        enemy.rest = 0.0;
        self.resume(k);
        self.appear_in_capsule(k, build.half, build.height);
        let call = capsule.centre.add(forward.scale(1.35)).plus(0.0, 1.45, 0.0);
        self.cry(noise::ALERT, k, call);
        true
    }

    fn appear_in_capsule(&mut self, k: usize, half: f32, height: f32) {
        let picture = self.base(k) + self.breed(k).pictures();
        let enemy = &mut self.now.enemies[k];
        enemy.picture = picture;
        let mut placement = standing(enemy.leap_from, enemy.yaw);
        placement.picture = picture;
        placement.room = Some(self.place.room_at(enemy.position));
        let body = Obstacle {
            lo: enemy.leap_from.sub(vec3(half, 0.0, half)),
            hi: enemy.leap_from.plus(half, height, half),
        };
        self.poses[k] = Some(Pose { placement, body });
    }
}
