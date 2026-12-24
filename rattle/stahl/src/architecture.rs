//! What makes a room of a bare shell: vaults, sloping walls, cornices and the strips on a hall's
//! floor. None of it is an obstacle.

use crate::canvas::{Brush, Canvas, Frame, finish};
use crate::geometry::{Rect, TAU, Vec3, cos, high, low, sin, vec3};
use crate::model::{masonry, stage};
use crate::room::Room;

/// A solid rib between matching sections of an arch.
fn rib(to: &mut Canvas, finish: u32, f: &Frame, from: Vec3, end: Vec3, width: f32) {
    let depth = width * 0.5;
    let at = |p: Vec3, z: f32| f.point(vec3(p.x, p.y, z));
    let up = |p: Vec3| p.plus(0.0, 0.31, 0.0);
    let (al, ar) = (at(from, -depth), at(from, depth));
    let (zl, zr) = (at(end, -depth), at(end, depth));
    to.quad(finish, al, zl, zr, ar);
    to.quad(finish, ar, zr, up(zr), up(ar));
    to.quad(finish, zl, al, up(al), up(zl));
    to.quad(finish, up(ar), up(zr), up(zl), up(al));
}

/// Two arches across a plot.
pub fn vault(to: &mut Canvas, room: &Room<'_>, plot: Rect) {
    let (roof, stone) = (room.s.roof, masonry(room.s.level));
    let c = plot.centre();
    let w = (plot.x1 - plot.x0) * 0.5 - 0.32;
    let d = (plot.z1 - plot.z0) * 0.5;
    let (body, width) = if stone { (room.p.trim, 0.82) } else { (finish::GUNMETAL, 0.48) };
    for z in [-0.5 * d, 0.5 * d] {
        let f = Frame::facing(vec3(c.x, 0.0, c.z + z), vec3(0.0, 0.0, 1.0));
        for hand in [-1.0, 1.0] {
            let points = [
                vec3(hand * w, roof - 2.6, 0.0),
                vec3(hand * (w - 1.6), roof - 1.36, 0.0),
                vec3(hand * (w * 0.58), roof - 0.75, 0.0),
                vec3(0.0, roof - 0.32, 0.0),
            ];
            for i in 1..points.len() {
                rib(to, body, &f, points[i - 1], points[i], width);
            }
            if !stone {
                let foot = f.point(vec3(hand * (w - 0.6), roof - 1.55, 0.3));
                to.tube(finish::COPPER, foot, f.point(vec3(hand * w * 0.42, roof - 0.38, 0.3)), 0.085, 16);
            }
        }
    }
}

/// A strip between two lines along a wall, each with its depth and height. Clipped ends meet those
/// of the next wall.
fn band(to: &mut Canvas, finish: u32, f: &Frame, end: f32, foot: (f32, f32), head: (f32, f32)) {
    to.quad(
        finish,
        f.point(vec3(-end + foot.0, foot.1, foot.0)),
        f.point(vec3(end - foot.0, foot.1, foot.0)),
        f.point(vec3(end - head.0, head.1, head.0)),
        f.point(vec3(-end + head.0, head.1, head.0)),
    );
}

/// The slope or the cove between a wall and the ceiling.
pub fn slope(to: &mut Canvas, room: &Room<'_>, f: &Frame, span: f32) {
    if span < 3.2 {
        return;
    }
    let (end, h) = (span * 0.5 - 0.16, room.s.roof - f.origin.y);
    if (room.id + room.s.level) % 2 == 0 {
        let depth = low(end * 0.48, 1.75);
        band(to, room.p.wall, f, end, (0.05, h - 2.15), (depth, h - 0.15));
        return;
    }
    let depth = low(end * 0.48, 2.3);
    let point = |i: i32| {
        let a = i as f32 * (TAU / 4.0) / 5.0;
        (0.04 + depth * (1.0 - cos(a)), h - 2.25 + 2.15 * sin(a))
    };
    for i in 0..5 {
        band(to, room.p.wall, f, end, point(i), point(i + 1));
    }
}

/// The main duct or cornice follows the room's outline, including the returns into an alcove.
pub fn cornice(to: &mut Canvas, wall: Frame, length: f32, y: f32, level: usize) {
    let stone = masonry(level);
    let timber = level == stage::FOUNDRY || level == stage::ARCHIVE;
    let (body, edge) = if timber {
        (finish::TIMBER, finish::PLANKS)
    } else if level == stage::TEMPLE {
        (finish::SANDSTONE, finish::GOLD)
    } else if stone {
        (finish::BASALT, finish::IRON)
    } else {
        (finish::GUNMETAL, finish::SLATE)
    };
    let mut b = Brush { to, f: wall };
    b.cube(body, vec3(0.0, y, 0.21), vec3(length, if stone { 0.49 } else { 0.32 }, 0.42));
    b.cube(edge, vec3(0.0, y + 0.17, 0.25), vec3(length, 0.1, 0.52));
    let spans = high(1.0, (length / 5.2).floor()) as i32;
    for i in 0..spans {
        let x = length * ((i as f32 + 0.5) / spans as f32 - 0.5);
        if stone || timber {
            b.cube(body, vec3(x, y - 0.38, 0.18), vec3(0.52, 0.6, 0.36));
            b.cube(body, vec3(x, y - 0.73, 0.12), vec3(0.35, 0.15, 0.24));
        } else {
            b.cube(finish::IRON, vec3(x, y, 0.23), vec3(0.14, 0.46, 0.47));
        }
    }
}

/// A service trench or a stone inlay joins the plots of a hall. Each strip ends at a plate, so
/// that no faces overlap.
pub fn trench(to: &mut Canvas, room: &Room<'_>) {
    let s = room.s;
    let stone = masonry(s.level);
    let (edging, bed) = if stone { (finish::COPPER, finish::BASALT) } else { (finish::IRON, finish::WALKWAY) };
    for i in 0..s.plots {
        let plot = s.hall_plots[i];
        let start = plot.centre().plus(0.0, s.base, 0.0);
        to.box_(edging, start.plus(0.0, 0.003, 0.0), vec3(1.12, 0.006, 1.12));
        to.box_(bed, start.plus(0.0, 0.008, 0.0), vec3(0.88, 0.004, 0.88));
        for j in 0..s.plots {
            let next = s.hall_plots[j];
            let east = next.x0 == plot.x1 && next.z0 == plot.z0;
            let south = next.z0 == plot.z1 && next.x0 == plot.x0;
            if east || south {
                strip(to, start, next.centre().plus(0.0, s.base, 0.0), east, edging, bed);
            }
        }
    }
}

fn strip(to: &mut Canvas, start: Vec3, end: Vec3, east: bool, edging: u32, bed: u32) {
    let length = if east { end.x - start.x } else { end.z - start.z };
    let normal = if east { vec3(0.0, 0.0, 1.0) } else { vec3(1.0, 0.0, 0.0) };
    let mut b = Brush { to, f: Frame::facing(start.add(end).scale(0.5), normal) };
    b.cube(edging, vec3(0.0, 0.002, 0.0), vec3(length - 1.12, 0.004, 0.64));
    b.cube(bed, vec3(0.0, 0.005, 0.0), vec3(length - 1.12, 0.002, 0.5));
    let bays = (length / 2.4) as i32;
    for i in 1..bays {
        let x = length * (i as f32 / bays as f32 - 0.5);
        b.cube(edging, vec3(x, 0.008, 0.0), vec3(0.08, 0.004, 0.5));
    }
}
