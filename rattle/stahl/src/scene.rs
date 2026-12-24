//! Builds a level: its rooms and doors with everything in them, and the places of whoever fights
//! there. The rooms of the other levels only get what doesn't depend on being seen.

use crate::breeds::Breeds;
use crate::canvas::{Canvas, finish, motion};
use crate::doors;
use crate::entrances;
use crate::facade;
use crate::fit;
use crate::geometry::{Obstacle, Vec3, cos, low, sector_at, sin, vec3};
use crate::intake;
use crate::interior::{self, Claims};
use crate::kit::SIDES;
use crate::levels::ENTRANCES;
use crate::model::{LEVELS, Pickup, Spawn, Step, World, stage};
use crate::navigation::Grid;
use crate::pictures::{self, Picture};
use crate::place;
use crate::room::Room;
use crate::survey;
use crate::works;

const ARENA_ROOMS: usize = 8; // Of the reservoir. The arenas of the other levels have all rooms.

/// Where the player arrives on a level, and which way he looks. 0 is north.
#[derive(Clone, Copy)]
pub struct Arrival {
    pub feet: Vec3,
    pub yaw: f32,
}

/// What the game wants to have built.
pub struct Order {
    pub seed: u32,
    /// The only level whose geometry the game loads, if it doesn't load all.
    pub loaded: Option<usize>,
    /// The level of a deathmatch.
    pub arena: Option<usize>,
    /// The number under which the worker keeps the level.
    pub place: u32,
    pub arrivals: Vec<Arrival>,
    pub breeds: Breeds,
}

impl Order {
    /// Whether this is a deathmatch in the reservoir, which has rooms of its own.
    fn reservoir_match(&self) -> bool {
        match self.arena {
            Some(level) => level == stage::RESERVOIR,
            None => false,
        }
    }
}

pub struct Scene {
    pub canvas: Canvas,
    /// Whether each room belongs to the arena.
    pub open: Vec<bool>,
    pub pictures: Vec<Picture>,
    pub pickups: Vec<Pickup>,
    pub spawns: Vec<Spawn>,
    pub grid: Grid,
    /// The obstacles that somebody in each room can touch.
    pub solids: Vec<Vec<u32>>,
}

/// Who builds a room.
#[derive(Clone, Copy)]
enum Author {
    Interior,
    Entrance,
    CastingFloor,
    PumpHall,
    SidePump,
}

/// Gives each room to whoever builds it.
struct Foreman<'a> {
    world: &'a World,
    order: &'a Order,
    to: Canvas,
}

impl<'a> Foreman<'a> {
    fn visible(&self, room: usize) -> bool {
        match self.order.loaded {
            Some(level) => self.world.sectors[room].level == level,
            None => true,
        }
    }

