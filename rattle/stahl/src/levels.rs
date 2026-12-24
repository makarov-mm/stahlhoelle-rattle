//! What stays the same in every campaign: the first and the last rooms of the levels, their
//! finishes and their garrisons.

use crate::canvas::finish;
use crate::geometry::{FLOOR, Rect, Vec3, vec3};
use crate::model::kind::{
    CHTHON, DOG, ENFORCER, FIEND, GRUNT, HELL_KNIGHT, KNIGHT, OGRE, OLD_ONE, SCRAG, SHALRATH, SHAMBLER, TARSPAWN,
    ZOMBIE,
};
use crate::model::{LEVELS, chamber};
use crate::room::Palette;

/// Where a level starts and ends. The first room and the door out of it never change.
#[derive(Clone, Copy)]
pub struct Entrance {
    pub start: usize,
    pub guard: usize,
    pub exit: usize,
    pub outline: Rect,
    pub roof: f32,
    pub style: u32,
    pub x: f32,
    pub z: f32,
    pub along_x: bool,
}

const fn entrance(
    rooms: (usize, usize, usize),
    outline: Rect,
    roof: f32,
    style: u32,
    door: (f32, f32, bool),
) -> Entrance {
    let (start, guard, exit) = rooms;
    let (x, z, along_x) = door;
    Entrance { start, guard, exit, outline, roof, style, x, z, along_x }
}

const fn rect(x0: f32, x1: f32, z0: f32, z1: f32) -> Rect {
    Rect { x0, x1, z0, z1 }
}

/// The first six rooms are furnished on their own, so their style doesn't matter.
pub const ENTRANCES: [Entrance; LEVELS] = [
    entrance((0, 8, 11), rect(-11.15, 11.15, -18.65, 18.65), 12.0, 0, (11.15, -7.0, false)),
    entrance((12, 21, 18), rect(20.0, 44.0, 100.0, 124.0), 6.0, 0, (44.0, 112.0, false)),
    entrance((22, 30, 27), rect(52.0, 76.0, 220.0, 240.0), 7.0, 0, (64.0, 240.0, true)),
    entrance((31, 36, 37), rect(52.0, 76.0, 360.0, 384.0), 7.0, 0, (64.0, 384.0, true)),
    entrance((38, 43, 44), rect(52.0, 76.0, 520.0, 540.0), 6.4, 0, (64.0, 540.0, true)),
    entrance((45, 49, 51), rect(52.0, 76.0, 670.0, 690.0), 8.0, 0, (64.0, 690.0, true)),
    entrance((82, 92, 93), rect(27.0, 53.0, 838.0, 866.0), 8.0, chamber::GALLERY, (53.0, 852.0, false)),
    entrance((94, 104, 105), rect(28.0, 52.0, 972.0, 998.0), 8.0, chamber::WORKSHOP, (40.0, 998.0, true)),
    entrance((106, 116, 117), rect(25.0, 55.0, 1127.0, 1153.0), 8.0, chamber::ARENA, (55.0, 1140.0, false)),
];

/// The numbers of a level's first rooms, as two ranges.
const NUMBERS: [[(usize, usize); 2]; LEVELS] = [
    [(0, 12), (52, 57)],
    [(12, 22), (57, 62)],
    [(22, 31), (62, 67)],
    [(31, 38), (67, 72)],
    [(38, 45), (72, 77)],
    [(45, 52), (77, 82)],
    [(82, 94), (94, 94)],
    [(94, 106), (106, 106)],
    [(106, 118), (118, 118)],
];

pub fn numbers(level: usize) -> Vec<usize> {
    let mut rooms = Vec::new();
    for (first, end) in NUMBERS[level] {
        for id in first..end {
            rooms.push(id);
        }
    }
    rooms
}

/// The shotgun in the very first room.
pub const FIRST_SHOTGUN: Vec3 = vec3(-7.7, FLOOR, 10.0);

const fn palette(floor: u32, wall: u32, trim: u32, lamp: u32, light: Vec3) -> Palette {
    Palette { floor, wall, trim, lamp, light }
}

