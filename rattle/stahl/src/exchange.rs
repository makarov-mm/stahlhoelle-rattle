//! Requests about a game that somebody plays. The game tells what happens, and gets back what that has led
//! to and what it has to draw in another way.

use crate::arms::{AMMO, Kit, weapon};
use crate::blasts::Blast;
use crate::challenge::{Run, Trial, perk, trial};
use crate::contest::{self, PARTICIPANTS, Rules, Scenario, Wound, prepare};
use crate::geometry::{Vec3, vec3};
use crate::gunfire::Aim;
use crate::machines::risen;
use crate::model::{LEVELS, Step};
use crate::place::Place;
use crate::play::{Play, drained};
use crate::rivals::Fighter;
use crate::session::{DIFFICULTIES, Orders, Report, Session, Status};
use crate::walker::{Walker, Wish};
use crate::wire::{Reader, Writer};

const LONGEST: usize = 30; // Minutes.
const SKILLS: usize = 3;
const MOST_WAVES: usize = 1000; // Nobody gets so far.
const OFFERS: usize = 5;

/// What happens in a game.
#[derive(Clone, Copy)]
pub enum Event {
    /// Some seconds pass, with the player's feet in a place. He may walk on after that.
    Tick(f32, Vec3, Option<(Walker, Wish)>),
    /// He pulls the trigger.
    Fire(Aim),
    /// A challenge begins, or a match.
    Begin(Trial),
    Start(Rules),
    /// He uses whatever is in front of him in a challenge, or chooses one of the things that he is offered.
    Use(Vec3),
    Choose(usize, Vec3),
    /// Nothing. The game only wants to know everything again.
    Show,
    // The rest is for the checks of the game.
    Blast(Blast),
    Match(contest::Action),
}

pub struct Request {
    pub session: u32,
    pub place: u32,
    /// Whether this game is new, and whether the scene doesn't show it yet.
    pub fresh: bool,
    pub whole: bool,
    status: Status,
    orders: Orders,
    event: Event,
}

// Reading.

fn read_kit(from: &mut Reader<'_>) -> Step<Kit> {
    let mut kit = Kit::bare(from.float()?);
    kit.armour = from.float()?;
    for i in 0..AMMO {
        kit.rounds[i] = from.below(1000)? as u32;
    }
    for i in 0..weapon::COUNT {
        kit.owned[i] = from.flag()?;
    }
    kit.weapon = from.below(weapon::COUNT)?;
    Ok(kit)
}

fn read_status(from: &mut Reader<'_>) -> Step<Status> {
    let mut it = Status::start();
    it.kit = read_kit(from)?;
    it.keys = from.word()?;
    it.protection = from.float()?;
    it.elapsed = from.float()?;
    it.fade = from.float()?;
    it.dead = from.flag()?;
    it.complete = from.flag()?;
    it.pumping = from.float()?;
    it.pouring = from.float()?;
    it.message = from.float()?;
    it.broken = from.word()?;
    let low = from.word()? as u64;
    it.open = low | (from.word()? as u64) << 32;
    let here = from.flag()?;
    let feet = from.vector()?;
    it.feet = if here { Some(feet) } else { None };
    Ok(it)
}

fn read_orders(from: &mut Reader<'_>) -> Step<Orders> {
    let difficulty = from.below(DIFFICULTIES)?;
    let yaw = from.float()?;
    Ok(Orders { difficulty, yaw, skipped: from.float()? })
}

pub fn read_walker(from: &mut Reader<'_>) -> Step<Walker> {
    let feet = from.vector()?;
    let yaw = from.float()?;
    let rise = from.float()?;
    let drift = from.vector()?;
    let grounded = from.flag()?;
    let airborne = from.flag()?;
    let wading = from.flag()?;
    let ladder = from.float()?;
    let lag = from.float()?;
    let eager = from.float()?;
    let adrift = from.float()?;
    let leapt = from.flag()?;
    let landing = from.float()?;
    Ok(Walker { feet, yaw, rise, drift, grounded, airborne, wading, ladder, lag, eager, adrift, leapt, landing })
}

