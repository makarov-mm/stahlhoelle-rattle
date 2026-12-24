//! A game that somebody plays, as the worker keeps it from one request to the next: the campaign, a
//! challenge or a match. The game itself knows what can be seen of it, and changes some of that.

use crate::arms::{FULL_HEALTH, Kit};
use crate::challenge::Run;
use crate::contest::{BODIES, PARTICIPANTS};
use crate::enemies::{Enemy, Heard, MOST_SHOTS, Placement, Shot, Troop};
use crate::geometry::{Obstacle, Vec3, vec3};
use crate::loose::Clutter;
use crate::machines::Ride;
use crate::model::LEVELS;
use crate::place::Place;
use crate::rivals::Arena;

/// The rockets and grenades of the fighters that can fly at a time, and the backpacks that can lie about.
pub const MISSILES: usize = 6;
pub const PACKS: usize = 12;
/// The things that a challenge can put on a level.
pub const EXHIBITS: usize = 16;

/// What both sides know. The game may change it between two requests.
#[derive(Clone, Copy)]
pub struct Status {
    pub kit: Kit,
    /// A bit for each level whose key the player has found.
    pub keys: u32,
    /// The seconds for which nothing can hurt him, and those of play.
    pub protection: f32,
    pub elapsed: f32,
    /// How dark the picture has become after his death or in a portal, from 0 to 1.
    pub fade: f32,
    pub dead: bool,
    /// Whether he has stepped into a portal.
    pub complete: bool,
    /// The seconds until the pump stops, and how much of the metal has come down.
    pub pumping: f32,
    pub pouring: f32,
    /// The seconds for which the last message still stands.
    pub message: f32,
    /// A bit for the lamp of each level that is broken, and for each incubator that is open.
    pub broken: u32,
    pub open: u64,
    /// Where he stood in the last tick, unless he has just arrived.
    pub feet: Option<Vec3>,
}

/// What the difficulties multiply the health of the enemies and the player's wounds with, and the seconds for
/// which only a heavy blow can stop an enemy again.
const TOUGHNESS: [f32; DIFFICULTIES] = [0.72, 1.0, 1.22, 1.48];
const PAIN: [f32; DIFFICULTIES] = [0.6, 1.0, 1.35, 1.8];
const BRACE_TIME: [f32; DIFFICULTIES] = [0.0, 0.7, 1.1, 1.5];
pub const DIFFICULTIES: usize = 4;

/// What the game tells with a request.
#[derive(Clone, Copy)]
pub struct Orders {
    pub difficulty: usize,
    /// Where the player looks, which only counts in a match.
    pub yaw: f32,
    /// The time that the game has skipped since the last tick, which counts for the end of a match and for
    /// the clock of a challenge.
    pub skipped: f32,
}

/// The rules for a request, which follow from the difficulty and the challenge.
#[derive(Clone, Copy)]
pub struct Terms {
    pub orders: Orders,
    /// What multiplies the health of the enemies, and the reach of their eyes.
    pub toughness: f32,
    pub vigour: f32,
    pub sight: f32,
    pub pain: f32,
    pub brace_time: f32,
    /// Whether enemies come in waves, and whether there is some other mission than the portal.
    pub waves: bool,
    pub mission: bool,
    pub no_medkits: bool,
    /// Whether shots can be heard from afar.
    pub blackout: bool,
}

impl Terms {
    pub fn new(orders: Orders, run: &Option<Run>) -> Terms {
        let mut terms = Terms {
            orders,
            toughness: TOUGHNESS[orders.difficulty],
            vigour: 1.0,
            sight: 1.0,
            pain: PAIN[orders.difficulty],
            brace_time: BRACE_TIME[orders.difficulty],
            waves: false,
            mission: false,
            no_medkits: false,
            blackout: false,
        };
        if let Some(run) = run {
            terms.heed(run);
        }
        terms
    }

