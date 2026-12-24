//! Works for the game in a process of its own. It generates campaigns, builds their levels and plays the
//! games there by their rules. Each request gets one reply.

mod architecture;
mod arms;
mod authored;
mod battle;
mod blasts;
mod bot;
mod breach;
mod breeds;
mod canvas;
mod capsule;
mod cells;
mod challenge;
mod chamber;
mod conduct;
mod contact;
mod contest;
mod crawler;
mod doors;
mod enemies;
mod entrances;
mod exchange;
mod exhibits;
mod facade;
mod fit;
mod furniture;
mod geometry;
mod graph;
mod gunfire;
mod halls;
mod haul;
mod hazards;
mod intake;
mod interior;
mod kit;
mod laboratory;
mod landmarks;
mod level;
mod levels;
mod loose;
mod machines;
mod missions;
mod model;
mod navigation;
mod pictures;
mod place;
mod play;
mod pod;
mod populate;
mod random;
mod raster;
mod reinforce;
mod rift;
mod rivals;
mod room;
mod saved;
mod scene;
mod session;
mod shell;
mod stairwell;
mod storeys;
mod strife;
mod supplies;
mod survey;
mod tactics;
mod walker;
mod wave;
mod wire;
mod works;
mod wounds;

use exchange::Request;
use geometry::Obstacle;
use model::{Step, World};
use place::{Parts, Place};
use populate::Garrison;
use random::Random;
use scene::Order;
use session::Session;
use std::io::{self, Read, Write};
use wire::{Message, Query, Reader, Stroll};

const LARGEST_REQUEST: usize = 1 << 28;
/// The centimetres of free space that a bot needs, and that even the slimmest enemy does.
const BOT: u8 = 32;
const HUNTER: u8 = 42;

fn generate(seed: u32) -> Step<World> {
    let mut random = Random::new(seed);
    let mut world = World::new();
    let mut garrison = Garrison::new();
    let mut second = model::FIRST_ROOMS;
    let mut min_z = f32::MIN;
    for stage in 0..model::LEVELS {
        let plan = level::plan(&mut world, &mut random, stage, second, min_z)?;
        min_z = level::southern_edge(&world, &plan, min_z);
        let count = levels::numbers(stage).len();
        garrison.muster(&world, &mut random, &plan, count)?;
        supplies::stock(&mut world, &mut random, &plan)?;
        world.doors.extend_from_slice(&plan.links);
        second += count;
    }
    if world.doors.len() != model::DOORS {
        return Err("Campaign door count mismatch");
    }
    world.spawns = garrison.finish();
    reinforce::reinforce(&mut world, seed)?;
    Ok(world)
}

/// Builds a level and keeps what is needed to play there.
fn build(order: Order) -> Step<(Vec<u8>, Place)> {
    let world = generate(order.seed)?;
    let scene = scene::build(&world, &order)?;
    let reply = wire::write_scene(&scene);
    let space = if order.arena.is_some() { BOT } else { HUNTER };
    let place = Place::new(Parts { id: order.place, seed: order.seed, world, scene, breeds: order.breeds, space });
    Ok((reply, place))
}

/// Everything that the worker keeps for the game.
struct Keep {
    places: Vec<Place>,
    sessions: Vec<Session>,
}

impl Keep {
    fn place(&self, id: u32) -> Step<usize> {
        for i in 0..self.places.len() {
            if self.places[i].id == id {
                return Ok(i);
            }
        }
        Err("A level that the worker doesn't have")
    }

    fn session(&self, id: u32) -> Step<usize> {
        for i in 0..self.sessions.len() {
            if self.sessions[i].id == id {
                return Ok(i);
            }
        }
        Err("A game that the worker doesn't have")
    }

    fn forget(&mut self, id: u32) -> Step<Vec<u8>> {
        if let Ok(at) = self.place(id) {
            self.places.remove(at);
        } else {
            let at = self.session(id)?;
            self.sessions.remove(at);
        }
        Ok(wire::write_done())
    }

