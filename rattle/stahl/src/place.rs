//! A built level as those who fight there know it: its rooms, what stands in them and the ways
//! between them.

use crate::breeds::Breeds;
use crate::canvas::{Barrier, Casting, Incubator, Lift, Pool, Prop, Pump, Rotor};
use crate::enemies::Placement;
use crate::geometry::{DOOR_HEIGHT, Door, Obstacle, Rect, Sector, Vec3, high, low, magnitude, sector_at, vec3};
use crate::intake;
use crate::machines::Ride;
use crate::model::{LEVELS, Pickup, Spawn, World};
use crate::navigation::Navigator;
use crate::raster::Raster;
use crate::scene::Scene;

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

/// A barrier that a machine moves, and where that stands at the start.
#[derive(Clone, Copy)]
pub struct Gate {
    pub barrier: Barrier,
    pub closed: Obstacle,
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
    pub doors: Vec<Door>,
    /// The doors of each room.
    pub exits: Vec<Vec<usize>>,
    /// The door on each level that is locked, and the portal.
    pub locks: [usize; LEVELS],
    pub goals: [Vec3; LEVELS],

    /// What stands there, with the machines and doors where they are now.
    pub obstacles: Vec<Obstacle>,
    /// Whether each obstacle rings under steps, and whether it belongs to a room's outer wall.
    metal: Vec<bool>,
    pub wall: Vec<bool>,
    layout: Raster,
    /// The obstacles that move sideways, so that `layout` is wrong about them.
    strays: Vec<u32>,
    /// The obstacles that somebody in each room can touch.
    pub solids: Vec<Vec<u32>>,
    /// The numbers of the doors' panels among the obstacles.
    pub panels: Vec<usize>,
    pub lifts: Vec<Lift>,
    pub rides: Vec<Ride>,
    pub gate: Option<Gate>,
    pub casting: Option<(Casting, Gate)>,
    /// The enemies who stand in the way, by the number of their spawn.
    pub bodies: Vec<Obstacle>,

    pub navigator: Navigator,
    pub spawns: Vec<Spawn>,
    /// The room of each spawn.
    pub homes: Vec<usize>,
    /// The spawns of each level.
    pub patrols: Vec<Vec<usize>>,
    pub pickups: Vec<Pickup>,
    /// The room of each item.
    pub shelves: Vec<usize>,
    pub props: Vec<Prop>,
    /// The water in some rooms.
    pub pools: Vec<(usize, Pool)>,
    pub ladders: Vec<Vec3>,
    pub rotors: Vec<Rotor>,
    pub pods: Vec<Incubator>,
    /// The lamp over the first landing of each level, with its room.
    pub rigs: Vec<(usize, Vec3)>,
    pub pump: Option<Pump>,
    pub breeds: Breeds,
    /// The bounds of a fish in each picture of it, if the game has told them.
    pub fish: Vec<Obstacle>,
    /// The number of the session whose machines and enemies are here now.
    pub guest: u32,
}