pub const PALETTES: [Palette; LEVELS] = [
    palette(finish::WALKWAY, finish::PANEL, finish::IRON, finish::JADE, vec3(17.0, 18.0, 19.0)),
    palette(finish::COBBLE, finish::BRICK, finish::RUST, finish::AMBER, vec3(22.0, 14.0, 8.0)),
    palette(finish::MARBLE, finish::SANDSTONE, finish::GOLD, finish::AMBER, vec3(22.0, 18.0, 11.0)),
    palette(finish::SNOW, finish::ICE, finish::IRON, finish::ARC, vec3(10.0, 14.0, 19.0)),
    palette(finish::WALKWAY, finish::PANEL, finish::IRON, finish::IVORY, vec3(18.0, 19.0, 23.0)),
    palette(finish::BASALT, finish::FLESH, finish::SOOT, finish::RED, vec3(25.0, 11.0, 8.0)),
    palette(finish::TILE, finish::PANEL, finish::COPPER, finish::JADE, vec3(12.0, 21.0, 19.0)),
    palette(finish::PLANKS, finish::BRICK, finish::TIMBER, finish::AMBER, vec3(23.0, 19.0, 13.0)),
    palette(finish::COBBLE, finish::BASALT, finish::IRON, finish::VIOLET, vec3(17.0, 14.0, 23.0)),
];

/// Enemies of one kind that get their posts one after another.
#[derive(Clone, Copy)]
pub struct Squad {
    pub kind: u32,
    pub count: usize,
    /// Whether they guard the portal.
    pub guard: bool,
}

const fn squad(kind: u32, count: usize) -> Squad {
    Squad { kind, count, guard: false }
}

const fn guards(kind: u32, count: usize) -> Squad {
    Squad { kind, count, guard: true }
}