pub fn read_wish(from: &mut Reader<'_>) -> Step<Wish> {
    let strafe = from.float()?;
    let advance = from.float()?;
    let jump = from.flag()?;
    Ok(Wish { strafe, advance, jump, sneak: from.flag()? })
}

fn read_tick(from: &mut Reader<'_>) -> Step<Event> {
    let dt = from.float()?;
    let feet = from.vector()?;
    if !from.flag()? {
        return Ok(Event::Tick(dt, feet, None));
    }
    let walker = read_walker(from)?;
    Ok(Event::Tick(dt, feet, Some((walker, read_wish(from)?))))
}

fn read_aim(from: &mut Reader<'_>) -> Step<Aim> {
    let eye = from.vector()?;
    let forward = from.vector()?;
    let right = from.vector()?;
    Ok(Aim { eye, forward, right, up: from.vector()? })
}

fn read_trial(from: &mut Reader<'_>) -> Step<Trial> {
    let kind = from.below(trial::COUNT)?;
    let seed = from.word()?;
    let level = from.below(LEVELS)?;
    let gift = from.below(perk::REPAIR + 2)?;
    let wave = from.below(MOST_WAVES)? as u32 + 1;
    Ok(Trial { kind, seed, level, gift, wave, arrival: from.vector()? })
}

fn read_rules(from: &mut Reader<'_>) -> Step<Rules> {
    let level = from.below(LEVELS)?;
    let seed = from.word()?;
    let infection = from.flag()?;
    let minutes = from.below(LONGEST)? + 1;
    let bots = from.below(PARTICIPANTS - 1)? + 1;
    let skill = from.below(SKILLS)?;
    Ok(Rules { level, seed, infection, minutes, bots, skill, arrival: from.vector()? })
}

fn read_blast(from: &mut Reader<'_>) -> Step<Blast> {
    let centre = from.vector()?;
    let radius = from.float()?;
    Ok(Blast::new(centre, radius, from.float()?))
}

/// The number of a fighter counted from 1, or 0 for none.
fn read_fighter(from: &mut Reader<'_>) -> Step<Option<usize>> {
    let number = from.below(PARTICIPANTS + 1)?;
    Ok(if number == 0 { None } else { Some(number - 1) })
}

fn read_scenario(from: &mut Reader<'_>) -> Step<Scenario> {
    let who = from.below(PARTICIPANTS)?;
    let feet = from.vector()?;
    let yaw = from.float()?;
    let away = from.float()?;
    let reload = from.float()?;
    Ok(Scenario { who, feet, yaw, away, reload, hold: from.float()? })
}

fn read_event(from: &mut Reader<'_>) -> Step<Event> {
    Ok(match from.word()? {
        1 => read_tick(from)?,
        2 => Event::Fire(read_aim(from)?),
        3 => Event::Begin(read_trial(from)?),
        4 => Event::Start(read_rules(from)?),
        5 => Event::Use(from.vector()?),
        6 => {
            let index = from.below(OFFERS)?;
            Event::Choose(index, from.vector()?)
        }
        7 => Event::Show,
        8 => Event::Blast(read_blast(from)?),
        9 => {
            let victim = from.below(PARTICIPANTS)?;
            let shooter = read_fighter(from)?;
            let damage = from.float()?;
            Event::Match(contest::Action::Harm(Wound { victim, shooter, damage, from: None }))
        }
        10 => {
            let source = from.below(PARTICIPANTS)?;
            let at = from.vector()?;
            Event::Match(contest::Action::Hear(source, at, from.float()?))
        }
        11 => Event::Match(contest::Action::Arrange(read_scenario(from)?)),
        _ => return Err("Unknown event in a request"),
    })
}

