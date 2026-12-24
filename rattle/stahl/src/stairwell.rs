//! A stairwell between two storeys.

use crate::canvas::{Canvas, Frame, finish};
use crate::geometry::{STOREY, Sector, Vec3, high, magnitude, vec3};
use crate::kit::hanging_lamp;
use crate::room::{Palette, Room};
use crate::shell::{NORTH, SOUTH, Trim, shell, wall_frame};

const WELL_X: f32 = 4.6;
const WELL_Z0: f32 = -4.6;
const WELL_Z1: f32 = 6.6;
const SLAB: f32 = 0.36;
const STEPS: u32 = 26; // In each of the two flights.
const TREAD: f32 = 0.30;
const RUN: f32 = 26.0 * TREAD;
const RISE: f32 = (STOREY * 0.5) / 26.0;
const LANE_OFFSET: f32 = 2.45;
const LANE_WIDTH: f32 = 3.70;

/// A glass balustrade along X or Z. The obstacle is invisible, so that the glass lets rays through.
fn balustrade(to: &mut Canvas, a: Vec3, b: Vec3, lamp: u32) {
    let mid = a.add(b).scale(0.5);
    let d = b.sub(a);
    let along_x = magnitude(d.x) >= magnitude(d.z);
    let length = if along_x { magnitude(d.x) } else { magnitude(d.z) };
    if length < 0.15 {
        return;
    }
    let size = |along: f32, height: f32, across: f32| {
        if along_x { vec3(along, height, across) } else { vec3(across, height, along) }
    };
    let obstacle = size(length, 1.08, 0.16);
    to.block(mid.sub(obstacle.scale(0.5)), mid.plus(obstacle.x * 0.5, obstacle.y, obstacle.z * 0.5));
    let glass = high(0.08, length - 0.12);
    to.box_(finish::IRON, mid.plus(0.0, 0.06, 0.0), size(length, 0.12, 0.18));
    to.box_(finish::GLASS, mid.plus(0.0, 0.54, 0.0), size(glass, 0.80, 0.045));
    to.tube(finish::COPPER, a.plus(0.0, 1.04, 0.0), b.plus(0.0, 1.04, 0.0), 0.048, 12);
    to.tube(lamp, a.plus(0.0, 0.94, 0.0), b.plus(0.0, 0.94, 0.0), 0.024, 10);
    let spans = high(1.0, (length / 2.2).round()) as u32;
    for i in 0..spans + 1 {
        let at = a.add(d.scale(i as f32 / spans as f32));
        to.box_(finish::GUNMETAL, at.plus(0.0, 0.53, 0.0), vec3(0.09, 1.06, 0.09));
    }
}

fn inclined_rail(to: &mut Canvas, foot: Vec3, head: Vec3, lamp: u32) {
    to.tube(finish::COPPER, foot.plus(0.0, 1.02, 0.0), head.plus(0.0, 1.02, 0.0), 0.046, 12);
    to.tube(lamp, foot.plus(0.0, 0.62, 0.0), head.plus(0.0, 0.62, 0.0), 0.028, 10);
    to.tube(finish::GUNMETAL, foot.sub(vec3(0.0, 0.14, 0.0)), head.sub(vec3(0.0, 0.14, 0.0)), 0.085, 10);
    for i in 0..6 {
        let at = foot.add(head.sub(foot).scale(i as f32 / 5.0));
        to.tube(finish::GUNMETAL, at.sub(vec3(0.0, 0.08, 0.0)), at.plus(0.0, 1.02, 0.0), 0.038, 8);
    }
}

/// The heights of the lower storey, the half landing and the upper storey, and the middle.
#[derive(Clone, Copy)]
struct Well {
    y0: f32,
    middle: f32,
    y1: f32,
    c: Vec3,
    /// Where the flights turn.
    turn: f32,
}

