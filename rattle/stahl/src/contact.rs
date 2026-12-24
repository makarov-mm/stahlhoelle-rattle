//! Rigid bodies on a floor: circles and turned boxes that push each other. X and Z span the floor, and the
//! bodies only have a height to tell who can meet whom.

const TAU: f64 = 6.283185307179586;
const ROUNDS: usize = 12; // In which the solver goes through all contacts.
const SLOP: f64 = 0.005; // Metres of overlap that don't matter.
const CORRECTION: f64 = 0.2; // The share of the rest that a step takes away.
const BOUNCE_SPEED: f64 = 1.0; // Whatever comes more slowly doesn't bounce.
const SLOW: f64 = 0.012; // Bodies that stay slower than this,
const STEADY: f64 = 0.05; // and turn more slowly,
const REST: f64 = 0.6; // fall asleep after so many seconds.

#[derive(Clone, Copy)]
pub struct Vec2 {
    pub x: f64,
    pub z: f64,
}

pub const fn vec2(x: f64, z: f64) -> Vec2 {
    Vec2 { x, z }
}

impl Vec2 {
    pub fn add(self, other: Vec2) -> Vec2 {
        vec2(self.x + other.x, self.z + other.z)
    }

    pub fn sub(self, other: Vec2) -> Vec2 {
        vec2(self.x - other.x, self.z - other.z)
    }

    pub fn scale(self, by: f64) -> Vec2 {
        vec2(self.x * by, self.z * by)
    }

    pub fn dot(self, other: Vec2) -> f64 {
        self.x * other.x + self.z * other.z
    }

    pub fn cross(self, other: Vec2) -> f64 {
        self.x * other.z - self.z * other.x
    }

    pub fn length(self) -> f64 {
        self.dot(self).sqrt()
    }

    /// The same direction with a length of 1, unless it is next to nothing.
    pub fn unit(self) -> Vec2 {
        let length = high(1e-12, self.length());
        vec2(self.x / length, self.z / length)
    }

    /// A quarter of a turn to the left.
    fn left(self) -> Vec2 {
        vec2(-self.z, self.x)
    }

    /// Turned by an angle whose cosine and sine are the parts of `turn`.
    fn turned(self, turn: Vec2) -> Vec2 {
        vec2(self.x * turn.x - self.z * turn.z, self.x * turn.z + self.z * turn.x)
    }

    fn turned_back(self, turn: Vec2) -> Vec2 {
        vec2(self.x * turn.x + self.z * turn.z, self.z * turn.x - self.x * turn.z)
    }
}

fn low(a: f64, b: f64) -> f64 {
    if b < a { b } else { a }
}

fn high(a: f64, b: f64) -> f64 {
    if a < b { b } else { a }
}

fn magnitude(a: f64) -> f64 {
    if a < 0.0 { -a } else { a }
}

fn between(a: f64, least: f64, most: f64) -> f64 {
    if a < least {
        least
    } else if most < a {
        most
    } else {
        a
    }
}

#[derive(Clone, Copy)]
pub struct Body {
    /// Tells it from all others.
    pub id: u32,
    pub at: Vec2,
    pub speed: Vec2,
    pub angle: f64,
    pub spin: f64,
    /// One over its mass and over its moment of inertia. Both are 0 if nothing can move it.
    pub ease: f64,
    pub twist: f64,
    /// Its radius twice, or half its sides.
    pub half: Vec2,
    pub circle: bool,
    /// The height of its middle, and that from its foot to its top.
    pub middle: f64,
    pub extent: f64,
    pub friction: f64,
    pub bounce: f64,
    pub asleep: bool,
    /// The seconds for which it has hardly moved.
    pub rested: f64,
}

impl Body {
    /// A square or round body that lies still. Without a mass, nothing can move it.
    pub fn new(id: u32, at: Vec2, half: Vec2, circle: bool) -> Body {
        let still = vec2(0.0, 0.0);
        Body {
            id,
            at,
            speed: still,
            angle: 0.0,
            spin: 0.0,
            ease: 0.0,
            twist: 0.0,
            half,
            circle,
            middle: 0.0,
            extent: 0.0,
            friction: 0.45,
            bounce: 0.15,
            asleep: false,
            rested: 0.0,
        }
    }

    pub fn weigh(&mut self, kilograms: f64) {
        self.ease = 1.0 / kilograms;
        self.twist = 3.0 / (kilograms * self.half.dot(self.half));
    }

