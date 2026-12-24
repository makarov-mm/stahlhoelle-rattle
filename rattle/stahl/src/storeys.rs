//! Spreads a level's rooms and halls over four storeys around three stairwells.

use crate::cells::{Cell, Cells, Grid, ROWS, cell};
use crate::geometry::{Rect, Sector, low, high, shared_door};
use crate::graph;
use crate::halls;
use crate::level::{put_room, put_stairwell};
use crate::model::{Plan, STAIRS_PER_LEVEL, Step, World, chamber, stage};
use crate::random::Random;

const STOREY_ORDER: [i32; 4] = [0, 1, -1, 2];

/// The ground that a level is built on.
struct Site {
    grid: Grid,
    /// The stairwells from storey -1, 0 and 1 upwards. The third is above the first.
    stairs: [Cell; 3],
    entry_row: i32,
    entry: Rect,
    lobby: Rect,
}

impl Site {
    fn stairs_on(&self, storey: i32) -> Vec<Cell> {
        let mut found = Vec::new();
        for i in 0..STAIRS_PER_LEVEL {
            let lowest = i as i32 - 1;
            if storey == lowest || storey == lowest + 1 {
                found.push(self.stairs[i]);
            }
        }
        found
    }

    fn available(&self, at: Cell, storey: i32) -> bool {
        if at.col < 2 || !at.on_grid() {
            return false;
        }
        for stair in self.stairs_on(storey) {
            if stair == at {
                return false;
            }
        }
        let plot = self.grid.rect(at);
        storey != 0 || !(plot.overlaps(self.entry) || plot.overlaps(self.lobby))
    }

    fn touches_stairs(&self, at: Cell, storey: i32) -> bool {
        for stair in self.stairs_on(storey) {
            if at.touches(stair) {
                return true;
            }
        }
        false
    }

    /// The cells that the lobby and the stairwells open to.
    fn seeds(&self, storey: i32) -> Vec<Cell> {
        let row = self.entry_row;
        let rows = neighbouring_rows(row);
        match storey {
            0 => vec![cell(2, row), cell(3, row), cell(3, rows.0), cell(3, rows.1)],
            1 => vec![cell(3, row), cell(3, rows.0), cell(3, rows.1)],
            -1 => vec![cell(3, self.stairs[0].row), cell(3, row)],
            _ => vec![cell(3, self.stairs[2].row), cell(3, row)],
        }
    }
}

/// The rows of the stairwells beside the lobby's.
fn neighbouring_rows(row: i32) -> (i32, i32) {
    if row == 0 {
        (1, 2)
    } else if row == ROWS - 1 {
        (ROWS - 2, ROWS - 3)
    } else {
        (row - 1, row + 1)
    }
}

fn survey(world: &World, random: &mut Random, plan: &Plan, min_z: f32) -> Site {
    let lobby = world.sectors[plan.foyer].outline;
    let centre = lobby.centre();
    let direction = if plan.links[0].along_x && random.draw(2) != 0 { -1 } else { 1 };
    let w = 26.0 + random.metres(5);
    let h = 22.0 + random.metres(2);
    let north = if plan.stage == stage::BASE { -h } else { 0.0 };
    let z = high(min_z, centre.z - ROWS as f32 * h * 0.5 + north);
    let row = ((centre.z - z) / h) as i32;
    let entry_row = if row < 0 { 0 } else if row > ROWS - 1 { ROWS - 1 } else { row };
    let near = if direction > 0 { lobby.x1 } else { lobby.x0 };
    let grid = Grid { x: near - (direction * 2) as f32 * w, z, width: w, depth: h, direction };
    let rows = neighbouring_rows(entry_row);
    let (first, second) = if random.draw(2) != 0 { (rows.1, rows.0) } else { rows };
    Site {
        grid,
        stairs: [cell(2, first), cell(2, second), cell(2, first)],
        entry_row,
        entry: world.sectors[plan.start].outline,
        lobby,
    }
}

/// A storey's plots while they grow, and the free ones beside them.
struct Growth {
    cells: Cells,
    frontier: Cells,
    plots: usize,
}

impl Growth {
    fn seed(&mut self, site: &Site, storey: i32, at: Cell) {
        if !site.available(at, storey) || self.cells.contains(at) || self.cells.count >= self.plots {
            return;
        }
        self.cells.insert(at);
        self.frontier.remove(at);
        for next in at.neighbours() {
            if site.available(next, storey) && !self.cells.contains(next) {
                self.frontier.insert(next);
            }
        }
    }
}

