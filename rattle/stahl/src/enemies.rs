//! The enemies of a level as the game keeps them between two ticks, and what they have done in one.

use crate::geometry::{Obstacle, Vec3, vec3};

/// The numbers of the game's `Garrison::Mode`.
pub mod mode {
    pub const DUTY: u32 = 0;
    pub const HUNT: u32 = 1;
    pub const ATTACK: u32 = 2;
    pub const PAIN: u32 = 3;
    pub const DYING: u32 = 4;
    pub const DEAD: u32 = 5;
    pub const EVADE: u32 = 6;
    pub const TRAVERSE: u32 = 7;
    pub const COUNT: usize = 8;
}

/// The numbers of the game's `Noise`.
pub mod noise {
    pub const ATTACK: u32 = 0;
    pub const PAIN: u32 = 1;
    pub const DEATH: u32 = 2;
    pub const ALERT: u32 = 3;
    pub const BLAST: u32 = 4;
    pub const BOUNCE: u32 = 5;
    pub const RICOCHET: u32 = 6;
    pub const BREACH: u32 = 7;
}

/// The bolts and grenades that can fly at a time.
pub const MOST_SHOTS: usize = 8;

/// The points that an enemy still has to pass.
pub struct Way {
    points: Vec<Vec3>,
    /// The number of points that it has passed.
    passed: usize,
}

impl Way {
    pub fn new(points: Vec<Vec3>) -> Way {
        Way { points, passed: 0 }
    }

    pub fn len(&self) -> usize {
        self.points.len() - self.passed
    }

    pub fn is_empty(&self) -> bool {
        self.len() == 0
    }

    pub fn point(&self, number: usize) -> Vec3 {
        self.points[self.passed + number]
    }

    pub fn pass(&mut self, count: usize) {
        self.passed += count;
    }

    pub fn clear(&mut self) {
        *self = Way::new(Vec::new());
    }
}

pub struct Enemy {
    /// A `mode`.
    pub mode: u32,
    pub position: Vec3,
    pub yaw: f32,
    /// The picture of the model, counted through all acts.
    pub picture: u32,
    /// Whether it has taken up its post yet.
    pub placed: bool,
    /// Whether it is on its way from the post to the other end of its beat.
    pub outbound: bool,
    pub moving: bool,
    /// Whether it has noticed the player.
    pub aware: bool,
    /// The seconds since the present act began.
    pub clock: f32,
    /// The seconds left of a pause on its beat, or until it can step aside or climb again.
    pub rest: f32,
    /// The seconds until its next attack, and until it looks up its way again.
    pub cooldown: f32,
    pub replan: f32,
    pub health: f32,
    /// The seconds for which a wound still shows.
    pub struck: f32,
    /// Damage since the last stagger, and seconds of resistance to another.
    pub shaken: f32,
    pub braced: f32,
    /// Metres since the last footstep.
    pub tread: f32,
    /// The strikes of the present attack.
    pub strikes: u32,
    /// Which mutant has taken this number, counted from 1. 0 is the patrol itself.
    pub mutant: u32,
    /// The seconds left of its leap out of the capsule, and where that began.
    pub leap: f32,
    pub leap_from: Vec3,
    pub way: Way,
}

impl Enemy {
    pub fn new() -> Enemy {
        Enemy {
            mode: mode::DUTY,
            position: vec3(0.0, 0.0, 0.0),
            yaw: 0.0,
            picture: 0,
            placed: false,
            outbound: true,
            moving: false,
            aware: false,
            clock: 0.0,
            rest: 0.0,
            cooldown: 0.0,
            replan: 0.0,
            health: 0.0,
            struck: 0.0,
            shaken: 0.0,
            braced: 0.0,
            tread: 0.0,
            strikes: 0,
            mutant: 0,
            leap: 0.0,
            leap_from: vec3(0.0, 0.0, 0.0),
            way: Way::new(Vec::new()),
        }
    }

    pub fn alive(&self) -> bool {
        self.mode != mode::DYING && self.mode != mode::DEAD
    }

    /// Whether others have to walk around it.
    pub fn stands(&self) -> bool {
        self.placed && self.alive()
    }
}

