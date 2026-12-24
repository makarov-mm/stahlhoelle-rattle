//! The parts that a level consists of. The game's `ScenePlan.cpp` gives them to its `Builder`, which
//! makes meshes and obstacles of them. It has the same numbers.

use crate::geometry::{Obstacle, Vec3, cos, high, low, magnitude, sin, vec3};

/// The kinds of parts.
mod part {
    // Where the next parts belong, and how they move.
    pub const ROOM: u32 = 0;
    pub const GROUP: u32 = 1;
    pub const STILL: u32 = 2;
    // Shapes.
    pub const BOX: u32 = 3;
    pub const SOLID: u32 = 4;
    pub const BLOCK: u32 = 5;
    pub const TUBE: u32 = 6;
    pub const QUAD: u32 = 7;
    pub const TRIANGLE: u32 = 8;
    pub const RING: u32 = 9;
    pub const OVAL: u32 = 10;
    pub const BEND: u32 = 11;
    pub const LABEL: u32 = 12;
    pub const PLAQUE: u32 = 13;
    pub const MODEL: u32 = 14;
    pub const SPECIMEN: u32 = 15;
    pub const LIGHT: u32 = 16;
    // Things that the game keeps a record of. Of a door, a lift, a casting bed and a pump hall, the
    // next obstacle is the part that moves.
    pub const DECORATION: u32 = 17;
    pub const EMITTER: u32 = 18;
    pub const HEARTH: u32 = 19;
    pub const POOL: u32 = 20;
    pub const LIFT: u32 = 21;
    pub const ROTOR: u32 = 22;
    pub const POD: u32 = 23;
    pub const TERMINAL: u32 = 24;
    pub const RIG: u32 = 25;
    pub const DOOR: u32 = 26;
    pub const CASTING: u32 = 27;
    pub const PUMP: u32 = 28;
}

/// The numbers of the game's `Finish`.
pub mod finish {
    pub const WALL: u32 = 0;
    pub const IRON: u32 = 1;
    pub const GUNMETAL: u32 = 2;
    pub const WALKWAY: u32 = 3;
    pub const COPPER: u32 = 4;
    pub const STRIPE: u32 = 5;
    pub const WATER: u32 = 6;
    pub const IVORY: u32 = 7;
    pub const JADE: u32 = 8;
    pub const AMBER: u32 = 9;
    pub const RED: u32 = 10;
    pub const VIOLET: u32 = 11;
    pub const MARK: u32 = 12;
    pub const TILE: u32 = 13;
    pub const BLACK: u32 = 14;
    pub const ROTOR_STEEL: u32 = 15;
    pub const ROTOR_COPPER: u32 = 16;
    pub const GLASS: u32 = 17;
    pub const SILVER: u32 = 18;
    pub const PEARL: u32 = 19;
    pub const SLATE: u32 = 20;
    pub const OLIVE: u32 = 21;
    pub const CRIMSON: u32 = 22;
    pub const ENAMEL: u32 = 23;
    pub const PANEL: u32 = 24;
    pub const BASIN_TILE: u32 = 25;
    pub const COOLANT: u32 = 26;
    pub const INTERLOCK: u32 = 27;
    pub const PLANET: u32 = 28;
    pub const DAWN: u32 = 29;
    pub const STARFIELD: u32 = 30;
    pub const RIFT: u32 = 31;
    pub const ARC: u32 = 32;
    pub const BRICK: u32 = 33;
    pub const SOOT: u32 = 34;
    pub const PLANKS: u32 = 35;
    pub const TIMBER: u32 = 36;
    pub const RUST: u32 = 37;
    pub const COBBLE: u32 = 38;
    pub const PLASTER: u32 = 39;
    pub const EMBER: u32 = 40;
    pub const SANDSTONE: u32 = 41;
    pub const MARBLE: u32 = 42;
    pub const MOSSY: u32 = 43;
    pub const GOLD: u32 = 44;
    pub const LAVA: u32 = 45;
    pub const SNOW: u32 = 46;
    pub const ICE: u32 = 47;
    pub const BASALT: u32 = 48;
    pub const FLESH: u32 = 49;
    pub const BLOOD: u32 = 50;
}