fn grow(site: &Site, random: &mut Random, storey: i32, plots: usize) -> Step<Cells> {
    let mut growth = Growth { cells: Cells::new(), frontier: Cells::new(), plots };
    for at in site.seeds(storey) {
        growth.seed(site, storey, at);
    }
    while growth.cells.count < plots {
        let (mut best, mut lowest) = (None, i32::MAX);
        for at in growth.frontier.list() {
            let (dx, dz) = (at.col - 4, 2 * at.row - (ROWS - 1));
            let score = 4 * dx * dx + dz * dz + random.draw(12) as i32;
            if score < lowest {
                best = Some(at);
                lowest = score;
            }
        }
        match best {
            Some(at) => growth.seed(site, storey, at),
            None => return Err("No room to grow a storey"),
        }
    }
    Ok(growth.cells)
}

/// Cuts a corner or an alcove out of a room. Its outer walls keep room for a door in the middle.
fn shape(room: &mut Sector, variant: usize, random: &mut Random) {
    let all = room.outline;
    let alcove = variant == 3;
    let width = all.x1 - all.x0;
    let variation = random.metres(3);
    let share = if alcove { 0.30 } else { 0.38 };
    let depth = low(low(width - 18.0, (width - 6.0) * 0.5), width * share + 0.5 * variation);
    let west = random.draw(2) != 0;
    let middle = (all.z0 + all.z1) * 0.5;
    let shortest = if alcove { 5.0 } else { 3.25 };
    let reach = shortest + 0.5 * random.metres(2);
    room.bay = Rect {
        x0: if west { all.x0 } else { all.x1 - depth },
        x1: if west { all.x0 + depth } else { all.x1 },
        z0: if variant == 0 { all.z0 } else { middle - reach },
        z1: if variant == 1 { all.z1 } else { middle + reach },
    };
}

/// Hands out the level's rooms from the last to the first.
struct Rooms {
    left: Vec<usize>,
    singles: usize,
}

impl Rooms {
    fn next(&mut self) -> Step<usize> {
        match self.left.pop() {
            Some(id) => Ok(id),
            None => Err("More plots than rooms"),
        }
    }

    /// The first three single rooms are the pool, the ferry and the loft.
    fn feature(&mut self, plan: &mut Plan, id: usize, style: u32) -> u32 {
        self.singles += 1;
        match self.singles {
            1 => {
                plan.pool = id;
                chamber::POOL
            }
            2 => {
                plan.ferry = id;
                chamber::FERRY
            }
            3 => {
                plan.loft = id;
                chamber::LOFT
            }
            _ => style,
        }
    }
}

fn place_room(world: &mut World, random: &mut Random, plan: &Plan, id: usize, outline: Rect, style: u32, storey: i32) {
    let base = crate::geometry::FLOOR + storey as f32 * crate::geometry::STOREY;
    let roof = base + 6.8 + random.metres(3);
    put_room(world, plan, id, outline, roof, style, storey);
}

fn place_hall(world: &mut World, random: &mut Random, plan: &Plan, site: &Site, id: usize, hall: halls::Hall, storey: i32) {
    let (main, wing) = (hall[0].bounds(&site.grid), hall[1].bounds(&site.grid));
    let style = if random.draw(2) != 0 { chamber::GALLERY } else { chamber::MACHINERY };
    place_room(world, random, plan, id, main.around(wing), style, storey);
    let room = &mut world.sectors[id];
    room.main = main;
    room.bay = wing;
    let mut plot = 0;
    for run in hall {
        for i in 0..run.length {
            room.hall_plots[plot] = site.grid.rect(run.at(i));
            plot += 1;
        }
    }
    room.plots = plot;
}

