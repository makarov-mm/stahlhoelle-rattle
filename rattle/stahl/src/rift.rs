//! The gate around the portal at the end of each level. The rift lies in the XY plane.

use crate::canvas::{Brush, Canvas, Frame, finish, sound};
use crate::geometry::{TAU, Vec3, cos, sin, vec3};
use crate::kit::SIDES;
use crate::model::{LEVELS, stage};

/// How high the middle of a rift is above the floor.
pub const HEIGHT: f32 = 2.8;
const BORE: f32 = 2.26;

#[derive(Clone, Copy)]
struct Gate {
    casing: u32,
    rim: u32,
    lamp: u32,
    segments: u32,
    light: Vec3,
}

const fn gate(casing: u32, rim: u32, lamp: u32, segments: u32, light: Vec3) -> Gate {
    Gate { casing, rim, lamp, segments, light }
}

const GATES: [Gate; LEVELS] = [
    gate(finish::GUNMETAL, finish::IRON, finish::JADE, 24, vec3(1.0, 9.0, 9.0)),
    gate(finish::SOOT, finish::RUST, finish::EMBER, 18, vec3(15.0, 3.8, 0.8)),
    gate(finish::SANDSTONE, finish::GOLD, finish::AMBER, 12, vec3(12.0, 8.0, 2.0)),
    gate(finish::ICE, finish::SNOW, finish::ARC, 19, vec3(3.0, 8.0, 14.0)),
    gate(finish::PEARL, finish::GUNMETAL, finish::ARC, 8, vec3(3.0, 5.0, 15.0)),
    gate(finish::BASALT, finish::FLESH, finish::RED, 16, vec3(17.0, 1.8, 0.6)),
    gate(finish::GUNMETAL, finish::COPPER, finish::JADE, 20, vec3(1.0, 10.0, 7.0)),
    gate(finish::TIMBER, finish::GOLD, finish::IVORY, 32, vec3(12.0, 6.0, 2.0)),
    gate(finish::BASALT, finish::GOLD, finish::VIOLET, 12, vec3(8.0, 2.0, 15.0)),
];

fn polar(angle: f32, radius: f32, z: f32) -> Vec3 {
    vec3(cos(angle) * radius, sin(angle) * radius, z)
}

/// A closed trapezoidal block of the ring, between two radii.
fn course(to: &mut Canvas, hub: Vec3, finish: u32, angles: (f32, f32), radii: (f32, f32), depth: f32) {
    let (from, end) = angles;
    let (inner, outer) = radii;
    let v = [
        hub.add(polar(from, inner, -depth)),
        hub.add(polar(end, inner, -depth)),
        hub.add(polar(end, outer, -depth)),
        hub.add(polar(from, outer, -depth)),
    ];
    let across = vec3(0.0, 0.0, 2.0 * depth);
    to.quad(finish, v[0], v[1], v[2], v[3]);
    to.quad(finish, v[3].add(across), v[2].add(across), v[1].add(across), v[0].add(across));
    for i in 0..4 {
        let next = v[(i + 1) % 4];
        to.quad(finish, v[i], v[i].add(across), next.add(across), next);
    }
}

fn crystal(to: &mut Canvas, finish: u32, base: Vec3, tip: Vec3, width: f32) {
    let side = tip.sub(base).cross(vec3(0.0, 0.0, 1.0)).unit().scale(width);
    let front = vec3(0.0, 0.0, width);
    let points = [base.add(side), base.add(front), base.sub(side), base.sub(front)];
    for i in 0..4 {
        to.triangle(finish, points[i], points[(i + 1) % 4], tip);
    }
    to.quad(finish, points[3], points[2], points[1], points[0]);
}

/// Pipes with lamps on both faces.
fn conduit(b: &mut Brush<'_>, g: &Gate, s: f32) {
    let x = s * 3.23;
    b.rod(g.rim, vec3(x, -2.78, 0.0), vec3(x, 1.78, 0.0), 0.32, 24);
    b.rod(g.casing, vec3(x, 1.75, 0.0), vec3(s * 1.94, 2.4, 0.0), 0.27, 10);
    for y in [-2.4, -0.5, 0.5, 1.61] {
        b.rod(g.casing, vec3(x, y - 0.085, 0.0), vec3(x, y + 0.085, 0.0), 0.42, 24);
    }
    for z in SIDES {
        b.cube(g.lamp, vec3(x, 0.06, z * 0.334), vec3(0.082, 2.91, 0.08));
    }
}

/// A pillar that carries one side of a gable.
fn pillar(b: &mut Brush<'_>, g: &Gate, s: f32, spire: bool) {
    let x = s * 3.42;
    b.cube(g.casing, vec3(x, -0.21, 0.0), vec3(0.66, 5.16, 0.87));
    for y in [-2.5, -2.1, 1.78, 2.32] {
        b.cube(g.rim, vec3(x, y, 0.0), vec3(0.83, 0.18, 1.02));
    }
    for z in SIDES {
        b.cube(g.lamp, vec3(x, -0.11, z * 0.46), vec3(0.085, 3.28, 0.06));
        b.rod(g.rim, vec3(x, 2.41, z * 0.34), vec3(0.0, 3.75, z * 0.34), 0.123, 10);
    }
    if spire {
        let (base, tip) = (b.f.point(vec3(x, 2.4, 0.0)), b.f.point(vec3(x, 4.5, 0.0)));
        crystal(b.to, finish::GOLD, base, tip, 0.46);
    }
}

