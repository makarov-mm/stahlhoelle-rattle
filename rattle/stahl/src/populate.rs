//! Posts the enemies of a level in its rooms.

use crate::geometry::{Vec3, vec3};
use crate::levels::{GARRISONS, POOL_FISH};
use crate::model::{Plan, ROOMS, Spawn, Step, World, kind};
use crate::random::Random;

const POSTS: [Vec3; 6] = [
    vec3(-2.0, 0.0, 1.0),
    vec3(3.0, 0.0, 3.0),
    vec3(-3.0, 0.0, -2.0),
    vec3(2.0, 0.0, -4.0),
    vec3(0.0, 0.0, 7.0),
    vec3(-8.0, 0.0, -1.0),
];

/// One turn for each plot of a hall, then one for each single room, then one for every room.
fn turns(world: &World, plan: &Plan, random: &mut Random) -> Vec<usize> {
    let mut shuffled = plan.interior.clone();
    random.shuffle(&mut shuffled);
    let (mut turns, mut single, mut rooms) = (Vec::new(), Vec::new(), Vec::new());
    for id in &shuffled {
        if *id == plan.pool {
            continue;
        }
        rooms.push(*id);
        let plots = world.sectors[*id].plots;
        if plots == 1 {
            single.push(*id);
            continue;
        }
        for _ in 0..plots {
            turns.push(*id);
        }
    }
    turns.extend_from_slice(&single);
    turns.extend_from_slice(&rooms);
    turns
}

/// How many enemies each room has so far.
struct Stationed(Vec<usize>);

impl Stationed {
    fn patrol(&mut self, world: &World, kind: u32, room: usize, guard: bool) -> Spawn {
        let n = self.0[room];
        self.0[room] += 1;
        let s = &world.sectors[room];
        if s.plots > 1 {
            let centre = s.hall_plots[n % s.plots].centre().plus(0.0, s.base, 0.0);
            let hand = if (room + n) % 2 == 1 { 1.0 } else { -1.0 };
            let post = if n < s.plots {
                centre.plus(-3.0, 0.0, hand * 2.5)
            } else {
                centre.plus(3.0, 0.0, -hand * 4.0)
            };
            return Spawn { kind, post, beat: post.plus(4.0, 0.0, hand), guard, crawler: false };
        }
        let offset = POSTS[n % POSTS.len()];
        let post = s.floor().plus(offset.x, offset.y, offset.z);
        Spawn { kind, post, beat: post.plus(1.5, 0.0, 0.0), guard, crawler: false }
    }
}

fn fish(post: Vec3, beat: Vec3) -> Spawn {
    Spawn::new(kind::ROTFISH, post, beat)
}

/// The enemies of all levels in the order of their numbers.
pub struct Garrison {
    first: Vec<Spawn>,
    extra: Vec<Spawn>,
    fish: Vec<Spawn>,
}

impl Garrison {
    pub fn new() -> Garrison {
        let mut first = Vec::new();
        for (post, beat) in POOL_FISH {
            first.push(fish(post, beat));
        }
        Garrison { first, extra: Vec::new(), fish: Vec::new() }
    }

    /// Posts the garrison of a level, some extra enemies, and the fish of its pool.
    pub fn muster(&mut self, world: &World, random: &mut Random, plan: &Plan, extra: usize) -> Step<()> {
        let turns = turns(world, plan, random);
        if turns.is_empty() {
            return Err("No room for a patrol");
        }
        let mut stationed = Stationed(vec![0; ROOMS]);
        let mut next = 0;
        let mut roster = Vec::new();
        for squad in GARRISONS[plan.stage] {
            for _ in 0..squad.count {
                if squad.guard {
                    self.first.push(stationed.patrol(world, squad.kind, plan.guard, true));
                    continue;
                }
                self.first.push(stationed.patrol(world, squad.kind, turns[next % turns.len()], false));
                next += 1;
                roster.push(squad.kind);
            }
        }
        if roster.is_empty() {
            return Err("A level has no ordinary enemies");
        }
        let water = world.sectors[plan.pool].floor();
        self.extra.push(fish(water.plus(-4.0, -1.0, -4.0), water.plus(0.0, -1.0, -2.0)));
        for _ in 1..extra {
            let breed = roster[random.draw(roster.len())];
            self.extra.push(stationed.patrol(world, breed, turns[next % turns.len()], false));
            next += 1;
        }
        self.fish.push(fish(water.plus(0.5, -1.0, -5.0), water.plus(-4.5, -1.0, -1.0)));
        Ok(())
    }

    pub fn finish(self) -> Vec<Spawn> {
        let mut all = self.first;
        all.extend_from_slice(&self.extra);
        all.extend_from_slice(&self.fish);
        all
    }
}
