//! What a bot does in a tick: it looks around, aims, shoots, takes cover and walks.

use crate::arms::{GUNS, weapon};
use crate::battle::face;
use crate::contest::{Contest, RADIUS};
use crate::geometry::{Vec3, cos, flat, high, hypot, low, magnitude, sin, vec3};
use crate::rivals::{Cover, Mind, Shot};

const EYES: f32 = 1.5;
const CHEST: f32 = 0.94;
const HEAD: f32 = 1.62;
const AGILITY: f32 = 0.95; // How fast it turns, in comparison to the enemies of a campaign.
const RUN: f32 = 4.8; // Metres a second,
const CHARGE: f32 = 6.7; // and those of a mutant.
const BLOW: f32 = 1.8; // The reach of an axe.
const SPACE: f32 = 0.72; // Between two fighters.
const REACHED: f32 = 0.37; // How near a point of a way has to be before the next one counts,
const STAIR: f32 = 0.5; // and how far above or below the feet it can be then.

// By skill: the seconds of aiming before a shot, how far it can miss, and the seconds that are added
// to the weapon's own pause.
const AIMING: [f32; 3] = [0.34, 0.12, 0.06];
const SPREAD: [f32; 3] = [0.14, 0.065, 0.035];
const DELAY: [f32; 3] = [0.3, 0.1, 0.04];

// The bots' numbers are their characters.
pub const COBALT: usize = 1; // Likes to stand on high.
pub const RUST: usize = 2; // Comes from the side.
pub const JADE: usize = 3; // Looks after its health.

/// How far something is ahead of somebody: 1 if he looks straight at it, and -1 if it is behind him.
fn ahead(yaw: f32, line: Vec3) -> f32 {
    let span = flat(line);
    if span < 0.001 { 1.0 } else { (cos(yaw) * line.x + sin(yaw) * line.z) / span }
}

fn reached(line: Vec3) -> bool {
    flat(line) < REACHED && magnitude(line.y) < STAIR
}

/// To the right of a direction.
pub fn across(forward: Vec3) -> Vec3 {
    vec3(-forward.z, 0.0, forward.x)
}

