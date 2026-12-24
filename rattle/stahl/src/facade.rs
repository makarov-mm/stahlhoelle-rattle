//! Wall reliefs, ceiling beams and floor insets. They have no obstacles. Coordinates are local to a
//! frame on the finished floor, wall or ceiling.

use crate::canvas::{Brush, Canvas, Frame, finish, motion};
use crate::geometry::{DOOR_HALF_WIDTH, Rect, Sector, TAU, Vec3, WALL, Wall, cos, low, magnitude, sin, vec3};
use crate::kit::SIDES;
use crate::model::{masonry, stage};
use crate::room::Room;

const BAY_WIDTH: f32 = 6.0;
const JAMB_MARGIN: f32 = 1.1;

/// The light of each level's reliefs.
const ACCENTS: [Vec3; 9] = [
    vec3(8.0, 4.1, 1.7),
    vec3(15.0, 3.4, 0.6),
    vec3(11.0, 6.4, 2.4),
    vec3(2.1, 6.7, 11.0),
    vec3(2.9, 5.3, 10.0),
    vec3(14.0, 2.1, 0.52),
    vec3(1.8, 7.3, 6.8),
    vec3(10.0, 4.8, 1.9),
    vec3(6.1, 2.5, 10.0),
];

fn duct(b: &mut Brush<'_>, h: f32, wet: bool, variant: usize) {
    let pipe = if wet { finish::COPPER } else { finish::IRON };
    b.cube(finish::GUNMETAL, vec3(0.0, 1.02, 0.036), vec3(5.8, 2.04, 0.08));
    for y in [0.18, 1.96] {
        b.cube(finish::IRON, vec3(0.0, y, 0.09), vec3(5.84, 0.085, 0.085));
    }
    for x in SIDES {
        b.cube(finish::BLACK, vec3(x * 2.62, h / 2.0, 0.064), vec3(0.38, h, 0.14));
        b.cube(finish::IRON, vec3(x * 2.62, h / 2.0, 0.15), vec3(0.16, h, 0.06));
        for y in [1.87, h - 0.66] {
            b.cube(finish::STRIPE, vec3(x * 2.62, y, 0.18), vec3(0.41, 0.25, 0.06));
        }
    }
    let y = h - 0.63;
    b.rod(pipe, vec3(-2.94, y, 0.38), vec3(2.94, y, 0.38), 0.27, 14);
    for x in [-2.6, -1.2, 1.2, 2.6] {
        b.rod(finish::GUNMETAL, vec3(x - 0.074, y, 0.38), vec3(x + 0.074, y, 0.38), 0.325, 14);
    }
    if wet {
        b.cube(finish::BLACK, vec3(0.0, 2.03, 0.085), vec3(4.56, 3.69, 0.06));
        for j in -4..5 {
            let j = j as f32;
            let x = 0.46 * j;
            b.cube(finish::TILE, vec3(x, 2.0, 0.135), vec3(0.39, 3.52, 0.062));
            b.cube(finish::JADE, vec3(x, 2.9 + 0.07 * j, 0.18), vec3(0.035, 1.18, 0.024));
        }
        b.ring(finish::IRON, vec3(0.0, 2.1, 0.22), 1.58, 0.23, 48);
        b.ring(finish::COPPER, vec3(0.0, 2.1, 0.224), 1.46, 0.04, 48);
        return;
    }
    for i in 0..7 {
        b.cube(finish::BLACK, vec3(0.0, 0.48 + i as f32 * 0.18, 0.09), vec3(3.75, 0.085, 0.075));
    }
    if variant % 2 == 0 {
        b.cube(finish::BLACK, vec3(0.0, y - 0.59, 0.25), vec3(3.1, 0.41, 0.5));
        b.cube(finish::IVORY, vec3(0.0, y - 0.65, 0.505), vec3(2.8, 0.095, 0.04));
    }
}

