# Rattle worker

`stahl_plan` is a [Rattle](https://github.com/anthropics/rattle) process in WSL 2 that builds the levels and runs the game in them. It covers:

- **Campaigns**: rooms, merged halls, doors, locks, keys, enemies and supplies.
- **Levels**: everything that stands in the rooms and between them, such as walls, doors, furniture, machines, lifts, portals, exhibits and lamps. The worker sends a list of parts, and the game's `Builder` makes meshes and obstacles of them.
- **Places** among all that for enemies, supplies, loose crates and pictures, and the rooms and supplies of a deathmatch.
- **Navigation grids**, which tell where somebody can stand, and the ways across them. The worker builds one with each level.
- **The player**: how he walks, jumps, climbs and wades, what his weapons hit, what hurts him, and what he picks up.
- **Loose things and machines**: crates and barrels with their physics, explosions, doors, lifts, spiked rotors, incubators, the foundry's casting floor and the reservoir's pump.
- **Enemies**: what they notice, where they go, how they attack and how they react to shots, with their bolts and grenades and the mutants from the incubators.
- **Challenges**: waves, bosses and the shop, the floors and perks of an expedition, the places of a mission, the daily rules, the deadlines and the score.
- **Deathmatches**: where fighters appear, what the bots see and hear, where they go, how they aim, shoot and take cover, who picks up which supplies, the infection, the standings and the clock.
- **The mission and saved games**: keys, guards and portals, and whatever else a saved game needs to go on in the same way.

The game sends one request in each of its 120 ticks a second, and another one for a shot. It tells what the player does and gets back everything that has changed: where everybody and everything is, what can be heard, and what the effects and messages have to show. It never waits for a long search for a way, which goes on in the next ticks.

The game adds the models, the characters, the pixels of the pictures and the texts of the desks' screens. Rendering, sound, effects such as blood and smoke, and the menus are C++ too. Rattle targets only x86-64 Linux, so the Windows game itself can't be ported.

The game starts the worker once per session. A missing worker, a refused request or a timeout ends the game with an error, also during play.

## Build

These commands assume WSL 2 with Ubuntu-24.04, Python 3 and a bootstrapped Rattle checkout with Bazel in the WSL path. The tested checkout was `3237c1496bb7` at `~/rattle/rattle`. Set `RATTLE_ROOT` inside WSL to use another checkout.

Run from the repository root in PowerShell.

```powershell
wsl.exe -d Ubuntu-24.04 --exec bash rattle/build.sh
wsl.exe -d Ubuntu-24.04 --exec python3 rattle/test_campaign.py
```

The build exposes this directory to Bazel through its package path, checks the executable against the compiler verdict and installs `stahl_plan` next to the game in `bin/Release`, with Rattle's licence and notices. For a game in another directory, name it: `bash rattle/build.sh bin/Debug`.

## Check

`test_campaign.py` runs without the game. It compares 200 campaigns, 11 levels, two scripted fights, two runs through a level, all challenges on two levels and two matches with digests, recomputes the key's room with Floyd–Warshall and compares routes across a level with Dijkstra's algorithm. In two campaigns, it surveys parts of the navigation grid again and checks that the patrols stand on solid ground, that the shells are enough for all enemies and that nothing but the loaded geometry depends on the level.

In the fights, it checks that nobody walks through the furniture, that waves come up around the player and that a guard follows him upstairs. In the runs, the player finds the key and gets to the portal. He never ends up in a wall, in the air or under a lift on which he jumps, and a game that is saved and loaded on the way goes on exactly as before. In the challenges, he fights off waves and bosses, takes what he is offered, goes to all places of a mission and back, and gets down to the next campaign of an expedition. In the matches, he hunts the bots, and the test checks how they move, when they come back and who scores. It also sends malformed requests and damaged saved games. The [game's checks](../README.md#checking-a-build) play through the campaign and a deathmatch with the worker, and they print how long a tick takes.

The digests come from builds that gave the same results as the C++ code that the worker has replaced. The [original game](https://github.com/makarov-mm/stahlhoelle) still has it all in C++. For the comparison, the old code used the worker's random draws, since each C++ library has other ones, and did a few steps in the worker's order. Since the enemies and bots were compared, long searches for ways take several ticks, nobody gets stuck on stairs or falls through a rising lift any longer, enemies resist repeated hits, and a wave also comes up if the player is in the middle of a jump.

After a change to the campaigns or rooms, replace the digests and raise `kVersion` in [Checkpoint.cpp](../src/storage/Checkpoint.cpp). A saved game stores only the seed, so it would load into other rooms. Raise it also with every change to [saved.rs](stahl/src/saved.rs). After a change to the rules of the game, replace only the digests of the fights, runs, challenges and matches.

## Code

| File in `stahl/src` | Contents |
|---|---|
| `main.rs`, `wire.rs`, `model.rs` | The worker, its messages and the data |
| `level.rs`, `levels.rs`, `storeys.rs`, `cells.rs`, `halls.rs` | The floor plan, and what stays the same in every campaign |
| `graph.rs` | Connections, locks and the key |
| `populate.rs`, `supplies.rs`, `reinforce.rs` | Enemies and pickups |
| `random.rs` | The random draws |
| `scene.rs`, `canvas.rs` | The building of a level, and the list of its parts |
| `geometry.rs`, `room.rs` | Vectors, rooms and walls |
| `shell.rs`, `doors.rs`, `stairwell.rs`, `rift.rs` | Walls with doorways, doors, stairwells and portals |
| `chamber.rs`, `interior.rs` | What a room's use calls for, and free places for furniture |
| `kit.rs`, `furniture.rs`, `authored.rs`, `pod.rs` | Common equipment, furniture and incubators |
| `architecture.rs`, `facade.rs` | Vaults, sloping walls and cornices, then reliefs, beams and insets |
| `intake.rs`, `laboratory.rs`, `entrances.rs`, `exhibits.rs` | The first room of each level |
| `works.rs` | The foundry's casting floor and the reservoir's pump halls |
| `fit.rs`, `pictures.rs` | Places for enemies, supplies, loose things and pictures |
| `survey.rs`, `navigation.rs`, `landmarks.rs` | Navigation grids and routes |
| `place.rs`, `raster.rs` | A built level for a game: rooms, obstacles, rays, floors and sounds |
| `session.rs`, `play.rs`, `strife.rs` | The state of a game, and what a tick does to it |
| `exchange.rs`, `saved.rs` | The messages about a game, and saved games |
| `walker.rs`, `arms.rs` | The player's body, and what he and the bots carry |
| `gunfire.rs`, `blasts.rs` | Shots, rockets, grenades and explosions |
| `loose.rs`, `contact.rs` | Crates and barrels, and the rigid bodies that push each other |
| `machines.rs`, `breach.rs`, `haul.rs` | Doors, lifts, rotors and other machines, incubators, and what the player picks up |
| `breeds.rs`, `enemies.rs` | Kinds of enemies, and their state |
| `battle.rs`, `conduct.rs`, `wounds.rs` | A tick of the enemies, their steps and attacks, and what shots do to them |
| `crawler.rs`, `capsule.rs`, `wave.rs` | Climbing mutants, those that break out of incubators, and waves |
| `challenge.rs`, `missions.rs`, `hazards.rs` | The rules of the challenges, what the player can use in them, and what they put around him |
| `contest.rs`, `rivals.rs` | The rules of a deathmatch, and the state of its fighters |
| `bot.rs`, `tactics.rs` | What a bot does in a tick, and where it wants to go |

These files use Rattle's Rust dialect, so rustc also accepts them once the contracts are stripped from `rules/src/lib.rt`.

## What is proved

The verdict covers memory safety of the whole worker. A bad index or an integer overflow ends the process, and the game then reports an error.

[The verified rules](stahl/rules/src/lib.rt) have functional contracts. They use 255 for an unreachable room.

- `valid_room` accepts a room exactly when it is reachable with all doors open and its accessibility before the key agrees with its sealed status.
- `score` accepts exactly the pairs of distances from 1 through 254. Its result is between 1 and 25,654 and equals `100 * min(start, guard) + start`.

The contracts assume that the caller supplied the correct distances and room roles. Everything else rests on the checks above.

## Wire format

A message is a 32-bit length in bytes and that many bytes. Numbers are little-endian 32-bit words, with floats as their IEEE 754 bits. Only a grid also has lists of single bytes. A request starts with the protocol version and its kind:

| Kind | Contents | Reply |
|---|---|---|
| 1 | The seed | The campaign |
| 2 | The number of a built level or of a game that nobody needs any longer | Nothing |
| 3 | A built level's number, both ends of a route and the walker's radius, for the checks | The points of the route, or none |
| 4 | The seed, the loaded level, the level of a deathmatch, a number for what is built, the player's arrival on each level, and the key frames, health and sizes of the enemies | The parts of all levels, the obstacles that ring like metal, the rooms of the deathmatch, and the places of pictures, loose things, supplies and patrols |
| 5 | The numbers of a game and of its built level, what the player has and suffers, the difficulty, and what happens: a tick with the player's step, a shot, the start of a challenge or match, something that he uses or chooses in a challenge, or nothing | The same about the player, what has happened to him, how the challenge stands, what can be seen and heard for a moment, and everybody and everything that has moved |
| 6 | The numbers of a game and of its built level | What a saved game has to keep of it |
| 7 | A number for the game, that of its built level, and what has been kept | Nothing |
| 8 | A built level's number, and a step of somebody who only walks about there, for the checks | Where he is after that |
| 9 | A built level's number, and the bounds of its fish in each of their pictures | Nothing |
| 10 | A built level's number, for the checks | Its navigation grid |
| 11 | The number of a deathmatch, for the checks | What its bots have in mind |

The worker keeps what it has built, and each game, until the game no longer needs it. A reply starts with 0, or with 1 and an error text. A part is the number of its kind, followed by what the game needs to build it. Parts that can only be seen are left out for levels that aren't loaded. [canvas.rs](stahl/src/canvas.rs) and [ScenePlan.cpp](../src/levels/ScenePlan.cpp) list the kinds. [wire.rs](stahl/src/wire.rs) and [Campaign.cpp](../src/levels/Campaign.cpp) define the fields of a campaign. [exchange.rs](stahl/src/exchange.rs), [Station.cpp](../src/game/Station.cpp), [Challenge.cpp](../src/game/Challenge.cpp) and [Deathmatch.cpp](../src/game/Deathmatch.cpp) define those of a game, and `saved.rs` and `Checkpoint.cpp` those of a saved one. When the fields or the replies change, raise the protocol version in [RattleLink.h](../src/platform/RattleLink.h), `wire.rs` and `test_campaign.py`. The game then refuses an outdated worker. [RattleWorker.cpp](../src/platform/windows/RattleWorker.cpp) starts the process and moves the bytes.