/// Whether steps ring on a surface.
fn rings(finish: u32) -> bool {
    match finish {
        finish::IRON | finish::GUNMETAL | finish::WALKWAY | finish::STRIPE => true,
        finish::COPPER | finish::RUST | finish::ROTOR_STEEL => true,
        _ => false,
    }
}

/// The numbers of the game's `Motion`: how the renderer moves a group.
pub mod motion {
    pub const FIXED: u32 = 0;
    pub const TURBINE: u32 = 2;
    pub const FAN: u32 = 3;
    pub const LIFT: u32 = 4;
    pub const SPIKE_ROTOR: u32 = 5;
    pub const PENDANT: u32 = 6;
    pub const CABLE: u32 = 7;
    pub const CAPSULE: u32 = 8;
    pub const BREACHED_CAPSULE: u32 = 9;
    pub const DECORATION: u32 = 10;
    pub const PUMP_WATER: u32 = 11;
    pub const PUMP_GATE: u32 = 12;
    pub const POUR_SURFACE: u32 = 13;
    pub const POUR_BARRIER: u32 = 14;
    pub const POUR_STREAM: u32 = 15;
    pub const DOOR: u32 = 16;
}

/// The numbers of `scenery::motion` in the game: how a decoration moves around its place.
pub mod sway {
    pub const REST: u32 = 0;
    pub const SPECIMEN: u32 = 1;
    pub const BUBBLE: u32 = 2;
    pub const TRACE: u32 = 3;
    pub const WATCH: u32 = 4;
    pub const SPARK: u32 = 5;
    pub const BALANCE: u32 = 6;
    pub const PAN: u32 = 7;
    pub const SNOW: u32 = 8;
    pub const DRIFT: u32 = 9;
    pub const BEAT: u32 = 10;
    pub const CINDER: u32 = 11;
    pub const TENTACLE: u32 = 12;
    pub const FOAM: u32 = 13;
    pub const SKULL: u32 = 14;
    pub const FLAME: u32 = 15;
    pub const CROWN: u32 = 16;
}

/// The numbers of the game's `SceneLoop`: what can be heard in a place all the time.
pub mod sound {
    pub const RIPE_INCUBATOR: u32 = 0;
    pub const INCUBATOR: u32 = 1;
    pub const MONITOR: u32 = 2;
    pub const OBSERVER: u32 = 3;
    pub const FOUNDRY: u32 = 4;
    pub const SCALES: u32 = 5;
    pub const ICE: u32 = 6;
    pub const ORBIT: u32 = 7;
    pub const HEART: u32 = 8;
    pub const CHAINS: u32 = 9;
    pub const RESERVOIR: u32 = 10;
    pub const ARCHIVE: u32 = 11;
    pub const CROWN: u32 = 12;
    /// One for each level from here on.
    pub const PORTAL: u32 = 13;
}

/// The numbers of the game's `Prop::Kind`.
pub mod prop {
    pub const FUEL: u32 = 0;
    pub const DRUM: u32 = 1;
    pub const CRATE: u32 = 2;
}

/// Somebody who faces the front has `u` on the right and `n` pointing at them.
#[derive(Clone, Copy)]
pub struct Frame {
    pub origin: Vec3,
    pub u: Vec3,
    pub n: Vec3,
}

impl Frame {
    pub fn facing(origin: Vec3, n: Vec3) -> Frame {
        Frame { origin, u: vec3(n.z, 0.0, -n.x), n }
    }

    /// The same direction, seen from another place in this frame.
    pub fn moved(&self, to: Vec3) -> Frame {
        Frame { origin: self.point(to), u: self.u, n: self.n }
    }

    pub fn along_x(&self) -> bool {
        self.u.x != 0.0
    }

    pub fn point(&self, p: Vec3) -> Vec3 {
        self.origin.add(self.u.scale(p.x)).add(self.n.scale(p.z)).plus(0.0, p.y, 0.0)
    }

    pub fn direction(&self, v: Vec3) -> Vec3 {
        self.u.scale(v.x).plus(0.0, v.y, 0.0).add(self.n.scale(v.z))
    }

    pub fn size(&self, s: Vec3) -> Vec3 {
        vec3(
            magnitude(self.u.x) * s.x + magnitude(self.n.x) * s.z,
            s.y,
            magnitude(self.u.z) * s.x + magnitude(self.n.z) * s.z,
        )
    }
}

