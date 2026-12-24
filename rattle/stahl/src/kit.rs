//! The equipment that all levels share. `base` is the middle of a thing's underside.

use crate::canvas::{Brush, Canvas, Frame, Prop, finish, motion, prop};
use crate::geometry::{Rect, TAU, Vec3, cos, high, low, sin, vec3};

pub const SIDES: [f32; 2] = [-1.0, 1.0];

/// A tube from one height above a point to another.
pub fn upright(to: &mut Canvas, finish: u32, base: Vec3, from: f32, top: f32, radius: f32, sides: u32) {
    to.tube(finish, base.plus(0.0, from, 0.0), base.plus(0.0, top, 0.0), radius, sides);
}

pub fn block_around(to: &mut Canvas, base: Vec3, half: f32, height: f32) {
    to.block(base.sub(vec3(half, 0.0, half)), base.plus(half, height, half));
}

// Loose things.

pub fn loose_crate(to: &mut Canvas, base: Vec3, side: f32, height: f32) {
    to.props.push(Prop { kind: prop::CRATE, base, half: side * 0.5, height });
}

/// Fuel blows up when shot.
pub fn barrel(to: &mut Canvas, base: Vec3, fuel: bool) {
    let kind = if fuel { prop::FUEL } else { prop::DRUM };
    to.props.push(Prop { kind, base, half: 0.42, height: 1.15 });
}

// Structures.

/// A raised deck on posts at most 5 m apart.
pub fn deck(to: &mut Canvas, area: Rect, top: f32, ground: f32) {
    let c = area.centre().plus(0.0, top - 0.15, 0.0);
    let (width, depth) = (area.x1 - area.x0, area.z1 - area.z0);
    to.solid(finish::WALKWAY, c, vec3(width, 0.3, depth));
    to.box_(finish::IRON, c.plus(0.0, -0.23, 0.0), vec3(width - 0.1, 0.16, depth - 0.1));
    let columns = high(2.0, (width / 5.0).ceil() + 1.0) as i32;
    let rows = high(2.0, (depth / 5.0).ceil() + 1.0) as i32;
    let height = top - 0.3 - ground;
    let between = |a: f32, b: f32, i: i32, count: i32| a + (b - a) * (i as f32 / (count - 1) as f32);
    for i in 0..columns {
        for j in 0..rows {
            if i > 0 && i < columns - 1 && j > 0 && j < rows - 1 {
                continue;
            }
            let x = between(area.x0 + 0.3, area.x1 - 0.3, i, columns);
            let z = between(area.z0 + 0.3, area.z1 - 0.3, j, rows);
            to.solid(finish::IRON, vec3(x, ground + height * 0.5, z), vec3(0.2, height, 0.2));
        }
    }
}

/// Solid steps that climb along an axis from the middle of the lowest edge.
pub fn steps(to: &mut Canvas, foot: Vec3, ascent: Vec3, count: u32, width: f32) {
    let (rise, run) = (0.2, 0.32);
    for i in 0..count {
        let i = i as f32;
        let top = rise * (i + 1.0);
        let centre = foot.add(ascent.scale(run * (i + 0.5))).plus(0.0, top * 0.5, 0.0);
        let size = if ascent.x != 0.0 { vec3(run, top, width) } else { vec3(width, top, run) };
        to.solid(finish::WALKWAY, centre, size);
    }
}

/// A handrail between two points of a deck, along X or Z.
pub fn railing(to: &mut Canvas, a: Vec3, b: Vec3) {
    let along = b.sub(a);
    let posts = high(2.0, (along.length() / 1.8).floor() + 1.0) as u32;
    for i in 0..posts {
        let post = a.add(along.scale(i as f32 / (posts - 1) as f32));
        to.box_(finish::IRON, post.plus(0.0, 0.5, 0.0), vec3(0.08, 1.0, 0.08));
    }
    to.tube(finish::COPPER, a.plus(0.0, 1.0, 0.0), b.plus(0.0, 1.0, 0.0), 0.05, 8);
    to.tube(finish::IRON, a.plus(0.0, 0.52, 0.0), b.plus(0.0, 0.52, 0.0), 0.03, 6);
    let lo = vec3(low(a.x, b.x) - 0.05, a.y, low(a.z, b.z) - 0.05);
    to.block(lo, vec3(high(a.x, b.x) + 0.05, a.y + 1.0, high(a.z, b.z) + 0.05));
}

