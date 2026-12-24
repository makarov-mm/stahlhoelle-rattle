//! The very first room: a flooded channel between two galleries, with a turbine at its north end.
//! It is the same in every campaign.

use crate::canvas::{Brush, Canvas, Frame, Pool, finish, motion};
use crate::geometry::{FLOOR, Rect, TAU, Vec3, cos, sin, vec3};
use crate::kit::{SIDES, block_around, upright};
use crate::laboratory;
use crate::room::Room;
use crate::shell::{EAST, side_wall, water_surface};

/// The game turns the wheel around the same point.
const HUB: Vec3 = vec3(0.0, 4.95, -16.95);
/// The water between the galleries. The game's shaders know its size and height, too.
pub const CHANNEL: Pool = Pool { centre: vec3(0.0, 0.26, 0.0), x: 6.0, z: 17.333333 };

// The turbine.

fn polar(angle: f32, radius: f32, z: f32) -> Vec3 {
    HUB.add(vec3(cos(angle) * radius, sin(angle) * radius, z))
}

/// A ring with an outer and an inner side, whose front is at `z`.
fn ring(to: &mut Canvas, finish: u32, outer: f32, inner: f32, z: f32, depth: f32, count: u32) {
    let back = vec3(0.0, 0.0, -depth);
    for i in 0..count {
        let a = TAU * i as f32 / count as f32;
        let c = TAU * (i + 1) as f32 / count as f32;
        let (p, q) = (polar(a, outer, z), polar(c, outer, z));
        let (r, s) = (polar(c, inner, z), polar(a, inner, z));
        to.quad(finish, p, q, r, s);
        to.quad(finish, p, p.add(back), q.add(back), q);
        to.quad(finish, r, r.add(back), s.add(back), s);
    }
}

fn wheel(to: &mut Canvas) {
    to.group(motion::TURBINE, 0, vec3(0.0, 0.0, 0.0));
    for i in 0..15 {
        let a = TAU * i as f32 / 15.0;
        let blade = if i % 3 == 0 { finish::ROTOR_COPPER } else { finish::ROTOR_STEEL };
        let (root, tip) = (polar(a, 0.88, 0.22), polar(a + 0.28, 3.54, -0.34));
        to.quad(blade, root, tip, polar(a + 0.52, 3.58, -0.56), polar(a + 0.48, 1.04, -0.12));
        to.tube(finish::ROTOR_STEEL, polar(a, 0.94, 0.23), polar(a + 0.28, 3.54, -0.32), 0.055, 6);
    }
    to.still();
}

fn turbine(to: &mut Canvas) {
    to.block(vec3(-4.55, 0.32, -18.40), vec3(4.55, 9.65, -16.19));
    let shaft = |z: f32| HUB.plus(0.0, 0.0, z);
    to.tube(finish::BLACK, shaft(-0.94), shaft(-0.68), 4.35, 80);
    ring(to, finish::IRON, 4.7, 4.23, 0.05, 0.85, 80);
    ring(to, finish::COPPER, 4.43, 4.19, 0.16, 0.12, 80);
    ring(to, finish::AMBER, 4.20, 4.12, 0.11, 0.08, 96);
    ring(to, finish::GUNMETAL, 4.10, 3.68, 0.07, 0.78, 80);
    ring(to, finish::JADE, 3.71, 3.59, -0.38, 0.1, 80);
    ring(to, finish::IRON, 1.15, 0.82, 0.50, 0.56, 48);
    for i in 0..24 {
        let a = TAU * i as f32 / 24.0;
        to.tube(finish::GUNMETAL, polar(a, 4.52, 0.06), polar(a, 4.52, 0.23), 0.105, 6);
        if i % 3 == 0 {
            to.tube(finish::AMBER, polar(a, 4.51, 0.232), polar(a, 4.51, 0.245), 0.047, 8);
        }
    }
    wheel(to);
    to.tube(finish::COPPER, shaft(0.12), shaft(0.68), 0.85, 32);
    to.tube(finish::AMBER, shaft(0.69), shaft(0.73), 0.61, 32);
    to.tube(finish::BLACK, shaft(0.74), shaft(0.76), 0.40, 32);
    sign(to, "07", HUB.plus(-0.0185, 0.0145, 0.77), 0.053);
    to.light(vec3(0.0, 6.9, -13.3), vec3(41.0, 12.0, 2.0), 0.65);
    to.light(vec3(-2.8, 2.4, -14.2), vec3(3.0, 19.0, 18.0), 0.45);
}

