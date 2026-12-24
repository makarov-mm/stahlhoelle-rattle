//! What the player and the bots carry. The game's `Items.h` has the same numbers.

use crate::geometry::low;
use crate::model::item;

/// The numbers of the game's `Weapon`, from the weakest one up.
pub mod weapon {
    pub const AXE: usize = 0;
    pub const SHOTGUN: usize = 1;
    pub const SUPER_SHOTGUN: usize = 2;
    pub const NAILGUN: usize = 3;
    pub const GRENADE_LAUNCHER: usize = 5;
    pub const ROCKET_LAUNCHER: usize = 6;
    pub const COUNT: usize = 8;
}

/// The kinds of ammunition: shells, nails, rockets and cells.
pub const AMMO: usize = 4;
pub const SHELLS: usize = 0;
const NAILS: usize = 1;
const ROCKETS: usize = 2;
const CELLS: usize = 3;

pub const FULL_HEALTH: f32 = 100.0;
pub const MEDKIT: f32 = 25.0;
pub const ARMOUR_SUIT: f32 = 100.0;
const ARMOUR_SHARE: f32 = 0.6; // Of every wound that armour takes.

/// What comes out of a weapon.
#[derive(Clone, Copy)]
pub enum Fire {
    Melee,
    /// One shot along the line of sight, or two next to each other.
    Ray,
    TwinRay,
    Grenade,
    Rocket,
    /// Lightning for as long as somebody holds the trigger.
    Beam,
}

#[derive(Clone, Copy)]
pub struct Gun {
    pub ammo: usize,
    /// The rounds that a shot takes. Only the axe needs none.
    pub rounds: u32,
    /// The seconds between two shots.
    pub reload: f32,
    /// Of each ray, or in the middle of the explosion.
    pub damage: f32,
    pub fire: Fire,
    /// Whether it fires for as long as somebody holds the trigger.
    pub automatic: bool,
}

const fn gun(ammo: usize, rounds: u32, reload: f32, damage: f32, fire: Fire, automatic: bool) -> Gun {
    Gun { ammo, rounds, reload, damage, fire, automatic }
}

/// By `weapon`.
pub const GUNS: [Gun; weapon::COUNT] = [
    gun(SHELLS, 0, 0.48, 16.0, Fire::Melee, false),
    gun(SHELLS, 1, 0.7, 28.0, Fire::Ray, false),
    gun(SHELLS, 2, 0.9, 30.0, Fire::TwinRay, false),
    gun(NAILS, 1, 0.1, 9.0, Fire::Ray, true),
    gun(NAILS, 2, 0.1, 18.0, Fire::Ray, true),
    gun(ROCKETS, 1, 0.6, 100.0, Fire::Grenade, false),
    gun(ROCKETS, 1, 0.85, 110.0, Fire::Rocket, false),
    gun(CELLS, 1, 0.1, 30.0, Fire::Beam, true),
];

/// The rounds in a box of each kind, and the most that somebody can carry.
pub const SUPPLIES: [(u32, u32); AMMO] = [(20, 100), (50, 200), (5, 50), (24, 120)];

/// The weapon that an item is, if it is one.
pub fn weapon_of(item: u32) -> Option<usize> {
    if item == item::SHOTGUN {
        Some(weapon::SHOTGUN)
    } else if item >= item::SUPER_SHOTGUN && item <= item::THUNDERBOLT {
        Some(weapon::SUPER_SHOTGUN + (item - item::SUPER_SHOTGUN) as usize)
    } else {
        None
    }
}

/// The ammunition that comes with an item.
fn ammo_of(item: u32) -> Option<usize> {
    match weapon_of(item) {
        Some(weapon) => Some(GUNS[weapon].ammo),
        None if item >= item::SHELLS && item <= item::CELLS => Some((item - item::SHELLS) as usize),
        None => None,
    }
}

