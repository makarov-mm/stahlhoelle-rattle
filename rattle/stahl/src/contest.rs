//! The rules of a deathmatch: where fighters appear, what they hear and suffer, how they turn into
//! mutants, and what they pick up.

use crate::arms::{Kit, weapon_of};
use crate::battle::{GRAVITY, standing};
use crate::breeds::{PICTURES, act, picture_at};
use crate::canvas::Pump;
use crate::enemies::Placement;
use crate::geometry::{Vec3, high, hypot, low, magnitude, sin, vec3};
use crate::model::{kind, stage};
use crate::place::{Place, surface};
use crate::random::Random;
use crate::rivals::{Arena, Body, Fighter, Mind, Outcome, Supply};
use crate::session::group;

/// The player and his bots.
pub const PARTICIPANTS: usize = 6;
pub const RADIUS: f32 = 0.32; // Of a fighter.
const EARS: f32 = 1.45;

const PROTECTION: f32 = 1.5; // The seconds for which nobody can hurt a new fighter,
const AWAY: f32 = 2.5; // and those until a fallen one is back.
pub const BODIES: usize = 2; // Of each fighter. Another one takes him longer than the oldest lasts.
const LYING: f32 = 5.0; // The seconds until a body crumbles, and until it is gone.
const GONE: f32 = 6.6;
const GRAB: f32 = 1.1; // How far a supply can be from the feet of whoever takes it.

const EVACUATION: f64 = 180.0; // The length of an infection, and of its beginning without a mutant.
const INCUBATION: f64 = 8.0;
const CARRIER_HEALTH: f32 = 260.0;
const MUTANT_HEALTH: f32 = 220.0;
const RAGE: f32 = 2.5; // What a mutant's blows are multiplied with.

const STRIDE: f32 = 1.45; // Metres between two steps that can be heard.
const JUMP: f32 = 1.5; // Nobody walks so far in a tick.

// The model of a fighter: the key frames of standing, running, falling and crumbling.
const STANDING: u32 = 5;
const RUNNING: u32 = 6;
const FALLING: u32 = 9;
const CRUMBLING: f32 = 20.0; // In pictures.

/// What the player has chosen.
#[derive(Clone, Copy)]
pub struct Rules {
    pub level: usize,
    pub seed: u32,
    pub infection: bool,
    pub minutes: usize,
    pub bots: usize,
    pub skill: usize,
    /// Where he arrives on the level.
    pub arrival: Vec3,
}

/// What the game tells about a tick.
#[derive(Clone, Copy)]
pub struct Turn {
    pub dt: f32,
    /// The time that the game has skipped since the last tick, which only counts for the end.
    pub skipped: f32,
    /// The player.
    pub feet: Vec3,
    pub yaw: f32,
    pub dead: bool,
    pub kit: Kit,
}

#[derive(Clone, Copy)]
pub struct Wound {
    pub victim: usize,
    pub shooter: Option<usize>,
    pub damage: f32,
    /// Where it comes from, if not from the shooter himself.
    pub from: Option<Vec3>,
}

/// Puts a bot somewhere, without anything on its mind. Only the checks of the game do this.
#[derive(Clone, Copy)]
pub struct Scenario {
    pub who: usize,
    pub feet: Vec3,
    pub yaw: f32,
    /// The seconds for which it is away, can't shoot and stays where it is.
    pub away: f32,
    pub reload: f32,
    pub hold: f32,
}

/// What happens in a match.
#[derive(Clone, Copy)]
pub enum Action {
    Tick(Turn),
    /// Somebody has made a noise in a place, which carries as far as this.
    Hear(usize, Vec3, f32),
    Harm(Wound),
    /// The player has not survived the last wound, which he may owe to somebody.
    Fall(Option<usize>),
    Arrange(Scenario),
}

pub struct Contest<'a> {
    pub place: &'a mut Place,
    pub now: Arena,
    pub done: Outcome,
}

/// Whether a place is at least so far from some others.
fn clear(others: &[Vec3], at: Vec3, gap: f32) -> bool {
    for other in others {
        if other.sub(at).length() < gap {
            return false;
        }
    }
    true
}

