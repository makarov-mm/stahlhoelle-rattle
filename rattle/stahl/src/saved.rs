//! Saved games. The game keeps what it knows itself, and everything else as words that only the worker
//! understands. A file can hold anything, so all of it is checked.

use crate::battle::LEAP_SECONDS;
use crate::contact::{Touch, Vec2, vec2};
use crate::enemies::{Enemy, MOST_SHOTS, Shot, Troop, Way, mode};
use crate::geometry::Obstacle;
use crate::loose::Thing;
use crate::machines::Ride;
use crate::model::{CRAWLER, LEVELS, MUTANTS, Step, kind};
use crate::place::Place;
use crate::session::{Leaf, Missile, Pack, Session};
use crate::wire::{Reader, Writer};

const MOST_ROUNDS: usize = 1000; // In a box.
const MOST_PICTURES: usize = 4096; // Of a model.
const LONGEST_CLIMB: usize = 4; // The points that a crawler passes on the walls and the ceiling.

const DAMAGED: &str = "A saved game that can't be right";

// Numbers with twice the precision take two words.

fn write_wide(to: &mut Writer, value: f64) {
    let bits = value.to_bits();
    to.word(bits as u32);
    to.word((bits >> 32) as u32);
}

fn read_wide(from: &mut Reader<'_>) -> Step<f64> {
    let low = from.word()? as u64;
    let value = f64::from_bits(low | (from.word()? as u64) << 32);
    if value > -1.0e6 && value < 1.0e6 { Ok(value) } else { Err(DAMAGED) }
}

fn write_flat(to: &mut Writer, it: Vec2) {
    write_wide(to, it.x);
    write_wide(to, it.z);
}

fn read_flat(from: &mut Reader<'_>) -> Step<Vec2> {
    let x = read_wide(from)?;
    Ok(vec2(x, read_wide(from)?))
}

// The enemies.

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
    to.float(it.shaken);
    to.float(it.braced);
    to.float(it.tread);
    to.word(it.strikes);
    to.word(it.mutant);
    to.float(it.leap);
    to.vector(it.leap_from);
    to.count(it.way.len());
    for i in 0..it.way.len() {
        to.vector(it.way.point(i));
    }
}

fn read_enemy(from: &mut Reader<'_>) -> Step<Enemy> {
    let mut it = Enemy::new();
    it.mode = from.below(mode::COUNT)? as u32;
    it.position = from.vector()?;
    it.yaw = from.float()?;
    it.picture = from.below(MOST_PICTURES)? as u32;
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
    it.shaken = from.float()?;
    it.braced = from.float()?;
    it.tread = from.float()?;
    it.strikes = from.word()?;
    it.mutant = from.below(MUTANTS + 1)? as u32;
    it.leap = from.float()?;
    it.leap_from = from.vector()?;
    let mut points = Vec::new();
    for _ in 0..from.count(3)? {
        points.push(from.vector()?);
    }
    it.way = Way::new(points);
    Ok(it)
}

/// Whether an enemy can be like this.
fn plausible(place: &Place, id: usize, it: &Enemy) -> bool {
    let spawn = place.spawns[id];
    let climbs =
        it.mode != mode::TRAVERSE || (it.mutant == CRAWLER && !it.way.is_empty() && it.way.len() <= LONGEST_CLIMB);
    let changed = it.mutant == 0 || (!spawn.guard && spawn.kind != kind::ROTFISH);
    climbs && changed && it.leap >= 0.0 && it.leap <= LEAP_SECONDS
}

