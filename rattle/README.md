# Rattle worker

The game leaves part of its work to `stahl_plan`, a [Rattle](https://github.com/anthropics/rattle) process in WSL 2:

- **Campaigns**: rooms, merged halls, doors, locks, keys, enemies and supplies.
- **Levels**: everything that stands in the rooms and between them, such as walls, doors, furniture, machines, lifts, portals, exhibits and lamps. The worker sends a list of parts, and the game's `Builder` makes meshes and obstacles of them.
- **Places** among all that for enemies, supplies, loose crates and pictures, and the rooms and supplies of a deathmatch.
- **Navigation grids**, which tell where somebody can stand, and the ways across them. The worker builds one with each level.
- **Enemies**: what they notice, where they go, how they attack and how they react to shots, with their bolts and grenades, the mutants from the incubators and the waves of the challenges. In each tick, the game tells what has happened and gets back the new state of the level's enemies.
- **Deathmatches**: where fighters appear, what the bots see and hear, where they go, how they aim, shoot and take cover, who picks up which supplies, the infection, the standings and the clock. The game moves the player, finds out what the shots hit, and shows the match.

The game never waits for a long search for a way, which goes on in the next ticks.

The game adds the models, the characters, the pixels of the pictures and the texts of the desks' screens, and it moves the parts that can move. The player, the weapons, physics, rendering and sound are C++ too. Rattle targets only x86-64 Linux, so the Windows game itself can't be ported.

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

`test_campaign.py` runs without the game. It compares 200 campaigns, 11 levels, two scripted fights and two matches with digests, recomputes the key's room with Floyd–Warshall and compares routes across a level with Dijkstra's algorithm. In two campaigns, it surveys parts of the navigation grid again and checks that the patrols stand on solid ground and that nothing but the loaded geometry depends on the level. In the fights, it checks that nobody walks through the furniture, that waves come up around the player and that a guard follows him upstairs. In the matches, it takes the part of the game and lets the player hunt the bots. It checks how they move, when they come back and who scores. It also sends malformed requests. The [game's checks](../README.md#checking-a-build) play through the campaign and a deathmatch with the worker, and they print how long it takes for a tick.

The digests come from builds that gave the same results as the C++ code that the worker has replaced. The generator's code is in the history up to commit `3c55f28`, that of the rooms and enemies up to `ee73dcc`, and that of the bots up to `e037365`. For the comparison, the old waves and bots used the worker's random draws, since each C++ library has other ones, and a bot's shot hit after all of them had moved, as it does now. After the comparisons, long searches for ways were spread over several ticks, and nobody gets stuck on stairs any longer. So the digests of the fights and matches are newer ones.

After a change to the campaigns or rooms, replace the digests and raise `kVersion` in [Checkpoint.cpp](../src/storage/Checkpoint.cpp). A saved game stores only the seed, so it would load into other rooms. After a change to what the enemies or bots do, replace only the digest of the fights or matches.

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
| `place.rs`, `raster.rs` | A built level for a fight: rooms, obstacles, rays, floors and sounds |
| `breeds.rs`, `enemies.rs`, `dispatch.rs` | Kinds of enemies, their state and the messages about them |
| `battle.rs`, `conduct.rs`, `wounds.rs` | A tick of the enemies, their steps and attacks, and what shots do to them |
| `crawler.rs`, `capsule.rs`, `wave.rs` | Climbing mutants, incubators that break, and waves |
| `arms.rs`, `rivals.rs`, `bout.rs` | What the fighters of a deathmatch carry, their state and the messages about them |
| `contest.rs`, `bot.rs`, `tactics.rs` | The rules of a match, what a bot does in a tick, and where it wants to go |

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
| 2 | The number of a built level that the game no longer needs | Nothing |
| 3 | A built level's number, both ends of a route and the walker's radius, for the checks | The points of the route, or none |
| 4 | The seed, the loaded level, the level of a deathmatch, a number for what is built, the player's arrival on each level, and the key frames, health and sizes of the enemies | The parts of all levels, the obstacles that ring like metal, the rooms of the deathmatch, and the places of pictures, loose things, supplies and patrols |
| 5 | What happens to the enemies of a level, a built level's number, where its doors and machines are, the difficulty, and the state of the enemies if it isn't that of the last reply | What the enemies have done, their new state, and how they and their shots are drawn |
| 6 | What happens in a deathmatch, a built level's number, and where its doors and machines are | What the player suffers and picks up, the steps and shots of the bots, who has fallen, the standings, and how bots, bodies and supplies are drawn |
| 7 | A built level's number, for the checks | Its navigation grid |

The worker keeps what it has built until the game no longer needs it. A reply starts with 0, or with 1 and an error text. A part is the number of its kind, followed by what the game needs to build it. Parts that can only be seen are left out for levels that aren't loaded. [canvas.rs](stahl/src/canvas.rs) and [ScenePlan.cpp](../src/levels/ScenePlan.cpp) list the kinds. Together with [Campaign.cpp](../src/levels/Campaign.cpp), [Twin.cpp](../src/world/Twin.cpp), [Garrison.cpp](../src/game/ai/Garrison.cpp), [Deathmatch.cpp](../src/game/Deathmatch.cpp), [wire.rs](stahl/src/wire.rs), [dispatch.rs](stahl/src/dispatch.rs) and [bout.rs](stahl/src/bout.rs), they define the fields. When the fields or the replies change, raise the protocol version in [RattleLink.h](../src/platform/RattleLink.h), `wire.rs` and `test_campaign.py`. The game then refuses an outdated worker. [RattleWorker.cpp](../src/platform/windows/RattleWorker.cpp) starts the process and moves the bytes.
