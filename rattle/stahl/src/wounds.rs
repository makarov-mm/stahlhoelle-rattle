//! How enemies react to shots and blasts.

use crate::battle::{Battle, PLAYER_EYES, STRUCK};
use crate::enemies::{Way, mode, noise};
use crate::geometry::{Vec3, flat, low, vec3};
use crate::model::kind;

const FAR: f32 = 24.0; // Nobody notices a shot that passes farther away from the shooter.
const DODGE: f32 = 1.65;
// Shares of full health that stop an enemy over time or in a single blow.
const YIELD: f32 = 0.2;
const HEAVY: f32 = 0.45;

impl Battle<'_> {
    pub fn wound(&mut self, k: usize, damage: f32) {
        let was_enraged = self.enraged(k);
        self.now.enemies[k].health -= damage;
        let (health, at) = (self.now.enemies[k].health, self.now.enemies[k].position);
        let enraged = self.enraged(k);
        if !was_enraged && enraged && health > 0.0 {
            self.now.enemies[k].cooldown = 0.0;
            self.cry(noise::ALERT, k, at);
        }
        if !self.now.enemies[k].aware {
            self.cry(noise::ALERT, k, at);
        }
        let whole = self.breed(k).build.health * self.rules.toughness * self.rules.vigour;
        let enemy = &mut self.now.enemies[k];
        enemy.aware = true;
        enemy.struck = STRUCK;
        if health <= 0.0 {
            enemy.clock = 0.0;
            enemy.leap = 0.0;
            enemy.mode = mode::DYING;
            // Mutants leave what a dog does.
            let kind = if enemy.mutant > 0 { kind::DOG } else { self.spawn(k).kind };
            self.cry(noise::DEATH, k, at);
            self.events.falls.push((kind, at));
            return;
        }
        if enraged || enemy.leap > 0.0 || enemy.mode == mode::TRAVERSE {
            return;
        }
        enemy.shaken += damage;
        if self.rules.brace_time == 0.0
            || damage >= HEAVY * whole
            || (enemy.braced <= 0.0 && enemy.shaken >= YIELD * whole)
        {
            enemy.mode = mode::PAIN;
            enemy.clock = 0.0;
            enemy.shaken = 0.0;
            enemy.braced = self.rules.brace_time;
            self.cry(noise::PAIN, k, at);
        } else if enemy.mode == mode::DUTY {
            enemy.mode = mode::HUNT;
            enemy.clock = 0.0;
            enemy.rest = 0.0;
        }
    }

    /// Wounds everybody within a radius, the more the nearer.
    pub fn blast(&mut self, centre: Vec3, radius: f32, damage: f32) {
        for k in 0..self.now.enemies.len() {
            if !self.now.enemies[k].stands() {
                continue;
            }
            let body = self.now.enemies[k].position.plus(0.0, self.breed(k).build.height * 0.5, 0.0);
            let distance = body.sub(centre).length();
            if distance < radius {
                self.wound(k, damage * (1.0 - distance / radius));
                self.events.wounds.push((body, self.now.enemies[k].mutant > 0));
            }
        }
    }

    /// Whether an enemy can step aside at all just now.
    fn nimble(&self, k: usize) -> bool {
        let enemy = &self.now.enemies[k];
        enemy.placed
            && enemy.leap <= 0.0
            && (enemy.mode == mode::DUTY || enemy.mode == mode::HUNT)
            && (enemy.rest <= 0.0 || !enemy.aware)
            && self.breed(k).manner.run >= 3.0
            && self.spawn(k).kind != kind::ROTFISH
    }

    /// Lets those step aside whom a shot has just missed. It has already travelled some distance.
    pub fn react(&mut self, origin: Vec3, direction: Vec3, distance: f32) {
        let lateral = vec3(-direction.z, 0.0, direction.x).unit();
        if flat(lateral) < 0.5 {
            return;
        }
        for k in 0..self.now.enemies.len() {
            if !self.nimble(k) {
                continue;
            }
            let chest = self.now.enemies[k].position.plus(0.0, self.breed(k).build.height * 0.55, 0.0);
            let along = chest.sub(origin).dot(direction);
            if along < 1.0 || along > low(distance, FAR) {
                continue;
            }
            let miss = chest.sub(origin.add(direction.scale(along)));
            let gap = miss.length();
            if gap > self.breed(k).build.half + 0.9 || self.place.cast(chest, miss.unit().scale(-1.0), gap) < gap {
                continue;
            }
            let side = if miss.dot(lateral) >= 0.0 { 1.0 } else { -1.0 };
            self.dodge(k, lateral.scale(side), origin.plus(0.0, -PLAYER_EYES, 0.0));
        }
    }

    /// Steps aside, away from the shot if possible.
    fn dodge(&mut self, k: usize, away: Vec3, shooter: Vec3) {
        let at = self.now.enemies[k].position;
        for offset in [away, away.scale(-1.0)] {
            let goal = at.add(offset.scale(DODGE));
            if self.free(k, at.add(offset.scale(0.45)), shooter) && self.free(k, goal, shooter) {
                let rest = 2.4 + 0.16 * (self.ids[k] % 5) as f32;
                let enemy = &mut self.now.enemies[k];
                enemy.way = Way::new(vec![goal]);
                enemy.mode = mode::EVADE;
                enemy.aware = true;
                enemy.rest = rest;
                enemy.clock = 0.0;
                return;
            }
        }
    }
}
