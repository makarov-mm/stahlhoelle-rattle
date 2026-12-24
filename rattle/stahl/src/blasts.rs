//! Rockets and grenades on their way, and everything that explodes.

use crate::arms::{GUNS, weapon};
use crate::battle::{Action, GRAVITY, aimed};
use crate::contest::Wound;
use crate::enemies::{Placement, noise};
use crate::geometry::{Vec3, high, low, vec3};
use crate::play::{CHEST, Play};
use crate::session::{Missile, effect, group};

pub const GRENADE_RADIUS: f32 = 2.7;
const ROCKET_RADIUS: f32 = 4.0;
const BOUNCE: f32 = 0.45; // The share of its speed that a grenade keeps.
const OWN_SHARE: f32 = 0.5; // Of his own rocket that somebody suffers.
const PUSH: f32 = 9.0; // The speed that an explosion right beside the player gives him, in metres a second.
const LIFT: f32 = 5.0;
const JOLT: f32 = 0.05; // Radians.
const GLOW: Vec3 = vec3(110.0, 52.0, 14.0);
const GLOWING: f32 = 0.45; // Seconds.
const STILL: Vec3 = vec3(0.0, 0.0, 0.0);

/// Something that goes off.
#[derive(Clone, Copy)]
pub struct Blast {
    pub centre: Vec3,
    pub radius: f32,
    /// In its middle.
    pub damage: f32,
    /// The fighter that it comes from, and the part of the damage that he suffers himself.
    pub owner: Option<usize>,
    pub own_share: f32,
}

impl Blast {
    pub fn new(centre: Vec3, radius: f32, damage: f32) -> Blast {
        Blast { centre, radius, damage, owner: None, own_share: 1.0 }
    }
}

