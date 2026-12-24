//! The bytes of requests and replies: 32-bit little-endian words, with floats as their bits. Only a
//! grid has lists of single bytes.

use crate::breeds::{Breeds, Build, act};
use crate::enemies::Placement;
use crate::exchange::{self, Request};
use crate::geometry::{Obstacle, Rect, Sector, Vec3, vec3};
use crate::levels::ENTRANCES;
use crate::model::{LEVELS, MUTANTS, Pickup, Step, World, kind};
use crate::navigation::Grid;
use crate::scene::{Arrival, Order, Scene};
use crate::walker::{Walker, Wish};

/// Raise this with `kProtocol` in `RattleLink.h`.
const PROTOCOL: u32 = 13;

pub enum Message<'a> {
    Campaign(u32),
    /// The number of a level or a game that nobody needs any longer.
    Forget(u32),
    Route(Query),
    Build(Order),
    Play(Request),
    /// The number of a game, and that of its level.
    Save(u32, u32),
    /// The same with everything that the worker has written about the game.
    Load(u32, u32, Reader<'a>),
    Walk(Stroll),
    /// The number of a level, and the bounds of its fish in each picture.
    Fish(u32, Vec<Obstacle>),
    /// The number of a level whose grid somebody wants to check, and that of a match with bots who think.
    Survey(u32),
    Minds(u32),
}

/// Somebody who only walks about on a level.
#[derive(Clone, Copy)]
pub struct Stroll {
    pub place: u32,
    pub walker: Walker,
    pub wish: Wish,
    pub dt: f32,
}

/// Somebody who looks for a way across a level.
#[derive(Clone, Copy)]
pub struct Query {
    pub place: u32,
    pub from: Vec3,
    pub to: Vec3,
    pub radius: f32,
}

pub struct Reader<'a> {
    bytes: &'a [u8],
    at: usize,
}

impl<'a> Reader<'a> {
    /// Reads a reply that isn't an error.
    pub fn reply(bytes: &'a [u8]) -> Reader<'a> {
        Reader { bytes, at: 4 }
    }

    pub fn word(&mut self) -> Step<u32> {
        let at = self.at;
        if self.bytes.len() - at < 4 {
            return Err("Truncated request");
        }
        self.at = at + 4;
        Ok(u32::from_le_bytes([self.bytes[at], self.bytes[at + 1], self.bytes[at + 2], self.bytes[at + 3]]))
    }

    pub fn below(&mut self, limit: usize) -> Step<usize> {
        let value = self.word()? as usize;
        if value < limit { Ok(value) } else { Err("Number out of range in a request") }
    }

    pub fn flag(&mut self) -> Step<bool> {
        Ok(self.below(2)? == 1)
    }

    /// The length of a list, each of whose entries takes some words.
    pub fn count(&mut self, words: usize) -> Step<usize> {
        let count = self.word()? as usize;
        if count <= (self.bytes.len() - self.at) / (4 * words) { Ok(count) } else { Err("Truncated request") }
    }

    pub fn float(&mut self) -> Step<f32> {
        let value = f32::from_bits(self.word()?);
        if value > -1.0e6 && value < 1.0e6 { Ok(value) } else { Err("Coordinate out of range in a request") }
    }

    pub fn vector(&mut self) -> Step<Vec3> {
        let x = self.float()?;
        let y = self.float()?;
        let z = self.float()?;
        Ok(vec3(x, y, z))
    }

    /// Whether everything has been read.
    pub fn finish(&self) -> Step<()> {
        if self.at == self.bytes.len() { Ok(()) } else { Err("Extra bytes after a request") }
    }
}

pub fn read_message(bytes: &[u8]) -> Step<Message<'_>> {
    let mut from = Reader { bytes, at: 0 };
    if from.word()? != PROTOCOL {
        return Err("The game and the worker use different protocols. Rebuild both");
    }
    let message = match from.word()? {
        1 => Message::Campaign(from.word()?),
        2 => Message::Forget(from.word()?),
        3 => Message::Route(read_query(&mut from)?),
        4 => Message::Build(read_order(&mut from)?),
        5 => Message::Play(exchange::read(&mut from)?),
        6 => {
            let session = from.word()?;
            Message::Save(session, from.word()?)
        }
        7 => {
            let session = from.word()?;
            let place = from.word()?;
            return Ok(Message::Load(session, place, from));
        }
        8 => Message::Walk(read_stroll(&mut from)?),
        9 => read_fish(&mut from)?,
        10 => Message::Survey(from.word()?),
        11 => Message::Minds(from.word()?),
        _ => return Err("Unknown kind of request"),
    };
    from.finish()?;
    Ok(message)
}

