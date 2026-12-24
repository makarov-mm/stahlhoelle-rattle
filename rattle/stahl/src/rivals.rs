//! The fighters of a deathmatch between two ticks, and what they have done in one. Number 0 is the
//! player, whom the game moves. The others are bots.

use crate::arms::{FULL_HEALTH, Kit};
use crate::canvas::Pump;
use crate::enemies::{Placement, Way};
use crate::geometry::{Vec3, vec3};
use crate::random::Random;

/// How long a bot remembers where it has noticed somebody, in seconds.
pub const MEMORY: f32 = 4.0;

/// A place behind something that stops shots.
#[derive(Clone, Copy)]
pub struct Cover {
    pub shelter: Vec3,
    /// The place next to it from which the enemy can be seen.
    pub edge: Vec3,
    /// The seconds until the bot gives it up, and those that it has waited there.
    pub left: f32,
    pub waited: f32,
    /// Whether it steps out to the edge.
    pub peeking: bool,
}

/// What a bot knows and wants. Times are in seconds.
pub struct Mind {
    /// How long it is until the bot decides again.
    pub pause: f32,
    /// Whom it sees, and how long it has aimed at him.
    pub target: Option<usize>,
    pub aimed: f32,
    /// Where it has noticed somebody, who that was, and how long it still thinks of it.
    pub contact: Vec3,
    pub suspect: Option<usize>,
    pub memory: f32,
    /// Where it wants to go while the search for a way still goes on.
    pub wish: Option<Vec3>,
    /// Where it goes.
    pub goal: Vec3,
    pub way: Way,
    /// How long it goes there whatever comes to its mind, and how long it has been stuck.
    pub detour: f32,
    pub stuck: f32,
    /// Where it goes as long as it knows of nobody, and for how long.
    pub patrol: Vec3,
    pub patrolling: f32,
    /// The contact that it goes around, and the place beside it where it goes.
    pub flank: Option<(Vec3, Vec3)>,
    /// Whether it looks for a medkit until it has recovered, and whether it knows of one.
    pub hurt: bool,
    pub retreating: bool,
    pub cover: Option<Cover>,
    /// How long it doesn't look for cover, and who has hit it since the last tick.
    pub exposed: f32,
    pub hit_by: Option<usize>,
    /// The shots since it last stepped aside.
    pub burst: u32,
}

impl Mind {
    pub fn new() -> Mind {
        let nowhere = vec3(0.0, 0.0, 0.0);
        Mind {
            pause: 0.0,
            target: None,
            aimed: 0.0,
            contact: nowhere,
            suspect: None,
            memory: 0.0,
            wish: None,
            goal: nowhere,
            way: Way::new(Vec::new()),
            detour: 0.0,
            stuck: 0.0,
            patrol: nowhere,
            patrolling: 0.0,
            flank: None,
            hurt: false,
            retreating: false,
            cover: None,
            exposed: 0.0,
            hit_by: None,
            burst: 0,
        }
    }

    /// Takes note of somebody.
    pub fn notice(&mut self, who: usize, at: Vec3) {
        self.suspect = Some(who);
        self.contact = at;
        self.memory = MEMORY;
    }
}

pub struct Fighter {
    pub feet: Vec3,
    pub yaw: f32,
    pub kit: Kit,
    pub moving: bool,
    /// The seconds that he has run, and the metres since he was last heard.
    pub gait: f32,
    pub stride: f32,
    /// The seconds until he is back, until he can be hurt, and until he can shoot.
    pub away: f32,
    pub shield: f32,
    pub reload: f32,
    pub infected: bool,
    /// The seconds that he still takes to change into a mutant.
    pub changing: f32,
    pub frags: i32,
    pub deaths: usize,
    pub mind: Mind,
}

impl Fighter {
    /// Somebody who appears in the first tick.
    pub fn new() -> Fighter {
        Fighter {
            feet: vec3(0.0, 0.0, 0.0),
            yaw: 0.0,
            kit: Kit::bare(FULL_HEALTH),
            moving: false,
            gait: 0.0,
            stride: 0.0,
            away: 1.0,
            shield: 0.0,
            reload: 0.0,
            infected: false,
            changing: 0.0,
            frags: 0,
            deaths: 0,
            mind: Mind::new(),
        }
    }

    pub fn alive(&self) -> bool {
        self.away <= 0.0
    }
}

/// Somebody who has fallen.
#[derive(Clone, Copy)]
pub struct Body {
    pub feet: Vec3,
    pub yaw: f32,
    /// The seconds since then.
    pub age: f32,
    /// How fast it drops, in metres a second.
    pub speed: f32,
}

/// Something to pick up, which comes back after a while.
#[derive(Clone, Copy)]
pub struct Supply {
    /// Its number in the campaign.
    pub number: usize,
    pub item: u32,
    pub at: Vec3,
    pub room: usize,
    /// Whether bots can get there.
    pub open: bool,
    /// The seconds until it is there again.
    pub wait: f32,
}

/// A match.
pub struct Arena {
    /// Whether the fallen turn into mutants once there is one.
    pub infection: bool,
    pub outbreak: bool,
    /// How well the bots aim, from 0 to 2.
    pub skill: usize,
    pub fighters: Vec<Fighter>,
    pub bodies: Vec<Body>,
    /// Where fighters can appear, and where one of the bots likes to stand.
    pub starts: Vec<Vec3>,
    pub perches: Vec<Vec3>,
    pub supplies: Vec<Supply>,
    /// The pump hall, if the match takes place around it.
    pub hall: Option<Pump>,
    pub random: Random,
    pub begun: bool,
    /// The seconds since the start and until the end.
    pub clock: f32,
    pub left: f64,
    /// The seconds for which nobody has had the player in his sights.
    pub quiet: f32,
}

/// A shot of a bot. The game finds out what it hits.
#[derive(Clone, Copy)]
pub struct Shot {
    pub who: usize,
    pub weapon: usize,
    pub feet: Vec3,
    pub forward: Vec3,
    pub right: Vec3,
}

/// The groups of what is drawn.
pub mod group {
    pub const BOT: u32 = 0;
    pub const MUTANT: u32 = 1;
    pub const BODY: u32 = 2;
    pub const SUPPLY: u32 = 3;
}

/// What has happened in a tick or after a shot.
pub struct Outcome {
    /// What the player suffers, and where that comes from.
    pub damage: f32,
    pub from: Option<Vec3>,
    /// The first one who has turned into a mutant.
    pub carrier: Option<usize>,
    /// Who has fallen, and by whose hand.
    pub falls: Vec<(usize, Option<usize>)>,
    /// What bots have stepped on, and where.
    pub steps: Vec<(u32, Vec3)>,
    pub shots: Vec<Shot>,
    /// The items that the player has picked up.
    pub items: Vec<u32>,
    /// Whether the player has a new start.
    pub started: bool,
    /// How things are drawn from now on, by `group` and number.
    pub drawn: Vec<(u32, usize, Placement)>,
}

impl Outcome {
    pub fn new() -> Outcome {
        Outcome {
            damage: 0.0,
            from: None,
            carrier: None,
            falls: Vec::new(),
            steps: Vec::new(),
            shots: Vec::new(),
            items: Vec::new(),
            started: false,
            drawn: Vec::new(),
        }
    }
}
