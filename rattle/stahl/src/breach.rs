//! The incubators: something grows in them while the player is near, and their glass breaks.

use crate::battle::Action;
use crate::blasts::Blast;
use crate::enemies::noise;
use crate::geometry::{Vec3, flat, high, low, magnitude, vec3};
use crate::gunfire::Ray;
use crate::levels::ENTRANCES;
use crate::model::stage;
use crate::play::Play;
use crate::session::{effect, message};

const RIPENING: f32 = 10.0; // Seconds.
const STRENGTH: f32 = 32.0; // The damage that breaks the glass.
const GLASS: f32 = 0.86; // Its radius, and what lies between its lower and its upper rim.
const FOOT: f32 = 0.45;
const TOP: f32 = 3.45;
const WINDOW: f32 = -10.825; // The plane of the window before the observation bays.

/// Where a shot hits the glass of an incubator.
#[derive(Clone, Copy)]
struct Glass {
    pod: usize,
    distance: f32,
    at: Vec3,
    normal: Vec3,
}

impl Play<'_> {
    fn opened(&self, pod: usize) -> bool {
        (self.status.open >> pod as u32) & 1 == 1
    }

    /// Something breaks out by itself if the player stays near for some time, but not too near.
    pub fn incubate(&mut self, feet: Vec3, dt: f32) {
        if self.busy() || self.status.dead || self.status.complete || dt <= 0.0 {
            return;
        }
        let room = self.place.room_at(feet);
        for id in 0..self.place.pods.len() {
            let pod = self.place.pods[id];
            // The second one in the very first room only opens for somebody who breaks it.
            let optional = pod.room == ENTRANCES[stage::BASE].start && id != 0;
            let distance = pod.landing.sub(feet).length();
            if self.opened(id) || optional || pod.room != room || distance < 2.1 || distance > 11.0 {
                continue;
            }
            self.now.incubation += dt;
            if self.now.incubation >= RIPENING {
                self.now.incubation = 0.0;
                self.breach(id, false);
            }
            return;
        }
    }

    /// Opens an incubator, if there is room for one more enemy or somebody has broken it.
    fn breach(&mut self, id: usize, broken: bool) {
        if self.opened(id) {
            return;
        }
        let pod = self.place.pods[id];
        let level = self.place.sectors[pod.room].level;
        if self.fight(level, Action::BreakOut(pod)).0 == 0 && !broken {
            return;
        }
        self.status.open |= 1 << id as u32;
        let outward = if flat(pod.forward) > 0.01 {
            vec3(pod.forward.x, 0.0, pod.forward.z).unit()
        } else {
            vec3(1.0, 0.0, 0.0)
        };
        // In a sealed bay, the shards come from this side of the window.
        let reach = if pod.behind_wall { 1.53 } else { 0.96 };
        let at = pod.centre.add(outward.scale(reach)).plus(0.0, 1.55, 0.0);
        self.flash(at, if pod.mature { vec3(0.8, 9.5, 7.8) } else { vec3(7.2, 2.2, 10.5) }, 0.55);
        self.show(effect::BREACH, at, outward, if pod.mature { 1.0 } else { 0.0 });
        self.sound(noise::BREACH, at);
        self.tell(message::BREACH, 0);
    }

    /// Explosions break the glass, too.
    pub fn blast_glass(&mut self, it: &Blast) {
        let radius = it.radius + 0.85;
        for id in 0..self.place.pods.len() {
            let distance = self.place.pods[id].centre.plus(0.0, 1.85, 0.0).sub(it.centre).length();
            if !self.opened(id) && distance < radius {
                self.now.cracks[id] += it.damage * high(0.25, 1.0 - distance / radius);
                if self.now.cracks[id] >= STRENGTH {
                    self.breach(id, true);
                }
            }
        }
    }

    /// Lets a shot break or crack the glass of an incubator, if it hits one before it meets an obstacle, a
    /// thing or somebody. Returns how far it has gone.
    pub fn hit_glass(&mut self, ray: &Ray, wall: f32, stop: f32, enemy: f32) -> Option<f32> {
        if self.in_match() {
            return None;
        }
        let glass = self.first_glass(ray, wall, stop, enemy)?;
        let pod = self.place.pods[glass.pod];
        self.now.cracks[glass.pod] += ray.damage;
        if self.now.cracks[glass.pod] >= STRENGTH {
            self.breach(glass.pod, true);
        } else {
            let mature = if pod.mature { 1.0 } else { 0.0 };
            self.show(effect::CRACK, glass.at, glass.normal, mature);
            let colour = if pod.mature { vec3(0.7, 6.5, 5.4) } else { vec3(5.2, 1.6, 7.6) };
            self.flash(glass.at.add(glass.normal.scale(0.12)), colour, 0.22);
            self.sound(noise::RICOCHET, glass.at);
        }
        Some(if pod.behind_wall { low(glass.distance, wall) } else { glass.distance })
    }

    fn first_glass(&self, ray: &Ray, wall: f32, stop: f32, enemy: f32) -> Option<Glass> {
        let mut nearest = ray.reach;
        let mut found = None;
        for pod in 0..self.place.pods.len() {
            if self.opened(pod) {
                continue;
            }
            let it = self.place.pods[pod];
            let distance = match cylinder(ray, it.centre) {
                Some(distance) if distance < nearest => distance,
                _ => continue,
            };
            let hit = ray.from.add(ray.way.scale(distance));
            if hit.y < it.centre.y + FOOT || hit.y > it.centre.y + TOP {
                continue;
            }
            let mut at = hit;
            if it.behind_wall {
                if stop < wall - 0.02 || enemy < stop || !through_window(ray, wall, it.centre) {
                    continue;
                }
                at = ray.from.add(ray.way.scale(high(0.05, wall - 0.06)));
            } else if distance >= stop || distance >= enemy {
                continue;
            }
            let out = vec3(hit.x - it.centre.x, 0.0, hit.z - it.centre.z);
            let normal = if out.length() > 1e-4 { out.unit() } else { ray.way.scale(-1.0) };
            nearest = distance;
            found = Some(Glass { pod, distance, at, normal });
        }
        found
    }
}

/// How far a ray gets before it meets the glass around a point.
fn cylinder(ray: &Ray, centre: Vec3) -> Option<f32> {
    let (x, z) = (ray.from.x - centre.x, ray.from.z - centre.z);
    let a = ray.way.x * ray.way.x + ray.way.z * ray.way.z;
    if a <= 1e-5 {
        return None;
    }
    let b = x * ray.way.x + z * ray.way.z;
    let inner = b * b - a * (x * x + z * z - GLASS * GLASS);
    if inner < 0.0 {
        return None;
    }
    let root = inner.sqrt();
    let near = (-b - root) / a;
    let distance = if near < 0.05 { (-b + root) / a } else { near };
    if distance < 0.05 { None } else { Some(distance) }
}

/// Whether a ray meets the window in front of an incubator in one of the bays.
fn through_window(ray: &Ray, wall: f32, centre: Vec3) -> bool {
    let at = ray.from.add(ray.way.scale(wall));
    magnitude(at.x - WINDOW) <= 0.18
        && magnitude(at.z - centre.z) <= 2.4
        && at.y >= centre.y + 0.26
        && at.y <= centre.y + 3.88
}