fn furnace(b: &mut Brush<'_>, h: f32, variant: usize) {
    b.cube(finish::SOOT, vec3(0.0, h * 0.5, 0.03), vec3(5.72, h, 0.07));
    for side in SIDES {
        let x = side * 2.57;
        b.cube(finish::RUST, vec3(x, h * 0.5, 0.085), vec3(0.46, h, 0.18));
        for j in 0..5 {
            b.cube(finish::GUNMETAL, vec3(x, 0.35 + j as f32 * 0.9, 0.18), vec3(0.52, 0.14, 0.08));
        }
    }
    let glow = if variant % 3 != 0 { finish::LAVA } else { finish::RUST };
    b.cube(finish::BLACK, vec3(0.0, 2.46, 0.082), vec3(4.18, 3.7, 0.11));
    b.cube(glow, vec3(0.0, 2.5, 0.15), vec3(3.73, 3.22, 0.04));
    for j in -5..6 {
        b.cube(finish::GUNMETAL, vec3(j as f32 * 0.35, 2.47, 0.185), vec3(0.235, 3.37, 0.095));
    }
    for y in [1.04, 2.6, 4.0] {
        b.cube(finish::RUST, vec3(0.0, y, 0.23), vec3(4.12, 0.21, 0.065));
    }
    b.cube(finish::BLACK, vec3(0.0, h - 0.15, 0.43), vec3(5.8, 0.28, 0.9));
}

fn colonnade(b: &mut Brush<'_>, h: f32, variant: usize) {
    for side in SIDES {
        let x = side * 2.42;
        b.cube(finish::MARBLE, vec3(x, h * 0.5, 0.07), vec3(0.74, h, 0.16));
        for i in -2..3 {
            let at = x + i as f32 * 0.136;
            b.rod(finish::SANDSTONE, vec3(at, 0.47, 0.153), vec3(at, h - 0.51, 0.153), 0.068, 10);
        }
        for y in [0.27, h - 0.32] {
            b.cube(finish::MARBLE, vec3(x, y, 0.13), vec3(1.08, 0.44, 0.28));
            b.cube(finish::GOLD, vec3(x, y + 0.14, 0.27), vec3(1.11, 0.069, 0.08));
        }
    }
    b.cube(finish::MOSSY, vec3(0.0, 2.26, 0.026), vec3(3.88, 4.52, 0.06));
    b.cube(finish::GOLD, vec3(0.0, h - 0.19, 0.29), vec3(5.91, 0.28, 0.62));
    for j in 0..3 {
        let metal = if j == 1 { finish::MARBLE } else { finish::GOLD };
        b.ring(metal, vec3(0.0, 3.03, 0.082), 1.38 - j as f32 * 0.27, 0.12, 24);
    }
    for i in 0..8 {
        let a = TAU * (i as f32 + 0.5 * (variant % 2) as f32) / 8.0;
        let tip = vec3(1.66 * cos(a), 3.03 + 1.66 * sin(a), 0.13);
        b.rod(finish::GOLD, vec3(0.0, 3.03, 0.13), tip, 0.046, 10);
    }
    b.ring(finish::AMBER, vec3(0.0, 3.03, 0.19), 0.45, 0.068, 48);
}

/// Uneven fractured faces with a snow cornice and tapered icicles.
fn ice_shelf(b: &mut Brush<'_>, h: f32, variant: usize) {
    let (f, phase) = (b.f, variant as f32);
    let ledge = |i: i32| {
        let i = i as f32;
        let y = h - 0.43 + 0.32 * sin(7.5 * i + phase);
        f.point(vec3(-2.95 + i * 0.59, y, 0.94 + 0.39 * cos(2.0 * i + phase)))
    };
    for i in 0..10 {
        let (left, right) = (ledge(i), ledge(i + 1));
        let x = -2.95 + i as f32 * 0.59;
        let (foot, next) = (f.point(vec3(x, 0.0, 0.1)), f.point(vec3(x + 0.59, 0.0, 0.1)));
        let face = if i % 4 != 0 { finish::ICE } else { finish::SNOW };
        b.to.triangle(finish::ICE, foot, next, right);
        b.to.triangle(face, foot, right, left);
        let (top, top_next) = (f.point(vec3(x, h + 1.5, 0.22)), f.point(vec3(x + 0.59, h + 1.5, 0.22)));
        b.to.quad(finish::SNOW, left, right, top_next, top);
        let drop = 0.42 + 0.79 * magnitude(sin(i as f32 * 2.8 + phase));
        let tip = left.sub(vec3(0.07, drop, -0.09));
        let rim = |j: i32| {
            let a = j as f32 * TAU / 5.0;
            left.add(f.direction(vec3(0.15 * cos(a), 0.09, 0.15 * sin(a))))
        };
        for j in 0..5 {
            b.to.triangle(finish::ICE, rim(j), rim(j + 1), tip);
        }
    }
}