/// A ladder onto a deck 3.15 m above its foot, towards -Z. The deck's edge is 0.48 m behind the foot.
pub fn ladder(to: &mut Canvas, foot: Vec3) {
    to.climb(foot);
    for x in [-0.40, 0.40] {
        to.tube(finish::COPPER, foot.plus(x, 0.0, -0.33), foot.plus(x, 4.0, -0.33), 0.061, 16);
    }
    for j in 0..12 {
        let y = 0.20 + j as f32 * 0.29;
        to.tube(finish::PEARL, foot.plus(-0.40, y, -0.32), foot.plus(0.40, y, -0.32), 0.045, 16);
    }
}

/// A platform that goes up, or `slide` metres along X.
pub fn lift(to: &mut Canvas, base: Vec3, slide: f32) {
    to.lift(base, slide);
    to.solid(finish::WALKWAY, base.plus(0.0, 0.10, 0.0), vec3(2.8, 0.2, 2.8));
    to.box_(finish::STRIPE, base.plus(0.0, 0.19, 1.34), vec3(2.8, 0.04, 0.1));
    to.still();
}

/// A concrete barrier along X with a hazard band.
pub fn barrier(to: &mut Canvas, base: Vec3, length: f32) {
    to.solid(finish::WALL, base.plus(0.0, 0.225, 0.0), vec3(length, 0.45, 0.62));
    to.solid(finish::WALL, base.plus(0.0, 0.725, 0.0), vec3(length, 0.55, 0.32));
    to.box_(finish::STRIPE, base.plus(0.0, 1.02, 0.0), vec3(length, 0.04, 0.34));
}

/// A crate in an iron frame that stands slightly proud of its panels.
pub fn crate_(to: &mut Canvas, base: Vec3, size: Vec3, body: u32) {
    let c = base.plus(0.0, size.y * 0.5, 0.0);
    to.solid(body, c, size);
    let bar = 0.09;
    let edge = bar + 0.03;
    for x in SIDES {
        for z in SIDES {
            let corner = c.plus(x * (size.x - bar) * 0.5, 0.0, z * (size.z - bar) * 0.5);
            to.box_(finish::IRON, corner, vec3(edge, size.y + 0.03, edge));
        }
    }
    for side in SIDES {
        let y = side * (size.y - bar) * 0.5;
        for s in SIDES {
            to.box_(finish::IRON, c.plus(0.0, y, s * (size.z - bar) * 0.5), vec3(size.x, edge, edge));
            to.box_(finish::IRON, c.plus(s * (size.x - bar) * 0.5, y, 0.0), vec3(edge, edge, size.z));
        }
    }
}

/// A freight container 6.1 m long.
pub fn container(to: &mut Canvas, base: Vec3, along_x: bool, body: u32) {
    let normal = if along_x { vec3(0.0, 0.0, 1.0) } else { vec3(1.0, 0.0, 0.0) };
    let mut b = Brush { to, f: Frame::facing(base, normal) };
    b.solid(body, vec3(0.0, 1.3, 0.0), vec3(6.1, 2.6, 2.44));
    for side in SIDES {
        for k in -5..6 {
            b.cube(body, vec3(k as f32 * 0.52, 1.3, side * 1.235), vec3(0.14, 2.3, 0.06));
        }
        for y in [0.08, 2.52] {
            b.cube(finish::IRON, vec3(0.0, y, side * 1.2), vec3(6.16, 0.16, 0.1));
        }
        let x = side * 3.08;
        for y in [0.3, 2.3] {
            b.rod(finish::PEARL, vec3(x, y, -0.9), vec3(x, y, 0.9), 0.03, 6);
        }
        for z in [-0.35, 0.35] {
            b.rod(finish::PEARL, vec3(x, 0.15, z), vec3(x, 2.45, z), 0.03, 6);
        }
    }
}

