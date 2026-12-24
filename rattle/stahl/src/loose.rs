//! The loose things of a level: barrels and crates that slide and turn on the floor. Whoever walks into
//! them pushes them aside, explosions throw them, and barrels of fuel blow up themselves.

use crate::battle::{GRAVITY, standing};
use crate::canvas::{Prop, prop};
use crate::contact::{Body, Touch, Vec2, step, vec2};
use crate::enemies::Placement;
use crate::geometry::{Obstacle, Vec3, high, magnitude, vec3};
use crate::place::{Place, entry};

const DRAG: f64 = 5.5; // How fast the floor stops what slides on it, in m/s^2,
const SPIN_DRAG: f64 = 3.5; // and what turns, in 1/s.
const TOUGHNESS: f32 = 50.0; // A barrel stands two shells.
const FUSE: f32 = 0.14; // The seconds from one barrel to the next.
const SHOT_PUSH: f32 = 2.2; // In kg m/s for each point of damage.
const BLAST_PUSH: f32 = 9.0;
const BLAST_LIFT: f32 = 4.5; // m/s.
const NEAR: f32 = 1.6; // Metres from which somebody who walks up wakes a thing.
const LONGEST_STEP: f64 = 0.05;

// The numbers of the walls and of those who walk among the bodies. Those of the things are lower.
const WALLS: u32 = 1 << 20;
const WALKERS: u32 = 1 << 24;

pub struct Thing {
    pub body: Body,
    /// The height of its underside, and how fast that rises.
    pub y: f32,
    pub rise: f32,
    /// What a barrel of fuel still stands, and the seconds until it blows up once that is gone.
    pub health: f32,
    pub fuse: Option<f32>,
    pub gone: bool,
    level: usize,
}

/// All loose things, in the order of the level's props.
pub struct Clutter {
    pub things: Vec<Thing>,
    pub touches: Vec<Touch>,
}

/// Somebody on foot. Things make way for him.
#[derive(Clone, Copy)]
pub struct Passer {
    pub feet: Vec3,
    pub speed: Vec3,
    pub radius: f32,
    pub height: f32,
}

/// What a ray meets.
#[derive(Clone, Copy)]
pub struct Mark {
    pub distance: f32,
    pub thing: usize,
    pub normal: Vec3,
}

fn mass(it: &Prop) -> f64 {
    match it.kind {
        prop::CRATE => 90.0 * it.half as f64 * it.half as f64 * 4.0 * it.height as f64,
        prop::FUEL => 90.0,
        _ => 45.0,
    }
}

fn plan(v: Vec3) -> Vec2 {
    vec2(v.x as f64, v.z as f64)
}

impl Thing {
    fn new(number: usize, it: &Prop, level: usize) -> Thing {
        let half = it.half as f64;
        let mut body = Body::new(number as u32 + 1, plan(it.base), vec2(half, half), it.kind != prop::CRATE);
        if it.kind == prop::CRATE {
            body.angle = (number as f64 * 0.7) % 0.5 - 0.25;
        }
        body.weigh(mass(it));
        body.friction = 0.5;
        body.bounce = 0.05;
        body.asleep = true;
        Thing { body, y: it.base.y, rise: 0.0, health: TOUGHNESS, fuse: None, gone: false, level }
    }

    fn middle(&self, it: &Prop) -> Vec3 {
        vec3(self.body.at.x as f32, self.y + it.height * 0.5, self.body.at.z as f32)
    }

    pub fn awake(&self) -> bool {
        !self.gone && !self.body.asleep
    }

    pub fn pose(&self, it: &Prop) -> Placement {
        if self.gone {
            return Placement::hidden();
        }
        let at = vec3(self.body.at.x as f32, self.y, self.body.at.z as f32);
        let mut pose = standing(at, self.body.angle as f32);
        // The model of a crate is a cube of a metre.
        if it.kind == prop::CRATE {
            pose.x = pose.x.scale(it.half * 2.0);
            pose.y = pose.y.scale(it.height);
            pose.z = pose.z.scale(it.half * 2.0);
        }
        pose
    }