/// A window onto the sky. Its pivot is the middle of the pane.
fn viewport(b: &mut Brush<'_>, h: f32, variant: usize) {
    let centre = vec3(0.0, h * 0.54, 0.041);
    let sky = if variant % 3 == 0 { finish::PLANET } else { finish::DAWN };
    b.to.group(motion::FIXED, 0, b.f.point(centre));
    b.cube(sky, centre, vec3(5.55, h * 0.79, 0.039));
    b.to.still();
    for s in SIDES {
        b.cube(finish::GUNMETAL, vec3(s * 2.85, h * 0.5, 0.098), vec3(0.3, h, 0.2));
        b.cube(finish::PEARL, vec3(s * 2.66, h * 0.54, 0.09), vec3(0.16, h * 0.82, 0.15));
        let y = h * (0.54 + 0.4 * s);
        b.cube(finish::BLACK, vec3(0.0, y, 0.115), vec3(5.54, 0.21, 0.23));
        b.cube(finish::ARC, vec3(0.0, y, 0.236), vec3(2.7, 0.032, 0.021));
        for edge in SIDES {
            let (from, to) = (vec3(edge * 2.7, y - s * 0.72, 0.127), vec3(edge * 2.0, y, 0.127));
            b.rod(finish::IRON, from, to, 0.129, 10);
        }
    }
}

/// Only the front of a book's spine, since the backing hides the rest.
fn spine_face(b: &mut Brush<'_>, finish: u32, at: Vec3, width: f32, height: f32) {
    let (left, right, y, z) = (at.x - width * 0.5, at.x + width * 0.5, at.y, at.z);
    let f = b.f;
    b.to.quad(
        finish,
        f.point(vec3(left, y, z)),
        f.point(vec3(right, y, z)),
        f.point(vec3(right, y + height, z)),
        f.point(vec3(left, y + height, z)),
    );
}

const BINDINGS: [u32; 7] = [
    finish::CRIMSON,
    finish::OLIVE,
    finish::TIMBER,
    finish::SLATE,
    finish::SOOT,
    finish::PLANKS,
    finish::BLACK,
];

fn stacks(b: &mut Brush<'_>, h: f32, variant: usize) {
    b.cube(finish::TIMBER, vec3(0.0, h * 0.5, 0.068), vec3(5.84, h, 0.17));
    let mut row = 0;
    while (row as f32) * 0.54 < h - 0.57 {
        let y = row as f32 * 0.54 + 0.12;
        b.cube(finish::PLANKS, vec3(0.0, y, 0.1), vec3(5.75, 0.09, 0.22));
        for i in 0..23 {
            let id = (variant + 71 * row + 31 * i + 13 * i * row) % 101;
            let height = 0.29 + 0.032 * (id % 6) as f32;
            let x = (i as f32 - 11.0) * 0.241;
            spine_face(b, BINDINGS[id % BINDINGS.len()], vec3(x, y + 0.045, 0.16), 0.226, height);
            if id % 3 == 0 {
                spine_face(b, finish::GOLD, vec3(x, y + 0.1275, 0.164), 0.174, 0.025);
            }
        }
        row += 1;
    }
    for s in SIDES {
        b.cube(finish::TIMBER, vec3(s * 2.84, h * 0.5, 0.16), vec3(0.18, h, 0.22));
    }
    b.cube(finish::TIMBER, vec3(0.0, h - 0.15, 0.51), vec3(5.89, 0.3, 1.04));
    for i in -5..6 {
        b.cube(finish::IRON, vec3(i as f32 * 0.56, h + 0.42, 0.98), vec3(0.047, 0.88, 0.047));
    }
    b.cube(finish::GOLD, vec3(0.0, h + 0.86, 0.98), vec3(5.9, 0.064, 0.084));
}