    pub fn wake(&mut self) {
        self.asleep = false;
        self.rested = 0.0;
    }

    fn fixed(&self) -> bool {
        self.ease == 0.0
    }

    /// Whether the solver can change how it moves.
    fn moves(&self) -> bool {
        !self.fixed() && !self.asleep
    }

    /// A push at a point that lies so far from its middle.
    pub fn strike(&mut self, impulse: Vec2, lever: Vec2) {
        self.wake();
        self.speed = self.speed.add(impulse.scale(self.ease));
        self.spin += lever.cross(impulse) * self.twist;
    }

    /// The cosine and the sine of its angle. They are rounded, so that every library of functions gives the
    /// same ones.
    fn turn(&self) -> Vec2 {
        vec2((self.angle.cos() as f32) as f64, (self.angle.sin() as f32) as f64)
    }

    /// Half the sides of the upright box around it, and a little more.
    fn reach(&self) -> Vec2 {
        if self.circle {
            return self.half.add(vec2(0.01, 0.01));
        }
        let turn = self.turn();
        let (c, s) = (magnitude(turn.x), magnitude(turn.z));
        vec2(c * self.half.x + s * self.half.z + 0.01, s * self.half.x + c * self.half.z + 0.01)
    }

    fn velocity(&self, at: Vec2) -> Vec2 {
        self.speed.add(at.sub(self.at).left().scale(self.spin))
    }

    /// The corners against the clock, from the one with the highest coordinates.
    fn corners(&self) -> [Vec2; 4] {
        let (turn, h) = (self.turn(), self.half);
        let mut all = [h, vec2(-h.x, h.z), vec2(-h.x, -h.z), vec2(h.x, -h.z)];
        for i in 0..4 {
            all[i] = self.at.add(all[i].turned(turn));
        }
        all
    }

    /// Half its side across one of its faces, which look along its X, Z, -X and -Z.
    fn depth(&self, face: usize) -> f64 {
        if face % 2 == 1 { self.half.z } else { self.half.x }
    }
}

/// Where one of its faces looks.
fn outward(face: usize, turn: Vec2) -> Vec2 {
    let straight = match face {
        0 => vec2(1.0, 0.0),
        1 => vec2(0.0, 1.0),
        2 => vec2(-1.0, 0.0),
        _ => vec2(0.0, -1.0),
    };
    straight.turned(turn)
}

/// A point at which two bodies touch.
#[derive(Clone, Copy)]
struct Point {
    at: Vec2,
    overlap: f64,
    /// How fast they came together, and how fast they have to part because of the overlap.
    approach: f64,
    parting: f64,
    /// The impulses along the normal and across it so far, and what an impulse of 1 has against it.
    push: f64,
    rub: f64,
    mass: f64,
    drag: f64,
}

impl Point {
    fn new(at: Vec2, overlap: f64) -> Point {
        Point { at, overlap, approach: 0.0, parting: 0.0, push: 0.0, rub: 0.0, mass: 0.0, drag: 0.0 }
    }
}

#[derive(Clone, Copy)]
struct Contact {
    /// The numbers of the bodies. The normal points from the first to the second.
    a: usize,
    b: usize,
    normal: Vec2,
    points: [Point; 2],
    count: usize,
}

impl Contact {
    fn single(a: usize, b: usize, normal: Vec2, at: Vec2, overlap: f64) -> Contact {
        let point = Point::new(at, overlap);
        Contact { a, b, normal, points: [point, point], count: 1 }
    }
}

/// The impulses at a contact, with which the next step begins.
#[derive(Clone, Copy)]
pub struct Touch {
    /// The numbers of the two bodies, the lower one first.
    pub ids: (u32, u32),
    pub normal: Vec2,
    /// Along the normal and across it at each point.
    pub impulses: [Vec2; 2],
}

fn pair(a: &Body, b: &Body) -> (u32, u32) {
    if a.id < b.id { (a.id, b.id) } else { (b.id, a.id) }
}

/// The impulses of the last step at a contact, if it had one. They are in the order of the pairs.
fn recall(touches: &[Touch], ids: (u32, u32)) -> Option<Touch> {
    let (mut from, mut to) = (0, touches.len());
    while from < to {
        let middle = (from + to) / 2;
        let at = touches[middle].ids;
        if at.0 == ids.0 && at.1 == ids.1 {
            return Some(touches[middle]);
        }
        if at.0 < ids.0 || (at.0 == ids.0 && at.1 < ids.1) {
            from = middle + 1;
        } else {
            to = middle;
        }
    }
    None
}

