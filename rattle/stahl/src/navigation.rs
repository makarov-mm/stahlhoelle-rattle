//! The shortest way across a level. The grid holds the heights at which somebody can stand in every
//! cell. Doors count as open.

use crate::geometry::{Vec3, high, hypot, magnitude, vec3};
use crate::landmarks::Landmarks;

pub const CELL: f32 = 0.4;
pub const STEP: f32 = 0.45; // The height that can be climbed from one cell to the next.
// What floors in the cells around somebody have to be nearer in height than one in his own cell. On
// stairs, the one a step up or down in his own cell counts.
const BESIDE: f32 = 0.46;
const DIAGONAL: f32 = 0.56568545;
const REACH: f32 = 1.5; // How far the ends of a way may be from a floor.
const NEAR: f32 = 1.0; // The same for somebody who stands or takes a step.
const MOST_STEPS: usize = 600000; // Of a search,
const STEPS_A_TICK: usize = 3000; // or of all searches in a tick that can go on in the next one.
const NONE: usize = usize::MAX;

/// A node is a floor in a cell. Nodes are numbered by cell and then from the lowest floor up, which
/// decides between ways of the same length.
pub struct Grid {
    pub x: f32,
    pub z: f32,
    pub columns: i32,
    pub rows: i32,
    /// The first node of each cell, and the number of nodes at the end.
    pub first: Vec<usize>,
    /// The cell of each node.
    pub cell: Vec<i32>,
    pub height: Vec<f32>,
    /// The free space around each node in centimetres.
    pub clearance: Vec<u8>,
}

impl Grid {
    fn cell_at(&self, x: f32, z: f32) -> Option<i32> {
        let column = ((x - self.x) / CELL).floor() as i32;
        let row = ((z - self.z) / CELL).floor() as i32;
        if column < 0 || row < 0 || column >= self.columns || row >= self.rows {
            None
        } else {
            Some(row * self.columns + column)
        }
    }

    /// The column and row of a node.
    pub fn place(&self, node: usize) -> (i32, i32) {
        (self.cell[node] % self.columns, self.cell[node] / self.columns)
    }

    fn centre(&self, node: usize) -> Vec3 {
        let (column, row) = self.place(node);
        vec3(self.x + (column as f32 + 0.5) * CELL, self.height[node], self.z + (row as f32 + 0.5) * CELL)
    }

    /// The first node in a cell, and the one after its last node.
    pub fn floors(&self, column: i32, row: i32) -> (usize, usize) {
        if column < 0 || row < 0 || column >= self.columns || row >= self.rows {
            return (0, 0);
        }
        let at = (row * self.columns + column) as usize;
        (self.first[at], self.first[at + 1])
    }

    /// The floor nearest in height, in the cell of `feet` or in one of the cells around it.
    fn node_at(&self, feet: Vec3, reach: f32, space: f32) -> usize {
        let (mut best, mut nearest) = (NONE, reach);
        for dz in [0.0, -CELL, CELL] {
            for dx in [0.0, -CELL, CELL] {
                let aside = if dx == 0.0 && dz == 0.0 {
                    0.0
                } else if dx == 0.0 || dz == 0.0 {
                    BESIDE
                } else {
                    DIAGONAL
                };
                if let Some(cell) = self.cell_at(feet.x + dx, feet.z + dz) {
                    let (first, end) = self.floors(cell % self.columns, cell / self.columns);
                    for node in first..end {
                        let gap = magnitude(self.height[node] - feet.y) + aside;
                        if gap < nearest && self.clearance[node] as f32 >= space {
                            nearest = gap;
                            best = node;
                        }
                    }
                }
            }
        }
        best
    }

    /// The node that can be stepped onto in the cell `dx`, `dz` away.
    fn neighbour(&self, from: usize, dx: i32, dz: i32, space: f32) -> usize {
        let (column, row) = self.place(from);
        let (first, end) = self.floors(column + dx, row + dz);
        let (mut best, mut least) = (NONE, STEP);
        for node in first..end {
            let gap = magnitude(self.height[node] - self.height[from]);
            if gap <= least && self.clearance[node] as f32 >= space {
                least = gap;
                best = node;
            }
        }
        best
    }

    /// The height of the floor under somebody's feet, or that of the feet if there is none.
    pub fn ground(&self, feet: Vec3) -> f32 {
        let node = self.node_at(feet, NEAR, 0.0);
        if node == NONE { feet.y } else { self.height[node] }
    }

