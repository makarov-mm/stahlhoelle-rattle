//! What the enemies of a level do in a tick. Each of them notices the player or not, acts, and is
//! drawn. Then the bolts and grenades fly on.

use crate::breeds::{Breed, act, key_at};
use crate::canvas::Incubator;
use crate::enemies::{Events, Heard, Placement, Pose, Rules, Shot, Troop, mode, noise};
use crate::geometry::{Obstacle, TAU, Vec3, atan2, cos, flat, high, low, magnitude, sin, turned, vec3};
use crate::model::{CRAWLER, Spawn, kind};
use crate::place::{Place, entry};
use crate::wave::Call;

const HEARING: f32 = 7.0; // An enemy notices somebody this close on its own floor,
const STOREY: f32 = 2.5;
const LOUD: f32 = 34.0; // or this close after a shot in the dark,
const SIGHT: f32 = 24.0; // or this far away in plain view.
const TURN_RATE: f32 = 4.0; // In radians a second.
pub const CHEST: f32 = 1.1; // The player's, above his feet.
pub const PLAYER_EYES: f32 = 1.5;
const PLAYER_BODY: Vec3 = vec3(0.3, 0.0, 0.3); // Half its width.
const PLAYER_HEIGHT: f32 = 1.65;
pub const GRAVITY: f32 = 9.8;
const VARIETY: f32 = 0.08; // No two of a kind are the same size: up to this share either way.
pub const STRUCK: f32 = 0.12; // The seconds for which a wounded body swells, and by what share.
const SWELLING: f32 = 0.07;
const STRIDE: f32 = 0.8; // A share of the enemy's height.
pub const LEAP_SECONDS: f32 = 0.62;

/// What happens to the enemies of a level.
#[derive(Clone, Copy)]
pub enum Action {
    /// Some time passes, with the player's feet in a place.
    Tick(Vec3, f32),
    /// A shot has hit one of them with some damage.
    Wound(usize, f32),
    /// A shot has travelled from a point in a direction as far as this.
    React(Vec3, Vec3, f32),
    /// Something explodes in a place, with a radius and the damage in its middle.
    Blast(Vec3, f32, f32),
    BreakOut(Incubator),
    Call(Call),
}

/// Where the player is, and the length of the tick.
#[derive(Clone, Copy)]
pub struct Moment {
    pub player: Vec3,
    pub room: usize,
    pub dt: f32,
}

pub struct Battle<'a> {
    pub place: &'a mut Place,
    /// The numbers of the level's enemies in the whole campaign.
    pub ids: Vec<usize>,
    pub rules: Rules,
    pub now: Troop,
    /// How the enemies and shots are drawn from now on, if that is new.
    pub poses: Vec<Option<Pose>>,
    pub shots: Vec<Option<Placement>>,
    pub events: Events,
}

/// Turns towards a heading. Returns how far off that still is, in radians.
pub fn face(yaw: &mut f32, heading: Vec3, dt: f32) -> f32 {
    if flat(heading) < 0.001 {
        return 0.0;
    }
    let error = turned(atan2(heading.z, heading.x) - *yaw);
    let most = TURN_RATE * dt;
    let turn = if error < -most {
        -most
    } else if most < error {
        most
    } else {
        error
    };
    *yaw += turn;
    magnitude(error - turn)
}

fn mix(a: f32, b: f32, part: f32) -> f32 {
    a + (b - a) * part
}

/// Upright, with the X axis turned by `yaw`.
pub fn standing(at: Vec3, yaw: f32) -> Placement {
    let (c, s) = (cos(yaw), sin(yaw));
    let mut placement = Placement::hidden();
    placement.shown = true;
    placement.origin = at;
    placement.x = vec3(c, 0.0, s);
    placement.z = vec3(-s, 0.0, c);
    placement
}

/// With the X axis along a direction, and the others anywhere across it.
pub fn aimed(at: Vec3, direction: Vec3) -> Placement {
    let mut placement = Placement::hidden();
    placement.origin = at;
    placement.x = direction.unit();
    let up = if magnitude(placement.x.y) > 0.95 { vec3(1.0, 0.0, 0.0) } else { vec3(0.0, 1.0, 0.0) };
    placement.z = placement.x.cross(up).unit();
    placement.y = placement.z.cross(placement.x);
    placement
}