// Who touches whom.

fn circles(bodies: &[Body], a: usize, b: usize) -> Option<Contact> {
    let (one, other) = (&bodies[a], &bodies[b]);
    let way = other.at.sub(one.at);
    let (space, distance) = (one.half.x + other.half.x, way.length());
    if distance >= space {
        return None;
    }
    let normal = if distance < 1e-6 { vec2(1.0, 0.0) } else { way.unit() };
    Some(Contact::single(a, b, normal, one.at.add(normal.scale(one.half.x)), space - distance))
}

fn box_and_circle(bodies: &[Body], a: usize, b: usize) -> Option<Contact> {
    let (one, ball) = (&bodies[a], &bodies[b]);
    let (turn, half, radius) = (one.turn(), one.half, ball.half.x);
    let local = ball.at.sub(one.at).turned_back(turn);
    let nearest = vec2(between(local.x, -half.x, half.x), between(local.z, -half.z, half.z));
    let way = local.sub(nearest);
    let distance = way.length();
    if distance >= radius {
        return None;
    }
    let (normal, overlap) = if distance > 1e-6 {
        (way.unit(), radius - distance)
    } else {
        // The middle of the circle is in the box, which pushes it out through the nearest face.
        let (x, z) = (half.x - magnitude(local.x), half.z - magnitude(local.z));
        if x < z {
            (vec2(if local.x >= 0.0 { 1.0 } else { -1.0 }, 0.0), x + radius)
        } else {
            (vec2(0.0, if local.z >= 0.0 { 1.0 } else { -1.0 }), z + radius)
        }
    };
    let normal = normal.turned(turn);
    Some(Contact::single(a, b, normal, ball.at.sub(normal.scale(radius)), overlap))
}

/// How far the nearest corner of another box is in front of each face. Nothing if one of the faces lies
/// between the two.
fn gaps(it: &Body, corners: [Vec2; 4]) -> Option<[f64; 4]> {
    let mut all = [0.0; 4];
    for face in 0..4 {
        let normal = outward(face, it.turn());
        let edge = normal.dot(it.at) + it.depth(face);
        let mut nearest = f64::MAX;
        for corner in corners {
            nearest = low(nearest, normal.dot(corner) - edge);
        }
        if nearest > 0.0 {
            return None;
        }
        all[face] = nearest;
    }
    Some(all)
}

/// The face of one of two boxes that the other one has come through the least, and whether that is the
/// second box. The first one wins ties, which keeps the choice steady.
fn best_face(first: [f64; 4], second: [f64; 4]) -> (usize, bool) {
    let (mut best, mut gap, mut swapped) = (0, f64::MIN, false);
    for face in 0..4 {
        if first[face] > gap {
            gap = first[face];
            best = face;
        }
    }
    for face in 0..4 {
        if second[face] > gap + 1e-4 {
            gap = second[face];
            best = face;
            swapped = true;
        }
    }
    (best, swapped)
}

/// The part of a line behind an edge, if there is any.
fn clip(line: (Vec2, Vec2), normal: Vec2, edge: f64) -> Option<(Vec2, Vec2)> {
    let (p, q) = line;
    let (a, b) = (normal.dot(p) - edge, normal.dot(q) - edge);
    if a > 0.0 && b > 0.0 {
        None
    } else if a > 0.0 {
        Some((p.add(q.sub(p).scale(a / (a - b))), q))
    } else if b > 0.0 {
        Some((p, q.add(p.sub(q).scale(b / (b - a)))))
    } else {
        Some(line)
    }
}

/// The side of a box that faces a direction most squarely.
fn facing(it: &Body, corners: [Vec2; 4], direction: Vec2) -> (Vec2, Vec2) {
    let (mut best, mut least) = (0, f64::MAX);
    for face in 0..4 {
        let along = outward(face, it.turn()).dot(direction);
        if along < least {
            least = along;
            best = face;
        }
    }
    (corners[(best + 3) % 4], corners[best])
}

