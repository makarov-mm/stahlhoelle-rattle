//! The shells of rooms: floors, ceilings with beams, and walls with their doorways.

use crate::canvas::{Canvas, Frame, Pool, finish};
use crate::geometry::{DOOR_HALF_WIDTH, DOOR_HEIGHT, Rect, Sector, Vec3, WALL, Wall, high, insert, low, magnitude, vec3};
use crate::room::{Palette, Room};

const FOUNDATION: f32 = 0.68;

/// One of the four directions in which a room has a wall.
#[derive(Clone, Copy)]
pub struct Side {
    along_x: bool,
    inward: f32,
}

pub const WEST: Side = Side { along_x: false, inward: 1.0 };
pub const EAST: Side = Side { along_x: false, inward: -1.0 };
pub const NORTH: Side = Side { along_x: true, inward: 1.0 };
pub const SOUTH: Side = Side { along_x: true, inward: -1.0 };

impl Side {
    fn same(self, other: Side) -> bool {
        self.along_x == other.along_x && self.inward == other.inward
    }
}

/// An opening onto an exhibit in the middle of a wall. Nobody can walk through it.
#[derive(Clone, Copy)]
pub struct Recess {
    pub side: Side,
    pub width: f32,
    pub height: f32,
}

/// What a shell is made of.
#[derive(Clone, Copy)]
pub struct Trim {
    pub floor: u32,
    pub wall: u32,
    pub ceiling: u32,
    pub beam: u32,
    /// Whether beams cross the ceiling, and whether they rest on pilasters.
    pub beams: bool,
    pub pilasters: bool,
    pub recess: Option<Recess>,
}

impl Trim {
    pub fn new(floor: u32, wall: u32, ceiling: u32, beam: u32) -> Trim {
        Trim { floor, wall, ceiling, beam, beams: true, pilasters: false, recess: None }
    }

    /// The finishes of the room's level.
    pub fn of(p: &Palette) -> Trim {
        Trim::new(p.floor, p.wall, p.wall, p.trim)
    }
}

/// The middle of a wall's inner face, at a height.
pub fn face(wall: &Wall, y: f32) -> Frame {
    let normal = wall.normal();
    Frame::facing(wall.middle().add(normal.scale(WALL)).plus(0.0, y, 0.0), normal)
}

/// The face of the room's wall on one side, at height zero. A hall of several plots has more than
/// one such wall, and this is the longest.
pub fn wall_frame(s: &Sector, side: Side) -> Frame {
    let (all, c) = (s.outline, s.centre());
    let (near, far, middle) = if side.along_x { (all.z0, all.z1, c.x) } else { (all.x0, all.x1, c.z) };
    let plane = if side.inward > 0.0 { near } else { far };
    let mut longest = Wall { along_x: side.along_x, plane, lo: middle, hi: middle, inward: side.inward };
    if s.merged() {
        for wall in s.perimeter() {
            if wall.along_x == side.along_x
                && wall.inward == side.inward
                && wall.hi - wall.lo > longest.hi - longest.lo
            {
                longest = wall;
            }
        }
    }
    face(&longest, 0.0)
}

#[derive(Clone, Copy)]
struct Opening {
    u: f32,
    bottom: f32,
    top: f32,
}

/// The doorways in a wall, from the lowest up.
fn openings(room: &Room<'_>, f: &Frame, half: f32) -> Vec<Opening> {
    let mut found: Vec<Opening> = Vec::new();
    for door in &room.doors {
        if door.along_x != f.along_x() || door.base < room.s.base - 0.05 || door.base >= room.s.roof {
            continue;
        }
        let delta = vec3(door.x, 0.0, door.z).sub(f.origin);
        let u = delta.dot(f.u);
        if magnitude(delta.dot(f.n) + WALL) < 0.01 && magnitude(u) < half {
            let mut at = found.len();
            while at > 0 && door.base < found[at - 1].bottom {
                at -= 1;
            }
            found.insert(at, Opening { u, bottom: door.base, top: door.base + DOOR_HEIGHT });
        }
    }
    found
}

fn slab(to: &mut Canvas, finish: u32, f: &Frame, across: (f32, f32), up: (f32, f32)) {
    let (width, height) = (across.1 - across.0, up.1 - up.0);
    if width > 0.001 && height > 0.001 {
        let centre = vec3((across.0 + across.1) * 0.5, (up.0 + up.1) * 0.5, -WALL * 0.5);
        to.wall(finish, f.point(centre), f.size(vec3(width, height, WALL)));
    }
}

