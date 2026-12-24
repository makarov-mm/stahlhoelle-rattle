//! Merged halls: two straight runs of plots side by side.

use crate::cells::{Cell, Cells, Grid, cell};
use crate::geometry::Rect;
use crate::model::Step;
use crate::random::Random;

#[derive(Clone, Copy)]
pub struct Run {
    first: Cell,
    step: Cell,
    pub length: i32,
}

impl Run {
    pub fn at(&self, i: i32) -> Cell {
        self.first.plus(self.step.times(i))
    }

    pub fn bounds(&self, grid: &Grid) -> Rect {
        grid.rect(self.first).around(grid.rect(self.at(self.length - 1)))
    }

    fn fits(&self, free: &Cells) -> bool {
        for i in 0..self.length {
            if !free.contains(self.at(i)) {
                return false;
            }
        }
        true
    }
}

pub type Hall = [Run; 2];

#[derive(Clone, Copy)]
struct Pattern {
    step: Cell,
    wing: Cell,
    main_length: i32,
    wing_length: i32,
}

/// The wing may reach past either end of the main run, on either side of it.
fn patterns(size: i32) -> Vec<Pattern> {
    let mut found = Vec::new();
    for step in [cell(1, 0), cell(0, 1)] {
        if size <= 3 {
            found.push(Pattern { step, wing: step.times(size - 1), main_length: size - 1, wing_length: 1 });
        }
        if size == 2 {
            continue;
        }
        let across = cell(step.row, step.col);
        let longest = if size - 1 < 3 { size - 1 } else { 3 };
        for main_length in (size + 1) / 2..longest + 1 {
            let wing_length = size - main_length;
            for offset in 1 - wing_length..main_length {
                for hand in [-1, 1] {
                    let wing = step.times(offset).plus(across.times(hand));
                    found.push(Pattern { step, wing, main_length, wing_length });
                }
            }
        }
    }
    found
}

/// The sizes of a level's halls in plots, the largest first.
pub fn draw_sizes(random: &mut Random) -> Vec<i32> {
    let count = 1 + random.draw(5);
    let mut extra = 10; // Keep ordinary rooms and the overall floor compact.
    let mut sizes = Vec::new();
    for i in 0..count {
        let spare = 1 + extra - (count - i - 1);
        let largest = if spare < 5 { spare } else { 5 };
        let size = 2 + random.draw(largest - 1);
        sizes.push(size as i32);
        extra -= size - 1;
    }
    sizes.sort_by_key(|size| -*size);
    sizes
}

fn choices(free: &Cells, size: i32, random: &mut Random) -> Vec<Hall> {
    let mut order = patterns(size);
    let mut anchors = free.list();
    random.shuffle(&mut order);
    random.shuffle(&mut anchors);
    let mut fitting = Vec::new();
    for p in &order {
        for start in &anchors {
            let main = Run { first: *start, step: p.step, length: p.main_length };
            let wing = Run { first: start.plus(p.wing), step: p.step, length: p.wing_length };
            if main.fits(free) && wing.fits(free) {
                fitting.push([main, wing]);
            }
        }
    }
    fitting
}

fn set_hall(free: &mut Cells, hall: Hall, available: bool) {
    for run in hall {
        for i in 0..run.length {
            if available {
                free.insert(run.at(i));
            } else {
                free.remove(run.at(i));
            }
        }
    }
}

fn place_next(free: &mut Cells, candidates: &[Vec<Hall>], chosen: &mut Vec<Hall>) -> bool {
    let depth = chosen.len();
    if depth == candidates.len() {
        return true;
    }
    for hall in &candidates[depth] {
        if !hall[0].fits(free) || !hall[1].fits(free) {
            continue;
        }
        set_hall(free, *hall, false);
        chosen.push(*hall);
        if place_next(free, candidates, chosen) {
            return true;
        }
        chosen.pop();
        set_hall(free, *hall, true);
    }
    false
}

/// Takes the halls' plots out of `free`.
pub fn pack(free: &mut Cells, sizes: &[i32], random: &mut Random) -> Step<Vec<Hall>> {
    let mut candidates = Vec::new();
    for size in sizes {
        candidates.push(choices(free, *size, random));
    }
    let mut chosen = Vec::new();
    if !place_next(free, &candidates, &mut chosen) {
        return Err("Cannot fit the selected halls on the floor");
    }
    Ok(chosen)
}
