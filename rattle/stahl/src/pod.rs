//! Incubators, whose mutants can break out. Coordinates are local to a frame on the floor.

use crate::canvas::{Brush, finish, motion, sound, sway};
use crate::capsule::mutant;
use crate::geometry::{TAU, Vec3, cos, high, low, magnitude, sin, vec3};
use crate::kit::SIDES;

/// The game keeps a bit for each incubator.
pub const MOST_PODS: usize = 64;

/// The front of a sealed bay, as seen from an incubator in it.
pub const BAY_FRONT: f32 = 1.4;
const RADIUS: f32 = 0.84; // Of the glass.
const TEETH: u32 = 20;
const BUBBLES: u32 = 15;
/// The models of the mutants.
const SPECIMENS: [&str; 3] = ["specimen_a07", "specimen_a08", "specimen_a09"];

pub struct Pod {
    pub mature: bool,
    /// Whether it stands in a sealed bay behind a wall, or free with an obstacle of its own.
    pub sealed: bool,
    /// How far in front of it the mutant lands.
    pub landing: f32,
    /// How far in front of it its sound comes from.
    pub mouth: f32,
}

impl Pod {
    /// The finish of whatever glows.
    fn glow(&self) -> u32 {
        if self.mature { finish::JADE } else { finish::VIOLET }
    }
}

fn drum(b: &mut Brush<'_>, finish: u32, y: f32, top: f32, radius: f32) {
    b.rod(finish, vec3(0.0, y, 0.0), vec3(0.0, top, 0.0), radius, 40);
}

/// A point at an angle around the axis. Zero is the front.
fn around(angle: f32, radius: f32, y: f32) -> Vec3 {
    vec3(sin(angle) * radius, y, cos(angle) * radius)
}

/// A splinter that can be seen from both sides.
fn splinter(b: &mut Brush<'_>, p: Vec3, q: Vec3, r: Vec3) {
    b.triangle(finish::GLASS, p, q, r);
    b.triangle(finish::GLASS, q, p, r);
}

/// The jagged rims of the broken glass. They are lower at the front.
fn broken_glass(b: &mut Brush<'_>, mature: bool) {
    let (low_shift, high_shift) = if mature { (0.4, 1.1) } else { (1.9, 0.2) };
    for t in 0..TEETH {
        let from = TAU * t as f32 / TEETH as f32;
        let end = TAU * (t + 1) as f32 / TEETH as f32;
        let middle = 0.5 * (from + end);
        let t = t as f32;
        let front = high(0.0, cos(middle));
        let tooth = (0.16 + 0.44 * (1.0 - 0.72 * front)) * (0.45 + 0.55 * magnitude(sin(t * 2.7 + low_shift)));
        let tip = around(middle, RADIUS + 0.045 * front, 0.47 + tooth);
        splinter(b, around(from, RADIUS, 0.47), around(end, RADIUS, 0.47), tip);

        let drop = 0.18 + 0.46 * (1.0 - 0.65 * front) * (0.4 + 0.6 * magnitude(cos(t * 3.1 + high_shift)));
        let tip = around(middle, RADIUS + 0.03 * front, 3.44 - drop);
        let (left, right) = (around(from, RADIUS, 3.44), around(end, RADIUS, 3.44));
        b.triangle(finish::GLASS, left, tip, right);
        b.triangle(finish::GLASS, right, tip, left);
    }
}

/// What remains after the mutant has broken out: glass, torn hoses and spilled fluid.
fn breach(b: &mut Brush<'_>, pod: &Pod) {
    broken_glass(b, pod.mature);
    for s in SIDES {
        let (top, middle) = (vec3(s * 0.22, 3.44, -0.18), vec3(s * 0.32, 2.65, 0.08));
        b.bend(finish::BLACK, top, middle, vec3(s * 0.16, 1.92 + 0.18 * s, 0.24), 0.032, 0.022);
    }
    let (foot, middle) = (vec3(-0.24, 0.47, -0.12), vec3(-0.34, 0.86, 0.22));
    b.bend(finish::BLOOD, foot, middle, vec3(-0.14, 0.54, 0.64), 0.034, 0.020);
    let glow = pod.glow();
    let puddle = if pod.sealed { BAY_FRONT + 1.05 } else { 1.45 };
    drum(b, glow, 0.472, 0.484, RADIUS - 0.03);
    if pod.sealed {
        b.oval(glow, vec3(0.04, 0.263, BAY_FRONT + 0.02), vec3(0.52, 0.008, 0.16), 18);
    }
    b.oval(finish::WATER, vec3(-0.06, 0.005, puddle), vec3(0.92, 0.005, 0.74), 24);
    b.oval(glow, vec3(0.05, 0.007, puddle - 0.09), vec3(0.62, 0.006, 0.48), 20);
    b.oval(glow, vec3(-0.42, 0.007, puddle + 0.43), vec3(0.26, 0.005, 0.21), 14);
    b.oval(glow, vec3(0.48, 0.007, puddle + 0.27), vec3(0.22, 0.005, 0.18), 14);
    for g in 0..9 {
        let row = (g % 5) as f32;
        let g = g as f32;
        let x = -0.74 + 0.185 * g + 0.06 * sin(g * 4.1);
        let z = (puddle - 0.55) + 0.16 * row + 0.08 * cos(g * 2.9);
        splinter(b, vec3(x, 0.006, z), vec3(x + 0.11, 0.006, z + 0.04), vec3(x + 0.03, 0.034, z + 0.12));
    }
}