fn read_stroll(from: &mut Reader<'_>) -> Step<Stroll> {
    let place = from.word()?;
    let walker = exchange::read_walker(from)?;
    let wish = exchange::read_wish(from)?;
    Ok(Stroll { place, walker, wish, dt: from.float()? })
}

fn read_fish<'a>(from: &mut Reader<'_>) -> Step<Message<'a>> {
    let place = from.word()?;
    let mut bounds = Vec::new();
    for _ in 0..from.count(6)? {
        let lo = from.vector()?;
        bounds.push(Obstacle { lo, hi: from.vector()? });
    }
    Ok(Message::Fish(place, bounds))
}

/// The number of a level counted from 1, or 0 for none.
fn read_level(from: &mut Reader<'_>) -> Step<Option<usize>> {
    let number = from.below(LEVELS + 1)?;
    Ok(if number == 0 { None } else { Some(number - 1) })
}

fn read_order(from: &mut Reader<'_>) -> Step<Order> {
    let seed = from.word()?;
    let loaded = read_level(from)?;
    let arena = read_level(from)?;
    let place = from.word()?;
    let mut arrivals = Vec::new();
    for _ in 0..LEVELS {
        let feet = from.vector()?;
        let yaw = from.float()?;
        arrivals.push(Arrival { feet, yaw });
    }
    let mut builds = Vec::new();
    for _ in 0..kind::COUNT + MUTANTS {
        builds.push(read_build(from)?);
    }
    Ok(Order { seed, loaded, arena, place, arrivals, breeds: Breeds::new(&builds) })
}

fn read_build(from: &mut Reader<'_>) -> Step<Build> {
    let mut keys = [0; act::COUNT];
    for i in 0..keys.len() {
        keys[i] = from.below(256)? as u32;
        if keys[i] == 0 {
            return Err("A model without pictures of an act");
        }
    }
    let health = from.float()?;
    let half = from.float()?;
    let height = from.float()?;
    Ok(Build { keys, health, half, height })
}

fn read_query(from: &mut Reader<'_>) -> Step<Query> {
    let place = from.word()?;
    let start = from.vector()?;
    let to = from.vector()?;
    let radius = from.float()?;
    Ok(Query { place, from: start, to, radius })
}

pub struct Writer(Vec<u8>);

impl Writer {
    /// A reply to a request that the worker could fulfil.
    pub fn new() -> Writer {
        let mut to = Writer(Vec::new());
        to.word(0);
        to
    }

    pub fn bytes(self) -> Vec<u8> {
        self.0
    }

    pub fn word(&mut self, value: u32) {
        self.0.extend_from_slice(&value.to_le_bytes());
    }

    pub fn count(&mut self, value: usize) {
        self.word(value as u32);
    }

    pub fn flag(&mut self, value: bool) {
        self.word(value as u32);
    }

    pub fn float(&mut self, value: f32) {
        self.word(value.to_bits());
    }

    pub fn vector(&mut self, it: Vec3) {
        self.float(it.x);
        self.float(it.y);
        self.float(it.z);
    }

    pub fn placement(&mut self, it: &Placement) {
        self.flag(it.shown);
        self.word(it.picture);
        match it.room {
            Some(room) => self.count(room + 1),
            None => self.word(0),
        }
        self.vector(it.origin);
        self.vector(it.x);
        self.vector(it.y);
        self.vector(it.z);
    }

    fn rect(&mut self, it: Rect) {
        self.float(it.x0);
        self.float(it.x1);
        self.float(it.z0);
        self.float(it.z1);
    }

