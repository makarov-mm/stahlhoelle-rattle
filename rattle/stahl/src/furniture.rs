//! Pieces of furniture and their choice for each level. A piece has its back at depth 0 and fits
//! into a strip 6.4 m wide and 3 m deep.

use crate::authored;
use crate::canvas::{Brush, finish};
use crate::geometry::vec3;
use crate::kit::{container, desk, pipes, rack};
use crate::model::{masonry, stage};
use crate::pod;
use crate::room::Room;

#[derive(Clone, Copy)]
pub enum Piece {
    Hoist,
    Service,
    Shelf,
    Manifold,
    Portico,
    Reading,
    Monument,
    Foundry,
    Temple,
    Glacier,
    Orbital,
    Inferno,
}

/// A piece with its variant.
pub type Choice = (Piece, usize);

/// Pieces for a hall, each with a silhouette of its own.
type Kit = [Choice; 6];

pub fn install(b: &mut Brush<'_>, room: &Room<'_>, piece: Piece, variant: usize) {
    match piece {
        Piece::Hoist => gantry(b),
        Piece::Service => service(b, variant),
        Piece::Shelf => shelf(b, variant),
        Piece::Manifold => manifold(b, variant),
        Piece::Portico => portico(b, variant),
        Piece::Reading => authored::reading(b.to, b.f.point(vec3(0.0, 0.0, 1.5)), variant),
        Piece::Monument => authored::monument(b, variant),
        Piece::Foundry => authored::foundry(b, room.s, variant),
        Piece::Temple => authored::temple(b, variant),
        Piece::Glacier => authored::glacier(b, variant),
        Piece::Orbital => authored::orbital(b, variant),
        Piece::Inferno => authored::inferno(b, room.s, variant),
    }
}

/// What stands along the walls of a level.
pub fn wall_piece(level: usize) -> Piece {
    match level {
        stage::BASE => Piece::Service,
        stage::FOUNDRY => Piece::Foundry,
        stage::TEMPLE => Piece::Temple,
        stage::GLACIER => Piece::Glacier,
        stage::ORBITAL => Piece::Orbital,
        stage::INFERNO => Piece::Inferno,
        stage::RESERVOIR => Piece::Manifold,
        stage::ARCHIVE => Piece::Shelf,
        _ => Piece::Portico,
    }
}

/// What stands in the middle of a room, with all four sides free.
pub fn island(level: usize, variant: usize) -> Choice {
    let odd = variant % 2 != 0;
    match level {
        stage::FOUNDRY => if odd { (Piece::Foundry, 1) } else { (Piece::Hoist, 0) },
        stage::TEMPLE | stage::CITADEL => (Piece::Monument, variant),
        stage::GLACIER => (Piece::Glacier, variant % 2),
        stage::ORBITAL => if odd { (Piece::Orbital, 0) } else { (Piece::Service, 2) },
        stage::INFERNO => (Piece::Inferno, variant),
        stage::ARCHIVE => (Piece::Reading, variant),
        _ => if odd { (Piece::Hoist, 0) } else { (Piece::Service, 2) },
    }
}

const PLANT: Kit = [
    (Piece::Hoist, 0),
    (Piece::Service, 1),
    (Piece::Service, 0),
    (Piece::Manifold, 2),
    (Piece::Service, 2),
    (Piece::Foundry, 1),
];
const FOUNDRY: Kit = [
    (Piece::Foundry, 2),
    (Piece::Foundry, 1),
    (Piece::Hoist, 0),
    (Piece::Service, 1),
    (Piece::Foundry, 0),
    (Piece::Service, 2),
];
const SANCTUARY: Kit = [
    (Piece::Monument, 1),
    (Piece::Monument, 0),
    (Piece::Temple, 2),
    (Piece::Reading, 1),
    (Piece::Portico, 2),
    (Piece::Shelf, 0),
];
const GLACIER: Kit = [
    (Piece::Glacier, 0),
    (Piece::Service, 1),
    (Piece::Hoist, 0),
    (Piece::Glacier, 2),
    (Piece::Manifold, 2),
    (Piece::Service, 2),
];
const ORBITAL: Kit = [
    (Piece::Orbital, 0),
    (Piece::Service, 0),
    (Piece::Service, 1),
    (Piece::Manifold, 2),
    (Piece::Hoist, 0),
    (Piece::Service, 2),
];
const INFERNO: Kit = [
    (Piece::Inferno, 0),
    (Piece::Inferno, 1),
    (Piece::Monument, 1),
    (Piece::Portico, 2),
    (Piece::Monument, 0),
    (Piece::Temple, 2),
];
const ARCHIVE: Kit = [
    (Piece::Reading, 1),
    (Piece::Shelf, 0),
    (Piece::Monument, 1),
    (Piece::Temple, 2),
    (Piece::Monument, 0),
    (Piece::Portico, 2),
];

