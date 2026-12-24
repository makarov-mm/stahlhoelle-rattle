//! A built level as those who fight there know it: its rooms, what stands in them and the ways
//! between them.

use crate::breeds::Breeds;
use crate::canvas::{Pool, Pump};
use crate::enemies::Troop;
use crate::geometry::{DOOR_HEIGHT, Door, Obstacle, Rect, Sector, Vec3, high, low, magnitude, sector_at, vec3};
use crate::intake;
use crate::model::{LEVELS, Pickup, Spawn, Step};
use crate::navigation::Navigator;
use crate::raster::Raster;
use crate::rivals::Arena;

/// What somebody steps on: the numbers of the game's `StepSurface`.
pub mod surface {
    pub const AIR: u32 = 0;
    pub const CONCRETE: u32 = 1;
    pub const METAL: u32 = 2;
    pub const WATER: u32 = 3;
}

/// What a ray meets.
#[derive(Clone, Copy)]
pub struct Hit {
    pub distance: f32,
    /// The number of the obstacle, which doesn't count if the ray has met nothing.
    pub obstacle: usize,
    pub normal: Vec3,
}

pub struct Place {
    pub id: u32,
    /// Of the campaign.
    pub seed: u32,
    pub sectors: Vec<Sector>,
    plan: Raster,
    /// Whether each room belongs to the arena of a deathmatch.
    pub open: Vec<bool>,
    /// Whether each pair of rooms shares a door.
    joined: Vec<bool>,
    doors: Vec<Door>,
    /// The doors of each room.
    exits: Vec<Vec<usize>>,
    /// The numbers of the doors' panels among the obstacles.
    panels: Vec<usize>,
    obstacles: Vec<Obstacle>,
    /// Whether each obstacle rings under steps.
    metal: Vec<bool>,
    layout: Raster,
    /// The obstacles that have moved sideways, so that `layout` is wrong about them.
    strays: Vec<u32>,
    /// The obstacles that somebody in each room can touch.
    solids: Vec<Vec<u32>>,
    pub navigator: Navigator,
    pub spawns: Vec<Spawn>,
    /// The room of each spawn.
    pub homes: Vec<usize>,
    /// The spawns of each level.
    pub patrols: Vec<Vec<usize>>,
    pub pickups: Vec<Pickup>,
    /// The water in some rooms.
    pools: Vec<(usize, Pool)>,
    pub pump: Option<Pump>,
    pub breeds: Breeds,
    /// The enemies of a level as the last reply has described them.
    pub troop: Option<Troop>,
    /// The deathmatch that takes place here.
    pub arena: Option<Arena>,
}

/// What a place is made of.
pub struct Parts {
    pub id: u32,
    pub seed: u32,
    pub sectors: Vec<Sector>,
    pub open: Vec<bool>,
    pub doors: Vec<Door>,
    pub panels: Vec<usize>,
    pub obstacles: Vec<Obstacle>,
    /// The numbers of the obstacles that ring under steps.
    pub decks: Vec<usize>,
    pub solids: Vec<Vec<u32>>,
    pub navigator: Navigator,
    pub spawns: Vec<Spawn>,
    pub pickups: Vec<Pickup>,
    pub pools: Vec<(usize, Pool)>,
    pub pump: Option<Pump>,
    pub breeds: Breeds,
}

/// The obstacles within a metre of each room's floor plan.
pub fn touching(sectors: &[Sector], obstacles: &[Obstacle]) -> Vec<Vec<u32>> {
    let mut rooms = Vec::new();
    for room in sectors {
        let all = room.outline;
        let mut near = Vec::new();
        for i in 0..obstacles.len() {
            let it = &obstacles[i];
            if it.hi.x >= all.x0 - 1.0
                && it.lo.x <= all.x1 + 1.0
                && it.hi.z >= all.z0 - 1.0
                && it.lo.z <= all.z1 + 1.0
                && it.hi.y >= room.base - 2.5
                && it.lo.y <= room.roof + 2.5
            {
                near.push(i as u32);
            }
        }
        rooms.push(near);
    }
    rooms
}

fn shadow(it: &Obstacle) -> Rect {
    Rect { x0: it.lo.x, x1: it.hi.x, z0: it.lo.z, z1: it.hi.z }
}

