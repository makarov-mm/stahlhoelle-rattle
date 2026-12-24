//! Doubles the garrison. Some of the reinforcements hold the stairwells.

use crate::breeds::manner;
use crate::geometry::{STOREY, sector_at};
use crate::model::{LEVELS, STAIRS, STAIRS_PER_LEVEL, Spawn, Step, World, kind};

/// Which spawns a level's reinforcements copy: all ordinary ones, and those of them that shoot.
struct Rosters {
    patrols: Vec<Vec<usize>>,
    shooters: Vec<Vec<usize>>,
}

fn rosters(world: &World) -> Step<Rosters> {
    let mut rosters = Rosters { patrols: Vec::new(), shooters: Vec::new() };
    for _ in 0..LEVELS {
        rosters.patrols.push(Vec::new());
        rosters.shooters.push(Vec::new());
    }
    for i in 0..world.spawns.len() {
        let spawn = world.spawns[i];
        if spawn.special() {
            continue;
        }
        let level = world.sectors[sector_at(&world.sectors, spawn.post)].level;
        rosters.patrols[level].push(i);
        if !manner(spawn.kind).bites() {
            rosters.shooters[level].push(i);
        }
    }
    for patrols in &rosters.patrols {
        if patrols.is_empty() {
            return Err("A level has no patrols to reinforce");
        }
    }
    Ok(rosters)
}

/// Two posts for each stairwell, one at the bottom and one at the top.
fn stair_guard(world: &World, seed: u32, level: usize, post: usize, roster: &[usize]) -> Spawn {
    let stair = STAIRS + level * STAIRS_PER_LEVEL + post / 2;
    let hall = &world.sectors[stair];
    let upper = post % 2 != 0;
    let pattern = seed.wrapping_add(stair as u32);
    let crawler = upper == (pattern & 1 != 0);
    let side = if upper == (pattern & 2 != 0) { 7.5 } else { -7.5 };
    let height = hall.base + if upper { STOREY } else { 0.0 };
    let at = hall.centre().plus(side, height, -3.0);
    let kind = if crawler { kind::DOG } else { world.spawns[roster[pattern as usize % roster.len()]].kind };
    Spawn { kind, post: at, beat: at.plus(0.0, 0.0, 6.0), guard: false, crawler }
}

pub fn reinforce(world: &mut World, seed: u32) -> Step<()> {
    let rosters = rosters(world)?;
    let shift = seed as usize;
    let original = world.spawns.len();
    let mut stair_posts = [0usize; LEVELS];
    for i in 0..original {
        let mut source = world.spawns[i];
        let mut id = sector_at(&world.sectors, source.post);
        let level = world.sectors[id].level;
        let patrols = &rosters.patrols[level];
        if source.special() {
            source = world.spawns[patrols[(i + shift) % patrols.len()]];
            id = sector_at(&world.sectors, source.post);
        }
        let shooters = &rosters.shooters[level];
        let ranged = if shooters.is_empty() { patrols } else { shooters };
        let post = stair_posts[level];
        if post < 2 * STAIRS_PER_LEVEL {
            let guard = stair_guard(world, seed, level, post, ranged);
            world.spawns.push(guard);
            stair_posts[level] = post + 1;
            continue;
        }

        let room = &world.sectors[id];
        let mut at = source.post.plus(2.8, 0.0, -1.8);
        let mut beat = at.plus(-1.6, 0.0, 1.8);
        if !room.contains(at.x, at.z, -1.15) || !room.contains(beat.x, beat.z, -1.15) {
            at = room.centre().plus(1.0, room.base, -1.0);
            beat = at.plus(2.0, 0.0, 0.0);
        }
        let roster = if at.y > room.base + 2.0 { ranged } else { patrols };
        let kind = world.spawns[roster[(i * 7 + shift) % roster.len()]].kind;
        world.spawns.push(Spawn::new(kind, at, beat));
    }
    Ok(())
}
