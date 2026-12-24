//! The furniture of single levels. Each piece stands around the middle of its frame or on its base.

use crate::canvas::{Brush, Canvas, Frame, finish, motion};
use crate::geometry::{Sector, TAU, Vec3, cos, high, magnitude, sin, vec3};
use crate::kit::{SIDES, block_around, desk, pipes, rack, upright};
use crate::model::stage;
use crate::room::Room;
use crate::shell::{NORTH, wall_frame};

// The light of lamps and fires.
const FURNACE: Vec3 = vec3(26.0, 8.0, 1.5);
const CANDLE: Vec3 = vec3(24.0, 10.0, 2.5);
const TORCH: Vec3 = vec3(26.0, 9.0, 2.0);
const WORK_LAMP: Vec3 = vec3(26.0, 27.0, 30.0);

// The foundry.

fn workbench(b: &mut Brush<'_>, length: f32) {
    b.cube(finish::PLANKS, vec3(0.0, 0.92, 0.0), vec3(length, 0.1, 0.85));
    for end in SIDES {
        for out in [-0.32, 0.32] {
            b.cube(finish::TIMBER, vec3(end * (length * 0.5 - 0.12), 0.44, out), vec3(0.12, 0.88, 0.12));
        }
    }
    b.cube(finish::TIMBER, vec3(0.0, 0.3, 0.0), vec3(length - 0.3, 0.06, 0.7));
    b.cube(finish::RUST, vec3(length * 0.28, 1.12, 0.0), vec3(0.5, 0.3, 0.3)); // a vice
    b.cube(finish::IRON, vec3(-length * 0.2, 1.0, 0.1), vec3(0.6, 0.06, 0.1));
    b.block(vec3(-length * 0.5, 0.0, -0.43), vec3(length * 0.5, 0.97, 0.43));
}

/// A cask on a cradle, lying along an axis.
pub fn cask(to: &mut Canvas, base: Vec3, axis: Vec3, r: f32, length: f32) {
    let middle = base.plus(0.0, r + 0.25, 0.0);
    let half = axis.scale(length * 0.5);
    to.tube(finish::PLANKS, middle.sub(half), middle.add(half), r, 18);
    for t in [-0.36, -0.12, 0.12, 0.36] {
        let (from, end) = (axis.scale(length * t - 0.03), axis.scale(length * t + 0.03));
        to.tube(finish::IRON, middle.add(from), middle.add(end), r + 0.025, 18);
    }
    for side in SIDES {
        let (from, end) = (axis.scale(side * length * 0.5), axis.scale(side * (length * 0.5 + 0.03)));
        to.tube(finish::TIMBER, middle.add(from), middle.add(end), r * 0.92, 18);
    }
    let across = vec3(axis.z, 0.0, axis.x);
    let cradle = vec3(0.2 + magnitude(across.x) * (r * 1.7), 0.28, 0.2 + magnitude(across.z) * (r * 1.7));
    for t in [-0.3, 0.3] {
        to.box_(finish::TIMBER, base.add(axis.scale(length * t)).plus(0.0, 0.14, 0.0), cradle);
    }
    let side = across.scale(r);
    to.block(base.sub(half).sub(side), base.add(half).add(side).plus(0.0, 2.0 * r + 0.25, 0.0));
}

/// Wooden crates on one another, nailed together with battens.
pub fn stack(to: &mut Canvas, base: Vec3, side: f32, count: u32) {
    for k in 0..count {
        let k = k as f32;
        let (s, h) = (side * (1.0 - 0.12 * k), side * 0.86);
        let foot = base.plus(0.07 * k, h * k, -0.05 * k);
        to.solid(finish::PLANKS, foot.plus(0.0, h * 0.5, 0.0), vec3(s, h, s));
        for y in [0.12, 0.88] {
            to.box_(finish::TIMBER, foot.plus(0.0, h * y, 0.0), vec3(s + 0.05, 0.09, s + 0.05));
        }
        for x in SIDES {
            for z in SIDES {
                to.box_(finish::TIMBER, foot.plus(x * s * 0.5, h * 0.5, z * s * 0.5), vec3(0.09, h, 0.09));
            }
        }
    }
}

