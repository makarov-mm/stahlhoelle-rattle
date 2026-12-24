//! The first room of each level but one has an exhibit behind an opening in its wall. In an
//! exhibit's frame, +Z points at the visitor, and the origin is below the middle of the opening.

use crate::canvas::{Brush, Canvas, Frame, finish, motion, sound, sway};
use crate::geometry::{FLOOR, TAU, cos, sin, vec3};
use crate::kit::SIDES;
use crate::model::stage;
use crate::room::Room;
use crate::shell::{self, NORTH, Recess, Side, Trim, WEST, wall_frame};

const FRONT: f32 = 1.65;
const BACK: f32 = -2.0;
/// On the listener's side of the opening.
const MOUTH: f32 = FRONT + 0.08;
/// The brightness of most of the models.
const LIT: f32 = 1.15;
/// The game's `scenery::kSparks` is the same.
const SPARKS: u32 = 64;

/// The walls and the windows of the exhibit in the foundry.
fn casting_shop(b: &mut Brush<'_>) {
    for s in SIDES {
        b.cube(finish::SOOT, vec3(s * 3.63, 2.15, -0.4), vec3(0.78, 4.5, 2.22));
        for i in 0..9 {
            b.cube(finish::RUST, vec3(s * 3.61, 0.3 + i as f32 * 0.48, 0.75), vec3(0.91, 0.14, 0.21));
        }
        b.cube(finish::IRON, vec3(0.0, 0.39, s * 0.75), vec3(6.85, 0.73, 0.22));
        for i in -4..5 {
            b.cube(finish::BLACK, vec3(i as f32 * 0.75, 0.4, s * 0.88), vec3(0.11, 0.81, 0.16));
        }
    }
    for x in [1.19, 2.54] {
        b.cube(finish::AMBER, vec3(x, 2.48, -1.84), vec3(1.04, 2.36, 0.1));
        b.rod(finish::AMBER, vec3(x, 3.65, -1.9), vec3(x, 3.65, -1.79), 0.52, 24);
        for i in -2..3 {
            b.cube(finish::BLACK, vec3(x + i as f32 * 0.218, 2.7, -1.7), vec3(0.079, 3.0, 0.1));
        }
    }
}

/// A suspended casting ladle has tipped towards the mould. Sparks follow the splash in the trough.
fn foundry(b: &mut Brush<'_>) {
    b.sound(sound::FOUNDRY, vec3(0.52, 0.85, MOUTH), 5.0);
    b.model("foundry_ladle", LIT);
    casting_shop(b);
    b.cube(finish::LAVA, vec3(0.0, 0.61, 0.0), vec3(6.83, 0.12, 1.34));
    for i in -2..3 {
        let metal = if i % 2 != 0 { finish::AMBER } else { finish::EMBER };
        let z = 0.09 * i as f32;
        b.bend(metal, vec3(-0.75, 2.73, z), vec3(0.38, 2.11, z), vec3(0.52, 0.63, z), 0.17, 0.073);
    }
    let impact = vec3(0.52, 0.69, 0.0);
    b.to.hearth(b.f.point(impact));
    for i in 0..SPARKS {
        let glow = if i % 3 != 0 { finish::AMBER } else { finish::IVORY };
        b.animate(sway::SPARK, impact, i as f32 / SPARKS as f32);
        b.rod(glow, impact, impact.plus(0.0, 0.081, 0.0), 0.011, 10);
    }
    b.to.still();
    b.light(vec3(0.56, 1.42, 0.68), vec3(17.0, 3.1, 0.34), 0.43);
    b.light(vec3(-2.27, 3.1, 1.54), vec3(3.0, 5.0, 6.0), 0.35);
}