/// The garrison of each level. The order decides who stands where.
pub const GARRISONS: [&[Squad]; LEVELS] = [
    // The base.
    &[
        squad(GRUNT, 5), squad(DOG, 3), squad(GRUNT, 5), squad(KNIGHT, 1), squad(ENFORCER, 1),
        squad(GRUNT, 2), guards(ENFORCER, 1), guards(KNIGHT, 1), guards(OGRE, 1),
        squad(ENFORCER, 1), squad(DOG, 2), squad(GRUNT, 1), squad(KNIGHT, 2), squad(ENFORCER, 1),
        squad(GRUNT, 1), squad(DOG, 1), squad(OGRE, 1), squad(KNIGHT, 2), squad(DOG, 1),
        squad(GRUNT, 2), squad(DOG, 2), squad(GRUNT, 2), squad(DOG, 2), squad(GRUNT, 1),
    ],
    // The foundry.
    &[
        squad(KNIGHT, 2), squad(DOG, 1), squad(GRUNT, 2), squad(OGRE, 1), squad(ZOMBIE, 1),
        squad(KNIGHT, 2), squad(DOG, 2), squad(ENFORCER, 1), squad(OGRE, 1), squad(ZOMBIE, 1),
        squad(ENFORCER, 1), squad(GRUNT, 1), squad(KNIGHT, 1), squad(GRUNT, 2), squad(ENFORCER, 1),
        squad(ZOMBIE, 1), squad(KNIGHT, 1), squad(OGRE, 1), squad(ENFORCER, 2), squad(OGRE, 1),
        squad(GRUNT, 1), squad(ZOMBIE, 1), squad(ENFORCER, 1), squad(KNIGHT, 1), squad(DOG, 1),
        squad(KNIGHT, 2), squad(DOG, 2), squad(KNIGHT, 1), squad(ENFORCER, 1), squad(OGRE, 1),
        guards(KNIGHT, 1), guards(OGRE, 2), squad(ZOMBIE, 1), squad(KNIGHT, 1), squad(OGRE, 1),
        squad(KNIGHT, 1), squad(ENFORCER, 2), squad(KNIGHT, 1), squad(ZOMBIE, 1),
        squad(ENFORCER, 2), squad(KNIGHT, 2), squad(ENFORCER, 1),
    ],
    // The temple.
    &[
        squad(KNIGHT, 2), squad(HELL_KNIGHT, 2), squad(SCRAG, 1), squad(OGRE, 1), squad(ZOMBIE, 1),
        squad(FIEND, 1), squad(OGRE, 1), squad(DOG, 2), squad(HELL_KNIGHT, 1), squad(KNIGHT, 1),
        squad(ZOMBIE, 1), squad(SCRAG, 1), squad(KNIGHT, 2), squad(FIEND, 1), squad(HELL_KNIGHT, 1),
        squad(SCRAG, 1), squad(HELL_KNIGHT, 1), squad(FIEND, 1), squad(HELL_KNIGHT, 2),
        squad(SCRAG, 1), squad(KNIGHT, 2), squad(ZOMBIE, 1), squad(FIEND, 1), squad(SCRAG, 1),
        squad(FIEND, 1), squad(KNIGHT, 1), guards(HELL_KNIGHT, 1), guards(FIEND, 1),
        guards(OGRE, 1), squad(GRUNT, 1), squad(KNIGHT, 1), squad(FIEND, 1), squad(ENFORCER, 1),
        squad(SCRAG, 1), squad(OGRE, 1), squad(ZOMBIE, 1), squad(ENFORCER, 1), squad(OGRE, 1),
        squad(SCRAG, 1), squad(ENFORCER, 2), squad(OGRE, 1),
    ],
    // The glacier.
    &[
        squad(GRUNT, 2), squad(DOG, 2), squad(SCRAG, 1), squad(ENFORCER, 1), squad(OGRE, 1),
        squad(FIEND, 1), squad(GRUNT, 2), squad(ENFORCER, 1), squad(KNIGHT, 2), squad(FIEND, 1),
        squad(DOG, 1), squad(HELL_KNIGHT, 2), squad(OGRE, 1), squad(KNIGHT, 1), guards(OGRE, 1),
        guards(HELL_KNIGHT, 1), guards(FIEND, 1), squad(ENFORCER, 1), squad(FIEND, 1),
        squad(SCRAG, 1), squad(HELL_KNIGHT, 2), squad(FIEND, 1), squad(SHAMBLER, 1),
        squad(SCRAG, 1), squad(OGRE, 2), squad(FIEND, 2), squad(SCRAG, 1), squad(OGRE, 1),
        squad(FIEND, 2), squad(OGRE, 1),
    ],
    // The orbital.
    &[
        squad(GRUNT, 2), squad(ENFORCER, 2), squad(DOG, 2), squad(FIEND, 1), squad(GRUNT, 1),
        squad(ENFORCER, 1), squad(KNIGHT, 3), squad(FIEND, 1), squad(ZOMBIE, 1), squad(SCRAG, 1),
        squad(ENFORCER, 1), squad(FIEND, 1), squad(OGRE, 1), guards(HELL_KNIGHT, 1),
        guards(OGRE, 1), guards(SHAMBLER, 1), squad(ENFORCER, 2), squad(OGRE, 1), squad(SCRAG, 1),
        squad(HELL_KNIGHT, 2), squad(SHAMBLER, 1), squad(TARSPAWN, 1), squad(SCRAG, 1),
        squad(FIEND, 2), squad(HELL_KNIGHT, 2), squad(SCRAG, 1), squad(TARSPAWN, 1),
        squad(HELL_KNIGHT, 2), squad(FIEND, 1),
    ],
    // The inferno.
    &[
        squad(KNIGHT, 2), squad(FIEND, 2), squad(SCRAG, 1), squad(HELL_KNIGHT, 2), squad(DOG, 2),
        squad(SCRAG, 1), squad(FIEND, 2), squad(KNIGHT, 1), squad(ZOMBIE, 1), squad(SCRAG, 1),
        squad(DOG, 1), squad(HELL_KNIGHT, 2), squad(OGRE, 1), squad(SCRAG, 1), squad(ZOMBIE, 1),
        guards(SHAMBLER, 1), guards(HELL_KNIGHT, 1), guards(FIEND, 1), guards(OGRE, 1),
        squad(FIEND, 1), squad(OGRE, 2), squad(KNIGHT, 2), squad(ENFORCER, 1),
        squad(HELL_KNIGHT, 1), squad(KNIGHT, 2), squad(SCRAG, 1), squad(SHAMBLER, 2),
        squad(HELL_KNIGHT, 2), squad(SCRAG, 1), squad(FIEND, 1), squad(OGRE, 1),
        squad(HELL_KNIGHT, 2), squad(SCRAG, 1), squad(OGRE, 1), squad(HELL_KNIGHT, 2),
        squad(OGRE, 1), squad(SCRAG, 1), squad(HELL_KNIGHT, 1),
    ],
    // The reservoir.
    &[
        squad(SHALRATH, 1), squad(FIEND, 1), squad(HELL_KNIGHT, 1), squad(FIEND, 1),
        squad(SCRAG, 1), squad(SHALRATH, 1), squad(HELL_KNIGHT, 1), squad(SHALRATH, 1),
        squad(FIEND, 1), squad(SHALRATH, 1), squad(FIEND, 1), squad(HELL_KNIGHT, 1),
        squad(FIEND, 1), squad(HELL_KNIGHT, 1), squad(SHALRATH, 1), squad(HELL_KNIGHT, 1),
        squad(SHALRATH, 1), squad(FIEND, 1), squad(SHALRATH, 1), squad(SCRAG, 1),
        squad(HELL_KNIGHT, 1), squad(TARSPAWN, 1), squad(HELL_KNIGHT, 1), squad(SHALRATH, 1),
        squad(SCRAG, 1), squad(SHALRATH, 1), squad(FIEND, 1), squad(SHALRATH, 1),
        squad(TARSPAWN, 1), squad(SCRAG, 1), guards(SHALRATH, 1), guards(HELL_KNIGHT, 1),
        guards(SHAMBLER, 1), squad(HELL_KNIGHT, 1), squad(SHALRATH, 1), squad(TARSPAWN, 1),
    ],
    // The archive.
    &[
        squad(HELL_KNIGHT, 1), squad(FIEND, 1), squad(SHALRATH, 1), squad(FIEND, 1),
        squad(SHALRATH, 1), squad(HELL_KNIGHT, 1), squad(SHALRATH, 1), squad(HELL_KNIGHT, 1),
        squad(FIEND, 1), squad(SCRAG, 1), squad(FIEND, 1), squad(SHALRATH, 1), squad(FIEND, 1),
        squad(SHALRATH, 1), squad(SCRAG, 1), squad(SHALRATH, 1), squad(HELL_KNIGHT, 1),
        squad(FIEND, 1), squad(HELL_KNIGHT, 1), squad(SCRAG, 1), squad(SHALRATH, 1),
        squad(TARSPAWN, 1), squad(SHALRATH, 1), squad(HELL_KNIGHT, 1), squad(SHALRATH, 1),
        squad(HELL_KNIGHT, 1), squad(FIEND, 1), squad(HELL_KNIGHT, 1), squad(TARSPAWN, 1),
        squad(SHALRATH, 1), guards(SHALRATH, 1), guards(SHAMBLER, 1), guards(OLD_ONE, 1),
        squad(SHALRATH, 1), squad(SCRAG, 1), squad(TARSPAWN, 1),
    ],
    // The citadel.
    &[
        squad(TARSPAWN, 1), squad(HELL_KNIGHT, 1), squad(SHAMBLER, 1), squad(HELL_KNIGHT, 1),
        squad(SHAMBLER, 1), squad(FIEND, 1), squad(SHAMBLER, 1), squad(TARSPAWN, 1),
        squad(HELL_KNIGHT, 1), squad(SCRAG, 1), squad(HELL_KNIGHT, 1), squad(SHAMBLER, 1),
        squad(HELL_KNIGHT, 1), squad(SHAMBLER, 1), squad(SCRAG, 1), squad(SHAMBLER, 1),
        squad(FIEND, 1), squad(HELL_KNIGHT, 1), squad(FIEND, 1), squad(SCRAG, 1),
        squad(SHAMBLER, 1), squad(HELL_KNIGHT, 1), squad(SHAMBLER, 1), squad(FIEND, 1),
        squad(SHAMBLER, 1), squad(FIEND, 1), squad(HELL_KNIGHT, 1), squad(FIEND, 1),
        squad(HELL_KNIGHT, 1), squad(SHAMBLER, 1), guards(SHAMBLER, 1), guards(SHALRATH, 1),
        guards(CHTHON, 1), squad(SHAMBLER, 1), squad(SCRAG, 1), squad(HELL_KNIGHT, 1),
    ],
];

/// The fish in the turbine hall's pool, each with its way.
pub const POOL_FISH: [(Vec3, Vec3); 2] =
    [(vec3(-1.0, -0.82, 5.0), vec3(2.0, -0.82, -2.0)), (vec3(1.0, -0.82, -7.0), vec3(-2.0, -0.82, -12.0))];