impl Contest<'_> {
    pub fn mind(&mut self, id: usize) -> &mut Mind {
        &mut self.now.fighters[id].mind
    }

    pub fn act(&mut self, id: usize, dt: f32) {
        let me = &mut self.now.fighters[id];
        me.reload -= dt;
        me.moving = false;
        let mind = &mut me.mind;
        mind.memory -= dt;
        mind.patrolling -= dt;
        mind.pause -= dt;
        mind.detour -= dt;
        mind.exposed -= dt;
        if mind.pause <= 0.0 {
            self.think(id);
        }
        self.look_up(id);
        self.lose_sight(id);
        self.flinch(id);
        self.hide(id, dt);
        let heading = self.aim(id, dt);
        self.go(id, heading, dt);
    }

    // What it sees.

    /// Whether one fighter sees another. He notices movements at the edge of his view, but somebody who
    /// stands still only near its middle, or a little farther out when he is close.
    pub fn sees(&self, who: usize, other: usize) -> bool {
        let (me, it) = (&self.now.fighters[who], &self.now.fighters[other]);
        let eyes = me.feet.plus(0.0, EYES, 0.0);
        let line = it.feet.plus(0.0, CHEST, 0.0).sub(eyes);
        let (front, range) = (ahead(me.yaw, line), line.length());
        let noticed =
            front >= 0.67 || if it.moving { front >= 0.1 && range < 19.0 } else { front >= 0.46 && range < 8.0 };
        range < 30.0
            && noticed
            && self.place.adjoining(self.place.room_at(me.feet), self.place.room_at(it.feet))
            && self.place.cast(eyes, line.unit(), range) >= range
    }

    /// Forgets a target that it can't fight any more, and decides again in the next tick.
    fn lose_sight(&mut self, id: usize) {
        if let Some(target) = self.now.fighters[id].mind.target {
            if self.allies(id, target) || !self.now.fighters[target].alive() || !self.sees(id, target) {
                let mind = self.mind(id);
                mind.target = None;
                mind.pause = 0.0;
                mind.aimed = 0.0;
            }
        }
    }

    // Cover.

    /// Looks for cover if somebody whom it knows of has hit it.
    fn flinch(&mut self, id: usize) {
        let me = &self.now.fighters[id];
        if me.mind.hit_by.is_none() {
            return;
        }
        let armed = me.kit.weapon != weapon::AXE && me.kit.ready(me.kit.weapon);
        if me.mind.cover.is_none() && armed && me.mind.memory > 0.0 && me.mind.suspect == me.mind.hit_by {
            let cover = self.find_cover(id);
            let mind = self.mind(id);
            mind.exposed = if cover.is_some() { 5.0 } else { 1.0 };
            if cover.is_some() {
                mind.cover = cover;
                mind.wish = None;
                mind.way.clear();
                mind.detour = 0.0;
                mind.stuck = 0.0;
            }
        }
        self.mind(id).hit_by = None;
    }

    /// Whether something near a point keeps it out of sight of a bot's contact.
    fn screened(&self, at: Vec3, contact: Vec3) -> bool {
        let line = contact.plus(0.0, EYES, 0.0).sub(at);
        let reach = low(line.length(), 5.0);
        self.place.cast(at, line.unit(), reach) < reach
    }

    /// Finds cover that one short dash leads to. A thin post doesn't do, since both shoulders have to be
    /// behind it.
    fn find_cover(&self, id: usize) -> Option<Cover> {
        let me = &self.now.fighters[id];
        let (feet, contact) = (me.feet, me.mind.contact);
        if contact.sub(feet).length() < 3.0 || self.screened(feet.plus(0.0, CHEST, 0.0), contact) {
            return None;
        }
        let forward = vec3(contact.x - feet.x, 0.0, contact.z - feet.z).unit();
        let (right, back) = (across(forward), forward.scale(-1.0));
        let left = right.scale(-1.0);
        let ways = [
            right,
            left,
            right.sub(forward).unit(),
            left.sub(forward).unit(),
            right.add(forward).unit(),
            left.add(forward).unit(),
            back,
        ];
        for distance in [1.5, 3.0, 4.5] {
            for way in ways {
                let mut shelter = feet.add(way.scale(distance));
                shelter.y = self.place.ground(shelter);
                let head = shelter.plus(0.0, HEAD, 0.0);
                if self.place.walkable(feet, shelter, RADIUS)
                    && self.screened(shelter.plus(0.0, CHEST, 0.0), contact)
                    && self.screened(head.add(right.scale(RADIUS)), contact)
                    && self.screened(head.sub(right.scale(RADIUS)), contact)
                {
                    let edge = self.edge(feet, way, distance, contact);
                    return Some(Cover { shelter, edge, left: 2.8, waited: 0.0, peeking: false });
                }
            }
        }
        None
    }

    /// The last place on the way to a shelter from which a bot can still shoot at its contact.
    fn edge(&self, feet: Vec3, way: Vec3, distance: f32, contact: Vec3) -> Vec3 {
        let mut edge = feet;
        let mut step = 0.35;
        while step < distance {
            let mut at = feet.add(way.scale(step));
            at.y = self.place.ground(at);
            let eyes = at.plus(0.0, EYES, 0.0);
            let line = contact.plus(0.0, CHEST, 0.0).sub(eyes);
            if self.place.cast(eyes, line.unit(), line.length()) < line.length() {
                break;
            }
            // Its shoulders and the gun have to clear the corner, too.
            edge = feet.add(way.scale(high(0.0, step - 0.45)));
            edge.y = self.place.ground(edge);
            step += 0.35;
        }
        edge
    }

    /// Waits behind cover until the weapon is ready, and then steps out.
    fn hide(&mut self, id: usize, dt: f32) {
        let me = &mut self.now.fighters[id];
        let mut cover = match me.mind.cover {
            Some(cover) => cover,
            None => return,
        };
        cover.left -= dt;
        if !cover.peeking && me.feet.sub(cover.shelter).length() < 0.1 {
            cover.waited += dt;
            cover.peeking = cover.waited >= 0.3 && me.reload <= 0.0;
        }
        // Somebody has come around the corner, or stands in the way.
        let found = cover.waited > 0.0 && !cover.peeking && me.mind.target.is_some();
        let out = cover.peeking && me.feet.sub(cover.edge).length() < 0.1;
        if found || out || me.mind.stuck > 0.4 || cover.left <= 0.0 {
            me.mind.cover = None;
            me.mind.pause = 0.0;
        } else {
            me.mind.cover = Some(cover);
        }
    }

    // The fight.

    /// Turns to its target and shoots. Returns the direction if the target is in its sights.
    fn aim(&mut self, id: usize, dt: f32) -> Option<Vec3> {
        let target = self.now.fighters[id].mind.target?;
        let at = self.now.fighters[target].feet;
        let me = &mut self.now.fighters[id];
        let line = at.plus(0.0, CHEST, 0.0).sub(me.feet.plus(0.0, EYES, 0.0));
        let heading = line.unit();
        face(&mut me.yaw, heading, dt * AGILITY);
        me.mind.notice(target, at);
        if ahead(me.yaw, heading) <= 0.98 {
            me.mind.aimed = 0.0;
            return None;
        }
        me.mind.aimed += dt;
        if me.mind.cover.is_none() && me.mind.aimed >= AIMING[self.now.skill] && me.reload <= 0.0 {
            if !me.kit.ready(me.kit.weapon) {
                me.kit.weapon = me.kit.best();
            }
            if me.kit.weapon != weapon::AXE || line.length() < BLOW {
                self.shoot(id, heading);
            }
        }
        Some(heading)
    }

    fn shoot(&mut self, id: usize, heading: Vec3) {
        let right = across(heading).unit();
        let miss = SPREAD[self.now.skill] * (2.0 * self.now.random.fraction() - 1.0);
        let me = &mut self.now.fighters[id];
        let weapon = me.kit.weapon;
        let forward = heading.add(right.scale(miss)).unit();
        self.done.shots.push(Shot { who: id, weapon, feet: me.feet, forward, right });
        me.kit.rounds[GUNS[weapon].ammo] -= GUNS[weapon].rounds;
        me.reload = GUNS[weapon].reload + DELAY[self.now.skill];
        if id == RUST && weapon != weapon::AXE {
            me.mind.burst += 1;
            if me.mind.burst >= 2 && me.mind.detour <= 0.0 {
                me.mind.burst = 0;
                self.step_aside(id, right);
            }
        }
    }

    // Movement.

    /// Takes a step, if there is room for it. Returns whether there was.
    fn tread(&mut self, id: usize, direction: Vec3, dt: f32) -> bool {
        let me = &self.now.fighters[id];
        let speed = if me.infected { CHARGE } else { RUN };
        let way = vec3(direction.x, 0.0, direction.z);
        let next = me.feet.add(way.unit().scale(low(way.length(), speed * dt)));
        if (next.x == me.feet.x && next.z == me.feet.z) || !self.place.walkable(me.feet, next, RADIUS) {
            return false;
        }
        for other in 0..self.now.fighters.len() {
            let it = &self.now.fighters[other];
            let gap = next.sub(it.feet).length();
            if other != id && it.alive() && gap < SPACE && gap < me.feet.sub(it.feet).length() {
                return false;
            }
        }
        self.now.fighters[id].feet = vec3(next.x, self.place.ground(next), next.z);
        true
    }

    /// Goes along whatever is in its way.
    fn slide(&mut self, id: usize, direction: Vec3, dt: f32) -> bool {
        let (x, z) = (vec3(direction.x, 0.0, 0.0), vec3(0.0, 0.0, direction.z));
        let (first, second) = if magnitude(direction.x) >= magnitude(direction.z) { (x, z) } else { (z, x) };
        self.tread(id, first, dt) || self.tread(id, second, dt)
    }

    /// The line to the next point of its way, or to its place behind or beside its cover.
    fn next(&mut self, id: usize) -> Vec3 {
        let me = &mut self.now.fighters[id];
        let way = &mut me.mind.way;
        while !way.is_empty() && reached(way.point(0).sub(me.feet)) {
            way.pass(1);
        }
        match me.mind.cover {
            Some(cover) if cover.peeking => cover.edge.sub(me.feet),
            Some(cover) => cover.shelter.sub(me.feet),
            None if way.is_empty() => vec3(0.0, 0.0, 0.0),
            None => way.point(0).sub(me.feet),
        }
    }

    /// Follows its way, but dances around a target that it has in its sights.
    fn go(&mut self, id: usize, aim: Option<Vec3>, dt: f32) {
        let (from, target) = (self.now.fighters[id].feet, self.now.fighters[id].mind.target);
        let ahead = self.next(id);
        let dance = match aim {
            Some(heading) => self.dance(id, heading),
            None => None,
        };
        if aim.is_some() && target == Some(0) {
            self.now.quiet = 0.0;
        }
        let (walk, moving) = match dance {
            Some(side) => {
                let back = side.scale(-1.0);
                (side, self.tread(id, side, dt) || self.tread(id, ahead, dt) || self.tread(id, back, dt))
            }
            None => (ahead, self.tread(id, ahead, dt) || self.slide(id, ahead, dt)),
        };
        let me = &mut self.now.fighters[id];
        me.moving = moving;
        if moving {
            let way = me.feet.sub(from);
            me.gait += dt;
            me.mind.stuck = 0.0;
            self.walked(id, hypot(way.x, way.z), false);
        } else if walk.length() > 0.1 {
            me.mind.stuck += dt;
        }
        if target.is_none() {
            let heading = self.watch(id, walk);
            face(&mut self.now.fighters[id].yaw, heading, dt * AGILITY);
        }
    }

    /// The side to which it steps before the next shot, if it doesn't need its way.
    fn dance(&self, id: usize, heading: Vec3) -> Option<Vec3> {
        let me = &self.now.fighters[id];
        let at = self.now.fighters[me.mind.target?].feet;
        if me.mind.cover.is_some()
            || me.mind.detour > 0.0
            || me.kit.weapon == weapon::AXE
            || at.sub(me.feet).length() >= 10.0
            || me.mind.goal.sub(at).length() >= 2.0
        {
            return None;
        }
        let hand = if sin(self.now.clock * 0.95 + id as f32) < 0.0 { -1.0 } else { 1.0 };
        Some(across(heading).scale(hand))
    }

    /// Where it looks as long as it has no target.
    fn watch(&self, id: usize, walk: Vec3) -> Vec3 {
        let mind = &self.now.fighters[id].mind;
        if mind.cover.is_some() {
            mind.contact.sub(self.now.fighters[id].feet)
        } else if mind.memory > 0.0 {
            self.guard(id)
        } else {
            walk
        }
    }
}