/// A jackal guards a silver mirror. The heart weighs more than the feather.
fn judgment(b: &mut Brush<'_>) {
    b.sound(sound::SCALES, vec3(0.0, 2.48, MOUTH), 4.5);
    b.cube(finish::GOLD, vec3(0.0, 2.6, -1.87), vec3(6.4, 4.89, 0.14));
    b.cube(finish::SILVER, vec3(0.0, 2.6, -1.79), vec3(6.1, 4.58, 0.05));
    b.ring(finish::AMBER, vec3(0.0, 3.53, -0.93), 1.46, 0.064, 64);
    b.ring(finish::GOLD, vec3(0.0, 3.53, -0.95), 1.35, 0.17, 64);
    b.model("judgment_anubis", LIT);
    b.animate(sway::BALANCE, vec3(0.0, 2.48, 0.61), 0.0);
    b.model("judgment_beam", LIT);
    b.to.still();
    for s in SIDES {
        b.rod(finish::MARBLE, vec3(s * 3.69, 0.0, 0.2), vec3(s * 3.69, 5.3, 0.2), 0.36, 20);
        for y in [0.12, 0.54, 4.61, 4.95] {
            b.rod(finish::GOLD, vec3(s * 3.69, y, 0.2), vec3(s * 3.69, y + 0.14, 0.2), 0.458, 20);
        }
    }
    b.animate(sway::PAN, vec3(0.0, 0.0, 0.0), -1.0);
    b.model("judgment_heart", 1.2);
    b.animate(sway::PAN, vec3(0.0, 0.0, 0.0), 1.0);
    b.model("judgment_feather", LIT);
    b.to.still();
    b.light(vec3(0.0, 3.87, 1.6), vec3(14.0, 8.0, 2.0), 0.55);
    b.light(vec3(-2.36, 1.62, 1.39), vec3(2.6, 0.9, 0.24), 0.26);
}

/// A dig site opened through blue ice. Only the skull and the first ribs have been uncovered.
fn permafrost(b: &mut Brush<'_>) {
    b.sound(sound::ICE, vec3(0.0, 2.9, MOUTH), 5.0);
    for i in -10..11 {
        let i = i as f32;
        let (x, drop) = (i * 0.45, 0.93 + 0.78 * sin(i * 5.0));
        b.rod(finish::ICE, vec3(x, 0.0, -1.45), vec3(x + 0.4, 5.3, -1.57), 0.35, 10);
        let (top, middle) = (vec3(x, 5.26, 0.85), vec3(x - 0.04, 4.93, 0.87));
        b.bend(finish::ICE, top, middle, vec3(x, 5.1 - drop, 0.82), 0.186, 0.005);
    }
    for s in SIDES {
        for j in 0..4 {
            let aside = j as f32 * 0.27;
            let (top, middle) = (vec3(s * (0.45 + aside), 2.49, 0.494), vec3(s * (0.48 + aside), 2.16, 0.54));
            let tip = vec3(s * (0.44 + aside), 1.97 - 0.24 * (j % 2) as f32, 0.527);
            b.bend(finish::ICE, top, middle, tip, 0.073, 0.006);
        }
        for i in 0..4 {
            let i = i as f32;
            let x = s * (3.29 + i * 0.4);
            let tip = vec3(x - 0.26 * s, 1.7 + 0.72 * i, 0.6);
            b.bend(finish::ICE, vec3(x, 0.0, 0.35), vec3(x - 0.37 * s, 0.83, 0.61), tip, 0.62, 0.02);
        }
        b.light(vec3(s * 2.84, 1.18, 0.52), vec3(0.54, 7.9, 16.0), 0.39);
    }
    b.model("permafrost_leviathan", LIT);
    for i in 0..36 {
        let flake = if i % 4 != 0 { finish::SNOW } else { finish::IVORY };
        let r = 0.012 + 0.005 * (i % 4) as f32;
        let i = i as f32;
        let at = vec3(3.64 * sin(i * 2.4), 5.0, 1.0 + 0.42 * cos(i * 5.0));
        b.animate(sway::SNOW, at, i / 36.0);
        b.oval(flake, at, vec3(r, r, r), 6);
    }
    b.to.still();
    b.light(vec3(-0.88, 4.07, 1.56), vec3(2.4, 4.8, 6.7), 0.6);
    b.cube(finish::GLASS, vec3(0.0, 2.62, 1.425), vec3(9.34, 5.02, 0.041));
}

/// The frame of the window onto the exhibit in the orbital, with struts in its corners.
fn porthole(b: &mut Brush<'_>) {
    for s in SIDES {
        for x in [3.85, 4.66] {
            b.cube(finish::GUNMETAL, vec3(s * x, 2.33, 1.48), vec3(0.21, 4.7, 0.41));
        }
        b.cube(finish::ARC, vec3(s * 4.66, 2.3, 1.698), vec3(0.046, 3.15, 0.05));
        for (y, end) in [(0.14, 0.85), (4.48, 3.74)] {
            b.rod(finish::PANEL, vec3(s * 3.16, y, 1.56), vec3(s * 3.85, end, 1.56), 0.116, 10);
        }
    }
}