/// A furnace of sooty brick with its flue up to the roof.
fn furnace(b: &mut Brush<'_>, roof: f32) {
    b.solid(finish::SOOT, vec3(0.0, 2.2, 0.0), vec3(5.0, 4.4, 4.0));
    b.cube(finish::SOOT, vec3(0.0, 4.7, 0.0), vec3(5.4, 0.6, 4.4));
    b.cube(finish::RUST, vec3(0.0, 1.5, 2.02), vec3(2.6, 2.2, 0.12));
    b.cube(finish::EMBER, vec3(0.0, 1.35, 2.09), vec3(1.7, 1.3, 0.04));
    for k in -2..3 {
        b.cube(finish::IRON, vec3(k as f32 * 0.36, 1.35, 2.13), vec3(0.06, 1.4, 0.05));
    }
    let base = b.f.origin;
    let flue = vec3(base.x, (base.y + 4.7 + roof) * 0.5, base.z);
    b.to.box_(finish::SOOT, flue, vec3(1.8, roof - base.y - 4.7, 1.8));
    b.to.flame(b.f.point(vec3(0.0, 1.5, 3.2)), FURNACE, 0.5);
}

pub fn foundry(b: &mut Brush<'_>, s: &Sector, variant: usize) {
    match variant % 3 {
        0 => {
            workbench(&mut b.moved(vec3(-0.6, 0.0, 0.48)), 4.0);
            pipes(b, -2.7, 2.5, 2.3, 2);
            stack(b.to, b.f.point(vec3(2.0, 0.0, 0.8)), 1.15, 2);
        }
        1 => {
            cask(b.to, b.f.point(vec3(-0.8, 0.0, 1.05)), b.f.u, 1.0, 3.3);
            stack(b.to, b.f.point(vec3(1.95, 0.0, 0.8)), 1.3, 2);
        }
        _ => {
            b.solid(finish::SOOT, vec3(0.0, 1.85, 0.85), vec3(5.4, 3.7, 1.7));
            b.cube(finish::RUST, vec3(0.0, 1.45, 1.73), vec3(3.2, 2.15, 0.12));
            b.cube(finish::EMBER, vec3(0.0, 1.38, 1.81), vec3(2.55, 1.6, 0.08));
            for i in -3..4 {
                b.cube(finish::IRON, vec3(0.36 * i as f32, 1.38, 1.88), vec3(0.08, 1.7, 0.08));
            }
            b.rod(finish::SOOT, vec3(0.0, 3.7, 0.85), vec3(0.0, s.roof - s.base, 0.85), 0.62, 16);
            b.light(vec3(0.0, 1.7, 2.5), FURNACE, 0.7);
        }
    }
}

// The temple, the archive and the citadel.

/// A round column on a square base.
fn column(to: &mut Canvas, base: Vec3, r: f32, top: f32) {
    to.box_(finish::SANDSTONE, base.plus(0.0, 0.25, 0.0), vec3(r * 2.7, 0.5, r * 2.7));
    to.tube(finish::SANDSTONE, base.plus(0.0, 0.5, 0.0), vec3(base.x, top - 0.6, base.z), r, 20);
    for y in [0.5, top - base.y - 0.78] {
        upright(to, finish::GOLD, base, y, y + 0.18, r + 0.07, 20);
    }
    to.box_(finish::SANDSTONE, vec3(base.x, top - 0.3, base.z), vec3(r * 2.9, 0.6, r * 2.9));
    to.block(base.sub(vec3(r, 0.0, r)), vec3(base.x + r, top, base.z + r));
}

pub fn brazier(to: &mut Canvas, base: Vec3) {
    upright(to, finish::IRON, base, 0.0, 1.05, 0.09, 8);
    upright(to, finish::IRON, base, 0.0, 0.08, 0.34, 12);
    upright(to, finish::GOLD, base, 1.05, 1.3, 0.42, 14);
    upright(to, finish::EMBER, base, 1.3, 1.33, 0.36, 14);
    block_around(to, base, 0.3, 1.3);
    to.hearth(base.plus(0.0, 1.33, 0.0));
    to.flame(base.plus(0.0, 1.75, 0.0), CANDLE, 0.3);
}

/// A seated guardian on a plinth.
pub fn guardian(b: &mut Brush<'_>) {
    b.solid(finish::SANDSTONE, vec3(0.0, 0.5, 0.0), vec3(2.4, 1.0, 2.8));
    b.to.statue("temple_guardian", &b.f);
}