    /// Wounds a barrel of fuel. Returns whether that sets it off.
    fn suffer(&mut self, it: &Prop, damage: f32) -> bool {
        if it.kind != prop::FUEL || self.fuse.is_some() {
            return false;
        }
        self.health -= damage;
        self.health <= 0.0
    }

    /// The floor brakes it.
    fn brake(&mut self, dt: f64) {
        let speed = self.body.speed.length();
        let left = speed - DRAG * dt;
        let share = if speed > 1e-6 && left > 0.0 { left / speed } else { 0.0 };
        self.body.speed = self.body.speed.scale(share);
        // Rounded, so that every library of functions gives the same share.
        self.body.spin *= ((-SPIN_DRAG * dt).exp() as f32) as f64;
    }

    /// Falls to the ground, or bounces off it.
    fn fall(&mut self, ground: f32, dt: f32) {
        if self.y <= ground && self.rise <= 0.0 {
            return;
        }
        self.rise -= GRAVITY * dt;
        self.y += self.rise * dt;
        if self.y <= ground {
            self.y = ground;
            self.rise = if self.rise < -3.0 { -0.3 * self.rise } else { 0.0 };
        }
        self.body.wake();
    }
}

/// An obstacle as a body that nothing can move.
fn block(number: usize, it: &Obstacle) -> Body {
    let middle = vec2((it.lo.x + it.hi.x) as f64 * 0.5, (it.lo.z + it.hi.z) as f64 * 0.5);
    let half = vec2((it.hi.x - it.lo.x) as f64 * 0.5, (it.hi.z - it.lo.z) as f64 * 0.5);
    let mut body = Body::new(WALLS + number as u32, middle, half, false);
    body.middle = (it.lo.y + it.hi.y) as f64 * 0.5;
    body.extent = (it.hi.y - it.lo.y) as f64;
    body.friction = 0.5;
    body
}

/// Somebody on foot, whom nothing stops.
fn walker(number: usize, it: &Passer) -> Body {
    let radius = it.radius as f64;
    let mut body = Body::new(WALKERS + number as u32, plan(it.feet), vec2(radius, radius), true);
    body.speed = plan(it.speed);
    body.middle = it.feet.y as f64 + it.height as f64 * 0.5;
    body.extent = it.height as f64;
    body
}

impl Clutter {
    pub fn new(place: &Place) -> Clutter {
        let mut things = Vec::new();
        for i in 0..place.props.len() {
            let it = &place.props[i];
            things.push(Thing::new(i, it, place.sectors[place.room_at(it.base)].level));
        }
        Clutter { things, touches: Vec::new() }
    }

    /// Moves everything on, with those who walk about on a level. Returns where barrels have blown up.
    pub fn tick(&mut self, place: &Place, level: usize, passers: &[Passer], dt: f32) -> Vec<Vec3> {
        for i in 0..self.things.len() {
            let (thing, height) = (&mut self.things[i], place.props[i].height as f64);
            thing.body.middle = thing.y as f64 + height * 0.5;
            thing.body.extent = height * 0.9;
        }
        self.stir(level, passers);
        let rooms = self.slow_down(place, dt);
        if dt > 0.0 && !rooms.is_empty() {
            self.collide(place, level, &rooms, passers, dt);
        }
        let mut blown = Vec::new();
        for i in 0..self.things.len() {
            let (thing, it) = (&mut self.things[i], &place.props[i]);
            if thing.awake() {
                let ground = place.support(thing.middle(it), thing.y);
                thing.fall(ground, dt);
            }
            if let Some(left) = thing.fuse {
                thing.fuse = Some(left - dt);
                if !thing.gone && left - dt <= 0.0 {
                    thing.gone = true;
                    blown.push(thing.middle(it));
                }
            }
        }
        blown
    }

