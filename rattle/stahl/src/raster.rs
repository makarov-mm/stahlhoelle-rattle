//! Tells which of many rectangles are near a point or along a line of the floor plan.

use crate::geometry::{Rect, Vec3, high, low};

const CELL: f32 = 4.0;
const MARGIN: f32 = 0.01; // For rounding.

/// Squares over the floor plan, each with the numbers of the rectangles that touch it, in order.
pub struct Raster {
    x: f32,
    z: f32,
    columns: i32,
    rows: i32,
    /// Those of square i are `list[first[i]..first[i + 1]]`.
    first: Vec<usize>,
    list: Vec<u32>,
}

/// Squares from the first to the last one in both directions.
#[derive(Clone, Copy)]
struct Span {
    x0: i32,
    x1: i32,
    z0: i32,
    z1: i32,
}

fn square(at: f32, from: f32, count: i32) -> i32 {
    let index = ((at - from) / CELL).floor() as i32;
    if index < 0 {
        0
    } else if index >= count {
        count - 1
    } else {
        index
    }
}

impl Raster {
    pub fn new(rects: &[Rect]) -> Raster {
        let mut all = Rect { x0: 0.0, x1: 0.0, z0: 0.0, z1: 0.0 };
        for i in 0..rects.len() {
            all = if i == 0 { rects[i] } else { all.around(rects[i]) };
        }
        let columns = ((all.x1 - all.x0) / CELL) as i32 + 1;
        let rows = ((all.z1 - all.z0) / CELL) as i32 + 1;
        let mut raster = Raster { x: all.x0, z: all.z0, columns, rows, first: Vec::new(), list: Vec::new() };
        raster.fill(rects);
        raster
    }

    fn span(&self, it: &Rect) -> Span {
        Span {
            x0: square(it.x0, self.x, self.columns),
            x1: square(it.x1, self.x, self.columns),
            z0: square(it.z0, self.z, self.rows),
            z1: square(it.z1, self.z, self.rows),
        }
    }

    fn index(&self, column: i32, row: i32) -> usize {
        (row * self.columns + column) as usize
    }

    fn fill(&mut self, rects: &[Rect]) {
        let squares = self.index(0, self.rows);
        self.first = vec![0; squares + 1];
        for it in rects {
            let span = self.span(it);
            for row in span.z0..span.z1 + 1 {
                for column in span.x0..span.x1 + 1 {
                    let at = self.index(column, row);
                    self.first[at + 1] += 1;
                }
            }
        }
        for i in 0..squares {
            self.first[i + 1] += self.first[i];
        }
        self.list = vec![0; self.first[squares]];
        let mut next = self.first.clone();
        for i in 0..rects.len() {
            let span = self.span(&rects[i]);
            for row in span.z0..span.z1 + 1 {
                for column in span.x0..span.x1 + 1 {
                    let at = self.index(column, row);
                    self.list[next[at]] = i as u32;
                    next[at] += 1;
                }
            }
        }
    }

    fn within(&self, column: i32, row: i32) -> &[u32] {
        let at = self.index(column, row);
        &self.list[self.first[at]..self.first[at + 1]]
    }

    /// The rectangles that can hold a point, and maybe others.
    pub fn near(&self, x: f32, z: f32) -> &[u32] {
        self.within(square(x, self.x, self.columns), square(z, self.z, self.rows))
    }

    /// The rectangles that can touch the line between two points, and maybe others. Some appear more
    /// than once.
    pub fn along(&self, from: Vec3, to: Vec3) -> Vec<u32> {
        let mut found = Vec::new();
        let (left, right) = if from.x <= to.x { (from, to) } else { (to, from) };
        let width = right.x - left.x;
        let slope = if width > MARGIN { (right.z - left.z) / width } else { 0.0 };
        let last = square(right.x + MARGIN, self.x, self.columns);
        for column in square(left.x - MARGIN, self.x, self.columns)..last + 1 {
            // The part of the line over this column.
            let (mut near, mut far) = (left.z, right.z);
            if width > MARGIN {
                let edge = self.x + column as f32 * CELL;
                let start = high(left.x, edge - MARGIN);
                let end = low(right.x, edge + CELL + MARGIN);
                near = left.z + slope * (start - left.x);
                far = left.z + slope * (end - left.x);
            }
            let south = square(high(near, far) + MARGIN, self.z, self.rows);
            for row in square(low(near, far) - MARGIN, self.z, self.rows)..south + 1 {
                found.extend_from_slice(self.within(column, row));
            }
        }
        found
    }
}