    /// The node that a step into another cell leads to.
    fn step(&self, node: usize, cell: i32, space: f32) -> usize {
        let (column, row) = self.place(node);
        let (dx, dz) = (cell % self.columns - column, cell / self.columns - row);
        if dx < -1 || dx > 1 || dz < -1 || dz > 1 {
            return NONE;
        }
        // Diagonal steps must not cut the corner of an obstacle.
        if dx != 0
            && dz != 0
            && (self.neighbour(node, dx, 0, space) == NONE || self.neighbour(node, 0, dz, space) == NONE)
        {
            return NONE;
        }
        self.neighbour(node, dx, dz, space)
    }

    /// Whether somebody can walk straight from `a` to `b`.
    pub fn walkable(&self, a: Vec3, b: Vec3, radius: f32) -> bool {
        let space = radius * 100.0;
        let mut node = self.node_at(a, NEAR, space);
        let way = b.sub(a);
        let samples = (hypot(way.x, way.z) / (CELL * 0.5)) as i32 + 1;
        for i in 1..samples + 1 {
            if node == NONE {
                return false;
            }
            let p = a.add(way.scale(i as f32 / samples as f32));
            match self.cell_at(p.x, p.z) {
                Some(cell) if cell == self.cell[node] => {}
                Some(cell) => node = self.step(node, cell, space),
                None => return false,
            }
        }
        if node == NONE {
            return false;
        }
        match self.cell_at(b.x, b.z) {
            Some(cell) => self.cell[node] == cell && magnitude(self.height[node] - b.y) <= STEP + 0.05,
            None => false,
        }
    }

    /// The length of the way that would be left without any obstacles.
    fn estimate(&self, node: usize, target: Vec3) -> f32 {
        let at = self.centre(node);
        let (x, z) = (magnitude(at.x - target.x), magnitude(at.z - target.z));
        if x < z { z + 0.41421 * x } else { x + 0.41421 * z }
    }
}

#[derive(Clone, Copy)]
struct Entry {
    /// The length of the shortest way over the node that there can be, and the part of it so far.
    priority: f32,
    cost: f32,
    node: usize,
}

fn before(a: Entry, b: Entry) -> bool {
    a.priority < b.priority || (a.priority == b.priority && a.node < b.node)
}

/// The nodes to visit, as a binary heap with the best one first.
struct Open(Vec<Entry>);

impl Open {
    fn push(&mut self, entry: Entry) {
        let mut at = self.0.len();
        self.0.push(entry);
        while at > 0 {
            let above = (at - 1) / 2;
            if !before(entry, self.0[above]) {
                break;
            }
            self.0[at] = self.0[above];
            at = above;
        }
        self.0[at] = entry;
    }

    fn pop(&mut self) -> Option<Entry> {
        let last = self.0.pop()?;
        let count = self.0.len();
        if count == 0 {
            return Some(last);
        }
        let first = self.0[0];
        let mut at = 0;
        while 2 * at + 1 < count {
            let mut below = 2 * at + 1;
            if below + 1 < count && before(self.0[below + 1], self.0[below]) {
                below += 1;
            }
            if !before(self.0[below], last) {
                break;
            }
            self.0[at] = self.0[below];
            at = below;
        }
        self.0[at] = last;
        Some(first)
    }
}

/// A search that goes on for some ticks.
#[derive(Clone, Copy)]
struct Errand {
    /// The number of whoever needs the way.
    who: usize,
    /// Whether he has asked for it in this tick.
    wanted: bool,
}

pub struct Navigator {
    pub grid: Grid,
    landmarks: Landmarks,
    cost: Vec<f32>,
    parent: Vec<usize>,
    /// The last search that reached each node. The costs and parents of older ones don't count.
    mark: Vec<u32>,
    search: u32,
    open: Open,
    /// The ends of the search, and the space that is needed in centimetres.
    start: usize,
    goal: usize,
    target: Vec3,
    space: f32,
    errand: Option<Errand>,
    /// What is left of `STEPS_A_TICK`.
    steps: usize,
}

impl Navigator {
    /// Everybody who uses it often needs at least so much free space in centimetres.
    pub fn new(grid: Grid, space: u8) -> Navigator {
        let nodes = grid.height.len();
        Navigator {
            landmarks: Landmarks::new(&grid, space),
            grid,
            cost: vec![0.0; nodes],
            parent: vec![NONE; nodes],
            mark: vec![0; nodes],
            search: 0,
            open: Open(Vec::new()),
            start: NONE,
            goal: NONE,
            target: vec3(0.0, 0.0, 0.0),
            space: 0.0,
            errand: None,
            steps: 0,
        }
    }

    fn visit(&mut self, node: usize, parent: usize, cost: f32) {
        if self.mark[node] == self.search && self.cost[node] <= cost {
            return;
        }
        self.mark[node] = self.search;
        self.cost[node] = cost;
        self.parent[node] = parent;
        let left = high(self.grid.estimate(node, self.target), self.landmarks.bound(node, self.goal, self.space));
        self.open.push(Entry { priority: cost + left, cost, node });
    }

