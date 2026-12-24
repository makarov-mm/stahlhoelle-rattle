//! Finds free places in the finished rooms for enemies, supplies and loose things.

use crate::breeds::{Breeds, Build};
use crate::canvas::{Prop, Pump, Rotor};
use crate::geometry::{Door, Obstacle, Sector, TAU, Vec3, cos, hypot, magnitude, sector_at, sin};
use crate::model::{CRAWLER, Pickup, Spawn, Step, World, item, kind, stage};
use crate::random::Random;

const SPOKES: u32 = 16; // The directions in which to look for a place.
const DOOR_CLEARANCE: f32 = 3.2; // For somebody who walks up to a door.
/// In the rooms with lower numbers, the seed also shifts the loose things that aren't in the way.
const VARIED_ROOMS: usize = 118;

/// The rooms with their doors and obstacles.
pub struct Site<'a> {
    pub sectors: &'a [Sector],
    doors: Vec<Vec<Door>>,
    obstacles: &'a [Obstacle],
    /// The obstacles that somebody in each room can touch.
    solids: &'a [Vec<u32>],
}

/// Whether a box with a square base overlaps an obstacle's floor plan.
fn over(it: &Obstacle, at: Vec3, half: f32) -> bool {
    at.x + half > it.lo.x && at.x - half < it.hi.x && at.z + half > it.lo.z && at.z - half < it.hi.z
}

/// Whether a point is above an obstacle, or below it.
fn within(it: &Obstacle, at: Vec3) -> bool {
    at.x >= it.lo.x && at.x <= it.hi.x && at.z >= it.lo.z && at.z <= it.hi.z
}

fn spoke(centre: Vec3, radius: f32, angle: f32) -> Vec3 {
    centre.plus(radius * cos(angle), 0.0, radius * sin(angle))
}

/// Places on circles a metre apart around a point, from the nearest on.
fn circles(from: Vec3, reach: u32) -> Vec<Vec3> {
    let mut places = Vec::new();
    for radius in 1..reach + 1 {
        for i in 0..SPOKES {
            places.push(spoke(from, radius as f32, i as f32 * TAU / SPOKES as f32));
        }
    }
    places
}

fn empty_lists<T>(count: usize) -> Vec<Vec<T>> {
    let mut lists = Vec::new();
    for _ in 0..count {
        lists.push(Vec::new());
    }
    lists
}

