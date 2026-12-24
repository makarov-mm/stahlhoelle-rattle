//! Vectors, rectangles, walls and rooms. The arithmetic follows `Sector` in the game's `Level.h`
//! step by step, since both sides have to round alike.

pub const FLOOR: f32 = 1.2;
pub const STOREY: f32 = 10.4;
pub const WALL: f32 = 0.275; // The thickness on each side of a boundary between rooms.
pub const DOOR_HALF_WIDTH: f32 = 1.9;
pub const DOOR_HEIGHT: f32 = 3.5;
pub const TAU: f32 = 2.0 * 3.141592653589793;

pub fn low(a: f32, b: f32) -> f32 {
    if b < a { b } else { a }
}

pub fn high(a: f32, b: f32) -> f32 {
    if a < b { b } else { a }
}

/// The nearest number that is neither below one limit nor above the other.
pub fn between(a: f32, least: f32, most: f32) -> f32 {
    if a < least {
        least
    } else if most < a {
        most
    } else {
        a
    }
}

fn apart(a: f32, b: f32) -> f32 {
    if a < b { b - a } else { a - b }
}

pub fn magnitude(a: f32) -> f32 {
    if a < 0.0 { -a } else { a }
}

/// Puts a number into its place in a sorted list.
pub fn insert(sorted: &mut Vec<f32>, value: f32) {
    let mut at = sorted.len();
    sorted.push(value);
    while at > 0 && value < sorted[at - 1] {
        sorted[at] = sorted[at - 1];
        at -= 1;
    }
    sorted[at] = value;
}

pub fn sin(a: f32) -> f32 {
    (a as f64).sin() as f32
}

pub fn cos(a: f32) -> f32 {
    (a as f64).cos() as f32
}

pub fn exp(a: f32) -> f32 {
    (a as f64).exp() as f32
}

/// The direction from the origin to (x, y).
pub fn atan2(y: f32, x: f32) -> f32 {
    (y as f64).atan2(x as f64) as f32
}

/// The same angle between half a turn to one side and half a turn to the other.
pub fn turned(angle: f32) -> f32 {
    let turns = (angle as f64 / TAU as f64).round_ties_even();
    (angle as f64 - turns * TAU as f64) as f32
}

/// The length of a hypotenuse.
pub fn hypot(a: f32, b: f32) -> f32 {
    let (a, b) = (a as f64, b as f64);
    (a * a + b * b).sqrt() as f32
}

#[derive(Clone, Copy, PartialEq)]
pub struct Vec3 {
    pub x: f32,
    pub y: f32,
    pub z: f32,
}

pub const fn vec3(x: f32, y: f32, z: f32) -> Vec3 {
    Vec3 { x, y, z }
}

impl Vec3 {
    pub fn plus(self, x: f32, y: f32, z: f32) -> Vec3 {
        vec3(self.x + x, self.y + y, self.z + z)
    }

    pub fn add(self, other: Vec3) -> Vec3 {
        self.plus(other.x, other.y, other.z)
    }

    pub fn sub(self, other: Vec3) -> Vec3 {
        vec3(self.x - other.x, self.y - other.y, self.z - other.z)
    }

    pub fn scale(self, by: f32) -> Vec3 {
        vec3(self.x * by, self.y * by, self.z * by)
    }

    pub fn dot(self, other: Vec3) -> f32 {
        self.x * other.x + self.y * other.y + self.z * other.z
    }

    pub fn cross(self, other: Vec3) -> Vec3 {
        vec3(
            self.y * other.z - self.z * other.y,
            self.z * other.x - self.x * other.z,
            self.x * other.y - self.y * other.x,
        )
    }

    pub fn length(self) -> f32 {
        self.dot(self).sqrt()
    }

    /// The same direction with a length of 1. A zero vector stays zero.
    pub fn unit(self) -> Vec3 {
        let length = self.length();
        if length > 0.0 { self.scale(1.0 / length) } else { self }
    }
}

/// The horizontal length of a vector.
pub fn flat(v: Vec3) -> f32 {
    hypot(v.x, v.z)
}

/// A box that blocks the way.
#[derive(Clone, Copy, PartialEq)]
pub struct Obstacle {
    pub lo: Vec3,
    pub hi: Vec3,
}

#[derive(Clone, Copy)]
pub struct Rect {
    pub x0: f32,
    pub x1: f32,
    pub z0: f32,
    pub z1: f32,
}

pub const NOWHERE: Rect = Rect { x0: 0.0, x1: 0.0, z0: 0.0, z1: 0.0 };

impl Rect {
    pub fn centre(self) -> Vec3 {
        vec3((self.x0 + self.x1) * 0.5, 0.0, (self.z0 + self.z1) * 0.5)
    }

    pub fn around(self, other: Rect) -> Rect {
        Rect {
            x0: low(self.x0, other.x0),
            x1: high(self.x1, other.x1),
            z0: low(self.z0, other.z0),
            z1: high(self.z1, other.z1),
        }
    }