#[derive(Clone, Copy)]
pub struct Kit {
    pub health: f32,
    pub armour: f32,
    /// By kind of ammunition.
    pub rounds: [u32; AMMO],
    /// By `weapon`.
    pub owned: [bool; weapon::COUNT],
    /// The one in his hands.
    pub weapon: usize,
}

impl Kit {
    /// Nothing but an axe.
    pub fn bare(health: f32) -> Kit {
        let mut owned = [false; weapon::COUNT];
        owned[weapon::AXE] = true;
        Kit { health, armour: 0.0, rounds: [0; AMMO], owned, weapon: weapon::AXE }
    }

    /// What everybody starts with.
    pub fn starter() -> Kit {
        let mut kit = Kit::bare(FULL_HEALTH);
        kit.owned[weapon::SHOTGUN] = true;
        kit.rounds[SHELLS] = 20;
        kit.weapon = weapon::SHOTGUN;
        kit
    }

    /// Whether he has a weapon for some ammunition.
    pub fn uses(&self, ammo: usize) -> bool {
        for weapon in 0..weapon::COUNT {
            if self.owned[weapon] && GUNS[weapon].rounds > 0 && GUNS[weapon].ammo == ammo {
                return true;
            }
        }
        false
    }

    /// Whether he has a weapon and the rounds for a shot.
    pub fn ready(&self, weapon: usize) -> bool {
        self.owned[weapon] && self.rounds[GUNS[weapon].ammo] >= GUNS[weapon].rounds
    }

    /// The strongest weapon that is ready.
    pub fn best(&self) -> usize {
        let mut best = weapon::AXE;
        for weapon in 1..weapon::COUNT {
            if self.ready(weapon) {
                best = weapon;
            }
        }
        best
    }

    /// Adds a box of each kind of ammunition.
    pub fn supply(&mut self) {
        for ammo in 0..AMMO {
            let (some, most) = SUPPLIES[ammo];
            let sum = self.rounds[ammo] + some;
            self.rounds[ammo] = if sum < most { sum } else { most };
        }
    }

    /// Whether he can't carry any more ammunition.
    pub fn full(&self) -> bool {
        for ammo in 0..AMMO {
            if self.rounds[ammo] < SUPPLIES[ammo].1 {
                return false;
            }
        }
        true
    }

    /// The weakest weapon that he doesn't have.
    pub fn missing(&self) -> Option<usize> {
        for weapon in 0..weapon::COUNT {
            if !self.owned[weapon] {
                return Some(weapon);
            }
        }
        None
    }

    /// Picks up an item, if it is of any use. Returns whether it was.
    pub fn take(&mut self, item: u32) -> bool {
        if item == item::HEALTH && self.health < FULL_HEALTH {
            self.health = low(FULL_HEALTH, self.health + MEDKIT);
            return true;
        }
        if item == item::ARMOUR && self.armour < ARMOUR_SUIT {
            self.armour = ARMOUR_SUIT;
            return true;
        }
        match ammo_of(item) {
            Some(ammo) => self.load(ammo, weapon_of(item)),
            None => false,
        }
    }

    /// Takes a box of ammunition, perhaps with a weapon for it.
    fn load(&mut self, ammo: usize, gift: Option<usize>) -> bool {
        let (some, most) = SUPPLIES[ammo];
        let new = match gift {
            Some(weapon) => !self.owned[weapon],
            None => false,
        };
        if !new && self.rounds[ammo] >= most {
            return false;
        }
        let helpless = self.weapon == weapon::AXE && self.best() == weapon::AXE;
        let sum = self.rounds[ammo] + some;
        self.rounds[ammo] = if sum < most { sum } else { most };
        match gift {
            Some(weapon) if new => {
                self.owned[weapon] = true;
                self.weapon = weapon;
            }
            _ => {
                if helpless {
                    self.weapon = self.best();
                }
            }
        }
        true
    }

    /// Armour takes its share of a wound for as long as it lasts.
    pub fn suffer(&mut self, damage: f32) {
        let absorbed = low(self.armour, damage * ARMOUR_SHARE);
        self.armour -= absorbed;
        self.health -= damage - absorbed;
    }
}