    /// Whoever walks up to a thing wakes it.
    fn stir(&mut self, level: usize, passers: &[Passer]) {
        for passer in passers {
            let it = walker(0, passer);
            if it.speed.dot(it.speed) <= 0.01 {
                continue;
            }
            for i in 0..self.things.len() {
                let thing = &mut self.things[i];
                if thing.level != level || thing.gone || !thing.body.asleep {
                    continue;
                }
                let close = thing.body.at.sub(it.at).length() < NEAR as f64 + it.half.x;
                let above = it.middle - thing.body.middle;
                if close && above < it.extent && above > -it.extent {
                    thing.body.wake();
                }
            }
        }
    }

    /// Brakes whatever moves. Returns the rooms where something does.
    fn slow_down(&mut self, place: &Place, dt: f32) -> Vec<usize> {
        let mut rooms = Vec::new();
        for i in 0..self.things.len() {
            if self.things[i].awake() {
                let room = place.room_at(self.things[i].middle(&place.props[i]));
                rooms.push(room);
                self.leave_doorway(place, i, room, dt);
                self.things[i].brake(dt as f64);
            }
        }
        rooms
    }

    /// Whatever somebody has knocked into a doorway rolls out of it before it can come to rest.
    fn leave_doorway(&mut self, place: &Place, i: usize, room: usize, dt: f32) {
        let (thing, it) = (&mut self.things[i], &place.props[i]);
        let at = thing.middle(it);
        for id in &place.exits[room] {
            let door = &place.doors[*id];
            if door.distance(at) >= 2.2 + it.half || thing.y > door.base + 1.0 {
                continue;
            }
            let side = if door.along_x { at.z - door.z } else { at.x - door.x };
            let outward = if side < 0.0 { -1.0 } else { 1.0 };
            let speed = if door.along_x { thing.body.speed.z } else { thing.body.speed.x };
            if speed * outward >= 1.6 {
                continue;
            }
            let speed = speed + outward * 8.0 * dt as f64;
            if door.along_x {
                thing.body.speed.z = speed;
            } else {
                thing.body.speed.x = speed;
            }
            thing.body.wake();
        }
    }

    /// Lets the things push each other, with everybody on foot and the walls of the rooms where something
    /// moves.
    fn collide(&mut self, place: &Place, level: usize, rooms: &[usize], passers: &[Passer], dt: f32) {
        let (mut bodies, mut numbers) = (Vec::new(), Vec::new());
        for i in 0..self.things.len() {
            let thing = &self.things[i];
            if thing.awake() || (thing.level == level && !thing.gone) {
                numbers.push(i);
                bodies.push(thing.body);
            }
        }
        for number in place.standing_in(rooms) {
            bodies.push(block(number, &place.obstacles[number]));
        }
        for i in 0..passers.len() {
            bodies.push(walker(i, &passers[i]));
        }
        let dt = if (dt as f64) < LONGEST_STEP { dt as f64 } else { LONGEST_STEP };
        self.touches = step(&mut bodies, numbers.len(), &self.touches, dt);
        for i in 0..numbers.len() {
            self.things[numbers[i]].body = bodies[i];
        }
    }

    // Shots and blasts.

    /// The first thing that a ray meets.
    pub fn first(&self, place: &Place, origin: Vec3, direction: Vec3, limit: f32) -> Option<Mark> {
        let (mut limit, mut found) = (limit, None);
        for i in 0..self.things.len() {
            let (thing, it) = (&self.things[i], &place.props[i]);
            // Most things are far off.
            let (way, size) = (thing.middle(it).sub(origin), 1.5 * it.half + it.height);
            let along = way.dot(direction);
            if thing.gone || along < -size || way.dot(way) - along * along > size * size + 0.01 {
                continue;
            }
            if let Some((distance, normal)) = meet(it, &thing.pose(it), origin, direction, limit) {
                limit = distance;
                found = Some(Mark { distance, thing: i, normal });
            }
        }
        found
    }