pub fn urn(to: &mut Canvas, base: Vec3, stone: u32) {
    upright(to, stone, base, 0.0, 0.25, 0.2, 12);
    upright(to, stone, base, 0.25, 0.95, 0.36, 14);
    upright(to, stone, base, 0.95, 1.2, 0.2, 12);
    upright(to, finish::GOLD, base, 1.2, 1.26, 0.26, 12);
    block_around(to, base, 0.3, 1.2);
}

fn oriented(along_x: bool, along: f32, height: f32, across: f32) -> Vec3 {
    if along_x { vec3(along, height, across) } else { vec3(across, height, along) }
}

/// A chest bound in gold.
fn chest(to: &mut Canvas, base: Vec3, along_x: bool) {
    let size = oriented(along_x, 1.3, 0.7, 0.8);
    to.solid(finish::PLANKS, base.plus(0.0, 0.35, 0.0), size);
    to.box_(finish::TIMBER, base.plus(0.0, 0.76, 0.0), vec3(size.x * 1.02, 0.14, size.z * 1.02));
    for t in [-0.33, 0.33] {
        let at = base.add(oriented(along_x, 1.3 * t, 0.42, 0.0));
        to.box_(finish::GOLD, at, oriented(along_x, 0.09, 0.86, 0.8 + 0.04));
    }
}

/// A coffin of marble with a gilded lid.
fn sarcophagus(to: &mut Canvas, base: Vec3, along_x: bool, length: f32) {
    to.solid(finish::SANDSTONE, base.plus(0.0, 0.15, 0.0), oriented(along_x, length + 0.5, 0.3, 1.7));
    to.solid(finish::MARBLE, base.plus(0.0, 0.75, 0.0), oriented(along_x, length, 0.9, 1.2));
    to.box_(finish::GOLD, base.plus(0.0, 1.26, 0.0), oriented(along_x, length + 0.1, 0.12, 1.3));
    to.box_(finish::GOLD, base.plus(0.0, 1.36, 0.0), oriented(along_x, length * 0.5, 0.08, 0.5));
}

const BINDINGS: [u32; 5] = [finish::CRIMSON, finish::SLATE, finish::OLIVE, finish::COPPER, finish::MARK];

/// A bookcase along X with books on both faces.
fn bookcase(to: &mut Canvas, base: Vec3, length: f32) {
    to.solid(finish::TIMBER, base.plus(0.0, 1.6, 0.0), vec3(length, 3.2, 0.8));
    let columns = (length / 0.9) as usize;
    for row in 0..4 {
        for k in 0..columns {
            let x = (k as f32 + 0.5) * length / columns as f32 - length * 0.5;
            let binding = BINDINGS[(k * 3 + row * 2) % 5];
            for side in SIDES {
                let at = base.plus(x, 0.5 + 0.72 * row as f32, side * (0.8 * 0.5 + 0.01));
                to.box_(binding, at, vec3(0.76, 0.5, 0.02));
            }
        }
    }
}

/// A reading table with an open book and a candle.
fn table(to: &mut Canvas, base: Vec3) {
    to.box_(finish::PLANKS, base.plus(0.0, 0.8, 0.0), vec3(2.6, 0.1, 1.2));
    for x in [-1.15, 1.15] {
        for z in [-0.45, 0.45] {
            to.box_(finish::TIMBER, base.plus(x, 0.375, z), vec3(0.12, 0.75, 0.12));
        }
    }
    to.box_(finish::MARK, base.plus(-0.3, 0.87, 0.0), vec3(0.6, 0.04, 0.42));
    to.box_(finish::CRIMSON, base.plus(-0.3, 0.86, 0.0), vec3(0.66, 0.02, 0.46));
    to.tube(finish::GOLD, base.plus(0.8, 0.85, 0.2), base.plus(0.8, 1.0, 0.2), 0.05, 8);
    to.box_(finish::AMBER, base.plus(0.8, 1.06, 0.2), vec3(0.04, 0.1, 0.04));
    to.block(base.sub(vec3(1.3, 0.0, 0.6)), base.plus(1.3, 0.85, 0.6));
    to.flame(base.plus(0.8, 1.5, 0.2), CANDLE.scale(0.25), 0.2);
}