/// The inner half of a wall with its doorways, from `bottom` up to the ceiling.
fn wall(to: &mut Canvas, room: &Room<'_>, f: &Frame, half: f32, bottom: f32, finish: u32) {
    let openings = openings(room, f, half);
    let mut cuts = vec![-half, half];
    for it in &openings {
        insert(&mut cuts, low(high(it.u - DOOR_HALF_WIDTH, -half), half));
        insert(&mut cuts, low(high(it.u + DOOR_HALF_WIDTH, -half), half));
    }
    for i in 1..cuts.len() {
        let across = (cuts[i - 1], cuts[i]);
        if across.1 - across.0 <= 0.001 {
            continue;
        }
        let middle = (across.0 + across.1) * 0.5;
        let mut y = bottom;
        for it in &openings {
            if middle > it.u - DOOR_HALF_WIDTH && middle < it.u + DOOR_HALF_WIDTH {
                slab(to, finish, f, across, (y, it.bottom));
                y = high(y, it.top);
            }
        }
        slab(to, finish, f, across, (y, room.s.roof));
    }
}

/// The wall on one side of a room without a bay.
pub fn side_wall(to: &mut Canvas, room: &Room<'_>, side: Side, bottom: f32, finish: u32) {
    let all = room.s.outline;
    let half = 0.5 * if side.along_x { all.x1 - all.x0 } else { all.z1 - all.z0 };
    wall(to, room, &wall_frame(room.s, side), half, bottom, finish);
}

/// A wall with a recess. A single obstacle closes it.
fn open_wall(to: &mut Canvas, room: &Room<'_>, trim: &Trim, cut: &Recess) {
    let (s, f) = (room.s, wall_frame(room.s, cut.side));
    let (all, bottom, w) = (s.outline, s.base - FOUNDATION, cut.width);
    let span = if cut.side.along_x { all.x1 - all.x0 } else { all.z1 - all.z0 };
    to.hidden_wall(f.point(vec3(-span / 2.0, bottom, -WALL)), f.point(vec3(span / 2.0, s.roof, 0.0)));
    let panels = [
        (-1.0 * (span + w) / 4.0, (span - w) / 2.0, bottom, s.roof),
        ((span + w) / 4.0, (span - w) / 2.0, bottom, s.roof),
        (0.0, w, bottom, s.base),
        (0.0, w, s.base + cut.height, s.roof),
    ];
    for (x, width, y0, y1) in panels {
        let centre = f.point(vec3(x, (y0 + y1) / 2.0, -WALL / 2.0));
        to.box_(trim.wall, centre, f.size(vec3(width, y1 - y0, WALL)));
    }
}

/// A floor slab with its top on the room's floor.
fn floor(to: &mut Canvas, room: &Room<'_>, finish: u32, part: Rect) {
    let c = part.centre();
    to.solid(finish, c.plus(0.0, room.s.base - 0.34, 0.0), vec3(part.x1 - part.x0, 0.68, part.z1 - part.z0));
}

fn ceiling(to: &mut Canvas, room: &Room<'_>, finish: u32, part: Rect) {
    let c = part.centre();
    to.solid(finish, c.plus(0.0, room.s.roof + 0.22, 0.0), vec3(part.x1 - part.x0, 0.44, part.z1 - part.z0));
}

/// A wall along every run of the room's outline.
fn outer_walls(to: &mut Canvas, room: &Room<'_>, finish: u32) {
    for it in room.s.perimeter() {
        if it.hi > it.lo {
            wall(to, room, &face(&it, 0.0), (it.hi - it.lo) * 0.5, room.s.base - FOUNDATION, finish);
        }
    }
}

/// The walls and the ceiling. Without a bay, beams cross the shorter span.
pub fn enclosure(to: &mut Canvas, room: &Room<'_>, trim: &Trim) {
    let s = room.s;
    if s.compound() {
        for part in [s.hall(), s.bay] {
            ceiling(to, room, trim.ceiling, part);
        }
        outer_walls(to, room, trim.wall);
        return;
    }
    ceiling(to, room, trim.ceiling, s.outline);
    for side in [WEST, EAST, NORTH, SOUTH] {
        match &trim.recess {
            Some(cut) if cut.side.same(side) => open_wall(to, room, trim, cut),
            _ => side_wall(to, room, side, s.base - FOUNDATION, trim.wall),
        }
    }
    if trim.beams {
        roof_beams(to, room, trim);
    }
}