/// A brass meridian, inclined to the plane of the gate.
fn meridian(b: &mut Brush<'_>, s: f32) {
    let point = |j: u32| {
        let t = TAU * j as f32 / 48.0;
        vec3(3.28 * cos(t), 2.88 * sin(t), s * (1.09 * cos(t) + 0.32 * sin(t)))
    };
    for i in 0..48 {
        b.rod(finish::GOLD, point(i), point(i + 1), 0.044, 10);
        if i % 8 == 0 {
            b.oval(finish::IVORY, point(i), vec3(0.105, 0.105, 0.105), 12);
        }
    }
}

fn surround(b: &mut Brush<'_>, level: usize, g: &Gate) {
    for s in SIDES {
        b.cube(g.casing, vec3(s * 2.35, -2.53, 0.0), vec3(1.15, 0.56, 1.52));
        b.cube(g.rim, vec3(s * 2.35, -2.21, 0.0), vec3(0.91, 0.12, 1.27));
        match level {
            stage::BASE | stage::RESERVOIR => conduit(b, g, s),
            stage::TEMPLE | stage::CITADEL => pillar(b, g, s, level == stage::CITADEL),
            stage::ARCHIVE => meridian(b, s),
            _ => {}
        }
        b.ring(g.rim, vec3(0.0, 0.0, s * 0.394), 2.52, 0.065, 72);
        b.ring(g.lamp, vec3(0.0, 0.0, s * 0.397), 2.37, 0.034, 72);
    }
}

/// The ring of a gate.
struct Ring {
    hub: Vec3,
    level: usize,
    g: Gate,
    /// The angle between two segments.
    step: f32,
    radius: f32,
}

impl Ring {
    /// A block at angle `a` that takes up some part of a segment.
    fn block(&self, to: &mut Canvas, finish: u32, a: f32, part: f32, radii: (f32, f32), depth: f32) {
        let half = self.step * part;
        course(to, self.hub, finish, (a - half, a + half), radii, depth);
    }

    /// What stands out from segment `i`.
    fn ornament(&self, to: &mut Canvas, i: u32, a: f32) {
        let (level, rim, radius) = (self.level, self.g.rim, self.radius);
        if level == stage::FOUNDRY || level == stage::ORBITAL || level == stage::BASE {
            let reach = if level == stage::FOUNDRY { 0.53 } else { 0.19 };
            self.block(to, rim, a, 0.21, (radius - 0.08, radius + reach), 0.34);
        }
        let horned = level == stage::GLACIER || level == stage::INFERNO || level == stage::CITADEL;
        if horned && sin(a) > -0.61 {
            let length = 0.71 + 0.59 * sin(7.46 * i as f32);
            let (sweep, horn) = if level == stage::INFERNO { (0.23, finish::PEARL) } else { (0.0, rim) };
            let tip = self.hub.add(polar(a + sweep, radius + length, 0.0));
            crystal(to, horn, self.hub.add(polar(a, 2.65, 0.0)), tip, 0.27);
        }
        if level == stage::TEMPLE {
            self.block(to, finish::GOLD, a, 0.053, (2.49, 3.04), 0.41);
        }
    }

    /// Bolts and lamps on both faces of segment `i`.
    fn fittings(&self, to: &mut Canvas, i: u32, a: f32) {
        for side in SIDES {
            if self.level == stage::RESERVOIR || self.level == stage::FOUNDRY {
                let bolt = self.hub.add(polar(a, self.radius - 0.17, side * 0.4));
                to.tube(finish::IRON, bolt, bolt.plus(0.0, 0.0, side * 0.13), 0.095, 10);
            }
            if i % 2 == 0 || self.level == stage::ORBITAL {
                let turn = self.step * 0.12;
                let from = self.hub.add(polar(a - turn, 2.596, side * 0.407));
                let end = self.hub.add(polar(a + turn, 2.596, side * 0.407));
                to.tube(self.g.lamp, from, end, 0.034, 10);
            }
        }
    }
}

/// The gate of a level around the middle of its rift.
pub fn gateway(to: &mut Canvas, level: usize, hub: Vec3) {
    let g = GATES[level];
    to.sound(sound::PORTAL + level as u32, hub, 5.2);
    for side in SIDES {
        to.light(hub.plus(0.0, 0.1, side * 1.56), g.light, 0.83);
    }
    to.tube(finish::RIFT, hub.sub(vec3(0.0, 0.0, 0.03)), hub.plus(0.0, 0.0, 0.03), 2.34, 64);
    let f = Frame::facing(hub, vec3(0.0, 0.0, 1.0));
    surround(&mut Brush { to: &mut *to, f }, level, &g);

    let radius = if level == stage::ORBITAL { 3.12 } else { 2.86 };
    let ring = Ring { hub, level, g, step: TAU / g.segments as f32, radius };
    for i in 0..g.segments {
        let a = ring.step * (i as f32 + 0.5);
        ring.block(to, g.casing, a, 0.5, (BORE, radius), 0.31);
        let clasp = if i % 3 == 0 { g.rim } else { g.casing };
        ring.block(to, clasp, a, 0.45, (BORE + 0.09, radius + 0.035), 0.385);
        ring.ornament(to, i, a);
        ring.fittings(to, i, a);
    }
}