/// The part of a ray within the two planes across one axis.
fn slab(origin: f32, direction: f32, lo: f32, hi: f32, part: (f32, f32)) -> Option<(f32, f32)> {
    if magnitude(direction) < 1e-6 {
        return if origin >= lo && origin <= hi { Some(part) } else { None };
    }
    let (a, b) = ((lo - origin) / direction, (hi - origin) / direction);
    let (enter, leave) = (high(part.0, low(a, b)), low(part.1, high(a, b)));
    if enter < leave { Some((enter, leave)) } else { None }
}

/// How far a ray gets before it enters a box, or `limit` if it doesn't before that.
pub fn entry(it: &Obstacle, origin: Vec3, direction: Vec3, limit: f32) -> f32 {
    let mut part = (0.0, limit);
    for (from, along, lo, hi) in [
        (origin.x, direction.x, it.lo.x, it.hi.x),
        (origin.y, direction.y, it.lo.y, it.hi.y),
        (origin.z, direction.z, it.lo.z, it.hi.z),
    ] {
        part = match slab(from, along, lo, hi, part) {
            Some(part) => part,
            None => return limit,
        };
    }
    part.0
}

/// The normal of the face that a point on a box is nearest to.
fn face(it: &Obstacle, p: Vec3) -> Vec3 {
    let faces = [
        (p.x - it.lo.x, vec3(-1.0, 0.0, 0.0)),
        (it.hi.x - p.x, vec3(1.0, 0.0, 0.0)),
        (p.y - it.lo.y, vec3(0.0, -1.0, 0.0)),
        (it.hi.y - p.y, vec3(0.0, 1.0, 0.0)),
        (p.z - it.lo.z, vec3(0.0, 0.0, -1.0)),
        (it.hi.z - p.z, vec3(0.0, 0.0, 1.0)),
    ];
    let (mut least, mut best) = (f32::MAX, faces[0].1);
    for (gap, normal) in faces {
        if magnitude(gap) < least {
            least = magnitude(gap);
            best = normal;
        }
    }
    best
}

/// Whether each room is another one or joined to it by a door, and the numbers of its doors.
fn join(rooms: usize, doors: &[Door]) -> (Vec<bool>, Vec<Vec<usize>>) {
    let (mut joined, mut exits) = (vec![false; rooms * rooms], Vec::new());
    for i in 0..rooms {
        joined[i * rooms + i] = true;
        exits.push(Vec::new());
    }
    for i in 0..doors.len() {
        let door = &doors[i];
        joined[door.a * rooms + door.b] = true;
        joined[door.b * rooms + door.a] = true;
        exits[door.a].push(i);
        exits[door.b].push(i);
    }
    (joined, exits)
}

/// The room of each enemy's post, and the numbers of the enemies on each level.
fn settle(sectors: &[Sector], spawns: &[Spawn]) -> (Vec<usize>, Vec<Vec<usize>>) {
    let (mut homes, mut patrols) = (Vec::new(), Vec::new());
    for _ in 0..LEVELS {
        patrols.push(Vec::new());
    }
    for i in 0..spawns.len() {
        let home = sector_at(sectors, spawns[i].post);
        homes.push(home);
        patrols[sectors[home].level].push(i);
    }
    (homes, patrols)
}

impl Place {
    pub fn new(from: Parts) -> Place {
        let (mut outlines, mut shadows) = (Vec::new(), Vec::new());
        for room in &from.sectors {
            outlines.push(room.outline);
        }
        for it in &from.obstacles {
            shadows.push(shadow(it));
        }
        let mut metal = vec![false; from.obstacles.len()];
        for deck in &from.decks {
            metal[*deck] = true;
        }
        let (joined, exits) = join(from.sectors.len(), &from.doors);
        let (homes, patrols) = settle(&from.sectors, &from.spawns);
        Place {
            id: from.id,
            seed: from.seed,
            plan: Raster::new(&outlines),
            sectors: from.sectors,
            open: from.open,
            joined,
            doors: from.doors,
            exits,
            panels: from.panels,
            layout: Raster::new(&shadows),
            obstacles: from.obstacles,
            metal,
            strays: Vec::new(),
            solids: from.solids,
            navigator: from.navigator,
            spawns: from.spawns,
            homes,
            patrols,
            pickups: from.pickups,
            pools: from.pools,
            pump: from.pump,
            breeds: from.breeds,
            troop: None,
            arena: None,
        }
    }

