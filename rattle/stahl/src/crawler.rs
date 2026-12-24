//! The mutant with four legs climbs a wall, runs across the ceiling and drops down near the player.

use crate::battle::Battle;
use crate::breeds::act;
use crate::enemies::{Enemy, Placement, Way, mode};
use crate::geometry::{TAU, Vec3, atan2, cos, high, low, sin, vec3};
use crate::place::Place;

const FARTHEST: f32 = 12.0; // How far away a wall can be.
/// Where it reaches the wall, to one side of the nearest point.
const ASIDE: [f32; 5] = [0.0, 1.8, -1.8, 3.2, -3.2];
/// It waits for so many seconds before it climbs again, so that the player can fight it on the floor.
const BREAK: f32 = 7.0;
const UP: Vec3 = vec3(0.0, 1.0, 0.0);
const DOWN: Vec3 = vec3(0.0, -1.0, 0.0);

/// The body of a crawler and the room that it climbs in.
struct Climb<'a> {
    place: &'a Place,
    room: usize,
    /// Half its height.
    half: f32,
    /// Half its width with some space around it.
    space: f32,
    pad: Vec3,
    /// The floor under it, and the player's feet.
    at: Vec3,
    player: Vec3,
    /// The height of its middle under the ceiling.
    roof: f32,
}

/// A way up a wall, across the ceiling and down.
#[derive(Clone, Copy)]
struct Path {
    points: [Vec3; 4],
    normal: Vec3,
    score: f32,
}

impl Climb<'_> {
    fn clear(&self, from: Vec3, to: Vec3) -> bool {
        self.place.sweep(self.room, from, to, self.pad)
    }

    /// Whether there is a ceiling right above a point.
    fn covered(&self, point: Vec3) -> bool {
        self.place.cast(point, UP, self.space + 0.08) <= self.space + 0.04
    }

    /// Where the crawler touches a wall, seen from a point next to it. The wall has to reach from the
    /// floor to the ceiling.
    fn foot(&self, from: Vec3, normal: Vec3) -> Option<Vec3> {
        let hit = self.place.strike(from, normal.scale(-1.0), FARTHEST)?;
        if hit.distance < self.space || hit.normal.dot(normal) < 0.99 {
            return None;
        }
        let wall = self.place.obstacles[hit.obstacle];
        if wall.hi.y < self.roof || wall.lo.y > self.at.y + self.half {
            return None;
        }
        Some(from.sub(normal.scale(hit.distance - self.space)))
    }

    /// Where the crawler comes down from a place on the ceiling, and how bad that is. There is none if it
    /// can't, or if that isn't below a limit.
    fn landing(&self, corner: Vec3, over: Vec3, walk: f32, limit: f32) -> Option<(Vec3, f32)> {
        let s = &self.place.sectors[self.room];
        if !s.contains(over.x, over.z, -0.65) || !self.covered(over) {
            return None;
        }
        let land = vec3(over.x, self.at.y, over.z);
        let distance = land.sub(self.player).length();
        let score = distance + 0.43 * walk;
        let ground = self.place.cast(land.plus(0.0, 0.1, 0.0), DOWN, 0.2) < 0.19;
        let step = self.place.ground(land) - land.y;
        if score >= limit || distance < 0.95 || !ground || step > 0.12 || step < -0.12 {
            return None;
        }
        if !self.clear(corner, over) || !self.clear(over, land.plus(0.0, self.half, 0.0)) {
            return None;
        }
        Some((land, score))
    }

    /// The best way over one wall, if its score is below a limit.
    fn over_wall(&self, from: Vec3, normal: Vec3, mut limit: f32) -> Option<Path> {
        let base = self.at.plus(0.0, self.half, 0.0);
        let foot = self.foot(from, normal)?;
        let corner = vec3(foot.x, self.roof, foot.z);
        if !self.covered(corner) || !self.clear(base, foot) || !self.clear(foot, corner) {
            return None;
        }
        let walk = foot.sub(base).length();
        let mut run = low(high(self.player.sub(foot).dot(normal) - 1.2, 3.0), 10.0);
        let mut best = None;
        while run >= 2.45 {
            let over = corner.add(normal.scale(run));
            if let Some((land, score)) = self.landing(corner, over, walk, limit) {
                let points = [self.under(foot), self.under(corner), self.under(over), land];
                best = Some(Path { points, normal, score });
                limit = score;
            }
            run -= 1.0;
        }
        best
    }

    /// The lowest point of the body around a middle.
    fn under(&self, middle: Vec3) -> Vec3 {
        middle.sub(UP.scale(self.half))
    }

    fn search(&self) -> Option<Path> {
        let (mut best, mut limit) = (None, 1.0e9);
        let base = self.at.plus(0.0, self.half, 0.0);
        for (x, z) in [(1.0, 0.0), (-1.0, 0.0), (0.0, 1.0), (0.0, -1.0)] {
            let normal = vec3(x, 0.0, z);
            for aside in ASIDE {
                let from = base.plus(-z * aside, 0.0, x * aside);
                if !self.place.sectors[self.room].contains(from.x, from.z, 0.0) {
                    continue;
                }
                if let Some(path) = self.over_wall(from, normal, limit) {
                    limit = path.score;
                    best = Some(path);
                }
            }
        }
        best
    }
}