pub fn monument(b: &mut Brush<'_>, variant: usize) {
    if variant % 2 != 0 {
        guardian(&mut b.moved(vec3(0.0, 0.0, 1.45)));
        brazier(b.to, b.f.point(vec3(1.95, 0.0, 1.45)));
    } else {
        sarcophagus(b.to, b.f.point(vec3(0.0, 0.0, 1.3)), b.f.along_x(), 3.65);
        urn(b.to, b.f.point(vec3(-2.55, 0.0, 1.3)), finish::MARBLE);
    }
}

pub fn temple(b: &mut Brush<'_>, variant: usize) {
    let along_x = b.f.along_x();
    for end in [-2.6, 2.6] {
        column(b.to, b.f.point(vec3(end, 0.0, 0.62)), 0.4, b.f.origin.y + 3.85);
    }
    b.cube(finish::MARBLE, vec3(0.0, 3.92, 0.62), vec3(6.05, 0.36, 1.18));
    b.cube(finish::GOLD, vec3(0.0, 3.74, 1.23), vec3(5.8, 0.075, 0.045));
    match variant % 3 {
        0 => sarcophagus(b.to, b.f.point(vec3(0.0, 0.0, 1.02)), along_x, 3.6),
        1 => guardian(&mut b.moved(vec3(0.0, 0.0, 1.48))),
        _ => {
            chest(b.to, b.f.point(vec3(-1.1, 0.0, 0.95)), along_x);
            urn(b.to, b.f.point(vec3(1.25, 0.0, 0.84)), finish::MARBLE);
        }
    }
}

/// A table or a bookcase that can be reached from all sides.
pub fn reading(to: &mut Canvas, centre: Vec3, variant: usize) {
    if variant % 2 != 0 {
        table(to, centre);
    } else {
        bookcase(to, centre, 2.6);
    }
}

pub fn reading_room(to: &mut Canvas, room: &Room<'_>, centre: Vec3) {
    for x in [-5.0, 5.0] {
        let (desk, shelf) = (centre.plus(x, 0.0, 3.0), centre.plus(x, 0.0, -4.0));
        if room.fits(desk, 2.0, 1.2) {
            table(to, desk);
        }
        if room.fits(shelf, 2.3, 0.55) {
            bookcase(to, shelf, 4.5);
        }
    }
}

// The glacier.

pub fn work_lamp(b: &mut Brush<'_>) {
    let base = b.f.origin;
    upright(b.to, finish::IRON, base, 0.0, 1.9, 0.04, 6);
    b.to.box_(finish::IRON, base.plus(0.0, 0.04, 0.0), vec3(0.5, 0.08, 0.5));
    b.cube(finish::GUNMETAL, vec3(0.0, 2.0, -0.05), vec3(0.56, 0.32, 0.1));
    b.cube(finish::IVORY, vec3(0.0, 2.0, 0.02), vec3(0.46, 0.22, 0.04));
    block_around(b.to, base, 0.15, 2.1);
    b.light(vec3(0.0, 2.1, 0.5), WORK_LAMP, 0.3);
}

fn bunk(b: &mut Brush<'_>) {
    for (y, blanket) in [(0.45, finish::OLIVE), (1.5, finish::SLATE)] {
        b.cube(finish::IRON, vec3(0.0, y, 0.0), vec3(2.0, 0.08, 0.9));
        b.cube(blanket, vec3(0.0, y + 0.1, 0.0), vec3(1.9, 0.12, 0.8));
    }
    for end in [-0.96, 0.96] {
        b.cube(finish::IRON, vec3(end, 0.9, 0.0), vec3(0.06, 1.8, 0.9));
    }
    b.block(vec3(-1.0, 0.0, -0.45), vec3(1.0, 1.8, 0.45));
}

/// A spike of ice that hangs from the ceiling.
pub fn icicle(to: &mut Canvas, at: Vec3, r: f32, length: f32) {
    let tip = at.plus(r * 0.4, -length, r * 0.25);
    let rim = |k: i32| {
        let a = TAU * k as f32 / 6.0;
        at.plus(r * cos(a), 0.0, r * sin(a))
    };
    for k in 0..6 {
        to.triangle(finish::ICE, rim(k), tip, rim(k + 1));
    }
}