    /// Puts a door or a machine where it is now.
    pub fn shift(&mut self, number: usize, to: Obstacle) -> Step<()> {
        if number >= self.obstacles.len() {
            return Err("A level has no such obstacle");
        }
        let was = self.obstacles[number];
        let sideways = was.lo.x != to.lo.x || was.hi.x != to.hi.x || was.lo.z != to.lo.z || was.hi.z != to.hi.z;
        if sideways && !self.strayed(number as u32) {
            self.strays.push(number as u32);
        }
        self.obstacles[number] = to;
        Ok(())
    }

    fn strayed(&self, number: u32) -> bool {
        for stray in &self.strays {
            if *stray == number {
                return true;
            }
        }
        false
    }

    // Rooms.

    /// The room that holds a point, or the nearest one.
    pub fn room_at(&self, p: Vec3) -> usize {
        for id in self.plan.near(p.x, p.z) {
            let s = &self.sectors[*id as usize];
            if p.y >= s.base - 1.55 && p.y <= s.roof + 0.55 && s.contains(p.x, p.z, 0.0) {
                return *id as usize;
            }
        }
        sector_at(&self.sectors, p)
    }

    /// Whether two rooms share a door or are the same.
    pub fn adjoining(&self, a: usize, b: usize) -> bool {
        self.joined[a * self.sectors.len() + b]
    }

    /// A door that leads from one room straight into another one.
    pub fn door_between(&self, from: usize, to: usize) -> Option<Door> {
        for i in &self.exits[from] {
            if self.doors[*i].beyond(from) == to {
                return Some(self.doors[*i]);
            }
        }
        None
    }

    // Sounds.

    /// The share of a sound that gets through a door, depending on how far it is open.
    fn through(&self, door: usize) -> f32 {
        let lift = self.obstacles[self.panels[door]].lo.y - self.doors[door].base;
        0.24 + 0.66 * low(high(lift / DOOR_HEIGHT, 0.0), 1.0)
    }

    /// The share of a sound that arrives in another place of the same level.
    pub fn loudness(&self, source: Vec3, ear: Vec3) -> f32 {
        let (from, to) = (self.room_at(source), self.room_at(ear));
        if self.sectors[from].level != self.sectors[to].level {
            return 0.0;
        }
        if from == to {
            let line = source.sub(ear);
            let distance = line.length();
            let clear = distance < 0.1 || self.cast(ear, line.unit(), distance) >= distance - 0.15;
            return if clear { 1.0 } else { 0.62 };
        }
        let mut most = 0.0;
        for i in &self.exits[from] {
            let next = self.doors[*i].beyond(from);
            if next == to {
                most = high(most, self.through(*i));
            } else {
                for k in &self.exits[next] {
                    if self.doors[*k].beyond(next) == to {
                        most = high(most, 0.55 * self.through(*i) * self.through(*k));
                    }
                }
            }
        }
        most
    }

    /// What somebody steps on.
    pub fn surface(&self, feet: Vec3) -> u32 {
        let room = self.room_at(feet);
        if (room == 0 && intake::CHANNEL.covers(feet)) || self.in_water(room, feet) {
            return surface::WATER;
        }
        let (mut nearest, mut found) = (0.19, surface::AIR);
        for id in &self.solids[room] {
            let i = *id as usize;
            let it = &self.obstacles[i];
            let gap = magnitude(feet.y - it.hi.y);
            if gap < nearest
                && feet.x >= it.lo.x - 0.06
                && feet.x <= it.hi.x + 0.06
                && feet.z >= it.lo.z - 0.06
                && feet.z <= it.hi.z + 0.06
            {
                nearest = gap;
                found = if self.metal[i] { surface::METAL } else { surface::CONCRETE };
            }
        }
        found
    }

    fn in_water(&self, room: usize, feet: Vec3) -> bool {
        for it in &self.pools {
            if it.0 == room && it.1.covers(feet) {
                return true;
            }
        }
        false
    }

