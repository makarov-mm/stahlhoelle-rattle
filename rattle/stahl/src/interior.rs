//! Finds places for a room's furniture.

use crate::architecture::{cornice, slope, trench, vault};
use crate::authored;
use crate::canvas::{Brush, Canvas, Frame};
use crate::chamber;
use crate::furniture::{Choice, Piece, hall_kit, hall_wall, incubator_bay, install, island, service, wall_piece};
use crate::geometry::{DOOR_HALF_WIDTH, STOREY, Vec3, Wall, insert, low, magnitude, vec3};
use crate::kit::{hanging_lamp, spike_rotor};
use crate::model::{chamber as style, masonry, stage};
use crate::pod::MOST_PODS;
use crate::random::Random;
use crate::room::Room;
use crate::shell::{EAST, WEST, face, wall_frame};
use crate::stairwell;

/// The places in a room that have to stay free.
pub struct Claims {
    pub supplies: Vec<Vec3>,
    /// Both ends of each patrol's way.
    pub patrols: Vec<(Vec3, Vec3)>,
}

/// Whether nothing stands in the strip in front of a frame.
fn available(to: &Canvas, room: &Room<'_>, f: &Frame, reserved: &[Vec3]) -> bool {
    let middle = f.point(vec3(0.0, 0.0, 1.52));
    let half = f.size(vec3(3.2, 0.0, 1.49));
    let (lo, hi) = (middle.sub(half), middle.add(half));
    let floor = f.origin.y;
    for it in to.here() {
        if it.lo.y < floor + 2.85
            && it.hi.y > floor + 0.15
            && it.hi.x > lo.x
            && it.lo.x < hi.x
            && it.hi.z > lo.z
            && it.lo.z < hi.z
        {
            return false;
        }
    }
    if let Some(pool) = to.pool {
        let c = pool.centre;
        if c.x + pool.x + 0.4 > lo.x
            && c.x - pool.x - 0.4 < hi.x
            && c.z + pool.z + 0.4 > lo.z
            && c.z - pool.z - 0.4 < hi.z
        {
            return false;
        }
    }
    let overlaps = |x: f32, z: f32, margin: f32| {
        x + margin > lo.x && x - margin < hi.x && z + margin > lo.z && z - margin < hi.z
    };
    for door in &room.doors {
        if overlaps(door.x, door.z, DOOR_HALF_WIDTH + 1.3) {
            return false;
        }
    }
    for p in reserved {
        if p.y < floor + 2.85 && overlaps(p.x, p.z, 1.15) {
            return false;
        }
    }
    true
}

/// The places in a room that furniture has to leave free.
fn reserve(to: &Canvas, room: &Room<'_>, claims: &Claims) -> Vec<Vec3> {
    let s = room.s;
    let mut places = Vec::new();
    if s.compound() {
        let join = s.join();
        let (across, along) = if join.along_x {
            (vec3(0.0, 0.0, 1.0), vec3(5.0, 0.0, 0.0))
        } else {
            (vec3(1.0, 0.0, 0.0), vec3(0.0, 0.0, 5.0))
        };
        for offset in [-1.0, 1.0] {
            let crossing = join.middle().add(across.scale(offset)).plus(0.0, s.base, 0.0);
            places.push(crossing);
            if s.merged() {
                places.push(crossing.add(along));
                places.push(crossing.sub(along));
            }
        }
    }
    places.extend_from_slice(&claims.supplies);
    for patrol in &claims.patrols {
        let (post, beat) = *patrol;
        places.push(post);
        places.push(beat);
        if s.plots > 1 {
            places.push(post.add(beat).scale(0.5));
        }
    }
    for prop in to.loose() {
        if s.contains(prop.base.x, prop.base.z, 0.0) {
            places.push(prop.base);
        }
    }
    if room.s.style == style::FERRY || room.s.style == style::LOFT {
        for dx in [-8.0, -4.0, 0.0, 4.0, 8.0] {
            places.push(s.floor().plus(dx, 0.0, -6.0));
        }
    }
    places
}

