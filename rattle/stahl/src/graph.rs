//! The doors of a level: a random spanning tree, shortcuts, and the room with the key.

use crate::geometry::{Door, Sector, shared_door};
use crate::model::{EXTRA_LOOPS, Plan, ROOMS, STAIRS_PER_LEVEL, Step, stage};
use crate::random::Random;
use progression::{score, valid_room};

const UNSEEN: u8 = 255;

/// How many doors lie between `from` and each room, with 255 for a room that can't be reached.
pub fn distances(links: &[Door], from: usize) -> Vec<u8> {
    let mut distance = vec![UNSEEN; ROOMS];
    distance[from] = 0;
    let mut queue = vec![from];
    let mut head = 0;
    while head < queue.len() {
        let at = queue[head];
        head += 1;
        for door in links {
            if door.a != at && door.b != at {
                continue;
            }
            let next = if door.a == at { door.b } else { door.a };
            if distance[next] == UNSEEN {
                distance[next] = distance[at] + 1;
                queue.push(next);
            }
        }
    }
    distance
}

fn root(parent: &[usize], room: usize) -> usize {
    let mut at = room;
    while parent[at] != at {
        at = parent[at];
    }
    at
}

fn candidates(sectors: &[Sector], nodes: &[usize]) -> Vec<Door> {
    let mut doors = Vec::new();
    for i in 0..nodes.len() {
        for j in i + 1..nodes.len() {
            if let Some(door) = shared_door(sectors, nodes[i], nodes[j]) {
                doors.push(door);
            }
        }
    }
    doors
}

pub fn connect(plan: &mut Plan, sectors: &[Sector], nodes: &[usize], random: &mut Random) -> Step<()> {
    let mut doors = candidates(sectors, nodes);
    random.shuffle(&mut doors);
    let mut parent = Vec::new();
    for room in 0..ROOMS {
        parent.push(room);
    }
    let mut shortcuts = Vec::new();
    for door in &doors {
        let (a, b) = (root(&parent, door.a), root(&parent, door.b));
        if a == b {
            shortcuts.push(*door);
        } else {
            parent[a] = b;
            plan.links.push(*door);
        }
    }
    let loops = EXTRA_LOOPS + if plan.stage == stage::BASE { 2 } else { 1 };
    if plan.links.len() != nodes.len() || shortcuts.len() < loops {
        return Err("Too few doors to connect a level");
    }
    for _ in 0..loops {
        let best = longest_detour(&plan.links, &shortcuts);
        plan.links.push(shortcuts[best]);
        shortcuts = without(&shortcuts, best);
    }
    Ok(())
}

/// The first shortcut that saves the most doors.
fn longest_detour(links: &[Door], shortcuts: &[Door]) -> usize {
    let (mut best, mut longest) = (0, 0);
    for i in 0..shortcuts.len() {
        let door = shortcuts[i];
        let detour = distances(links, door.a)[door.b];
        if detour > longest {
            best = i;
            longest = detour;
        }
    }
    best
}

fn without(doors: &[Door], index: usize) -> Vec<Door> {
    let mut rest = Vec::new();
    for i in 0..doors.len() {
        if i != index {
            rest.push(doors[i]);
        }
    }
    rest
}

/// The guard hall's door, as far from the start as possible.
pub fn gate(plan: &Plan, sectors: &[Sector], from_start: &[u8]) -> Step<Door> {
    let mut gate: Option<Door> = None;
    for id in &plan.interior {
        let farther = match gate {
            Some(door) => from_start[*id] > from_start[door.a],
            None => true,
        };
        if farther {
            if let Some(door) = shared_door(sectors, *id, plan.guard) {
                gate = Some(door);
            }
        }
    }
    match gate {
        Some(door) => Ok(door),
        None => Err("Guard chamber has no approach on the exit storey"),
    }
}

/// Picks the first interior room with the highest score. `from_start` counts no locked door.
pub fn choose_key(plan: &Plan, from_start: &[u8]) -> Step<usize> {
    let from_guard = distances(&plan.links, plan.guard);
    let valid = |id: usize, sealed: bool| valid_room(sealed, from_start[id], from_guard[id]);
    if !valid(plan.start, false) || !valid(plan.guard, true) || !valid(plan.exit, true) {
        return Err("The lock doesn't separate the start from the portal");
    }
    for stair in plan.first_stair()..plan.first_stair() + STAIRS_PER_LEVEL {
        if !valid(stair, false) {
            return Err("Unreachable stairwell");
        }
    }
    let (mut key, mut best) = (plan.foyer, 0);
    for id in &plan.interior {
        if !valid(*id, false) {
            return Err("Unreachable room");
        }
        match score(from_start[*id], from_guard[*id]) {
            Some(value) => {
                if value > best {
                    best = value;
                    key = *id;
                }
            }
            None => return Err("Room at an invalid distance"),
        }
    }
    Ok(key)
}