impl<'a> Battle<'a> {
    pub fn new(place: &'a mut Place, rules: Rules, now: Troop) -> Battle<'a> {
        let ids = place.patrols[now.level].clone();
        let (mut poses, mut shots) = (Vec::new(), Vec::new());
        for _ in 0..now.enemies.len() {
            poses.push(None);
        }
        for _ in 0..now.shots.len() {
            shots.push(None);
        }
        Battle { place, ids, rules, now, poses, shots, events: Events::new() }
    }

    /// Lets something happen to them. The answer to a break-out is whether there was a number for the mutant,
    /// and that to a call is the size of the wave.
    pub fn happen(&mut self, action: Action) -> u32 {
        match action {
            Action::Tick(player, dt) => self.tick(player, dt),
            Action::Wound(enemy, damage) => self.wound(enemy, damage),
            Action::React(origin, direction, distance) => self.react(origin, direction, distance),
            Action::Blast(centre, radius, damage) => self.blast(centre, radius, damage),
            Action::BreakOut(pod) => return self.break_out(&pod) as u32,
            Action::Call(call) => return self.call(&call),
        }
        0
    }

    pub fn spawn(&self, k: usize) -> Spawn {
        self.place.spawns[self.ids[k]]
    }

    pub fn breed(&self, k: usize) -> Breed {
        *self.place.breeds.of(self.spawn(k).kind, self.now.enemies[k].mutant)
    }

    /// The number of the first picture of an enemy's model.
    pub fn base(&self, k: usize) -> u32 {
        self.place.breeds.base(self.spawn(k).kind, self.now.enemies[k].mutant)
    }

    /// Whether this is a boss who has lost half his health.
    pub fn enraged(&self, k: usize) -> bool {
        match self.now.boss {
            Some(boss) => boss == self.ids[k] && self.now.enemies[k].health <= self.now.boss_health * 0.5,
            None => false,
        }
    }

    pub fn cry(&mut self, noise: u32, k: usize, at: Vec3) {
        let (kind, mutant) = (self.spawn(k).kind, self.now.enemies[k].mutant);
        // The grown mutant has calls of its own, and the two young ones share theirs.
        let voice = match mutant {
            0 => kind,
            1 => 15,
            _ => 16,
        };
        self.events.heard.push(Heard { noise, at, voice });
    }

    pub fn tick(&mut self, player: Vec3, dt: f32) {
        self.rules.noise = high(0.0, self.rules.noise - dt);
        self.place.navigator.turn();
        let t = Moment { player, room: self.place.room_at(player), dt };
        for k in 0..self.now.enemies.len() {
            if self.now.enemies[k].placed || !self.now.waves {
                self.update(k, t);
            }
        }
        for i in 0..self.now.shots.len() {
            self.fly(i, player, dt);
        }
    }

    fn update(&mut self, k: usize, t: Moment) {
        if !self.now.enemies[k].placed {
            self.appear(k);
        }
        let enemy = &mut self.now.enemies[k];
        if enemy.mode != mode::PAIN {
            enemy.braced = high(0.0, enemy.braced - t.dt);
        }
        let before = enemy.position;
        let mut room = self.place.room_at(before);
        let mut seen = before;
        if self.now.enemies[k].leap > 0.0 && self.now.enemies[k].alive() {
            seen = self.leap(k, t);
        } else if self.now.enemies[k].mode != mode::DEAD {
            self.act(k, room, t);
            seen = self.now.enemies[k].position;
        }
        let after = self.now.enemies[k].position;
        if after.x != before.x || after.z != before.z {
            room = self.place.room_at(after);
            let kind = self.spawn(k).kind;
            let height = self.breed(k).build.height;
            let enemy = &mut self.now.enemies[k];
            let walks =
                enemy.mutant > 0 || (kind != kind::SCRAG && kind != kind::ROTFISH && kind != kind::TARSPAWN);
            if walks && enemy.alive() && enemy.leap <= 0.0 && enemy.mode != mode::TRAVERSE {
                enemy.tread += flat(after.sub(before));
                if enemy.tread > STRIDE * high(1.0, height) {
                    enemy.tread = 0.0;
                    self.events.steps.push((after, height > 2.0));
                }
            }
        }
        self.draw(k, seen, room, t.dt);
    }

    /// Takes up its post. A sentry without a beat looks south, towards the door of its room.
    fn appear(&mut self, k: usize) {
        let spawn = self.spawn(k);
        if spawn.crawler {
            self.now.enemies[k].mutant = CRAWLER;
        }
        let (breed, base) = (self.breed(k), self.base(k));
        let health = breed.build.health * self.rules.toughness * self.rules.vigour;
        let along = spawn.beat.sub(spawn.post);
        let enemy = &mut self.now.enemies[k];
        enemy.placed = true;
        enemy.position = spawn.post;
        enemy.yaw = if spawn.waits() { TAU / 4.0 } else { atan2(along.z, along.x) };
        enemy.health = health;
        enemy.picture = base + if enemy.mode == mode::DEAD { breed.pictures() - 1 } else { 0 };
    }

    /// Flies out of the capsule in an arc. Returns where it is seen.
    fn leap(&mut self, k: usize, t: Moment) -> Vec3 {
        let base = self.base(k);
        let enemy = &mut self.now.enemies[k];
        enemy.leap = high(0.0, enemy.leap - t.dt);
        let part = 1.0 - enemy.leap / LEAP_SECONDS;
        let across = part * (2.0 - part);
        let (from, to) = (enemy.leap_from, enemy.position);
        let arc = 0.54 * 4.0 * part * (1.0 - part);
        let seen =
            vec3(mix(from.x, to.x, across), mix(from.y, to.y, part * part) + arc, mix(from.z, to.z, across));
        if part > 0.32 {
            face(&mut enemy.yaw, t.player.sub(seen), t.dt * 2.2);
        }
        enemy.picture = base + self.place.breeds.leap(enemy.mutant, part);
        if enemy.leap <= 0.0 {
            enemy.clock = 0.0;
            if enemy.mutant == CRAWLER {
                self.climb(k, t.player);
            }
        }
        seen
    }

    /// The line from an enemy's eyes to those of the player.
    fn gaze(&self, k: usize, player: Vec3) -> (Vec3, Vec3) {
        let eyes = self.now.enemies[k].position.plus(0.0, self.breed(k).manner.eyes, 0.0);
        (eyes, player.plus(0.0, PLAYER_EYES, 0.0).sub(eyes))
    }

    /// Whether an enemy sees the player: from the same or the next room, with nothing between the two
    /// pairs of eyes.
    fn sees(&self, k: usize, room: usize, t: Moment) -> bool {
        let enemy = &self.now.enemies[k];
        if !enemy.alive() || !self.place.adjoining(room, t.room) {
            return false;
        }
        let (eyes, line) = self.gaze(k, t.player);
        let range = line.length();
        (range < SIGHT * self.rules.sight || enemy.aware) && self.place.cast(eyes, line.unit(), range) >= range
    }

    /// Whether it hears him, close by on the same floor.
    fn hears(&self, k: usize, room: usize, t: Moment) -> bool {
        let line = t.player.sub(self.now.enemies[k].position);
        let reach = if self.rules.noise > 0.0 { LOUD } else { HEARING * low(1.0, self.rules.sight) };
        flat(line) < reach && magnitude(line.y) < STOREY && room == t.room
    }

    fn act(&mut self, k: usize, room: usize, t: Moment) {
        let (sees, hears) = (self.sees(k, room, t), self.hears(k, room, t));
        let enemy = &mut self.now.enemies[k];
        // Whoever has lost the player to the portal goes back to his post.
        if enemy.aware && enemy.mode == mode::HUNT && self.place.sectors[room].level != self.now.level {
            enemy.aware = false;
            enemy.mode = mode::DUTY;
            enemy.way.clear();
        }
        if !enemy.aware && enemy.alive() && (sees || hears) {
            enemy.aware = true;
            if enemy.mode == mode::DUTY {
                enemy.mode = mode::HUNT;
            }
            enemy.rest = 0.0;
            let at = enemy.position;
            self.cry(noise::ALERT, k, at);
        }
        let enemy = &mut self.now.enemies[k];
        if enemy.mode != mode::DUTY {
            enemy.rest = high(0.0, enemy.rest - t.dt);
        }
        enemy.clock += t.dt;
        match enemy.mode {
            mode::DUTY => self.duty(k, t),
            mode::HUNT => {
                if enemy.mutant == CRAWLER && enemy.rest <= 0.0 && room == t.room {
                    self.pounce(k, t.player);
                }
                if self.now.enemies[k].mode == mode::HUNT {
                    self.hunt(k, sees, t);
                }
            }
            mode::ATTACK if sees => self.attack(k, t),
            mode::ATTACK => self.resume(k),
            mode::TRAVERSE => self.traverse(k, t.dt),
            mode::EVADE => self.evade(k, t),
            mode::PAIN => self.suffer(k),
            _ => self.die(k, t.dt),
        }
    }

    /// Lets a crawler take the way over the ceiling to a player who isn't close.
    fn pounce(&mut self, k: usize, player: Vec3) {
        if self.gaze(k, player).1.length() > 5.0 {
            self.climb(k, player);
        }
    }

    /// Hunts on after something else.
    pub fn resume(&mut self, k: usize) {
        let enemy = &mut self.now.enemies[k];
        enemy.mode = mode::HUNT;
        enemy.clock = 0.0;
        enemy.replan = 0.0;
        enemy.way.clear();
    }

    pub fn show(&mut self, k: usize, act: usize) {
        let picture = self.breed(k).picture(act, self.now.enemies[k].clock);
        self.now.enemies[k].picture = self.base(k) + picture;
    }

    fn suffer(&mut self, k: usize) {
        self.show(k, act::PAIN);
        if key_at(self.now.enemies[k].clock) >= self.breed(k).build.keys[act::PAIN] {
            self.now.enemies[k].mode = mode::HUNT;
            self.now.enemies[k].clock = 0.0;
        }
    }

    fn die(&mut self, k: usize, dt: f32) {
        if self.now.enemies[k].mutant == CRAWLER && self.falls(k, dt) {
            self.show(k, act::PAIN);
            return;
        }
        self.show(k, act::DEATH);
        if key_at(self.now.enemies[k].clock) >= self.breed(k).build.keys[act::DEATH] {
            self.now.enemies[k].mode = mode::DEAD;
        }
    }

    /// Lets a dead crawler drop from the wall or the ceiling. Returns whether it is still in the air.
    fn falls(&mut self, k: usize, dt: f32) -> bool {
        let enemy = &self.now.enemies[k];
        let reach = 18.0 * enemy.clock * dt + 0.05;
        let free = self.place.cast(enemy.position.plus(0.0, 0.05, 0.0), vec3(0.0, -1.0, 0.0), reach);
        let enemy = &mut self.now.enemies[k];
        enemy.position.y -= high(0.0, free - 0.05);
        free >= reach && enemy.clock < 2.0
    }

    /// The share of its model's size that an enemy has. No two of a kind are the same.
    fn size(&self, k: usize) -> f32 {
        let enemy = &self.now.enemies[k];
        let swollen = 1.0 + SWELLING * enemy.struck / STRUCK;
        if enemy.mutant > 0 {
            return swollen;
        }
        let model = match self.spawn(k).kind {
            kind::CHTHON => 0.67,
            kind::OLD_ONE => 0.70,
            kind::ROTFISH => 0.58,
            _ => 1.0,
        };
        model * (1.0 + VARIETY * ((self.ids[k] * 37 % 17) as f32 / 8.0 - 1.0)) * swollen
    }

    fn draw(&mut self, k: usize, seen: Vec3, room: usize, dt: f32) {
        let (breed, spawn) = (self.breed(k), self.spawn(k));
        let enemy = &mut self.now.enemies[k];
        let (alive, mutant) = (enemy.alive(), enemy.mutant > 0);
        let hover =
            if !mutant && alive && spawn.kind == kind::SCRAG { 0.38 + 0.12 * sin(enemy.clock * 3.0) } else { 0.0 };
        enemy.struck = high(0.0, enemy.struck - dt);

        let enemy = &self.now.enemies[k];
        let mut placement = standing(seen.plus(0.0, hover, 0.0), enemy.yaw);
        if enemy.mode == mode::TRAVERSE {
            self.cling(enemy, &mut placement);
        }
        let dissolves = spawn.kind == kind::OLD_ONE || spawn.kind == kind::TARSPAWN;
        placement.shown = mutant || !dissolves || enemy.mode != mode::DEAD;
        placement.picture = enemy.picture;
        placement.room = Some(room);
        let size = self.size(k);
        placement.x = placement.x.scale(size);
        placement.y = placement.y.scale(size);
        placement.z = placement.z.scale(size);

        if alive && !mutant && spawn.kind == kind::ROTFISH {
            if let Some(body) = self.place.fish_body(&placement) {
                self.poses[k] = Some(Pose { placement, body });
                return;
            }
        }
        // A body on the floor is no obstacle.
        let half = breed.build.half;
        let (sunk, top) = if alive { (0.0, breed.build.height) } else { (100.0, -100.0) };
        let lo = seen.sub(vec3(half, sunk, half)).plus(0.0, hover, 0.0);
        let hi = seen.plus(half, top, half).plus(0.0, hover, 0.0);
        self.poses[k] = Some(Pose { placement, body: Obstacle { lo, hi } });
    }

    /// Moves a bolt or a grenade until it meets the player, a wall or the end of its life.
    fn fly(&mut self, i: usize, player: Vec3, dt: f32) {
        let mut shot = self.now.shots[i];
        if shot.life > 0.0 {
            self.steer(&mut shot, player, dt);
            let direction = shot.velocity.unit();
            let reach = shot.velocity.length() * dt;
            let body = Obstacle {
                lo: player.sub(PLAYER_BODY),
                hi: player.add(PLAYER_BODY).plus(0.0, PLAYER_HEIGHT, 0.0),
            };
            let wall = self.place.cast(shot.position, direction, reach);
            let hit = entry(&body, shot.position, direction, wall) < wall;
            shot.life = if hit || wall < reach { 0.0 } else { high(0.0, shot.life - dt) };
            shot.position = shot.position.add(direction.scale(low(wall, reach)));
            if shot.life <= 0.0 && shot.grenade {
                self.events.bursts.push((shot.position.sub(direction.scale(0.05)), shot.damage));
            } else if hit {
                self.events.damage += shot.damage;
                self.events.from = Some(shot.position.sub(direction.scale(2.0)));
            }
        }
        self.now.shots[i] = shot;
        let flies = shot.life > 0.0;
        let mut placement = if flies { aimed(shot.position, shot.velocity) } else { Placement::hidden() };
        placement.shown = flies;
        placement.picture = picture_of(&shot);
        self.shots[i] = Some(placement);
    }

    /// Bends the path of a shot. That of a Shalrath follows the player.
    fn steer(&self, shot: &mut Shot, player: Vec3, dt: f32) {
        if shot.owner == kind::SHALRATH {
            let speed = shot.velocity.length();
            let toward = player.plus(0.0, CHEST, 0.0).sub(shot.position).unit();
            shot.velocity = shot.velocity.add(toward.scale(speed * dt * 1.25)).unit().scale(speed);
        }
        if shot.grenade {
            shot.velocity.y -= GRAVITY * dt;
        }
    }
}

/// The model of a shot.
fn picture_of(shot: &Shot) -> u32 {
    if shot.grenade {
        return 1;
    }
    match shot.owner {
        kind::SHALRATH => 2,
        kind::ZOMBIE => 3,
        _ => 0,
    }
}
