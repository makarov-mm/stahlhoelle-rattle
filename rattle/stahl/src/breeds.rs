//! What all enemies of one kind have in common. The game has the table of their models, sizes and
//! health, and this file has the one of what they do.

use crate::model::{CRAWLER, MUTANTS, kind};

/// The numbers of the game's `Act`: what an enemy can be seen doing.
pub mod act {
    pub const STAND: usize = 0;
    pub const WALK: usize = 1;
    pub const RUN: usize = 2;
    pub const ATTACK: usize = 3;
    pub const PAIN: usize = 4;
    pub const DEATH: usize = 5;
    pub const COUNT: usize = 6;
}

/// The models have ten key frames a second. The game draws three pictures for each.
const KEYS: f32 = 10.0;
pub const PICTURES: u32 = 3;
/// The key frames of a mutant that jumps out of its capsule.
const LEAP: u32 = 6;
/// A guard's burst replays a part of the attack and releases two bolts.
const BURST: [u32; 14] = [0, 1, 2, 3, 4, 5, 6, 7, 4, 5, 6, 7, 8, 9];
const NEVER: u32 = 99;

#[derive(Clone, Copy)]
pub enum Strike {
    /// A straight shot.
    Bolt,
    /// Lobbed. It bursts where it lands.
    Grenade,
    /// At arm's length.
    Bite,
}

/// How an enemy moves and fights.
#[derive(Clone, Copy)]
pub struct Manner {
    /// In metres a second.
    pub walk: f32,
    pub run: f32,
    /// The height of the eyes.
    pub eyes: f32,
    pub strike: Strike,
    pub damage: f32,
    /// Of what it shoots.
    pub speed: f32,
    /// The steps of the attack in which it strikes.
    pub release: [u32; 2],
    /// The seconds between two attacks.
    pub pause: f32,
}

impl Manner {
    /// Whether it can only hurt those whom it reaches.
    pub fn bites(&self) -> bool {
        match self.strike {
            Strike::Bite => true,
            _ => false,
        }
    }

    pub fn lobs(&self) -> bool {
        match self.strike {
            Strike::Grenade => true,
            _ => false,
        }
    }
}

/// A row of the tables below.
const fn row(
    walk: f32,
    run: f32,
    eyes: f32,
    strike: Strike,
    damage: f32,
    speed: f32,
    release: [u32; 2],
    pause: f32,
) -> Manner {
    Manner { walk, run, eyes, strike, damage, speed, release, pause }
}

/// By `kind`.
const MANNERS: [Manner; kind::COUNT] = [
    row(0.8, 3.8, 1.5, Strike::Bolt, 12.0, 19.0, [5, 9], 1.3),        // Enforcer
    row(1.0, 6.2, 0.6, Strike::Bite, 8.0, 0.0, [3, NEVER], 0.5),      // Dog
    row(0.9, 3.4, 1.5, Strike::Bolt, 7.0, 34.0, [4, NEVER], 1.0),     // Grunt
    row(1.0, 4.6, 1.5, Strike::Bite, 14.0, 0.0, [6, NEVER], 0.6),     // Knight
    row(0.8, 2.6, 1.8, Strike::Grenade, 35.0, 14.0, [2, NEVER], 1.6), // Ogre
    row(1.2, 6.6, 1.2, Strike::Bite, 22.0, 0.0, [9, NEVER], 0.4),     // Fiend
    row(1.0, 4.2, 1.6, Strike::Bolt, 10.0, 16.0, [5, 7], 1.4),        // Hell knight
    row(1.0, 3.6, 2.6, Strike::Bolt, 18.0, 60.0, [5, 8], 1.8),        // Shambler
    row(0.8, 2.8, 1.5, Strike::Bolt, 26.0, 13.0, [7, NEVER], 1.5),    // Shalrath
    row(0.9, 3.8, 1.6, Strike::Bolt, 12.0, 17.0, [5, 9], 1.7),        // Scrag
    row(0.65, 2.1, 1.25, Strike::Bolt, 13.0, 12.0, [10, NEVER], 1.4), // Zombie
    row(1.2, 5.5, 0.7, Strike::Bite, 12.0, 0.0, [3, NEVER], 0.65),    // Tarspawn
    row(0.8, 2.1, 0.4, Strike::Bite, 5.0, 0.0, [5, 12], 0.9),         // Rotfish
    row(0.0, 0.0, 4.4, Strike::Bolt, 28.0, 13.0, [7, 17], 1.6),       // Chthon
    row(0.0, 0.0, 3.8, Strike::Bolt, 23.0, 17.0, [5, 11], 1.4),       // Old One
];

