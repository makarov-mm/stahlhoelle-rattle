//! Requests about a deathmatch. The game tells what happens, and gets back what the fighters have done
//! and what can be seen of them. The worker keeps everything else.

use crate::arms::{AMMO, Kit, weapon};
use crate::contest::{Contest, PARTICIPANTS, Rules, Turn, prepare};
use crate::geometry::{Obstacle, Vec3};
use crate::model::{LEVELS, Step};
use crate::place::Place;
use crate::rivals::{Fighter, Mind, Outcome};
use crate::wire::{Reader, Writer, read_moved};

const LONGEST: usize = 30; // Minutes.
const SKILLS: usize = 3;

/// What happens in a match.
#[derive(Clone, Copy)]
pub enum Action {
    Start(Rules),
    Tick(Turn),
    /// Somebody has made a noise in a place, which carries as far as this.
    Hear(usize, Vec3, f32),
    Harm(Wound),
    /// The player has not survived the last wound, which he may owe to somebody.
    Fall(Option<usize>),
    // The rest is for the checks of the game.
    Arrange(Scenario),
    /// Somebody wants to know what is on the bots' minds.
    Ask,
}

/// Puts a bot somewhere, without anything on its mind.
#[derive(Clone, Copy)]
pub struct Scenario {
    who: usize,
    feet: Vec3,
    yaw: f32,
    /// The seconds for which it is away, can't shoot and stays where it is.
    away: f32,
    reload: f32,
    hold: f32,
}

#[derive(Clone, Copy)]
pub struct Wound {
    victim: usize,
    shooter: Option<usize>,
    damage: f32,
    /// Where it comes from, if not from the shooter himself.
    from: Option<Vec3>,
}

pub struct Bout {
    action: Action,
    pub place: u32,
    /// Where the doors and machines are now.
    moved: Vec<(usize, Obstacle)>,
}