    fn sector(&mut self, it: &Sector) {
        self.word(it.style);
        self.rect(it.outline);
        self.float(it.roof);
        self.count(it.level);
        self.rect(it.bay);
        self.count(it.plots);
        self.rect(it.main);
        for plot in it.hall_plots {
            self.rect(plot);
        }
        self.float(it.base);
        self.word(it.storey as u32);
        self.word(it.stairwell as u32);
    }
}

pub fn write_error(why: &str) -> Vec<u8> {
    let mut to = Writer(Vec::new());
    to.word(1);
    to.0.extend_from_slice(why.as_bytes());
    to.0
}

pub fn write_done() -> Vec<u8> {
    Writer::new().bytes()
}

pub fn write_stroll(walker: &Walker) -> Vec<u8> {
    let mut to = Writer::new();
    exchange::write_walker(&mut to, walker);
    to.bytes()
}

/// Each cell has the number of its floors as a byte. The floors' heights follow, and then their
/// clearances as bytes.
pub fn write_grid(grid: &Grid) -> Vec<u8> {
    let mut to = Writer::new();
    to.float(grid.x);
    to.float(grid.z);
    to.word(grid.columns as u32);
    to.word(grid.rows as u32);
    to.count(grid.height.len());
    for i in 1..grid.first.len() {
        to.0.push((grid.first[i] - grid.first[i - 1]) as u8);
    }
    for height in &grid.height {
        to.float(*height);
    }
    to.0.extend_from_slice(&grid.clearance);
    to.0
}

fn write_pickups(to: &mut Writer, pickups: &[Pickup]) {
    to.count(pickups.len());
    for pickup in pickups {
        to.word(pickup.item);
        to.vector(pickup.at);
    }
}

/// The parts of the scene, and what has found its place there.
pub fn write_scene(scene: &Scene) -> Vec<u8> {
    let mut to = Writer::new();
    to.count(scene.canvas.words.len());
    for word in &scene.canvas.words {
        to.word(*word);
    }
    to.count(scene.canvas.decks.len());
    for deck in &scene.canvas.decks {
        to.count(*deck);
    }
    to.count(scene.open.len());
    for open in &scene.open {
        to.word(*open as u32);
    }
    to.count(scene.pictures.len());
    for picture in &scene.pictures {
        to.count(picture.room);
        to.vector(picture.at);
        to.vector(picture.normal);
    }
    to.count(scene.canvas.props.len());
    for prop in &scene.canvas.props {
        to.word(prop.kind);
        to.vector(prop.base);
        to.float(prop.half);
        to.float(prop.height);
    }
    write_pickups(&mut to, &scene.pickups);
    to.count(scene.spawns.len());
    for spawn in &scene.spawns {
        to.vector(spawn.post);
        to.vector(spawn.beat);
    }
    to.0
}

pub fn write_way(way: &[Vec3]) -> Vec<u8> {
    let mut to = Writer::new();
    to.count(way.len());
    for point in way {
        to.vector(*point);
    }
    to.0
}

pub fn write_world(world: &World) -> Vec<u8> {
    let mut to = Writer::new();
    to.count(world.sectors.len());
    for sector in &world.sectors {
        to.sector(sector);
    }
    to.count(world.doors.len());
    for door in &world.doors {
        to.count(door.a);
        to.count(door.b);
        to.float(door.x);
        to.float(door.z);
        to.word(door.along_x as u32);
        to.float(door.base);
    }
    for i in 0..LEVELS {
        to.count(ENTRANCES[i].start);
        to.count(ENTRANCES[i].guard);
        to.count(ENTRANCES[i].exit);
        to.count(world.locks[i]);
        to.vector(world.goals[i]);
    }
    to.count(world.spawns.len());
    for spawn in &world.spawns {
        to.word(spawn.kind);
        to.vector(spawn.post);
        to.vector(spawn.beat);
        to.word(spawn.guard as u32);
        to.word(spawn.crawler as u32);
    }
    write_pickups(&mut to, &world.pickups);
    to.0
}