/// What a place is made of.
pub struct Parts {
    pub id: u32,
    pub seed: u32,
    pub world: World,
    pub scene: Scene,
    pub breeds: Breeds,
    /// The centimetres of free space that everybody needs.
    pub space: u8,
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

/// Marks some of the obstacles.
fn marked(count: usize, numbers: &[usize]) -> Vec<bool> {
    let mut marks = vec![false; count];
    for number in numbers {
        marks[*number] = true;
    }
    marks
}

fn shut(obstacles: &[Obstacle], barrier: Barrier) -> Gate {
    Gate { barrier, closed: obstacles[barrier.obstacle] }
}

fn plan(sectors: &[Sector]) -> Raster {
    let mut outlines = Vec::new();
    for room in sectors {
        outlines.push(room.outline);
    }
    Raster::new(&outlines)
}

fn layout(obstacles: &[Obstacle]) -> Raster {
    let mut shadows = Vec::new();
    for it in obstacles {
        shadows.push(shadow(it));
    }
    Raster::new(&shadows)
}

/// The lifts that leave the place that they have in the layout.
fn strays(lifts: &[Lift]) -> Vec<u32> {
    let mut strays = Vec::new();
    for lift in lifts {
        if lift.slide != 0.0 {
            strays.push(lift.obstacle as u32);
        }
    }
    strays
}

/// The room of each item.
fn shelves(sectors: &[Sector], pickups: &[Pickup]) -> Vec<usize> {
    let mut shelves = Vec::new();
    for pickup in pickups {
        shelves.push(sector_at(sectors, pickup.at));
    }
    shelves
}

impl Place {
    pub fn new(from: Parts) -> Place {
        let (world, scene) = (from.world, from.scene);
        let canvas = scene.canvas;
        let obstacles = canvas.obstacles;
        let gate = match canvas.gate {
            Some(barrier) => Some(shut(&obstacles, barrier)),
            None => None,
        };
        let casting = match canvas.casting {
            Some(it) => Some((it.0, shut(&obstacles, it.1))),
            None => None,
        };
        let (joined, exits) = join(world.sectors.len(), &world.doors);
        let (homes, patrols) = settle(&world.sectors, &scene.spawns);
        let nowhere = vec3(0.0, -100.0, 0.0);
        Place {
            id: from.id,
            seed: from.seed,
            plan: plan(&world.sectors),
            shelves: shelves(&world.sectors, &scene.pickups),
            sectors: world.sectors,
            open: scene.open,
            joined,
            doors: world.doors,
            exits,
            locks: world.locks,
            goals: world.goals,
            metal: marked(obstacles.len(), &canvas.decks),
            wall: marked(obstacles.len(), &canvas.walls),
            layout: layout(&obstacles),
            strays: strays(&canvas.lifts),
            solids: scene.solids,
            panels: canvas.panels,
            rides: vec![Ride::start(); canvas.lifts.len()],
            lifts: canvas.lifts,
            gate,
            casting,
            obstacles,
            bodies: vec![Obstacle { lo: nowhere, hi: nowhere }; scene.spawns.len()],
            navigator: Navigator::new(scene.grid, from.space),
            spawns: scene.spawns,
            homes,
            patrols,
            pickups: scene.pickups,
            props: canvas.props,
            pools: canvas.pools,
            ladders: canvas.ladders,
            rotors: canvas.rotors,
            pods: canvas.pods,
            rigs: canvas.rigs,
            pump: canvas.pump,
            breeds: from.breeds,
            fish: Vec::new(),
            guest: 0,
        }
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

    /// The numbers of the obstacles that somebody in one of some rooms can touch, in their order.
    pub fn standing_in(&self, rooms: &[usize]) -> Vec<usize> {
        let mut listed = vec![false; self.obstacles.len()];
        for room in rooms {
            for id in &self.solids[*room] {
                listed[*id as usize] = true;
            }
        }
        let mut numbers = Vec::new();
        for i in 0..listed.len() {
            if listed[i] {
                numbers.push(i);
            }
        }
        numbers
    }

    /// The top of what is under a point, if it isn't much higher than a thing's underside.
    pub fn support(&self, at: Vec3, foot: f32) -> f32 {
        let mut top = -40.0;
        for id in &self.solids[self.room_at(at)] {
            let it = &self.obstacles[*id as usize];
            let under = at.x > it.lo.x && at.x < it.hi.x && at.z > it.lo.z && at.z < it.hi.z;
            if under && it.hi.y <= foot + 0.3 {
                top = high(top, it.hi.y);
            }
        }
        top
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

    /// The box in which shots hit a fish. It follows the model.
    pub fn fish_body(&self, pose: &Placement) -> Option<Obstacle> {
        let picture = pose.picture as usize;
        if picture >= self.fish.len() {
            return None;
        }
        let it = &self.fish[picture];
        let middle = pose.origin.add(pose.turned(it.lo.add(it.hi).scale(0.5)));
        let half = it.hi.sub(it.lo).scale(0.5);
        let reach = vec3(
            magnitude(pose.x.x) * half.x + magnitude(pose.z.x) * half.z,
            half.y * pose.y.y,
            magnitude(pose.x.z) * half.x + magnitude(pose.z.z) * half.z,
        );
        Some(Obstacle { lo: middle.sub(reach), hi: middle.add(reach) })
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
