//! What follows in the rest of a game from a battle with the enemies, or from what the fighters of a match
//! do.

use crate::arms::{Kit, weapon, weapon_of};
use crate::battle::{Action, Battle};
use crate::blasts::{Blast, GRENADE_RADIUS};
use crate::contest::{self, Contest, RADIUS, Turn, Wound};
use crate::enemies::{Events, Rules};
use crate::geometry::{Door, Obstacle, Vec3, high, magnitude, vec3};
use crate::gunfire::Aim;
use crate::loose::Passer;
use crate::model::{item, kind};
use crate::place::entry;
use crate::play::Play;
use crate::rivals::Outcome;
use crate::session::{Pack, group, message, take};
use crate::wave::Call;

const BARREL_RADIUS: f32 = 3.6;
const BARREL_DAMAGE: f32 = 90.0;
const CHARGE_DAMAGE: f32 = 45.0;
const FASTEST: f32 = 9.0; // Nobody walks faster, in metres a second.

const ELBOWS: f32 = 0.08; // The room beside a body in which it pushes things.
const EYES: Vec3 = vec3(0.0, 1.5, 0.0); // Of a fighter, above his feet, and his size around them.
const LOW: Vec3 = vec3(-RADIUS, 0.0, -RADIUS);
const HIGH: Vec3 = vec3(RADIUS, 1.72, RADIUS);

/// How it stands with the enemies of a level.
#[derive(Clone, Copy)]
pub struct Count {
    pub all: usize,
    pub fallen: usize,
    /// Those who can still fight, and those who still guard the portal.
    pub standing: usize,
    pub guards: usize,
}