pub fn hall_kit(level: usize) -> Vec<Choice> {
    let kit = match level {
        stage::BASE | stage::RESERVOIR => PLANT,
        stage::FOUNDRY => FOUNDRY,
        stage::GLACIER => GLACIER,
        stage::ORBITAL => ORBITAL,
        stage::INFERNO => INFERNO,
        stage::ARCHIVE => ARCHIVE,
        _ => SANCTUARY,
    };
    kit.to_vec()
}

/// A desk and a cabinet, a container, shelves or two pumps.
pub fn service(b: &mut Brush<'_>, variant: usize) {
    match variant % 4 {
        0 => cleanroom(b),
        1 => {
            let body = if variant & 4 != 0 { finish::SLATE } else { finish::OLIVE };
            container(b.to, b.f.point(vec3(0.0, 0.0, 1.32)), b.f.along_x(), body);
        }
        2 => freight_shelves(b),
        _ => pumps(b),
    }
}

fn cleanroom(b: &mut Brush<'_>) {
    desk(&mut b.moved(vec3(-0.65, 0.0, 0.56)), finish::JADE);
    rack(&mut b.moved(vec3(1.38, 0.0, 0.45)));
    // A mirror at eye level under a strip of instruments.
    b.cube(finish::IRON, vec3(-0.65, 1.62, 0.08), vec3(2.46, 1.48, 0.14));
    b.cube(finish::SILVER, vec3(-0.65, 1.62, 0.16), vec3(2.26, 1.30, 0.04));
    b.cube(finish::PANEL, vec3(-0.65, 2.68, 0.09), vec3(2.46, 0.44, 0.16));
    for i in 0..5 {
        let lamp = if i % 2 != 0 { finish::GUNMETAL } else { finish::JADE };
        b.cube(lamp, vec3(-1.45 + i as f32 * 0.4, 2.68, 0.19), vec3(0.24, 0.22, 0.06));
    }
}

fn freight_shelves(b: &mut Brush<'_>) {
    for end in [-2.15, 2.15] {
        b.solid(finish::GUNMETAL, vec3(end, 1.4, 0.74), vec3(0.18, 2.8, 1.45));
        b.rod(finish::IRON, vec3(end, 0.2, 0.1), vec3(-end, 2.6, 0.1), 0.045, 5);
    }
    for row in 0..2 {
        let y = 0.37 + 1.25 * row as f32;
        b.solid(finish::WALKWAY, vec3(0.0, y, 0.74), vec3(4.5, 0.14, 1.44));
        for i in 0..3 - row {
            let x = -1.42 + i as f32 * 1.4;
            let body = if i == row { finish::SLATE } else { finish::OLIVE };
            b.cube(body, vec3(x, y + 0.47, 0.75), vec3(1.18, 0.8, 1.08));
            b.cube(finish::IRON, vec3(x, y + 0.79, 1.3), vec3(1.19, 0.08, 0.045));
        }
    }
}

fn pumps(b: &mut Brush<'_>) {
    pipes(b, -2.95, 2.95, 2.35, 3);
    for x in [-1.65, 1.3] {
        b.solid(finish::IRON, vec3(x, 0.18, 0.95), vec3(1.48, 0.36, 1.65));
        b.rod(finish::OLIVE, vec3(x, 0.84, 0.28), vec3(x, 0.84, 1.61), 0.53, 12);
        b.rod(finish::COPPER, vec3(x, 0.98, 0.68), vec3(x, 2.35, 0.68), 0.16, 16);
        b.rod(finish::COPPER, vec3(x, 2.35, 0.68), vec3(x, 2.35, 0.24), 0.16, 16);
        b.block(vec3(x - 0.53, 0.36, 0.28), vec3(x + 0.53, 1.38, 1.61));
    }
}

const BINDINGS: [u32; 5] = [finish::CRIMSON, finish::OLIVE, finish::SLATE, finish::RUST, finish::TIMBER];

