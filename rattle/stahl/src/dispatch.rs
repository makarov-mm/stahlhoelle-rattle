//! Requests about the enemies of a level. The game tells what happens, and gets back what the enemies
//! are like after that. It keeps their state, too. If it has another state than the last reply, for
//! example from a saved game, then it sends that with the request.

use crate::battle::Battle;
use crate::capsule::Capsule;
use crate::enemies::{Enemy, Events, MOST_SHOTS, Rules, Shot, Troop, Way, mode};
use crate::geometry::{Obstacle, Vec3};
use crate::model::{LEVELS, MUTANTS, Step, kind};
use crate::place::Place;
use crate::wave::Call;
use crate::wire::{Reader, Writer, read_moved};

/// What happens to the enemies.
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
    BreakOut(Capsule),
    Call(Call),
}

pub struct Dispatch {
    action: Action,
    pub place: u32,
    /// Where the doors and machines are now.
    moved: Vec<(usize, Obstacle)>,
    level: usize,
    rules: Rules,
    /// The enemies, unless they are as in the last reply.
    troop: Option<Troop>,
}

fn read_action(from: &mut Reader<'_>) -> Step<Action> {
    Ok(match from.word()? {
        1 => {
            let player = from.vector()?;
            Action::Tick(player, from.float()?)
        }
        2 => {
            let enemy = from.word()? as usize;
            Action::Wound(enemy, from.float()?)
        }
        3 => {
            let origin = from.vector()?;
            let direction = from.vector()?;
            Action::React(origin, direction, from.float()?)
        }
        4 => {
            let centre = from.vector()?;
            let radius = from.float()?;
            Action::Blast(centre, radius, from.float()?)
        }
        5 => {
            let room = from.word()? as usize;
            let centre = from.vector()?;
            let forward = from.vector()?;
            let landing = from.vector()?;
            Action::BreakOut(Capsule { room, centre, forward, landing, mature: from.flag()? })
        }
        6 => {
            let player = from.vector()?;
            let number = from.word()?;
            Action::Call(Call { player, number, rush: from.flag()? })
        }
        _ => return Err("Unknown action in a request"),
    })
}

fn read_enemy(from: &mut Reader<'_>) -> Step<Enemy> {
    let mut it = Enemy::new();
    it.mode = from.below(mode::COUNT)? as u32;
    it.position = from.vector()?;
    it.yaw = from.float()?;
    it.picture = from.word()?;
    it.placed = from.flag()?;
    it.outbound = from.flag()?;
    it.moving = from.flag()?;
    it.aware = from.flag()?;
    it.clock = from.float()?;
    it.rest = from.float()?;
    it.cooldown = from.float()?;
    it.replan = from.float()?;
    it.health = from.float()?;
    it.struck = from.float()?;
    it.strikes = from.word()?;
    it.mutant = from.below(MUTANTS + 1)? as u32;
    it.leap = from.float()?;
    it.leap_from = from.vector()?;
    let mut points = Vec::new();
    for _ in 0..from.count(3)? {
        points.push(from.vector()?);
    }
    if it.mode == mode::TRAVERSE && points.is_empty() {
        return Err("A climbing enemy without a way");
    }
    it.way = Way::new(points);
    Ok(it)
}

/// In the form of `read_enemy` except for the way: if the game knows it, only the number of points left
/// counts.
fn write_enemy(to: &mut Writer, it: &Enemy) {
    to.word(it.mode);
    to.vector(it.position);
    to.float(it.yaw);
    to.word(it.picture);
    to.flag(it.placed);
    to.flag(it.outbound);
    to.flag(it.moving);
    to.flag(it.aware);
    to.float(it.clock);
    to.float(it.rest);
    to.float(it.cooldown);
    to.float(it.replan);
    to.float(it.health);
    to.float(it.struck);
    to.word(it.strikes);
    to.word(it.mutant);
    to.float(it.leap);
    to.vector(it.leap_from);
    to.flag(it.way.fresh);
    to.count(it.way.len());
    if it.way.fresh {
        for i in 0..it.way.len() {
            to.vector(it.way.point(i));
        }
    }
}

fn read_shot(from: &mut Reader<'_>) -> Step<Shot> {
    let position = from.vector()?;
    let velocity = from.vector()?;
    let life = from.float()?;
    let damage = from.float()?;
    let grenade = from.flag()?;
    let owner = from.below(kind::COUNT)? as u32;
    Ok(Shot { position, velocity, life, damage, grenade, owner })
}

fn write_shot(to: &mut Writer, it: &Shot) {
    to.vector(it.position);
    to.vector(it.velocity);
    to.float(it.life);
    to.float(it.damage);
    to.flag(it.grenade);
    to.word(it.owner);
}