    /// Takes over the rules of a challenge.
    pub fn heed(&mut self, run: &Run) {
        self.vigour = run.vigour;
        self.sight = run.sight;
        self.waves = run.waves();
        self.mission = run.field();
        self.no_medkits = run.no_medkits;
        self.blackout = run.dark;
    }
}

/// A rocket or a grenade in flight.
#[derive(Clone, Copy)]
pub struct Missile {
    pub position: Vec3,
    pub velocity: Vec3,
    /// The seconds left. It doesn't fly at zero.
    pub life: f32,
    /// The seconds until the next wisp of smoke.
    pub trail: f32,
    pub grenade: bool,
    /// The fighter that it comes from. The player is number 0.
    pub owner: usize,
}

/// What a fallen enemy has left.
#[derive(Clone, Copy)]
pub struct Pack {
    pub at: Vec3,
    pub kind: u32,
    pub lies: bool,
}

/// A door that opens for whoever walks up to it.
#[derive(Clone, Copy)]
pub struct Leaf {
    pub opening: bool,
    /// How far it is open, from 0 to 1.
    pub part: f32,
}

/// The groups of what is drawn.
pub mod group {
    pub const ENEMY: usize = 0;
    pub const MUTANT: usize = 1;
    pub const BODY: usize = 2;
    pub const ITEM: usize = 3;
    pub const PACK: usize = 4;
    pub const THING: usize = 5;
    pub const MISSILE: usize = 6;
    pub const SHOT: usize = 7;
    pub const EXHIBIT: usize = 8;
}

pub struct Session {
    pub id: u32,
    /// The enemies of each level. They are gone while a battle goes on with them.
    pub troops: Vec<Option<Troop>>,
    /// For how many more seconds a shot in the dark can be heard from afar.
    pub noise: f32,
    /// The boxes in which shots hit the enemies, by the number of their spawn.
    pub bodies: Vec<Obstacle>,
    /// A match or a challenge.
    pub arena: Option<Arena>,
    pub run: Option<Run>,

    pub clutter: Clutter,
    pub missiles: [Missile; MISSILES],
    pub packs: [Pack; PACKS],
    /// How many backpacks there have been.
    pub dropped: usize,
    /// Whether each item is gone, and how many rounds are left in a box that somebody has opened.
    pub taken: Vec<bool>,
    pub rounds: Vec<u32>,
    /// Where something else will blow up.
    pub charges: Vec<Vec3>,
    /// Where the enemies stood in the last tick.
    pub tracks: Vec<Vec3>,

    pub doors: Vec<Leaf>,
    pub rides: Vec<Ride>,
    /// The damage to the glass of each incubator, and the seconds that something has grown in them.
    pub cracks: Vec<f32>,
    pub incubation: f32,

    /// The player's speed, and what explosions have added to it since his last step.
    pub pace: Vec3,
    pub shove: Vec3,
    /// The seconds until hot metal or a rotor hurts him again, and those without a round for any weapon.
    pub scald: f32,
    pub helpless: f32,
    /// The clock of everything that turns on the spot, and whether he knows what to do.
    pub spin: f32,
    pub briefed: bool,

    pub drawn: Drawn,
}

/// What the game knows of what it has to draw.
pub struct Drawn {
    /// By `group` and number.
    pub placements: Vec<Vec<Option<Placement>>>,
    /// How far each door's panel has risen.
    pub doors: Vec<f32>,
}

fn nobody(count: usize) -> Vec<Option<Placement>> {
    vec![None; count]
}

impl Drawn {
    pub fn nothing(place: &Place) -> Drawn {
        let count = place.spawns.len();
        let items = place.pickups.len();
        Drawn {
            placements: vec![
                nobody(count),
                nobody(PARTICIPANTS),
                nobody(PARTICIPANTS * BODIES),
                nobody(items),
                nobody(PACKS),
                nobody(place.props.len()),
                nobody(MISSILES),
                nobody(MOST_SHOTS),
                nobody(EXHIBITS),
            ],
            doors: vec![0.0; place.doors.len()],
        }
    }
}