/// A member of the crew drifts outside a window, at the end of a line.
fn adrift(b: &mut Brush<'_>) {
    b.sound(sound::ORBIT, vec3(-0.87, 2.5, MOUTH), 4.0);
    // The sky moves around the middle of the window.
    let sky = vec3(0.0, 2.58, BACK + 0.12);
    b.to.group(motion::FIXED, 0, b.f.point(sky));
    b.cube(finish::PLANET, sky, vec3(10.1, 4.8, 0.08));
    b.to.still();
    porthole(b);
    let mut suit = b.moved(vec3(-0.87, 2.5, 0.05));
    suit.animate(sway::DRIFT, vec3(0.0, 0.0, 0.0), 0.0);
    suit.model("adrift_astronaut", LIT);
    suit.to.still();
    let (from, middle) = (vec3(-2.53, -0.78, 0.5), vec3(-3.13, -0.38, 0.7));
    suit.bend(finish::PEARL, from, middle, vec3(-3.46, -1.59, 1.15), 0.046, 0.05);
    for i in 0..19 {
        let metal = if i % 3 != 0 { finish::IRON } else { finish::PEARL };
        let (t, r) = (i as f32 * 2.4, 0.02 + 0.013 * (i % 5) as f32);
        let at = vec3(3.24 * cos(t), 2.39 + 1.78 * sin(t), -0.88 + 0.44 * cos(2.0 * t));
        b.rod(metal, at, at.plus(r, r * 0.61, r), r, 10);
    }
    b.light(vec3(-2.47, 3.69, 1.18), vec3(3.0, 5.0, 9.0), 0.26);
    b.light(vec3(1.34, 1.48, -0.34), vec3(9.0, 3.0, 1.0), 0.43);
    b.cube(finish::GLASS, vec3(0.0, 2.32, 1.425), vec3(9.74, 4.42, 0.041));
}

/// A heart hangs between the ribs of something far too big for this hall.
fn heart(b: &mut Brush<'_>) {
    b.sound(sound::HEART, vec3(0.0, 3.04, MOUTH), 6.0);
    b.sound(sound::CHAINS, vec3(-1.85, 3.4, MOUTH), 4.0);
    b.cube(finish::LAVA, vec3(0.0, 0.04, 0.0), vec3(10.5, 0.22, 3.64));
    b.model("heart_chamber", LIT);
    b.animate(sway::BEAT, vec3(0.0, 3.04, 0.0), 0.0);
    b.model("heart_organ", 1.2);
    b.to.still();
    for i in 0..25 {
        let r = 0.012 + 0.007 * (i % 3) as f32;
        let a = i as f32 * 2.4;
        let at = vec3(3.8 * sin(a), 0.18, 1.15 * cos(a));
        b.animate(sway::CINDER, at, i as f32 / 25.0);
        b.oval(finish::EMBER, at, vec3(r, 1.55 * r, r), 6);
    }
    b.to.still();
    b.light(vec3(0.28, 1.03, 1.28), vec3(21.0, 2.0, 0.17), 0.45);
    b.light(vec3(-1.6, 4.5, 1.32), vec3(12.0, 4.2, 2.84), 0.33);
}

/// A deep-water animal fills the maintenance hatch. Its suckers face the glass.
fn floodgate(b: &mut Brush<'_>) {
    b.sound(sound::RESERVOIR, vec3(0.0, 2.18, MOUTH), 5.0);
    let centre = vec3(0.0, 2.18, 1.47);
    b.cube(finish::BLACK, vec3(0.0, 2.17, -1.85), vec3(7.2, 4.4, 0.1));
    b.ring(finish::IRON, centre, 2.17, 0.29, 64);
    b.ring(finish::JADE, centre.plus(0.0, 0.0, 0.034), 1.92, 0.039, 64);
    for i in 0..32 {
        let metal = if i % 4 != 0 { finish::GUNMETAL } else { finish::COPPER };
        let a = TAU * i as f32 / 32.0;
        let bolt = centre.plus(2.047 * cos(a), 2.047 * sin(a), 0.0);
        b.rod(metal, bolt, bolt.plus(0.0, 0.0, 0.098), 0.07, 10);
    }
    b.model("floodgate_cephalopod", 1.2);
    for (s, name) in [(-1.0, "floodgate_tentacle_l"), (1.0, "floodgate_tentacle_r")] {
        for i in 0..4 {
            let i = i as f32;
            let root = vec3(s * (0.14 + i * 0.26), 2.08, 0.59 - 0.16 * i);
            let (roll, scale) = (s * (0.26 * i - 0.22), 0.88 + 0.08 * i);
            b.to.animate(sway::TENTACLE, &b.f, root, i * 0.21 + s * 0.13, roll, scale);
            b.model(name, 1.2);
        }
        for i in 0..18 {
            let bubble = if i % 3 != 0 { finish::ENAMEL } else { finish::JADE };
            let r = 0.014 + 0.008 * (i % 4) as f32;
            let i = i as f32;
            let start = vec3(s * (1.39 + 0.285 * sin(7.0 * i)), 0.14, 1.1);
            b.animate(sway::FOAM, start, i / 18.0 + s * 0.17);
            b.oval(bubble, start, vec3(r, r, r), 8);
        }
        b.to.still();
        b.light(vec3(s * 1.29, 3.48, 1.28), vec3(0.38, 8.0, 11.0), 0.24);
    }
    b.cube(finish::GLASS, vec3(0.0, 2.16, 1.425), vec3(7.1, 4.32, 0.041));
}