    /// Begins a game, or the next campaign of a challenge.
    fn begin(&mut self, id: u32, place: usize) {
        let mut new = Session::new(id, &self.places[place]);
        if let Ok(at) = self.session(id) {
            new.run = self.sessions[at].run.take();
            self.sessions[at] = new;
        } else {
            self.sessions.push(new);
        }
    }

    fn play(&mut self, it: Request) -> Step<Vec<u8>> {
        let place = self.place(it.place)?;
        if it.fresh {
            self.begin(it.session, place);
        }
        let session = self.session(it.session)?;
        if !self.sessions[session].fits(&self.places[place]) {
            return Err("A game that takes place on another level");
        }
        exchange::carry_out(&mut self.places[place], &mut self.sessions[session], it)
    }

    fn save(&self, session: u32, place: u32) -> Step<Vec<u8>> {
        let (session, place) = (self.session(session)?, self.place(place)?);
        saved::write(&self.sessions[session], &self.places[place])
    }

    fn load(&mut self, session: u32, place: u32, mut from: Reader<'_>) -> Step<Vec<u8>> {
        let place = self.place(place)?;
        self.sessions.push(saved::read(&mut from, session, &self.places[place])?);
        Ok(wire::write_done())
    }

    fn walk(&self, it: Stroll) -> Step<Vec<u8>> {
        let place = self.place(it.place)?;
        let mut walker = it.walker;
        walker.walk(&self.places[place], it.wish, it.dt);
        Ok(wire::write_stroll(&walker))
    }

    fn route(&mut self, it: Query) -> Step<Vec<u8>> {
        let place = self.place(it.place)?;
        Ok(wire::write_way(&self.places[place].navigator.route(it.from, it.to, it.radius)))
    }

    fn survey(&self, place: u32) -> Step<Vec<u8>> {
        let place = self.place(place)?;
        Ok(wire::write_grid(&self.places[place].navigator.grid))
    }

    /// Notes the bounds of the fish on a level.
    fn describe(&mut self, place: u32, fish: Vec<Obstacle>) -> Step<Vec<u8>> {
        let place = self.place(place)?;
        self.places[place].fish = fish;
        Ok(wire::write_done())
    }

    fn minds(&self, session: u32) -> Step<Vec<u8>> {
        let session = self.session(session)?;
        exchange::write_minds(&self.sessions[session])
    }

    fn serve(&mut self, body: &[u8]) -> Step<Vec<u8>> {
        match wire::read_message(body)? {
            Message::Campaign(seed) => Ok(wire::write_world(&generate(seed)?)),
            Message::Forget(id) => self.forget(id),
            Message::Route(it) => self.route(it),
            Message::Build(order) => {
                let (reply, place) = build(order)?;
                self.places.push(place);
                Ok(reply)
            }
            Message::Play(it) => self.play(it),
            Message::Save(session, place) => self.save(session, place),
            Message::Load(session, place, from) => self.load(session, place, from),
            Message::Walk(it) => self.walk(it),
            Message::Fish(place, fish) => self.describe(place, fish),
            Message::Survey(place) => self.survey(place),
            Message::Minds(session) => self.minds(session),
        }
    }
}

fn main() {
    let mut input = io::stdin();
    let mut output = io::stdout();
    let mut keep = Keep { places: Vec::new(), sessions: Vec::new() };
    let mut header = [0u8; 4];
    while input.read_exact(&mut header).is_ok() {
        let length = u32::from_le_bytes(header) as usize;
        if length > LARGEST_REQUEST {
            break;
        }
        let mut body = vec![0u8; length];
        if input.read_exact(&mut body).is_err() {
            break;
        }
        let reply = match keep.serve(&body) {
            Ok(reply) => reply,
            Err(why) => wire::write_error(why),
        };
        let size = (reply.len() as u32).to_le_bytes();
        if output.write_all(&size).is_err() || output.write_all(&reply).is_err() || output.flush().is_err() {
            break;
        }
    }
}