pub fn read(from: &mut Reader<'_>) -> Step<Request> {
    let session = from.word()?;
    let place = from.word()?;
    let fresh = from.flag()?;
    let whole = from.flag()?;
    let status = read_status(from)?;
    let orders = read_orders(from)?;
    Ok(Request { session, place, fresh, whole, status, orders, event: read_event(from)? })
}

// Writing.

fn write_status(to: &mut Writer, it: &Status) {
    to.float(it.kit.health);
    to.float(it.kit.armour);
    for rounds in it.kit.rounds {
        to.word(rounds);
    }
    for owned in it.kit.owned {
        to.flag(owned);
    }
    to.count(it.kit.weapon);
    to.word(it.keys);
    to.float(it.protection);
    to.float(it.elapsed);
    to.float(it.fade);
    to.flag(it.dead);
    to.flag(it.complete);
    to.float(it.pumping);
    to.float(it.pouring);
    to.float(it.message);
    to.word(it.broken);
    to.word(it.open as u32);
    to.word((it.open >> 32) as u32);
    to.flag(it.feet.is_some());
    to.vector(match it.feet {
        Some(feet) => feet,
        None => vec3(0.0, 0.0, 0.0),
    });
}

pub fn write_walker(to: &mut Writer, it: &Walker) {
    to.vector(it.feet);
    to.float(it.yaw);
    to.float(it.rise);
    to.vector(it.drift);
    to.flag(it.grounded);
    to.flag(it.airborne);
    to.flag(it.wading);
    to.float(it.ladder);
    to.float(it.lag);
    to.float(it.eager);
    to.float(it.adrift);
    to.flag(it.leapt);
    to.float(it.landing);
}

/// A number counted from 1, or 0 for none.
fn write_number(to: &mut Writer, number: Option<usize>) {
    match number {
        Some(number) => to.count(number + 1),
        None => to.word(0),
    }
}

/// What has happened to the player.
fn write_fate(to: &mut Writer, it: &Report) {
    to.float(it.damage);
    to.flag(it.from.is_some());
    if let Some(from) = it.from {
        to.vector(from);
    }
    to.flag(it.scalded);
    to.flag(it.struck);
    to.flag(it.felled);
    to.float(it.jolt);
    to.word(it.kills);
    to.word(it.items);
    write_number(to, it.refused);
    let (message, detail) = match it.message {
        Some(message) => message,
        None => (0, 0),
    };
    to.word(message);
    to.word(detail);
    to.flag(it.raised);
    write_number(to, it.stowed);
    to.flag(it.started);
    to.count(it.takes.len());
    for take in &it.takes {
        to.word(*take);
    }
}

/// What can be seen and heard for a moment.
fn write_sights(to: &mut Writer, it: &Report) {
    to.count(it.heard.len());
    for sound in &it.heard {
        to.word(sound.noise);
        to.vector(sound.at);
        to.word(sound.voice);
    }
    to.count(it.steps.len());
    for step in &it.steps {
        to.vector(step.0);
        to.flag(step.1);
    }
    to.count(it.volleys.len());
    for volley in &it.volleys {
        to.count(volley.0);
        to.vector(volley.1);
    }
    to.count(it.treads.len());
    for tread in &it.treads {
        to.word(tread.0);
        to.vector(tread.1);
    }
    to.count(it.effects.len());
    for effect in &it.effects {
        to.word(effect.kind);
        to.vector(effect.at);
        to.vector(effect.way);
        to.float(effect.value);
    }
}

/// Where the doors and lifts are now. Doors are only listed if the game doesn't know that yet.
fn write_machines(to: &mut Writer, now: &mut Session, whole: bool) {
    let mut moved = Vec::new();
    for i in 0..now.doors.len() {
        let lift = risen(now.doors[i].part);
        if whole || lift != now.drawn.doors[i] {
            now.drawn.doors[i] = lift;
            moved.push((i, lift));
        }
    }
    to.count(moved.len());
    for door in &moved {
        to.count(door.0);
        to.float(door.1);
    }
    to.count(now.rides.len());
    for ride in &now.rides {
        to.float(ride.up);
        to.float(ride.along);
    }
}

