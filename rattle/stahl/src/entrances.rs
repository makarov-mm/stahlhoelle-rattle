//! The first rooms of the levels from the second to the sixth. They are the same in every campaign.

use crate::authored::{
    brazier, cask, fire_pot, guardian, icicle, ribs, seat, settling_tanks, skulls, spire, stack, urn, work_lamp,
};
use crate::canvas::{Brush, Canvas, Frame, finish};
use crate::exhibits;
use crate::geometry::{FLOOR, Vec3, cos, magnitude, sin, vec3};
use crate::kit::{barrel, crate_, hanging_lamp, loose_crate, rack};
use crate::model::stage;
use crate::room::Room;
use crate::shell::{EAST, SOUTH, Trim, WEST, wall_frame};

/// Where the portal sets the traveller down: a ring let into the floor.
fn landing_ring(to: &mut Canvas, feet: Vec3) {
    for k in 0..12 {
        let a = k as f32 * 0.5236;
        let tile = feet.add(vec3(1.5 * cos(a), 0.008, 1.5 * sin(a)));
        to.box_(finish::VIOLET, tile, vec3(0.26, 0.016, 0.26));
    }
    to.light(feet.plus(0.0, 1.4, 0.0), vec3(5.0, 2.0, 12.0), 0.4);
}

/// A plaque on the south wall.
fn plaque(to: &mut Canvas, room: &Room<'_>, text: &str, along: f32, y: f32, pixel: f32) {
    let wall = wall_frame(room.s, SOUTH).moved(vec3(along, 0.0, 0.0));
    to.plaque(text.as_bytes(), &wall, y, pixel);
}

// The foundry: a cellar of brick and timber.

/// A storm lantern on a bracket that points away from a wall.
fn lantern(to: &mut Canvas, at: Vec3, bracket: Vec3) {
    to.box_(finish::IRON, at.plus(0.0, 0.2, 0.0), vec3(0.2, 0.04, 0.2));
    to.box_(finish::AMBER, at, vec3(0.13, 0.3, 0.13));
    to.box_(finish::IRON, at.sub(vec3(0.0, 0.19, 0.0)), vec3(0.2, 0.05, 0.2));
    let arm = vec3(0.06 + magnitude(bracket.x) * 0.5, 0.05, 0.06 + magnitude(bracket.z) * 0.5);
    to.box_(finish::IRON, at.plus(0.0, 0.3, 0.0).sub(bracket.scale(0.25)), arm);
    to.flame(at.add(bracket.scale(0.2)), vec3(15.0, 8.5, 3.2), 0.16);
}

/// A brick pier from the floor up to the roof.
fn pier(to: &mut Canvas, base: Vec3, side: f32, top: f32) {
    to.solid(finish::BRICK, vec3(base.x, (base.y + top) * 0.5, base.z), vec3(side, top - base.y, side));
    to.box_(finish::BRICK, base.plus(0.0, 0.2, 0.0), vec3(side + 0.16, 0.4, side + 0.16));
    to.box_(finish::BRICK, vec3(base.x, top - 0.2, base.z), vec3(side + 0.16, 0.4, side + 0.16));
}

fn cellar(to: &mut Canvas, room: &Room<'_>, feet: Vec3) {
    let s = room.s;
    let trim = Trim::new(finish::COBBLE, finish::BRICK, finish::BRICK, finish::TIMBER);
    exhibits::shell(to, room, trim);
    landing_ring(to, feet);
    for x in [27.0, 37.0] {
        for (z, inward) in [(105.5, 1.0), (118.5, -1.0)] {
            pier(to, vec3(x, FLOOR, z), 0.9, s.roof);
            lantern(to, vec3(x, FLOOR + 2.6, z + inward * 0.62), vec3(0.0, 0.0, inward));
        }
    }
    let axis = vec3(0.0, 0.0, 1.0);
    for i in 0..5 {
        let x = i as f32 * 2.3;
        cask(to, vec3(22.6 + x, FLOOR, s.outline.z0 + 1.5), axis, 0.8, 2.2);
        if i != 2 {
            cask(to, vec3(32.0 + x, FLOOR, s.outline.z1 - 1.5), axis, 0.8, 2.2);
        }
    }
    stack(to, vec3(22.0, FLOOR, 121.6), 1.2, 2);
    stack(to, vec3(23.6, FLOOR, 122.0), 1.0, 1);
    loose_crate(to, vec3(40.0, FLOOR, 104.4), 0.9, 0.9);
    loose_crate(to, vec3(41.0, FLOOR, 105.2), 0.7, 0.7);
    barrel(to, vec3(41.6, FLOOR, 119.6), false);
    barrel(to, vec3(40.8, FLOOR, 120.4), false);
    let mut wall = Brush { to, f: wall_frame(s, WEST) };
    wall.text(finish::MARK, "CELLAR 3", vec3(6.0, 3.6, 0.02), 0.09);
}

// The temple: an antechamber of marble and sandstone.

fn antechamber(to: &mut Canvas, room: &Room<'_>, feet: Vec3) {
    let trim = Trim::new(finish::MARBLE, finish::SANDSTONE, finish::SANDSTONE, finish::SANDSTONE);
    exhibits::shell(to, room, trim);
    landing_ring(to, feet);
    for (x, inward) in [(55.4, 1.0), (72.6, -1.0)] {
        let f = Frame::facing(vec3(x, FLOOR, 231.0), vec3(inward, 0.0, 0.0));
        guardian(&mut Brush { to: &mut *to, f });
    }
    for x in [54.0, 74.0] {
        for z in [223.5, 237.5] {
            brazier(to, vec3(x, FLOOR, z));
        }
    }
    urn(to, vec3(53.2, FLOOR, 226.6), finish::SANDSTONE);
    urn(to, vec3(74.8, FLOOR, 226.2), finish::MOSSY);
    plaque(to, room, "ENTER AND BE JUDGED", 0.0, 5.6, 0.11);
}