fn lancet(b: &mut Brush<'_>, h: f32, infernal: bool) {
    let (frame, light) = if infernal { (finish::PEARL, finish::LAVA) } else { (finish::GUNMETAL, finish::VIOLET) };
    let width = if infernal { 0.14 } else { 0.32 };
    let peak = h + 0.25;
    for s in SIDES {
        for i in 0..3 {
            let x = s * (0.27 + i as f32 * 0.54);
            let top = peak - magnitude(x) * 1.35;
            b.cube(finish::BLACK, vec3(x, top * 0.5, 0.033), vec3(0.54, top, 0.08));
            b.cube(light, vec3(x, top * 0.5 + 0.3, 0.082), vec3(width, top - 0.8, 0.026));
        }
        let r = s * 1.93;
        let shoulder = vec3(s * 1.36, peak - 1.21, 0.15);
        b.rod(finish::BASALT, vec3(r, 0.12, 0.12), vec3(r, peak - 2.4, 0.12), 0.174, 10);
        b.rod(frame, vec3(r, peak - 2.4, 0.15), shoulder, 0.145, 10);
        b.rod(frame, shoulder, vec3(0.0, peak, 0.15), 0.145, 10);
        for y in [1.0, 2.35] {
            b.rod(frame, vec3(0.0, y, 0.146), vec3(s * 1.64, y + 0.96, 0.146), 0.067, 10);
        }
    }
    let rim = if infernal { finish::CRIMSON } else { finish::GOLD };
    b.ring(rim, vec3(0.0, peak - 1.55, 0.24), 0.78, 0.125, 24);
    b.ring(finish::BLACK, vec3(0.0, peak - 1.55, 0.25), 0.48, 0.14, 24);
}

fn wall_bay(b: &mut Brush<'_>, h: f32, level: usize, variant: usize) {
    match level {
        stage::BASE => duct(b, h, false, variant),
        stage::FOUNDRY => furnace(b, h, variant),
        stage::TEMPLE => colonnade(b, h, variant),
        stage::GLACIER => ice_shelf(b, h, variant),
        stage::ORBITAL => viewport(b, h, variant),
        stage::INFERNO => lancet(b, h, true),
        stage::RESERVOIR => duct(b, h, true, variant),
        stage::ARCHIVE => stacks(b, h, variant),
        _ => lancet(b, h, false),
    }
}

/// Two bands of stone or wood with metal tiles.
fn inlaid_bands(b: &mut Brush<'_>, run: f32, level: usize) {
    let border = match level {
        stage::INFERNO => finish::SOOT,
        stage::ARCHIVE => finish::TIMBER,
        _ => finish::IRON,
    };
    let metal = if level == stage::INFERNO { finish::COPPER } else { finish::GOLD };
    for side in SIDES {
        let x = side * 2.58;
        b.cube(border, vec3(x, 0.002, 0.0), vec3(0.54, 0.007, run * 2.0));
        for d in SIDES {
            b.cube(metal, vec3(x + d * 0.194, 0.006, 0.0), vec3(0.044, 0.004, run * 2.0));
        }
        let mut z = -run + 0.44;
        while z < run - 0.22 {
            b.cube(metal, vec3(x, 0.006, z), vec3(0.21, 0.004, 0.21));
            b.cube(border, vec3(x, 0.009, z), vec3(0.112, 0.003, 0.112));
            z += 0.84;
        }
    }
}

