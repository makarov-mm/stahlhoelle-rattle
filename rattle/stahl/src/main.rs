//! Works for the game in a process of its own. It generates campaigns, builds their levels, finds ways
//! across them and decides what the enemies or bots there do. Each request gets one reply.

mod architecture;
mod arms;
mod authored;
mod battle;
mod bot;
mod bout;
mod breeds;
mod canvas;
mod capsule;
mod cells;
mod chamber;
mod conduct;
mod contest;
mod crawler;
mod dispatch;
mod doors;
mod enemies;
mod entrances;
mod exhibits;
mod facade;
mod fit;
mod furniture;
mod geometry;
mod graph;
mod halls;
mod intake;
mod interior;
mod kit;
mod laboratory;
mod landmarks;
mod level;
mod levels;
mod model;
mod navigation;
mod pictures;
mod place;
mod pod;
mod populate;
mod random;
mod raster;
mod reinforce;
mod rift;
mod rivals;
mod room;
mod scene;
mod shell;
mod stairwell;
mod storeys;
mod supplies;
mod survey;
mod tactics;
mod wave;
mod wire;
mod works;
mod wounds;

use model::{Step, World};
use navigation::Navigator;
use place::{Parts, Place};
use populate::Garrison;
use random::Random;
use scene::Order;
use std::io::{self, Read, Write};
use wire::Message;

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

/// Builds a level and keeps what is needed to fight there.
fn build(order: Order) -> Step<(Vec<u8>, Place)> {
    let world = generate(order.seed)?;
    let built = scene::build(&world, &order)?;
    let space = if order.arena.is_some() { BOT } else { HUNTER };
    let reply = wire::write_scene(&built);
    let place = Place::new(Parts {
        id: order.place,
        seed: order.seed,
        sectors: world.sectors,
        open: built.open,
        doors: world.doors,
        panels: built.canvas.panels,
        obstacles: built.canvas.obstacles,
        decks: built.canvas.decks,
        solids: built.solids,
        navigator: Navigator::new(built.grid, space),
        spawns: built.spawns,
        pickups: built.pickups,
        pools: built.canvas.pools,
        pump: built.canvas.pump,
        breeds: order.breeds,
    });
    Ok((reply, place))
}

fn find(places: &[Place], id: u32) -> Step<usize> {
    for i in 0..places.len() {
        if places[i].id == id {
            return Ok(i);
        }
    }
    Err("A level that the worker doesn't have")
}

fn serve(body: &[u8], places: &mut Vec<Place>) -> Step<Vec<u8>> {
    match wire::read_message(body)? {
        Message::Campaign(seed) => Ok(wire::write_world(&generate(seed)?)),
        Message::Forget(id) => {
            let at = find(places, id)?;
            places.remove(at);
            Ok(wire::write_done())
        }
        Message::Build(order) => {
            let (reply, place) = build(order)?;
            places.push(place);
            Ok(reply)
        }
        Message::Route(query) => {
            let at = find(places, query.place)?;
            Ok(wire::write_way(&places[at].navigator.route(query.from, query.to, query.radius)))
        }
        Message::Dispatch(it) => {
            let at = find(places, it.place)?;
            dispatch::carry_out(&mut places[at], it)
        }
        Message::Bout(it) => {
            let at = find(places, it.place)?;
            bout::carry_out(&mut places[at], it)
        }
        Message::Survey(id) => {
            let at = find(places, id)?;
            Ok(wire::write_grid(&places[at].navigator.grid))
        }
    }
}

fn main() {
    let mut input = io::stdin();
    let mut output = io::stdout();
    let mut places = Vec::new();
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
        let reply = match serve(&body, &mut places) {
            Ok(reply) => reply,
            Err(why) => wire::write_error(why),
        };
        let size = (reply.len() as u32).to_le_bytes();
        if output.write_all(&size).is_err() || output.write_all(&reply).is_err() || output.flush().is_err() {
            break;
        }
    }
}
