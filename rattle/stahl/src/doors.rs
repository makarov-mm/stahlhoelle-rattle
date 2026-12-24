//! The doors between rooms.

use crate::canvas::{Canvas, finish, motion};
use crate::geometry::{DOOR_HALF_WIDTH, DOOR_HEIGHT, Door, FLOOR, Sector, Vec3, WALL, vec3};
use crate::kit::SIDES;

/// A place in a doorway: across the wall, up from the campaign's floor, and along the wall.
struct Doorway {
    origin: Vec3,
    along_x: bool,
}

impl Doorway {
    fn normal(&self) -> Vec3 {
        if self.along_x { vec3(0.0, 0.0, 1.0) } else { vec3(1.0, 0.0, 0.0) }
    }

    fn size(&self, across: f32, height: f32, along: f32) -> Vec3 {
        if self.along_x { vec3(along, height, across) } else { vec3(across, height, along) }
    }

    fn at(&self, across: f32, y: f32, along: f32) -> Vec3 {
        self.origin.add(self.size(across, y, along))
    }
}

fn frame(to: &mut Canvas, sectors: &[Sector], door: &Door, w: &Doorway) {
    // The sill stands a few millimetres proud of both floors.
    to.solid(finish::WALKWAY, w.at(0.0, FLOOR - 0.084, 0.0), w.size(1.15, 0.18, DOOR_HALF_WIDTH * 2.0));
    let beyond = sectors[door.a].centre().sub(w.origin).dot(w.normal()) > 0.0;
    for side in SIDES {
        let face = side * 0.36;
        for edge in SIDES {
            let jamb = edge * (DOOR_HALF_WIDTH + 0.13);
            to.solid(finish::IRON, w.at(face, 2.97, jamb), w.size(0.25, 3.56, 0.23));
            to.box_(finish::COPPER, w.at(face + side * 0.13, 2.96, jamb), w.size(0.055, 3.35, 0.067));
        }
        to.box_(finish::IRON, w.at(face, 4.88, 0.0), w.size(0.42, 0.35, 4.42));
        to.box_(finish::BLACK, w.at(face, 3.05, -2.45), w.size(0.20, 1.16, 0.42));
        to.box_(finish::INTERLOCK, w.at(face + side * 0.13, 3.05, -2.45), w.size(0.075, 0.78, 0.22));
        // Each face has the name of the room behind the door.
        let behind = if beyond == (side > 0.0) { door.b } else { door.a };
        let sign = w.at(side * (WALL + 0.02), 5.42, 0.0);
        to.name_label(finish::MARK, behind, sign, w.normal().scale(side), 0.05);
    }
}

/// The panel that slides up.
fn panel(to: &mut Canvas, w: &Doorway) {
    let size = w.size(0.42, DOOR_HEIGHT, DOOR_HALF_WIDTH * 2.0);
    to.solid(finish::GUNMETAL, w.at(0.0, FLOOR + DOOR_HEIGHT * 0.5, 0.0), size);
    for side in SIDES {
        let face = side * 0.224;
        for e in SIDES {
            to.box_(finish::IRON, w.at(face, 3.08, e * 0.91), w.size(0.075, 2.95, 1.63));
            let (top, foot) = (w.at(face + side * 0.055, 3.99, e * 1.66), w.at(face + side * 0.055, 3.30, e * 0.36));
            to.tube(finish::COPPER, top, foot, 0.052, 6);
            for j in 0..3 {
                let slot = w.at(face + side * 0.064, 2.24 + j as f32 * 0.16, e * 0.96);
                to.box_(finish::BLACK, slot, w.size(0.026, 0.047, 1.13));
            }
        }
        to.box_(finish::STRIPE, w.at(face + side * 0.04, 1.36, 0.0), w.size(0.05, 0.23, 3.72));
    }
}

/// The frame, the signs and the panel of a door.
pub fn build(to: &mut Canvas, sectors: &[Sector], id: usize, door: &Door, visible: bool) {
    let w = Doorway { origin: vec3(door.x, door.base - FLOOR, door.z), along_x: door.along_x };
    to.enter(door.a, visible);
    to.share(door.b, motion::FIXED, id as u32, vec3(0.0, 0.0, 0.0));
    frame(to, sectors, door, &w);
    to.share(door.b, motion::DOOR, id as u32, vec3(0.0, 0.0, 0.0));
    to.door(id);
    panel(to, &w);
    to.still();
}

/// Closes a door for good.
pub fn seal(to: &mut Canvas, door: &Door) {
    let at = vec3(door.x, door.base, door.z);
    let half = if door.along_x { vec3(3.0, 0.0, 0.24) } else { vec3(0.24, 0.0, 3.0) };
    to.block(at.sub(half), at.add(half).plus(0.0, DOOR_HEIGHT, 0.0));
}
