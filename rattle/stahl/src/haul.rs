//! What the player picks up in the campaign and in a challenge: items, and the backpacks of the fallen.

use crate::arms::{ARMOUR_SUIT, FULL_HEALTH, GUNS, MEDKIT, SHELLS, SUPPLIES, weapon, weapon_of};
use crate::battle::standing;
use crate::capsule::mutant;
use crate::enemies::Placement;
use crate::geometry::{Vec3, flat, high, low, magnitude, sin};
use crate::levels::ENTRANCES;
use crate::model::{CRAWLER, Pickup, item, stage};
use crate::play::{Play, drained};
use crate::session::{group, message, take};

const GRAB: f32 = 0.9; // Metres.
const REACH_UP: f32 = 1.2;
const WARD: f32 = 30.0; // Seconds.
const MARGIN: f32 = 1.65; // How many times the shells are there that a good shot needs.

/// The rounds in the backpacks of the first kinds of enemies. The others carry nothing.
const PACK_ROUNDS: [[u32; 4]; 9] = [
    [4, 0, 0, 6],    // Enforcer
    [0, 0, 0, 0],    // Dog
    [6, 0, 0, 0],    // Grunt
    [4, 10, 0, 0],   // Knight
    [4, 0, 2, 0],    // Ogre
    [6, 15, 0, 0],   // Fiend
    [6, 15, 0, 0],   // Hell knight
    [8, 15, 2, 8],   // Shambler
    [10, 25, 3, 12], // Shalrath
];

fn pack_rounds(kind: u32) -> [u32; 4] {
    if (kind as usize) < PACK_ROUNDS.len() { PACK_ROUNDS[kind as usize] } else { [0; 4] }
}

fn in_reach(feet: Vec3, at: Vec3) -> bool {
    let way = feet.sub(at);
    flat(way) < GRAB && magnitude(way.y) < REACH_UP
}

fn least(a: u32, b: u32) -> u32 {
    if a < b { a } else { b }
}