    fn enter(&mut self, room: usize) -> Room<'a> {
        let visible = self.visible(room);
        self.to.enter(room, visible);
        Room::new(self.world, room)
    }

    fn author(&self, room: usize) -> Author {
        let level = self.world.sectors[room].level;
        let pumps = ENTRANCES[stage::RESERVOIR].start;
        if level < stage::RESERVOIR && room == ENTRANCES[level].start {
            return Author::Entrance;
        }
        if room == ENTRANCES[stage::FOUNDRY].exit && self.order.arena.is_none() {
            return Author::CastingFloor;
        }
        if room == pumps && self.order.reservoir_match() {
            return Author::SidePump;
        }
        for door in &self.world.doors {
            if (door.a == room && door.b == pumps) || (door.b == room && door.a == pumps) {
                return Author::PumpHall;
            }
        }
        Author::Interior
    }

    /// The first rooms of the first six levels.
    fn entrances(&mut self) {
        let room = self.enter(ENTRANCES[stage::BASE].start);
        intake::build(&mut self.to, &room);
        for level in stage::FOUNDRY..stage::RESERVOIR {
            let room = self.enter(ENTRANCES[level].start);
            entrances::build(&mut self.to, &room, self.order.arrivals[level].feet);
        }
    }

    fn rooms(&mut self) {
        let claims = claims(self.world);
        let seed = self.order.seed;
        for id in 0..self.world.sectors.len() {
            let author = self.author(id);
            if let Author::Entrance = author {
                continue;
            }
            let room = self.enter(id);
            let arrival = self.order.arrivals[room.s.level].feet;
            match author {
                Author::CastingFloor => works::casting_floor(&mut self.to, &room),
                Author::PumpHall => {
                    let hand = if seed % 2 == 1 { 1.0 } else { -1.0 };
                    works::pump_hall(&mut self.to, &room, hand, self.order.reservoir_match());
                }
                Author::SidePump => entrances::side_pump(&mut self.to, &room),
                _ => interior::build(&mut self.to, &room, seed, arrival, &claims[id]),
            }
        }
    }

    /// Decorates the finished rooms.
    fn reliefs(&mut self) {
        for id in 0..self.world.sectors.len() {
            if self.world.sectors[id].stairwell || id == ENTRANCES[stage::BASE].start {
                continue;
            }
            let bare_floor = match self.author(id) {
                Author::CastingFloor => false,
                _ => !self.to.has_pool(id),
            };
            let room = self.enter(id);
            facade::dress(&mut self.to, &room, bare_floor);
        }
    }

    /// A lamp and a split pipe over the place where the player arrives on each level.
    fn rigs(&mut self) {
        for level in 0..LEVELS {
            let arrival = self.order.arrivals[level];
            let room = self.enter(sector_at(&self.world.sectors, arrival.feet));
            let front = vec3(sin(arrival.yaw), 0.0, -cos(arrival.yaw));
            let mut at = arrival.feet.add(front.scale(4.5));
            if !room.s.contains(at.x, at.z, -2.0) {
                at = arrival.feet.add(front.scale(2.5));
            }
            at.y = low(room.s.roof - 0.75, room.s.base + 3.85);
            rig(&mut self.to, at, room.s.roof, level as u32);
        }
    }

    fn doors(&mut self, open: &[bool]) {
        let world = self.world;
        for id in 0..world.doors.len() {
            let door = &world.doors[id];
            let visible = self.visible(door.a) || self.visible(door.b);
            doors::build(&mut self.to, &world.sectors, id, door, visible);
            if open[door.a] != open[door.b] {
                doors::seal(&mut self.to, door);
            }
        }
    }

    fn pictures(&self) -> Vec<Picture> {
        let mut all = Vec::new();
        for id in 0..self.world.sectors.len() {
            if self.visible(id) {
                if let Some(picture) = pictures::hang(&Room::new(self.world, id)) {
                    all.push(picture);
                }
            }
        }
        all
    }
}

/// A lamp that hangs on wires. A cable swings from one of its ends once the lamp is broken.
fn rig(to: &mut Canvas, at: Vec3, roof: f32, level: u32) {
    to.rig(at);
    to.box_(finish::GUNMETAL, at.plus(0.0, 0.17, 0.0), vec3(1.78, 0.23, 0.51));
    for side in SIDES {
        let clamp = at.plus(side * 0.76, 0.06, 0.0);
        to.box_(finish::IRON, clamp, vec3(0.12, 0.29, 0.55));
        to.tube(finish::BLACK, clamp, vec3(clamp.x, roof, clamp.z), 0.036, 16);
    }
    // The near end of the pipe vents down the right side.
    let vent = at.plus(1.13, 0.39, 0.0);
    to.tube(finish::IRON, vent, vent.plus(-2.45, 0.0, 0.0), 0.1, 16);
    to.tube(finish::COPPER, vent, vent.plus(-0.1, 0.0, 0.0), 0.14, 16);
    to.tube(finish::BLACK, vent, vent.plus(0.012, 0.0, 0.0), 0.08, 16);
    to.group(motion::PENDANT, level, vec3(0.0, 0.0, 0.0));
    to.box_(finish::ARC, at, vec3(1.44, 0.13, 0.36));
    to.group(motion::CABLE, level, at.plus(-0.86, 0.1, 0.0));
    let bends = [vec3(0.0, 0.0, 0.0), vec3(-0.09, -1.45, 0.0), vec3(0.04, -2.16, 0.0), vec3(0.05, -2.25, 0.0)];
    to.tube(finish::BLACK, bends[0], bends[1], 0.032, 16);
    to.tube(finish::BLACK, bends[1], bends[2], 0.033, 16);
    to.tube(finish::COPPER, bends[2], bends[3], 0.016, 16);
}