pub fn glacier(b: &mut Brush<'_>, variant: usize) {
    match variant % 3 {
        0 => {
            for end in [-1.3, 1.3] {
                bunk(&mut b.moved(vec3(end, 0.0, 0.53)));
            }
        }
        1 => work_lamp(&mut b.moved(vec3(2.15, 0.0, 1.3))),
        _ => {
            desk(&mut b.moved(vec3(-0.8, 0.0, 0.58)), finish::JADE);
            rack(&mut b.moved(vec3(1.15, 0.0, 0.46)));
            pipes(b, -2.6, 2.6, 3.0, 2);
        }
    }
}

// The orbital station.

/// A window onto the stars, whose pivot is just in front of the pane.
fn window(b: &mut Brush<'_>, y: f32, width: f32, height: f32) {
    b.cube(finish::BLACK, vec3(0.0, y, 0.06), vec3(width + 0.6, height + 0.6, 0.12));
    b.to.group(motion::FIXED, 0, b.f.point(vec3(0.0, y, 0.14)));
    b.cube(finish::STARFIELD, vec3(0.0, y, 0.13), vec3(width, height, 0.04));
    b.to.still();
    let panes = high(1.0, (width / 4.5).floor()) as i32;
    for i in 0..panes + 1 {
        let x = width * (i as f32 / panes as f32 - 0.5);
        b.cube(finish::IRON, vec3(x, y, 0.2), vec3(0.16, height + 0.3, 0.2));
    }
}

pub fn seat(to: &mut Canvas, base: Vec3, along_x: bool, length: f32) {
    let size = oriented(along_x, length, 0.12, 0.7);
    to.box_(finish::PANEL, base.plus(0.0, 0.5, 0.0), size);
    to.box_(finish::GUNMETAL, base.plus(0.0, 0.22, 0.0), vec3(size.x * 0.8, 0.44, size.z * 0.5));
    to.block(base.sub(vec3(size.x * 0.5, 0.0, size.z * 0.5)), base.plus(size.x * 0.5, 0.56, size.z * 0.5));
}

fn sleeper(b: &mut Brush<'_>, lit: bool) {
    let (glow, lamp) = if lit { (finish::COOLANT, finish::JADE) } else { (finish::BLACK, finish::RED) };
    b.cube(finish::GUNMETAL, vec3(0.0, 0.2, 0.0), vec3(1.5, 0.4, 1.3));
    b.cube(finish::PANEL, vec3(0.0, 1.5, -0.45), vec3(1.5, 2.2, 0.4));
    b.rod(finish::GLASS, vec3(0.0, 0.4, 0.05), vec3(0.0, 2.5, 0.05), 0.58, 14);
    b.rod(glow, vec3(0.0, 0.5, 0.05), vec3(0.0, 2.3, 0.05), 0.2, 8);
    b.cube(finish::GUNMETAL, vec3(0.0, 2.6, 0.0), vec3(1.5, 0.2, 1.3));
    b.cube(lamp, vec3(0.6, 1.4, 0.68), vec3(0.1, 0.1, 0.02));
    b.block(vec3(-0.75, 0.0, -0.65), vec3(0.75, 2.7, 0.65));
}

pub fn orbital(b: &mut Brush<'_>, variant: usize) {
    if variant % 3 == 0 {
        for i in -1..2 {
            sleeper(&mut b.moved(vec3(i as f32 * 1.8, 0.0, 0.7)), i != 1);
        }
        return;
    }
    window(b, 2.75, 5.5, 2.7);
    if variant % 3 == 1 {
        seat(b.to, b.f.point(vec3(0.0, 0.0, 0.6)), b.f.along_x(), 4.6);
    } else {
        desk(&mut b.moved(vec3(0.0, 0.0, 1.0)), finish::JADE);
    }
}

// The inferno.

/// A six-sided column of basalt, wider at the foot.
pub fn spire(to: &mut Canvas, base: Vec3, r: f32, top: f32) {
    upright(to, finish::BASALT, base, 0.0, 0.8, r * 1.35, 6);
    to.tube(finish::BASALT, base.plus(0.0, 0.8, 0.0), vec3(base.x, top, base.z), r, 6);
    to.block(base.sub(vec3(r, 0.0, r)), vec3(base.x + r, top, base.z + r));
}