fn troop(level: usize, count: usize) -> Troop {
    let (mut enemies, mut shots) = (Vec::new(), Vec::new());
    for _ in 0..count {
        enemies.push(Enemy::new());
    }
    for _ in 0..MOST_SHOTS {
        shots.push(Shot::none());
    }
    Troop { level, enemies, shots, waves: false, boss: None, boss_health: 1.0 }
}

impl Status {
    pub fn start() -> Status {
        Status {
            kit: Kit::bare(FULL_HEALTH),
            keys: 0,
            protection: 0.0,
            elapsed: 0.0,
            fade: 0.0,
            dead: false,
            complete: false,
            pumping: 0.0,
            pouring: 0.0,
            message: 0.0,
            broken: 0,
            open: 0,
            feet: None,
        }
    }
}

impl Session {
    /// Whether this game can go on on a level, which has to belong to the same campaign or arena.
    pub fn fits(&self, place: &Place) -> bool {
        self.bodies.len() == place.spawns.len()
            && self.clutter.things.len() == place.props.len()
            && self.taken.len() == place.pickups.len()
            && self.rides.len() == place.lifts.len()
            && self.cracks.len() == place.pods.len()
    }

    /// A new game, before anything has happened.
    pub fn new(id: u32, place: &Place) -> Session {
        let nowhere = vec3(0.0, -100.0, 0.0);
        let still = vec3(0.0, 0.0, 0.0);
        let mut troops = Vec::new();
        for level in 0..LEVELS {
            troops.push(Some(troop(level, place.patrols[level].len())));
        }
        let missile =
            Missile { position: still, velocity: still, life: 0.0, trail: 0.0, grenade: false, owner: 0 };
        Session {
            id,
            troops,
            noise: 0.0,
            bodies: vec![Obstacle { lo: nowhere, hi: nowhere }; place.spawns.len()],
            arena: None,
            run: None,
            clutter: Clutter::new(place),
            missiles: [missile; MISSILES],
            packs: [Pack { at: still, kind: 0, lies: false }; PACKS],
            dropped: 0,
            taken: vec![false; place.pickups.len()],
            rounds: vec![0; place.pickups.len()],
            charges: Vec::new(),
            tracks: Vec::new(),
            doors: vec![Leaf { opening: false, part: 0.0 }; place.doors.len()],
            rides: vec![Ride::start(); place.lifts.len()],
            cracks: vec![0.0; place.pods.len()],
            incubation: 0.0,
            pace: still,
            shove: still,
            scald: 0.0,
            helpless: 0.0,
            spin: 0.0,
            briefed: false,
            drawn: Drawn::nothing(place),
        }
    }
}

/// Something that the game shows for a moment. The two vectors and the number mean something else for each
/// kind.
#[derive(Clone, Copy)]
pub struct Effect {
    /// One of `effect`.
    pub kind: u32,
    pub at: Vec3,
    pub way: Vec3,
    pub value: f32,
}

/// The kinds of effects.
pub mod effect {
    /// A wound, and where it bleeds to. The number is the fluid.
    pub const BLOOD: u32 = 0;
    /// So many sparks off a surface, or bits out of it, with its normal.
    pub const SPARKS: u32 = 1;
    pub const SPLINTERS: u32 = 2;
    /// A wisp of a size.
    pub const SMOKE: u32 = 3;
    /// A shot that goes on from a wall.
    pub const RICOCHET: u32 = 4;
    /// A shot from one point to another, and the arc of the thunderbolt.
    pub const TRACER: u32 = 5;
    pub const ARC: u32 = 6;
    /// An explosion with a radius.
    pub const BURST: u32 = 7;
    /// An empty shell with its speed.
    pub const SHELL: u32 = 8;
    /// The glass of an incubator, with its normal. The number tells whether the mutant is grown up.
    pub const CRACK: u32 = 9;
    pub const BREACH: u32 = 10;
    /// A light with a colour, which goes out in some seconds.
    pub const FLASH: u32 = 11;
    /// A scorched spot on a surface, with its normal and its size.
    pub const SCORCH: u32 = 12;
    /// A light with a colour for a single tick.
    pub const GLOW: u32 = 13;
}