/// The three kinds of mutants from the capsules. The last is the crawler.
const MUTANT_MANNERS: [Manner; MUTANTS] = [
    row(1.4, 5.8, 1.52, Strike::Bite, 16.0, 0.0, [4, NEVER], 0.52),
    row(1.6, 6.5, 0.75, Strike::Bite, 10.0, 0.0, [4, NEVER], 0.44),
    row(1.7, 6.1, 0.54, Strike::Bite, 8.0, 0.0, [4, NEVER], 0.75),
];

pub fn manner(kind: u32) -> Manner {
    MANNERS[kind as usize]
}

/// What the game tells about a kind of enemies.
#[derive(Clone, Copy)]
pub struct Build {
    /// The number of key frames of each act.
    pub keys: [u32; act::COUNT],
    pub health: f32,
    /// Half the width of its body.
    pub half: f32,
    pub height: f32,
}

#[derive(Clone, Copy)]
pub struct Breed {
    pub build: Build,
    pub manner: Manner,
    bursts: bool,
}

/// The key frame that is on after some seconds.
pub fn key_at(clock: f32) -> u32 {
    (clock * KEYS) as u32
}

/// The picture that is on after some seconds.
pub fn picture_at(clock: f32) -> u32 {
    (clock * KEYS * PICTURES as f32) as u32
}

impl Breed {
    /// The number of pictures before those of an act.
    pub fn first(&self, act: usize) -> u32 {
        let mut sum = 0;
        for i in 0..act {
            sum += self.build.keys[i] * PICTURES;
        }
        sum
    }

    pub fn pictures(&self) -> u32 {
        self.first(act::COUNT)
    }

    /// The picture of an act after some seconds. Standing, walking and running repeat, and the rest
    /// stops at its end.
    pub fn picture(&self, act: usize, clock: f32) -> u32 {
        let count = self.build.keys[act] * PICTURES;
        let at = picture_at(clock);
        let shown = if act <= act::RUN {
            at % count
        } else if at < count {
            at
        } else {
            count - 1
        };
        self.first(act) + shown
    }

    /// The number of steps in an attack.
    pub fn steps(&self) -> u32 {
        if self.bursts { BURST.len() as u32 } else { self.build.keys[act::ATTACK] }
    }

    /// The key frame that a step of the attack shows.
    pub fn key(&self, step: u32) -> u32 {
        if self.bursts { BURST[step as usize] } else { step }
    }
}

/// All breeds: those of the patrols by `kind`, and then the mutants.
pub struct Breeds(Vec<Breed>);

impl Breeds {
    pub fn new(builds: &[Build]) -> Breeds {
        let mut all = Vec::new();
        for i in 0..builds.len() {
            let manner = if i < kind::COUNT { MANNERS[i] } else { MUTANT_MANNERS[i - kind::COUNT] };
            all.push(Breed { build: builds[i], manner, bursts: i == kind::ENFORCER as usize });
        }
        Breeds(all)
    }

    /// The breed of a patrol, or of the mutant that has taken its number. Mutants count from 1.
    pub fn of(&self, kind: u32, mutant: u32) -> &Breed {
        let number = if mutant > 0 { kind::COUNT + mutant as usize - 1 } else { kind as usize };
        &self.0[number]
    }

    pub fn crawler(&self) -> &Breed {
        self.of(0, CRAWLER)
    }

    /// The first picture of an enemy. Those of the mutants follow the ones of the patrol whose number
    /// they have.
    pub fn base(&self, kind: u32, mutant: u32) -> u32 {
        if mutant == 0 {
            return 0;
        }
        let each = self.of(kind, 1).pictures() + LEAP * PICTURES;
        self.of(kind, 0).pictures() + (mutant - 1) * each
    }

    /// The picture of a mutant in some part of its leap out of the capsule.
    pub fn leap(&self, mutant: u32, part: f32) -> u32 {
        let count = LEAP * PICTURES;
        let at = (part * count as f32) as u32;
        self.of(0, mutant).pictures() + if at < count { at } else { count - 1 }
    }
}