/// Fills one storey and returns its plots.
fn fill(
    world: &mut World,
    random: &mut Random,
    plan: &mut Plan,
    site: &Site,
    rooms: &mut Rooms,
    floor: usize,
    count: usize,
    sizes: &[i32],
) -> Step<Cells> {
    let storey = STOREY_ORDER[floor];
    let mut plots = count;
    for size in sizes {
        plots += (*size - 1) as usize;
    }
    let cells = grow(site, random, storey, plots)?;
    let mut free = cells;
    for hall in halls::pack(&mut free, sizes, random)? {
        let id = rooms.next()?;
        place_hall(world, random, plan, site, id, hall, storey);
    }
    let mut singles = free.list();
    random.shuffle(&mut singles);
    let landing = cell(2, site.entry_row);
    for i in 0..singles.len() {
        let at = singles[i];
        let id = rooms.next()?;
        let drawn = random.draw(8) as u32;
        let style = rooms.feature(plan, id, drawn);
        place_room(world, random, plan, id, site.grid.rect(at), style, storey);
        let plain = (storey == 0 && at == landing) || site.touches_stairs(at, storey);
        if !plain && i % 2 == 0 {
            shape(&mut world.sectors[id], (i + floor) % 4, random);
        }
    }
    Ok(cells)
}

/// Two free neighbouring plots at the edge of a storey, for the guard hall and the portal.
fn exit_plots(site: &Site, random: &mut Random, cells: &Cells, storey: i32) -> Step<(Cell, Cell)> {
    let mut frontier = Cells::new();
    for at in cells.list() {
        for next in at.neighbours() {
            if site.available(next, storey) && !cells.contains(next) {
                frontier.insert(next);
            }
        }
    }
    let (mut found, mut lowest) = (None, i32::MAX);
    for guard in frontier.list() {
        for exit in guard.neighbours() {
            if !site.available(exit, storey) || cells.contains(exit) {
                continue;
            }
            let (a, b) = (guard.col - 3, exit.col - 3);
            let score = 6 * (a * a + b * b) + random.draw(12) as i32;
            if score < lowest {
                lowest = score;
                found = Some((guard, exit));
            }
        }
    }
    match found {
        Some(plots) => Ok(plots),
        None => Err("Missing adjacent guard and exit plots on the exit storey"),
    }
}

/// Connects the rooms, locks the guard hall and picks the room with its key.
fn connect(world: &mut World, random: &mut Random, plan: &mut Plan) -> Step<()> {
    let mut nodes = plan.interior.clone();
    for i in 0..STAIRS_PER_LEVEL {
        nodes.push(plan.first_stair() + i);
    }
    graph::connect(plan, &world.sectors, &nodes, random)?;
    let from_start = graph::distances(&plan.links, plan.start);
    let gate = graph::gate(plan, &world.sectors, &from_start)?;
    world.locks[plan.stage] = world.doors.len() + plan.links.len();
    plan.links.push(gate);
    match shared_door(&world.sectors, plan.guard, plan.exit) {
        Some(door) => plan.links.push(door),
        None => return Err("The portal has no door to the guard hall"),
    }
    world.goals[plan.stage] = world.sectors[plan.exit].floor();
    plan.key = graph::choose_key(plan, &from_start)?;
    Ok(())
}

pub fn place(world: &mut World, random: &mut Random, plan: &mut Plan, min_z: f32) -> Step<()> {
    let site = survey(world, random, plan, min_z);
    for i in 0..STAIRS_PER_LEVEL {
        let plot = site.grid.rect(site.stairs[i]);
        put_stairwell(world, plan.stage, plan.first_stair() + i, plot, chamber::GALLERY, i as i32 - 1);
    }

    let mut left = Vec::new();
    for id in &plan.interior {
        if *id != plan.foyer {
            left.push(*id);
        }
    }
    let total = left.len();
    let mut rooms = Rooms { left, singles: 0 };
    let sizes = halls::draw_sizes(random);

    // The foundry keeps its portal on the ground floor for the molten pour.
    let exit_storey = if plan.stage == stage::FOUNDRY { 0 } else if plan.stage % 2 == 0 { 2 } else { -1 };
    let mut exit_cells = Cells::new();
    for floor in 0..4 {
        let count = (total + 3 - floor) / 4;
        let mut floor_sizes = Vec::new();
        for i in 0..sizes.len() {
            if i % 4 == floor {
                floor_sizes.push(sizes[i]);
            }
        }
        let cells = fill(world, random, plan, &site, &mut rooms, floor, count, &floor_sizes)?;
        if STOREY_ORDER[floor] == exit_storey {
            exit_cells = cells;
        }
    }

    let (guard, exit) = exit_plots(&site, random, &exit_cells, exit_storey)?;
    place_room(world, random, plan, plan.guard, site.grid.rect(guard), chamber::ARENA, exit_storey);
    place_room(world, random, plan, plan.exit, site.grid.rect(exit), chamber::PORTAL, exit_storey);
    connect(world, random, plan)
}