/// Paint on the north wall.
fn sign(to: &mut Canvas, text: &str, at: Vec3, pixel: f32) {
    let mut b = Brush { to, f: Frame::facing(at, vec3(0.0, 0.0, 1.0)) };
    b.text(finish::MARK, text, vec3(0.0, 0.0, 0.0), pixel);
}

// The galleries.

/// A pier with its lamp, and a strut up to the roof.
fn pier(to: &mut Canvas, side: f32, z: f32, warm: bool) {
    let x = side * 10.04;
    to.solid(finish::WALL, vec3(x, 4.75, z), vec3(1.42, 11.7, 1.0));
    to.box_(finish::IRON, vec3(x, 2.35, z), vec3(1.58, 0.25, 1.15));
    to.box_(finish::IRON, vec3(x, 7.7, z), vec3(1.68, 0.40, 1.18));
    to.tube(finish::IRON, vec3(x, 7.8, z), vec3(side * 6.1, 11.25, z), 0.34, 4);
    let pipe = vec3(x - side * 0.52, 7.95, z + 0.46);
    to.tube(finish::COPPER, pipe, vec3(side * 6.05, 11.2, z + 0.46), 0.08, 8);
    to.box_(finish::GUNMETAL, vec3(x - side * 0.76, 4.6, z), vec3(0.2, 2.2, 0.53));
    let (strip, colour) =
        if warm { (finish::AMBER, vec3(21.0, 5.6, 1.2)) } else { (finish::JADE, vec3(1.3, 12.0, 10.0)) };
    to.box_(strip, vec3(x - side * 0.87, 4.6, z), vec3(0.06, 1.82, 0.23));
    to.light(vec3(x - side * 1.35, 4.55, z), colour, 0.35);
}

fn gallery(to: &mut Canvas, side: f32) {
    let edge = side * 6.12;
    to.solid(finish::WALKWAY, vec3(8.55 * side, 0.55, 0.0), vec3(5.1, 1.3, 37.4));
    to.box_(finish::STRIPE, vec3(6.12 * side, 1.206, 0.0), vec3(0.23, 0.012, 36.4));
    to.box_(finish::GUNMETAL, vec3(side * 6.01, 0.63, 0.0), vec3(0.12, 0.21, 36.5));
    for j in 0..6 {
        let z = -15.0 + 6.0 * j as f32;
        // Broken parapets leave frequent openings down to the water.
        for post in [z, z + 2.35] {
            to.solid(finish::IRON, vec3(edge, 1.56, post), vec3(0.14, 0.72, 0.14));
        }
        to.tube(finish::COPPER, vec3(edge, 1.94, z - 0.07), vec3(edge, 1.94, z + 2.42), 0.062, 16);
        to.block(vec3(edge - 0.065, 1.88, z - 0.07), vec3(edge + 0.065, 2.0, z + 2.42));
        // The door to the loading bay stays free.
        if side < 0.0 || z <= -10.0 || z >= -3.0 {
            pier(to, side, z, j % 3 != 1);
        }
    }
    let x = side * 10.68;
    for k in 0..3 {
        let pipe = if k == 0 { finish::COPPER } else { finish::GUNMETAL };
        let (y, wider) = (6.05 + k as f32 * 0.48, k as f32 * 0.025);
        to.tube(pipe, vec3(x, y, -18.3), vec3(x, y, 18.3), 0.18 + wider, 16);
        for i in 0..12 {
            let z = -16.0 + 3.0 * i as f32;
            to.tube(finish::IRON, vec3(x, y, z), vec3(x, y, z + 0.12), 0.24 + wider, 16);
        }
    }
}

fn bridge(to: &mut Canvas, z: f32, width: f32) {
    to.solid(finish::WALKWAY, vec3(0.0, 0.98, z), vec3(12.0, 0.44, width));
    for edge in SIDES {
        let stripe = vec3(0.0, 1.205, z + edge * (width * 0.5 - 0.13));
        to.box_(finish::STRIPE, stripe, vec3(11.96, 0.01, 0.22));
        to.box_(finish::IRON, vec3(0.0, 0.76, z + edge * width * 0.48), vec3(12.0, 0.28, 0.11));
    }
    let mut x = -5.5;
    while x < 6.0 {
        to.box_(finish::JADE, vec3(x, 0.74, z + width * 0.5), vec3(1.25, 0.095, 0.05));
        x += 2.2;
    }
}