/// Three pieces on each plot of a hall. They face the aisle in the middle.
fn furnish_plots(to: &mut Canvas, room: &Room<'_>, reserved: &mut Vec<Vec3>, random: &mut Random) {
    let s = room.s;
    trench(to, room);
    let mut kit = hall_kit(s.level);
    random.shuffle(&mut kit);
    for i in 0..s.plots {
        let plot = s.hall_plots[i];
        vault(to, room, plot);
        let centre = plot.centre().plus(0.0, s.base, 0.0);
        let (dx, dz) = ((plot.x1 - plot.x0) * 0.22, (plot.z1 - plot.z0) * 0.24);
        let corners = [(dx, dz), (-dx, dz), (dx, -dz), (-dx, -dz)];
        let sides = [(dx, 0.0), (-dx, 0.0), (0.0, dz), (0.0, -dz)];
        let start = random.draw(4);
        let mut placed = 0;
        for j in 0..8 {
            let (x, z) = if j < 4 { corners[(start + j) % 4] } else { sides[(start + j) % 4] };
            let normal = if magnitude(z) > 0.1 {
                vec3(0.0, 0.0, if z > 0.0 { -1.0 } else { 1.0 })
            } else {
                vec3(if x > 0.0 { -1.0 } else { 1.0 }, 0.0, 0.0)
            };
            let focus = centre.plus(x, 0.0, z);
            let f = Frame::facing(focus.sub(normal.scale(1.5)), normal);
            if !available(to, room, &f, reserved) {
                continue;
            }
            if placed == 1 {
                spike_rotor(to, focus, masonry(s.level));
            } else {
                let (piece, variant) = if placed == 0 { kit[i] } else { kit[(s.plots + i + 1) % kit.len()] };
                install(&mut Brush { to: &mut *to, f }, room, piece, variant);
            }
            reserved.push(focus);
            if placed == 0 {
                let lamp = vec3(focus.x, s.roof - 1.15, focus.z);
                hanging_lamp(to, room.p.lamp, lamp, s.roof, normal.z != 0.0, room.p.light.scale(0.68));
            }
            placed += 1;
            if placed == 3 {
                break;
            }
        }
    }
}

/// Places for furniture between two doors, at least 6.8 m wide.
fn split(wall: &Wall, base: f32, from: f32, end: f32, random: &mut Random, places: &mut Vec<Frame>) {
    let span = end - from;
    if span < 6.8 {
        return;
    }
    let count = 1 + ((span - 6.8) / 10.0) as i32;
    let step = span / count as f32;
    for i in 0..count {
        let jitter = (random.metres(101) / 100.0 - 0.5) * low(2.5, step - 6.8);
        let along = from + (i as f32 + 0.5) * step + jitter;
        let mut f = face(wall, base);
        if wall.along_x {
            f.origin.x = along;
        } else {
            f.origin.z = along;
        }
        places.push(f);
    }
}

/// Finishes the walls and finds places along them.
fn line_walls(to: &mut Canvas, room: &Room<'_>, random: &mut Random) -> Vec<Frame> {
    let s = room.s;
    let mut places = Vec::new();
    for wall in s.perimeter() {
        let f = face(&wall, s.base);
        let length = wall.hi - wall.lo;
        slope(to, room, &f, length);
        if length > 1.0 {
            cornice(to, f, length - 0.55, s.roof - s.base - 0.86, s.level);
        }
        let mut doors = Vec::new();
        for door in &room.doors {
            if let Some(along) = wall.door(door) {
                if along >= wall.lo && along <= wall.hi {
                    insert(&mut doors, along);
                }
            }
        }
        let mut from = wall.lo + 0.6;
        for door in &doors {
            split(&wall, s.base, from, *door - DOOR_HALF_WIDTH - 1.45, random, &mut places);
            from = *door + DOOR_HALF_WIDTH + 1.45;
        }
        split(&wall, s.base, from, wall.hi - 0.6, random, &mut places);
    }
    places
}

/// The places in the side bay come first, before the room is full.
fn bay_first(room: &Room<'_>, places: &[Frame]) -> Vec<Frame> {
    let hall = room.s.hall();
    let (mut bay, mut others) = (Vec::new(), Vec::new());
    for f in places {
        let inside = f.point(vec3(0.0, 0.0, 1.5));
        if hall.contains(inside.x, inside.z, 0.0) {
            others.push(*f);
        } else {
            bay.push(*f);
        }
    }
    bay.extend_from_slice(&others);
    bay
}