    pub fn hit(&mut self, place: &Place, number: usize, point: Vec3, direction: Vec3, damage: f32) {
        let (thing, it) = (&mut self.things[number], &place.props[number]);
        let lever = point.sub(thing.middle(it));
        thing.body.strike(plan(direction).scale((damage * SHOT_PUSH) as f64), plan(lever));
        if thing.suffer(it, damage) {
            thing.fuse = Some(0.0);
        }
    }

    /// Throws everything within a radius outwards and sets off the fuel.
    pub fn blast(&mut self, place: &Place, centre: Vec3, radius: f32, damage: f32) {
        for i in 0..self.things.len() {
            let (thing, it) = (&mut self.things[i], &place.props[i]);
            let away = thing.middle(it).sub(centre);
            let part = 1.0 - away.length() / radius;
            if thing.gone || part <= 0.0 {
                continue;
            }
            let push = plan(away).unit().scale((damage * BLAST_PUSH * part) as f64);
            thing.body.strike(push, vec2(0.05, -0.04));
            thing.rise = high(thing.rise, BLAST_LIFT * part);
            if thing.suffer(it, damage * part) {
                thing.fuse = Some(FUSE);
            }
        }
    }
}

fn sign(a: f32) -> f32 {
    if a < 0.0 { -1.0 } else { 1.0 }
}

/// The face of a cube of a metre that a point on it is nearest to.
fn face(p: Vec3) -> Vec3 {
    let (x, z) = (magnitude(p.x), magnitude(p.z));
    if magnitude(p.y - 0.5) > high(x, z) {
        vec3(0.0, if p.y > 0.5 { 1.0 } else { -1.0 }, 0.0)
    } else if x > z {
        vec3(sign(p.x), 0.0, 0.0)
    } else {
        vec3(0.0, 0.0, sign(p.z))
    }
}

/// How far away a ray meets a thing, and the normal there.
fn meet(it: &Prop, pose: &Placement, origin: Vec3, direction: Vec3, limit: f32) -> Option<(f32, Vec3)> {
    let square = it.kind == prop::CRATE;
    let (half, height) = if square { (0.5, 1.0) } else { (it.half, it.height) };
    let (from, along) = (pose.local(origin.sub(pose.origin)), pose.local(direction));
    let bounds = Obstacle { lo: vec3(-half, 0.0, -half), hi: vec3(half, height, half) };
    let near = entry(&bounds, from, along, limit);
    if near >= limit {
        None
    } else if square {
        Some((near, pose.turned(face(from.add(along.scale(near)))).unit()))
    } else {
        drum(pose, (half, height), from, along, limit)
    }
}

/// Where a ray in the space of the model meets the side or an end of an upright drum.
fn drum(pose: &Placement, size: (f32, f32), from: Vec3, along: Vec3, limit: f32) -> Option<(f32, Vec3)> {
    let (radius, height) = size;
    let (mut limit, mut found) = (limit, None);
    let a = along.x * along.x + along.z * along.z;
    let b = from.x * along.x + from.z * along.z;
    let inner = b * b - a * (from.x * from.x + from.z * from.z - radius * radius);
    if a > 1e-6 && inner >= 0.0 {
        let side = (-b - inner.sqrt()) / a;
        let at = from.add(along.scale(side));
        if side >= 0.0 && side < limit && at.y >= 0.0 && at.y <= height {
            limit = side;
            found = Some((side, pose.turned(vec3(at.x, 0.0, at.z)).unit()));
        }
    }
    if magnitude(along.y) > 1e-6 {
        let falls = along.y < 0.0;
        let end = ((if falls { height } else { 0.0 }) - from.y) / along.y;
        let at = from.add(along.scale(end));
        if end >= 0.0 && end < limit && at.x * at.x + at.z * at.z <= radius * radius {
            found = Some((end, vec3(0.0, if falls { 1.0 } else { -1.0 }, 0.0)));
        }
    }
    found
}
