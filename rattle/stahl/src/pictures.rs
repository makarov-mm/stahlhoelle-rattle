//! Hangs a picture in each ordinary room. The game has one for each level.

use crate::geometry::{DOOR_HALF_WIDTH, Vec3, Wall, hypot, low, magnitude, vec3};
use crate::room::Room;

/// The first rooms, whose walls stay as they are.
pub const BARE_ROOMS: usize = 52;

pub struct Picture {
    pub room: usize,
    pub at: Vec3,
    pub normal: Vec3,
}

/// Whether a place on a wall has some space between it and all doors.
fn clear_of_doors(room: &Room<'_>, wall: &Wall, along: f32, at: Vec3) -> bool {
    for door in &room.doors {
        if magnitude(door.base - room.s.base) > 3.5 {
            continue;
        }
        let (across, middle) = if wall.along_x { (door.z, door.x) } else { (door.x, door.z) };
        if door.along_x == wall.along_x && magnitude(across - wall.plane) < 0.45 {
            if magnitude(middle - along) < DOOR_HALF_WIDTH + 2.15 {
                return false;
            }
        } else if hypot(at.x - door.x, at.z - door.z) < DOOR_HALF_WIDTH + 1.85 {
            return false;
        }
    }
    true
}

/// The best place on a room's walls. A wall along Z is better than one along X, and the wall
/// opposite the room's bay is best.
pub fn hang(room: &Room<'_>) -> Option<Picture> {
    let (s, bay) = (room.s, room.s.bay);
    if s.stairwell || room.id < BARE_ROOMS {
        return None;
    }
    let side = if s.compound() && bay.x1 == s.outline.x1 { -1.0 } else { 1.0 };
    let outline = if s.merged() { bay } else { s.outline };
    let plane = if side > 0.0 { outline.x0 } else { outline.x1 };
    let (y, z) = if s.compound() {
        (s.roof - 1.3, bay.centre().z)
    } else {
        (low(s.base + 3.4, s.roof - 1.3), s.centre().z + 8.0)
    };
    let mut best = None;
    let mut rank = 4;
    for wall in s.perimeter() {
        if wall.hi - wall.lo < 4.4 {
            continue;
        }
        let middle = (wall.lo + wall.hi) * 0.5;
        let places = [if wall.along_x { middle } else { z }, middle, wall.lo + 2.5, wall.hi - 2.5];
        for i in 0..places.len() {
            let along = places[i];
            if along < wall.lo + 2.2 || along > wall.hi - 2.2 {
                continue;
            }
            let face = wall.plane + 0.30 * wall.inward;
            let at = if wall.along_x { vec3(along, y, face) } else { vec3(face, y, along) };
            if !clear_of_doors(room, &wall, along, at) {
                continue;
            }
            let here = if wall.along_x {
                3
            } else if wall.inward != side {
                2
            } else if magnitude(wall.plane - plane) < 0.05 && i == 0 {
                0
            } else {
                1
            };
            if here < rank {
                rank = here;
                best = Some(Picture { room: room.id, at, normal: wall.normal() });
            }
        }
    }
    best
}