/// Finds places in all branches of the pump hall, where the patrols have only the hall itself.
fn branch_out(place: &Place, hall: &Pump, starts: &mut Vec<Vec3>) {
    for room in 0..place.sectors.len() {
        if !place.open[room] {
            continue;
        }
        let s = &place.sectors[room];
        for dx in [0.0, -4.0, 4.0] {
            for dz in [-4.0, 4.0] {
                let at = s.floor().plus(dx, 0.0, dz);
                if s.contains(at.x, at.z, -1.0)
                    && place.walkable(at, at, 0.42)
                    && magnitude(place.ground(at) - s.base) <= 0.12
                    && clear(starts, at, 3.0)
                    && place.navigator.reaches(hall.landings[0], at, RADIUS)
                {
                    starts.push(at);
                }
            }
        }
    }
}

/// Where fighters can appear, and the raised posts with a good view.
fn posts(place: &Place, rules: &Rules, hall: Option<Pump>) -> (Vec<Vec3>, Vec<Vec3>) {
    let (mut starts, mut perches) = (vec![rules.arrival], Vec::new());
    if let Some(hall) = hall {
        perches.push(hall.overlook);
    }
    for i in &place.patrols[rules.level] {
        let (spawn, room) = (place.spawns[*i], place.homes[*i]);
        let at = spawn.post;
        let open = place.open[room] && place.walkable(at, at, RADIUS);
        if !open || !place.navigator.reaches(rules.arrival, at, RADIUS) {
            continue;
        }
        let height = at.y - place.sectors[room].base;
        if height > 1.0 {
            perches.push(at);
        }
        if magnitude(height) < 0.1 && spawn.kind != kind::ROTFISH && clear(&starts, at, 2.0) {
            starts.push(at);
        }
    }
    if let Some(hall) = hall {
        branch_out(place, &hall, &mut starts);
    }
    (starts, perches)
}

fn supplies(place: &Place, rules: &Rules) -> Vec<Supply> {
    let mut all = Vec::new();
    for number in 0..place.pickups.len() {
        let it = place.pickups[number];
        let room = place.room_at(it.at);
        if place.open[room] && place.sectors[room].level == rules.level {
            let open = place.navigator.reaches(rules.arrival, it.at, RADIUS);
            all.push(Supply { number, item: it.item, at: it.at, room, open, wait: 0.0 });
        }
    }
    all
}

/// Prepares a match. The fighters appear in its first tick.
pub fn prepare(place: &Place, rules: &Rules) -> Arena {
    let hall = if rules.level == stage::RESERVOIR { place.pump } else { None };
    let (starts, perches) = posts(place, rules, hall);
    let (count, skill) = if rules.infection { (PARTICIPANTS, 1) } else { (rules.bots + 1, rules.skill) };
    let (mut fighters, mut bodies) = (Vec::new(), Vec::new());
    for _ in 0..count {
        fighters.push(Fighter::new());
    }
    for _ in 0..count * BODIES {
        bodies.push(Body { feet: vec3(0.0, 0.0, 0.0), yaw: 0.0, age: GONE, speed: 0.0 });
    }
    Arena {
        infection: rules.infection,
        outbreak: false,
        skill,
        fighters,
        bodies,
        starts,
        perches,
        supplies: supplies(place, rules),
        hall,
        random: Random::new(rules.seed),
        begun: false,
        clock: 0.0,
        left: if rules.infection { EVACUATION } else { 60.0 * rules.minutes as f64 },
        quiet: 0.0,
    }
}