    pub fn overlaps(self, other: Rect) -> bool {
        low(self.x1, other.x1) - high(self.x0, other.x0) > 0.01
            && low(self.z1, other.z1) - high(self.z0, other.z0) > 0.01
    }

    pub fn contains(self, x: f32, z: f32, margin: f32) -> bool {
        x >= self.x0 - margin && x <= self.x1 + margin && z >= self.z0 - margin && z <= self.z1 + margin
    }

    /// The square of the distance to a point outside.
    fn distance(self, p: Vec3) -> f32 {
        let dx = high(high(self.x0 - p.x, 0.0), p.x - self.x1);
        let dz = high(high(self.z0 - p.z, 0.0), p.z - self.z1);
        dx * dx + dz * dz
    }
}

/// A stretch of a room's outer wall. `inward` is the sign of its normal.
#[derive(Clone, Copy)]
pub struct Wall {
    pub along_x: bool,
    pub plane: f32,
    pub lo: f32,
    pub hi: f32,
    pub inward: f32,
}

fn wall(along_x: bool, plane: f32, lo: f32, hi: f32, inward: f32) -> Wall {
    Wall { along_x, plane, lo, hi, inward }
}

impl Wall {
    pub fn normal(&self) -> Vec3 {
        if self.along_x { vec3(0.0, 0.0, self.inward) } else { vec3(self.inward, 0.0, 0.0) }
    }

    pub fn middle(&self) -> Vec3 {
        let along = (self.lo + self.hi) * 0.5;
        if self.along_x { vec3(along, 0.0, self.plane) } else { vec3(self.plane, 0.0, along) }
    }

    /// Where a door is along the wall, if it is in it.
    pub fn door(&self, door: &Door) -> Option<f32> {
        let (across, along) = if self.along_x { (door.z, door.x) } else { (door.x, door.z) };
        if door.along_x == self.along_x && magnitude(across - self.plane) < 0.02 { Some(along) } else { None }
    }
}

fn sides(part: Rect) -> [Wall; 4] {
    [
        wall(true, part.z0, part.x0, part.x1, 1.0),
        wall(true, part.z1, part.x0, part.x1, -1.0),
        wall(false, part.x0, part.z0, part.z1, 1.0),
        wall(false, part.x1, part.z0, part.z1, -1.0),
    ]
}

#[derive(Clone, Copy)]
pub struct Sector {
    /// A `chamber`.
    pub style: u32,
    pub outline: Rect,
    pub roof: f32,
    pub level: usize,
    pub bay: Rect,
    pub plots: usize,
    pub main: Rect,
    pub hall_plots: [Rect; 5],
    pub base: f32,
    pub storey: i32,
    pub stairwell: bool,
}

impl Sector {
    pub fn new(style: u32, outline: Rect, roof: f32, level: usize) -> Sector {
        Sector {
            style,
            outline,
            roof,
            level,
            bay: NOWHERE,
            plots: 1,
            main: NOWHERE,
            hall_plots: [NOWHERE; 5],
            base: FLOOR,
            storey: 0,
            stairwell: false,
        }
    }

    pub fn compound(&self) -> bool {
        self.bay.x1 > self.bay.x0
    }

    pub fn merged(&self) -> bool {
        self.main.x0 < self.main.x1
    }

    pub fn hall(&self) -> Rect {
        let all = self.outline;
        if self.merged() {
            self.main
        } else if !self.compound() {
            all
        } else if self.bay.x0 == all.x0 {
            Rect { x0: self.bay.x1, x1: all.x1, z0: all.z0, z1: all.z1 }
        } else {
            Rect { x0: all.x0, x1: self.bay.x0, z0: all.z0, z1: all.z1 }
        }
    }

    pub fn centre(&self) -> Vec3 {
        self.hall().centre()
    }

    /// The middle of the main hall's floor.
    pub fn floor(&self) -> Vec3 {
        self.centre().plus(0.0, self.base, 0.0)
    }

    pub fn bay_floor(&self) -> Vec3 {
        self.bay.centre().plus(0.0, self.base, 0.0)
    }

    pub fn contains(&self, x: f32, z: f32, margin: f32) -> bool {
        let (core, bay) = (self.hall(), self.bay);
        if !self.compound() {
            return core.contains(x, z, margin);
        }
        if margin >= 0.0 {
            return core.contains(x, z, margin) || bay.contains(x, z, margin);
        }
        for (dx, dz) in [(margin, margin), (margin, -margin), (-margin, margin), (-margin, -margin)] {
            if !core.contains(x + dx, z + dz, 0.0) && !bay.contains(x + dx, z + dz, 0.0) {
                return false;
            }
        }
        true
    }

    /// The open edge between the two sections of a compound room.
    pub fn join(&self) -> Wall {
        let (core, bay) = (self.hall(), self.bay);
        if core.z1 == bay.z0 || core.z0 == bay.z1 {
            wall(true, low(core.z1, bay.z1), high(core.x0, bay.x0), low(core.x1, bay.x1), 0.0)
        } else {
            wall(false, low(core.x1, bay.x1), high(core.z0, bay.z0), low(core.z1, bay.z1), 0.0)
        }
    }

