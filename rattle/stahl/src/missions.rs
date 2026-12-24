//! What the player can use in a challenge: the shop between two waves, the places of a mission, and the way
//! out.

use crate::challenge::{Run, outcome, trial};
use crate::geometry::{Door, Sector, Vec3, vec3};
use crate::play::Play;

const REACH: f32 = 3.0; // Metres.
const RELAYS: usize = 3;
const SAMPLES: usize = 8;

/// What the display tells the player: the numbers of the game's `Challenge::Advice`.
mod advice {
    pub const NOTHING: u32 = 0;
    pub const OPEN_SHOP: u32 = 1;
    pub const TO_SHOP: u32 = 2;
    pub const MOVE: u32 = 3; // Something is in the way.
    pub const EVACUATE: u32 = 4;
    pub const RETURN: u32 = 5;
    pub const RELAY: u32 = 6;
    pub const TO_RELAY: u32 = 7;
    pub const SAMPLE: u32 = 8;
    pub const TO_SAMPLE: u32 = 9;
    pub const LOCKDOWN: u32 = 10;
}

/// Where the player should go next.
#[derive(Clone, Copy)]
pub struct Advice {
    /// One of `advice`.
    pub kind: u32,
    pub goal: Vec3,
    /// How far away it is, and the way out, in metres.
    pub distance: u32,
    pub home: u32,
}

/// What the player has used.
pub mod used {
    pub const NOTHING: u32 = 0;
    pub const SHOP: u32 = 1;
    pub const MISSION: u32 = 2;
}

/// A spot beside the jamb of a door, on the side of one of its rooms. If there is no room for that, it is in
/// the middle of the door.
fn beside(room: &Sector, door: &Door) -> Vec3 {
    let centre = room.centre();
    let (x, z) = if door.along_x {
        (door.x + 1.55, door.z + if centre.z < door.z { -1.0 } else { 1.0 })
    } else {
        (door.x + if centre.x < door.x { -1.0 } else { 1.0 }, door.z + 1.55)
    };
    if room.contains(x, z, -0.5) { vec3(x, door.base, z) } else { vec3(door.x, door.base, door.z) }
}

impl Run {
    pub fn shop(&self) -> Vec3 {
        self.arrival.plus(1.5, 0.0, 0.0)
    }
}

impl Play<'_> {
    /// Chooses the places of a mission: beside the nearest doors that nobody needs a key for.
    pub fn set_targets(&self, run: &mut Run) {
        let most = if run.kind == trial::BLACKOUT { RELAYS } else { SAMPLES };
        let mut rooms = vec![self.place.room_at(run.arrival)];
        let mut seen = vec![false; self.place.sectors.len()];
        seen[rooms[0]] = true;
        let mut next = 0;
        while next < rooms.len() && run.targets.len() < most {
            let room = rooms[next];
            for number in &self.place.exits[room] {
                let door = self.place.doors[*number];
                let other = door.beyond(room);
                let new = !seen[other] && self.place.sectors[other].level == run.level;
                if new && run.targets.len() < most && !self.locked(*number) {
                    seen[other] = true;
                    rooms.push(other);
                    run.targets.push(beside(&self.place.sectors[room], &door));
                }
            }
            next += 1;
        }
        if run.targets.is_empty() {
            run.finish(false, outcome::NO_LOCKS);
        }
    }

    /// Whether the player can use something that is near, with nothing in between.
    fn usable(&self, feet: Vec3, at: Vec3) -> bool {
        let way = at.sub(feet);
        let distance = way.length();
        // A spot in the middle of a door can lie just inside its panel.
        distance <= 0.15
            || (distance <= REACH
                && self.place.cast(feet.plus(0.0, 1.4, 0.0), way.scale(1.0 / distance), distance)
                    >= distance - 0.15)
    }

    /// Lets the player use whatever is in front of him. Returns what that was.
    pub fn operate(&mut self, feet: Vec3) -> u32 {
        let mut run = match self.now.run.take() {
            Some(run) => run,
            None => return used::NOTHING,
        };
        let mut found = used::NOTHING;
        if run.end.is_none() && run.kind == trial::SURVIVAL && run.between && self.usable(feet, run.shop()) {
            run.shopping = true;
            found = used::SHOP;
        }
        if run.end.is_none() && run.field() && self.work(&mut run, feet) {
            found = used::MISSION;
        }
        self.now.run = Some(run);
        found
    }

    /// Restores power, takes a sample, switches the lamp or leaves. Returns whether any of that was possible.
    fn work(&self, run: &mut Run, feet: Vec3) -> bool {
        let next = if run.done < run.targets.len() { Some(run.targets[run.done]) } else { None };
        if (next.is_none() || run.loot > 0) && self.usable(feet, run.arrival) {
            run.finish(true, outcome::EVACUATED);
            return true;
        }
        match next {
            Some(target) if feet.sub(target).length() <= REACH => {
                if !self.usable(feet, target) {
                    return false;
                }
                run.done += 1;
                if run.kind == trial::EXTRACTION {
                    run.loot += 100 * run.done as u32;
                } else {
                    run.charge = 100.0;
                }
                true
            }
            _ => {
                let switches = run.kind == trial::BLACKOUT && run.charge >= 5.0;
                if switches {
                    run.light = !run.light;
                }
                switches
            }
        }
    }

    pub fn advise(&self, run: &Run, feet: Vec3) -> Advice {
        let home = feet.sub(run.arrival).length();
        let shop = run.kind == trial::SURVIVAL && run.between;
        let goal = if shop {
            run.shop()
        } else if run.done >= run.targets.len() || (run.loot > 0 && home <= REACH) {
            run.arrival
        } else {
            run.targets[run.done]
        };
        let distance = goal.sub(feet).length();
        let kind = if shop {
            if distance <= REACH { advice::OPEN_SHOP } else { advice::TO_SHOP }
        } else if !run.field() {
            advice::NOTHING
        } else if distance <= REACH && !self.usable(feet, goal) {
            advice::MOVE
        } else {
            on_mission(run, distance <= REACH, home <= REACH)
        };
        Advice { kind, goal, distance: distance.ceil() as u32, home: home.ceil() as u32 }
    }
}

/// The advice for somebody who is near the next place or the way out, or not.
fn on_mission(run: &Run, near: bool, home: bool) -> u32 {
    if run.done >= run.targets.len() || (run.loot > 0 && home) {
        if home { advice::EVACUATE } else { advice::RETURN }
    } else if run.kind == trial::BLACKOUT {
        if near { advice::RELAY } else { advice::TO_RELAY }
    } else if near {
        advice::SAMPLE
    } else if run.lockdown() && run.loot > 0 {
        advice::LOCKDOWN
    } else {
        advice::TO_SAMPLE
    }
}