impl Play<'_> {
    // Enemies.

    pub fn count(&self, level: usize) -> Count {
        let mut count = Count { all: 0, fallen: 0, standing: 0, guards: 0 };
        if let Some(troop) = &self.now.troops[level] {
            let ids = &self.place.patrols[level];
            for k in 0..ids.len() {
                let enemy = &troop.enemies[k];
                count.all += 1;
                count.fallen += !enemy.alive() as usize;
                count.standing += enemy.stands() as usize;
                count.guards += (enemy.alive() && self.place.spawns[ids[k]].guard) as usize;
            }
        }
        count
    }

    /// The number of the boss of a wave, and the share of its health that it still has.
    pub fn boss(&self, level: usize) -> Option<(usize, f32)> {
        if let Some(troop) = &self.now.troops[level] {
            let ids = &self.place.patrols[level];
            for k in 0..ids.len() {
                if troop.boss == Some(ids[k]) {
                    return Some((ids[k], high(0.0, troop.enemies[k].health / troop.boss_health)));
                }
            }
        }
        None
    }

    /// Whether an enemy on the hunt is close to a door.
    pub fn hunted(&self, door: &Door, within: f32) -> bool {
        if let Some(troop) = &self.now.troops[self.place.sectors[door.a].level] {
            for enemy in &troop.enemies {
                let at = enemy.position;
                if enemy.aware && enemy.alive() && magnitude(at.y - door.base) < 2.0 && door.distance(at) < within
                {
                    return true;
                }
            }
        }
        false
    }

    /// Lets something happen to the enemies of a level. Returns their answer and what they have done.
    pub fn fight(&mut self, level: usize, action: Action) -> (u32, Events) {
        let troop = match self.now.troops[level].take() {
            Some(troop) => troop,
            None => return (0, Events::new()),
        };
        let terms = self.terms;
        let rules = Rules {
            toughness: terms.toughness,
            vigour: terms.vigour,
            sight: terms.sight,
            noise: self.now.noise,
            brace_time: terms.brace_time,
        };
        let mut battle = Battle::new(self.place, rules, troop);
        let answer = battle.happen(action);
        let (ids, poses, shots, events) = (battle.ids, battle.poses, battle.shots, battle.events);
        self.now.noise = battle.rules.noise;
        self.now.troops[level] = Some(battle.now);
        for k in 0..ids.len() {
            if let Some(pose) = poses[k] {
                self.draw(group::ENEMY, ids[k], pose.placement);
                self.embody(ids[k], pose.body);
            }
        }
        for i in 0..shots.len() {
            if let Some(placement) = shots[i] {
                self.draw(group::SHOT, i, placement);
            }
        }
        for sound in &events.heard {
            self.done.heard.push(*sound);
        }
        (answer, events)
    }

    /// Puts the box in which shots hit an enemy where he is now.
    fn embody(&mut self, id: usize, body: Obstacle) {
        if self.now.bodies[id] != body {
            self.now.bodies[id] = body;
            self.place.bodies[id] = body;
            self.done.bodies.push(id);
        }
    }

    /// A tick for the enemies on the player's level.
    pub fn skirmish(&mut self, player: Vec3, dt: f32) {
        let level = self.place.sectors[self.place.room_at(player)].level;
        let events = self.fight(level, Action::Tick(player, dt)).1;
        self.strip(&events.falls);
        for step in &events.steps {
            self.done.steps.push(*step);
        }
        self.hurt(events.damage, events.from);
        for burst in &events.bursts {
            self.explode(Blast::new(burst.0, GRENADE_RADIUS, burst.1));
        }
    }

    /// Calls up a wave and returns its size.
    pub fn call(&mut self, level: usize, call: Call) -> u32 {
        for i in 0..self.now.missiles.len() {
            self.now.missiles[i].life = 0.0;
        }
        self.fight(level, Action::Call(call)).0
    }

    /// Notes a wound that the player has dealt.
    pub fn credit(&mut self, fatal: bool) {
        self.done.struck = true;
        self.done.felled = self.done.felled || fatal;
    }

    /// Lets the fallen leave what they had. Tarspawn burst.
    pub fn strip(&mut self, falls: &[(u32, Vec3)]) {
        self.done.kills += falls.len() as u32;
        if let Some(run) = &mut self.now.run {
            run.fresh += falls.len() as u32;
        }
        for fall in falls {
            let (kind, at) = *fall;
            if kind == kind::TARSPAWN {
                self.now.charges.push(at.plus(0.0, 0.45, 0.0));
            }
            if self.wants_pack(kind) {
                let slot = self.now.dropped % self.now.packs.len();
                self.now.packs[slot] = Pack { at, kind, lies: true };
                self.now.dropped += 1;
            }
        }
    }

    pub fn set_off(&mut self) {
        while let Some(at) = self.now.charges.pop() {
            self.explode(Blast::new(at, GRENADE_RADIUS, CHARGE_DAMAGE));
        }
    }

    // Loose things.

    /// Everybody but the player who is on foot, as if he stood still.
    fn others(&self) -> Vec<Passer> {
        let (mut others, speed) = (Vec::new(), vec3(0.0, 0.0, 0.0));
        if let Some(arena) = &self.now.arena {
            for id in 1..arena.fighters.len() {
                let it = &arena.fighters[id];
                if it.alive() {
                    others.push(Passer { feet: it.feet, speed, radius: RADIUS + ELBOWS, height: HIGH.y });
                }
            }
            return others;
        }
        let level = self.level();
        if let Some(troop) = &self.now.troops[level] {
            let ids = &self.place.patrols[level];
            for k in 0..ids.len() {
                let (enemy, kind) = (&troop.enemies[k], self.place.spawns[ids[k]].kind);
                if kind != kind::ROTFISH && enemy.stands() && enemy.leap <= 0.0 {
                    let build = self.place.breeds.of(kind, enemy.mutant).build;
                    let radius = build.half + ELBOWS;
                    others.push(Passer { feet: enemy.position, speed, radius, height: build.height });
                }
            }
        }
        others
    }

    /// The player and everybody else on foot, with the ways that they have gone since the last tick.
    fn passers(&mut self, player: Vec3, dt: f32) -> Vec<Passer> {
        let mut passers = vec![Passer { feet: player, speed: self.now.pace, radius: 0.42, height: 1.7 }];
        let mut tracks = Vec::new();
        for mut it in self.others() {
            let number = tracks.len();
            if dt > 0.0 && number < self.now.tracks.len() {
                let speed = it.feet.sub(self.now.tracks[number]).scale(1.0 / dt);
                // If one of them has fallen, somebody else has this place in the list.
                if speed.length() <= FASTEST {
                    it.speed = speed;
                }
            }
            tracks.push(it.feet);
            passers.push(it);
        }
        self.now.tracks = tracks;
        passers
    }

    pub fn push_things(&mut self, player: Vec3, dt: f32) {
        let (passers, level) = (self.passers(player, dt), self.level());
        let mut moving = Vec::new();
        for thing in &self.now.clutter.things {
            moving.push(thing.awake());
        }
        let blown = self.now.clutter.tick(self.place, level, &passers, dt);
        for at in blown {
            let mut blast = Blast::new(at, BARREL_RADIUS, BARREL_DAMAGE);
            blast.owner = if self.in_match() { None } else { Some(0) };
            self.explode(blast);
        }
        for i in 0..self.now.clutter.things.len() {
            let thing = &self.now.clutter.things[i];
            // One that has just come to rest has also moved.
            let moved = moving[i] || thing.awake() || thing.gone;
            if moved || self.now.drawn.placements[group::THING][i].is_none() {
                let mut pose = thing.pose(&self.place.props[i]);
                if pose.shown {
                    pose.room = Some(self.place.room_at(pose.origin));
                }
                self.draw(group::THING, i, pose);
            }
        }
    }

    // Matches.

    /// Lets something happen in the match.
    pub fn bout(&mut self, action: contest::Action) -> Outcome {
        let arena = match self.now.arena.take() {
            Some(arena) => arena,
            None => return Outcome::new(),
        };
        let mut contest = Contest::new(self.place, arena);
        contest.happen(action);
        let done = contest.done;
        self.now.arena = Some(contest.now);
        done
    }

    pub fn compete(&mut self, player: Vec3, dt: f32) {
        let turn = Turn {
            dt,
            skipped: self.terms.orders.skipped,
            feet: player,
            yaw: self.terms.orders.yaw,
            dead: self.status.dead,
            kit: self.status.kit,
        };
        let done = self.bout(contest::Action::Tick(turn));
        self.follow(&done);
    }

    /// Lets the rest of the game know what the fighters have done, and carries out their shots.
    fn follow(&mut self, done: &Outcome) {
        self.announce(done);
        if done.started {
            self.start();
        }
        if !done.items.is_empty() {
            for item in &done.items {
                self.done.takes.push(spoil(*item));
                self.tell(message::SPOIL, *item as usize);
            }
            if let Some(arena) = &self.now.arena {
                let kit = arena.fighters[0].kit;
                self.arm(kit);
            }
        }
        self.hurt(done.damage, done.from);
        for shot in &done.shots {
            self.done.volleys.push((shot.weapon, shot.feet));
            let (eye, up) = (shot.feet.add(EYES), vec3(0.0, 1.0, 0.0));
            self.discharge(Aim { eye, forward: shot.forward, right: shot.right, up }, shot.weapon, shot.who);
        }
    }

    fn announce(&mut self, done: &Outcome) {
        if let Some(carrier) = done.carrier {
            self.tell(message::TURNED, carrier);
        }
        for fall in &done.falls {
            match fall.1 {
                Some(shooter) if shooter != fall.0 => self.tell(message::FRAGGED, 8 * shooter + fall.0),
                _ => self.tell(message::FELL, fall.0),
            }
        }
        for step in &done.steps {
            self.done.treads.push(*step);
        }
        for thing in &done.drawn {
            self.draw(thing.0, thing.1, thing.2);
        }
    }

    /// The player has appeared with new equipment.
    fn start(&mut self) {
        if let Some(arena) = &self.now.arena {
            let me = &arena.fighters[0];
            self.status.feet = Some(me.feet);
            self.status.protection = me.shield;
            self.status.kit = me.kit;
        }
        self.status.dead = false;
        self.status.fade = 0.0;
        self.done.started = true;
    }

    /// Gives the player other equipment. If that comes with a weapon in his hands, he puts his own away.
    pub fn arm(&mut self, kit: Kit) {
        let held = if self.done.started { weapon::SHOTGUN } else { self.status.kit.weapon };
        if kit.weapon != held {
            self.done.stowed = Some(held);
            self.done.raised = true;
        }
        self.status.kit = kit;
    }

    /// Wounds a fighter.
    pub fn harm(&mut self, wound: Wound) {
        let lived = !self.status.dead;
        let done = self.bout(contest::Action::Harm(wound));
        if done.struck && wound.shooter == Some(0) {
            self.credit(!done.falls.is_empty());
        }
        self.follow(&done);
        if lived && self.status.dead {
            let done = self.bout(contest::Action::Fall(wound.shooter));
            self.follow(&done);
        }
    }

    /// The first one who is no ally of a shooter and whom a ray meets, and how far away.
    pub fn first_fighter(
        &self,
        origin: Vec3,
        direction: Vec3,
        limit: f32,
        shooter: usize,
    ) -> Option<(usize, f32)> {
        let arena = match &self.now.arena {
            Some(arena) => arena,
            None => return None,
        };
        let (mut limit, mut found) = (limit, None);
        for id in 0..arena.fighters.len() {
            let it = &arena.fighters[id];
            let ally = arena.infection && it.infected == arena.fighters[shooter].infected;
            if id == shooter || ally || !it.alive() {
                continue;
            }
            let body = Obstacle { lo: it.feet.add(LOW), hi: it.feet.add(HIGH) };
            let distance = entry(&body, origin, direction, limit);
            if distance < limit {
                limit = distance;
                found = Some((id, distance));
            }
        }
        found
    }

    /// The same for the enemies of the campaign.
    pub fn first_enemy(&self, origin: Vec3, direction: Vec3, limit: f32) -> Option<(usize, f32)> {
        let level = self.level();
        let (mut limit, mut found) = (limit, None);
        if let Some(troop) = &self.now.troops[level] {
            let ids = &self.place.patrols[level];
            for k in 0..ids.len() {
                if troop.enemies[k].stands() {
                    let distance = entry(&self.now.bodies[ids[k]], origin, direction, limit);
                    if distance < limit {
                        limit = distance;
                        found = Some((k, distance));
                    }
                }
            }
        }
        found
    }
}

/// The sound of an item that the player picks up in a match.
fn spoil(item: u32) -> u32 {
    if weapon_of(item).is_some() {
        take::WEAPON
    } else if item == item::ARMOUR {
        take::ARMOUR
    } else if item == item::HEALTH {
        take::HEALTH
    } else {
        take::AMMO
    }
}
