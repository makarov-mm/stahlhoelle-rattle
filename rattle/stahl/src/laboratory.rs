//! The three sealed observation bays behind the west wall of the very first room. In each bay, +Z
//! points at somebody who looks in.

use crate::canvas::{Brush, Canvas, Frame, finish, sound, sway};
use crate::geometry::{FLOOR, TAU, Vec3, cos, sin, vec3};
use crate::kit::SIDES;
use crate::pod::{self, BAY_FRONT, Pod};

const WALL_FACE: f32 = -10.825;
const DEPTH: f32 = 2.8;
const HALF_WIDTH: f32 = 2.36;
const HEIGHT: f32 = 4.5;
const SPACING: f32 = 6.0;
/// Just inside the gallery, so that the wall doesn't muffle a bay's own sound.
const MOUTH: f32 = BAY_FRONT + 0.08;

/// The line of a pulse on the monitor. The game moves a cursor along the same points.
const PULSE: [Vec3; 6] = [
    vec3(-0.69, 2.07, -1.0),
    vec3(-0.43, 2.07, -1.0),
    vec3(-0.36, 2.23, -1.0),
    vec3(-0.29, 1.97, -1.0),
    vec3(-0.22, 2.07, -1.0),
    vec3(1.4, 2.07, -1.0),
];

fn bay(to: &mut Canvas, z: f32) -> Brush<'_> {
    let origin = vec3(WALL_FACE - BAY_FRONT, FLOOR, z);
    Brush { to, f: Frame::facing(origin, vec3(1.0, 0.0, 0.0)) }
}

fn enclosure(b: &mut Brush<'_>, name: &str, accent: u32) {
    let middle = HEIGHT / 2.0;
    b.cube(finish::GUNMETAL, vec3(0.0, middle, -BAY_FRONT), vec3(4.8, HEIGHT, 0.16));
    for y in [0.0, HEIGHT] {
        b.cube(finish::IRON, vec3(0.0, y, 0.0), vec3(4.8, 0.16, DEPTH));
    }
    for side in SIDES {
        let x = side * HALF_WIDTH;
        b.cube(finish::SLATE, vec3(x, middle, 0.0), vec3(0.12, HEIGHT, DEPTH));
        b.cube(finish::IRON, vec3(x, middle, BAY_FRONT), vec3(0.28, HEIGHT, 0.32));
        b.cube(finish::BLACK, vec3(x, 2.2, BAY_FRONT + 0.17), vec3(0.16, 3.8, 0.06));
        for y in [0.65, 3.75] {
            b.cube(accent, vec3(x, y, BAY_FRONT + 0.21), vec3(0.07, 0.54, 0.04));
        }
        for y in [0.23, 3.98] {
            b.cube(finish::STRIPE, vec3(side * 1.94, y, BAY_FRONT + 0.12), vec3(0.54, 0.14, 0.04));
        }
        for i in 0..3 {
            let pipe = if i == 1 { finish::COPPER } else { finish::IRON };
            let x = side * (1.76 + i as f32 * 0.2);
            b.rod(pipe, vec3(x, 0.0, -1.0), vec3(x, HEIGHT, -1.0), 0.081, 10);
        }
    }
    b.cube(finish::GUNMETAL, vec3(0.0, 0.13, BAY_FRONT), vec3(4.6, 0.26, 0.22));
    b.cube(finish::BLACK, vec3(0.0, 4.18, BAY_FRONT), vec3(4.6, 0.59, 0.22));
    b.text(accent, name, vec3(0.0, 4.18, BAY_FRONT + 0.12), 0.043);
    b.cube(accent, vec3(0.0, 3.89, BAY_FRONT), vec3(3.2, 0.027, 0.28));
}

fn pane(b: &mut Brush<'_>) {
    b.cube(finish::GLASS, vec3(0.0, 2.07, BAY_FRONT), vec3(4.44, 3.64, 0.042));
}

/// A recovery suit left on the slab. The head is still sealed in its helmet.
fn slab(b: &mut Brush<'_>) {
    b.cube(finish::GUNMETAL, vec3(0.0, 0.56, 0.22), vec3(1.38, 1.12, 0.82));
    b.cube(finish::IRON, vec3(0.0, 1.07, 0.22), vec3(2.89, 0.19, 1.48));
    b.cube(finish::PEARL, vec3(0.0, 1.16, 0.22), vec3(2.85, 0.092, 1.46));
    b.cube(finish::RED, vec3(0.0, 0.977, 0.947), vec3(2.4, 0.035, 0.04));
    b.text(finish::MARK, "B-14", vec3(0.0, 0.67, 0.642), 0.036);
    b.moved(vec3(0.0, 0.0, 0.22)).model("autopsy_remains", 1.2);
    for x in [-0.33, -0.26, 0.79, 0.835, 0.94] {
        let h = 0.18 + 0.136 * sin(x * 37.0);
        b.cube(finish::BLOOD, vec3(x, 1.21 - h / 2.0, 0.962), vec3(0.024, h, 0.018));
        b.cube(finish::BLOOD, vec3(x, 1.21, 0.846), vec3(0.03, 0.009, 0.24));
    }
}

/// A surgical lamp with a ring of cold lenses.
fn surgical_lamp(b: &mut Brush<'_>) {
    let at = |y: f32| vec3(-0.27, y, 0.28);
    b.rod(finish::IRON, at(2.98), at(HEIGHT), 0.083, 10);
    b.rod(finish::PEARL, at(2.9), at(3.08), 0.48, 32);
    b.rod(finish::BLACK, at(2.88), at(2.92), 0.427, 32);
    for i in 0..8 {
        let a = TAU * i as f32 / 8.0;
        let lens = vec3(-0.27 + 0.302 * cos(a), 2.879, 0.28 + 0.302 * sin(a));
        b.oval(finish::IVORY, lens, vec3(0.09, 0.038, 0.09), 12);
    }
    b.light(vec3(-0.27, 2.7, 0.45), vec3(2.3, 3.6, 4.1), 0.31);
}