/// A bolt or a grenade in flight.
#[derive(Clone, Copy)]
pub struct Shot {
    pub position: Vec3,
    pub velocity: Vec3,
    /// The seconds left. It doesn't fly at zero.
    pub life: f32,
    pub damage: f32,
    pub grenade: bool,
    /// The kind of enemy that it comes from.
    pub owner: u32,
}

impl Shot {
    pub fn none() -> Shot {
        let nowhere = vec3(0.0, 0.0, 0.0);
        Shot { position: nowhere, velocity: nowhere, life: 0.0, damage: 0.0, grenade: false, owner: 0 }
    }
}

/// The enemies of one level with what flies between them and the player.
pub struct Troop {
    pub level: usize,
    /// In the order of the level's patrols.
    pub enemies: Vec<Enemy>,
    pub shots: Vec<Shot>,
    /// Whether only those are there who have been called for a wave.
    pub waves: bool,
    /// The number of the boss of a wave, and its health at the start.
    pub boss: Option<usize>,
    pub boss_health: f32,
}

/// What the game decides.
#[derive(Clone, Copy)]
pub struct Rules {
    /// What the difficulty and the kind of game multiply the enemies' health with.
    pub toughness: f32,
    pub vigour: f32,
    /// What it multiplies the reach of their eyes with.
    pub sight: f32,
    /// For how many more seconds a shot in the dark can be heard from afar.
    pub noise: f32,
    /// Seconds of resistance after a stagger. On Easy every wound stops an enemy.
    pub brace_time: f32,
}

/// Where something is drawn, with the directions of its axes.
#[derive(Clone, Copy, PartialEq)]
pub struct Placement {
    pub shown: bool,
    pub picture: u32,
    /// The room that it is drawn in, or none for all.
    pub room: Option<usize>,
    pub origin: Vec3,
    pub x: Vec3,
    pub y: Vec3,
    pub z: Vec3,
}

impl Placement {
    pub fn hidden() -> Placement {
        Placement {
            shown: false,
            picture: 0,
            room: None,
            origin: vec3(0.0, 0.0, 0.0),
            x: vec3(1.0, 0.0, 0.0),
            y: vec3(0.0, 1.0, 0.0),
            z: vec3(0.0, 0.0, 1.0),
        }
    }

    /// A direction in the space of the model, turned and stretched as this is.
    pub fn turned(&self, v: Vec3) -> Vec3 {
        self.x.scale(v.x).add(self.y.scale(v.y)).add(self.z.scale(v.z))
    }

    /// The opposite of `turned`.
    pub fn local(&self, v: Vec3) -> Vec3 {
        vec3(
            v.dot(self.x) / self.x.dot(self.x),
            v.dot(self.y) / self.y.dot(self.y),
            v.dot(self.z) / self.z.dot(self.z),
        )
    }
}

/// How an enemy is drawn, and the box in which shots hit it.
#[derive(Clone, Copy)]
pub struct Pose {
    pub placement: Placement,
    pub body: Obstacle,
}

/// Something that can be heard.
#[derive(Clone, Copy)]
pub struct Heard {
    /// A `noise`.
    pub noise: u32,
    pub at: Vec3,
    /// The voice of an enemy, if it is one's.
    pub voice: u32,
}

/// What has happened in a tick or after a shot.
pub struct Events {
    /// What the player suffers, and where the last of it came from.
    pub damage: f32,
    pub from: Option<Vec3>,
    pub heard: Vec<Heard>,
    /// Where feet landed and whether they were heavy.
    pub steps: Vec<(Vec3, bool)>,
    /// Where grenades have landed, and how much damage they do.
    pub bursts: Vec<(Vec3, f32)>,
    /// The kinds of those who have fallen, and where.
    pub falls: Vec<(u32, Vec3)>,
    /// Where a blast has wounded somebody, and whether a mutant.
    pub wounds: Vec<(Vec3, bool)>,
}

impl Events {
    pub fn new() -> Events {
        Events {
            damage: 0.0,
            from: None,
            heard: Vec::new(),
            steps: Vec::new(),
            bursts: Vec::new(),
            falls: Vec::new(),
            wounds: Vec::new(),
        }
    }
}