/// What the plan of the campaign has put into each room.
fn claims(world: &World) -> Vec<Claims> {
    let mut claims = Vec::new();
    for _ in 0..world.sectors.len() {
        claims.push(Claims { supplies: Vec::new(), patrols: Vec::new() });
    }
    for pickup in &world.pickups {
        let room = sector_at(&world.sectors, pickup.at);
        claims[room].supplies.push(pickup.at);
    }
    for spawn in &world.spawns {
        let room = sector_at(&world.sectors, spawn.post);
        claims[room].patrols.push((spawn.post, spawn.beat));
    }
    claims
}

/// The rooms of an arena. In the reservoir, these are the ones nearest to the entrance.
fn arena_rooms(world: &World, order: &Order) -> Vec<bool> {
    let small = order.reservoir_match();
    let mut open = vec![!small; world.sectors.len()];
    if !small {
        return open;
    }
    let mut queue = vec![ENTRANCES[stage::RESERVOIR].start];
    open[queue[0]] = true;
    let mut next = 0;
    while next < queue.len() && queue.len() < ARENA_ROOMS {
        let room = queue[next];
        next += 1;
        for door in &world.doors {
            if door.a != room && door.b != room {
                continue;
            }
            let other = if door.a == room { door.b } else { door.a };
            if !open[other] && queue.len() < ARENA_ROOMS {
                open[other] = true;
                queue.push(other);
            }
        }
    }
    open
}

/// The obstacles without the panels of the doors, which open for whoever walks up to them.
fn standing(canvas: &Canvas) -> Vec<Obstacle> {
    let mut all = Vec::new();
    let mut door = 0;
    for i in 0..canvas.obstacles.len() {
        if door < canvas.panels.len() && canvas.panels[door] == i {
            door += 1;
        } else {
            all.push(canvas.obstacles[i]);
        }
    }
    all
}

pub fn build(world: &World, order: &Order) -> Step<Scene> {
    let open = arena_rooms(world, order);
    let mut foreman = Foreman { world, order, to: Canvas::new() };
    foreman.entrances();
    foreman.rooms();
    foreman.reliefs();
    foreman.rigs();
    foreman.doors(&open);
    let pictures = foreman.pictures();
    let mut canvas = foreman.to;

    let (sectors, seed) = (&world.sectors, order.seed);
    let (mut pickups, mut spawns) = (world.pickups.clone(), world.spawns.clone());
    let solids = place::touching(sectors, &canvas.obstacles);
    let site = fit::Site::new(world, &canvas.obstacles, &solids);
    site.fit_props(seed, &mut canvas.props);
    site.fit_pickups(&canvas.props, &mut pickups);
    if let Some(level) = order.arena {
        fit::stock_arena(sectors, &open, level, seed, &mut pickups);
    }
    if let Some(hall) = canvas.pump {
        let landing = order.arrivals[stage::RESERVOIR].feet.plus(0.0, 0.0, -3.0);
        let annex = if order.reservoir_match() { Some(landing) } else { None };
        fit::stock_pump_hall(sectors, &open, &hall, annex, &mut pickups);
    }
    site.fit_patrols(&order.breeds, &canvas.props, &canvas.rotors, &mut spawns)?;

    let grid = survey::build(&survey::Site { level: order.loaded, sectors, obstacles: standing(&canvas) })?;
    Ok(Scene { canvas, open, pictures, pickups, spawns, grid, solids })
}