impl<'a> Site<'a> {
    pub fn new(world: &'a World, obstacles: &'a [Obstacle], solids: &'a [Vec<u32>]) -> Site<'a> {
        let mut doors = Vec::new();
        for id in 0..world.sectors.len() {
            let mut mine = Vec::new();
            for door in &world.doors {
                if door.a == id || door.b == id {
                    mine.push(*door);
                }
            }
            doors.push(mine);
        }
        Site { sectors: &world.sectors, doors, obstacles, solids }
    }

    fn near_door(&self, room: usize, at: Vec3, distance: f32) -> bool {
        for door in &self.doors[room] {
            if door.distance(at) < distance {
                return true;
            }
        }
        false
    }

    // Loose things.

    fn prop_fits(&self, room: usize, prop: &Prop, at: Vec3) -> bool {
        if !self.sectors[room].contains(at.x, at.z, -(prop.half + 0.5)) {
            return false;
        }
        if self.near_door(room, at, DOOR_CLEARANCE + prop.half) {
            return false;
        }
        for id in &self.solids[room] {
            let it = &self.obstacles[*id as usize];
            if it.hi.y > at.y + 0.15 && it.lo.y < at.y + prop.height && over(it, at, prop.half) {
                return false;
            }
        }
        true
    }

    /// Whether the whole base stands on one floor.
    fn supported(&self, room: usize, at: Vec3, half: f32) -> bool {
        for id in &self.solids[room] {
            let floor = &self.obstacles[*id as usize];
            if magnitude(floor.hi.y - at.y) < 0.06
                && within(floor, at.plus(-half, 0.0, -half))
                && within(floor, at.plus(half, 0.0, half))
            {
                return true;
            }
        }
        false
    }

    /// Moves loose things out of the way of the doors, and some others at random.
    pub fn fit_props(&self, seed: u32, props: &mut Vec<Prop>) {
        for i in 0..props.len() {
            let prop = props[i];
            let room = sector_at(self.sectors, prop.base);
            if self.near_door(room, prop.base, DOOR_CLEARANCE + prop.half) {
                for at in circles(prop.base, 16) {
                    if self.prop_fits(room, &prop, at) {
                        props[i].base = at;
                        break;
                    }
                }
                continue;
            }
            if room >= VARIED_ROOMS {
                continue;
            }
            let draw = (seed ^ (i as u32).wrapping_mul(2654435761)) % 97;
            let at = spoke(prop.base, 1.7, TAU * draw as f32 / 97.0);
            if self.supported(room, at, prop.half) && self.prop_fits(room, &prop, at) && alone(props, i, at) {
                props[i].base = at;
            }
        }
    }

    // Supplies.

    /// Whether there is solid ground, with nothing on it up to a height.
    fn clear(&self, room: usize, at: Vec3, half: f32, up: (f32, f32), tolerance: f32) -> bool {
        let mut floor = false;
        for id in &self.solids[room] {
            let it = &self.obstacles[*id as usize];
            if !over(it, at, half) {
                continue;
            }
            if it.lo.y < at.y + up.1 && it.hi.y > at.y + up.0 {
                return false;
            }
            if magnitude(it.hi.y - at.y) < tolerance && within(it, at) {
                floor = true;
            }
        }
        floor
    }

    fn pickup_fits(&self, room: usize, props: &[Prop], placed: &[Vec3], at: Vec3) -> bool {
        if !self.sectors[room].contains(at.x, at.z, -1.2) || self.near_door(room, at, 2.5) {
            return false;
        }
        for other in placed {
            if other.sub(at).length() < 3.0 {
                return false;
            }
        }
        if !self.clear(room, at, 0.42, (0.16, 1.6), 0.12) {
            return false;
        }
        for prop in props {
            if prop.base.sub(at).length() < prop.half + 0.7 {
                return false;
            }
        }
        true
    }

    /// Moves supplies on a room's floor to solid ground, away from furniture, doors and pits.
    pub fn fit_pickups(&self, props: &[Prop], pickups: &mut Vec<Pickup>) {
        let mut placed: Vec<Vec<Vec3>> = empty_lists(self.sectors.len());
        for i in 0..pickups.len() {
            let mut at = pickups[i].at;
            let room = sector_at(self.sectors, at);
            let on_floor = magnitude(at.y - self.sectors[room].base) <= 0.1;
            if on_floor && !self.pickup_fits(room, props, &placed[room], at) {
                for other in circles(at, 33) {
                    if self.pickup_fits(room, props, &placed[room], other) {
                        at = other;
                        break;
                    }
                }
            }
            pickups[i].at = at;
            placed[room].push(at);
        }
    }

    // Enemies.

    fn patrol_fits(&self, room: usize, body: Build, others: &Others<'_>, at: Vec3) -> bool {
        let radius = body.half + 0.08;
        if !self.sectors[room].contains(at.x, at.z, -radius) {
            return false;
        }
        if !self.clear(room, at, radius, (0.035, body.height), 0.035) {
            return false;
        }
        for other in &others.stationed[room] {
            let (post, half) = *other;
            let delta = at.sub(post);
            if magnitude(delta.y) < 1.9 && hypot(delta.x, delta.z) < radius + half + 0.28 {
                return false;
            }
        }
        for prop in others.props {
            let delta = at.sub(prop.base);
            let reach = radius + prop.half;
            if magnitude(delta.y) < 1.6 && magnitude(delta.x) < reach && magnitude(delta.z) < reach {
                return false;
            }
        }
        for rotor in others.rotors {
            let delta = rotor.hub.sub(at);
            if rotor.room == room && magnitude(delta.y) < 1.7 && hypot(delta.x, delta.z) < 2.8 + radius {
                return false;
            }
        }
        true
    }

    /// The nearest place for a patrol, at its own height or on the room's floor.
    fn find_post(&self, room: usize, number: usize, body: Build, others: &Others<'_>, post: Vec3) -> Option<Vec3> {
        if self.patrol_fits(room, body, others, post) {
            return Some(post);
        }
        for height in [post.y, self.sectors[room].base] {
            for ring in 0..19 {
                for i in 0..SPOKES {
                    let turn = i as f32 + (number % 7) as f32 * 0.13;
                    let mut at = spoke(post, ring as f32, turn * TAU / SPOKES as f32);
                    at.y = height;
                    if self.patrol_fits(room, body, others, at) {
                        return Some(at);
                    }
                }
            }
        }
        None
    }

    /// Posts each patrol where it can stand among the furniture and the others.
    pub fn fit_patrols(&self, breeds: &Breeds, props: &[Prop], rotors: &[Rotor], spawns: &mut Vec<Spawn>) -> Step<()> {
        let mut others = Others { stationed: empty_lists(self.sectors.len()), props, rotors };
        for i in 0..spawns.len() {
            let spawn = spawns[i];
            if spawn.kind == kind::ROTFISH {
                continue;
            }
            let room = sector_at(self.sectors, spawn.post);
            let body = breeds.of(spawn.kind, if spawn.crawler { CRAWLER } else { 0 }).build;
            let post = match self.find_post(room, i, body, &others, spawn.post) {
                Some(post) => post,
                None => return Err("A room has no place for a patrol"),
            };
            let beat = post.add(spawn.beat.sub(spawn.post));
            let free = self.patrol_fits(room, body, &others, beat)
                && self.patrol_fits(room, body, &others, post.add(beat).scale(0.5));
            spawns[i].post = post;
            spawns[i].beat = if free { beat } else { post };
            others.stationed[room].push((post, body.half));
        }
        Ok(())
    }
}

/// What a patrol has to keep clear of besides the obstacles.
struct Others<'a> {
    /// The posts in each room, and half the widths of those who have them.
    stationed: Vec<Vec<(Vec3, f32)>>,
    props: &'a [Prop],
    rotors: &'a [Rotor],
}