fn foundry_rails(b: &mut Brush<'_>, run: f32) {
    for side in SIDES {
        let x = side * 0.91;
        channel(b, x, run);
        b.cube(finish::RUST, vec3(x, 0.009, 0.0), vec3(0.154, 0.024, run * 2.0));
        b.cube(finish::IRON, vec3(x, 0.023, 0.0), vec3(0.097, 0.008, run * 2.0));
    }
    let mut z = -run + 0.35;
    while z < run {
        b.cube(finish::TIMBER, vec3(0.0, 0.003, z), vec3(2.51, 0.01, 0.27));
        z += 0.93;
    }
}

fn channel(b: &mut Brush<'_>, x: f32, run: f32) {
    b.cube(finish::BLACK, vec3(x, 0.001, 0.0), vec3(0.45, 0.009, run * 2.0));
    for d in SIDES {
        b.cube(finish::IRON, vec3(x + d * 0.209, 0.006, 0.0), vec3(0.048, 0.009, run * 2.0));
    }
}

fn drains(b: &mut Brush<'_>, run: f32, level: usize) {
    let lamp = if level == stage::ORBITAL { finish::IVORY } else { finish::JADE };
    for side in SIDES {
        let x = side * 2.44;
        channel(b, x, run);
        let slots = (run * 10.0) as i32;
        for j in 0..slots {
            let z = run * (2.0 * (j as f32 + 0.5) / slots as f32 - 1.0);
            b.cube(finish::GUNMETAL, vec3(x, 0.008, z), vec3(0.363, 0.008, 0.108));
            if j % 16 == 4 {
                b.cube(finish::IRON, vec3(x - side * 0.37, 0.002, z), vec3(0.198, 0.009, 0.94));
                b.cube(lamp, vec3(x - side * 0.37, 0.007, z), vec3(0.056, 0.006, 0.68));
            }
        }
    }
}

fn floor_insets(to: &mut Canvas, room: usize, s: &Sector, plot: Rect) {
    let across = room % 2 != 0;
    let normal = if across { vec3(1.0, 0.0, 0.0) } else { vec3(0.0, 0.0, 1.0) };
    let (width, depth) = (plot.x1 - plot.x0, plot.z1 - plot.z0);
    let run = 0.5 * if across { width } else { depth } - 1.2;
    if run < 5.0 || low(width, depth) < 10.0 {
        return;
    }
    let mut b = Brush { to, f: Frame::facing(plot.centre().plus(0.0, s.base, 0.0), normal) };
    if masonry(s.level) || s.level == stage::ARCHIVE {
        inlaid_bands(&mut b, run, s.level);
    } else if s.level == stage::FOUNDRY {
        foundry_rails(&mut b, run);
    } else if s.level != stage::GLACIER {
        drains(&mut b, run, s.level);
    }
}

/// Two beams along the ceiling, with ties between them.
fn ceiling_beams(to: &mut Canvas, s: &Sector, plot: Rect) {
    let c = plot.centre();
    let d = (plot.z1 - plot.z0) * 0.5 - 1.6;
    if d < 3.0 || s.roof < s.base + 5.65 {
        return;
    }
    let mut b = Brush { to, f: Frame::facing(vec3(c.x, s.roof, c.z), vec3(0.0, 0.0, 1.0)) };
    let stone = masonry(s.level);
    let body = match s.level {
        stage::TEMPLE => finish::SANDSTONE,
        stage::INFERNO | stage::CITADEL => finish::BASALT,
        stage::ARCHIVE => finish::TIMBER,
        _ => finish::GUNMETAL,
    };
    let edge = if stone {
        finish::GOLD
    } else if s.level == stage::FOUNDRY {
        finish::RUST
    } else {
        finish::IRON
    };
    for side in SIDES {
        b.cube(body, vec3(side * 1.28, -0.3, 0.0), vec3(0.27, 0.62, 2.0 * d));
        b.cube(edge, vec3(side * 1.28, -0.63, 0.0), vec3(0.42, 0.09, 2.0 * d));
        if !stone && s.level != stage::ARCHIVE {
            let pipe = if s.level == stage::RESERVOIR { finish::COPPER } else { finish::IRON };
            b.rod(pipe, vec3(side * 0.85, -0.32, -d), vec3(side * 0.85, -0.32, d), 0.17, 10);
        }
    }
    let count = (d / 1.7) as i32;
    for i in 0..count + 1 {
        let z = d * (2.0 * i as f32 / count as f32 - 1.0);
        b.cube(body, vec3(0.0, -0.34, z), vec3(2.35, 0.41, 0.23));
        if !stone {
            b.cube(edge, vec3(0.0, -0.67, z), vec3(3.15, 0.12, 0.095));
            continue;
        }
        for side in SIDES {
            b.rod(edge, vec3(side * 1.23, -0.14, z), vec3(0.0, -0.97, z), 0.08, 10);
        }
    }
}

