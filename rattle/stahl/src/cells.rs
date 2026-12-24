//! Building plots on a level's grid. A set lists its cells by column and then by row, which is
//! what decides which cell gets which draw.

use crate::geometry::Rect;

pub const ROWS: i32 = 6;
const COLUMNS: i32 = 40;
const PLOTS: usize = 240;

#[derive(Clone, Copy, PartialEq)]
pub struct Cell {
    pub col: i32,
    pub row: i32,
}

pub const fn cell(col: i32, row: i32) -> Cell {
    Cell { col, row }
}

impl Cell {
    pub fn plus(self, other: Cell) -> Cell {
        cell(self.col + other.col, self.row + other.row)
    }

    pub fn times(self, n: i32) -> Cell {
        cell(self.col * n, self.row * n)
    }

    pub fn neighbours(self) -> [Cell; 4] {
        [
            self.plus(cell(1, 0)),
            self.plus(cell(-1, 0)),
            self.plus(cell(0, 1)),
            self.plus(cell(0, -1)),
        ]
    }

    pub fn touches(self, other: Cell) -> bool {
        (self.col - other.col).abs() + (self.row - other.row).abs() == 1
    }

    pub fn on_grid(self) -> bool {
        self.col >= 0 && self.col < COLUMNS && self.row >= 0 && self.row < ROWS
    }

    fn index(self) -> usize {
        (self.col * ROWS + self.row) as usize
    }
}

#[derive(Clone, Copy)]
pub struct Cells {
    has: [bool; PLOTS],
    pub count: usize,
}

impl Cells {
    pub fn new() -> Cells {
        Cells { has: [false; PLOTS], count: 0 }
    }

    pub fn contains(&self, at: Cell) -> bool {
        at.on_grid() && self.has[at.index()]
    }

    pub fn insert(&mut self, at: Cell) {
        if at.on_grid() && !self.contains(at) {
            self.has[at.index()] = true;
            self.count += 1;
        }
    }

    pub fn remove(&mut self, at: Cell) {
        if self.contains(at) {
            self.has[at.index()] = false;
            self.count -= 1;
        }
    }

    pub fn list(&self) -> Vec<Cell> {
        let mut cells = Vec::new();
        for col in 0..COLUMNS {
            for row in 0..ROWS {
                if self.contains(cell(col, row)) {
                    cells.push(cell(col, row));
                }
            }
        }
        cells
    }
}

#[derive(Clone, Copy)]
pub struct Grid {
    pub x: f32,
    pub z: f32,
    pub width: f32,
    pub depth: f32,
    /// 1 if the columns go east, and -1 if they go west.
    pub direction: i32,
}

impl Grid {
    /// Neighbours compute their shared edge from the same column, so that it rounds alike.
    pub fn rect(&self, at: Cell) -> Rect {
        let a = self.x + (self.direction * at.col) as f32 * self.width;
        let b = self.x + (self.direction * (at.col + 1)) as f32 * self.width;
        Rect {
            x0: if b < a { b } else { a },
            x1: if a < b { b } else { a },
            z0: self.z + at.row as f32 * self.depth,
            z1: self.z + (at.row + 1) as f32 * self.depth,
        }
    }
}