fn alone(props: &[Prop], number: usize, at: Vec3) -> bool {
    for i in 0..props.len() {
        if i != number && at.sub(props[i].base).length() < props[number].half + props[i].half + 0.25 {
            return false;
        }
    }
    true
}

/// What lies about in a deathmatch, over and over.
const ARENA_STOCK: [u32; 16] = [
    item::SUPER_SHOTGUN,
    item::HEALTH,
    item::NAILGUN,
    item::ARMOUR,
    item::ROCKET_LAUNCHER,
    item::SHELLS,
    item::SUPER_NAILGUN,
    item::HEALTH,
    item::GRENADE_LAUNCHER,
    item::NAILS,
    item::THUNDERBOLT,
    item::ROCKETS,
    item::HEALTH,
    item::CELLS,
    item::SHOTGUN,
    item::SHELLS,
];

/// The numbers of the pickups in the open rooms of a level.
fn stock_of(sectors: &[Sector], open: &[bool], level: usize, pickups: &[Pickup]) -> Vec<usize> {
    let mut found = Vec::new();
    for i in 0..pickups.len() {
        let room = sector_at(sectors, pickups[i].at);
        if open[room] && sectors[room].level == level {
            found.push(i);
        }
    }
    found
}

/// Replaces the supplies of a deathmatch's level. `open` tells which rooms belong to the arena.
pub fn stock_arena(sectors: &[Sector], open: &[bool], level: usize, seed: u32, pickups: &mut Vec<Pickup>) {
    let mut spots = stock_of(sectors, open, level, pickups);
    let mut random = Random::new(seed);
    random.shuffle(&mut spots);
    for i in 0..spots.len() {
        let spot = spots[i];
        pickups[spot].item = ARENA_STOCK[i % ARENA_STOCK.len()];
    }
}

/// Moves some supplies of the reservoir into its pump hall. `annex` is where the first health of a
/// deathmatch goes.
pub fn stock_pump_hall(sectors: &[Sector], open: &[bool], hall: &Pump, annex: Option<Vec3>, pickups: &mut Vec<Pickup>) {
    let (treasure, first_aid) = match annex {
        Some(annex) => (item::ROCKET_LAUNCHER, annex),
        None => (item::SHELLS, hall.lower_cache.plus(0.0, 0.0, 1.2)),
    };
    let (mut cached, mut nails, mut healed) = (false, annex.is_none(), false);
    for i in stock_of(sectors, open, stage::RESERVOIR, pickups) {
        let it = pickups[i].item;
        if !cached && it == treasure {
            pickups[i].at = hall.lower_cache;
            cached = true;
        } else if !nails && it == item::NAILS {
            pickups[i].at = hall.overlook;
            nails = true;
        } else if !healed && it == item::HEALTH {
            pickups[i].at = first_aid;
            healed = true;
        }
    }
}