fn roof_beams(to: &mut Canvas, room: &Room<'_>, trim: &Trim) {
    let (s, c) = (room.s, room.s.centre());
    let (width, depth) = (s.outline.x1 - s.outline.x0, s.outline.z1 - s.outline.z0);
    let along_x = width < depth;
    let (span, length) = if along_x { (width, depth) } else { (depth, width) };
    let bays = high(2.0, (length / 4.5).round()) as i32;
    for i in 1..bays {
        let t = length * (i as f32 / bays as f32 - 0.5);
        let (middle, size) = if along_x {
            (c.plus(0.0, 0.0, t), vec3(span, 0.36, 0.34))
        } else {
            (c.plus(t, 0.0, 0.0), vec3(0.34, 0.36, span))
        };
        to.box_(trim.beam, middle.plus(0.0, s.roof - 0.18, 0.0), size);
        if trim.pilasters {
            for end in [-1.0, 1.0] {
                let reach = end * (span * 0.5 - WALL - 0.16);
                let aside = if along_x { vec3(reach, s.base, 0.0) } else { vec3(0.0, s.base, reach) };
                pilaster(to, room, trim, middle.add(aside), along_x);
            }
        }
    }
}

/// A pilaster under a beam's end, unless it would stand in front of a door or a recess.
fn pilaster(to: &mut Canvas, room: &Room<'_>, trim: &Trim, foot: Vec3, along_x: bool) {
    if let Some(cut) = &trim.recess {
        let f = wall_frame(room.s, cut.side);
        let delta = foot.sub(f.origin);
        if magnitude(delta.dot(f.n)) < 0.4 && magnitude(delta.dot(f.u)) < cut.width / 2.0 {
            return;
        }
    }
    for door in &room.doors {
        if door.distance(foot) < 1.2 {
            return;
        }
    }
    let height = room.s.roof - room.s.base;
    let size = if along_x { vec3(0.32, height, 0.34) } else { vec3(0.34, height, 0.32) };
    to.box_(trim.beam, foot.plus(0.0, height * 0.5, 0.0), size);
}

/// The enclosure on a plain floor.
pub fn shell(to: &mut Canvas, room: &Room<'_>, trim: &Trim) {
    let s = room.s;
    if !s.compound() {
        floor(to, room, trim.floor, s.outline);
        enclosure(to, room, trim);
        return;
    }
    for part in [s.hall(), s.bay] {
        floor(to, room, trim.floor, part);
        ceiling(to, room, trim.ceiling, part);
    }
    outer_walls(to, room, trim.wall);
}

/// Floor slabs around a pit in the hall.
pub fn floor_around(to: &mut Canvas, room: &Room<'_>, finish: u32, pit: Rect) {
    let hall = room.s.hall();
    floor(to, room, finish, Rect { x0: hall.x0, x1: hall.x1, z0: hall.z0, z1: pit.z0 });
    floor(to, room, finish, Rect { x0: hall.x0, x1: hall.x1, z0: pit.z1, z1: hall.z1 });
    floor(to, room, finish, Rect { x0: hall.x0, x1: pit.x0, z0: pit.z0, z1: pit.z1 });
    floor(to, room, finish, Rect { x0: pit.x1, x1: hall.x1, z0: pit.z0, z1: pit.z1 });
    if room.s.compound() {
        floor(to, room, finish, room.s.bay);
    }
}

/// The tiled lining of a pit, with water in it.
pub fn basin(to: &mut Canvas, room: &Room<'_>, pit: Rect, bottom: f32, surface: f32) {
    let c = pit.centre();
    let (width, depth) = (pit.x1 - pit.x0, pit.z1 - pit.z0);
    to.water(Pool { centre: c.plus(0.0, surface, 0.0), x: width * 0.5, z: depth * 0.5 });
    to.solid(finish::BASIN_TILE, c.plus(0.0, bottom - 0.1, 0.0), vec3(width, 0.2, depth));
    let lining = 0.1;
    let (height, middle) = (room.s.base - bottom, (room.s.base + bottom) * 0.5);
    for x in [pit.x0 + lining * 0.5, pit.x1 - lining * 0.5] {
        to.solid(finish::BASIN_TILE, vec3(x, middle, c.z), vec3(lining, height, depth));
    }
    for z in [pit.z0 + lining * 0.5, pit.z1 - lining * 0.5] {
        to.solid(finish::BASIN_TILE, vec3(c.x, middle, z), vec3(width, height, lining));
    }
    water_surface(to, pit, surface);
}

pub fn water_surface(to: &mut Canvas, pit: Rect, y: f32) {
    to.quad(
        finish::WATER,
        vec3(pit.x0, y, pit.z0),
        vec3(pit.x0, y, pit.z1),
        vec3(pit.x1, y, pit.z1),
        vec3(pit.x1, y, pit.z0),
    );
}