/// A unit on the wall with two reservoirs, and lines that run to the table.
fn perfusion(b: &mut Brush<'_>) {
    for x in [-1.25, -0.94] {
        let at = |y: f32| vec3(x, y, -0.72);
        b.rod(finish::IRON, at(2.89), at(3.52), 0.038, 10);
        b.rod(finish::PEARL, at(2.65), at(2.92), 0.107, 10);
        b.rod(finish::CRIMSON, at(2.29), at(2.66), 0.107, 10);
        b.rod(finish::BLACK, at(2.23), at(2.3), 0.068, 10);
        let middle = vec3(x - 0.1, 1.23, -0.56);
        b.bend(finish::CRIMSON, at(2.24), middle, vec3(-0.37, 1.31, -0.16), 0.017, 0.015);
    }
    b.cube(finish::IRON, vec3(-1.1, 3.52, -0.97), vec3(0.7, 0.07, 0.72));
}

fn monitor(b: &mut Brush<'_>) {
    b.cube(finish::BLACK, vec3(0.45, 2.32, -1.14), vec3(2.37, 1.12, 0.23));
    b.text(finish::RED, "NO PULSE", vec3(0.35, 2.56, -1.01), 0.035);
    for i in 1..PULSE.len() {
        b.rod(finish::RED, PULSE[i - 1], PULSE[i], 0.014, 10);
    }
    let cursor = PULSE[0].plus(0.0, 0.0, 0.026);
    b.animate(sway::TRACE, cursor, 0.0);
    b.oval(finish::IVORY, cursor, vec3(0.048, 0.036, 0.022), 12);
    b.to.still();
    b.light(vec3(0.58, 2.21, -0.81), vec3(5.4, 0.15, 0.04), 0.35);
}

fn autopsy(b: &mut Brush<'_>) {
    b.sound(sound::MONITOR, vec3(0.45, 2.32, MOUTH), 2.8);
    slab(b);
    surgical_lamp(b);
    for s in SIDES {
        b.cube(finish::IRON, vec3(s * 1.88, 1.34, -0.51), vec3(0.64, 2.58, 0.55));
        for i in 0..7 {
            let y = 0.37 + 0.34 * i as f32;
            b.cube(finish::PEARL, vec3(s * 1.88, y, -0.21), vec3(0.57, 0.29, 0.08));
            b.cube(finish::BLACK, vec3(s * 1.88, y + 0.04, -0.15), vec3(0.26, 0.05, 0.05));
        }
        let (from, middle) = (vec3(s * 1.15, 4.2, -0.84), vec3(s * 1.9, 3.1, 0.0));
        b.bend(finish::BLACK, from, middle, vec3(s * 1.72, 2.63, -0.45), 0.04, 0.04);
    }
    perfusion(b);
    monitor(b);
}

/// An eye that follows whoever looks at it.
fn observer(b: &mut Brush<'_>) {
    b.sound(sound::OBSERVER, vec3(0.0, 2.08, MOUTH), 3.4);
    let hub = vec3(0.0, 2.08, -0.16);
    b.moved(hub).model("observer_housing", 1.15);
    b.animate(sway::WATCH, hub, 0.0);
    b.model("observer_eye", 1.15);
    b.to.still();
    b.light(vec3(-0.83, 2.86, 1.09), vec3(3.8, 2.3, 1.2), 0.27);
    b.light(vec3(1.0, 1.44, 0.76), vec3(4.7, 0.3, 0.09), 0.31);
}

fn wall_panel(to: &mut Canvas, up: (f32, f32), along: (f32, f32)) {
    let centre = vec3(-11.15, (up.0 + up.1) / 2.0, (along.0 + along.1) / 2.0);
    to.box_(finish::WALL, centre, vec3(0.65, up.1 - up.0, along.1 - along.0));
}

/// The west wall, whose panels leave the bays open. Its obstacle has no gaps.
fn west_wall(to: &mut Canvas) {
    let end = 18.7;
    to.hidden_wall(vec3(-11.475, -1.5, -end), vec3(WALL_FACE, 12.5, end));
    wall_panel(to, (-1.5, FLOOR), (-end, end));
    wall_panel(to, (FLOOR + HEIGHT, 12.5), (-end, end));
    let mut edge = -end;
    for z in [0.0, SPACING, 2.0 * SPACING] {
        wall_panel(to, (FLOOR, FLOOR + HEIGHT), (edge, z - HALF_WIDTH));
        edge = z + HALF_WIDTH;
    }
    wall_panel(to, (FLOOR, FLOOR + HEIGHT), (edge, end));
}

pub fn build(to: &mut Canvas, roof: f32) {
    west_wall(to);
    enclosure(&mut bay(to, 2.0 * SPACING), "01  INCUBATION", finish::JADE);
    for (z, mature, code) in [(1.05, true, "A-07"), (-1.05, false, "A-08")] {
        let pod = Pod { mature, sealed: true, landing: BAY_FRONT + 1.6, mouth: MOUTH };
        pod::incubator(&mut bay(to, 2.0 * SPACING + z), roof, code.as_bytes(), &pod);
    }
    let mut surgery = bay(to, SPACING);
    enclosure(&mut surgery, "02  AUTOPSY", finish::RED);
    autopsy(&mut surgery);
    pane(&mut surgery);
    let mut optics = bay(to, 0.0);
    enclosure(&mut optics, "03  OBSERVER", finish::AMBER);
    observer(&mut optics);
    pane(&mut optics);
}