/// A water surface with half its extents.
#[derive(Clone, Copy)]
pub struct Pool {
    pub centre: Vec3,
    pub x: f32,
    pub z: f32,
}

impl Pool {
    /// Whether somebody's feet are under water.
    pub fn covers(&self, feet: Vec3) -> bool {
        magnitude(feet.x - self.centre.x) < self.x
            && magnitude(feet.z - self.centre.z) < self.z
            && feet.y < self.centre.y
    }
}

/// A loose thing that can be pushed about.
#[derive(Clone, Copy)]
pub struct Prop {
    pub kind: u32,
    /// The middle of its underside.
    pub base: Vec3,
    pub half: f32,
    pub height: f32,
}

/// A machine with four turning spikes.
#[derive(Clone, Copy)]
pub struct Rotor {
    pub room: usize,
    pub hub: Vec3,
    /// How far it has turned at the start, in radians.
    pub phase: f32,
}

/// A platform that goes up, or `slide` metres along X if that isn't 0.
#[derive(Clone, Copy)]
pub struct Lift {
    /// The number of its obstacle.
    pub obstacle: usize,
    /// The height of its underside and the middle of it at the start.
    pub base: f32,
    pub start: f32,
    pub slide: f32,
}

/// An incubator that something can break out of.
#[derive(Clone, Copy)]
pub struct Incubator {
    pub room: usize,
    pub centre: Vec3,
    pub forward: Vec3,
    /// Where the mutant comes down.
    pub landing: Vec3,
    pub mature: bool,
    /// Whether it stands behind the window of an observation bay.
    pub behind_wall: bool,
}

/// The way over the foundry's casting bed, and the bed itself.
#[derive(Clone, Copy)]
pub struct Casting {
    pub control: Vec3,
    pub near_stair: Vec3,
    pub far_stair: Vec3,
    pub across: Vec3,
    pub ascent: Vec3,
    pub channel: Obstacle,
}

/// The places that the game has to know in the reservoir's pump hall.
#[derive(Clone, Copy)]
pub struct Pump {
    pub centre: Vec3,
    pub control: Vec3,
    pub overlook: Vec3,
    pub lower_cache: Vec3,
    pub landings: [Vec3; 2],
    pub exits: [Vec3; 2],
}

/// Something that stands in the way until a machine has moved it.
#[derive(Clone, Copy)]
pub struct Barrier {
    pub room: usize,
    pub obstacle: usize,
}

/// Collects the parts of a level as words: the number of the kind of part, and what the game needs
/// to build it. It also keeps what has to be known about the parts later.
pub struct Canvas {
    pub words: Vec<u32>,
    pub obstacles: Vec<Obstacle>,
    /// The numbers of the obstacles that are panels of doors, of those that ring under steps, and of
    /// the rooms' outer walls.
    pub panels: Vec<usize>,
    pub decks: Vec<usize>,
    pub walls: Vec<usize>,
    pub props: Vec<Prop>,
    pub ladders: Vec<Vec3>,
    pub lifts: Vec<Lift>,
    pub rotors: Vec<Rotor>,
    /// The water with its room.
    pub pools: Vec<(usize, Pool)>,
    pub pods: Vec<Incubator>,
    /// The lamp over the first landing of each level, with its room.
    pub rigs: Vec<(usize, Vec3)>,
    pub pump: Option<Pump>,
    /// The gate in the pump hall's race.
    pub gate: Option<Barrier>,
    pub casting: Option<(Casting, Barrier)>,
    decorations: u32,
    /// The incubator to which sounds and decorations belong, counted from 1.
    owner: u32,

    /// The room that is being built, with its water.
    pub room: usize,
    pub pool: Option<Pool>,
    first_obstacle: usize,
    first_prop: usize,
    /// Whether the room's geometry is loaded. If not, parts that can only be seen are left out.
    pub visible: bool,
}