/// Which piece goes to a place along a wall of a room with one plot.
fn wall_choice(level: usize, kind: u32, variant: usize, placed: usize) -> Choice {
    let fitting = match kind {
        style::WORKSHOP => Some(0),
        style::STACKS => Some(2),
        style::MACHINERY | style::TANKS => Some(3),
        _ => None,
    };
    // Every third piece fits the room's use.
    let variant = match fitting {
        Some(number) if placed % 3 == 0 => number,
        _ => variant,
    };
    if level == stage::ARCHIVE && variant % 4 == 3 { (Piece::Temple, 2) } else { (wall_piece(level), variant) }
}

/// The first piece on the floor of a workshop or a store room.
fn first_island(level: usize, kind: u32) -> Option<Choice> {
    if level != stage::BASE && level != stage::FOUNDRY && level != stage::RESERVOIR {
        return None;
    }
    match kind {
        style::WORKSHOP => Some((Piece::Hoist, 0)),
        style::STACKS if level == stage::FOUNDRY => Some((Piece::Foundry, 1)),
        style::STACKS => Some((Piece::Service, 2)),
        _ => None,
    }
}

/// A strip of light over every third piece.
fn spotlight(b: &mut Brush<'_>, room: &Room<'_>, y: f32) {
    let p = room.p;
    b.cube(p.trim, vec3(0.0, y, 0.32), vec3(3.3, 0.16, 0.64));
    b.cube(p.lamp, vec3(0.0, y - 0.09, 0.41), vec3(2.85, 0.04, 0.24));
    b.light(vec3(0.0, y - 0.3, 1.08), p.light.scale(0.56), 0.48);
}

fn furnish_walls(
    to: &mut Canvas,
    room: &Room<'_>,
    kind: u32,
    places: &[Frame],
    reserved: &[Vec3],
    limit: usize,
    sequence: usize,
) {
    let s = room.s;
    let hall = s.plots > 1;
    let mut groups = [0; 5];
    let mut placed = 0;
    for f in places {
        if !available(to, room, f, reserved) {
            continue;
        }
        if hall {
            let inside = f.point(vec3(0.0, 0.0, 1.5));
            let mut plot = 0;
            while plot < s.plots && !s.hall_plots[plot].contains(inside.x, inside.z, 0.0) {
                plot += 1;
            }
            if plot == s.plots || groups[plot] >= 4 {
                continue;
            }
            groups[plot] += 1;
        }
        let variant = sequence + placed;
        let landing = f.point(vec3(0.0, 0.0, 3.35));
        let incubator = kind != style::PORTAL
            && to.pods.len() < MOST_PODS
            && s.roof - s.base >= 4.2
            && placed == 1
            && (room.id + s.level) % 2 == 0
            && s.contains(landing.x, landing.z, -0.85);
        let mut b = Brush { to: &mut *to, f: *f };
        if incubator {
            incubator_bay(&mut b, s.roof, (room.id + variant) % 2 == 0);
        } else if hall && placed % 3 == 1 {
            install(&mut b, room, wall_piece(s.level), variant % 2);
        } else if hall {
            hall_wall(&mut b, room, variant);
        } else {
            let (piece, variant) = wall_choice(s.level, kind, variant, placed);
            install(&mut b, room, piece, variant);
        }
        if placed % 3 == 0 {
            spotlight(&mut b, room, low(4.6, s.roof - s.base - 0.55));
        }
        placed += 1;
        if placed >= limit {
            return;
        }
    }
}