fn boxes(bodies: &[Body], a: usize, b: usize) -> Option<Contact> {
    let (one, other) = (&bodies[a], &bodies[b]);
    let (corners, others) = (one.corners(), other.corners());
    let (face, swapped) = best_face(gaps(one, others)?, gaps(other, corners)?);
    let it = if swapped { other } else { one };
    let normal = outward(face, it.turn());
    let along = normal.left();
    let side = if swapped { facing(one, corners, normal) } else { facing(other, others, normal) };
    let (reach, middle) = (it.depth(face + 1), along.dot(it.at));
    let side = clip(side, along, middle + reach)?;
    let side = clip(side, along.scale(-1.0), reach - middle)?;
    let edge = normal.dot(it.at) + it.depth(face);
    let (a, b) = if swapped { (b, a) } else { (a, b) };
    let mut contact = Contact::single(a, b, normal, side.0, 0.0);
    contact.count = 0;
    for corner in [side.0, side.1] {
        let overlap = edge - normal.dot(corner);
        if overlap >= 0.0 {
            contact.points[contact.count] = Point::new(corner, overlap);
            contact.count += 1;
        }
    }
    if contact.count > 0 { Some(contact) } else { None }
}

fn collide(bodies: &[Body], a: usize, b: usize) -> Option<Contact> {
    let (one, other) = (&bodies[a], &bodies[b]);
    if magnitude(one.middle - other.middle) > (one.extent + other.extent) * 0.5 {
        None
    } else if one.circle && other.circle {
        circles(bodies, a, b)
    } else if one.circle {
        box_and_circle(bodies, b, a)
    } else if other.circle {
        box_and_circle(bodies, a, b)
    } else {
        boxes(bodies, a, b)
    }
}

/// All contacts in the order of the bodies' numbers. Only the first ones can move.
fn meet(bodies: &[Body], loose: usize) -> Vec<Contact> {
    let mut reach = Vec::new();
    for body in bodies {
        reach.push(body.reach());
    }
    let mut contacts = Vec::new();
    for a in 0..loose {
        for b in a + 1..bodies.len() {
            let (way, space) = (bodies[a].at.sub(bodies[b].at), reach[a].add(reach[b]));
            if magnitude(way.x) > space.x || magnitude(way.z) > space.z || (bodies[a].asleep && bodies[b].asleep) {
                continue;
            }
            if let Some(contact) = collide(bodies, a, b) {
                contacts.push(contact);
            }
        }
    }
    contacts
}

// How they move on.

/// An impulse on the second body of a contact, and its opposite on the first one.
fn press(bodies: &mut [Body], contact: &Contact, at: Vec2, impulse: Vec2) {
    for (number, impulse) in [(contact.a, impulse.scale(-1.0)), (contact.b, impulse)] {
        let body = &mut bodies[number];
        if body.moves() {
            body.speed = body.speed.add(impulse.scale(body.ease));
            body.spin += at.sub(body.at).cross(impulse) * body.twist;
        }
    }
}

/// How fast a point of the second body moves away from the first one.
fn parting(bodies: &[Body], contact: &Contact, at: Vec2) -> Vec2 {
    bodies[contact.b].velocity(at).sub(bodies[contact.a].velocity(at))
}

/// Wakes a sleeper whom somebody pushes.
fn rouse(bodies: &mut [Body], contact: &Contact) {
    let (a, b) = (&bodies[contact.a], &bodies[contact.b]);
    if a.asleep == b.asleep {
        return;
    }
    let (awake, sleeper, side) = if a.asleep { (b, a, -1.0) } else { (a, b, 1.0) };
    // A slow push of a heavy body can wake a lighter one.
    let leans = awake.speed.dot(contact.normal) * side;
    if awake.speed.length() + magnitude(awake.spin) > 0.35 || (leans > 0.02 && sleeper.ease > awake.ease * 3.0) {
        bodies[contact.a].wake();
        bodies[contact.b].wake();
    }
}

/// What an impulse of 1 at a point along a direction changes the speed there by, for one body.
fn answer(body: &Body, at: Vec2, along: Vec2) -> (f64, f64) {
    if body.asleep {
        return (0.0, 0.0);
    }
    let lever = at.sub(body.at).cross(along);
    (body.ease, body.twist * (lever * lever))
}

fn resistance(a: &Body, b: &Body, at: Vec2, along: Vec2) -> f64 {
    let (one, other) = (answer(a, at, along), answer(b, at, along));
    let sum = one.0 + other.0 + one.1 + other.1;
    if sum > 0.0 { 1.0 / sum } else { 0.0 }
}