impl Canvas {
    pub fn new() -> Canvas {
        Canvas {
            words: Vec::new(),
            obstacles: Vec::new(),
            panels: Vec::new(),
            decks: Vec::new(),
            walls: Vec::new(),
            props: Vec::new(),
            ladders: Vec::new(),
            lifts: Vec::new(),
            rotors: Vec::new(),
            pools: Vec::new(),
            pods: Vec::new(),
            rigs: Vec::new(),
            pump: None,
            gate: None,
            casting: None,
            decorations: 0,
            owner: 0,
            room: 0,
            pool: None,
            first_obstacle: 0,
            first_prop: 0,
            visible: true,
        }
    }

    fn float(&mut self, value: f32) {
        self.words.push(value.to_bits());
    }

    fn vector(&mut self, v: Vec3) {
        self.float(v.x);
        self.float(v.y);
        self.float(v.z);
    }

    fn frame(&mut self, f: &Frame) {
        self.vector(f.origin);
        self.vector(f.n);
    }

    /// The length of a text and its bytes, four to a word.
    fn text(&mut self, text: &[u8]) {
        self.words.push(text.len() as u32);
        let mut at = 0;
        while at < text.len() {
            let mut word = 0;
            for i in 0..4 {
                if at + i < text.len() {
                    word |= (text[at + i] as u32) << (8 * i as u32);
                }
            }
            self.words.push(word);
            at += 4;
        }
    }

    /// The name of a room, which only the game knows, in place of a text.
    fn name(&mut self, room: usize) {
        self.words.push(0);
        self.words.push(room as u32);
    }

    /// A kind of part, and its finish or another number.
    fn part(&mut self, kind: u32, number: u32) {
        self.words.push(kind);
        self.words.push(number);
    }

    fn cuboid(&mut self, kind: u32, finish: u32, centre: Vec3, size: Vec3) {
        self.part(kind, finish);
        self.vector(centre);
        self.vector(size);
    }

    fn corners(&mut self, kind: u32, a: Vec3, b: Vec3) {
        self.words.push(kind);
        self.vector(a);
        self.vector(b);
        let lo = vec3(low(a.x, b.x), low(a.y, b.y), low(a.z, b.z));
        let hi = vec3(high(a.x, b.x), high(a.y, b.y), high(a.z, b.z));
        self.obstacles.push(Obstacle { lo, hi });
    }

    fn occupy(&mut self, finish: u32, centre: Vec3, size: Vec3) {
        if rings(finish) {
            self.decks.push(self.obstacles.len());
        }
        let half = size.scale(0.5);
        self.obstacles.push(Obstacle { lo: centre.sub(half), hi: centre.add(half) });
    }

    // Where the next parts belong.

    pub fn enter(&mut self, room: usize, visible: bool) {
        self.part(part::ROOM, room as u32);
        self.room = room;
        self.pool = None;
        self.first_obstacle = self.obstacles.len();
        self.first_prop = self.props.len();
        self.visible = visible;
    }

    /// The obstacles in this room so far.
    pub fn here(&self) -> &[Obstacle] {
        &self.obstacles[self.first_obstacle..self.obstacles.len()]
    }

    /// The loose things in this room so far.
    pub fn loose(&self) -> &[Prop] {
        &self.props[self.first_prop..self.props.len()]
    }

    pub fn has_pool(&self, room: usize) -> bool {
        for it in &self.pools {
            if it.0 == room {
                return true;
            }
        }
        false
    }

    /// The next parts form a group that moves. `slot` tells it from others that move alike, and
    /// `centre` is the point that it moves around.
    pub fn group(&mut self, motion: u32, slot: u32, centre: Vec3) {
        let room = self.room;
        self.share(room, motion, slot, centre);
    }

    /// A group that can be seen from two rooms.
    pub fn share(&mut self, other: usize, motion: u32, slot: u32, centre: Vec3) {
        if self.visible {
            self.part(part::GROUP, motion);
            self.words.push(other as u32);
            self.words.push(slot);
            self.vector(centre);
        }
    }

    /// The next parts don't move.
    pub fn still(&mut self) {
        if self.visible {
            self.words.push(part::STILL);
        }
    }

    // Shapes.

    pub fn box_(&mut self, finish: u32, centre: Vec3, size: Vec3) {
        if self.visible {
            self.cuboid(part::BOX, finish, centre, size);
        }
    }

    /// A box that is also an obstacle.
    pub fn solid(&mut self, finish: u32, centre: Vec3, size: Vec3) {
        self.cuboid(part::SOLID, finish, centre, size);
        self.occupy(finish, centre, size);
    }