/// The pipes and the bubbles on one side.
fn supply(b: &mut Brush<'_>, pod: &Pod, id: f32, s: f32) {
    let glow = pod.glow();
    b.rod(finish::IRON, vec3(s * RADIUS, 0.43, 0.0), vec3(s * RADIUS, 3.49, 0.0), 0.082, 10);
    b.rod(glow, vec3(s * 0.56, 0.44, -0.67), vec3(s * 0.56, 3.45, -0.67), 0.047, 10);
    if pod.sealed {
        let (from, middle) = (vec3(s * 0.64, 3.75, 0.0), vec3(s * 0.83, 4.23, -0.68));
        b.bend(finish::COPPER, from, middle, vec3(s * 0.4, 4.5, -0.72), 0.081, 0.081);
    }
    let shift = if pod.mature { 0.0 } else { 0.37 };
    for i in 0..BUBBLES {
        let material = if i % 4 != 0 { finish::ENAMEL } else { glow };
        let i = i as f32;
        let a = i * 2.4 + s + id;
        let r = 0.009 + 0.014 * (0.5 + 0.5 * sin(i * 3.7 + s));
        let start = vec3(s * 0.53 + 0.095 * sin(a), 0.49, 0.44 + 0.057 * cos(a));
        b.animate(sway::BUBBLE, start, i / BUBBLES as f32 + s * 0.13 + shift + id * 0.19);
        b.oval(material, start, vec3(r, r, r), 6);
    }
    b.to.still();
}

/// The glass with its drums, whole and broken. The game shows one of the two.
fn capsule(b: &mut Brush<'_>, pod: &Pod, slot: u32, roof: f32) {
    let still = vec3(0.0, 0.0, 0.0);
    let top = low(high(4.5, roof - b.f.origin.y), 6.2);
    drum(b, finish::GUNMETAL, 0.0, 0.47, 0.98);
    drum(b, finish::GUNMETAL, 3.44, 3.81, 0.98);
    drum(b, finish::IRON, 3.8, top, if pod.sealed { 0.5 } else { 0.28 });
    b.to.group(motion::CAPSULE, slot, still);
    drum(b, finish::GLASS, 0.46, 3.45, RADIUS);
    drum(b, finish::WATER, 3.31, 3.33, RADIUS - 0.008);
    b.to.group(motion::BREACHED_CAPSULE, slot, still);
    breach(b, pod);
    b.to.still();
    for y in [0.36, 3.4] {
        drum(b, finish::COPPER, y, y + 0.09, 0.94);
        drum(b, pod.glow(), y + 0.09, y + 0.13, 0.88);
    }
}

/// Bolts around the head, and the code on the foot.
fn fittings(b: &mut Brush<'_>, glow: u32, code: &[u8]) {
    for i in -4..5 {
        let a = i as f32 * 0.32;
        let (out, bolt) = (vec3(sin(a), 0.0, cos(a)), vec3(0.0, 3.645, 0.0));
        b.rod(finish::IRON, bolt.add(out.scale(0.96)), bolt.add(out.scale(1.03)), 0.067, 10);
        b.rod(finish::BLACK, bolt.add(out.scale(1.03)), bolt.add(out.scale(1.04)), 0.032, 10);
    }
    b.cube(finish::BLACK, vec3(0.0, 0.25, 0.99), vec3(0.93, 0.29, 0.06));
    let (at, normal) = (b.f.point(vec3(0.0, 0.25, 1.03)), b.f.n);
    b.to.label(glow, code, at, normal, 0.029);
}

/// Builds an incubator with a code on its foot, under a ceiling at `roof`.
pub fn incubator(b: &mut Brush<'_>, roof: f32, code: &[u8], pod: &Pod) {
    if b.to.pods.len() >= MOST_PODS {
        return;
    }
    let (slot, id) = (b.to.pods.len() as u32, b.to.pods.len() as f32);
    let (base, frame) = (b.f.origin, b.f);
    b.to.pod(&frame, frame.point(vec3(0.0, 0.0, pod.landing)), pod.mature, pod.sealed);
    if !pod.sealed {
        b.to.block(base.sub(vec3(0.58, 0.0, 0.58)), base.plus(0.58, 3.78, 0.58));
    }
    let hum = if pod.mature { sound::RIPE_INCUBATOR } else { sound::INCUBATOR };
    b.sound(hum, vec3(0.0, 1.76, pod.mouth), 3.2);
    capsule(b, pod, slot, roof);
    for s in SIDES {
        supply(b, pod, id, s);
    }
    fittings(b, pod.glow(), code);
    let (above, below, shift) = if pod.mature {
        (vec3(0.74, 3.8, 3.2), vec3(0.1, 5.0, 4.0), 0.0)
    } else {
        (vec3(2.8, 1.3, 4.8), vec3(2.0, 0.4, 6.0), 0.43)
    };
    b.light(vec3(0.0, 2.95, 0.66), above, 0.18);
    b.light(vec3(0.0, 0.61, -0.34), below, 0.21);
    b.animate(sway::SPECIMEN, vec3(0.0, 2.0, 0.0), shift + id * 0.31);
    let mutant = mutant(&b.to.pods[slot as usize]);
    b.to.model(SPECIMENS[mutant as usize - 1], &frame, 0.8); // The lamps in there are strong.
    b.to.still();
    b.to.end_pod();
}

/// An incubator that stands in a room, with a number after its series.
pub fn standing(b: &mut Brush<'_>, roof: f32, series: u8, mature: bool, landing: f32) {
    let number = b.to.pods.len() + 1;
    let code = [series, b'-', b'0' + (number / 10) as u8, b'0' + (number % 10) as u8];
    incubator(b, roof, &code, &Pod { mature, sealed: false, landing, mouth: 1.48 });
}
