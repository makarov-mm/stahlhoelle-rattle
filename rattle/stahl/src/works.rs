//! Two halls with machinery that the player works: the foundry's casting floor and the pump hall
//! of the reservoir.

use crate::canvas::{Brush, Canvas, Casting, Frame, Pool, Pump, finish, motion};
use crate::geometry::{Obstacle, Rect, Vec3, vec3};
use crate::kit::{SIDES, hanging_lamp, railing, steps};
use crate::rift;
use crate::room::Room;
use crate::shell::{SOUTH, Trim, enclosure, floor_around, shell, wall_frame, water_surface};

/// The hall with the casting bed, on the far side of its door. X points from the portal to the bed,
/// and Z away from the door.
struct Foundry {
    c: Vec3,
    hand: f32,
    side: f32,
    /// Half the hall's depth.
    half: f32,
}

const BED: f32 = 5.2; // Its middle along X.

impl Foundry {
    fn at(&self, x: f32, y: f32, z: f32) -> Vec3 {
        self.c.plus(x * self.hand, y, z * self.side)
    }

    /// Where the gallery crosses the bed.
    fn gallery(&self) -> f32 {
        self.half - 2.1
    }

    /// Where the metal comes down.
    fn spout(&self) -> f32 {
        -self.half + 2.7
    }
}

/// A raised gallery with stairs links the two banks of the bed.
fn service_gallery(to: &mut Canvas, f: &Foundry) {
    let z = f.gallery();
    for x in [0.0, 10.4] {
        steps(to, f.at(x, 0.0, z - 4.62), vec3(0.0, 0.0, f.side), 11, 2.1);
        to.solid(finish::WALKWAY, f.at(x, 2.05, z), vec3(2.1, 0.30, 2.2));
        to.solid(finish::RUST, f.at(x, 1.0, z + 0.72), vec3(0.54, 2.0, 0.48));
    }
    to.solid(finish::WALKWAY, f.at(BED, 2.05, z), vec3(8.3, 0.30, 2.2));
    railing(to, f.at(-0.95, 2.2, z + 1.0), f.at(11.35, 2.2, z + 1.0));
    railing(to, f.at(1.13, 2.2, z - 1.0), f.at(9.27, 2.2, z - 1.0));
}

/// The control, and the lip and the spout that tell what the dry bed is for.
fn pouring_gear(to: &mut Canvas, f: &Foundry, control: Vec3) {
    to.solid(finish::RUST, control.sub(vec3(0.0, 0.56, 0.0)), vec3(0.9, 1.48, 0.65));
    to.box_(finish::AMBER, control, vec3(0.74, 0.46, 0.72));
    let mut plate = Brush { to: &mut *to, f: Frame::facing(control, vec3(0.0, 0.0, 1.0)) };
    plate.text(finish::AMBER, "POUR", vec3(0.0, 0.52, 0.0), 0.07);
    for edge in [1.8, 8.6] {
        to.box_(finish::RUST, f.at(edge, 0.035, 0.0), vec3(0.16, 0.07, 2.0 * f.half - 0.65));
    }
    let bend = f.at(BED, 4.0, f.spout());
    to.tube(finish::GUNMETAL, f.at(BED, 4.0, -f.half + 0.5), bend, 0.58, 14);
    to.tube(finish::COPPER, bend, f.at(BED, 2.1, f.spout()), 0.52, 14);
}

/// The molten metal, which the game raises, and the barrier that then keeps people off the bed.
fn molten_metal(to: &mut Canvas, f: &Foundry, control: Vec3) {
    let still = vec3(0.0, 0.0, 0.0);
    let span = 2.0 * f.half - 0.55;
    to.group(motion::POUR_SURFACE, 0, still);
    to.box_(finish::LAVA, f.at(BED, -0.22, 0.0), vec3(6.8, 0.12, span));
    let mouth = f.at(BED, 2.1, f.spout());
    to.group(motion::POUR_STREAM, 0, mouth);
    to.tube(finish::LAVA, f.at(BED, 0.15, f.spout()), mouth, 0.31, 12);
    to.group(motion::POUR_BARRIER, 0, still);
    let reach = vec3(3.4, 0.0, span / 2.0);
    to.casting(&Casting {
        control,
        near_stair: f.at(0.0, 0.0, f.gallery() - 5.22),
        far_stair: f.at(10.4, 0.0, f.gallery() - 5.22),
        across: vec3(-f.hand, 0.0, 0.0),
        ascent: vec3(0.0, 0.0, f.side),
        channel: Obstacle { lo: f.at(BED, -0.5, 0.0).sub(reach), hi: f.at(BED, 0.4, 0.0).add(reach) },
    });
    to.solid(finish::STRIPE, f.at(BED, -1.05, 0.0), vec3(0.36, 2.0, span));
    to.still();
}

/// The foundry's last room: the portal beside a bed for molten iron. The metal comes in when the
/// player opens the ladle.
pub fn casting_floor(to: &mut Canvas, room: &Room<'_>) {
    let (s, c) = (room.s, room.s.floor());
    let door = &room.doors[0];
    let f = Foundry {
        c,
        hand: if door.x > c.x { -1.0 } else { 1.0 },
        side: if door.z > c.z { -1.0 } else { 1.0 },
        half: (s.outline.z1 - s.outline.z0) * 0.5,
    };
    shell(to, room, &Trim::new(finish::COBBLE, finish::BRICK, finish::RUST, finish::COPPER));
    rift::gateway(to, s.level, c.plus(0.0, rift::HEIGHT, 0.0));
    service_gallery(to, &f);
    let control = f.at(10.4, 1.3, -2.8);
    pouring_gear(to, &f, control);
    hanging_lamp(to, finish::AMBER, f.at(BED, 4.5, 0.0), s.roof, true, vec3(46.0, 23.0, 9.0));
    molten_metal(to, &f, control);
}