const COVERS: [u32; 5] = [finish::CRIMSON, finish::OLIVE, finish::TIMBER, finish::RUST, finish::SLATE];

fn bookshelves(b: &mut Brush<'_>, s: f32) {
    for j in 0..6 {
        let y = 0.19 + 0.686 * j as f32;
        b.cube(finish::PLANKS, vec3(s * 2.46, y, -0.77), vec3(1.86, 0.09, 1.08));
        for k in 0..10 {
            let x = s * (1.71 + 0.172 * k as f32);
            let h = 0.46 + 0.104 * sin(k as f32 + j as f32 * 7.0);
            b.cube(COVERS[(k * 3 + j) % 5], vec3(x, y + h / 2.0 + 0.05, -0.61), vec3(0.157, h, 0.67));
            for line in [0.14, h - 0.016] {
                b.cube(finish::GOLD, vec3(x, y + line, -0.267), vec3(0.149, 0.024, 0.027));
            }
        }
    }
    b.cube(finish::TIMBER, vec3(s * 1.49, 2.17, -0.74), vec3(0.17, 4.38, 1.08));
    b.cube(finish::GOLD, vec3(s * 1.49, 2.17, -0.18), vec3(0.065, 4.24, 0.064));
}

/// Memory is catalogued on paper and in the nervous system of the last librarian.
fn memory(b: &mut Brush<'_>) {
    b.sound(sound::ARCHIVE, vec3(0.0, 1.65, MOUTH), 3.8);
    for s in SIDES {
        bookshelves(b, s);
    }
    b.ring(finish::GOLD, vec3(0.0, 2.5, -0.55), 1.33, 0.1, 48);
    b.ring(finish::JADE, vec3(0.0, 2.5, -0.51), 1.16, 0.026, 48);
    b.animate(sway::SKULL, vec3(0.0, 2.52, 0.0), 0.0);
    b.model("memory_librarian", LIT);
    b.to.still();
    b.model("memory_lectern", LIT);
    b.cube(finish::PLANKS, vec3(0.0, 0.85, 0.7), vec3(2.68, 0.15, 1.57));
    b.text(finish::AMBER, "INDEX  0001", vec3(0.0, 0.849, 1.487), 0.017);
    b.light(vec3(0.15, 1.37, 1.07), vec3(0.45, 5.0, 4.1), 0.21);
    b.light(vec3(-1.42, 3.32, 1.07), vec3(7.4, 3.08, 0.7), 0.38);
    b.light(vec3(2.27, 2.26, 0.84), vec3(5.0, 1.99, 0.41), 0.34);
    b.cube(finish::GLASS, vec3(0.0, 2.17, 1.425), vec3(6.74, 4.12, 0.041));
}

/// A lancet window, a banner and four candles on one side of the throne.
fn throne_side(b: &mut Brush<'_>, s: f32) {
    let x = s * 1.72;
    b.cube(finish::VIOLET, vec3(x, 1.89, -1.83), vec3(0.71, 2.84, 0.08));
    for a in SIDES {
        let (jamb, peak) = (x + a * 0.38, vec3(x, 4.01, -1.68));
        b.rod(finish::BASALT, vec3(jamb, 0.1, -1.68), vec3(jamb, 3.29, -1.68), 0.085, 10);
        b.rod(finish::BASALT, vec3(jamb, 3.29, -1.68), peak, 0.085, 10);
        let (corner, tip) = (vec3(x + a * 0.36, 3.28, -1.8), vec3(x, 3.99, -1.8));
        b.triangle(finish::VIOLET, corner, tip, vec3(x, 3.28, -1.8));
        b.rod(finish::BLACK, vec3(x + a * 0.31, 2.82, -1.71), vec3(x, 2.34, -1.71), 0.045, 10);
    }
    b.rod(finish::BLACK, vec3(x, 0.4, -1.7), vec3(x, 3.92, -1.7), 0.042, 10);
    let banner = s * 2.74;
    b.cube(finish::CRIMSON, vec3(banner, 2.95, -0.14), vec3(0.93, 2.8, 0.13));
    for a in SIDES {
        b.cube(finish::GOLD, vec3(banner + a * 0.402, 2.95, -0.061), vec3(0.04, 2.8, 0.021));
        b.rod(finish::GOLD, vec3(banner + a * 0.28, 3.13, -0.045), vec3(banner, 2.31, -0.045), 0.044, 10);
    }
    b.ring(finish::GOLD, vec3(banner, 3.23, -0.035), 0.225, 0.055, 48);
    for i in 0..4 {
        let i = i as f32;
        let wick = vec3(s * (1.51 + i * 0.35), 1.34 - 0.18 * i, 0.94);
        b.rod(finish::MARK, vec3(wick.x, 0.19, 0.94), wick, 0.066, 10);
        b.animate(sway::FLAME, wick, i * 0.37 + s * 0.1);
        b.oval(finish::EMBER, wick.plus(0.0, 0.088, 0.0), vec3(0.043, 0.106, 0.043), 12);
        b.to.still();
    }
    b.light(vec3(s * 2.01, 1.44, 1.07), vec3(6.1, 2.31, 0.49), 0.31);
}

