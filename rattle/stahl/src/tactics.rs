//! How a bot decides where to go: after an enemy, to a place with a good view, for a medkit or a
//! better weapon, or on patrol.

use crate::arms::weapon;
use crate::bot::{COBALT, JADE, RUST, across};
use crate::contest::{Contest, RADIUS};
use crate::enemies::Way;
use crate::geometry::{Vec3, vec3};
use crate::model::item;

const PATROL: f32 = 6.0; // The seconds until a bot looks for somebody elsewhere.
const WEAK: f32 = 40.0; // The health below which each bot wants a medkit.
const STUCK: f32 = 1.4; // The seconds for which it tries to get through.

impl Contest<'_> {
    pub fn think(&mut self, id: usize) {
        self.mind(id).pause = 0.32 + 0.035 * id as f32;
        self.look_around(id);
        let mut goal = self.pursue(id);
        let me = &self.now.fighters[id];
        let free = me.mind.target.is_some() || me.mind.memory <= 0.0;
        if id == COBALT && free && me.kit.weapon != weapon::AXE {
            goal = self.climb(id, goal);
        }
        goal = self.shop(id, goal);
        self.break_free(id);
        self.set_out(id, goal);
    }

    /// Picks the nearest enemy in sight as a target. A mutant knows where the next human is, too.
    fn look_around(&mut self, id: usize) {
        let feet = self.now.fighters[id].feet;
        let (mut target, mut prey) = (None, None);
        let (mut nearest, mut next) = (1.0e9, 1.0e9);
        for other in 0..self.now.fighters.len() {
            if other == id || self.allies(id, other) || !self.now.fighters[other].alive() {
                continue;
            }
            let distance = self.now.fighters[other].feet.sub(feet).length();
            if distance < next {
                next = distance;
                prey = Some(other);
            }
            if distance < nearest && self.sees(id, other) {
                nearest = distance;
                target = Some(other);
            }
        }
        let known = if self.now.fighters[id].infected && target.is_none() { prey } else { target };
        if let Some(other) = known {
            let at = self.now.fighters[other].feet;
            self.mind(id).notice(other, at);
        }
        let mind = self.mind(id);
        if target != mind.target {
            mind.aimed = 0.0;
        }
        mind.target = target;
    }

    /// Where a bot would go if it only had its enemies in mind.
    fn pursue(&mut self, id: usize) -> Vec3 {
        let feet = self.now.fighters[id].feet;
        let mind = self.mind(id);
        mind.retreating = false;
        if mind.target.is_some() || mind.memory <= 0.0 {
            mind.flank = None;
        }
        if mind.target.is_some() {
            return mind.contact;
        }
        if mind.memory > 0.0 {
            return if mind.cover.is_some() { feet } else { self.search(id) };
        }
        if mind.patrolling <= 0.0 || mind.patrol.sub(feet).length() < 1.4 {
            let next = self.now.random.draw(self.now.starts.len());
            let patrol = self.now.starts[next];
            let mind = self.mind(id);
            mind.patrol = patrol;
            mind.patrolling = PATROL;
        }
        self.now.fighters[id].mind.patrol
    }

    /// Whether a bot stands on the bridge of the pump hall while its contact is in the channel below.
    fn above_channel(&self, id: usize) -> bool {
        let me = &self.now.fighters[id];
        match self.now.hall {
            Some(hall) => {
                id == COBALT && me.feet.sub(hall.overlook).length() < 3.0 && me.mind.contact.y < me.feet.y - 0.8
            }
            None => false,
        }
    }

    /// Where it looks for somebody whom it has lost.
    fn search(&mut self, id: usize) -> Vec3 {
        let contact = self.now.fighters[id].mind.contact;
        match self.now.hall {
            Some(hall) if self.above_channel(id) => hall.overlook,
            _ if id == RUST => self.outflank(id),
            _ => contact,
        }
    }

    /// Goes to one side of its contact first.
    fn outflank(&mut self, id: usize) -> Vec3 {
        let me = &self.now.fighters[id];
        let (feet, contact) = (me.feet, me.mind.contact);
        let (origin, mut beside) = match me.mind.flank {
            Some(flank) if flank.0.sub(contact).length() <= 2.0 => flank,
            _ => (contact, self.side_of(id)),
        };
        if beside.sub(feet).length() < 0.8 {
            beside = contact;
        }
        self.mind(id).flank = Some((origin, beside));
        beside
    }

    /// A place on one side of its contact that it can get to, or else the contact itself.
    fn side_of(&mut self, id: usize) -> Vec3 {
        let me = &self.now.fighters[id];
        let (feet, contact) = (me.feet, me.mind.contact);
        let right = across(contact.sub(feet)).unit();
        for side in self.sides() {
            let mut at = contact.add(right.scale(4.0 * side));
            at.y = self.place.ground(at);
            if self.place.walkable(at, at, RADIUS) && self.place.navigator.reaches(feet, at, RADIUS) {
                return at;
            }
        }
        contact
    }

    /// Both sides in a random order.
    fn sides(&mut self) -> [f32; 2] {
        if self.now.random.draw(2) == 1 { [1.0, -1.0] } else { [-1.0, 1.0] }
    }

    /// Steps out of the line of fire after some shots.
    pub fn step_aside(&mut self, id: usize, right: Vec3) {
        let feet = self.now.fighters[id].feet;
        for side in self.sides() {
            let mut at = feet.add(right.scale(side * 5.0));
            at.y = self.place.ground(at);
            if self.place.walkable(feet, at, RADIUS) {
                let mind = self.mind(id);
                mind.wish = None;
                mind.goal = at;
                mind.way = Way::new(vec![at]);
                mind.detour = 1.4;
                return;
            }
        }
    }

    /// Prefers the nearest raised place, unless its goal is too far from there.
    fn climb(&self, id: usize, goal: Vec3) -> Vec3 {
        let (feet, hunting) = (self.now.fighters[id].feet, self.now.fighters[id].mind.target.is_some());
        let (mut goal, mut nearest) = (goal, 28.0);
        for perch in &self.now.perches {
            let distance = perch.sub(feet).length();
            let worth = hunting || (distance >= 0.5 && perch.sub(goal).length() <= 24.0);
            if worth && distance < nearest {
                nearest = distance;
                goal = *perch;
            }
        }
        goal
    }

    /// Makes a detour for something useful, or for a medkit that a bot needs badly.
    fn shop(&mut self, id: usize, goal: Vec3) -> Vec3 {
        let me = &mut self.now.fighters[id];
        let enough = if me.mind.hurt { 80.0 } else { 60.0 };
        me.mind.hurt = id == JADE && me.kit.health < enough;
        let (feet, hurt, weak) = (me.feet, me.mind.hurt, me.kit.health < WEAK);
        let idle = me.mind.target.is_none() && me.mind.memory <= 0.0;
        if me.infected || !(idle || weak || hurt) {
            return goal;
        }
        let mut best = None;
        let mut nearest = if hurt {
            42.0
        } else if weak {
            16.0
        } else {
            9.0
        };
        for i in 0..self.now.supplies.len() {
            let it = self.now.supplies[i];
            let distance = it.at.sub(feet).length();
            let useful = it.item == item::HEALTH || !(weak || hurt);
            let mut preview = me.kit;
            if it.open && it.wait <= 0.0 && useful && distance < nearest && preview.take(it.item) {
                nearest = distance;
                best = Some(it.at);
            }
        }
        match best {
            Some(at) => {
                me.mind.retreating = hurt;
                at
            }
            None => goal,
        }
    }

    /// Goes somewhere else for a while if it has been stuck, for example in a blocked doorway.
    fn break_free(&mut self, id: usize) {
        let me = &self.now.fighters[id];
        if me.mind.cover.is_some() || me.mind.stuck <= STUCK {
            return;
        }
        let feet = me.feet;
        let mind = self.mind(id);
        mind.stuck = 0.0;
        mind.detour = 0.0;
        for _ in 0..4 {
            let next = self.now.random.draw(self.now.starts.len());
            let exit = self.now.starts[next];
            if exit.sub(feet).length() >= 3.0 {
                self.set_out(id, exit);
                self.mind(id).detour = 3.0;
                return;
            }
        }
    }

    /// Takes the way to a goal, unless the present one still leads there.
    fn set_out(&mut self, id: usize, goal: Vec3) {
        let feet = self.now.fighters[id].feet;
        let straight = self.place.walkable(feet, goal, RADIUS);
        let mind = self.mind(id);
        if mind.cover.is_some() || mind.detour > 0.0 {
            return;
        }
        let known = !mind.way.is_empty() && goal.sub(mind.goal).length() <= 1.0;
        let wished = match mind.wish {
            Some(wish) => goal.sub(wish).length() <= 1.0,
            None => false,
        };
        if known || straight {
            mind.wish = None;
        } else if !wished {
            mind.wish = Some(goal);
            self.place.navigator.cancel(id);
        }
        let mind = self.mind(id);
        if straight && !known {
            mind.goal = goal;
            mind.way = Way::new(vec![goal]);
        }
    }

    /// Goes on with the search for a way to where it wants to go. Until that is done, it keeps to the old
    /// way.
    pub fn look_up(&mut self, id: usize) {
        let me = &self.now.fighters[id];
        if let Some(goal) = me.mind.wish {
            if let Some(way) = self.place.navigator.seek(id, me.feet, goal, RADIUS) {
                let mind = self.mind(id);
                mind.wish = None;
                mind.goal = goal;
                mind.way = Way::new(way);
            }
        }
    }

    /// Where it expects its contact. Whoever watches the channel looks at both of its ends in turn, and
    /// whoever is about to fetch a medkit looks at the door through which the other one would come.
    pub fn guard(&self, id: usize) -> Vec3 {
        let me = &self.now.fighters[id];
        let (feet, contact) = (me.feet, me.mind.contact);
        if let Some(hall) = self.now.hall {
            if me.mind.memory < 3.6 && self.above_channel(id) {
                let first = hall.exits[0].sub(contact).length() <= hall.exits[1].sub(contact).length();
                let end = if first == (me.mind.memory > 1.8) { 0 } else { 1 };
                return hall.exits[end].sub(feet);
            }
        }
        if me.mind.retreating {
            let (here, there) = (self.place.room_at(feet), self.place.room_at(contact));
            if let Some(door) = self.place.door_between(here, there) {
                return vec3(door.x, feet.y, door.z).sub(feet);
            }
        }
        contact.sub(feet)
    }
}