    fn expand(&mut self, node: usize) {
        let (cost, space) = (self.cost[node], self.space);
        for dz in -1..2 {
            for dx in -1..2 {
                if dx == 0 && dz == 0 {
                    continue;
                }
                let diagonal = dx != 0 && dz != 0;
                // Diagonal steps must not cut the corner of an obstacle.
                if diagonal
                    && (self.grid.neighbour(node, dx, 0, space) == NONE
                        || self.grid.neighbour(node, 0, dz, space) == NONE)
                {
                    continue;
                }
                let next = self.grid.neighbour(node, dx, dz, space);
                if next != NONE {
                    let length = if diagonal { 1.41421 } else { 1.0 };
                    self.visit(next, node, cost + CELL * length);
                }
            }
        }
    }

    /// The way to the goal without its start.
    fn way(&self) -> Vec<Vec3> {
        let mut nodes = Vec::new();
        let mut at = self.goal;
        while at != self.start {
            nodes.push(at);
            at = self.parent[at];
        }
        let mut way = Vec::new();
        for i in 0..nodes.len() {
            way.push(self.grid.centre(nodes[nodes.len() - 1 - i]));
        }
        way
    }

    /// Starts a search. Returns whether there can be a way.
    fn begin(&mut self, from: Vec3, to: Vec3, radius: f32) -> bool {
        self.space = radius * 100.0;
        self.start = self.grid.node_at(from, REACH, self.space);
        self.goal = self.grid.node_at(to, REACH, self.space);
        if self.start == NONE || self.goal == NONE || self.landmarks.apart(self.start, self.goal, self.space) {
            return false;
        }
        if self.search == u32::MAX {
            self.mark = vec![0; self.grid.height.len()];
            self.search = 0;
        }
        self.search += 1;
        self.open = Open(Vec::new());
        self.target = self.grid.centre(self.goal);
        self.visit(self.start, NONE, 0.0);
        true
    }

    /// Goes on with the search until it is done or no steps are left. Returns the way, which is empty if
    /// there is none, or nothing if the search isn't done.
    fn advance(&mut self, steps: &mut usize) -> Option<Vec<Vec3>> {
        while *steps > 0 {
            *steps -= 1;
            let entry = match self.open.pop() {
                Some(entry) => entry,
                None => return Some(Vec::new()),
            };
            let node = entry.node;
            if entry.cost > self.cost[node] {
                continue; // A shorter way to this node was found after it was queued.
            }
            if node == self.goal {
                return Some(self.way());
            }
            self.expand(node);
        }
        None
    }

    /// Whether there can be a way, as far as that is known without a search.
    pub fn reaches(&self, from: Vec3, to: Vec3, radius: f32) -> bool {
        let space = radius * 100.0;
        let (start, goal) = (self.grid.node_at(from, REACH, space), self.grid.node_at(to, REACH, space));
        start != NONE && goal != NONE && !self.landmarks.apart(start, goal, space)
    }

    /// The way without its start, or an empty one if there is none.
    pub fn route(&mut self, from: Vec3, to: Vec3, radius: f32) -> Vec<Vec3> {
        self.abandon();
        if !self.begin(from, to, radius) {
            return Vec::new();
        }
        let mut steps = MOST_STEPS;
        match self.advance(&mut steps) {
            Some(way) => way,
            None => Vec::new(),
        }
    }

    // Searches that take several ticks.

    /// Looks for the same way without making the game wait. Whoever gets no answer has to ask again in the
    /// next tick. Only one search goes on at a time.
    pub fn seek(&mut self, who: usize, from: Vec3, to: Vec3, radius: f32) -> Option<Vec<Vec3>> {
        match self.errand {
            Some(errand) if errand.who != who => return None,
            Some(_) => {}
            None => {
                if !self.begin(from, to, radius) {
                    return Some(Vec::new());
                }
            }
        }
        let mut steps = self.steps;
        let way = self.advance(&mut steps);
        self.steps = steps;
        self.errand = if way.is_some() { None } else { Some(Errand { who, wanted: true }) };
        way
    }

    /// Starts a tick. A search that nobody has asked for in the last one is over.
    pub fn turn(&mut self) {
        self.steps = STEPS_A_TICK;
        self.errand = match self.errand {
            Some(errand) if errand.wanted => Some(Errand { who: errand.who, wanted: false }),
            _ => None,
        };
    }

    pub fn abandon(&mut self) {
        self.errand = None;
    }

    /// Gives up the search for somebody who wants to go elsewhere now.
    pub fn cancel(&mut self, who: usize) {
        if let Some(errand) = self.errand {
            if errand.who == who {
                self.errand = None;
            }
        }
    }
}