/// A vacant throne. The suspended crown and two points of light are all that remains of its occupant.
fn throne(b: &mut Brush<'_>) {
    b.sound(sound::CROWN, vec3(0.0, 2.84, MOUTH), 5.0);
    for i in 0..3 {
        let i = i as f32;
        let step = vec3(5.62 - 0.79 * i, 0.2, 3.71 - i * 0.44);
        b.cube(finish::BASALT, vec3(0.0, 0.1 + 0.198 * i, -0.33), step);
    }
    b.model("throne_seat", LIT);
    for s in SIDES {
        throne_side(b, s);
    }
    b.animate(sway::CROWN, vec3(0.0, 2.84, -0.1), 0.0);
    b.model("throne_crown", LIT);
    b.to.still();
    b.light(vec3(-0.42, 3.37, 1.16), vec3(2.8, 1.1, 4.0), 0.28);
}

/// The opening onto a level's exhibit, and the finish of the space behind it.
fn opening(level: usize) -> (Side, f32, f32, u32) {
    match level {
        stage::FOUNDRY => (WEST, 8.6, 4.36, finish::BRICK),
        stage::TEMPLE => (NORTH, 8.6, 5.29, finish::SANDSTONE),
        stage::GLACIER => (NORTH, 9.6, 5.25, finish::ICE),
        stage::ORBITAL => (NORTH, 10.0, 4.65, finish::GUNMETAL),
        stage::INFERNO => (NORTH, 10.4, 6.0, finish::BASALT),
        stage::RESERVOIR => (NORTH, 7.0, 4.35, finish::IRON),
        stage::ARCHIVE => (NORTH, 7.0, 4.35, finish::TIMBER),
        _ => (WEST, 7.0, 4.35, finish::BASALT),
    }
}

/// The shell of a level's first room, with the exhibit behind one of its walls.
pub fn shell(to: &mut Canvas, room: &Room<'_>, trim: Trim) {
    let (side, w, h, lining) = opening(room.s.level);
    let mut open = trim;
    open.recess = Some(Recess { side, width: w, height: h });
    shell::shell(to, room, &open);

    let wall = wall_frame(room.s, side);
    let f = Frame::facing(wall.point(vec3(0.0, FLOOR, -FRONT)), wall.n);
    let mut b = Brush { to, f };
    let (depth, middle) = (FRONT - BACK, (FRONT + BACK) / 2.0);
    b.cube(lining, vec3(0.0, h / 2.0, BACK), vec3(w, h, 0.12));
    for s in SIDES {
        b.cube(lining, vec3(s * w / 2.0, h / 2.0, middle), vec3(0.12, h, depth));
        b.cube(trim.beam, vec3(s * w / 2.0, h / 2.0, FRONT), vec3(0.27, h, 0.28));
    }
    for y in [0.0, h] {
        b.cube(lining, vec3(0.0, y, middle), vec3(w, 0.12, depth));
        b.cube(trim.beam, vec3(0.0, y, FRONT), vec3(w, 0.21, 0.27));
    }
    match room.s.level {
        stage::FOUNDRY => foundry(&mut b),
        stage::TEMPLE => judgment(&mut b),
        stage::GLACIER => permafrost(&mut b),
        stage::ORBITAL => adrift(&mut b),
        stage::INFERNO => heart(&mut b),
        stage::RESERVOIR => floodgate(&mut b),
        stage::ARCHIVE => memory(&mut b),
        _ => throne(&mut b),
    }
}