/// Prepares a contact for the solver, with the impulses that it had in the last step.
fn prepare(bodies: &[Body], contact: &mut Contact, touches: &[Touch], dt: f64) {
    let (a, b, normal) = (&bodies[contact.a], &bodies[contact.b], contact.normal);
    let before = recall(touches, pair(a, b));
    for i in 0..contact.count {
        let at = contact.points[i].at;
        let approach = parting(bodies, contact, at).dot(normal);
        let point = &mut contact.points[i];
        point.mass = resistance(a, b, at, normal);
        point.drag = resistance(a, b, at, normal.left());
        point.approach = approach;
        point.parting = CORRECTION / dt * high(0.0, point.overlap - SLOP);
        if let Some(touch) = before {
            if normal.dot(touch.normal) > 0.95 {
                point.push = touch.impulses[i].x;
                point.rub = touch.impulses[i].z;
            }
        }
    }
}

/// Changes the impulses at a contact until the bodies part or rub as they should. They can only push each
/// other away, and the friction depends on that.
fn solve(bodies: &mut [Body], contact: &mut Contact) {
    let (a, b) = (&bodies[contact.a], &bodies[contact.b]);
    let (friction, bounce) = ((a.friction * b.friction).sqrt(), high(a.bounce, b.bounce));
    let (normal, along) = (contact.normal, contact.normal.left());
    for i in 0..contact.count {
        let mut point = contact.points[i];
        let speed = parting(bodies, contact, point.at).dot(normal);
        let rebound = if point.approach < -BOUNCE_SPEED { -bounce * point.approach } else { 0.0 };
        let push = high(0.0, point.push - (speed - high(rebound, point.parting)) * point.mass);
        press(bodies, contact, point.at, normal.scale(push - point.push));
        point.push = push;
        let speed = parting(bodies, contact, point.at).dot(along);
        let rub = between(point.rub - speed * point.drag, -friction * push, friction * push);
        press(bodies, contact, point.at, along.scale(rub - point.rub));
        point.rub = rub;
        contact.points[i] = point;
    }
}

fn remember(bodies: &[Body], contacts: &[Contact]) -> Vec<Touch> {
    let mut touches = Vec::new();
    for contact in contacts {
        let mut impulses = [vec2(0.0, 0.0); 2];
        for i in 0..contact.count {
            impulses[i] = vec2(contact.points[i].push, contact.points[i].rub);
        }
        let ids = pair(&bodies[contact.a], &bodies[contact.b]);
        touches.push(Touch { ids, normal: contact.normal, impulses });
    }
    touches
}

/// Moves a body, and lets it sleep when it has rested long enough.
fn drift(body: &mut Body, dt: f64) {
    if !body.moves() {
        return;
    }
    body.at = body.at.add(body.speed.scale(dt));
    let angle = body.angle + body.spin * dt;
    body.angle = if angle > 0.5 * TAU {
        angle - TAU
    } else if angle < -0.5 * TAU {
        angle + TAU
    } else {
        angle
    };
    if body.speed.length() >= SLOW || magnitude(body.spin) >= STEADY {
        body.rested = 0.0;
        return;
    }
    body.rested += dt;
    if body.rested > REST {
        body.asleep = true;
        body.speed = vec2(0.0, 0.0);
        body.spin = 0.0;
    }
}

/// Moves the bodies on by some seconds. They are in the order of their numbers, and only the first ones can
/// move. Takes the touches of the step before and returns those of this one.
pub fn step(bodies: &mut [Body], loose: usize, touches: &[Touch], dt: f64) -> Vec<Touch> {
    let mut contacts = meet(bodies, loose);
    for i in 0..contacts.len() {
        rouse(bodies, &contacts[i]);
        prepare(bodies, &mut contacts[i], touches, dt);
    }
    for contact in &contacts {
        for i in 0..contact.count {
            let point = &contact.points[i];
            let impulse = contact.normal.scale(point.push).add(contact.normal.left().scale(point.rub));
            press(bodies, contact, point.at, impulse);
        }
    }
    for _ in 0..ROUNDS {
        for i in 0..contacts.len() {
            solve(bodies, &mut contacts[i]);
        }
    }
    let touches = remember(bodies, &contacts);
    for i in 0..loose {
        drift(&mut bodies[i], dt);
    }
    touches
}