    /// A solid piece of the room's outer wall.
    pub fn wall(&mut self, finish: u32, centre: Vec3, size: Vec3) {
        self.walls.push(self.obstacles.len());
        self.solid(finish, centre, size);
    }

    /// An obstacle that can't be seen, between two corners.
    pub fn block(&mut self, a: Vec3, b: Vec3) {
        self.corners(part::BLOCK, a, b);
    }

    /// The obstacle of an outer wall whose panels are drawn as boxes.
    pub fn hidden_wall(&mut self, a: Vec3, b: Vec3) {
        self.walls.push(self.obstacles.len());
        self.block(a, b);
    }

    pub fn tube(&mut self, finish: u32, a: Vec3, b: Vec3, radius: f32, sides: u32) {
        if !self.visible {
            return;
        }
        self.part(part::TUBE, finish);
        self.vector(a);
        self.vector(b);
        self.float(radius);
        self.words.push(sides);
    }

    pub fn quad(&mut self, finish: u32, a: Vec3, b: Vec3, c: Vec3, d: Vec3) {
        if !self.visible {
            return;
        }
        self.part(part::QUAD, finish);
        for corner in [a, b, c, d] {
            self.vector(corner);
        }
    }

    pub fn triangle(&mut self, finish: u32, a: Vec3, b: Vec3, c: Vec3) {
        if !self.visible {
            return;
        }
        self.part(part::TRIANGLE, finish);
        for corner in [a, b, c] {
            self.vector(corner);
        }
    }

    pub fn light(&mut self, at: Vec3, colour: Vec3, radius: f32) {
        self.lamp(at, colour, radius, false);
    }

    /// A light that flickers.
    pub fn flame(&mut self, at: Vec3, colour: Vec3, radius: f32) {
        self.lamp(at, colour, radius, true);
    }

    fn lamp(&mut self, at: Vec3, colour: Vec3, radius: f32, flicker: bool) {
        self.words.push(part::LIGHT);
        self.vector(at);
        self.vector(colour);
        self.float(radius);
        self.words.push(flicker as u32);
    }

    /// A text around a point, to be read by somebody who looks against `normal`.
    pub fn label(&mut self, finish: u32, text: &[u8], at: Vec3, normal: Vec3, pixel: f32) {
        if self.visible {
            self.lettering(finish, at, normal, pixel);
            self.text(text);
        }
    }

    pub fn name_label(&mut self, finish: u32, room: usize, at: Vec3, normal: Vec3, pixel: f32) {
        if self.visible {
            self.lettering(finish, at, normal, pixel);
            self.name(room);
        }
    }

    fn lettering(&mut self, finish: u32, at: Vec3, normal: Vec3, pixel: f32) {
        self.part(part::LABEL, finish);
        self.vector(at);
        self.vector(normal);
        self.float(pixel);
    }

    /// A text on a black board that stands clear of a wall.
    pub fn plaque(&mut self, text: &[u8], wall: &Frame, y: f32, pixel: f32) {
        if self.visible {
            self.board(wall, y, pixel);
            self.text(text);
        }
    }

    /// A plaque with the room's name.
    pub fn name_plaque(&mut self, wall: &Frame, y: f32, pixel: f32) {
        if self.visible {
            let room = self.room;
            self.board(wall, y, pixel);
            self.name(room);
        }
    }

    fn board(&mut self, wall: &Frame, y: f32, pixel: f32) {
        self.words.push(part::PLAQUE);
        self.frame(wall);
        self.float(y);
        self.float(pixel);
    }

    /// One of the game's scenery models. Within a decoration, it takes that one's place.
    pub fn model(&mut self, name: &str, frame: &Frame, brightness: f32) {
        if self.visible {
            self.words.push(part::MODEL);
            self.frame(frame);
            self.float(brightness);
            self.text(name.as_bytes());
        }
    }

    /// A model that never moves. All of its copies share one mesh.
    pub fn statue(&mut self, name: &str, frame: &Frame) {
        self.animate(sway::REST, frame, vec3(0.0, 0.0, 0.0), 0.0, 0.0, 1.0);
        self.model(name, frame, 1.0);
        self.still();
    }

    // Things that the game keeps a record of.