// The glacier: a landing between walls of ice.

fn landing(to: &mut Canvas, room: &Room<'_>, feet: Vec3) {
    let s = room.s;
    let mut trim = Trim::new(finish::SNOW, finish::ICE, finish::ICE, finish::ICE);
    trim.beams = false;
    exhibits::shell(to, room, trim);
    landing_ring(to, feet);
    for k in 0..9 {
        let at = vec3(54.0 + 2.3 * k as f32, s.roof, 362.0 + 3.1 * (k * 5 % 7) as f32);
        icicle(to, at, 0.16, 0.7 + 0.2 * (k % 3) as f32);
    }
    crate_(to, vec3(54.2, FLOOR, 362.4), vec3(1.3, 1.0, 1.3), finish::OLIVE);
    crate_(to, vec3(55.8, FLOOR, 362.2), vec3(1.0, 0.8, 1.0), finish::OLIVE);
    crate_(to, vec3(73.6, FLOOR, 362.6), vec3(1.4, 1.2, 1.4), finish::COPPER);
    for (x, inward) in [(53.6, 1.0), (74.4, -1.0)] {
        let f = Frame::facing(vec3(x, FLOOR, 375.0), vec3(inward, 0.0, 0.0));
        work_lamp(&mut Brush { to: &mut *to, f });
    }
    to.light(vec3(64.0, s.roof - 1.2, 374.0), vec3(3.0, 10.0, 13.0), 0.5);
    barrel(to, vec3(73.6, FLOOR, 381.6), false);
    plaque(to, room, "GLACIER STATION 4", -7.0, 5.4, 0.1);
}

// The orbital: an airlock with the crew's suits in lockers along both walls.

fn airlock(to: &mut Canvas, room: &Room<'_>, feet: Vec3) {
    let s = room.s;
    let mut trim = Trim::new(finish::WALKWAY, finish::PANEL, finish::PANEL, finish::GUNMETAL);
    trim.pilasters = true;
    exhibits::shell(to, room, trim);
    landing_ring(to, feet);
    let sides = [wall_frame(s, WEST), wall_frame(s, EAST)];
    for k in -3..4 {
        for wall in sides {
            let f = wall.moved(vec3(k as f32 * 1.2, FLOOR, 0.5));
            rack(&mut Brush { to: &mut *to, f });
        }
    }
    for x in [56.0, 72.0] {
        seat(to, vec3(x, FLOOR, 530.0), false, 6.0);
    }
    for wall in sides {
        let mut b = Brush { to: &mut *to, f: wall };
        b.cube(finish::ARC, vec3(0.0, FLOOR + 3.6, 0.05), vec3(18.0, 0.07, 0.04));
    }
    crate_(to, vec3(58.0, FLOOR, 537.6), vec3(1.2, 1.0, 1.2), finish::ENAMEL);
    hanging_lamp(to, finish::IVORY, vec3(64.0, FLOOR + 4.2, 531.0), s.roof, false, vec3(22.0, 24.0, 27.0));
    plaque(to, room, "AIRLOCK 2", -7.0, 4.9, 0.1);
}

// The inferno: a threshold of basalt and bones.

fn threshold(to: &mut Canvas, room: &Room<'_>, feet: Vec3) {
    let s = room.s;
    let mut trim = Trim::new(finish::BASALT, finish::BASALT, finish::BASALT, finish::SOOT);
    trim.beams = false;
    exhibits::shell(to, room, trim);
    landing_ring(to, feet);
    for (x, east) in [(56.0, 2.0), (72.0, -2.0)] {
        for (z, south) in [(673.0, 1.0), (687.0, -1.0)] {
            spire(to, vec3(x, FLOOR, z), 0.9, s.roof);
            fire_pot(to, vec3(x + east, FLOOR, z + south));
        }
    }
    ribs(to, vec3(64.0, FLOOR, 685.0), vec3(1.0, 0.0, 0.0), 3.4, 5.4);
    skulls(to, vec3(54.0, FLOOR, 680.0), 9);
    skulls(to, vec3(74.0, FLOOR, 681.0), 7);
    plaque(to, room, "ABANDON ALL HOPE", 0.0, 6.6, 0.11);
}

// The reservoir's arena has a machine room in place of its entrance.

pub fn side_pump(to: &mut Canvas, room: &Room<'_>) {
    let s = room.s;
    exhibits::shell(to, room, Trim::new(finish::BASIN_TILE, finish::PANEL, finish::GUNMETAL, finish::COPPER));
    to.still();
    settling_tanks(to, room, s.floor());
    plaque(to, room, "SIDE PUMP", 0.0, s.roof - 1.0, 0.10);
}

/// Builds the first room of a level that has one of its own. `feet` is where the player arrives.
pub fn build(to: &mut Canvas, room: &Room<'_>, feet: Vec3) {
    match room.s.level {
        stage::FOUNDRY => cellar(to, room, feet),
        stage::TEMPLE => antechamber(to, room, feet),
        stage::GLACIER => landing(to, room, feet),
        stage::ORBITAL => airlock(to, room, feet),
        _ => threshold(to, room, feet),
    }
}