impl Play<'_> {
    /// Moves the rockets and grenades on. A rocket bursts on whatever it meets, a grenade on somebody or a
    /// loose thing, or when its time is up.
    pub fn fly(&mut self, dt: f32) {
        for i in 0..self.now.missiles.len() {
            let mut missile = self.now.missiles[i];
            if missile.life > 0.0 {
                let burst = self.advance(&mut missile, dt);
                self.now.missiles[i] = missile;
                if let Some(blast) = burst {
                    self.explode(blast);
                }
            }
            let mut placement = Placement::hidden();
            if missile.life > 0.0 {
                let moves = missile.velocity.length() > 0.1;
                placement = aimed(missile.position, if moves { missile.velocity } else { vec3(1.0, 0.0, 0.0) });
                placement.shown = true;
            }
            placement.picture = missile.grenade as u32;
            self.draw(group::MISSILE, i, placement);
        }
    }

    /// Moves one of them on. Returns the explosion if it bursts.
    fn advance(&mut self, missile: &mut Missile, dt: f32) -> Option<Blast> {
        if missile.grenade {
            missile.velocity.y -= GRAVITY * dt;
        }
        let (from, way) = (missile.position, missile.velocity.unit());
        let reach = missile.velocity.length() * dt;
        let wall = self.place.strike(from, way, reach);
        let free = match wall {
            Some(hit) => hit.distance,
            None => reach,
        };
        let thing = match self.now.clutter.first(self.place, from, way, free) {
            Some(mark) => mark.distance,
            None => free,
        };
        let far = self.nearest(from, way, thing, missile.owner);
        missile.life -= dt;
        let burst = missile.life <= 0.0 || far < thing || thing < free || (!missile.grenade && far < reach);
        match wall {
            Some(hit) if missile.grenade && !burst => self.bounce(missile, way, hit.distance, hit.normal),
            _ => missile.position = from.add(way.scale(low(far, reach))),
        }
        missile.trail -= dt;
        if missile.trail <= 0.0 {
            let size = if missile.grenade { 0.16 } else { 0.28 };
            self.show(effect::SMOKE, missile.position.sub(way.scale(0.3)), STILL, size);
            missile.trail = 0.035;
        }
        if !burst {
            return None;
        }
        missile.life = 0.0;
        let (weapon, radius) = if missile.grenade {
            (weapon::GRENADE_LAUNCHER, GRENADE_RADIUS)
        } else {
            (weapon::ROCKET_LAUNCHER, ROCKET_RADIUS)
        };
        let mut blast = Blast::new(missile.position.sub(way.scale(0.1)), radius, GUNS[weapon].damage);
        blast.owner = Some(missile.owner);
        blast.own_share = OWN_SHARE;
        Some(blast)
    }

    /// A grenade bounces off the level and loses speed.
    fn bounce(&mut self, missile: &mut Missile, way: Vec3, distance: f32, normal: Vec3) {
        missile.position = missile.position.add(way.scale(high(0.0, distance - 0.02)));
        let speed = missile.velocity;
        missile.velocity = speed.sub(normal.scale(2.0 * speed.dot(normal))).scale(BOUNCE);
        self.sound(noise::BOUNCE, missile.position);
        if missile.velocity.length() < 0.6 {
            missile.velocity = STILL;
        }
    }

    pub fn explode(&mut self, it: Blast) {
        self.sound(noise::BLAST, it.centre);
        if self.in_match() {
            self.blast_fighters(&it);
        } else {
            self.blast_enemies(&it);
        }
        self.now.clutter.blast(self.place, it.centre, it.radius, it.damage);
        if !self.in_match() {
            self.blast_glass(&it);
        }
        self.shake(&it);
        self.show(effect::BURST, it.centre, STILL, it.radius);
        self.flash(it.centre.plus(0.0, 0.3, 0.0), GLOW, GLOWING);
        // The deck below is left scorched.
        if let Some(floor) = self.place.strike(it.centre, vec3(0.0, -1.0, 0.0), it.radius * 0.6) {
            let at = it.centre.plus(0.0, 0.012 - floor.distance, 0.0);
            self.show(effect::SCORCH, at, floor.normal, it.radius * 5.0);
        }
    }

    fn blast_enemies(&mut self, it: &Blast) {
        let level = self.place.sectors[self.place.room_at(it.centre)].level;
        if self.count(level).standing == 0 {
            return;
        }
        let events = self.fight(level, Action::Blast(it.centre, it.radius, it.damage)).1;
        if it.owner == Some(0) && !events.wounds.is_empty() {
            self.credit(!events.falls.is_empty());
        }
        for wound in &events.wounds {
            let acid = if wound.1 { 1.0 } else { 0.0 };
            self.show(effect::BLOOD, wound.0, wound.0.sub(it.centre).unit(), acid);
        }
        self.strip(&events.falls);
    }

    fn blast_fighters(&mut self, it: &Blast) {
        let count = match &self.now.arena {
            Some(arena) => arena.fighters.len(),
            None => 0,
        };
        for victim in 0..count {
            let at = match &self.now.arena {
                Some(arena) => arena.fighters[victim].feet.add(CHEST),
                None => return,
            };
            let part = 1.0 - at.sub(it.centre).length() / it.radius;
            if part > 0.0 {
                let share = if it.owner == Some(victim) { it.own_share } else { 1.0 };
                let damage = it.damage * part * share;
                self.harm(Wound { victim, shooter: it.owner, damage, from: Some(it.centre) });
            }
        }
    }

    /// Hurts the player and throws him back and off his feet, whoever has set it off.
    fn shake(&mut self, it: &Blast) {
        let away = self.feet().add(CHEST).sub(it.centre);
        let part = 1.0 - away.length() / it.radius;
        if part > 0.0 && !self.in_match() {
            self.hurt(it.damage * it.own_share * part, Some(it.centre));
            self.done.jolt += JOLT * part;
        }
        if away.length() < it.radius && !self.status.dead && !self.status.complete {
            let way = vec3(away.x, 0.0, away.z).unit();
            let push = way.scale(PUSH * part).plus(0.0, LIFT * part, 0.0);
            self.now.shove = self.now.shove.add(push);
        }
    }
}