/// Stairs from both ends of the submerged channel up to the decks.
fn channel_stairs(to: &mut Canvas) {
    for i in 0..10 {
        let top = 1.2 - 0.215 * (i + 1) as f32;
        let run = 0.32 * (i as f32 + 0.5);
        for (side, z) in [(-1.0, -14.05 + run), (1.0, 11.35 - run)] {
            let centre = vec3(side * 3.85, (top - 1.01) * 0.5, z);
            to.solid(finish::TILE, centre, vec3(2.45, top + 1.01, 0.322));
        }
    }
}

/// A roof beam with two lamps, one of them warm.
fn roof_truss(to: &mut Canvas, z: f32, warm_east: bool) {
    to.box_(finish::GUNMETAL, vec3(0.0, 10.84, z), vec3(21.0, 0.58, 0.48));
    to.box_(finish::IRON, vec3(0.0, 10.5, z), vec3(18.7, 0.12, 0.78));
    for x in [-5.0, 5.0] {
        to.box_(finish::BLACK, vec3(x, 10.33, z), vec3(2.35, 0.26, 0.84));
        let (tube, colour) = if (x > 0.0) == warm_east {
            (finish::AMBER, vec3(10.8, 4.4, 1.3))
        } else {
            (finish::IVORY, vec3(4.4, 7.8, 8.5))
        };
        to.box_(tube, vec3(x, 10.16, z), vec3(2.02, 0.08, 0.26));
        to.light(vec3(x, 9.97, z), colour, 0.46);
    }
    for i in -4..5 {
        let x = 2.0 * i as f32;
        to.tube(finish::IRON, vec3(x, 10.7, z), vec3(x + 1.8, 11.5, z + 1.4), 0.075, 6);
    }
}

/// Pipes and lights under the water.
fn channel(to: &mut Canvas) {
    for x in [-3.0, 3.0] {
        to.tube(finish::COPPER, vec3(x, -0.55, -17.4), vec3(x, -0.55, 17.4), 0.22, 16);
        let mut z = -16.0;
        while z < 17.0 {
            to.tube(finish::IRON, vec3(x, -0.55, z), vec3(x, -0.55, z + 0.17), 0.28, 16);
            z += 2.8;
        }
    }
    for z in [-10.0, 1.0, 8.0] {
        for x in [5.97, -5.97] {
            to.box_(finish::JADE, vec3(x, -0.17, z), vec3(0.11, 0.12, 2.8));
        }
        to.light(vec3(-4.9, 0.58, z), vec3(0.35, 3.4, 2.8), 0.27);
    }
}

fn galleries(to: &mut Canvas, roof: f32) {
    to.solid(finish::TILE, vec3(0.0, -1.22, 0.0), vec3(23.0, 0.5, 38.0));
    for z in [18.65, -18.65] {
        to.wall(finish::WALL, vec3(0.0, 5.5, z), vec3(22.4, 14.0, 0.65));
    }
    laboratory::build(to, roof);
    to.box_(finish::GUNMETAL, vec3(0.0, 11.75, 0.0), vec3(22.5, 0.45, 38.0));
    for side in SIDES {
        gallery(to, side);
    }
    for (z, width) in [(-15.5, 2.9), (12.8, 2.9), (-4.0, 1.65)] {
        bridge(to, z, width);
    }
    channel_stairs(to);
    let pit = Rect { x0: -CHANNEL.x, x1: CHANNEL.x, z0: -CHANNEL.z, z1: CHANNEL.z };
    water_surface(to, pit, CHANNEL.centre.y);
    for i in 0..6 {
        roof_truss(to, -15.0 + 6.0 * i as f32, i % 2 == 0);
    }
    channel(to);
    sign(to, "INTAKE", vec3(0.025, 10.065, -18.30), 0.19);
    sign(to, "07", vec3(-8.42, 8.92, -18.30), 0.26);
    sign(to, "B2", vec3(8.13, 8.92, -18.30), 0.26);
}

// What fills the bays between the piers.

