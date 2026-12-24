//! The waves of the survival mode and the boss rush, which come up around the player.

use crate::battle::Battle;
use crate::breeds::act;
use crate::enemies::{Enemy, Placement, Pose, Shot, mode};
use crate::geometry::{Obstacle, Vec3, cos, high, low, magnitude, sin, vec3};
use crate::model::kind;
use crate::random::Random;

/// They lead every fifth wave in turn.
const CHAMPIONS: [u32; 5] = [kind::OGRE, kind::FIEND, kind::HELL_KNIGHT, kind::SHALRATH, kind::SHAMBLER];
const TRIES: u32 = 96;

/// A wave that is called up.
#[derive(Clone, Copy)]
pub struct Call {
    pub player: Vec3,
    /// Counted from 1.
    pub number: u32,
    /// Whether each wave has a boss.
    pub rush: bool,
}

impl Call {
    fn boss(&self) -> bool {
        self.rush || self.number % 5 == 0
    }

    /// A wave of more enemies who also last longer.
    fn surge(&self) -> bool {
        !self.boss() && self.number % 3 == 0
    }

    fn size(&self) -> usize {
        if self.rush {
            return 1 + (self.number as usize - 1) / 2;
        }
        let count = 3 + self.number as usize + if self.surge() { 2 } else { 0 };
        if count < 16 { count } else { 16 }
    }
}

/// Where a wave comes up.
struct Ground {
    player: Vec3,
    room: usize,
    /// The places that are taken.
    used: Vec<Vec3>,
}

fn gone() -> Pose {
    let nowhere = vec3(0.0, -100.0, 0.0);
    Pose { placement: Placement::hidden(), body: Obstacle { lo: nowhere, hi: nowhere } }
}

impl Battle<'_> {
    /// Sends everybody away.
    fn clear(&mut self) {
        self.now.waves = true;
        self.now.boss = None;
        for i in 0..self.now.shots.len() {
            self.now.shots[i] = Shot::none();
        }
        for k in 0..self.now.enemies.len() {
            self.now.enemies[k] = Enemy::new();
            self.now.enemies[k].mode = mode::DEAD;
            self.poses[k] = Some(gone());
        }
    }

    /// The enemies who can walk, in a random order, but with a wave's champions first.
    fn roster(&self, call: &Call, random: &mut Random) -> Vec<usize> {
        let mut order = Vec::new();
        for k in 0..self.now.enemies.len() {
            order.push(k);
        }
        random.shuffle(&mut order);
        let mut roster: Vec<usize> = Vec::new();
        let champion = CHAMPIONS[(call.number as usize - 1) % CHAMPIONS.len()];
        for k in order {
            let (kind, breed) = (self.spawn(k).kind, self.breed(k));
            if kind == kind::ROTFISH || breed.manner.run == 0.0 {
                continue;
            }
            let mut at = roster.len();
            while call.boss() && at > 0 && self.rank(k, champion) > self.rank(roster[at - 1], champion) {
                at -= 1;
            }
            roster.insert(at, k);
        }
        roster
    }

    fn rank(&self, k: usize, champion: u32) -> f32 {
        let bonus = if self.spawn(k).kind == champion { 1000.0 } else { 0.0 };
        bonus + self.breed(k).build.health
    }

    /// Whether an enemy can come up in a place, with a way to the player that stays in his room.
    fn can_start(&mut self, k: usize, at: Vec3, ground: &Ground) -> bool {
        if self.place.room_at(at) != ground.room || magnitude(at.y - ground.player.y) > 1.0 {
            return false;
        }
        for other in &ground.used {
            if at.sub(*other).length() < 1.8 {
                return false;
            }
        }
        if !self.place.walkable(at, at, low(0.55, self.breed(k).build.half)) {
            return false;
        }
        // Check the space in place, without a step from anywhere else.
        self.now.enemies[k].position = at;
        if !self.free(k, at, ground.player) {
            return false;
        }
        let way = self.place.navigator.route(at, ground.player, 0.0);
        for point in &way {
            if self.place.room_at(*point) != ground.room {
                return false;
            }
        }
        !way.is_empty()
    }

    fn find_start(&mut self, k: usize, ground: &Ground, random: &mut Random) -> Option<Vec3> {
        for i in 0..TRIES {
            let angle = random.metres(6283) * 0.001;
            let distance = (if i < 72 { 5.0 } else { 2.8 }) + random.metres(900) * 0.01;
            let mut at = ground.player.add(vec3(cos(angle), 0.0, sin(angle)).scale(distance));
            at.y = self.place.ground(at);
            if self.can_start(k, at, ground) {
                return Some(at);
            }
        }
        None
    }

    fn rise(&mut self, k: usize, call: &Call, leads: bool) {
        let breed = self.breed(k);
        let mut health = breed.build.health * (1.0 + 0.10 * (call.number - 1) as f32);
        health *= if call.surge() { 1.25 } else { 1.0 };
        if leads {
            health = high(health, 380.0 + 125.0 * call.number as f32);
            self.now.boss = Some(self.ids[k]);
            self.now.boss_health = health;
        }
        let enemy = &mut self.now.enemies[k];
        enemy.placed = true;
        enemy.aware = true;
        enemy.mode = mode::HUNT;
        enemy.picture = breed.first(act::RUN);
        enemy.cooldown = 0.85;
        enemy.health = health;
    }

    /// Calls up a wave and returns its size.
    pub fn call(&mut self, call: &Call) -> u32 {
        self.clear();
        let mut random = Random::new(self.place.seed ^ call.number.wrapping_mul(1013));
        // The player may be in the middle of a jump.
        let floor = self.place.support(call.player, call.player.y);
        let player = vec3(call.player.x, floor, call.player.z);
        let mut ground = Ground { player, room: self.place.room_at(player), used: Vec::new() };
        for k in self.roster(call, &mut random) {
            if !call.boss() && call.number < 3 && self.breed(k).build.health > 160.0 {
                continue;
            }
            if let Some(at) = self.find_start(k, &ground, &mut random) {
                self.rise(k, call, call.boss() && ground.used.is_empty());
                ground.used.push(at);
            }
            if ground.used.len() == call.size() {
                break;
            }
        }
        ground.used.len() as u32
    }
}