/// What the player is told. Some messages have a number that says more.
pub mod message {
    pub const BRIEFING: u32 = 1; // The level.
    pub const ROUNDS: u32 = 2; // The kind of ammunition.
    pub const WEAPON: u32 = 3;
    pub const HEALTH: u32 = 4;
    pub const ARMOUR: u32 = 5;
    pub const WARD: u32 = 6;
    pub const KEY: u32 = 7;
    pub const BACKPACK: u32 = 8;
    pub const BREACH: u32 = 9;
    pub const START_POUR: u32 = 10;
    pub const GUARDS: u32 = 11;
    pub const FIND_KEY: u32 = 12;
    pub const LOCKED: u32 = 13; // The level.
    // In a match.
    pub const SPOIL: u32 = 14; // The item.
    pub const TURNED: u32 = 15; // The fighter.
    pub const FELL: u32 = 16;
    pub const FRAGGED: u32 = 17; // The victim, and 8 times the one who did it.
    // In a challenge.
    pub const SURGE: u32 = 18;
    pub const POWER_FAILURE: u32 = 19;
    pub const SUPPLIES: u32 = 20;
}

/// What the sound of something picked up is: the numbers of the game's `Take`.
pub mod take {
    pub const HEALTH: u32 = 0;
    pub const ARMOUR: u32 = 1;
    pub const AMMO: u32 = 2;
    pub const WEAPON: u32 = 3;
    pub const KEY: u32 = 4;
    pub const WARD: u32 = 5;
}

/// What has happened in a request.
pub struct Report {
    /// What the player has suffered, and where the last of it came from.
    pub damage: f32,
    pub from: Option<Vec3>,
    pub scalded: bool,
    /// Whether he has wounded somebody, and killed somebody.
    pub struck: bool,
    pub felled: bool,
    /// How explosions have jolted his view, in radians.
    pub jolt: f32,
    pub kills: u32,
    /// The items of the campaign that he has picked up for good.
    pub items: u32,
    /// The locked door that he has tried to open.
    pub refused: Option<usize>,
    /// Whether he has another weapon in his hands, and the one that he has put away for a new one.
    pub raised: bool,
    pub stowed: Option<usize>,
    pub message: Option<(u32, u32)>,
    pub takes: Vec<u32>,
    pub heard: Vec<Heard>,
    /// Where enemies have set their feet, and whether they were heavy.
    pub steps: Vec<(Vec3, bool)>,
    pub effects: Vec<Effect>,
    /// The weapons that bots have fired, and where. Then what they have stepped on.
    pub volleys: Vec<(usize, Vec3)>,
    pub treads: Vec<(u32, Vec3)>,
    /// Whether the player has appeared in a match.
    pub started: bool,
    /// Whether the siren of a challenge has gone off.
    pub siren: bool,
    /// What is drawn in another way, by `group` and number, and the enemies whose boxes have changed.
    pub drawn: Vec<(usize, usize)>,
    pub bodies: Vec<usize>,
}

impl Report {
    pub fn new() -> Report {
        Report {
            damage: 0.0,
            from: None,
            scalded: false,
            struck: false,
            felled: false,
            jolt: 0.0,
            kills: 0,
            items: 0,
            refused: None,
            raised: false,
            stowed: None,
            message: None,
            takes: Vec::new(),
            heard: Vec::new(),
            steps: Vec::new(),
            effects: Vec::new(),
            volleys: Vec::new(),
            treads: Vec::new(),
            started: false,
            siren: false,
            drawn: Vec::new(),
            bodies: Vec::new(),
        }
    }
}