fn write_shot(to: &mut Writer, it: &Shot) {
    to.vector(it.position);
    to.vector(it.velocity);
    to.float(it.life);
    to.float(it.damage);
    to.flag(it.grenade);
    to.word(it.owner);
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

fn write_troop(to: &mut Writer, it: &Troop) {
    to.flag(it.waves);
    match it.boss {
        Some(boss) => to.count(boss + 1),
        None => to.word(0),
    }
    to.float(it.boss_health);
    for enemy in &it.enemies {
        write_enemy(to, enemy);
    }
    for shot in &it.shots {
        write_shot(to, shot);
    }
}

fn read_troop(from: &mut Reader<'_>, place: &Place, level: usize) -> Step<Troop> {
    let ids = &place.patrols[level];
    let waves = from.flag()?;
    let boss = from.below(place.spawns.len() + 1)?;
    let boss_health = from.float()?;
    if boss_health <= 0.0 {
        return Err(DAMAGED);
    }
    let (mut enemies, mut shots) = (Vec::new(), Vec::new());
    for id in ids {
        let enemy = read_enemy(from)?;
        if !plausible(place, *id, &enemy) {
            return Err(DAMAGED);
        }
        enemies.push(enemy);
    }
    for _ in 0..MOST_SHOTS {
        shots.push(read_shot(from)?);
    }
    let boss = if boss == 0 { None } else { Some(boss - 1) };
    Ok(Troop { level, enemies, shots, waves, boss, boss_health })
}

// Loose things.

fn write_thing(to: &mut Writer, it: &Thing) {
    write_flat(to, it.body.at);
    write_flat(to, it.body.speed);
    write_wide(to, it.body.angle);
    write_wide(to, it.body.spin);
    write_wide(to, it.body.rested);
    to.flag(it.body.asleep);
    to.float(it.y);
    to.float(it.rise);
    to.float(it.health);
    to.flag(it.gone);
    to.flag(it.fuse.is_some());
    if let Some(fuse) = it.fuse {
        to.float(fuse);
    }
}

fn read_thing(from: &mut Reader<'_>, it: &mut Thing) -> Step<()> {
    it.body.at = read_flat(from)?;
    it.body.speed = read_flat(from)?;
    it.body.angle = read_wide(from)?;
    it.body.spin = read_wide(from)?;
    it.body.rested = read_wide(from)?;
    it.body.asleep = from.flag()?;
    it.y = from.float()?;
    it.rise = from.float()?;
    it.health = from.float()?;
    it.gone = from.flag()?;
    it.fuse = if from.flag()? { Some(from.float()?) } else { None };
    Ok(())
}

fn write_touches(to: &mut Writer, touches: &[Touch]) {
    to.count(touches.len());
    for it in touches {
        to.word(it.ids.0);
        to.word(it.ids.1);
        write_flat(to, it.normal);
        write_flat(to, it.impulses[0]);
        write_flat(to, it.impulses[1]);
    }
}

fn read_touches(from: &mut Reader<'_>) -> Step<Vec<Touch>> {
    let mut touches = Vec::new();
    for _ in 0..from.count(14)? {
        let first = from.word()?;
        let ids = (first, from.word()?);
        let normal = read_flat(from)?;
        let push = read_flat(from)?;
        touches.push(Touch { ids, normal, impulses: [push, read_flat(from)?] });
    }
    Ok(touches)
}

// Everything else.

fn write_missile(to: &mut Writer, it: &Missile) {
    to.vector(it.position);
    to.vector(it.velocity);
    to.float(it.life);
    to.float(it.trail);
    to.flag(it.grenade);
}

/// Only the player shoots outside of a match.
fn read_missile(from: &mut Reader<'_>) -> Step<Missile> {
    let position = from.vector()?;
    let velocity = from.vector()?;
    let life = from.float()?;
    let trail = from.float()?;
    Ok(Missile { position, velocity, life, trail, grenade: from.flag()?, owner: 0 })
}

fn read_pack(from: &mut Reader<'_>) -> Step<Pack> {
    let at = from.vector()?;
    let kind = from.below(kind::COUNT)? as u32;
    Ok(Pack { at, kind, lies: from.flag()? })
}

/// How much there is of everything, to tell a level from others.
fn sizes(place: &Place) -> [usize; 6] {
    [
        place.spawns.len(),
        place.pickups.len(),
        place.props.len(),
        place.doors.len(),
        place.lifts.len(),
        place.pods.len(),
    ]
}

fn write_clocks(to: &mut Writer, now: &Session) {
    to.float(now.noise);
    to.float(now.incubation);
    to.vector(now.pace);
    to.float(now.scald);
    to.float(now.helpless);
    to.float(now.spin);
    to.flag(now.briefed);
    to.count(now.dropped);
}

fn read_clocks(from: &mut Reader<'_>, now: &mut Session) -> Step<()> {
    now.noise = from.float()?;
    now.incubation = from.float()?;
    now.pace = from.vector()?;
    now.scald = from.float()?;
    now.helpless = from.float()?;
    now.spin = from.float()?;
    now.briefed = from.flag()?;
    now.dropped = from.word()? as usize;
    Ok(())
}

fn write_stock(to: &mut Writer, now: &Session) {
    for it in &now.missiles {
        write_missile(to, it);
    }
    for it in &now.packs {
        to.vector(it.at);
        to.word(it.kind);
        to.flag(it.lies);
    }
    for i in 0..now.taken.len() {
        to.flag(now.taken[i]);
        to.word(now.rounds[i]);
    }
    for list in [&now.charges, &now.tracks] {
        to.count(list.len());
        for at in list {
            to.vector(*at);
        }
    }
}

fn read_stock(from: &mut Reader<'_>, now: &mut Session) -> Step<()> {
    for i in 0..now.missiles.len() {
        now.missiles[i] = read_missile(from)?;
    }
    for i in 0..now.packs.len() {
        now.packs[i] = read_pack(from)?;
    }
    for i in 0..now.taken.len() {
        now.taken[i] = from.flag()?;
        now.rounds[i] = from.below(MOST_ROUNDS)? as u32;
    }
    for _ in 0..from.count(3)? {
        now.charges.push(from.vector()?);
    }
    for _ in 0..from.count(3)? {
        now.tracks.push(from.vector()?);
    }
    Ok(())
}

fn write_machines(to: &mut Writer, now: &Session) {
    for it in &now.doors {
        to.flag(it.opening);
        to.float(it.part);
    }
    for it in &now.rides {
        to.float(it.up);
        to.float(it.along);
    }
    for crack in &now.cracks {
        to.float(*crack);
    }
}

fn read_machines(from: &mut Reader<'_>, now: &mut Session) -> Step<()> {
    for i in 0..now.doors.len() {
        let opening = from.flag()?;
        let part = from.float()?;
        if part < 0.0 || part > 1.0 {
            return Err(DAMAGED);
        }
        now.doors[i] = Leaf { opening, part };
    }
    for i in 0..now.rides.len() {
        let up = from.float()?;
        now.rides[i] = Ride { up, along: from.float()?, rise: 0.0, drift: 0.0 };
    }
    for i in 0..now.cracks.len() {
        now.cracks[i] = from.float()?;
    }
    Ok(())
}

/// Everything about a game that the other side doesn't know. Neither a match nor a challenge can be saved.
pub fn write(now: &Session, place: &Place) -> Step<Vec<u8>> {
    if now.arena.is_some() || now.run.is_some() {
        return Err("Only a campaign can be saved");
    }
    let mut to = Writer::new();
    for size in sizes(place) {
        to.count(size);
    }
    write_clocks(&mut to, now);
    for troop in &now.troops {
        if let Some(troop) = troop {
            write_troop(&mut to, troop);
        }
    }
    for body in &now.bodies {
        to.vector(body.lo);
        to.vector(body.hi);
    }
    for thing in &now.clutter.things {
        write_thing(&mut to, thing);
    }
    write_touches(&mut to, &now.clutter.touches);
    write_stock(&mut to, now);
    write_machines(&mut to, now);
    let bytes = to.bytes();
    // A game that has gone wrong must not replace a good one.
    read(&mut Reader::reply(&bytes), now.id, place)?;
    Ok(bytes)
}

/// Reads all of that into a new game on the same level.
pub fn read(from: &mut Reader<'_>, id: u32, place: &Place) -> Step<Session> {
    for size in sizes(place) {
        if from.word()? as usize != size {
            return Err(DAMAGED);
        }
    }
    let mut now = Session::new(id, place);
    read_clocks(from, &mut now)?;
    for level in 0..LEVELS {
        now.troops[level] = Some(read_troop(from, place, level)?);
    }
    for i in 0..now.bodies.len() {
        let lo = from.vector()?;
        now.bodies[i] = Obstacle { lo, hi: from.vector()? };
    }
    for i in 0..now.clutter.things.len() {
        read_thing(from, &mut now.clutter.things[i])?;
    }
    now.clutter.touches = read_touches(from)?;
    read_stock(from, &mut now)?;
    read_machines(from, &mut now)?;
    from.finish()?;
    Ok(now)
}