/// The boxes of the enemies, and how things are drawn: what has changed, or everything. A match has no enemies.
fn write_drawn(to: &mut Writer, now: &Session, done: &Report, whole: bool) {
    let (mut bodies, mut drawn) = (Vec::new(), Vec::new());
    if whole {
        if now.arena.is_none() {
            for i in 0..now.bodies.len() {
                bodies.push(i);
            }
        }
        for group in 0..now.drawn.placements.len() {
            for number in 0..now.drawn.placements[group].len() {
                if now.drawn.placements[group][number].is_some() {
                    drawn.push((group, number));
                }
            }
        }
    }
    let bodies = if whole { &bodies } else { &done.bodies };
    to.count(bodies.len());
    for number in bodies {
        to.count(*number);
        to.vector(now.bodies[*number].lo);
        to.vector(now.bodies[*number].hi);
    }
    let drawn = if whole { &drawn } else { &done.drawn };
    to.count(drawn.len());
    for it in drawn {
        to.count(it.0);
        to.count(it.1);
        if let Some(placement) = &now.drawn.placements[it.0][it.1] {
            to.placement(placement);
        }
    }
}

fn write_fighters(to: &mut Writer, fighters: &[Fighter]) {
    to.count(fighters.len());
    for it in fighters {
        to.vector(it.feet);
        to.flag(it.alive());
        to.flag(it.infected);
        to.word(it.frags as u32);
        to.count(it.deaths);
    }
}

/// How it stands with the enemies on the player's level and on all others, and with the boss of a wave.
fn write_count(to: &mut Writer, play: &Play<'_>) {
    let level = play.level();
    let count = play.count(level);
    to.count(count.all);
    to.count(count.fallen);
    to.count(count.standing);
    to.count(count.guards);
    let mut fallen = 0;
    for level in 0..LEVELS {
        fallen += play.count(level).fallen;
    }
    to.count(fallen);
    to.flag(play.portal_ready(level));
    let boss = play.boss(level);
    to.flag(boss.is_some());
    if let Some(boss) = boss {
        to.count(boss.0);
        to.float(boss.1);
    }
}

/// How a challenge stands, and what the player should do next.
fn write_run(to: &mut Writer, play: &Play<'_>, run: &Run, feet: Vec3) {
    to.word(run.seed);
    to.count(run.level);
    to.word(run.floor);
    to.word(run.wave);
    to.word(run.kills);
    to.word(run.cleared);
    to.word(run.credits);
    to.word(run.loot);
    to.word(run.score());
    to.float(run.seconds as f32);
    let (won, why) = run.verdict();
    to.word(why);
    to.flag(won);
    to.flag(run.between);
    to.flag(run.halts());
    for choice in run.choices {
        to.count(choice);
    }
    to.word(run.curses);
    to.count(run.done);
    to.count(run.targets.len());
    to.float(run.charge);
    to.flag(run.light);
    to.flag(run.dark);
    to.flag(run.lockdown());
    to.word(run.event);
    to.float(run.reload);
    to.flag(play.done.siren);
    let advice = play.advise(run, feet);
    to.word(advice.kind);
    to.vector(advice.goal);
    to.word(advice.distance);
    to.word(advice.home);
}

/// The challenge, seen from where the player is now.
fn write_challenge(to: &mut Writer, play: &Play<'_>, feet: Vec3) {
    to.flag(play.now.run.is_some());
    if let Some(run) = &play.now.run {
        write_run(to, play, run, feet);
    }
}