fn shelf(b: &mut Brush<'_>, variant: usize) {
    b.cube(finish::TIMBER, vec3(0.0, 1.9, 0.09), vec3(5.5, 3.8, 0.16));
    for x in [-2.69, 0.0, 2.69] {
        b.cube(finish::PLANKS, vec3(x, 1.9, 0.42), vec3(0.12, 3.8, 0.8));
    }
    for row in 0..5 {
        let y = 0.2 + row as f32 * 0.72;
        b.cube(finish::PLANKS, vec3(0.0, y, 0.42), vec3(5.52, 0.09, 0.84));
        for column in 0..8 {
            let style = variant + row * 3 + column * 7;
            if style % 11 == 0 {
                continue;
            }
            let (x, h) = ((column as f32 - 3.5) * 0.65, 0.46 + (style % 3) as f32 * 0.07);
            b.cube(BINDINGS[style % 5], vec3(x, y + 0.05 + h * 0.5, 0.49), vec3(0.52, h, 0.55));
            b.cube(finish::GOLD, vec3(x, y + 0.17, 0.774), vec3(0.29, 0.035, 0.015));
        }
    }
    b.cube(finish::TIMBER, vec3(0.0, 3.84, 0.43), vec3(5.72, 0.16, 0.88));
    b.block(vec3(-2.78, 0.0, 0.02), vec3(2.78, 3.92, 0.86));
}

/// A service gantry with a chain hoist, and a motor on its maintenance bed.
fn gantry(b: &mut Brush<'_>) {
    for x in [-2.6, 2.6] {
        b.solid(finish::IRON, vec3(x, 0.12, 1.4), vec3(0.96, 0.24, 2.4));
        b.solid(finish::RUST, vec3(x, 2.17, 1.4), vec3(0.3, 4.0, 0.38));
        for reach in [-0.8, 0.8] {
            b.rod(finish::GUNMETAL, vec3(x, 0.26, 1.4 + reach), vec3(x, 1.5, 1.4), 0.085, 5);
        }
    }
    b.cube(finish::STRIPE, vec3(0.0, 4.12, 1.4), vec3(5.85, 0.36, 0.55));
    b.cube(finish::IRON, vec3(-0.6, 3.86, 1.4), vec3(0.75, 0.36, 0.68));
    for x in [-0.75, -0.45] {
        b.rod(finish::BLACK, vec3(x, 2.0, 1.4), vec3(x, 3.76, 1.4), 0.034, 5);
    }
    b.cube(finish::IRON, vec3(-0.6, 1.98, 1.4), vec3(0.4, 0.18, 0.13));
    b.solid(finish::GUNMETAL, vec3(-0.6, 0.35, 1.4), vec3(2.4, 0.7, 1.25));
    b.rod(finish::COPPER, vec3(-1.48, 1.05, 1.4), vec3(0.28, 1.05, 1.4), 0.46, 12);
    for x in [-1.43, -0.95, -0.45, 0.05] {
        b.rod(finish::IRON, vec3(x, 1.05, 1.4), vec3(x + 0.09, 1.05, 1.4), 0.51, 12);
    }
    b.block(vec3(-1.55, 0.7, 0.91), vec3(0.35, 1.56, 1.89));
}

/// Pumps, a desk, or a pressure manifold with a sight glass and two valves.
fn manifold(b: &mut Brush<'_>, variant: usize) {
    if variant % 3 != 2 {
        service(b, if variant % 3 == 0 { 3 } else { 0 });
        return;
    }
    for end in [-1.85, 1.85] {
        b.rod(finish::COPPER, vec3(end, 0.05, 0.52), vec3(end, 3.8, 0.52), 0.23, 16);
        b.rod(finish::IRON, vec3(end, 1.24, 0.52), vec3(end, 1.24, 1.02), 0.12, 16);
        b.rod(finish::RUST, vec3(end, 1.24, 1.02), vec3(end, 1.24, 1.12), 0.36, 10);
        b.block(vec3(end - 0.25, 0.0, 0.26), vec3(end + 0.25, 3.8, 1.14));
    }
    b.rod(finish::COPPER, vec3(-1.85, 3.65, 0.52), vec3(1.85, 3.65, 0.52), 0.19, 16);
    b.solid(finish::GUNMETAL, vec3(0.0, 1.85, 0.25), vec3(0.9, 3.3, 0.48));
    b.cube(finish::GLASS, vec3(0.0, 1.85, 0.52), vec3(0.56, 3.0, 0.09));
    b.cube(finish::COOLANT, vec3(0.0, 1.3, 0.58), vec3(0.32, 1.75, 0.035));
}

