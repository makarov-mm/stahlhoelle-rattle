//! What a campaign consists of. The numbers of kinds, items and chambers are those of the game's
//! enums, which the C++ side checks when it compiles.

use crate::geometry::{Door, NOWHERE, Sector, Vec3, vec3};

pub type Step<T> = Result<T, &'static str>;

pub const LEVELS: usize = 9;

// The rooms are numbered in four groups: the first ones of all levels, as many others for each
// level, some extra ones and the stairwells.
pub const FIRST_ROOMS: usize = 118;
pub const EXTRA_PER_LEVEL: usize = 8;
pub const STAIRS_PER_LEVEL: usize = 3;
pub const EXTRA: usize = 2 * FIRST_ROOMS;
pub const STAIRS: usize = EXTRA + LEVELS * EXTRA_PER_LEVEL;
pub const ROOMS: usize = STAIRS + LEVELS * STAIRS_PER_LEVEL;

pub const DOORS: usize = 381;
pub const EXTRA_LOOPS: usize = 5;

pub mod stage {
    pub const BASE: usize = 0;
    pub const FOUNDRY: usize = 1;
    pub const TEMPLE: usize = 2;
    pub const GLACIER: usize = 3;
    pub const ORBITAL: usize = 4;
    pub const INFERNO: usize = 5;
    pub const RESERVOIR: usize = 6;
    pub const ARCHIVE: usize = 7;
    pub const CITADEL: usize = 8;
}

/// Whether a level is built of stone.
pub fn masonry(level: usize) -> bool {
    level == stage::TEMPLE || level == stage::INFERNO || level == stage::CITADEL
}

pub mod chamber {
    pub const WORKSHOP: u32 = 0;
    pub const GALLERY: u32 = 1;
    pub const LOFT: u32 = 2;
    pub const MACHINERY: u32 = 3;
    pub const VAULT: u32 = 4;
    pub const TANKS: u32 = 5;
    pub const STACKS: u32 = 6;
    pub const ARENA: u32 = 7;
    pub const PORTAL: u32 = 8;
    pub const POOL: u32 = 9;
    pub const FERRY: u32 = 10;
}

pub mod kind {
    pub const ENFORCER: u32 = 0;
    pub const DOG: u32 = 1;
    pub const GRUNT: u32 = 2;
    pub const KNIGHT: u32 = 3;
    pub const OGRE: u32 = 4;
    pub const FIEND: u32 = 5;
    pub const HELL_KNIGHT: u32 = 6;
    pub const SHAMBLER: u32 = 7;
    pub const SHALRATH: u32 = 8;
    pub const SCRAG: u32 = 9;
    pub const ZOMBIE: u32 = 10;
    pub const TARSPAWN: u32 = 11;
    pub const ROTFISH: u32 = 12;
    pub const CHTHON: u32 = 13;
    pub const OLD_ONE: u32 = 14;
    pub const COUNT: usize = 15;
}

/// The mutants from the capsules have three breeds of their own, counted from 1.
pub const MUTANTS: usize = 3;
/// The one that climbs walls. Some patrols are of this breed, too.
pub const CRAWLER: u32 = 3;

pub mod item {
    pub const SHOTGUN: u32 = 0;
    pub const HEALTH: u32 = 1;
    pub const SHELLS: u32 = 2;
    pub const NAILS: u32 = 3;
    pub const ROCKETS: u32 = 4;
    pub const CELLS: u32 = 5;
    pub const ARMOUR: u32 = 6;
    pub const SUPER_SHOTGUN: u32 = 7;
    pub const NAILGUN: u32 = 8;
    pub const SUPER_NAILGUN: u32 = 9;
    pub const GRENADE_LAUNCHER: u32 = 10;
    pub const ROCKET_LAUNCHER: u32 = 11;
    pub const THUNDERBOLT: u32 = 12;
    pub const WARD: u32 = 13;
    pub const KEYCARD: u32 = 14;
}

#[derive(Clone, Copy)]
pub struct Spawn {
    pub kind: u32,
    pub post: Vec3,
    pub beat: Vec3,
    pub guard: bool,
    pub crawler: bool,
}

impl Spawn {
    pub fn new(kind: u32, post: Vec3, beat: Vec3) -> Spawn {
        Spawn { kind, post, beat, guard: false, crawler: false }
    }

    /// Bosses, fish and the guards of a portal, which reinforcements don't copy.
    pub fn special(&self) -> bool {
        self.guard || self.kind == kind::ROTFISH || self.kind == kind::CHTHON || self.kind == kind::OLD_ONE
    }

    /// Whether this enemy has no beat.
    pub fn waits(&self) -> bool {
        self.post.x == self.beat.x && self.post.y == self.beat.y && self.post.z == self.beat.z
    }
}

#[derive(Clone, Copy)]
pub struct Pickup {
    pub item: u32,
    pub at: Vec3,
}

pub struct Plan {
    pub stage: usize,
    pub start: usize,
    pub foyer: usize,
    pub guard: usize,
    pub exit: usize,
    pub key: usize,
    pub pool: usize,
    pub ferry: usize,
    pub loft: usize,
    pub interior: Vec<usize>,
    pub links: Vec<Door>,
}

impl Plan {
    pub fn first_stair(&self) -> usize {
        STAIRS + self.stage * STAIRS_PER_LEVEL
    }
}

pub struct World {
    pub sectors: Vec<Sector>,
    pub doors: Vec<Door>,
    pub locks: [usize; LEVELS],
    pub goals: [Vec3; LEVELS],
    pub spawns: Vec<Spawn>,
    pub pickups: Vec<Pickup>,
}

impl World {
    pub fn new() -> World {
        World {
            sectors: vec![Sector::new(0, NOWHERE, 0.0, 0); ROOMS],
            doors: Vec::new(),
            locks: [0; LEVELS],
            goals: [vec3(0.0, 0.0, 0.0); LEVELS],
            spawns: Vec::new(),
            pickups: Vec::new(),
        }
    }
}
