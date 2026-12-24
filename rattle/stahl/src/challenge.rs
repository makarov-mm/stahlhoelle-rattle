//! The rules of the challenges: what a wave, a floor or a mission brings, what can be bought or chosen after
//! it, and when a run is over.

use crate::arms::{ARMOUR_SUIT, FULL_HEALTH, Kit, SHELLS, weapon};
use crate::geometry::{Vec3, between, high, low, vec3};
use crate::model::LEVELS;
use crate::play::Play;
use crate::random::Random;
use crate::wave::Call;

/// The kinds of challenges: the numbers of the game's `GameType`, which also has the matches.
pub mod trial {
    pub const SURVIVAL: usize = 0;
    pub const BLACKOUT: usize = 1;
    pub const EXPEDITION: usize = 2;
    pub const DAILY: usize = 3;
    pub const BOSS_RUSH: usize = 4;
    pub const EXTRACTION: usize = 5;
    pub const COUNT: usize = 6;
}

/// Why a run is over.
pub mod outcome {
    pub const FELL: u32 = 1;
    pub const NO_SPAWN: u32 = 2;
    pub const NO_LOCKS: u32 = 3;
    pub const LOCKDOWN: u32 = 4;
    pub const BOSSES: u32 = 5;
    pub const DAILY: u32 = 6;
    pub const EVACUATED: u32 = 7;
}

/// What an expedition offers after each floor. The first three can also be chosen before a run.
pub mod perk {
    pub const LEECH: usize = 0;
    pub const RELOAD: usize = 1;
    pub const REPAIR: usize = 2;
    pub const ARMOUR: usize = 3;
    pub const SUPPLY: usize = 4;
    pub const WARD: usize = 5;
    pub const VAMPIRE: usize = 6;
    pub const SALVAGE: usize = 7;
    pub const PACT: usize = 8;
    pub const OVERDRIVE: usize = 9;
}

/// The rules of a daily challenge, which take turns.
mod rule {
    pub const NO_MEDKITS: u32 = 0;
    pub const DOUBLE_HEALTH: u32 = 1;
    pub const QUICK_RELOAD: u32 = 2;
    pub const COUNT: u32 = 4;
}

pub const LIMIT: f64 = 720.0; // The seconds of an extraction,
const LOCKDOWN: f64 = 60.0; // and the last of them.
const BOSSES: u32 = 5;
const DRAIN: f32 = 1.6; // Percent of the lamp's battery in a second.
const RECHARGE: f32 = 3.2;
const DARK: f32 = 0.32; // The share of their sight that enemies have without the lamp.
const ALARMED: f32 = 2.0; // What the lockdown multiplies it with.
const FASTEST: f32 = 0.45; // The least part of a weapon's time to reload that perks leave.
const FASTER: f32 = 0.15; // What each of them takes away.
const WARD: f32 = 30.0; // Seconds.
const TRUCE: f32 = 2.0; // Those for which nobody can hurt the player once a wave has begun.
/// The credits for help, ammunition, armour and a new weapon.
const PRICES: [u32; 4] = [30, 40, 50, 100];

/// What the player has chosen.
#[derive(Clone, Copy)]
pub struct Trial {
    pub kind: usize,
    pub seed: u32,
    pub level: usize,
    /// One of the first perks counted from 1, or 0.
    pub gift: usize,
    /// The first wave, which is 1 but for the checks.
    pub wave: u32,
    /// Where he arrives.
    pub arrival: Vec3,
}

/// A challenge that somebody plays.
pub struct Run {
    pub kind: usize,
    pub seed: u32,
    pub level: usize,
    pub arrival: Vec3,
    /// Both counted from 1.
    pub floor: u32,
    pub wave: u32,
    pub kills: u32,
    /// Those since the last tick.
    pub fresh: u32,
    /// The last floor or wave that is over.
    pub cleared: u32,
    pub credits: u32,
    pub loot: u32,
    pub seconds: f64,
    /// Whether the player has won, and the `outcome`, once the run is over.
    pub end: Option<(bool, u32)>,
    /// Whether the next wave or floor hasn't begun yet, and whether the player is in the shop.
    pub between: bool,
    pub shopping: bool,
    pub choices: [usize; 3],

    /// How often he has each kind of help: health for a kill, a faster hand, armour that grows, supplies for
    /// kills, and the curses that come with some of it.
    pub leech: u32,
    pub haste: u32,
    pub repair: u32,
    pub salvage: u32,
    pub curses: u32,
    /// The seconds since armour has grown.
    pub mending: f32,