pub fn fire_pot(to: &mut Canvas, base: Vec3) {
    upright(to, finish::IRON, base, 0.0, 1.1, 0.1, 6);
    upright(to, finish::SOOT, base, 1.1, 1.4, 0.45, 8);
    upright(to, finish::EMBER, base, 1.4, 1.43, 0.38, 8);
    block_around(to, base, 0.3, 1.4);
    to.hearth(base.plus(0.0, 1.43, 0.0));
    to.flame(base.plus(0.0, 1.9, 0.0), TORCH, 0.3);
}

/// An arch of two great ribs.
pub fn ribs(to: &mut Canvas, middle: Vec3, across: Vec3, half: f32, height: f32) {
    for side in SIDES {
        let foot = middle.add(across.scale(side * half));
        let bend = middle.add(across.scale(side * half * 0.8)).plus(0.0, height * 0.6, 0.0);
        let tip = middle.add(across.scale(side * 0.15)).plus(0.0, height, 0.0);
        to.tube(finish::PLASTER, foot, bend, 0.2, 7);
        to.tube(finish::PLASTER, bend, tip, 0.15, 7);
        block_around(to, foot, 0.25, 2.0);
    }
}

/// A heap of skulls that look into all four directions.
pub fn skulls(to: &mut Canvas, base: Vec3, count: u32) {
    for k in 0..count {
        let (a, r) = (k as f32 * 2.4, 0.24 * (k as f32).sqrt());
        let at = base.plus(r * cos(a), 0.2 + 0.06 * (k % 3) as f32, r * sin(a));
        let normal = match k % 4 {
            0 => vec3(0.0, 0.0, 1.0),
            1 => vec3(1.0, 0.0, 0.0),
            2 => vec3(0.0, 0.0, -1.0),
            _ => vec3(-1.0, 0.0, 0.0),
        };
        to.statue("inferno_skull", &Frame::facing(at, normal));
    }
}

/// A cage that hangs on a chain. `under` is the middle of its floor.
fn cage(to: &mut Canvas, under: Vec3, roof: f32) {
    to.tube(finish::IRON, under.plus(0.0, 1.8, 0.0), vec3(under.x, roof, under.z), 0.03, 5);
    for h in [0.0, 1.8] {
        upright(to, finish::IRON, under, h, h + 0.06, 0.55, 8);
    }
    for k in 0..8 {
        let a = k as f32 * 0.7854;
        upright(to, finish::IRON, under.plus(0.5 * cos(a), 0.0, 0.5 * sin(a)), 0.0, 1.8, 0.02, 4);
    }
}

pub fn inferno(b: &mut Brush<'_>, s: &Sector, variant: usize) {
    ribs(b.to, b.f.point(vec3(0.0, 0.0, 0.55)), b.f.u, 2.7, 4.4);
    if variant % 3 == 0 {
        cage(b.to, b.f.point(vec3(0.0, 0.9, 1.2)), s.roof);
        skulls(b.to, b.f.point(vec3(1.65, 0.0, 1.0)), 4);
        return;
    }
    b.solid(finish::BASALT, vec3(0.0, 0.58, 0.76), vec3(3.6, 1.16, 1.48));
    for i in -2..3 {
        b.to.statue("inferno_skull", &b.f.moved(vec3(i as f32 * 0.6, 1.37, 0.92)));
    }
    if variant % 3 == 1 {
        fire_pot(b.to, b.f.point(vec3(-2.2, 0.0, 1.55)));
    }
}

// What the levels add to their fighting floors, portals and machine rooms.

/// Settling tanks, whose return pipes stay above the door heads.
pub fn settling_tanks(to: &mut Canvas, room: &Room<'_>, c: Vec3) {
    for side in SIDES {
        let foot = c.plus(9.0 * side, 0.0, 5.0);
        if !room.fits(foot, 1.6, 1.6) {
            continue;
        }
        upright(to, finish::GUNMETAL, foot, 0.0, 0.32, 1.6, 20);
        upright(to, finish::COOLANT, foot, 0.33, 2.4, 1.17, 20);
        for y in [0.4, 1.4, 2.4] {
            upright(to, finish::COPPER, foot, y, y + 0.11, 1.25, 18);
        }
        block_around(to, foot, 1.25, 2.5);
        upright(to, finish::IRON, foot, 2.5, 5.0, 0.36, 16);
        to.tube(finish::COPPER, foot.plus(0.0, 5.0, 0.0), c.plus(0.0, 5.0, 5.0), 0.33, 16);
    }
}