fn beside_door(room: &Room<'_>, wall: &Wall, u: f32) -> bool {
    for door in &room.doors {
        if let Some(along) = wall.door(door) {
            if magnitude(along - u) < BAY_WIDTH * 0.5 + DOOR_HALF_WIDTH + JAMB_MARGIN {
                return true;
            }
        }
    }
    false
}

/// At most two pools of light, separated across the room. A room keeps its lamps even while only
/// a neighbour's geometry is loaded.
struct Lights {
    count: usize,
    previous: Vec3,
}

fn dress_wall(to: &mut Canvas, room: &Room<'_>, wall: &Wall, index: &mut usize, lights: &mut Lights) {
    let s = room.s;
    let face = wall.plane + WALL * wall.inward;
    let height = s.roof - s.base - 1.85;
    let h = if height < 4.0 { 4.0 } else { low(height, 6.7) };
    let bays = ((wall.hi - wall.lo - 0.65) / BAY_WIDTH) as i32;
    for i in 0..bays {
        let u = wall.lo + (i as f32 + 0.5) * (wall.hi - wall.lo) / bays as f32;
        let bare = s.level != stage::GLACIER && s.level != stage::ARCHIVE;
        if beside_door(room, wall, u) || (bare && (i as usize + room.id) % 3 == 2 && bays > 2) {
            continue;
        }
        let at = if wall.along_x { vec3(u, s.base, face) } else { vec3(face, s.base, u) };
        let mut b = Brush { to: &mut *to, f: Frame::facing(at, wall.normal()) };
        if b.to.visible {
            wall_bay(&mut b, h, s.level, *index);
        }
        let apart = lights.count == 0 || at.sub(lights.previous).length() > 12.0;
        if lights.count < 2 && apart && (s.level != stage::FOUNDRY || *index % 3 != 0) {
            b.light(vec3(0.0, 3.1, 1.02), ACCENTS[s.level], 0.58);
            lights.previous = at;
            lights.count += 1;
        }
        *index += 1;
    }
}

/// Decorates a finished room. `insets` tells whether its floor has room for them, with no pool or
/// casting bed.
pub fn dress(to: &mut Canvas, room: &Room<'_>, insets: bool) {
    let s = room.s;
    if s.roof - s.base < 4.65 {
        return;
    }
    let mut index = room.id;
    let mut lights = Lights { count: 0, previous: vec3(0.0, 0.0, 0.0) };
    // The whole wall behind an entrance's exhibit stays bare, side lights included.
    let west = s.level == stage::FOUNDRY || s.level == stage::CITADEL;
    for wall in s.perimeter() {
        if room.entrance() && wall.along_x != west && wall.inward > 0.0 {
            continue;
        }
        dress_wall(to, room, &wall, &mut index, &mut lights);
    }
    if !to.visible {
        return;
    }
    for i in 0..s.plots {
        let plot = if s.plots > 1 { s.hall_plots[i] } else { s.hall() };
        ceiling_beams(to, s, plot);
        if insets && !room.entrance() && s.plots == 1 {
            floor_insets(to, room.id, s, plot);
        }
    }
}