    /// The places of a mission, and how many of them he has been to.
    pub targets: Vec<Vec3>,
    pub done: usize,
    /// What is left in the battery of his lamp, in percent, and whether it is on.
    pub charge: f32,
    pub light: bool,

    /// What comes with the wave, and the wave that this is about.
    pub event: u32,
    pub eventful: u32,
    /// The seconds since the last strike of a boss, and where the next one goes.
    pub threat: f32,
    pub strike: Vec3,
    /// Those until the siren goes off again.
    pub calm: f32,

    /// What the rules multiply the health of the enemies, the reach of their eyes and the time to reload with.
    pub vigour: f32,
    pub sight: f32,
    pub reload: f32,
    pub no_medkits: bool,
    /// Whether it is dark, so that shots can be heard from afar.
    pub dark: bool,
}

/// The part of the time to reload that some perks leave.
fn hurried(haste: u32) -> f32 {
    high(FASTEST, 1.0 - haste as f32 * FASTER)
}

impl Run {
    fn new(it: &Trial) -> Run {
        let day = it.kind == trial::DAILY;
        let rule = if day { it.seed % rule::COUNT } else { rule::COUNT };
        let gift = if day { 0 } else { it.gift };
        let haste = (gift == perk::RELOAD + 1) as u32;
        Run {
            kind: it.kind,
            seed: it.seed,
            level: it.level,
            arrival: it.arrival,
            floor: 1,
            wave: it.wave,
            kills: 0,
            fresh: 0,
            cleared: 0,
            credits: 0,
            loot: 0,
            seconds: 0.0,
            end: None,
            between: false,
            shopping: false,
            choices: [0; 3],
            leech: (gift == perk::LEECH + 1) as u32,
            haste,
            repair: (gift == perk::REPAIR + 1) as u32,
            salvage: 0,
            curses: 0,
            mending: 0.0,
            targets: Vec::new(),
            done: 0,
            charge: 100.0,
            light: true,
            event: 0,
            eventful: 0,
            threat: 0.0,
            strike: vec3(0.0, 0.0, 0.0),
            calm: 0.0,
            vigour: if rule == rule::DOUBLE_HEALTH { 2.0 } else { 1.0 },
            sight: 1.0,
            reload: match rule {
                rule::COUNT => hurried(haste),
                rule::QUICK_RELOAD => 0.6,
                rule::NO_MEDKITS | rule::DOUBLE_HEALTH => 1.0,
                _ => 1.4,
            },
            no_medkits: rule == rule::NO_MEDKITS,
            dark: it.kind == trial::BLACKOUT,
        }
    }

    pub fn waves(&self) -> bool {
        self.kind == trial::SURVIVAL || self.kind == trial::BOSS_RUSH
    }

    /// Whether the player has a mission of his own.
    pub fn field(&self) -> bool {
        self.kind == trial::BLACKOUT || self.kind == trial::EXTRACTION
    }

    pub fn lockdown(&self) -> bool {
        self.kind == trial::EXTRACTION && self.seconds >= LIMIT - LOCKDOWN
    }

    /// Whether everything stands still, since the run is over or the player has to choose something.
    pub fn halts(&self) -> bool {
        self.end.is_some() || (self.between && (self.kind != trial::SURVIVAL || self.shopping))
    }

    pub fn finish(&mut self, won: bool, why: u32) {
        self.end = Some((won, why));
    }

    /// Whether the player has won, and the `outcome`. Both are zero until the run is over.
    pub fn verdict(&self) -> (bool, u32) {
        match self.end {
            Some(end) => end,
            None => (false, 0),
        }
    }

    /// A victory also counts for the loot, and for the time that it has taken.
    pub fn score(&self) -> u32 {
        let score = 10 * self.kills + 100 * self.cleared;
        if !self.verdict().0 {
            return score;
        }
        let seconds = if self.seconds < 9999.0 { self.seconds as u32 } else { 9999 };
        score + self.loot + 10_000 - seconds
    }

