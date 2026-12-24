//! Builds the navigation grid of a level from its rooms and static obstacles.

use crate::geometry::{FLOOR, Obstacle, Rect, STOREY, Sector, high, insert, low};
use crate::model::Step;
use crate::navigation::{CELL, Grid};

const CLEARANCE: f32 = 1.0; // The largest free space that a node tells apart.
const RADIUS: f32 = 0.25; // Of the walker.
const HEADROOM: f32 = 1.7;
const KNEE: f32 = 0.55; // Obstacles from here to the headroom above a floor block the way.
const LOWEST: f32 = FLOOR - STOREY - 2.5;
const HIGHEST: f32 = FLOOR + 2.0 * STOREY + 9.5;
const LAYERS: usize = 10; // Floors above one another in one cell.
const MOST_CELLS: usize = 1 << 24;

pub struct Site<'a> {
    /// The only level that is loaded, if not all are.
    pub level: Option<usize>,
    pub sectors: &'a [Sector],
    pub obstacles: Vec<Obstacle>,
}

fn bounds(sectors: &[Sector], level: Option<usize>) -> Option<Rect> {
    let mut all: Option<Rect> = None;
    for room in sectors {
        if let Some(only) = level {
            if room.level != only {
                continue;
            }
        }
        all = Some(match all {
            Some(rect) => rect.around(room.outline),
            None => room.outline,
        });
    }
    all
}

/// The area of the loaded level, on the cell lattice of the whole campaign.
fn area(site: &Site<'_>) -> Option<Rect> {
    let mut all = bounds(site.sectors, None)?;
    if site.level.is_some() {
        let part = bounds(site.sectors, site.level)?;
        let margin = 2.0;
        let west = CELL * (high(0.0, part.x0 - margin - all.x0) / CELL).floor();
        let north = CELL * (high(0.0, part.z0 - margin - all.z0) / CELL).floor();
        all = Rect {
            x0: all.x0 + west,
            x1: low(all.x1, part.x1 + margin),
            z0: all.z0 + north,
            z1: low(all.z1, part.z1 + margin),
        };
    }
    Some(all)
}

struct Lattice {
    x: f32,
    z: f32,
    columns: i32,
    rows: i32,
}

/// Columns and rows, from the first to the last.
#[derive(Clone, Copy)]
struct Span {
    x0: i32,
    x1: i32,
    z0: i32,
    z1: i32,
}

fn first_index(edge: f32, origin: f32) -> i32 {
    let index = ((edge - CLEARANCE - origin) / CELL) as i32;
    if index < 0 { 0 } else { index }
}

fn last_index(edge: f32, origin: f32, count: i32) -> i32 {
    let index = ((edge + CLEARANCE - origin) / CELL) as i32;
    if index > count - 1 { count - 1 } else { index }
}

impl Lattice {
    fn cells_near(&self, obstacle: &Obstacle) -> Span {
        Span {
            x0: first_index(obstacle.lo.x, self.x),
            x1: last_index(obstacle.hi.x, self.x, self.columns),
            z0: first_index(obstacle.lo.z, self.z),
            z1: last_index(obstacle.hi.z, self.z, self.rows),
        }
    }

    fn index(&self, column: i32, row: i32) -> usize {
        (row * self.columns + column) as usize
    }
}

/// The obstacles near each cell, in their own order: those of cell i are `list[first[i]..first[i + 1]]`.
struct Near {
    first: Vec<usize>,
    list: Vec<u32>,
}

fn gather(lattice: &Lattice, obstacles: &[Obstacle]) -> Near {
    let cells = lattice.index(0, lattice.rows);
    let mut first = vec![0usize; cells + 1];
    for obstacle in obstacles {
        let span = lattice.cells_near(obstacle);
        for z in span.z0..span.z1 + 1 {
            for x in span.x0..span.x1 + 1 {
                first[lattice.index(x, z) + 1] += 1;
            }
        }
    }
    for i in 0..cells {
        first[i + 1] += first[i];
    }
    let mut next = first.clone();
    let mut list = vec![0u32; first[cells]];
    for i in 0..obstacles.len() {
        let span = lattice.cells_near(&obstacles[i]);
        for z in span.z0..span.z1 + 1 {
            for x in span.x0..span.x1 + 1 {
                let cell = lattice.index(x, z);
                list[next[cell]] = i as u32;
                next[cell] += 1;
            }
        }
    }
    Near { first, list }
}

/// Whether an obstacle reaches into the space of a walker who stands at height `h`.
fn in_the_way(obstacle: &Obstacle, h: f32) -> bool {
    obstacle.lo.y < h + HEADROOM && obstacle.hi.y > h + KNEE
}

fn blocked(site: &Site<'_>, near: &[u32], x: f32, z: f32, h: f32) -> bool {
    for id in near {
        let o = &site.obstacles[*id as usize];
        if o.lo.x < x + RADIUS
            && o.hi.x > x - RADIUS
            && o.lo.z < z + RADIUS
            && o.hi.z > z - RADIUS
            && in_the_way(o, h)
        {
            return true;
        }
    }
    false
}