/// Freestanding work areas that break up a wide floor. The centre line stays free for combat.
fn furnish_floor(
    to: &mut Canvas,
    room: &Room<'_>,
    kind: u32,
    reserved: &mut Vec<Vec3>,
    sequence: usize,
    random: &mut Random,
) {
    let (s, core) = (room.s, room.s.hall());
    let (w, d) = (core.x1 - core.x0, core.z1 - core.z0);
    let mut stations = Vec::new();
    for i in 0..8 {
        let x = core.x0 + w * (0.18 + 0.21 * (i % 4) as f32);
        let z = core.z0 + d * if i < 4 { 0.33 } else { 0.69 };
        stations.push(vec3(x, s.base, z));
    }
    random.shuffle(&mut stations);
    let most = if w * d > 850.0 { 4 } else { 3 };
    let mut islands = 0;
    for centre in stations {
        let normal = if random.draw(2) != 0 { vec3(0.0, 0.0, 1.0) } else { vec3(1.0, 0.0, 0.0) };
        let f = Frame::facing(centre.sub(normal.scale(1.5)), normal);
        if !core.contains(centre.x, centre.z, -4.0) || !available(to, room, &f, reserved) {
            continue;
        }
        if kind == style::MACHINERY && islands == 1 {
            spike_rotor(to, centre, masonry(s.level));
        } else {
            let first = if islands == 0 { first_island(s.level, kind) } else { None };
            let (piece, variant) = match first {
                Some(choice) => choice,
                None => island(s.level, sequence + islands),
            };
            install(&mut Brush { to: &mut *to, f }, room, piece, variant);
        }
        reserved.push(centre);
        islands += 1;
        if islands == most {
            break;
        }
    }
}

fn furnish(to: &mut Canvas, room: &Room<'_>, seed: u32, arrival: Vec3, claims: &Claims) {
    let (s, kind) = (room.s, room.s.style);
    let salt = 0x9e37_79b9u32.wrapping_mul(room.id as u32 + 1);
    let mut random = Random::new(seed ^ salt);
    let mut reserved = reserve(to, room, claims);
    let hall = s.plots > 1;
    let core = s.hall();
    if hall {
        furnish_plots(to, room, &mut reserved, &mut random);
    } else if kind != style::PORTAL && core.x1 - core.x0 >= 21.0 && core.z1 - core.z0 >= 15.0 {
        vault(to, room, core);
    }
    let mut places = line_walls(to, room, &mut random);
    // Small bays get the same chance as long walls.
    random.shuffle(&mut places);
    let fewest = if s.compound() { 9 } else { 7 };
    let limit = fewest + 4 * (s.plots - 1) + random.draw(3);
    let sequence = random.draw(12) + kind as usize;
    if s.compound() {
        places = bay_first(room, &places);
    }
    furnish_walls(to, room, kind, &places, &reserved, limit, sequence);
    if kind != style::PORTAL && !hall {
        reserved.push(arrival);
        furnish_floor(to, room, kind, &mut reserved, sequence, &mut random);
    }
}

/// Equips the outer walls of both storeys. The stairs and their approaches stay free.
fn furnish_stairs(to: &mut Canvas, room: &Room<'_>, seed: u32) {
    let s = room.s;
    let mut variant = seed.wrapping_add(room.id as u32);
    for y in [s.base, s.base + STOREY] {
        for side in [WEST, EAST] {
            let wall = wall_frame(s, side);
            if magnitude(wall.origin.x - s.centre().x) < 12.0 {
                continue;
            }
            let first = if variant & 1 != 0 { 6.7 } else { -6.7 };
            for z in [first, -first] {
                let f = wall.moved(vec3(z, y, 0.0));
                if !available(to, room, &f, &[]) {
                    continue;
                }
                let mut b = Brush { to: &mut *to, f };
                service(&mut b, variant as usize);
                spotlight(&mut b, room, 3.35);
                break;
            }
            variant = variant.wrapping_add(1);
        }
    }
}

/// Builds and furnishes a room. `arrival` is where the player comes to its level.
pub fn build(to: &mut Canvas, room: &Room<'_>, seed: u32, arrival: Vec3, claims: &Claims) {
    let s = room.s;
    if s.stairwell {
        stairwell::build(to, room);
        furnish_stairs(to, room, seed);
        return;
    }
    chamber::build(to, room);
    let grand = s.style == style::ARENA || s.style == style::PORTAL || s.style == style::MACHINERY;
    if grand && !room.entrance() && s.plots == 1 {
        to.still();
        authored::dress(to, room);
    }
    to.still();
    furnish(to, room, seed, arrival, claims);
}
