# Stahlhölle — Rattle port

[![Code licence MIT](https://img.shields.io/badge/code-MIT-blue)](LICENSE)
[![Asset licences](docs/asset-licences.svg)](docs/rights.md)
[![Rattle](https://img.shields.io/badge/Rattle-573D87)](https://github.com/anthropics/rattle)
![C++](https://img.shields.io/badge/C%2B%2B-00599C?logo=cplusplus&logoColor=white)
![Windows with Vulkan](https://img.shields.io/badge/Windows-Vulkan-AC162C?logo=vulkan&logoColor=white)

This port moves campaign generation, level construction and the whole simulation from the [original C++ game](https://github.com/makarov-mm/stahlhoelle) to [Rattle](https://github.com/anthropics/rattle): the player's movement, weapons, physics, enemies, items, the mission and the Deathmatch bots. Rendering, audio, effects, menus and the rules of the challenges remain in C++. The port requires WSL 2.

Stahlhölle is a first-person shooter with real-time ray tracing on Windows. Fight through nine procedurally generated levels, find each key and defeat the guards sealing the next portal.

**[⬇ Download the latest release of the original C++ game (Windows x64, ZIP)](https://github.com/makarov-mm/stahlhoelle-public/releases/latest/download/Stahlhoelle-Windows-x64.zip)** · [Release notes](https://github.com/makarov-mm/stahlhoelle-public/releases/latest)

*Screenshots from the original C++ game.*

![The turbine and flooded walkway in Intake](https://raw.githubusercontent.com/makarov-mm/stahlhoelle-public/main/screenshots/intake.png)

| Incubation lab | Glacier |
| --- | --- |
| ![Two specimens suspended in illuminated tanks](https://raw.githubusercontent.com/makarov-mm/stahlhoelle-public/main/screenshots/incubation.png) | ![Ice formations around the landing in Glacier](https://raw.githubusercontent.com/makarov-mm/stahlhoelle-public/main/screenshots/glacier.png) |
| **Inferno** | **Citadel** |
| ![The entrance to Inferno beneath a stone arch](https://raw.githubusercontent.com/makarov-mm/stahlhoelle-public/main/screenshots/inferno.png) | ![Citadel gameplay with the map and current objective visible](https://raw.githubusercontent.com/makarov-mm/stahlhoelle-public/main/screenshots/citadel.png) |

[![GitHub Sponsors](https://img.shields.io/github/sponsors/makarov-mm?style=flat&logo=github)](https://github.com/sponsors/makarov-mm)
[![LinkedIn](https://img.shields.io/badge/LinkedIn-0A66C2?logo=linkedin&logoColor=white)](https://www.linkedin.com/in/makarov-mm/)
[![Threads](https://img.shields.io/badge/Threads-000000?logo=threads&logoColor=white)](https://www.threads.net/@m.m.makarov)
[![Instagram](https://img.shields.io/badge/Instagram-E4405F?logo=instagram&logoColor=white)](https://www.instagram.com/m.m.makarov/)

## Campaign

Choose Easy, Normal, Hard or Hell. The campaign spans 335 rooms and 1,020 enemies. Your equipment carries over between levels. If a portal guard follows you out of the hall, the portal stays sealed until you defeat that guard.

Each run starts at familiar entrances but changes the routes between them. Switchback stairs connect four floors, from −1 to 2. Each level has six or seven independent loops. The generator merges groups of two to five neighbouring plots into halls with bends, branches and open sightlines. Each plot keeps its patrol and themed installation, while the hall appears as one room on the 3D map. The key is placed on the accessible side of the guard hall.

## Building and running

Build both the Windows game and the [Rattle worker](rattle/README.md#build). The game starts the worker in WSL 2 and needs it throughout the session.

### Game

Install Visual Studio 2026 with Desktop development with C++, the v145 toolset and the Windows SDK. Install the Vulkan SDK and set `VULKAN_SDK` to its root. The project selects the latest C++ language mode supported by the installed compiler.

Open `Stahlhoelle.slnx` and select **Release | x64**, or run this in Developer PowerShell for VS. An ordinary PowerShell doesn't find `msbuild`:

```powershell
msbuild .\Stahlhoelle.slnx /m /p:Configuration=Release /p:Platform=x64
```

The build compiles and validates nine SPIR-V shaders and copies the assets.

### Worker

Set up WSL 2 and Rattle as [rattle/README.md](rattle/README.md#build) describes. Then build the worker, which goes to `bin/Release` beside the game:

```powershell
wsl.exe -d Ubuntu-24.04 --exec bash rattle/build.sh
.\bin\Release\Stahlhoelle.exe
```

Playing requires Windows x64, WSL 2 with a distribution named Ubuntu-24.04 and a Vulkan 1.1+ GPU. GPUs without hardware ray tracing (or with a failing RT driver) automatically use the software BVH compute ray tracer. Use the [release check](#release-check) to package a verified set of files including the asset licences.

### CMake

CMake 3.26 or newer builds the same game in a directory of its own. The game's checks need the worker there too.

```powershell
cmake -S . -B build -A x64
cmake --build build --config Release
wsl.exe -d Ubuntu-24.04 --exec bash rattle/build.sh build/bin/Release
ctest --test-dir build -C Release --output-on-failure
```

CTest runs the campaign and deathmatch checks, which need no window or GPU. When Python 3.9+ is available, it also checks the deployed asset inventory. The [CI workflow](.github/workflows/build.yml) builds Release on pushes, pull requests and manual dispatch. It checks only the assets, since it has no worker.

## Playing

| Control | Action |
| --- | --- |
| WASD, Shift + WASD, Space | Run, walk quietly, jump |
| F6, F9 | Save or load the dedicated quick slot during a campaign |
| Hold Tab | Show the entire level. The corner map follows the player at a fixed scale. |
| W/S facing a ladder | Climb or descend |
| Mouse, left button | Aim and attack |
| 1–8, Mouse wheel, Q | Select weapon, cycle ready weapons, quick-switch to previous weapon |
| E near a terminal or control | Switch terminal page, start metal pour or drain reservoir channel |
| F1, F2, F3, F4, F5 | Controls, Live RT / Path Trace, HUD, frame rate, Photo Mode |
| M, F11 or Alt+Enter | Mute, toggle full screen |
| Esc, arrows, Enter | Menu, select, adjust settings, confirm |
| R | Restart after confirmation |

In **Settings**, choose English, Russian, German, French, Italian, Spanish, Ukrainian or Polish and set UI scale from 75% to 150%. The HUD limits the maximum scale on small screens. In **Controls**, select an action with Enter and press a new key. Reusing an assigned key swaps the two bindings. R, F, M and menu keys retain their system actions. Bindings live in `controls.cfg`. Keyboard hints below describe defaults.

The body has weight: running takes a moment to start and to stop, a jump keeps its momentum and explosions throw the player. A jump pressed just before landing or just past an edge still counts, and so does a trigger pressed just before the weapon is ready. Four strokes at the sight confirm a hit, and red ones that leap apart confirm a kill; switching the crosshair off hides them. Below 30 health the heart is heard. Footsteps give away enemies nearby. On Easy every wound stops an enemy. From Normal on it takes a heavy blow or several light ones, and for a while after that rapid fire does not stop the same enemy again.

A controller uses XInput. Move and look with the sticks. Use A to jump or accept, X to interact, Y to swap, B or Start to pause or go back, Back to show the map, the right trigger to fire, the left trigger to walk and the bumpers to cycle weapons. Navigate menus with the D-pad.

Press **F5** during play (or choose **Photo Mode** in the pause menu) to freeze the world in time and fly a 6-DoF ray-traced camera (`WASD`, `Space` up, `C` or `Ctrl` down, `Shift` slow) through visited sectors, with your 3rd-person character visible once the camera leaves first-person position. Press **F** or click the left mouse button to autofocus on the aimed surface or actor, scroll the mouse wheel or press `Up`/`Down` to pull focus manually, press `Left`/`Right` to adjust thin-lens depth-of-field aperture (`OFF` to `F/1.2` physical bokeh), `-`/`=` to zoom FOV (`30°`–`120°`), `F3` to toggle the viewfinder overlay, and **F12** or **Enter** to save a clean HUD-free BMP (`screenshots/shot-NNNN.bmp`) without losing accumulated Path Trace samples.

Choose **Settings** in the menu to adjust mouse sensitivity, vertical look inversion, field of view, camera motion (the sway of the stride and the jolts of landings, wounds and explosions), sound and music volume, full screen, V-Sync, hardware vs. compute BVH ray tracing, Live RT or Path Trace, indirect light (Live RT traces the light that surfaces throw on each other and the haze around the lamps instead of estimating them, which takes about 180 MB of video memory at 1080p; `ON` by default with hardware ray tracing), anti-aliasing (`OFF` / `FXAA` / `TAA`), temporal upscaling (`100%` / `67%` / `58%` / `50%` with native-resolution HUD), model detail (`HIGH` / `LOW`: characters with 2.5 times the triangles and skins of twice the resolution, and finer weapons and pickups, which take about 1.5 GB more video memory; `LOW` by default on GPUs with less than 8 GB, applied when the levels are next built), brightness, crosshair style and the frame-rate counter. Only modes supported by the active GPU and driver can be selected; if hardware ray tracing fails or crashes, the game switches to the compute BVH tracer automatically. Preferences are stored in `settings.cfg` alongside the save slot.

Each room has up to two placed pickups, including at most one medkit. Shell boxes scale to the level's enemy health and difficulty. Enemies can drop a backpack when ammunition for an owned weapon falls below two thirds of capacity. The axe uses no ammunition. Weapon caches offer missed guns. As soon as you acquire one, its other pickups disappear. Check high galleries for armour and a 30-second invulnerability ward. Freight lifts stop at both landings for three seconds. Transfer docks have a ladder to the boarding deck, a horizontal platform and a ward on the opposite deck. Rotfish patrol the intake and the new treatment pools. The translucent isometric map shows visited sectors, the player's heading and door status. The portal approach shows the number of surviving guards. See the [campaign guide](docs/guide.md) for keys and weapon introductions.

For reproducible UI captures, add `--language CODE` (`en`, `ru`, `de`, `fr`, `it`, `es`, `uk` or `pl`) and repeat `--menu main`, `--menu modes`, `--menu settings`, `--menu controls`, `--menu calendar` or `--menu records` with `--capture`.

Use `--ui-scale 105` to capture the interface at 105% without changing your saved preferences. The capture accepts 75–150 and highlights the UI Scale row on the settings page. Long menus scroll with the selection.

## Game modes

**New Campaign** starts the nine-level story. **Game Modes** opens the following eight choices. Use Up and Down to move, Enter to confirm and Escape to go back. Runs have a single life outside the two bot modes. Starting a challenge from a paused campaign requests a campaign save first. Use **Load Game** to return to the campaign after a run. Challenge progress lasts for the session.

| Mode | Objective |
| --- | --- |
| Survival | Hold the entry hall. Every fifth wave brings a boss. Surge waves bring armoured packs. Watch for power failures and supply drops. Approach the marked shop terminal between waves and press **E** to spend credits, then choose **Next Wave**. |
| Blackout | Follow the mint arrow and activate three sparking generators with **E**, then use **E** at the entry point. Away from a relay, **E** switches the lamp. The battery recharges in the dark. Your light and gunfire can alert enemies. |
| Expedition | Complete campaign objectives and choose one of three perks after each floor. Rare perks include Vampire and Salvage. Cursed perks disable medkits and add 15% enemy health per curse. Enemies get tougher. After the Citadel the next nine floors use a fresh layout. Your loadout and upgrades carry over. |
| Daily Challenge | Clear one campaign level under a rule selected for the UTC day. The level, seed and modifier use the same date for every player. Select any of the last 14 UTC dates in the calendar to replay a challenge. The profile keeps 31 days of results. |
| Boss Rush | Survive five encounters with limited resupply. Bosses glow blue, then turn red at half health and attack more frequently. Later encounters add escorts. Avoid the glowing impact rings before the warning expires. |
| Extraction | Press **E** at marked containers to secure up to eight samples. Return to the entry point and press **E** before the twelve-minute lockdown. After securing loot, hold **Tab** to point the arrow home. Only evacuated loot scores. |
| Infection | One of five bots turns after eight seconds. Death brings you back on the infected side. Survive for three minutes as a human or infect the whole crew. |
| Deathmatch | Choose 1–30 minutes, 1–5 bots and one of three skill levels. |

**Records** lists local best scores and the current daily best. Press Left or Right for runs, wins and achievements by mode. Totals start with this update. Earlier best scores remain available. Unlock Life Steal with 25 total monster kills, Fast Reload by clearing three Survival waves in one run and Armour Regen by clearing two Expedition floors in one run. On the mode list, use Left and Right to select an unlocked modifier. The daily challenge and bot modes always use their own rules. Records are stored in `records.cfg` next to the campaign save. No online account or leaderboard is used.

### Deathmatch

Choose **Game Modes** and **Deathmatch**, then select one of the nine levels. The default match lasts ten minutes with five colour-coded bots. Kills score a frag, self-frags cost one, and everybody respawns after 2.5 seconds with a shotgun. Weapons return after 20 seconds, health, armour and ammunition after 15. Escape pauses the match. The final standings rank frags, then fewer deaths. Choose **Rematch** in the standings to play the same layout with fresh fighters and supplies, or **New Layout** to reroll that level. In the Reservoir, the high bridge overlooks a flooded shortcut with a rocket launcher. A dry pipe route circles the basin and the side pump holds health. Cobalt favours high ground, Rust shifts firing positions and a wounded Jade prioritises medkits. Campaign saves are separate.

In Deathmatch, bots can investigate nearby shots and footsteps for four seconds after losing sight. Bots spot movement at the edge of their vision and turn to aim before firing. After a hit, an armed bot can duck behind a nearby obstacle and reappear at its edge when its weapon is ready. Cobalt watches the channel exits from the bridge, Rust flanks the last contact, and a wounded Jade watches the approach while heading for health. Hold Shift to walk quietly. Running on metal carries farther than steps on concrete; wading is louder still. Shut doors muffle sounds. In the Foundry, operate the amber casting control with **E**, then take the upper gallery back across the molten bed to the portal.

In the Reservoir, face the pump panel and press **E** to drain the channel and reach its supply cache. The gate stays open while you stand in its path. Listen for the warning tones before the water returns.

## Checkpoints

Pause and open **Save / Load**, then use Left or Right to switch between loading and saving. Three manual slots and a separate quick slot store independent checkpoints and frame previews. The automatic slot has no preview. Confirm before overwriting a manual slot.

Each level has its own wall details, portal frame, lighting and spatial portal sound. A sealed portal has a dark core and a segmented amber lock. After the last guard falls, the core lights up and the flow accelerates.

Suspended lights at the entrances flicker and can be broken. Their state and breached incubators persist in the checkpoint. Each level keeps a share of the bounded blood and scorch pools. Only the first intake pod opens on its own. The second stays sealed until broken. One A-09 runner patrols each stairwell alongside a regular enemy. Juvenile pods outside the intake also release A-09 runners. They can climb an unobstructed wall, run across the ceiling and drop back down before attacking.

The 3D corner map and Tab overview render the current floor solidly while showing adjacent floors above and below as faint translucent 3D layers. After you enter a key room, an amber highlight and a 3D key marker remain until you collect the key. An amber halo marks keys and cards in the world. Medical cases carry a turquoise pulse trace.

The game saves on sector changes, at 15-second intervals and on normal exit. A save records the campaign's seed and difficulty, actor positions and AI, projectiles, inventory, partial ammo boxes, doors, platforms, loose and broken props, particle effects and the player. Loading generates the campaign again from its seed before applying the snapshot. Only saves of the current version 26 can be loaded. An older one counts as unreadable, and the game keeps it until you confirm a new campaign in its slot. Saves and their previous backup live in `%LOCALAPPDATA%\Stahlhoelle`. Set `STAHLHOELLE_SAVE_DIR` to use a separate profile.

## Checking a build

To inspect the menu at a given resolution, repeat `--menu` to capture several pages in one launch. The pause preview includes Photo Mode. Use `--size` to set the capture width and height in pixels.

```powershell
.\bin\Release\Stahlhoelle.exe --capture menu.bmp --size 800 600 --menu main --menu pause --menu records --menu modes --frames 2
```

Check the campaign and a deathmatch without opening a window, or capture a level. PowerShell doesn't wait for a Windows program, so append `| Out-Host` to get the whole output before the next prompt:

```powershell
.\bin\Release\Stahlhoelle.exe --check-campaign --seed 173
.\bin\Release\Stahlhoelle.exe --check-deathmatch --level 7 --seed 47
.\bin\Release\Stahlhoelle.exe --capture archive.bmp --level 8 --frames 8
.\bin\Release\Stahlhoelle.exe --capture citadel.bmp --level 9 --pt --clean --frames 32
.\bin\Release\Stahlhoelle.exe --capture intake.bmp --clean --frames 8 --camera -6.7 3.08 12.63 -83 2 88
```

The west gallery of the first hall has three observation bays. From the starting bridge, turn left for the incubators, then follow the gallery towards the turbine to see the autopsy room and the Observer.

Each later level has a scene in its arrival hall. Turn around at the spawn point to see it, except in the Reservoir, where the flooded hatch is on your left. These scenes occupy closed recesses outside the playable floor. Their geometry lives in [exhibits.rs](rattle/stahl/src/exhibits.rs).

[SceneryMotion.cpp](src/world/SceneryMotion.cpp) animates the exhibits on the renderer's clock. The Observer tracks the player's eye position. Photo mode freezes the exhibits, so moving the free camera leaves the gaze and the poses unchanged. The moving parts have no collision shapes or gameplay triggers.

The exhibits have [original synthesized sound loops](assets/sounds/scenery/) mixed with the sound effects. Follow the stereo cues to find each source. Each capsule bubbles independently, and the heartbeat follows the two contractions of the model. Distance, walls and closed doors attenuate the sound. Pausing or entering photo mode fades out these loops.

### Performance checks

Run a Release build with a fixed seed, size and frame count. To measure a transition and a return visit in one process, list the levels in order.

```powershell
.\bin\Release\Stahlhoelle.exe --capture timing.bmp --benchmark --seed 173 --size 800 600 --frames 61 --level 1 --level 2 --level 9 --level 1
```

The report separates CPU scene preparation, renderer setup and the first frame. The mean, 95th percentile and FPS use the remaining presented frames. Timings cover the frame loop through submission and presentation, excluding BMP readback. The memory figure is the process peak resident set since launch. Each level produces a numbered BMP. Use a single level when capturing menus or scripted cameras.

Normal play builds render geometry and the navigation grid for the active level. The campaign keeps its shared layout, collision data and placement IDs so returning players find the same world state. Prepared animation meshes, skins and processed wall panels are reused during the session. Characters are unpacked again for every level, which is quick and keeps their poses out of the cache. Changing asset root or model detail clears the CPU cache. Vulkan reuses compiled pipelines on the same device and prepares the software tracer on first use. When the driver supplies reusable cache data, normal play stores it in `pipelines.vkcache` in the profile directory. Benchmarks use `Stahlhoelle.vkcache` next to the capture instead. A changed GPU or driver, a missing cache or an invalid checksum causes a fresh compilation. Full campaign checks and camera scripts spanning multiple levels can still build all the geometry at once.

Add `--indirect on` or `--indirect off` to compare the cost and the look of indirect light without changing your saved preferences.

For a fixed view, pass `--camera X Y Z YAW PITCH FOV` with `--capture`. Coordinates are world metres and angles are degrees. Zero yaw faces negative Z, positive pitch looks up, and the horizontal field of view is 30–120° at 16:9. Repeat `--camera` to capture several views in one load. Each gets the requested frame count and a numbered file such as `intake-01.bmp`.

The campaign check uses the built level geometry and the worker's navigation grid. It checks access to the key before doors unlock, the route to each exit, the last guard, weapon availability, save recovery, lift travel, blood transfer and blast scale. Live play advances combat in both rendering modes. A path-traced capture holds the scene still after the first frame to accumulate light samples. The capture mode takes a level number from 1 to 9, renders a BMP and leaves the save slot alone.

## Code and assets

- [src/main.cpp](src/main.cpp) handles platform startup. [src/app/](src/app/) contains the session, fixed-step loop, command line, settings, movement, feedback and photo mode. [src/ui/](src/ui/) prepares the menu pages and gameplay HUD. [src/storage/](src/storage/) handles campaign checkpoints.
- [src/levels/BuildLevel.cpp](src/levels/BuildLevel.cpp) assembles the playable scene. [Campaign.cpp](src/levels/Campaign.cpp) reads the campaign that the worker has generated, and [ScenePlan.cpp](src/levels/ScenePlan.cpp) the parts of its levels. Level order, themes and objectives live in [LevelId.h](src/levels/LevelId.h), [LevelThemes.h](src/levels/LevelThemes.h) and [Objectives.h](src/levels/Objectives.h).
- [src/core/](src/core/) provides vectors, camera math and parallel loops. [src/world/](src/world/) contains the scene, the geometry builder and the motion of machines and exhibits.
- [src/game/](src/game/) leads the 120 Hz simulation. In each tick, [Station.cpp](src/game/Station.cpp) tells the worker what the player does and shows what comes of it. [Deathmatch.cpp](src/game/Deathmatch.cpp) keeps the standings of a match. [Challenge.cpp](src/game/Challenge.cpp) and [game/modes/](src/game/modes/) handle waves, field objectives and rewards. [Effects.cpp](src/game/Effects.cpp) moves blood, sparks, smoke and debris. A fixed pool holds the last 64 stains and footprints. Marks attached to props follow their motion.
- [src/assets/](src/assets/) prepares models, animation frames, skins and wall panels. [src/audio/](src/audio/) plays sound and music. [src/platform/](src/platform/) contains input and window handling and the connection to the worker.
- [rattle/](rattle/) contains the worker. [Its README](rattle/README.md) describes the code, the messages and what is proved.
- [src/render/](src/render/) prepares the scene, the software BVH and the HUD for the [Vulkan renderer](src/render/vulkan/). It uses [shaders/](shaders/) for Live RT and accumulating Path Trace. Live RT samples bounced light and lit haze with blue noise at one ray per pixel each. [light.comp](shaders/light.comp) gathers the samples over time and smooths them along the surfaces. [glow.comp](shaders/glow.comp) makes the glow around lamps and adapts the exposure. Animation frames share meshes across actors. Weapons and pickups blend between key frames with tensioned cubic splines. MDL meshes are de-quantized and subdivided into watertight curved PN-triangles, while skins and wall panels are upscaled with a perceptual directional filter, bilateral de-banding and multi-scale cubic B-spline normal relief alongside 3D procedural surface relief on concrete, metal decks and tiles. See [Model.cpp](src/assets/Model.cpp), [Skin.cpp](src/assets/Skin.cpp), [hit.glsl](shaders/hit.glsl) and [surfaces.glsl](shaders/surfaces.glsl).
- Characters are skinned models with a physically based material: colour, relief, roughness, metalness, openness and glow, with mip levels. The ray generation shader passes the width of the ray to [hit.glsl](shaders/hit.glsl), which picks the level. [CharacterModel.cpp](src/assets/CharacterModel.cpp) reads the format and poses the mesh. [tools/forge](tools/forge/) makes the models from code: it meshes signed distance fields, simplifies and unwraps them, bakes the skin and computes 30 poses a second. The commands to build and run it are in its [CMakeLists.txt](tools/forge/CMakeLists.txt). After a new build of the models, update their digests in the [inventory](docs/asset-sources.csv).
- Nine portal tones are synthesized on load. The indexed model palette and thirteen recorded scenery loops have [generators](tools/). LibreQuake supplies six wall panels, 111 recorded effects and ten music tracks. The [licence notices](assets/NOTICES.txt) and [asset inventory](docs/asset-sources.csv) identify the sources and terms.

## Release check

Use Python 3.9 or later. No extra Python packages are needed for verification.

```powershell
python tools/release.py --build bin/Release --zip bin/Stahlhoelle-Windows-x64.zip
```

The check compares source and deployed files to the inventory, then writes a new archive containing the executable, the worker with its licence, nine shaders and the verified assets. Choose an unused archive name. Run `python tools/release.py` for a source-only check. Review [distribution notes](docs/rights.md) before publishing.