/// The upper storey's floor around the opening, with its edges.
fn upper_floor(to: &mut Canvas, s: &Sector, p: &Palette, w: Well) {
    let (all, c, y1) = (s.outline, w.c, w.y1);
    let slabs = [
        (all.x0, c.x - WELL_X, all.z0, all.z1),
        (c.x + WELL_X, all.x1, all.z0, all.z1),
        (c.x - WELL_X, c.x + WELL_X, all.z0, c.z + WELL_Z0),
        (c.x - WELL_X, c.x + WELL_X, c.z + WELL_Z1, all.z1),
    ];
    for (x0, x1, z0, z1) in slabs {
        if x1 - x0 > 0.05 && z1 - z0 > 0.05 {
            let centre = vec3((x0 + x1) * 0.5, y1 - SLAB * 0.5, (z0 + z1) * 0.5);
            to.solid(p.floor, centre, vec3(x1 - x0, SLAB, z1 - z0));
        }
    }
    let y = y1 - SLAB * 0.5;
    let across = vec3(WELL_X * 2.0 + 0.24, SLAB + 0.04, 0.14);
    to.box_(finish::GUNMETAL, vec3(c.x, y, c.z + WELL_Z0 - 0.06), across);
    to.box_(finish::GUNMETAL, vec3(c.x, y, c.z + WELL_Z1 + 0.06), across);
    let z = c.z + (WELL_Z0 + WELL_Z1) * 0.5;
    for side in [-1.0, 1.0] {
        let edge = vec3(c.x + side * (WELL_X + 0.06), y, z);
        to.box_(finish::GUNMETAL, edge, vec3(0.14, SLAB + 0.04, WELL_Z1 - WELL_Z0 + 0.24));
        let cove = vec3(c.x + side * (WELL_X - 0.02), y1 - SLAB - 0.03, z);
        to.box_(p.lamp, cove, vec3(0.05, 0.04, WELL_Z1 - WELL_Z0 - 0.2));
    }
}

fn half_landing(to: &mut Canvas, p: &Palette, w: Well) {
    let c = w.c;
    let depth = (c.z + WELL_Z1) - w.turn;
    let centre = vec3(c.x, w.middle - 0.16, w.turn + depth * 0.5);
    to.solid(p.floor, centre, vec3(WELL_X * 2.0, 0.32, depth));
    let edge = vec3(c.x, w.middle - 0.16, w.turn - 0.05);
    to.box_(finish::GUNMETAL, edge, vec3(WELL_X * 2.0, 0.34, 0.12));
    for side in [-1.0, 1.0] {
        let foot = vec3(c.x + side * (WELL_X - 0.22), w.y0, c.z + WELL_Z1 - 0.22);
        let height = w.middle - 0.32 - w.y0;
        to.tube(finish::GUNMETAL, foot, foot.plus(0.0, height, 0.0), 0.18, 16);
        to.tube(finish::COPPER, foot.plus(0.0, 0.12, 0.0), foot.plus(0.0, 0.28, 0.0), 0.22, 16);
        to.block(foot.sub(vec3(0.20, 0.0, 0.20)), foot.plus(0.20, height, 0.20));
    }
}

fn rails(to: &mut Canvas, p: &Palette, x: f32, foot: (f32, f32), head: (f32, f32)) {
    for x in [x - LANE_WIDTH * 0.5 - 0.06, x + LANE_WIDTH * 0.5 + 0.06] {
        inclined_rail(to, vec3(x, foot.0, foot.1), vec3(x, head.0, head.1), p.lamp);
    }
}