    /// Three different perks. Some are rare, others come with a curse.
    fn offer(&mut self) {
        let mut random = Random::new(self.seed ^ self.floor.wrapping_mul(37));
        let mut pool = vec![perk::LEECH];
        if hurried(self.haste) > FASTEST {
            pool.push(perk::RELOAD);
        }
        for perk in [perk::REPAIR, perk::ARMOUR, perk::SUPPLY, perk::WARD] {
            pool.push(perk);
        }
        if random.draw(100) < 55 {
            pool.push(if random.draw(2) == 1 { perk::VAMPIRE } else { perk::SALVAGE });
        }
        if self.floor >= 2 && random.draw(100) < 50 {
            let hasty = self.haste < 3 && random.draw(2) == 1;
            pool.push(if hasty { perk::OVERDRIVE } else { perk::PACT });
        }
        random.shuffle(&mut pool);
        self.choices = [pool[0], pool[1], pool[2]];
    }

    /// Goes on to the next floor, which is on the next level. After the last one, another campaign begins.
    fn descend(&mut self) {
        self.floor += 1;
        self.level += 1;
        if self.level == LEVELS {
            self.level = 0;
            self.seed = self.seed.wrapping_add(1);
        }
        self.fresh = 0;
        self.reload = hurried(self.haste);
        self.no_medkits = self.curses > 0;
        self.vigour = 1.0 + 0.12 * (self.floor - 1) as f32 + 0.15 * self.curses as f32;
    }
}