/// Broad treads at both ends of the race, and stairs from both banks up to the bridge.
fn pump_stairs(to: &mut Canvas, c: Vec3, bridge: f32, end: f32) {
    let step = vec3(18.0, 1.22, 0.18);
    to.solid(finish::BASIN_TILE, c.plus(0.0, -0.61, end * 2.59), step);
    for i in 0..6 {
        let height = (i + 1) as f32 * 0.2;
        let tread = c.plus(end * (5.7 + i as f32 * 0.6), -1.2 + height * 0.5, 0.0);
        to.solid(finish::WALKWAY, tread, vec3(0.61, height, 4.96));
    }
    steps(to, c.plus(bridge, 0.0, end * 6.38), vec3(0.0, 0.0, -end), 9, 2.4);
    for i in 0..2 {
        let z = end * (5.5 + i as f32 * 0.65);
        let pipe = if i != 0 { finish::COPPER } else { finish::GUNMETAL };
        to.tube(pipe, c.plus(-8.0, 1.35, z), c.plus(-4.0, 1.35, z), 0.22, 12);
        to.block(c.plus(-8.2, 0.0, z - 0.21), c.plus(-3.8, 1.56, z + 0.21));
        for x in [-8.0, -4.0] {
            to.tube(finish::IRON, c.plus(x, 0.0, z), c.plus(x, 1.35, z), 0.19, 10);
        }
    }
}

/// The bridge across the race.
fn pump_bridge(to: &mut Canvas, c: Vec3, bridge: f32) {
    to.solid(finish::WALKWAY, c.plus(bridge, 1.65, 0.0), vec3(2.4, 0.30, 7.0));
    for edge in [-1.12, 1.12] {
        let x = bridge + edge;
        railing(to, c.plus(x, 1.8, -3.3), c.plus(x, 1.8, 3.3));
        for end in [-3.25, 3.25] {
            to.solid(finish::IRON, c.plus(x, 0.8, end), vec3(0.20, 1.6, 0.2));
        }
    }
}

/// A cabinet on the dry bank leaves space to pass on either side.
fn switchgear(to: &mut Canvas, c: Vec3) {
    to.solid(finish::GUNMETAL, c.plus(6.0, 1.12, 5.0), vec3(1.8, 2.24, 1.5));
    to.box_(finish::IRON, c.plus(6.0, 2.27, 5.0), vec3(1.88, 0.08, 1.58));
    to.box_(finish::PANEL, c.plus(6.0, 1.16, 5.77), vec3(1.54, 1.82, 0.05));
    to.box_(finish::JADE, c.plus(6.51, 1.78, 5.81), vec3(0.14, 0.13, 0.04));
}

/// The water, which the game lowers together with the gate in it. In a deathmatch, it stays, and
/// there is no gate.
fn race_water(to: &mut Canvas, race: Rect, c: Vec3, bridge: f32, arena: bool) {
    let still = vec3(0.0, 0.0, 0.0);
    let surface = c.plus(0.0, -0.35, 0.0);
    to.water(Pool { centre: surface, x: 9.0, z: 2.5 });
    to.group(if arena { motion::FIXED } else { motion::PUMP_WATER }, 0, still);
    water_surface(to, race, surface.y);
    if !arena {
        to.group(motion::PUMP_GATE, 0, still);
        to.gate = Some(to.barrier());
        to.solid(finish::STRIPE, c.plus(bridge, 0.12, 0.0), vec3(0.30, 2.64, 5.0));
    }
    to.still();
}

/// Two dry banks with a race between them and a bridge above it. `hand` is the bridge's side.
pub fn pump_hall(to: &mut Canvas, room: &Room<'_>, hand: f32, arena: bool) {
    let (s, c) = (room.s, room.s.floor());
    let bridge = hand * 1.8;
    let race = Rect { x0: c.x - 9.0, x1: c.x + 9.0, z0: c.z - 2.5, z1: c.z + 2.5 };
    enclosure(to, room, &Trim::new(finish::BASIN_TILE, finish::PANEL, finish::GUNMETAL, finish::COPPER));
    floor_around(to, room, finish::BASIN_TILE, race);
    to.solid(finish::BASIN_TILE, c.plus(0.0, -1.34, 0.0), vec3(18.0, 0.28, 5.0));
    for end in SIDES {
        pump_stairs(to, c, bridge, end);
    }
    pump_bridge(to, c, bridge);
    if arena {
        switchgear(to, c);
    }
    let control = c.plus(-7.0, 1.25, -3.2);
    to.solid(finish::IRON, control.sub(vec3(0.0, 0.55, 0.0)), vec3(0.95, 1.4, 0.56));
    to.box_(finish::JADE, control, vec3(0.72, 0.42, 0.63));
    to.plaque("PUMP HALL".as_bytes(), &wall_frame(s, SOUTH), s.roof - 1.0, 0.095);
    hanging_lamp(to, finish::JADE, c.plus(bridge, 5.0, 0.0), s.roof, true, vec3(21.0, 35.0, 28.0));
    hanging_lamp(to, finish::AMBER, c.plus(-7.0, 4.5, -4.0), s.roof, false, vec3(32.0, 18.0, 8.0));
    to.pump(&Pump {
        centre: c,
        control,
        overlook: c.plus(bridge, 1.8, 0.0),
        lower_cache: c.plus(-hand * 3.5, -1.2, 0.0),
        landings: [c.plus(bridge, 0.0, 6.8), c.plus(bridge, 0.0, -6.8)],
        exits: [c.plus(-9.0, 0.0, 0.0), c.plus(9.0, 0.0, 0.0)],
    });
    race_water(to, race, c, bridge, arena);
}