// Lamps.

/// A strip light that hangs from the roof.
pub fn hanging_lamp(to: &mut Canvas, tube: u32, at: Vec3, roof: f32, along_x: bool, colour: Vec3) {
    let size = |length: f32, height: f32, width: f32| {
        if along_x { vec3(length, height, width) } else { vec3(width, height, length) }
    };
    to.box_(finish::BLACK, at.plus(0.0, 0.14, 0.0), size(2.4, 0.2, 0.5));
    to.box_(tube, at, size(2.1, 0.07, 0.26));
    for end in SIDES {
        let top = if along_x { at.plus(end, 0.24, 0.0) } else { at.plus(0.0, 0.24, end) };
        to.tube(finish::IRON, top, vec3(top.x, roof, top.z), 0.03, 6);
    }
    to.light(at.sub(vec3(0.0, 0.34, 0.0)), colour, 0.4);
}

/// A vertical strip light on a wall.
pub fn wall_lamp(b: &mut Brush<'_>, along: f32, y: f32, tube: u32, colour: Vec3) {
    b.cube(finish::GUNMETAL, vec3(along, y, 0.06), vec3(0.42, 1.9, 0.12));
    b.cube(tube, vec3(along, y, 0.14), vec3(0.2, 1.6, 0.06));
    b.light(vec3(along, y, 0.62), colour, 0.35);
}

// Machines.

/// An equipment cabinet around the middle of the frame.
pub fn rack(b: &mut Brush<'_>) {
    b.solid(finish::BLACK, vec3(0.0, 1.15, 0.0), vec3(1.0, 2.3, 0.8));
    b.cube(finish::GUNMETAL, vec3(0.0, 2.33, 0.0), vec3(1.06, 0.06, 0.86));
    for i in 0..5 {
        let y = 0.42 + i as f32 * 0.4;
        let lamp = if i % 3 == 1 { finish::AMBER } else { finish::JADE };
        b.cube(finish::GUNMETAL, vec3(0.0, y, 0.405), vec3(0.86, 0.3, 0.012));
        b.cube(lamp, vec3(-0.24, y + 0.08, 0.415), vec3(0.3, 0.04, 0.012));
    }
}

/// A desk with a terminal. The operator stands in front of it.
pub fn desk(b: &mut Brush<'_>, display: u32) {
    b.solid(finish::GUNMETAL, vec3(0.0, 0.425, 0.0), vec3(2.2, 0.85, 0.9));
    b.cube(finish::BLACK, vec3(0.0, 0.88, 0.0), vec3(2.3, 0.06, 1.0));
    for x in [-0.9, 0.9] {
        b.cube(finish::IRON, vec3(x, 1.24, -0.25), vec3(0.065, 0.64, 0.045));
    }
    b.cube(finish::IRON, vec3(0.0, 0.965, -0.25), vec3(1.85, 0.07, 0.06));
    b.to.terminal(&b.f);
    b.cube(display, vec3(0.9, 1.0, -0.245), vec3(0.035, 0.025, 0.02));
    b.cube(finish::PEARL, vec3(0.0, 0.92, 0.2), vec3(1.2, 0.03, 0.3));
}

/// Pipes along a wall between two places, the lowest at height `y`.
pub fn pipes(b: &mut Brush<'_>, from: f32, end: f32, y: f32, count: u32) {
    for i in 0..count {
        let height = y + i as f32 * 0.52;
        let pipe = if i % 2 != 0 { finish::COPPER } else { finish::IRON };
        b.rod(pipe, vec3(from, height, 0.24), vec3(end, height, 0.24), 0.16, 16);
        let mut t = from + 1.2;
        while t < end {
            b.rod(finish::IRON, vec3(t, height, 0.24), vec3(t + 0.14, height, 0.24), 0.22, 16);
            t += 3.2;
        }
    }
}