/// A monument, or a portico with a mirror or a grille.
fn portico(b: &mut Brush<'_>, variant: usize) {
    if variant % 3 == 0 {
        authored::monument(b, variant);
        return;
    }
    for x in [-2.15, 2.15] {
        b.solid(finish::BASALT, vec3(x, 2.6, 0.52), vec3(0.88, 5.2, 0.98));
        b.cube(finish::IRON, vec3(x, 3.82, 0.54), vec3(1.1, 0.36, 1.04));
        b.cube(finish::VIOLET, vec3(x, 2.55, 1.02), vec3(0.08, 2.2, 0.04));
    }
    b.cube(finish::IRON, vec3(0.0, 4.85, 0.5), vec3(4.5, 0.55, 0.9));
    if variant % 3 == 1 {
        b.cube(finish::CRIMSON, vec3(0.0, 1.72, 0.42), vec3(2.28, 2.94, 0.08));
        b.cube(finish::IRON, vec3(0.0, 1.66, 0.47), vec3(2.12, 2.76, 0.10));
        b.cube(finish::SILVER, vec3(0.0, 1.66, 0.53), vec3(1.92, 2.56, 0.04));
        return;
    }
    for i in -3..4 {
        let x = i as f32 * 0.49;
        b.rod(finish::IRON, vec3(x, 0.17, 0.4), vec3(x, 4.62, 0.4), 0.07, 6);
    }
}

/// An incubator in an armoured cradle on the wall.
pub fn incubator_bay(b: &mut Brush<'_>, roof: f32, mature: bool) {
    b.cube(finish::GUNMETAL, vec3(0.0, 2.05, 0.14), vec3(2.48, 4.1, 0.24));
    for side in [-1.16, 1.16] {
        b.cube(finish::IRON, vec3(side, 2.05, 0.34), vec3(0.18, 4.1, 0.44));
        b.cube(finish::STRIPE, vec3(side, 0.24, 0.57), vec3(0.18, 0.32, 0.04));
    }
    pod::standing(&mut b.moved(vec3(0.0, 0.0, 1.12)), roof, b'X', mature, 2.18);
}

/// The walls of a hall only support what stands on its floor. So they don't repeat its silhouettes.
pub fn hall_wall(b: &mut Brush<'_>, room: &Room<'_>, variant: usize) {
    let (p, stone, library) = (room.p, masonry(room.s.level), room.s.level == stage::ARCHIVE);
    let frame = if stone {
        p.trim
    } else if library {
        finish::TIMBER
    } else {
        finish::GUNMETAL
    };
    match variant % 3 {
        0 if !stone && !library => pipes(b, -2.85, 2.85, 3.2, 2),
        0 => niche(b, frame, p.lamp),
        1 => {
            let sill = if stone || library { p.trim } else { finish::IRON };
            triptych(b, frame, sill, if stone { finish::GOLD } else { frame }, p.lamp);
        }
        _ if stone || library => {
            let top = if library { finish::PLANKS } else { p.trim };
            b.solid(frame, vec3(0.0, 0.34, 0.65), vec3(3.15, 0.68, 1.3));
            b.solid(top, vec3(0.0, 0.75, 0.65), vec3(3.45, 0.16, 1.45));
        }
        _ => cabinet(b, p.lamp),
    }
}

/// A lintel and a raised sill around a shallow votive niche.
fn niche(b: &mut Brush<'_>, frame: u32, lamp: u32) {
    for x in [-1.85, 1.85] {
        b.cube(frame, vec3(x, 2.35, 0.22), vec3(0.22, 1.95, 0.42));
    }
    for y in [1.38, 3.32] {
        b.cube(frame, vec3(0.0, y, 0.26), vec3(3.92, 0.18, 0.52));
    }
    b.cube(lamp, vec3(0.0, 3.18, 0.26), vec3(0.97, 0.07, 0.20));
}

/// A mirror in three parts, with its middle at the eye level of somebody who stands there.
fn triptych(b: &mut Brush<'_>, frame: u32, sill: u32, bars: u32, lamp: u32) {
    b.cube(frame, vec3(0.0, 1.44, 0.11), vec3(3.84, 2.44, 0.20));
    b.cube(finish::SILVER, vec3(0.0, 1.44, 0.22), vec3(3.56, 2.18, 0.045));
    b.cube(sill, vec3(0.0, 0.26, 0.24), vec3(3.92, 0.13, 0.28));
    b.cube(sill, vec3(0.0, 2.64, 0.25), vec3(3.92, 0.14, 0.30));
    for x in [-1.18, 1.18] {
        b.cube(bars, vec3(x, 1.44, 0.245), vec3(0.075, 2.20, 0.06));
    }
    b.cube(lamp, vec3(0.0, 2.57, 0.31), vec3(2.4, 0.045, 0.10));
}

fn cabinet(b: &mut Brush<'_>, lamp: u32) {
    b.solid(finish::IRON, vec3(0.0, 1.12, 0.50), vec3(2.5, 2.24, 1.0));
    for x in [-0.61, 0.61] {
        b.cube(finish::SLATE, vec3(x, 1.13, 1.04), vec3(1.13, 2.03, 0.08));
        b.cube(lamp, vec3(x, 1.65, 1.1), vec3(0.27, 0.065, 0.04));
    }
}