/// Banks of stacked folios.
fn folios(to: &mut Canvas, room: &Room<'_>, c: Vec3) {
    for (x, z) in [(-8.0, -5.0), (-8.0, 5.0), (8.0, -5.0), (8.0, 5.0)] {
        let foot = c.plus(x, 0.0, z);
        if !room.fits(foot, 0.65, 2.0) {
            continue;
        }
        for y in [0.14, 1.0, 1.86, 2.72] {
            to.box_(finish::TIMBER, foot.plus(0.0, y, 0.0), vec3(1.15, 0.12, 3.8));
            for j in 0..8 {
                let binding = match j % 3 {
                    0 => finish::OLIVE,
                    1 => finish::CRIMSON,
                    _ => finish::COPPER,
                };
                let at = foot.plus(0.0, y + 0.36, -1.55 + j as f32 * 0.42);
                to.box_(binding, at, vec3(0.72, 0.55 + 0.06 * (j % 3) as f32, 0.30));
            }
        }
        to.block(foot.sub(vec3(0.58, 0.0, 1.9)), foot.plus(0.58, 3.5, 1.9));
    }
}

/// Buttresses that carry a vaulted crown.
fn buttresses(to: &mut Canvas, room: &Room<'_>, c: Vec3) {
    for (z, side) in [(-7.0, -1.0), (-7.0, 1.0), (7.0, -1.0), (7.0, 1.0)] {
        let foot = c.plus(10.0 * side, 0.0, z);
        if !room.fits(foot, 0.8, 0.8) {
            continue;
        }
        to.solid(finish::BASALT, foot.plus(0.0, 2.5, 0.0), vec3(1.6, 5.0, 1.6));
        to.tube(finish::RUST, foot.plus(0.0, 4.6, 0.0), c.plus(0.0, 6.6, z), 0.44, 8);
        to.box_(finish::EMBER, foot.plus(-side * 0.81, 2.5, 0.0), vec3(0.04, 3.9, 0.16));
        to.flame(foot.plus(-side * 1.1, 2.8, 0.0), vec3(5.0, 1.3, 0.6), 0.23);
    }
}

fn furnace_corner(to: &mut Canvas, room: &Room<'_>) {
    let hall = room.s.hall();
    let at = vec3(hall.x0 + 4.0, room.s.base, hall.z0 + 3.0);
    if room.fits(at, 2.7, 2.2) {
        furnace(&mut Brush { to, f: Frame::facing(at, vec3(0.0, 0.0, 1.0)) }, room.s.roof);
    }
}

fn guardians(to: &mut Canvas, room: &Room<'_>, c: Vec3) {
    for side in SIDES {
        let foot = c.plus(side * 8.0, 0.0, -8.0);
        if room.fits(foot, 1.5, 1.5) {
            guardian(&mut Brush { to: &mut *to, f: Frame::facing(foot, vec3(0.0, 0.0, 1.0)) });
        }
    }
}

fn icicles(to: &mut Canvas, room: &Room<'_>, c: Vec3) {
    for side in SIDES {
        icicle(to, vec3(c.x + side * 7.3, room.s.roof, c.z + 6.0), 0.52, 1.8);
    }
}

fn spires(to: &mut Canvas, room: &Room<'_>, c: Vec3) {
    for side in SIDES {
        if room.fits(c.plus(side * 8.0, 0.0, -7.0), 1.0, 2.0) {
            spire(to, c.plus(side * 8.0, 0.0, -8.0), 0.9, room.s.roof);
            fire_pot(to, c.plus(side * 8.0, 0.0, -6.0));
        }
    }
}

pub fn dress(to: &mut Canvas, room: &Room<'_>) {
    let (s, c) = (room.s, room.s.floor());
    match s.level {
        stage::FOUNDRY => furnace_corner(to, room),
        stage::TEMPLE => guardians(to, room, c),
        stage::GLACIER => icicles(to, room, c),
        stage::ORBITAL => window(&mut Brush { to, f: wall_frame(s, NORTH) }, s.roof - 1.6, 11.0, 2.0),
        stage::INFERNO => spires(to, room, c),
        stage::RESERVOIR => settling_tanks(to, room, c),
        stage::ARCHIVE => folios(to, room, c),
        stage::CITADEL => buttresses(to, room, c),
        _ => {}
    }
}