/// A ring in the XY plane that faces -Z.
fn hoop(to: &mut Canvas, finish: u32, centre: Vec3, radius: f32, width: f32) {
    let spoke = |j: u32| {
        let a = TAU * j as f32 / 32.0;
        vec3(cos(a), sin(a), 0.0)
    };
    for j in 0..32 {
        let (u, v) = (spoke(j), spoke(j + 1));
        let inner = radius - width;
        to.quad(
            finish,
            centre.add(u.scale(inner)),
            centre.add(u.scale(radius)),
            centre.add(v.scale(radius)),
            centre.add(v.scale(inner)),
        );
    }
}

/// A wall fan that faces -Z.
pub fn blower(to: &mut Canvas, hub: Vec3, radius: f32) {
    let square = radius * 2.48;
    to.box_(finish::GUNMETAL, hub.plus(0.0, 0.0, 0.19), vec3(square, square, 0.40));
    to.tube(finish::BLACK, hub.plus(0.0, 0.0, -0.04), hub.plus(0.0, 0.0, 0.12), radius * 1.07, 40);
    hoop(to, finish::COPPER, hub.plus(0.0, 0.0, -0.14), radius * 1.12, radius * 0.11);
    to.group(motion::FAN, 0, hub);
    for i in 0..7 {
        let a = TAU * i as f32 / 7.0;
        let u = vec3(cos(a), sin(a), 0.0);
        let v = vec3(-u.y, u.x, 0.0);
        to.quad(
            finish::PEARL,
            u.scale(radius * 0.16),
            u.scale(radius * 0.96).add(v.scale(radius * 0.07)),
            u.scale(radius * 0.79).add(v.scale(radius * 0.40)).plus(0.0, 0.0, -0.075),
            u.scale(radius * 0.31).add(v.scale(radius * 0.18)),
        );
    }
    to.tube(finish::COPPER, vec3(0.0, 0.0, -0.155), vec3(0.0, 0.0, 0.0), radius * 0.22, 16);
    to.still();
    hoop(to, finish::IRON, hub.plus(0.0, 0.0, -0.23), radius * 0.71, 0.021);
    for j in SIDES {
        let from = hub.plus(j * radius * 0.83, -radius * 0.7, -0.24);
        to.tube(finish::BLACK, from, hub.plus(-j * radius * 0.83, radius * 0.7, -0.24), 0.027, 6);
    }
}

/// A machine whose four arms with spikes turn at knee height.
pub fn spike_rotor(to: &mut Canvas, floor: Vec3, stone: bool) {
    let hub = floor.plus(0.0, 1.04, 0.0);
    upright(to, if stone { finish::BASALT } else { finish::IRON }, floor, 0.0, 0.33, 1.0, 12);
    to.tube(finish::COPPER, floor.plus(0.0, 0.32, 0.0), hub, 0.49, 12);
    to.block(floor.sub(vec3(0.55, 0.0, 0.55)), hub.plus(0.55, 0.15, 0.55));
    to.rotor(hub);
    to.tube(finish::GUNMETAL, vec3(0.0, -0.24, 0.0), vec3(0.0, 0.24, 0.0), 0.80, 12);
    let arm = if stone { finish::COPPER } else { finish::SILVER };
    for axis in [vec3(1.0, 0.0, 0.0), vec3(-1.0, 0.0, 0.0), vec3(0.0, 0.0, 1.0), vec3(0.0, 0.0, -1.0)] {
        let side = axis.cross(vec3(0.0, 1.0, 0.0)).scale(0.22);
        let up = vec3(0.0, 0.18, 0.0);
        to.tube(arm, axis.scale(0.56), axis.scale(1.78), 0.18, 8);
        to.tube(finish::GUNMETAL, axis.scale(1.53), axis.scale(1.70), 0.235, 8);
        let (base, tip) = (axis.scale(1.66), axis.scale(2.48));
        let rim = [base.add(side), base.add(up), base.sub(side), base.sub(up)];
        for i in 0..4 {
            to.triangle(finish::PEARL, rim[i], rim[(i + 1) % 4], tip);
        }
    }
    to.box_(finish::AMBER, vec3(1.60, 0.21, 0.0), vec3(0.15, 0.07, 0.16));
    to.still();
}