    /// The next parts move around a pivot until the next group. `roll` turns them, and `phase` tells
    /// them apart in time.
    pub fn animate(&mut self, sway: u32, frame: &Frame, pivot: Vec3, phase: f32, roll: f32, scale: f32) {
        let (c, s) = (cos(roll) * scale, sin(roll) * scale);
        let slot = self.decorations;
        self.decorations += 1;
        self.part(part::DECORATION, sway);
        self.vector(frame.point(pivot));
        self.vector(frame.u.scale(c).plus(0.0, s, 0.0));
        self.vector(vec3(0.0, c, 0.0).sub(frame.u.scale(s)));
        self.vector(frame.n.scale(scale));
        self.float(phase);
        self.words.push(self.owner);
        self.group(motion::DECORATION, slot, vec3(0.0, 0.0, 0.0));
    }

    /// A sound that has half its strength at a distance of `reach`.
    pub fn sound(&mut self, sound: u32, at: Vec3, reach: f32) {
        self.part(part::EMITTER, sound);
        self.vector(at);
        self.float(reach);
        self.words.push(self.owner);
    }

    /// A place where a fire can be heard.
    pub fn hearth(&mut self, at: Vec3) {
        self.words.push(part::HEARTH);
        self.vector(at);
    }

    /// Water that answers to steps and shots. Its surface is drawn on its own.
    pub fn water(&mut self, pool: Pool) {
        let room = self.room;
        self.pools.push((room, pool));
        self.pool = Some(pool);
        self.words.push(part::POOL);
        self.vector(pool.centre);
        self.float(pool.x);
        self.float(pool.z);
    }

    /// A place to climb up to 3.15 m, towards -Z.
    pub fn climb(&mut self, foot: Vec3) {
        self.ladders.push(foot);
    }

    /// The next parts are a platform that goes up, or `slide` metres along X.
    pub fn lift(&mut self, base: Vec3, slide: f32) {
        let slot = self.lifts.len() as u32;
        let obstacle = self.obstacles.len();
        self.lifts.push(Lift { obstacle, base: base.y, start: base.x, slide });
        self.words.push(part::LIFT);
        self.vector(base);
        self.group(motion::LIFT, slot, vec3(0.0, 0.0, 0.0));
    }

    /// The next parts turn around the origin of a spiked machine.
    pub fn rotor(&mut self, hub: Vec3) {
        let (room, slot) = (self.room, self.rotors.len());
        let phase = 0.71 * (room % 11) as f32 + slot as f32;
        self.rotors.push(Rotor { room, hub, phase });
        self.words.push(part::ROTOR);
        self.vector(hub);
        self.float(phase);
        self.group(motion::SPIKE_ROTOR, slot as u32, vec3(0.0, 0.0, 0.0));
    }

    /// An incubator, which something can break out of. The next sounds and decorations belong to it.
    pub fn pod(&mut self, frame: &Frame, landing: Vec3, mature: bool, behind_wall: bool) {
        self.words.push(part::POD);
        self.frame(frame);
        self.vector(landing);
        self.words.push(mature as u32);
        self.words.push(behind_wall as u32);
        let room = self.room;
        let (centre, forward) = (frame.origin, frame.n);
        self.pods.push(Incubator { room, centre, forward, landing, mature, behind_wall });
        self.owner = self.pods.len() as u32;
    }

    /// The mutant in the incubator. The game knows which kind breaks out.
    pub fn specimen(&mut self, frame: &Frame) {
        if self.visible {
            self.words.push(part::SPECIMEN);
            self.frame(frame);
        }
    }

    pub fn end_pod(&mut self) {
        self.owner = 0;
    }

    /// The screen of a desk, whose text the game knows.
    pub fn terminal(&mut self, desk: &Frame) {
        self.words.push(part::TERMINAL);
        self.frame(desk);
    }

    /// The tube of the lamp over a level's first landing.
    pub fn rig(&mut self, lamp: Vec3) {
        let room = self.room;
        self.rigs.push((room, lamp));
        self.words.push(part::RIG);
        self.vector(lamp);
    }

    /// The next obstacle is the panel of a door.
    pub fn door(&mut self, id: usize) {
        let panel = self.obstacles.len();
        self.panels.push(panel);
        self.part(part::DOOR, id as u32);
    }