impl Play<'_> {
    /// Begins a challenge.
    pub fn begin(&mut self, it: Trial) {
        let mut run = Run::new(&it);
        let kit = &mut self.status.kit;
        kit.owned[weapon::SHOTGUN] = true;
        kit.weapon = weapon::SHOTGUN;
        kit.rounds[SHELLS] = if run.kind == trial::BLACKOUT { 10 } else { 30 };
        if run.kind == trial::BOSS_RUSH {
            kit.owned = [true; weapon::COUNT];
            kit.weapon = weapon::SUPER_SHOTGUN;
            kit.supply();
            kit.supply();
        }
        if run.field() {
            self.set_targets(&mut run);
        }
        self.terms.heed(&run);
        if run.waves() {
            self.begin_wave(&mut run, it.arrival);
        }
        self.now.run = Some(run);
    }

    /// Calls up the enemies of a wave around the player.
    fn begin_wave(&mut self, run: &mut Run, player: Vec3) {
        self.status.protection = TRUCE;
        self.status.message = 0.0;
        let call = Call { player, number: run.wave, rush: run.kind == trial::BOSS_RUSH };
        if self.call(run.level, call) == 0 {
            run.finish(false, outcome::NO_SPAWN);
        }
    }

    /// Adds the time that the game has skipped, which counts for deadlines and records.
    pub fn catch_up(&mut self) {
        let playing = !self.status.dead && !self.status.complete;
        if let Some(run) = &mut self.now.run {
            if playing && run.end.is_none() && !run.between {
                run.seconds += self.terms.orders.skipped as f64;
            }
        }
    }

    /// What follows from a tick for the run.
    pub fn judge(&mut self, feet: Vec3, dt: f32) {
        if let Some(mut run) = self.now.run.take() {
            // The enemies of a wave are gone before the player gets to the shop, but he can still fall.
            if run.end.is_none() && (!run.between || self.status.dead) {
                self.weigh(&mut run, dt);
            }
            if run.end.is_none() && !self.status.dead {
                self.surround(&mut run, feet, dt);
            }
            self.now.run = Some(run);
        }
    }

    fn weigh(&mut self, run: &mut Run, dt: f32) {
        let kills = run.fresh;
        run.fresh = 0;
        run.kills += kills;
        if self.status.dead {
            if self.status.fade >= 1.0 {
                run.finish(false, outcome::FELL);
            }
            return;
        }
        if !self.status.complete {
            run.seconds += dt as f64;
        }
        reward(&mut self.status.kit, run, kills, dt);
        if run.kind == trial::BLACKOUT {
            let rate = if run.light { -DRAIN } else { RECHARGE };
            run.charge = between(run.charge + rate * dt, 0.0, 100.0);
            run.light = run.light && run.charge > 0.0;
            run.sight = if run.light { 1.0 } else { DARK };
        }
        if run.kind == trial::EXTRACTION && run.seconds >= LIMIT {
            run.finish(false, outcome::LOCKDOWN);
        }
        if run.lockdown() {
            run.sight = ALARMED;
        }
        if run.waves() && self.count(self.level()).standing == 0 {
            run.cleared = run.wave;
            run.credits += 30 + 10 * run.wave;
            run.between = run.kind == trial::SURVIVAL || run.wave != BOSSES;
            if !run.between {
                run.finish(true, outcome::BOSSES);
            }
        }
        if self.status.complete && self.status.fade >= 1.0 {
            if run.kind == trial::DAILY {
                run.finish(true, outcome::DAILY);
            }
            if run.kind == trial::EXPEDITION {
                run.cleared = run.floor;
                run.between = true;
                run.offer();
            }
        }
    }

    /// The player chooses one of the things that he is offered. Returns whether he gets it.
    pub fn choose(&mut self, index: usize, feet: Vec3) -> bool {
        let mut run = match self.now.run.take() {
            Some(run) => run,
            None => return false,
        };
        let chosen = run.end.is_none()
            && run.between
            && match run.kind {
                trial::EXPEDITION => self.take_perk(&mut run, index),
                trial::SURVIVAL => self.buy(&mut run, index, feet),
                _ => self.stock_up(&mut run, index, feet),
            };
        self.now.run = Some(run);
        chosen
    }

    fn take_perk(&mut self, run: &mut Run, index: usize) -> bool {
        if index >= run.choices.len() {
            return false;
        }
        let kit = &mut self.status.kit;
        match run.choices[index] {
            perk::LEECH => run.leech += 1,
            perk::RELOAD => run.haste += 1,
            perk::REPAIR => run.repair += 1,
            perk::ARMOUR => kit.armour = ARMOUR_SUIT,
            perk::SUPPLY => {
                kit.supply();
                kit.supply();
            }
            perk::WARD => self.status.protection = WARD,
            perk::VAMPIRE => run.leech += 2,
            perk::SALVAGE => run.salvage += 1,
            perk::PACT => {
                run.curses += 1;
                run.leech += 3;
                run.repair += 2;
            }
            _ => {
                run.curses += 1;
                run.haste += 2;
                kit.armour = ARMOUR_SUIT;
            }
        }
        run.descend();
        run.between = false;
        true
    }

    /// The shop sells nothing that is of no use. Its last offer is the next wave.
    fn buy(&mut self, run: &mut Run, index: usize, feet: Vec3) -> bool {
        if index == PRICES.len() {
            self.next_wave(run, feet);
            return true;
        }
        if index > PRICES.len() || run.credits < PRICES[index] {
            return false;
        }
        let kit = &mut self.status.kit;
        let useful = match index {
            0 => kit.health < FULL_HEALTH,
            1 => !kit.full(),
            2 => kit.armour < ARMOUR_SUIT,
            _ => kit.missing().is_some(),
        };
        if useful {
            run.credits -= PRICES[index];
            help(kit, index);
        }
        useful
    }

    /// Before the next boss, one thing is free.
    fn stock_up(&mut self, run: &mut Run, index: usize, feet: Vec3) -> bool {
        if index > 2 {
            return false;
        }
        help(&mut self.status.kit, index);
        self.next_wave(run, feet);
        true
    }

    fn next_wave(&mut self, run: &mut Run, feet: Vec3) {
        run.wave += 1;
        run.shopping = false;
        run.between = false;
        self.begin_wave(run, feet);
    }
}

/// Health, ammunition, armour or a new weapon.
fn help(kit: &mut Kit, index: usize) {
    match index {
        0 => kit.health = low(FULL_HEALTH, kit.health + 30.0),
        1 => kit.supply(),
        2 => kit.armour = low(ARMOUR_SUIT, kit.armour + 40.0),
        _ => {
            if let Some(weapon) = kit.missing() {
                kit.owned[weapon] = true;
                kit.weapon = weapon;
                kit.supply();
            }
        }
    }
}

/// What perks bring for kills and with the time.
fn reward(kit: &mut Kit, run: &mut Run, kills: u32, dt: f32) {
    if kills > 0 && run.kills / 4 != (run.kills - kills) / 4 {
        for _ in 0..run.salvage {
            kit.supply();
        }
    }
    if run.leech > 0 && kills > 0 {
        kit.health = low(FULL_HEALTH, kit.health + (run.leech * 3 * kills) as f32);
    }
    if run.repair > 0 {
        run.mending += dt;
        if run.mending >= 1.0 {
            run.mending -= 1.0;
            kit.armour = low(ARMOUR_SUIT, kit.armour + run.repair as f32);
        }
    }
}