    pub fn perimeter(&self) -> Vec<Wall> {
        if self.merged() {
            self.merged_perimeter()
        } else if self.compound() {
            self.bay_perimeter()
        } else {
            sides(self.outline).to_vec()
        }
    }

    fn merged_perimeter(&self) -> Vec<Wall> {
        let open = self.join();
        let mut walls = Vec::new();
        for part in [self.hall(), self.bay] {
            for side in sides(part) {
                if side.along_x != open.along_x || side.plane != open.plane {
                    walls.push(side);
                    continue;
                }
                if side.lo < open.lo {
                    walls.push(wall(side.along_x, side.plane, side.lo, open.lo, side.inward));
                }
                if side.hi > open.hi {
                    walls.push(wall(side.along_x, side.plane, open.hi, side.hi, side.inward));
                }
            }
        }
        walls
    }

    fn bay_perimeter(&self) -> Vec<Wall> {
        let (all, core, bay) = (self.outline, self.hall(), self.bay);
        let mut walls = Vec::new();
        for part in [core, bay] {
            walls.push(wall(true, part.z0, part.x0, part.x1, 1.0));
            walls.push(wall(true, part.z1, part.x0, part.x1, -1.0));
        }
        let west = bay.x0 == all.x0;
        let (left, right) = if west { (bay, all) } else { (all, bay) };
        walls.push(wall(false, all.x0, left.z0, left.z1, 1.0));
        walls.push(wall(false, all.x1, right.z0, right.z1, -1.0));
        let (seam, inward) = if west { (core.x0, 1.0) } else { (core.x1, -1.0) };
        if bay.z0 > all.z0 {
            walls.push(wall(false, seam, all.z0, bay.z0, inward));
        }
        if bay.z1 < all.z1 {
            walls.push(wall(false, seam, bay.z1, all.z1, inward));
        }
        walls
    }
}

#[derive(Clone, Copy)]
pub struct Door {
    pub a: usize,
    pub b: usize,
    pub x: f32,
    pub z: f32,
    pub along_x: bool,
    pub base: f32,
}

impl Door {
    /// The room on the other side.
    pub fn beyond(&self, room: usize) -> usize {
        if self.a == room { self.b } else { self.a }
    }

    /// The horizontal distance to the opening.
    pub fn distance(&self, p: Vec3) -> f32 {
        let (across, along) = if self.along_x { (p.z - self.z, p.x - self.x) } else { (p.x - self.x, p.z - self.z) };
        hypot(across, high(0.0, magnitude(along) - DOOR_HALF_WIDTH))
    }
}

/// The floor that a door between two rooms stands on, if any is common to them.
fn common_floor(a: &Sector, b: &Sector) -> Option<f32> {
    if a.stairwell && b.stairwell {
        return None;
    }
    if !a.stairwell && !b.stairwell {
        return if a.storey == b.storey { Some(a.base) } else { None };
    }
    let (stair, room) = if a.stairwell { (a, b) } else { (b, a) };
    if room.storey == stair.storey || room.storey == stair.storey + 1 { Some(room.base) } else { None }
}

/// A door in the middle of the longest stretch of wall that two rooms share, if one fits.
pub fn shared_door(sectors: &[Sector], a: usize, b: usize) -> Option<Door> {
    let base = common_floor(&sectors[a], &sectors[b])?;
    let others = sectors[b].perimeter();
    let mut longest = 2.0 * (DOOR_HALF_WIDTH + 0.8) - 0.01;
    let mut door = None;
    for one in sectors[a].perimeter() {
        for other in &others {
            if one.along_x != other.along_x || one.inward == other.inward || apart(one.plane, other.plane) > 0.01 {
                continue;
            }
            let from = high(one.lo, other.lo);
            let length = low(one.hi, other.hi) - from;
            if length <= longest {
                continue;
            }
            longest = length;
            let mid = from + length * 0.5;
            let (x, z) = if one.along_x { (mid, one.plane) } else { (one.plane, mid) };
            door = Some(Door { a, b, x, z, along_x: one.along_x, base });
        }
    }
    door
}

/// The room that holds a point, or the nearest one.
pub fn sector_at(sectors: &[Sector], p: Vec3) -> usize {
    let (mut nearest, mut best) = (0, f32::MAX);
    let (mut inside, mut least) = (None, f32::MAX);
    for i in 0..sectors.len() {
        let s = &sectors[i];
        let (bottom, top) = (s.base - 1.55, s.roof + 0.55);
        let dy = if p.y < bottom { bottom - p.y } else if p.y > top { p.y - top } else { 0.0 };
        if s.contains(p.x, p.z, 0.0) {
            if dy == 0.0 {
                return i;
            }
            if dy < least {
                least = dy;
                inside = Some(i);
            }
        }
        let hall = s.hall().distance(p);
        let flat = if s.compound() { low(hall, s.bay.distance(p)) } else { hall };
        let distance = flat + dy * dy * 4.0;
        if distance < best {
            best = distance;
            nearest = i;
        }
    }
    match inside {
        Some(i) if least < 2.5 => i,
        _ => nearest,
    }
}
