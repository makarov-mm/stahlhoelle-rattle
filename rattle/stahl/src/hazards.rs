//! What a challenge puts around the player: the shop, the places of a mission with their sparks and
//! wreckage, and the pillars and strikes of a boss.

use crate::battle::standing;
use crate::challenge::{LIMIT, Run, trial};
use crate::enemies::Placement;
use crate::geometry::{TAU, Vec3, between, cos, high, hypot, magnitude, sin, vec3};
use crate::play::Play;
use crate::random::Random;
use crate::session::{EXHIBITS, effect, group, message};

/// The numbers of the game's `Exhibit`.
mod exhibit {
    pub const SHOP: u32 = 0;
    pub const GENERATOR: u32 = 1;
    pub const CONTAINER: u32 = 2;
    pub const RING: u32 = 3;
    pub const COLUMN: u32 = 4;
    pub const SPARK: u32 = 5;
    pub const DEBRIS: u32 = 6;
}

/// What comes with a wave of the survival mode.
mod event {
    pub const NOTHING: u32 = 0;
    pub const SURGE: u32 = 1;
    pub const POWER_FAILURE: u32 = 2;
    pub const SUPPLIES: u32 = 3;
}

const LOOSE: usize = 8; // The first exhibit of those that move.
const NEAR: f32 = 10.0; // Metres.
const FAILING: f64 = 0.65; // The part of an extraction after which the halls begin to come down.
const SIREN_EVERY: f32 = 12.0; // Seconds.
const LAST_SIRENS: f32 = 2.5;

const STRIKE_EVERY: f32 = 5.2; // Seconds between two strikes of a boss,
const RAGING: f32 = 3.4; // and those once it has lost half of its health.
const WARNING: f32 = 1.5; // Those between the siren and a strike.
const QUIET: f32 = STRIKE_EVERY - WARNING;

/// A step from the middle of a circle to its edge.
fn circle(angle: f32, radius: f32) -> Vec3 {
    vec3(cos(angle) * radius, 0.0, sin(angle) * radius)
}

type Shown = [Placement; EXHIBITS];