impl<'a> Contest<'a> {
    pub fn new(place: &'a mut Place, now: Arena) -> Contest<'a> {
        Contest { place, now, done: Outcome::new() }
    }

    pub fn happen(&mut self, action: Action) {
        match action {
            Action::Tick(turn) => self.tick(&turn),
            Action::Hear(source, at, range) => self.hear(source, at, range),
            Action::Harm(it) => self.harm(it.victim, it.shooter, it.damage, it.from),
            Action::Fall(shooter) => self.fall(0, shooter),
            Action::Arrange(scenario) => self.arrange(&scenario),
        }
    }

    fn arrange(&mut self, scenario: &Scenario) {
        let it = &mut self.now.fighters[scenario.who];
        it.feet = scenario.feet;
        it.yaw = scenario.yaw;
        it.away = scenario.away;
        it.shield = 0.0;
        it.reload = scenario.reload;
        it.mind = Mind::new();
        it.mind.detour = scenario.hold;
    }

    pub fn over(&self) -> bool {
        self.now.left <= 0.0
    }

    /// Whether two fighters don't hurt each other.
    pub fn allies(&self, a: usize, b: usize) -> bool {
        self.now.infection && self.now.fighters[a].infected == self.now.fighters[b].infected
    }

    pub fn tick(&mut self, t: &Turn) {
        self.place.navigator.turn();
        self.now.clock += t.dt;
        self.now.fighters[0].kit = t.kit;
        if self.now.begun {
            self.follow(t);
        } else {
            for id in 0..self.now.fighters.len() {
                self.appear(id);
            }
            self.now.begun = true;
        }
        let player = &mut self.now.fighters[0];
        if player.alive() {
            player.yaw = t.yaw;
            self.now.quiet += t.dt;
        } else {
            self.now.quiet = 0.0;
        }
        self.now.left -= t.skipped as f64 + t.dt as f64;
        if self.now.infection && !self.now.outbreak && self.now.left <= EVACUATION - INCUBATION {
            self.break_out();
        }
        if self.over() {
            return;
        }
        if t.dead && self.now.fighters[0].alive() {
            self.fall(0, None);
        }
        for id in 0..self.now.fighters.len() {
            self.live(id, t.dt);
        }
        self.crumble(t.dt);
        self.supply(t.dt);
    }

    /// Takes over where the game has moved the player.
    fn follow(&mut self, t: &Turn) {
        let me = &mut self.now.fighters[0];
        let way = t.feet.sub(me.feet);
        let travelled = hypot(way.x, way.z);
        me.feet = t.feet;
        me.moving = t.dt > 0.0 && travelled <= JUMP && travelled > t.dt * 0.5;
        if me.alive() && !t.dead && t.dt > 0.0 {
            self.walked(0, travelled, travelled <= t.dt * 2.0);
        }
    }

    fn live(&mut self, id: usize, dt: f32) {
        let me = &mut self.now.fighters[id];
        me.changing = high(0.0, me.changing - dt);
        me.shield = high(0.0, me.shield - dt);
        if me.away > 0.0 {
            me.away -= dt;
            if me.alive() {
                self.appear(id);
            }
        } else if id > 0 {
            self.act(id, dt);
        }
        if id > 0 {
            self.draw(id);
        }
    }

    // Coming and going.

    /// How good a place is to appear there: with some breathing room, but not far from the next fight.
    fn rate(&self, id: usize, at: Vec3) -> f32 {
        let room = self.place.room_at(at);
        let (mut nearest, mut near, mut beside) = (1000.0, 0, 0);
        for other in 0..self.now.fighters.len() {
            let it = &self.now.fighters[other];
            if other == id || !it.alive() {
                continue;
            }
            let distance = at.sub(it.feet).length();
            nearest = low(nearest, distance);
            near += (distance < 12.0) as u32;
            beside += (self.now.hall.is_some() && self.place.room_at(it.feet) == room) as u32;
        }
        let danger = if nearest < 6.0 { 100.0 } else { 0.0 };
        -magnitude(nearest - 16.0) - danger - (4.0 * near as f32 + 12.0 * beside as f32)
    }

    /// Lets a fighter appear with new equipment.
    fn appear(&mut self, id: usize) {
        self.now.random.shuffle(&mut self.now.starts);
        let player = self.now.fighters[0].feet;
        let home = self.place.room_at(player);
        // When the player has had a quiet time, bots appear in his part of the level.
        let bored = id > 0 && self.now.quiet > 9.0 && self.now.fighters[0].alive();
        let (mut feet, mut best) = (self.now.fighters[id].feet, -1.0e9);
        for at in &self.now.starts {
            let mut score = self.rate(id, *at);
            if bored {
                score -= 2.0 * magnitude(at.sub(player).length() - 13.0);
                score -= if self.place.adjoining(self.place.room_at(*at), home) { 0.0 } else { 30.0 };
            }
            if score > best {
                feet = *at;
                best = score;
            }
        }
        if bored && self.place.adjoining(self.place.room_at(feet), home) && feet.sub(player).length() < 22.0 {
            self.now.quiet = 5.0;
        }
        let me = &mut self.now.fighters[id];
        me.feet = feet;
        me.kit = if me.infected { Kit::bare(MUTANT_HEALTH) } else { Kit::starter() };
        me.moving = false;
        me.gait = 0.0;
        me.stride = 0.0;
        me.away = 0.0;
        me.shield = PROTECTION;
        me.reload = 0.5;
        me.mind = Mind::new();
        if id == 0 {
            self.done.started = true;
        }
    }

    /// Wounds somebody. The game says what becomes of the player.
    pub fn harm(&mut self, victim: usize, shooter: Option<usize>, damage: f32, from: Option<Vec3>) {
        let mut damage = damage;
        let mut source = from;
        if let Some(shooter) = shooter {
            if shooter != victim && self.allies(victim, shooter) {
                return;
            }
            if self.now.infection && self.now.fighters[shooter].infected {
                damage *= RAGE;
            }
            if from.is_none() && shooter > 0 {
                source = Some(self.now.fighters[shooter].feet);
            }
        }
        let it = &mut self.now.fighters[victim];
        if self.now.left <= 0.0 || !it.alive() || it.shield > 0.0 || damage <= 0.0 {
            return;
        }
        if victim == 0 {
            self.done.damage = damage;
            self.done.from = source;
            return;
        }
        self.done.struck = true;
        it.kit.suffer(damage);
        if shooter.is_some() && shooter != Some(victim) && it.mind.exposed <= 0.0 {
            it.mind.hit_by = shooter;
        }
        if it.kit.health <= 0.0 {
            self.fall(victim, shooter);
        }
    }

    pub fn fall(&mut self, victim: usize, shooter: Option<usize>) {
        self.done.falls.push((victim, shooter));
        if let Some(shooter) = shooter {
            self.now.fighters[shooter].frags += if shooter == victim { -1 } else { 1 };
        }
        let it = &mut self.now.fighters[victim];
        self.now.bodies[victim * BODIES + it.deaths % BODIES] =
            Body { feet: it.feet, yaw: it.yaw, age: 0.0, speed: 0.0 };
        it.deaths += 1;
        it.away = AWAY;
        if self.now.infection && self.now.outbreak {
            it.changing = if it.infected { it.changing } else { 3.4 };
            it.infected = true;
            if self.humans() == 0 {
                self.now.left = 0.0;
            }
        }
    }

    fn humans(&self) -> usize {
        let mut count = 0;
        for it in &self.now.fighters {
            count += !it.infected as usize;
        }
        count
    }

    /// Turns one of the bots into the first mutant.
    fn break_out(&mut self) {
        let carrier = 1 + self.now.random.draw(PARTICIPANTS - 1);
        self.now.outbreak = true;
        self.done.carrier = Some(carrier);
        let it = &mut self.now.fighters[carrier];
        it.infected = true;
        it.changing = 0.9;
        it.kit = Kit::bare(CARRIER_HEALTH);
        it.shield = 0.0;
        it.mind.pause = 0.0;
        it.mind.cover = None;
    }

    // What can be heard.

    /// Bots who don't see anybody take note of a noise.
    pub fn hear(&mut self, source: usize, at: Vec3, range: f32) {
        if self.over() {
            return;
        }
        for id in 1..self.now.fighters.len() {
            let me = &self.now.fighters[id];
            let distance = at.sub(me.feet).length();
            if id == source || self.allies(id, source) || !me.alive() || distance > range || self.engaged(id) {
                continue;
            }
            let gain = self.place.loudness(at.plus(0.0, 1.0, 0.0), me.feet.plus(0.0, EARS, 0.0));
            if gain > 0.0 && distance <= range * gain {
                self.now.fighters[id].mind.notice(source, at);
            }
        }
    }

    fn engaged(&self, id: usize) -> bool {
        match self.now.fighters[id].mind.target {
            Some(target) => self.now.fighters[target].alive() && self.sees(id, target),
            None => false,
        }
    }

    /// Adds to the way that somebody has gone. Others can hear him now and then.
    pub fn walked(&mut self, id: usize, travelled: f32, quiet: bool) {
        if travelled <= 0.0 || travelled > JUMP {
            return;
        }
        let me = &mut self.now.fighters[id];
        me.stride += travelled;
        if me.stride < STRIDE {
            return;
        }
        while me.stride >= STRIDE {
            me.stride -= STRIDE;
        }
        let feet = me.feet;
        let ground = self.place.surface(feet);
        if ground == surface::AIR {
            return;
        }
        if id > 0 {
            self.done.steps.push((ground, feet));
        }
        let range = match ground {
            surface::WATER => 23.0,
            surface::METAL => 15.0,
            _ => 7.0,
        };
        self.hear(id, feet, range * if quiet { 0.15 } else { 1.0 });
    }

    // What lies around.

    /// Lets the bodies drop to the floor and crumble there.
    fn crumble(&mut self, dt: f32) {
        for i in 0..self.now.bodies.len() {
            let it = &mut self.now.bodies[i];
            if it.age >= GONE {
                continue;
            }
            it.age += dt;
            let room = self.place.room_at(it.feet);
            let mut placement = Placement::hidden();
            if it.age < GONE {
                it.speed += GRAVITY * dt;
                let drop = it.speed * dt;
                let free = self.place.cast(it.feet.plus(0.0, 0.05, 0.0), vec3(0.0, -1.0, 0.0), drop + 0.051);
                it.feet.y -= low(high(free - 0.05, 0.0), drop);
                if free < drop + 0.05 {
                    it.speed = 0.0;
                }
                placement = standing(it.feet, it.yaw);
                placement.room = Some(room);
                let (at, last) = (picture_at(it.age), FALLING * PICTURES - 1);
                placement.picture = if at < last { at } else { last };
                if it.age > LYING {
                    placement.picture += (CRUMBLING * (it.age - LYING) / (GONE - LYING)) as u32;
                }
            }
            self.done.drawn.push((group::BODY, i, placement));
        }
    }

    /// Hands out the supplies that somebody stands on, and shows the others.
    fn supply(&mut self, dt: f32) {
        for i in 0..self.now.supplies.len() {
            self.now.supplies[i].wait = high(0.0, self.now.supplies[i].wait - dt);
            for id in 0..self.now.fighters.len() {
                if self.now.supplies[i].wait <= 0.0 {
                    self.offer(i, id);
                }
            }
            let it = self.now.supplies[i];
            let mut placement = Placement::hidden();
            if it.wait <= 0.0 {
                placement = standing(it.at.plus(0.0, 0.17, 0.0), self.now.clock + it.number as f32);
                placement.room = Some(it.room);
            }
            self.done.drawn.push((group::ITEM, it.number, placement));
        }
    }

    fn offer(&mut self, number: usize, id: usize) {
        let me = &mut self.now.fighters[id];
        let it = &mut self.now.supplies[number];
        if me.infected || !me.alive() || me.feet.sub(it.at).length() > GRAB || !me.kit.take(it.item) {
            return;
        }
        it.wait = if weapon_of(it.item).is_some() { 20.0 } else { 15.0 };
        if id == 0 {
            self.done.items.push(it.item);
        }
    }

    /// Shows a bot, either as one of the crew or as a mutant.
    fn draw(&mut self, id: usize) {
        let me = &self.now.fighters[id];
        let (mut human, mut mutant) = (Placement::hidden(), Placement::hidden());
        if me.alive() {
            let mut placement = standing(me.feet, me.yaw);
            placement.room = Some(self.place.room_at(me.feet));
            if me.infected {
                mutant = placement;
                self.deform(me, &mut mutant);
            } else {
                human = placement;
                human.picture = if me.moving {
                    STANDING * PICTURES + picture_at(me.gait) % (RUNNING * PICTURES)
                } else {
                    picture_at(self.now.clock) % (STANDING * PICTURES)
                };
            }
        }
        self.done.drawn.push((group::ENEMY, id - 1, human));
        if self.now.infection {
            self.done.drawn.push((group::MUTANT, id - 1, mutant));
        }
    }

    /// The change into a mutant ends with a fit.
    fn deform(&self, me: &Fighter, placement: &mut Placement) {
        let part = me.changing / 0.9;
        if part > 0.0 && part <= 1.0 {
            placement.y = placement.y.scale(1.0 - 0.6 * part);
            placement.x = placement.x.scale(1.0 + 0.25 * part);
            placement.z = placement.z.scale(1.0 + 0.25 * part);
            placement.origin.x += 0.06 * part * sin(part * 60.0);
        }
        let act = if me.moving { act::RUN } else { act::STAND };
        placement.picture = self.place.breeds.of(kind::ZOMBIE, 0).picture(act, self.now.clock);
    }
}