impl Battle<'_> {
    /// Looks for a way up. Every part of it has to be free, so a gallery, a doorway or a low ceiling can
    /// keep the crawler on the floor.
    pub fn climb(&mut self, k: usize, player: Vec3) {
        self.now.enemies[k].rest = BREAK;
        let build = self.place.breeds.crawler().build;
        let at = self.now.enemies[k].position;
        let room = self.place.room_at(at);
        let (half, space) = (build.height * 0.5, build.half + 0.04);
        let roof = self.place.sectors[room].roof - space;
        if roof - (at.y + half) < 2.0 {
            return;
        }
        let pad = vec3(build.half, half - 0.01, build.half);
        let climb = Climb { place: &*self.place, room, half, space, pad, at, player, roof };
        if let Some(path) = climb.search() {
            let enemy = &mut self.now.enemies[k];
            enemy.way = Way::new(path.points.to_vec());
            enemy.yaw = atan2(path.normal.z, path.normal.x);
            enemy.clock = 0.0;
            enemy.mode = mode::TRAVERSE;
        }
    }

    /// Runs along the four parts of its way. It falls on the last one.
    pub fn traverse(&mut self, k: usize, dt: f32) {
        let run = self.place.breeds.crawler().manner.run;
        let enemy = &mut self.now.enemies[k];
        let delta = enemy.way.point(0).sub(enemy.position);
        let distance = delta.length();
        let speed = if enemy.way.len() == 1 { low(14.0, 1.0 + 18.0 * enemy.clock) } else { run };
        if distance > speed * dt {
            enemy.position = enemy.position.add(delta.scale(speed * dt / distance));
        } else {
            enemy.position = enemy.way.point(0);
            enemy.way.pass(1);
            enemy.clock = 0.0;
            if enemy.way.is_empty() {
                enemy.mode = mode::HUNT;
                enemy.replan = 0.0;
                enemy.cooldown = 0.45;
                enemy.rest = BREAK;
            }
        }
        self.show(k, act::RUN);
    }

    /// Turns the crawler with its feet towards the wall or the ceiling. The enemy's position is always
    /// the bottom of its box, even if it hangs upside down.
    pub fn cling(&self, enemy: &Enemy, p: &mut Placement) {
        let half = self.place.breeds.crawler().build.height * 0.5;
        let centre = p.origin.plus(0.0, half, 0.0);
        let inward = p.x;
        let delta = enemy.way.point(0).sub(enemy.position);
        let near = low(high(1.0 - delta.length() / 0.75, 0.0), 1.0);
        let bend = TAU * 0.25 * near;
        let (c, s) = (cos(bend), sin(bend));
        match enemy.way.len() {
            4 => {
                let forward = if delta.length() > 0.001 { delta.unit() } else { inward.scale(-1.0) };
                p.x = forward.scale(c).add(UP.scale(s));
                p.y = UP.scale(c).sub(forward.scale(s));
            }
            3 => {
                p.x = UP.scale(c).add(inward.scale(s));
                p.y = inward.scale(c).sub(UP.scale(s));
            }
            2 => p.y = UP.scale(-1.0),
            _ => {
                let turn = low(1.0, enemy.clock / 0.47) * (TAU * 0.5);
                p.x = inward.scale(cos(turn)).sub(UP.scale(sin(turn)));
                p.y = UP.scale(-cos(turn)).sub(inward.scale(sin(turn)));
            }
        }
        p.z = p.x.cross(p.y);
        p.origin = centre.sub(p.y.scale(half));
    }
}