fn write(play: Play<'_>, answer: u32, walker: Option<Walker>, feet: Vec3, whole: bool) -> Vec<u8> {
    let mut to = Writer::new();
    to.word(answer);
    write_status(&mut to, &play.status);
    write_count(&mut to, &play);
    write_fate(&mut to, &play.done);
    write_challenge(&mut to, &play, feet);
    write_sights(&mut to, &play.done);
    to.float(drained(play.status.pumping));
    let (now, done) = (play.now, play.done);
    write_machines(&mut to, now, whole);
    write_drawn(&mut to, now, &done, whole);
    to.flag(walker.is_some());
    if let Some(walker) = &walker {
        write_walker(&mut to, walker);
    }
    to.flag(now.arena.is_some());
    if let Some(arena) = &now.arena {
        to.float(if arena.left > 0.0 { arena.left as f32 } else { 0.0 });
        to.float(arena.fighters[0].changing);
        write_fighters(&mut to, &arena.fighters);
    }
    to.bytes()
}

/// Whom each fighter sees, what he remembers, where he goes and how he is, with the seconds that he has
/// waited in his cover and whether he peeks out. Only the checks of the game want to know that.
pub fn write_minds(session: &Session) -> Step<Vec<u8>> {
    let arena = match &session.arena {
        Some(arena) => arena,
        None => return Err("No match takes place in this game"),
    };
    let mut to = Writer::new();
    to.count(arena.fighters.len());
    for it in &arena.fighters {
        write_number(&mut to, it.mind.target);
        to.float(it.mind.memory);
        to.vector(it.mind.contact);
        to.vector(it.mind.goal);
        to.float(it.kit.health);
        to.float(it.reload);
        to.flag(it.mind.cover.is_some());
        if let Some(cover) = it.mind.cover {
            to.float(cover.waited);
            to.flag(cover.peeking);
        }
    }
    Ok(to.bytes())
}

/// Whether an event only has fighters who take part.
fn sound(now: &Session, event: &Event) -> bool {
    let count = match &now.arena {
        Some(arena) => arena.fighters.len(),
        None => 0,
    };
    match event {
        Event::Match(contest::Action::Harm(it)) => {
            it.victim < count
                && match it.shooter {
                    Some(shooter) => shooter < count,
                    None => true,
                }
        }
        Event::Match(contest::Action::Hear(source, _, _)) => *source < count,
        Event::Match(contest::Action::Arrange(it)) => it.who < count,
        _ => true,
    }
}

/// Lets some time pass, and then the player take a step.
fn pass(play: &mut Play<'_>, dt: f32, feet: Vec3, walks: Option<(Walker, Wish)>) -> Option<Walker> {
    play.catch_up();
    play.tick(feet, dt);
    if dt > 0.0 {
        play.judge(feet, dt);
    }
    let mut walker = None;
    if let Some((mut body, wish)) = walks {
        play.walk(&mut body, wish, dt);
        walker = Some(body);
    }
    play.now.shove = vec3(0.0, 0.0, 0.0);
    walker
}

pub fn carry_out(place: &mut Place, now: &mut Session, it: Request) -> Step<Vec<u8>> {
    if !sound(now, &it.event) {
        return Err("Number out of range in a request");
    }
    if let Event::Start(rules) = it.event {
        now.arena = Some(prepare(place, &rules));
    }
    let mut play = Play::new(place, now, it.status, it.orders);
    let (mut answer, mut walker, mut feet) = (0, None, None);
    match it.event {
        Event::Tick(dt, from, walks) => walker = pass(&mut play, dt, from, walks),
        Event::Fire(aim) => answer = play.fire(aim) as u32,
        Event::Begin(trial) => play.begin(trial),
        Event::Use(at) => {
            answer = play.operate(at);
            feet = Some(at);
        }
        Event::Choose(index, at) => {
            answer = play.choose(index, at) as u32;
            feet = Some(at);
        }
        Event::Blast(blast) => play.explode(blast),
        Event::Match(contest::Action::Harm(wound)) => play.harm(wound),
        Event::Match(action) => {
            play.bout(action);
        }
        Event::Start(_) | Event::Show => {}
    }
    if let Some(walker) = &walker {
        feet = Some(walker.feet);
    }
    let feet = match feet {
        Some(feet) => feet,
        None => play.feet(),
    };
    Ok(write(play, answer, walker, feet, it.whole))
}