impl Play<'_> {
    pub fn surround(&mut self, run: &mut Run, feet: Vec3, dt: f32) {
        if !run.waves() && !run.field() {
            return;
        }
        if run.waves() && run.eventful != run.wave {
            self.bring_event(run);
        }
        let mut shown = [Placement::hidden(); EXHIBITS];
        match run.kind {
            trial::SURVIVAL => self.keep_shop(run, &mut shown),
            trial::BOSS_RUSH => self.threaten(run, feet, dt, &mut shown),
            _ => {
                self.mark_targets(run, feet, &mut shown);
                if run.kind == trial::EXTRACTION {
                    self.collapse(run, feet, dt, &mut shown);
                }
            }
        }
        for i in 0..EXHIBITS {
            self.draw(group::EXHIBIT, i, shown[i]);
        }
    }

    fn exhibit(&self, kind: u32, at: Vec3, yaw: f32) -> Placement {
        let mut it = standing(at, yaw);
        it.picture = kind;
        it.room = Some(self.place.room_at(at));
        it
    }

    /// A light for a single tick.
    fn glow(&mut self, at: Vec3, colour: Vec3) {
        self.show(effect::GLOW, at, colour, 0.0);
    }

    fn bring_event(&mut self, run: &mut Run) {
        run.eventful = run.wave;
        run.threat = 0.0;
        if run.kind != trial::SURVIVAL {
            return;
        }
        let mut random = Random::new(run.seed ^ run.wave.wrapping_mul(0x9e37_79b9));
        run.event = if run.wave == 1 || run.wave % 5 == 0 {
            event::NOTHING
        } else if run.wave % 3 == 0 {
            event::SURGE
        } else if random.draw(3) == 0 {
            event::POWER_FAILURE
        } else if random.draw(2) == 0 {
            event::SUPPLIES
        } else {
            event::NOTHING
        };
        match run.event {
            event::SURGE => self.tell(message::SURGE, 0),
            event::POWER_FAILURE => self.tell(message::POWER_FAILURE, 0),
            event::SUPPLIES => {
                self.status.kit.supply();
                self.tell(message::SUPPLIES, 0);
            }
            _ => {}
        }
    }

    fn keep_shop(&mut self, run: &mut Run, shown: &mut Shown) {
        run.dark = !run.between && run.event == event::POWER_FAILURE;
        if run.between {
            shown[0] = self.exhibit(exhibit::SHOP, run.shop(), 0.0);
            self.glow(run.shop().plus(0.0, 1.9, 0.0), vec3(0.4, 5.0, 3.0));
        }
    }

    /// The next place of a mission glows if it is near. Broken generators also throw sparks.
    fn mark_targets(&mut self, run: &Run, feet: Vec3, shown: &mut Shown) {
        let broken = run.kind == trial::BLACKOUT;
        for i in run.done..run.targets.len() {
            let kind = if broken { exhibit::GENERATOR } else { exhibit::CONTAINER };
            shown[i] = self.exhibit(kind, run.targets[i], 0.0);
        }
        if run.done == run.targets.len() {
            return;
        }
        let target = run.targets[run.done];
        if self.place.room_at(target) != self.place.room_at(feet) && target.sub(feet).length() >= NEAR {
            return;
        }
        let top = target.plus(0.0, if broken { 1.6 } else { 1.0 }, 0.0);
        self.glow(top, if broken { vec3(5.0, 0.4, 0.1) } else { vec3(0.1, 3.0, 1.0) });
        let time = self.status.elapsed;
        if broken && sin(time * 7.0) > 0.35 {
            for i in 0..6 {
                let part = (time * 3.0 + i as f32 * 0.17) % 1.0;
                let way = circle(i as f32 * 2.4, part * 0.7).plus(0.0, 1.3 * part - 1.6 * part * part, 0.0);
                shown[LOOSE + i] = self.exhibit(exhibit::SPARK, top.add(way), i as f32);
            }
            self.glow(top.plus(0.0, 0.23, 0.0), vec3(3.0, 6.0, 16.0));
        }
    }

    /// Towards the end of an extraction, more and more comes down in the player's room.
    fn collapse(&mut self, run: &mut Run, feet: Vec3, dt: f32, shown: &mut Shown) {
        if run.seconds <= LIMIT * FAILING {
            return;
        }
        let failure = between(((run.seconds / LIMIT - FAILING) / 0.35) as f32, 0.0, 1.0);
        run.calm -= dt;
        if run.calm <= 0.0 {
            self.done.siren = true;
            run.calm = if run.lockdown() { LAST_SIRENS } else { SIREN_EVERY };
        }
        let floor = self.place.sectors[self.place.room_at(feet)].floor();
        let count = 1 + (failure * 7.0) as usize;
        for i in 0..count {
            let age = high(0.0, failure * 7.0 - i as f32);
            let mut at = floor.add(circle(i as f32 * 2.4, 2.0 + 0.67 * i as f32));
            at.y = floor.y + 0.17 + high(0.0, 6.0 - age * age * 23000.0);
            shown[LOOSE + i] = self.exhibit(exhibit::DEBRIS, at, 2.4 * i as f32);
        }
        if sin(self.status.elapsed * 6.0) > 0.0 {
            self.glow(feet.plus(0.0, 2.7, 0.0), vec3(5.0 + 12.0 * failure, 0.15, 0.03));
        }
    }

    /// Pillars turn around a boss. Every few seconds it strikes where the player has been when the siren went
    /// off, and at more and more places around him.
    fn threaten(&mut self, run: &mut Run, feet: Vec3, dt: f32, shown: &mut Shown) {
        let rage = match self.boss(self.level()) {
            Some(boss) if boss.1 > 0.0 && !run.between => boss.1 < 0.5,
            _ => return,
        };
        let count = if run.wave < 5 { run.wave as usize } else { 6 };
        let time = self.status.elapsed;
        for i in 0..count {
            let angle = i as f32 * TAU / count as f32 + time * 0.14;
            let mut pillar = self.exhibit(exhibit::COLUMN, run.arrival.add(circle(angle, 5.0 + sin(time))), time);
            pillar.y.y = (if rage { 3.0 } else { 1.6 }) + 0.6 * sin(time * 2.0 + i as f32);
            shown[LOOSE + i] = pillar;
        }
        if run.threat < QUIET {
            // Rage only shortens the quiet part, so that nobody misses the siren.
            run.threat += dt * if rage { QUIET / (RAGING - WARNING) } else { 1.0 };
            if run.threat < QUIET {
                return;
            }
            run.threat = QUIET;
            run.strike = feet;
            self.done.siren = true;
        } else {
            run.threat += dt;
        }
        let caught = self.mark_strike(run, feet, count, shown);
        if run.threat >= STRIKE_EVERY {
            run.threat = 0.0;
            if caught {
                self.hurt(8.0 + run.wave as f32 * 2.0, Some(run.strike));
            }
        }
    }

    /// Shows where a boss will strike. Returns whether that would hit the player.
    fn mark_strike(&mut self, run: &Run, feet: Vec3, count: usize, shown: &mut Shown) -> bool {
        let radius = match run.wave {
            1 => 1.65,
            5 => 2.3,
            _ => 1.45,
        };
        let mut caught = false;
        for i in 0..count {
            let way = match run.wave {
                _ if i == 0 => vec3(0.0, 0.0, 0.0),
                3 => vec3(if i == 1 { 3.0 } else { -3.0 }, 0.0, 0.0),
                _ => circle(i as f32 * TAU / (count - 1) as f32, 3.7),
            };
            let at = if i > 0 && run.wave == 2 { run.arrival } else { run.strike.add(way) };
            let mut ring = self.exhibit(exhibit::RING, at, 0.0);
            ring.x.x = radius;
            ring.z.z = radius;
            shown[i] = ring;
            self.glow(at.plus(0.0, 0.3, 0.0), vec3(6.0, 0.2, 0.0));
            let inside = hypot(feet.x - at.x, feet.z - at.z) < radius && magnitude(feet.y - at.y) < 0.8;
            caught = caught || inside;
        }
        caught
    }
}