    // Obstacles.

    /// Whether a body with a square base would touch something above the height of a step.
    pub fn touches(&self, feet: Vec3, half: f32, height: f32) -> bool {
        for id in &self.solids[self.room_at(feet)] {
            let it = &self.obstacles[*id as usize];
            if it.hi.y > feet.y + 0.46
                && it.lo.y < feet.y + height
                && feet.x + half > it.lo.x
                && feet.x - half < it.hi.x
                && feet.z + half > it.lo.z
                && feet.z - half < it.hi.z
            {
                return true;
            }
        }
        false
    }

    /// The obstacles of a room, enlarged on all sides. Whether a line between two points misses them.
    pub fn sweep(&self, room: usize, from: Vec3, to: Vec3, pad: Vec3) -> bool {
        let delta = to.sub(from);
        let (span, direction) = (delta.length(), delta.unit());
        for id in &self.solids[room] {
            let it = &self.obstacles[*id as usize];
            let larger = Obstacle { lo: it.lo.sub(pad), hi: it.hi.add(pad) };
            if entry(&larger, from, direction, span) < span {
                return false;
            }
        }
        true
    }

    /// The room whose obstacles alone can stop a ray, if it stays in there.
    fn room_of_ray(&self, origin: Vec3, end: Vec3) -> Option<usize> {
        let room = self.room_at(origin);
        let s = &self.sectors[room];
        let (floor, top) = (s.base - 2.0, s.roof + 1.0);
        let inside = s.contains(origin.x, origin.z, 0.0)
            && s.contains(end.x, end.z, 0.0)
            && origin.y >= floor
            && origin.y <= top
            && end.y >= floor
            && end.y <= top;
        if inside { Some(room) } else { None }
    }

    /// Goes through some obstacles and keeps the first one that a ray meets.
    fn meet(&self, numbers: &[u32], origin: Vec3, direction: Vec3, limit: f32, hit: &mut Hit) {
        for number in numbers {
            let i = *number as usize;
            let distance = entry(&self.obstacles[i], origin, direction, limit);
            if distance < hit.distance || (distance < limit && distance == hit.distance && i < hit.obstacle) {
                hit.distance = distance;
                hit.obstacle = i;
            }
        }
    }

    fn first_hit(&self, origin: Vec3, direction: Vec3, limit: f32) -> Hit {
        let mut hit = Hit { distance: limit, obstacle: self.obstacles.len(), normal: vec3(0.0, 0.0, 0.0) };
        let end = origin.add(direction.scale(limit));
        match self.room_of_ray(origin, end) {
            Some(room) => self.meet(&self.solids[room], origin, direction, limit, &mut hit),
            None => {
                self.meet(&self.layout.along(origin, end), origin, direction, limit, &mut hit);
                self.meet(&self.strays, origin, direction, limit, &mut hit);
            }
        }
        hit
    }

    /// How far a ray gets before it meets an obstacle, or `limit`.
    pub fn cast(&self, origin: Vec3, direction: Vec3, limit: f32) -> f32 {
        self.first_hit(origin, direction, limit).distance
    }

    /// The same with the face that it meets.
    pub fn strike(&self, origin: Vec3, direction: Vec3, limit: f32) -> Option<Hit> {
        let mut hit = self.first_hit(origin, direction, limit);
        if hit.distance >= limit {
            return None;
        }
        hit.normal = face(&self.obstacles[hit.obstacle], origin.add(direction.scale(hit.distance)));
        Some(hit)
    }

    pub fn obstacle(&self, number: usize) -> Obstacle {
        self.obstacles[number]
    }

    // Ways.

    pub fn ground(&self, feet: Vec3) -> f32 {
        self.navigator.grid.ground(feet)
    }

    pub fn walkable(&self, a: Vec3, b: Vec3, radius: f32) -> bool {
        self.navigator.grid.walkable(a, b, radius)
    }

    /// The water in a room. That of the very first room has no part of its own.
    pub fn water(&self, room: usize) -> Pool {
        for it in &self.pools {
            if it.0 == room {
                return it.1;
            }
        }
        intake::CHANNEL
    }
}