/// The number of a fighter counted from 1, or 0 for none.
fn read_fighter(from: &mut Reader<'_>) -> Step<Option<usize>> {
    let number = from.below(PARTICIPANTS + 1)?;
    Ok(if number == 0 { None } else { Some(number - 1) })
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

fn write_kit(to: &mut Writer, kit: &Kit) {
    to.float(kit.health);
    to.float(kit.armour);
    for rounds in kit.rounds {
        to.word(rounds);
    }
    for owned in kit.owned {
        to.flag(owned);
    }
    to.count(kit.weapon);
}

fn read_turn(from: &mut Reader<'_>) -> Step<Turn> {
    let dt = from.float()?;
    let skipped = from.float()?;
    let feet = from.vector()?;
    let yaw = from.float()?;
    let dead = from.flag()?;
    Ok(Turn { dt, skipped, feet, yaw, dead, kit: read_kit(from)? })
}

fn read_wound(from: &mut Reader<'_>) -> Step<Wound> {
    let victim = from.below(PARTICIPANTS)?;
    let shooter = read_fighter(from)?;
    let damage = from.float()?;
    let source = if from.flag()? { Some(from.vector()?) } else { None };
    Ok(Wound { victim, shooter, damage, from: source })
}

fn read_scenario(from: &mut Reader<'_>) -> Step<Scenario> {
    let who = from.below(PARTICIPANTS)?;
    let feet = from.vector()?;
    let yaw = from.float()?;
    let away = from.float()?;
    let reload = from.float()?;
    Ok(Scenario { who, feet, yaw, away, reload, hold: from.float()? })
}

pub fn read(from: &mut Reader<'_>) -> Step<Bout> {
    let action = match from.word()? {
        1 => Action::Start(read_rules(from)?),
        2 => Action::Tick(read_turn(from)?),
        3 => {
            let source = from.below(PARTICIPANTS)?;
            let at = from.vector()?;
            Action::Hear(source, at, from.float()?)
        }
        4 => Action::Harm(read_wound(from)?),
        5 => Action::Fall(read_fighter(from)?),
        6 => Action::Arrange(read_scenario(from)?),
        7 => Action::Ask,
        _ => return Err("Unknown action in a request"),
    };
    let place = from.word()?;
    Ok(Bout { action, place, moved: read_moved(from)? })
}

fn write_fighter(to: &mut Writer, number: Option<usize>) {
    match number {
        Some(number) => to.count(number + 1),
        None => to.word(0),
    }
}

/// The wound of the player, and what else can be told in a few words.
fn write_events(to: &mut Writer, it: &Outcome) {
    to.float(it.damage);
    to.flag(it.from.is_some());
    if let Some(from) = it.from {
        to.vector(from);
    }
    write_fighter(to, it.carrier);
    to.count(it.falls.len());
    for fall in &it.falls {
        to.count(fall.0);
        write_fighter(to, fall.1);
    }
    to.count(it.steps.len());
    for step in &it.steps {
        to.word(step.0);
        to.vector(step.1);
    }
    to.count(it.items.len());
    for item in &it.items {
        to.word(*item);
    }
    to.count(it.shots.len());
    for shot in &it.shots {
        to.count(shot.who);
        to.count(shot.weapon);
        to.vector(shot.feet);
        to.vector(shot.forward);
        to.vector(shot.right);
    }
}

/// What has happened, the player's protection if he has appeared, his equipment if it has changed, and
/// what can be seen of the match.
fn write(contest: &Contest<'_>) -> Vec<u8> {
    let mut to = Writer::new();
    let (now, done) = (&contest.now, &contest.done);
    write_events(&mut to, done);
    to.flag(done.started);
    if done.started {
        to.float(now.fighters[0].shield);
    }
    let changed = done.started || !done.items.is_empty();
    to.flag(changed);
    if changed {
        write_kit(&mut to, &now.fighters[0].kit);
    }
    to.float(if now.left > 0.0 { now.left as f32 } else { 0.0 });
    to.float(now.fighters[0].changing);
    to.count(now.fighters.len());
    for it in &now.fighters {
        to.vector(it.feet);
        to.flag(it.alive());
        to.flag(it.infected);
        to.word(it.frags as u32);
        to.count(it.deaths);
    }
    to.count(done.drawn.len());
    for thing in &done.drawn {
        to.word(thing.0);
        to.count(thing.1);
        to.placement(&thing.2);
    }
    to.bytes()
}

/// Whom each fighter sees, what he remembers, where he goes and how he is, with the seconds that he has
/// waited in his cover and whether he peeks out.
fn write_minds(fighters: &[Fighter]) -> Vec<u8> {
    let mut to = Writer::new();
    to.count(fighters.len());
    for it in fighters {
        write_fighter(&mut to, it.mind.target);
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
    to.bytes()
}

/// Whether an action only has numbers of fighters who take part.
fn sound(action: Action, count: usize) -> bool {
    match action {
        Action::Hear(source, _, _) => source < count,
        Action::Harm(wound) => {
            wound.victim < count
                && match wound.shooter {
                    Some(shooter) => shooter < count,
                    None => true,
                }
        }
        Action::Fall(Some(shooter)) => shooter < count,
        Action::Arrange(it) => it.who < count,
        _ => true,
    }
}

fn arrange(it: &mut Fighter, scenario: &Scenario) {
    it.feet = scenario.feet;
    it.yaw = scenario.yaw;
    it.away = scenario.away;
    it.shield = 0.0;
    it.reload = scenario.reload;
    it.mind = Mind::new();
    it.mind.detour = scenario.hold;
}

fn perform(contest: &mut Contest<'_>, action: Action) -> Vec<u8> {
    match action {
        Action::Start(_) => {}
        Action::Tick(turn) => contest.tick(&turn),
        Action::Hear(source, at, range) => contest.hear(source, at, range),
        Action::Harm(wound) => contest.harm(wound.victim, wound.shooter, wound.damage, wound.from),
        Action::Fall(shooter) => contest.fall(0, shooter),
        Action::Arrange(scenario) => arrange(&mut contest.now.fighters[scenario.who], &scenario),
        Action::Ask => return write_minds(&contest.now.fighters),
    }
    write(contest)
}

pub fn carry_out(place: &mut Place, it: Bout) -> Step<Vec<u8>> {
    for (number, to) in it.moved {
        place.shift(number, to)?;
    }
    let arena = match it.action {
        Action::Start(rules) => prepare(place, &rules),
        _ => match place.arena.take() {
            Some(arena) => arena,
            None => return Err("No deathmatch takes place on this level"),
        },
    };
    let right = sound(it.action, arena.fighters.len());
    let mut contest = Contest::new(place, arena);
    let reply = if right { Ok(perform(&mut contest, it.action)) } else { Err("Number out of range in a request") };
    let arena = contest.now;
    place.arena = Some(arena);
    reply
}