/// A steel mirror for the whole body.
fn mirror(to: &mut Canvas, x: f32, side: f32, z: f32) {
    let y = FLOOR + 1.44;
    to.box_(finish::IRON, vec3(x - side * 0.06, y, z), vec3(0.16, 2.42, 3.34));
    to.box_(finish::SILVER, vec3(x - side * 0.15, y, z), vec3(0.045, 2.18, 3.08));
    to.box_(finish::GUNMETAL, vec3(x - side * 0.18, FLOOR + 0.25, z), vec3(0.22, 0.12, 3.42));
    to.box_(finish::GUNMETAL, vec3(x - side * 0.19, FLOOR + 2.66, z), vec3(0.24, 0.11, 2.76));
    to.box_(finish::IVORY, vec3(x - side * 0.23, FLOOR + 2.59, z), vec3(0.09, 0.045, 2.48));
    for edge in [-1.42, 1.42] {
        for y in [0.48, 2.40] {
            to.box_(finish::BLACK, vec3(x - side * 0.19, FLOOR + y, z + edge), vec3(0.04, 0.12, 0.12));
        }
    }
}

fn vent(to: &mut Canvas, x: f32, side: f32, z: f32) {
    let front = x - side * 0.14;
    to.box_(finish::BLACK, vec3(x, 3.92, z), vec3(0.20, 1.96, 2.68));
    for i in 0..9 {
        to.box_(finish::GUNMETAL, vec3(front, 3.12 + i as f32 * 0.195, z), vec3(0.125, 0.09, 2.40));
    }
    for edge in SIDES {
        to.box_(finish::IRON, vec3(front, 3.92, z + edge * 1.32), vec3(0.16, 2.02, 0.095));
        to.box_(finish::IRON, vec3(front, 3.92 + edge * 0.96, z), vec3(0.16, 0.095, 2.67));
    }
    to.box_(finish::COPPER, vec3(front, 2.49, z), vec3(0.12, 0.045, 2.7));
}

fn header_tank(to: &mut Canvas, side: f32) {
    let foot = vec3(side * 5.48, 1.22, -17.22);
    block_around(to, foot, 0.56, 6.4);
    upright(to, finish::GUNMETAL, foot, 0.0, 6.4, 0.67, 28);
    for y in [0.32, 1.7, 4.95, 6.15] {
        upright(to, finish::COPPER, foot, y, y + 0.19, 0.75, 24);
    }
    let elbow = foot.plus(side * 2.47, 5.42, 0.0);
    to.tube(finish::IRON, foot.plus(0.0, 5.42, 0.0), elbow, 0.38, 16);
    to.tube(finish::IRON, elbow, foot.plus(side * 2.47, 8.52, 0.0), 0.38, 16);
}

/// Three hanging bundles of cables.
fn cables(to: &mut Canvas, side: f32) {
    for j in 0..3 {
        let point = |i: u32| {
            let u = i as f32 / 16.0;
            let x = side * (7.8 - 4.2 * u) + j as f32 * 0.11;
            vec3(x, 10.65 - 2.13 * sin(u * (TAU / 2.0)), 6.1 - 12.3 * u)
        };
        for i in 0..16 {
            to.tube(finish::BLACK, point(i), point(i + 1), 0.038, 6);
        }
    }
}

fn equipment(to: &mut Canvas) {
    for side in SIDES {
        let x = side * 10.78;
        if side > 0.0 {
            vent(to, x, side, -12.0);
            mirror(to, x, side, 0.0);
            vent(to, x, side, 6.0);
            mirror(to, x, side, 12.0);
        } else {
            // The laboratory has the other bays.
            mirror(to, x, side, -12.0);
            vent(to, x, side, -6.0);
        }
        header_tank(to, side);
        cables(to, side);
    }
    for x in [-7.85, -7.2] {
        to.tube(finish::COPPER, vec3(x, 1.2, -18.02), vec3(x, 10.90, -18.02), 0.067, 16);
    }
    let mut y = 1.52;
    while y < 10.9 {
        to.tube(finish::IRON, vec3(-7.85, y, -18.0), vec3(-7.2, y, -18.0), 0.043, 16);
        y += 0.37;
    }
}

pub fn build(to: &mut Canvas, room: &Room<'_>) {
    galleries(to, room.s.roof);
    turbine(to);
    equipment(to);
    // The laboratory and the galleries have the other three walls.
    side_wall(to, room, EAST, -1.0, finish::WALL);
}
