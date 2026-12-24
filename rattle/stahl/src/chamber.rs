//! The shell of a room and what its use calls for.

use crate::authored;
use crate::canvas::{Brush, Canvas, Frame, finish};
use crate::exhibits;
use crate::geometry::{DOOR_HALF_WIDTH, FLOOR, Rect, Vec3, high, magnitude, vec3};
use crate::kit::{self, barrel, hanging_lamp, loose_crate};
use crate::model::{chamber, stage};
use crate::pod::{self, MOST_PODS};
use crate::rift;
use crate::room::Room;
use crate::shell::{self, EAST, SOUTH, Side, Trim, WEST, wall_frame};

const DECK: f32 = 3.15; // The height that a ladder reaches.
const TANK_PODS: usize = MOST_PODS - 8;

/// A clear stretch for a mirror on a wall, inside the room and away from its doors.
fn mirror_place(room: &Room<'_>, wall: &Frame) -> Option<f32> {
    let s = room.s;
    let along_x = wall.along_x();
    let mut length = if along_x { s.outline.x1 - s.outline.x0 } else { s.outline.z1 - s.outline.z0 };
    if s.merged() {
        let inward = if along_x { wall.n.z } else { wall.n.x };
        let mut longest = 0.0;
        for it in s.perimeter() {
            if it.along_x == along_x && it.inward == inward {
                longest = high(longest, it.hi - it.lo);
            }
        }
        if longest > 6.0 {
            length = longest;
        }
    }
    let reach = high(0.0, 0.5 * length - 2.9);
    let first = if s.compound() { -8.0 } else { 8.0 };
    for along in [first, -first, 0.0, 4.8, -4.8, 11.0, -11.0] {
        let at = wall.point(vec3(along, s.base, 0.0));
        let inside = at.add(wall.n.scale(0.6));
        if magnitude(along) <= reach && s.contains(inside.x, inside.z, -0.4) && clear_of_doors(room, at) {
            return Some(along);
        }
    }
    None
}

fn clear_of_doors(room: &Room<'_>, at: Vec3) -> bool {
    for door in &room.doors {
        if vec3(at.x - door.x, 0.0, at.z - door.z).length() < DOOR_HALF_WIDTH + 2.65 {
            return false;
        }
    }
    true
}

/// A mirror for the whole body. The obstacle in front keeps furniture away from it.
fn mirror(to: &mut Canvas, room: &Room<'_>, side: Side) {
    let wall = wall_frame(room.s, side);
    let along = match mirror_place(room, &wall) {
        Some(along) => along,
        None => return,
    };
    let floor = room.s.base;
    let mut b = Brush { to, f: wall };
    b.block(vec3(along - 2.28, floor + 0.05, 0.02), vec3(along + 2.28, floor + 2.58, 0.34));
    let middle = floor + 1.44;
    b.cube(finish::IRON, vec3(along, middle, 0.11), vec3(4.52, 2.44, 0.18));
    b.cube(finish::SILVER, vec3(along, middle, 0.22), vec3(4.28, 2.20, 0.05));
    b.cube(finish::GUNMETAL, vec3(along, floor + 0.24, 0.25), vec3(4.56, 0.12, 0.26));
    for end in [along - 2.02, along + 2.02] {
        for y in [0.48, 2.40] {
            b.cube(finish::BLACK, vec3(end, floor + y, 0.27), vec3(0.13, 0.13, 0.035));
        }
    }
    b.cube(finish::GUNMETAL, vec3(along, floor + 2.66, 0.26), vec3(3.4, 0.11, 0.28));
    b.cube(finish::IVORY, vec3(along, floor + 2.59, 0.31), vec3(3.1, 0.045, 0.11));
}

fn pool(to: &mut Canvas, room: &Room<'_>, trim: &Trim, c: Vec3) {
    shell::enclosure(to, room, trim);
    let pit = Rect { x0: c.x - 7.0, x1: c.x + 2.0, z0: c.z - 7.0, z1: c.z + 1.0 };
    shell::floor_around(to, room, trim.floor, pit);
    shell::basin(to, room, pit, room.s.base - 1.05, room.s.base - 0.22);
    for i in 0..3 {
        let i = i as f32;
        to.solid(room.p.trim, c.plus(-5.0 + i, -0.88 + 0.31 * i, 0.37), vec3(1.0, 0.35, 1.0));
    }
}

fn enclose(to: &mut Canvas, room: &Room<'_>) {
    let trim = Trim::of(&room.p);
    if room.s.style == chamber::POOL {
        pool(to, room, &trim, room.s.floor());
    } else if room.entrance() {
        exhibits::shell(to, room, trim);
    } else {
        shell::shell(to, room, &trim);
    }
}

fn gallery(to: &mut Canvas, room: &Room<'_>, c: Vec3) {
    let s = room.s;
    if s.plots > 1 || (!s.compound() && s.outline.x1 - s.outline.x0 >= 21.0) {
        return; // These have set pieces of their own.
    }
    for x in [-6.0, 6.0] {
        for z in [-4.0, 4.0] {
            to.solid(room.p.trim, c.plus(x, 2.6, z), vec3(0.65, 5.2, 0.65));
        }
        let front = if x < 0.0 { 0.335 } else { -0.335 };
        for z in [-4.0, 4.0] {
            to.box_(finish::SILVER, c.plus(x + front, 1.44, z), vec3(0.025, 2.15, 0.44));
        }
    }
    let area = Rect { x0: c.x - 6.5, x1: c.x + 6.5, z0: c.z - 5.0, z1: c.z - 3.0 };
    kit::deck(to, area, s.base + DECK, s.base);
    kit::ladder(to, c.plus(4.0, 0.0, -2.52));
}