/// The rooms over or under a point, in their own order.
fn rooms_at(site: &Site<'_>, candidates: &[usize], x: f32, z: f32) -> Vec<usize> {
    let mut found = Vec::new();
    for id in candidates {
        if site.sectors[*id].contains(x, z, 0.0) {
            found.push(*id);
        }
    }
    found
}

/// Whether a height belongs to the room there, and not to its roof or foundation. The game asks
/// `sectorAt` for that room. It falls back to the nearest room if none that contains the point is
/// within 2.5 m, but then the height lies outside every one of them, and the answer is no anyway.
fn indoors(site: &Site<'_>, rooms: &[usize], h: f32) -> bool {
    let y = h + 0.25;
    let (mut found, mut least) = (None, 2.5);
    for id in rooms {
        let s = &site.sectors[*id];
        let (bottom, top) = (s.base - 1.55, s.roof + 0.55);
        let gap = if y < bottom { bottom - y } else if y > top { y - top } else { 0.0 };
        if gap < least {
            least = gap;
            found = Some(*id);
        }
    }
    match found {
        Some(id) => {
            let room = &site.sectors[id];
            h <= room.roof - 1.0 && h >= room.base - 2.6
        }
        None => false,
    }
}

fn known(floors: &[f32], h: f32) -> bool {
    for floor in floors {
        let gap = if *floor < h { h - *floor } else { *floor - h };
        if gap < 0.05 {
            return true;
        }
    }
    false
}

/// The tops of boxes under the middle of a cell on which nothing stands, from the lowest up.
fn floors(site: &Site<'_>, candidates: &[usize], near: &[u32], x: f32, z: f32) -> Vec<f32> {
    let mut found = Vec::new();
    let mut rooms: Option<Vec<usize>> = None;
    for id in near {
        let b = &site.obstacles[*id as usize];
        let h = b.hi.y;
        if x < b.lo.x || x > b.hi.x || z < b.lo.z || z > b.hi.z || h < LOWEST || h > HIGHEST {
            continue;
        }
        let here = match rooms.take() {
            Some(here) => here,
            None => rooms_at(site, candidates, x, z),
        };
        let inside = indoors(site, &here, h);
        rooms = Some(here);
        if !inside {
            continue;
        }
        if !blocked(site, near, x, z, h) && !known(&found, h) {
            insert(&mut found, h);
        }
    }
    found
}

fn free_space(site: &Site<'_>, near: &[u32], x: f32, z: f32, h: f32) -> u8 {
    let mut space = CLEARANCE;
    for id in near {
        let b = &site.obstacles[*id as usize];
        if in_the_way(b, h) {
            let aside = high(high(b.lo.x - x, x - b.hi.x), high(b.lo.z - z, z - b.hi.z));
            space = low(space, high(aside, 0.0));
        }
    }
    (space * 100.0) as u8
}

pub fn build(site: &Site<'_>) -> Step<Grid> {
    let area = match area(site) {
        Some(area) => area,
        None => return Err("Navigation grid without rooms"),
    };
    let columns = ((area.x1 - area.x0) / CELL).ceil() as i32;
    let rows = ((area.z1 - area.z0) / CELL).ceil() as i32;
    if columns <= 0 || rows <= 0 || columns >= 1 << 15 || rows >= 1 << 15 {
        return Err("Navigation grid of an unsupported size");
    }
    if columns as usize * rows as usize > MOST_CELLS {
        return Err("Navigation grid of an unsupported size");
    }
    let lattice = Lattice { x: area.x0, z: area.z0, columns, rows };
    let near = gather(&lattice, &site.obstacles);
    let mut candidates = Vec::new();
    for id in 0..site.sectors.len() {
        let room = site.sectors[id].outline;
        if room.x0 <= area.x1 + CELL && room.x1 >= area.x0 && room.z0 <= area.z1 + CELL && room.z1 >= area.z0 {
            candidates.push(id);
        }
    }
    let mut grid = Grid {
        x: area.x0,
        z: area.z0,
        columns,
        rows,
        first: vec![0],
        cell: Vec::new(),
        height: Vec::new(),
        clearance: Vec::new(),
    };
    for row in 0..rows {
        for column in 0..columns {
            survey_cell(site, &candidates, &near, &mut grid, column, row);
        }
    }
    Ok(grid)
}

fn survey_cell(site: &Site<'_>, candidates: &[usize], near: &Near, grid: &mut Grid, column: i32, row: i32) {
    let cell = row * grid.columns + column;
    let at = cell as usize;
    let boxes = &near.list[near.first[at]..near.first[at + 1]];
    let x = grid.x + (column as f32 + 0.5) * CELL;
    let z = grid.z + (row as f32 + 0.5) * CELL;
    let found = floors(site, candidates, boxes, x, z);
    let mut layers = 0;
    for i in 0..found.len() {
        // Of floors within knee height only the top one counts. The others lie under a low step.
        let h = found[i];
        if layers < LAYERS && (i + 1 == found.len() || found[i + 1] > h + KNEE) {
            grid.cell.push(cell);
            grid.height.push(h);
            grid.clearance.push(free_space(site, boxes, x, z, h));
            layers += 1;
        }
    }
    grid.first.push(grid.height.len());
}