impl Play<'_> {
    /// Hands out everything that the player stands on, and shows the rest.
    pub fn collect(&mut self, feet: Vec3) {
        let level = self.level();
        for i in 0..self.place.pickups.len() {
            let (it, room) = (self.place.pickups[i], self.place.shelves[i]);
            if self.place.sectors[room].level != level {
                continue;
            }
            let mut placement = Placement::hidden();
            if !self.useless(&it, room) {
                if !self.now.taken[i] && in_reach(feet, it.at) && self.pick_up(i, &it, room) {
                    self.now.taken[i] = true;
                    self.done.items += 1;
                    self.done.takes.push(sound_of(it.item));
                }
                if !self.now.taken[i] {
                    placement = self.float(i, &it, room);
                }
            }
            self.draw(group::ITEM, i, placement);
        }
        self.search_packs(feet);
    }

    /// Whether an item isn't shown: another copy of a weapon, or something under the water of the race.
    fn useless(&self, it: &Pickup, room: usize) -> bool {
        if let Some(weapon) = weapon_of(it.item) {
            if self.status.kit.owned[weapon] {
                return true;
            }
        }
        match self.place.gate {
            Some(gate) => {
                let sunk = it.at.y < self.place.sectors[room].base - 1.0;
                gate.barrier.room == room && sunk && drained(self.status.pumping) < 0.8
            }
            None => false,
        }
    }

    /// Whatever is left turns slowly and bobs above the floor.
    fn float(&self, number: usize, it: &Pickup, room: usize) -> Placement {
        let spin = self.now.spin;
        let height = if it.item == item::KEYCARD {
            0.23 + 0.13 * sin(spin * 3.0)
        } else {
            0.12 + 0.06 * sin(spin * 1.7 + number as f32)
        };
        let mut placement = standing(it.at.plus(0.0, height, 0.0), spin + number as f32);
        placement.room = Some(room);
        placement
    }

    /// Takes an item if it is of any use. Returns whether nothing is left of it.
    fn pick_up(&mut self, number: usize, it: &Pickup, room: usize) -> bool {
        if let Some(weapon) = weapon_of(it.item) {
            let first = room == ENTRANCES[stage::BASE].start && weapon == weapon::SHOTGUN;
            self.take_weapon(weapon, if first { 2 } else { 1 });
            return true;
        }
        match it.item {
            item::HEALTH if self.terms.no_medkits || self.status.kit.health >= FULL_HEALTH => return false,
            item::HEALTH => {
                self.status.kit.health = low(FULL_HEALTH, self.status.kit.health + MEDKIT);
                self.tell(message::HEALTH, 0);
            }
            item::ARMOUR if self.status.kit.armour >= ARMOUR_SUIT => return false,
            item::ARMOUR => {
                self.status.kit.armour = ARMOUR_SUIT;
                self.tell(message::ARMOUR, 0);
            }
            item::WARD => {
                self.status.protection = WARD;
                self.tell(message::WARD, 0);
            }
            item::KEYCARD => {
                let level = self.level();
                self.status.keys |= 1 << level as u32;
                self.tell(message::KEY, 0);
            }
            _ => {
                let ammo = (it.item - item::SHELLS) as usize;
                let left = self.now.rounds[number];
                let there = if left > 0 { left } else { self.box_of(ammo) };
                let taken = self.load(ammo, there);
                if taken > 0 {
                    self.now.rounds[number] = there - taken;
                }
                return taken > 0 && taken == there;
            }
        }
        true
    }

    fn box_of(&self, ammo: usize) -> u32 {
        if ammo == SHELLS { self.shells() } else { SUPPLIES[ammo].0 }
    }

    /// The shells in a box. Together, those of a level are enough for its enemies and for everything that can
    /// break out of the incubators there.
    fn shells(&self) -> u32 {
        let (level, shot) = (self.level(), GUNS[weapon::SHOTGUN].damage);
        let mut damage = 0.0;
        for id in &self.place.patrols[level] {
            let spawn = self.place.spawns[*id];
            damage += shot * self.shots(spawn.kind, if spawn.crawler { CRAWLER } else { 0 });
        }
        for pod in &self.place.pods {
            if self.place.sectors[pod.room].level == level {
                damage += shot * self.shots(0, mutant(pod));
            }
        }
        let mut boxes = 0;
        for i in 0..self.place.pickups.len() {
            let here = self.place.sectors[self.place.shelves[i]].level == level;
            boxes += (here && self.place.pickups[i].item == item::SHELLS) as u32;
        }
        let each = (MARGIN * damage / (shot * high(boxes as f32, 1.0))).ceil();
        if each > SUPPLIES[SHELLS].0 as f32 { each as u32 } else { SUPPLIES[SHELLS].0 }
    }

    /// The shots from a shotgun that an enemy takes.
    fn shots(&self, kind: u32, mutant: u32) -> f32 {
        let health = self.place.breeds.of(kind, mutant).build.health * self.terms.toughness;
        (health / GUNS[weapon::SHOTGUN].damage).ceil()
    }

    /// Takes as many rounds as the player can carry. Returns how many that are.
    fn load(&mut self, ammo: usize, there: u32) -> u32 {
        let (carried, most) = (self.status.kit.rounds[ammo], SUPPLIES[ammo].1);
        if carried >= most {
            return 0;
        }
        let taken = least(most - carried, there);
        self.status.kit.rounds[ammo] = carried + taken;
        self.tell(message::ROUNDS, ammo);
        taken
    }

    /// Takes a new weapon with some boxes of ammunition.
    fn take_weapon(&mut self, weapon: usize, boxes: usize) {
        let ammo = GUNS[weapon].ammo;
        let rounds = self.box_of(ammo);
        for _ in 0..boxes {
            self.load(ammo, rounds);
        }
        let mut kit = self.status.kit;
        kit.owned[weapon] = true;
        kit.weapon = weapon;
        self.arm(kit);
        self.tell(message::WEAPON, weapon);
    }

    // Backpacks.

    /// Whether a fallen enemy leaves a backpack: only with ammunition that the player is short of.
    pub fn wants_pack(&self, kind: u32) -> bool {
        let rounds = pack_rounds(kind);
        for ammo in 0..rounds.len() {
            let plenty = self.status.kit.rounds[ammo] * 3 >= SUPPLIES[ammo].1 * 2;
            if rounds[ammo] > 0 && self.status.kit.uses(ammo) && !plenty {
                return true;
            }
        }
        false
    }

    /// Takes a backpack if any of its rounds can still be carried.
    fn search_packs(&mut self, feet: Vec3) {
        for i in 0..self.now.packs.len() {
            let mut pack = self.now.packs[i];
            if pack.lies && in_reach(feet, pack.at) {
                let rounds = pack_rounds(pack.kind);
                for ammo in 0..rounds.len() {
                    let (carried, most) = (self.status.kit.rounds[ammo], SUPPLIES[ammo].1);
                    if rounds[ammo] > 0 && carried < most && self.status.kit.uses(ammo) {
                        self.status.kit.rounds[ammo] = least(most, carried + rounds[ammo]);
                        pack.lies = false;
                    }
                }
                if !pack.lies {
                    self.now.packs[i] = pack;
                    self.tell(message::BACKPACK, 0);
                    self.done.takes.push(take::AMMO);
                }
            }
            let mut placement = Placement::hidden();
            if pack.lies {
                placement = standing(pack.at.plus(0.0, 0.1, 0.0), self.now.spin + i as f32);
                placement.room = Some(self.place.room_at(pack.at));
            }
            self.draw(group::PACK, i, placement);
        }
    }
}

fn sound_of(item: u32) -> u32 {
    match item {
        item::HEALTH => take::HEALTH,
        item::ARMOUR => take::ARMOUR,
        item::WARD => take::WARD,
        item::KEYCARD => take::KEY,
        item::SHELLS | item::NAILS | item::ROCKETS | item::CELLS => take::AMMO,
        _ => take::WEAPON,
    }
}