    /// The next obstacle keeps people off the casting bed.
    pub fn casting(&mut self, it: &Casting) {
        self.words.push(part::CASTING);
        for place in [it.control, it.near_stair, it.far_stair, it.across, it.ascent, it.channel.lo, it.channel.hi] {
            self.vector(place);
        }
        self.casting = Some((*it, self.barrier()));
    }

    /// The next obstacle, which a machine moves.
    pub fn barrier(&self) -> Barrier {
        Barrier { room: self.room, obstacle: self.obstacles.len() }
    }

    /// The next water belongs to the pump hall, and the next obstacle is its gate, if it has one.
    pub fn pump(&mut self, it: &Pump) {
        self.words.push(part::PUMP);
        for place in [it.centre, it.control, it.overlook, it.lower_cache, it.landings[0], it.landings[1]] {
            self.vector(place);
        }
        self.pump = Some(*it);
    }
}

/// Draws in a frame.
pub struct Brush<'a> {
    pub to: &'a mut Canvas,
    pub f: Frame,
}

impl<'a> Brush<'a> {
    /// Draws the same way round in another place of this frame.
    pub fn moved(&mut self, to: Vec3) -> Brush<'_> {
        let f = self.f.moved(to);
        Brush { to: &mut *self.to, f }
    }

    pub fn cube(&mut self, finish: u32, centre: Vec3, size: Vec3) {
        self.to.box_(finish, self.f.point(centre), self.f.size(size));
    }

    pub fn solid(&mut self, finish: u32, centre: Vec3, size: Vec3) {
        self.to.solid(finish, self.f.point(centre), self.f.size(size));
    }

    pub fn block(&mut self, a: Vec3, b: Vec3) {
        self.to.block(self.f.point(a), self.f.point(b));
    }

    pub fn rod(&mut self, finish: u32, a: Vec3, b: Vec3, radius: f32, sides: u32) {
        self.to.tube(finish, self.f.point(a), self.f.point(b), radius, sides);
    }

    pub fn triangle(&mut self, finish: u32, a: Vec3, b: Vec3, c: Vec3) {
        self.to.triangle(finish, self.f.point(a), self.f.point(b), self.f.point(c));
    }

    /// A flat ring parallel to the frame.
    pub fn ring(&mut self, finish: u32, centre: Vec3, radius: f32, width: f32, sides: u32) {
        if !self.to.visible {
            return;
        }
        self.to.part(part::RING, finish);
        self.to.frame(&self.f);
        self.to.vector(centre);
        self.to.float(radius);
        self.to.float(width);
        self.to.words.push(sides);
    }

    /// A smooth ellipsoid.
    pub fn oval(&mut self, finish: u32, centre: Vec3, radii: Vec3, sides: u32) {
        if !self.to.visible {
            return;
        }
        self.to.part(part::OVAL, finish);
        self.to.frame(&self.f);
        self.to.vector(centre);
        self.to.vector(radii);
        self.to.words.push(sides);
    }

    /// A curved horn that tapers from `radius` to `tip`.
    pub fn bend(&mut self, finish: u32, a: Vec3, control: Vec3, end: Vec3, radius: f32, tip: f32) {
        if !self.to.visible {
            return;
        }
        self.to.part(part::BEND, finish);
        self.to.frame(&self.f);
        for point in [a, control, end] {
            self.to.vector(point);
        }
        self.to.float(radius);
        self.to.float(tip);
    }

    pub fn light(&mut self, at: Vec3, colour: Vec3, radius: f32) {
        self.to.light(self.f.point(at), colour, radius);
    }

    pub fn text(&mut self, finish: u32, text: &str, at: Vec3, pixel: f32) {
        self.to.label(finish, text.as_bytes(), self.f.point(at), self.f.n, pixel);
    }

    pub fn sound(&mut self, sound: u32, at: Vec3, reach: f32) {
        self.to.sound(sound, self.f.point(at), reach);
    }

    pub fn animate(&mut self, sway: u32, pivot: Vec3, phase: f32) {
        self.to.animate(sway, &self.f, pivot, phase, 0.0, 1.0);
    }

    pub fn model(&mut self, name: &str, brightness: f32) {
        self.to.model(name, &self.f, brightness);
    }
}