/// The first flight is solid. The second leaves nearly 5 m of clear headroom below.
fn flights(to: &mut Canvas, p: &Palette, w: Well) {
    let c = w.c;
    let west = c.x - LANE_OFFSET;
    let tread = vec3(LANE_WIDTH + 0.02, 0.045, TREAD + 0.015);
    for i in 0..STEPS {
        let top = w.y0 + (i + 1) as f32 * RISE;
        let z = c.z + WELL_Z0 + (i as f32 + 0.5) * TREAD;
        to.solid(p.trim, vec3(west, (w.y0 + top) * 0.5, z), vec3(LANE_WIDTH, top - w.y0, TREAD));
        to.box_(finish::WALKWAY, vec3(west, top - 0.022, z), tread);
    }
    rails(to, p, west, (w.y0, c.z + WELL_Z0), (w.middle, w.turn));

    let east = c.x + LANE_OFFSET;
    for i in 0..STEPS {
        let top = w.middle + (i + 1) as f32 * RISE;
        let bottom = top - 0.48;
        let z = w.turn - (i as f32 + 0.5) * TREAD;
        to.solid(p.trim, vec3(east, (bottom + top) * 0.5, z), vec3(LANE_WIDTH, top - bottom, TREAD));
        to.box_(finish::WALKWAY, vec3(east, top - 0.022, z), tread);
    }
    rails(to, p, east, (w.middle, w.turn), (w.y1, c.z + WELL_Z0));
    // Nobody can fall into the gap between the flights.
    to.block(vec3(c.x - 0.54, w.y0 + 0.4, c.z + WELL_Z0 + 0.2), vec3(c.x + 0.54, w.y1 + 1.05, w.turn - 0.1));
}

fn balustrades(to: &mut Canvas, p: &Palette, w: Well) {
    let (c, mid, y1) = (w.c, w.middle, w.y1);
    let south = c.z + WELL_Z1 - 0.08;
    balustrade(to, vec3(c.x - WELL_X, mid, south), vec3(c.x + WELL_X, mid, south), p.lamp);
    for x in [c.x - WELL_X + 0.08, c.x + WELL_X - 0.08] {
        balustrade(to, vec3(x, mid, w.turn), vec3(x, mid, south), p.lamp);
    }
    // The second flight's mouth stays open.
    let (west, east) = (c.x - WELL_X - 0.10, c.x + WELL_X + 0.10);
    let (north, south) = (c.z + WELL_Z0 - 0.10, c.z + WELL_Z1 + 0.10);
    balustrade(to, vec3(west, y1, north), vec3(west, y1, south), p.lamp);
    balustrade(to, vec3(east, y1, north), vec3(east, y1, south), p.lamp);
    balustrade(to, vec3(west, y1, south), vec3(east, y1, south), p.lamp);
    balustrade(to, vec3(west, y1, north), vec3(c.x + 0.55, y1, north), p.lamp);
}

/// The number of a storey, from -1 for the cellar up to 3.
fn storey_plaque(to: &mut Canvas, storey: i32, wall: &Frame, y: f32) {
    let mut text = Vec::new();
    text.extend_from_slice("FLOOR ".as_bytes());
    if storey < 0 {
        text.push(b'-');
    }
    let digit = if storey < 0 { -storey } else { storey };
    text.push(b'0' + digit as u8);
    to.plaque(&text, wall, y, 0.12);
}

pub fn build(to: &mut Canvas, room: &Room<'_>) {
    shell(to, room, &Trim::of(&room.p));
    let (s, p, c) = (room.s, room.p, room.s.centre());
    let y0 = s.base;
    let w = Well { y0, middle: y0 + STOREY * 0.5, y1: y0 + STOREY, c, turn: c.z + WELL_Z0 + RUN };
    upper_floor(to, s, &p, w);
    half_landing(to, &p, w);
    flights(to, &p, w);
    balustrades(to, &p, w);

    let (south, north) = (wall_frame(s, SOUTH), wall_frame(s, NORTH));
    storey_plaque(to, s.storey, &south, y0 + 4.8);
    storey_plaque(to, s.storey + 1, &south, w.y1 + 4.8);
    to.name_plaque(&north, w.y1 + 5.2, 0.095);

    to.light(vec3(c.x, y0 + 4.1, c.z - 7.5), p.light.scale(0.95), 0.48);
    to.light(vec3(c.x, w.middle + 3.4, c.z + 4.8), p.light.scale(0.85), 0.45);
    hanging_lamp(to, p.lamp, vec3(c.x, w.y1 + 4.6, c.z + 1.0), s.roof, true, p.light.scale(1.15));
}