fn read_troop(from: &mut Reader<'_>, level: usize) -> Step<Troop> {
    let waves = from.flag()?;
    let boss = from.word()? as usize;
    let boss_health = from.float()?;
    let (mut enemies, mut shots) = (Vec::new(), Vec::new());
    for _ in 0..from.count(20)? {
        enemies.push(read_enemy(from)?);
    }
    for _ in 0..MOST_SHOTS {
        shots.push(read_shot(from)?);
    }
    let boss = if boss == 0 { None } else { Some(boss - 1) };
    Ok(Troop { level, enemies, shots, waves, boss, boss_health })
}

pub fn read(from: &mut Reader<'_>) -> Step<Dispatch> {
    let action = read_action(from)?;
    let place = from.word()?;
    let moved = read_moved(from)?;
    let level = from.below(LEVELS)?;
    let toughness = from.float()?;
    let vigour = from.float()?;
    let sight = from.float()?;
    let rules = Rules { toughness, vigour, sight, noise: from.float()? };
    let troop = if from.flag()? { Some(read_troop(from, level)?) } else { None };
    Ok(Dispatch { action, place, moved, level, rules, troop })
}

fn write_events(to: &mut Writer, it: &Events) {
    to.float(it.damage);
    to.flag(it.from.is_some());
    if let Some(from) = it.from {
        to.vector(from);
    }
    to.count(it.heard.len());
    for sound in &it.heard {
        to.word(sound.noise);
        to.vector(sound.at);
        to.word(sound.kind);
        to.word(sound.voice);
    }
    to.count(it.bursts.len());
    for burst in &it.bursts {
        to.vector(burst.0);
        to.float(burst.1);
    }
    to.count(it.falls.len());
    for fall in &it.falls {
        to.word(fall.0);
        to.vector(fall.1);
    }
    to.count(it.wounds.len());
    for wound in &it.wounds {
        to.vector(wound.0);
        to.flag(wound.1);
    }
}

/// The answer, what has happened, and the enemies and shots. Each of them has its new pose behind it if
/// there is one.
fn write(battle: &Battle<'_>, answer: u32) -> Vec<u8> {
    let mut to = Writer::new();
    to.word(answer);
    write_events(&mut to, &battle.events);
    to.float(battle.rules.noise);
    let now = &battle.now;
    to.flag(now.waves);
    match now.boss {
        Some(boss) => to.count(boss + 1),
        None => to.word(0),
    }
    to.float(now.boss_health);
    for k in 0..now.enemies.len() {
        write_enemy(&mut to, &now.enemies[k]);
        to.flag(battle.poses[k].is_some());
        if let Some(pose) = battle.poses[k] {
            to.placement(&pose.placement);
            to.vector(pose.body.lo);
            to.vector(pose.body.hi);
        }
    }
    for i in 0..now.shots.len() {
        write_shot(&mut to, &now.shots[i]);
        to.flag(battle.shots[i].is_some());
        if let Some(placement) = battle.shots[i] {
            to.placement(&placement);
        }
    }
    to.bytes()
}

fn act(battle: &mut Battle<'_>, action: Action) -> u32 {
    match action {
        Action::Tick(player, dt) => battle.tick(player, dt),
        Action::Wound(enemy, damage) => battle.wound(enemy, damage),
        Action::React(origin, direction, distance) => battle.react(origin, direction, distance),
        Action::Blast(centre, radius, damage) => battle.blast(centre, radius, damage),
        Action::BreakOut(capsule) => return battle.break_out(&capsule) as u32,
        Action::Call(call) => return battle.call(&call),
    }
    0
}

/// Whether an action only has numbers that a level has.
fn sound(place: &Place, action: Action, count: usize) -> bool {
    match action {
        Action::Wound(enemy, _) => enemy < count,
        Action::BreakOut(capsule) => capsule.room < place.sectors.len(),
        Action::Call(call) => call.number > 0,
        _ => true,
    }
}

pub fn carry_out(place: &mut Place, it: Dispatch) -> Step<Vec<u8>> {
    let known = place.troop.take();
    let troop = match it.troop {
        Some(troop) => {
            place.navigator.abandon();
            troop
        }
        None => match known {
            Some(troop) => troop,
            None => return Err("Enemies that the worker doesn't know"),
        },
    };
    let count = place.patrols[it.level].len();
    if troop.level != it.level || troop.enemies.len() != count || !sound(place, it.action, count) {
        return Err("Number out of range in a request");
    }
    for (number, to) in it.moved {
        place.shift(number, to)?;
    }
    let mut battle = Battle::new(place, it.rules, troop);
    let answer = act(&mut battle, it.action);
    let reply = write(&battle, answer);
    let mut troop = battle.now;
    for k in 0..count {
        troop.enemies[k].way.fresh = false;
    }
    place.troop = Some(troop);
    Ok(reply)
}
