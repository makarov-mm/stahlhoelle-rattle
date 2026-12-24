//! Places the key, the weapons and the supplies of a level, nearer to its start or farther away.

use crate::graph;
use crate::geometry::Vec3;
use crate::levels::FIRST_SHOTGUN;
use crate::model::{Pickup, Plan, ROOMS, Step, World, item, stage};
use crate::random::Random;

/// Each weapon, and the level where it first appears.
const WEAPONS: [(u32, usize); 7] = [
    (item::SHOTGUN, 0),
    (item::SUPER_SHOTGUN, 0),
    (item::NAILGUN, 1),
    (item::SUPER_NAILGUN, 2),
    (item::GRENADE_LAUNCHER, 3),
    (item::ROCKET_LAUNCHER, 5),
    (item::THUNDERBOLT, 6),
];

struct Stock {
    /// The rooms for supplies, by their distance from the start.
    rooms: Vec<usize>,
    count: Vec<usize>,
    /// A bit for each item that a room has.
    contents: Vec<u32>,
}

impl Stock {
    fn add(&mut self, world: &mut World, item: u32, room: usize, at: Vec3) {
        world.pickups.push(Pickup { item, at });
        self.count[room] += 1;
        self.contents[room] |= 1 << item;
    }

    fn put(&mut self, world: &mut World, item: u32, room: usize) {
        let s = &world.sectors[room];
        let at = if self.count[room] == 0 {
            s.floor().plus(3.0, 0.0, 4.0)
        } else if s.compound() {
            s.bay_floor()
        } else {
            s.floor().plus(-4.0, 0.0, -3.0)
        };
        self.add(world, item, room, at);
    }

    /// Prefers an empty room as near to the given rank as possible. A room holds two items at most.
    fn put_near(&mut self, world: &mut World, item: u32, rank: usize) -> Step<()> {
        let mut found = None;
        let (mut fewest, mut nearest) = (usize::MAX, usize::MAX);
        for i in 0..self.rooms.len() {
            let id = self.rooms[i];
            let count = self.count[id];
            if count >= 2 || self.contents[id] & (1 << item) != 0 {
                continue;
            }
            let distance = if i < rank { rank - i } else { i - rank };
            if count < fewest || (count == fewest && distance < nearest) {
                found = Some(id);
                fewest = count;
                nearest = distance;
            }
        }
        match found {
            Some(room) => {
                self.put(world, item, room);
                Ok(())
            }
            None => Err("No free supply position for this item"),
        }
    }

    fn spread(&mut self, world: &mut World, random: &mut Random, item: u32, boxes: usize) -> Step<()> {
        let count = self.rooms.len();
        for i in 0..boxes {
            let rank = (i * count + random.draw(count)) / boxes;
            self.put_near(world, item, rank)?;
        }
        Ok(())
    }

    fn weapons(&mut self, world: &mut World, level: usize) -> Step<()> {
        let count = self.rooms.len();
        for i in 0..WEAPONS.len() {
            let (weapon, debut) = WEAPONS[i];
            if level < debut {
                continue;
            }
            let first = i != 0 && level == debut;
            let rank = if first { count / 2 } else { i * count / 12 };
            self.put_near(world, weapon, rank)?;
            if first {
                self.put_near(world, weapon, 3 * count / 4)?;
            }
        }
        Ok(())
    }
}

fn at_least_three(n: usize) -> usize {
    if n < 3 { 3 } else { n }
}

fn stocked_rooms(plan: &Plan, random: &mut Random) -> Vec<usize> {
    let mut rooms = Vec::new();
    for id in &plan.interior {
        if *id != plan.pool {
            rooms.push(*id);
        }
    }
    random.shuffle(&mut rooms);
    let distance = graph::distances(&plan.links, plan.start);
    rooms.sort_by_key(|id| distance[*id]);
    rooms
}

pub fn stock(world: &mut World, random: &mut Random, plan: &Plan) -> Step<()> {
    let rooms = stocked_rooms(plan, random);
    let count = rooms.len();
    let mut stock = Stock { rooms, count: vec![0; ROOMS], contents: vec![0; ROOMS] };

    stock.put(world, item::KEYCARD, plan.key);
    let ferry = world.sectors[plan.ferry].floor().plus(7.0, 3.15, -6.0);
    stock.add(world, item::WARD, plan.ferry, ferry);
    let loft = world.sectors[plan.loft].floor().plus(-5.5, 3.15, -6.0);
    stock.add(world, item::ARMOUR, plan.loft, loft);
    if plan.stage == stage::BASE {
        stock.add(world, item::SHOTGUN, plan.start, FIRST_SHOTGUN);
    }
    stock.weapons(world, plan.stage)?;
    stock.put(world, item::SHELLS, plan.guard);
    stock.put(world, item::HEALTH, plan.guard);

    stock.spread(world, random, item::SHELLS, (count + 1) / 2)?;
    stock.spread(world, random, item::HEALTH, at_least_three(count / 5))?;
    stock.spread(world, random, item::ARMOUR, 2)?;
    if plan.stage >= stage::FOUNDRY {
        stock.spread(world, random, item::NAILS, at_least_three(count / 6))?;
    }
    if plan.stage >= stage::GLACIER {
        stock.spread(world, random, item::ROCKETS, 3)?;
    }
    if plan.stage >= stage::RESERVOIR {
        stock.spread(world, random, item::CELLS, 3)?;
    }
    Ok(())
}