fn loft(to: &mut Canvas, room: &Room<'_>, c: Vec3) {
    let base = room.s.base;
    // The landing and its posts keep clear of the bay's entrance.
    let c = if room.s.compound() { c.plus(2.5, 0.0, 1.5) } else { c };
    let area = Rect { x0: c.x - 8.0, x1: c.x - 3.0, z0: c.z - 8.0, z1: c.z - 4.0 };
    kit::deck(to, area, base + DECK, base);
    kit::lift(to, c.plus(-1.58, 0.0, -6.0), 0.0);
}

fn ferry(to: &mut Canvas, room: &Room<'_>, c: Vec3) {
    let base = room.s.base;
    let (z0, z1) = (c.z - 8.0, c.z - 4.0);
    kit::deck(to, Rect { x0: c.x - 9.0, x1: c.x - 5.0, z0, z1 }, base + DECK, base);
    kit::ladder(to, c.plus(-7.0, 0.0, -3.52));
    kit::deck(to, Rect { x0: c.x + 5.0, x1: c.x + 9.0, z0, z1 }, base + DECK, base);
    kit::lift(to, c.plus(-3.58, 2.95, -6.0), 7.16);
}

fn strongroom(to: &mut Canvas, room: &Room<'_>, c: Vec3) {
    let at = c.plus(-6.0, 0.0, 4.0);
    if !room.fits(at, 2.4, 2.4) {
        return;
    }
    let front = Frame::facing(at, vec3(1.0, 0.0, 0.0));
    match room.s.level {
        stage::TEMPLE | stage::CITADEL => authored::monument(&mut Brush { to, f: front }, 0),
        stage::ARCHIVE => authored::reading(to, at, 1),
        _ => kit::desk(&mut Brush { to, f: front }, finish::AMBER),
    }
}

fn tanks(to: &mut Canvas, room: &Room<'_>, c: Vec3) {
    for (x, east) in [(-6.0, 0), (6.0, 1)] {
        let foot = c.plus(x, 0.0, 3.0);
        if !room.fits(foot, 1.45, 1.45) {
            continue;
        }
        if to.pods.len() < TANK_PODS {
            let mature = (room.id + east) % 2 == 0;
            let f = Frame::facing(foot, vec3(0.0, 0.0, -1.0));
            pod::standing(&mut Brush { to: &mut *to, f }, room.s.roof, b'T', mature, 2.25);
            continue;
        }
        to.tube(room.p.trim, foot, foot.plus(0.0, 3.5, 0.0), 1.45, 18);
        to.block(foot.sub(vec3(1.4, 0.0, 1.4)), foot.plus(1.4, 3.5, 1.4));
        to.tube(finish::COPPER, foot.plus(0.0, 3.5, 0.0), foot.plus(0.0, 6.0, 0.0), 0.26, 16);
    }
}

fn lights(to: &mut Canvas, room: &Room<'_>, c: Vec3, intact: Side) {
    let (s, p) = (room.s, room.p);
    if s.compound() {
        let at = s.bay.centre().plus(0.0, s.roof - 2.0, 0.0);
        hanging_lamp(to, p.lamp, at, s.roof, true, p.light.scale(0.55));
    }
    to.name_plaque(&wall_frame(s, SOUTH).moved(vec3(0.0, 0.0, 0.23)), s.roof - 1.0, 0.095);
    hanging_lamp(to, p.lamp, c.plus(-3.0, 4.7, 0.0), s.roof, true, p.light);
    let mut b = Brush { to, f: wall_frame(s, intact) };
    kit::wall_lamp(&mut b, 8.0, s.base + (4.0 - FLOOR), p.lamp, p.light.scale(0.55));
}

/// Builds a room in its style.
pub fn build(to: &mut Canvas, room: &Room<'_>) {
    let (s, c, style) = (room.s, room.s.floor(), room.s.style);
    enclose(to, room);
    // The bay may take the place of the western wall.
    let intact = if s.compound() && s.bay.x0 == s.outline.x0 { EAST } else { WEST };
    let across = if s.compound() { intact } else { EAST };
    lights(to, room, c, intact);
    if style == chamber::LOFT || style == chamber::FERRY || style == chamber::TANKS {
        loose_crate(to, c.plus(6.0, 0.0, -5.0), 0.8, 0.72);
        barrel(to, c.plus(7.0, 0.0, 6.0), room.id % 4 == 0);
    }
    match style {
        chamber::WORKSHOP => mirror(to, room, across),
        chamber::GALLERY => {
            if s.plots == 1 {
                mirror(to, room, intact);
            }
            gallery(to, room, c);
        }
        chamber::LOFT => {
            loft(to, room, c);
            mirror(to, room, across);
        }
        chamber::FERRY => ferry(to, room, c),
        chamber::MACHINERY => {
            // The exhaust clears the head of a door even on a short wall.
            kit::blower(to, wall_frame(s, SOUTH).point(vec3(0.0, s.roof - 1.48, 0.4)), 1.08);
            kit::pipes(&mut Brush { to, f: wall_frame(s, intact) }, -7.0, 7.0, s.base + (5.4 - FLOOR), 3);
        }
        chamber::VAULT => {
            strongroom(to, room, c);
            mirror(to, room, if s.compound() { intact } else { SOUTH });
        }
        chamber::TANKS => {
            mirror(to, room, intact);
            tanks(to, room, c);
        }
        chamber::STACKS if s.level == stage::ARCHIVE => authored::reading_room(to, room, c),
        chamber::ARENA => {
            for x in [-5.0, 5.0] {
                kit::barrier(to, c.plus(x, 0.0, -4.0), 2.8);
            }
            mirror(to, room, across);
        }
        chamber::PORTAL => rift::gateway(to, s.level, c.plus(0.0, rift::HEIGHT, 0.0)),
        _ => {}
    }
}
