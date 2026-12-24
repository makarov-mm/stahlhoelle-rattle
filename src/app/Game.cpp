#include "app/Game.h"
#include "app/Benchmark.h"
#include "app/CommandLine.h"
#include "app/Controls.h"
#include "app/GameFeedback.h"
#include "app/GameLoop.h"
#include "app/GameSession.h"
#include "app/GpuHealth.h"
#include "app/Menu.h"
#include "app/MovementInput.h"
#include "app/PhotoMode.h"
#include "app/Settings.h"
#include "assets/AssetCache.h"
#include "audio/Sound.h"
#include "game/Simulation.h"
#include "game/Station.h"
#include "game/WaterInteraction.h"
#include "levels/BuildLevel.h"
#include "levels/Campaign.h"
#include "levels/LevelThemes.h"
#include "levels/Objectives.h"
#include "platform/windows/RattleWorker.h"
#include "storage/Checkpoint.h"
#include "storage/Records.h"
#include "storage/SaveSlots.h"
#include "tests/CampaignCheck.h"
#include "ui/GameHud.h"
#include "ui/MenuPage.h"
#include "platform/windows/Window.h"
#include "render/vulkan/Renderer.h"
#include "render/vulkan/VulkanContext.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <format>
#include <memory>
#include <numbers>
#include <optional>
#include <print>
#include <random>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {
constexpr float tau = 2 * std::numbers::pi_v<float>;
constexpr auto kAutosaveInterval = std::chrono::seconds(15);
constexpr unsigned kScriptedSeed = 173;

constexpr float kAnimationHz = 60.f;
constexpr unsigned kMaxAnimationSteps = static_cast<unsigned>(GameLoop::maxFrameSeconds * kAnimationHz);
constexpr float kAnimationPeriod = 7200.f; // wrap before time loses sub-frame precision
constexpr float kTurbineSpeed = 2.25f;     // radians per second
constexpr float kTriggerMemory = .18f;     // seconds for which a press of the trigger waits for the weapon
// Hardware frames that must be presented before a GPU and driver count as working with hardware ray tracing.
constexpr unsigned kProbeFrames = 240;

} // namespace

void run(const Options &opt) {
    rattle::connect(rattle::startWorker(resourceDirectory()));
    if (opt.checkDeathmatch || opt.checkCampaign) {
        const unsigned seed = opt.seed.value_or(kScriptedSeed);
        if (opt.checkDeathmatch)
            checkDeathmatch(resourceDirectory() / "assets", seed, opt.captureLevel);
        else
            checkCampaign(resourceDirectory() / "assets", seed);
        return;
    }
    using Clock = std::chrono::steady_clock;
    const bool capture = !opt.capture.empty();
    const std::filesystem::path saveDir = capture ? std::filesystem::path{} : Checkpoint::userDirectory();
    Settings settings;
    if (!capture)
        settings.load(saveDir);
    if (opt.language)
        settings.language = *opt.language;
    if (opt.captureUiScale)
        settings.uiScale = *opt.captureUiScale;
    if (capture && opt.pt)
        settings.pathTraced = true;
    if (opt.indirectLight)
        settings.indirectLight = opt.indirectLight;
    Window window{L"Stahlhölle", opt.width, opt.height, capture, settings.fullscreen};
    // Remembers per GPU and driver whether hardware ray tracing worked; a crash in a previous launch shows up here.
    GpuHealth health(saveDir);
    const bool crashedLastTime = health.recover_from_crash();
    // An error that leaves this function is reported and says nothing about ray tracing. Only a crash keeps the marker.
    struct ProbeGuard {
        GpuHealth &health;
        ~ProbeGuard() { health.end_session(); }
    } probeGuard{health};
    bool retryHardwareRt = false; // asked for in the settings; takes effect at the next launch
    std::string notice; // what the menu has to say, for a few seconds
    float noticeLife = 0;
    const auto announce = [&](std::string text) {
        notice = std::move(text);
        noticeLife = 6;
    };
    if (crashedLastTime)
        announce("HARDWARE RT CRASHED - COMPUTE TRACER ACTIVE");
    const auto localized = [&](std::string_view text) { return translate(text, settings.language); };
    const auto progress = [&](float fraction, std::string_view text) {
        window.showProgress(fraction, widen(localized(text)));
    };
    std::optional<VulkanContext> context;
    Scene scene;
    std::optional<Renderer> render; // after `context`: it is destroyed first
    // Opens the GPU, with hardware ray tracing if it is allowed, supported and not known to fail on this driver.
    const auto openContext = [&](bool allowHardwareRt) {
        render.reset();
        context.reset();
        progress(0, "STARTING VULKAN");
        context.emplace(window.instance(), window.handle(), allowHardwareRt);
        if (context->hasHardwareRayTracing() && health.hardwareBlocked(context->deviceKey())) {
            std::println("Hardware ray tracing failed before with this GPU and driver; using the compute tracer.");
            context.reset();
            context.emplace(window.instance(), window.handle(), false);
        }
        if (!saveDir.empty())
            context->openPipelineCache(saveDir / "pipelines.vkcache");
        else if (opt.benchmark)
            context->openPipelineCache(opt.capture.parent_path() / "Stahlhoelle.vkcache");
        // An unverified hardware path is probed: if the game dies before it is confirmed, the next launch knows.
        if (context->hasHardwareRayTracing() && health.verdict(context->deviceKey()) != GpuHealth::Verdict::Good)
            health.begin_probe(context->deviceKey());
    };
    unsigned probeFrames = 0;
    // Reopens the GPU with the compute tracer. A failure of hardware ray tracing is remembered for this driver.
    const auto switchToCompute = [&](std::string_view why, bool hardwareFailed = true) {
        if (hardwareFailed) {
            std::println(stderr, "Hardware ray tracing failed ({}); switching to the compute BVH tracer.", why);
            if (context)
                health.mark_failed(context->deviceKey());
            announce("HARDWARE RT FAILED - COMPUTE TRACER ACTIVE");
        } else {
            std::println(stderr, "The compute tracer failed ({}); reopening the GPU.", why);
            health.end_session();
        }
        openContext(false);
        probeFrames = 0;
    };
    const auto makeRenderer = [&] {
        const auto started = Clock::now();
        render.emplace(*context, scene, resourceDirectory() / "shaders", [&](float done) {
            if (opt.benchmark && (done == .15f || done == .55f || done == .95f))
                std::println("Renderer {:.0f}% at {:.1f} ms", done * 100,
                             std::chrono::duration<double, std::milli>(Clock::now() - started).count());
            progress(.65f + .35f * done, "PREPARING THE RENDERER");
        });
        render->setVsync(settings.vsync);
        // The device opened with ray tracing, but its pipeline or structures could not be built.
        if (render->consumeFallbackNotice() && !retryHardwareRt) {
            health.mark_failed(context->deviceKey());
            announce("HARDWARE RT UNAVAILABLE - COMPUTE TRACER ACTIVE");
        }
    };
    openContext(!opt.compute);
    // Whether the GPU has room for the full characters, and whether the levels in memory have them.
    const auto ampleVideoMemory = [&] { return context->ampleVideoMemory(); };
    bool smoothCharactersLoaded = true;
    const auto renderCaps = [&] {
        return RenderCaps{.hardwareRt = render->hardwareRtAvailable(),
                          .ampleVideoMemory = ampleVideoMemory(),
                          .smoothCharactersLoaded = smoothCharactersLoaded,
                          .hardwareRtBlocked = health.hardwareBlocked(context->deviceKey()),
                          .hardwareRtRetry = retryHardwareRt};
    };
    auto last = Clock::now();
    std::optional<Benchmark> benchmark;
    AssetCache assets;
    const auto assetRoot = resourceDirectory() / "assets";
    const auto levelProgress = [&](float done) { progress(.05f + .6f * done, "BUILDING THE LEVEL"); };
    const auto finishWorld = [&] {
        if (benchmark)
            benchmark->worldReady(scene);
        try {
            makeRenderer();
        } catch (const std::exception &e) {
            if (!context->hasHardwareRayTracing())
                throw;
            switchToCompute(e.what());
            makeRenderer();
        }
        if (benchmark)
            benchmark->rendererReady();
        window.endProgress();
        last = Clock::now(); // Loading is outside the challenge clock.
    };
    const auto buildWorld = [&](unsigned seed, Difficulty skill, int arenaLevel = -1, int level = 0,
                                std::optional<Vec3> resume = {}) {
        render.reset();
        scene = Scene{};
        if (opt.benchmark)
            benchmark.emplace();
        generateCampaign(seed, skill);
        if (resume)
            level = sectors[sectorAt(*resume)].level;
        if (std::ranges::any_of(opt.cameras,
                                [&](const auto &camera) { return sectors[sectorAt(camera.eye)].level != level; }))
            level = -1;
        smoothCharactersLoaded = settings.usesSmoothCharacters({.ampleVideoMemory = ampleVideoMemory()});
        scene = buildBase(assetRoot, levelProgress, arenaLevel, smoothCharactersLoaded, {level, &assets});
        finishWorld();
    };
    const auto enterLevel = [&](int level) {
        if (level == scene.loadedLevel)
            return;
        render.reset();
        if (opt.benchmark)
            benchmark.emplace();
        loadLevelView(scene, assetRoot, levelProgress, smoothCharactersLoaded, {level, &assets});
        finishWorld();
    };
    buildWorld(opt.seed.value_or(capture ? kScriptedSeed : std::random_device{}()), Difficulty::Normal, -1,
               opt.captureLevel);
    bool freshPreview = true;
    Sound sound(!capture, resourceDirectory() / "assets");
    sound.setVolumes(settings.sfxGain(), settings.musicGain());
    GameSession session;
    auto &player = session.player;
    auto &station = session.station;
    if (capture && opt.captureLevel) {
        const auto &start = kArrivals[opt.captureLevel];
        player.arrive(start.feet, start.yaw);
    }
    GameFeedback feedback;
    Vec3 lastEye{}, lastForward{}, lastUp{};
    float lastTime = -1.f, lastRotorAngle = -1.f, lastMachineTime = -1.f, lastCableAngle = 0.f;
    unsigned lastBrokenLights = 0;
    std::uint64_t lastOpenPods = 0;
    FrameState state{};
    state.flags = (settings.pathTraced ? kPathTraced : 0u) | (opt.clean ? kHudHidden : 0u);
    state.brightness = static_cast<std::uint32_t>(settings.brightness);
    state.crosshair = static_cast<std::uint32_t>(settings.crosshair);
    state.aaMode = static_cast<std::uint32_t>(settings.effectiveAa());
    state.renderScale = static_cast<std::uint32_t>(settings.renderScale);
    auto report = last;
    unsigned count = 0, displayFrames = 0;
    GameLoop loop;
    float waveClock = 0, stepSplash = 0, triggerMemory = 0;
    int framesPerSecond = 0;
    gpu::vec4 pendingSplash{};

    // ---- Save slot ---------------------------------------------------------------------
    // Capture runs neither load nor save. The game saves on entering a sector, every 15 seconds and on exit.
    std::optional<Checkpoint> checkpoint;
    bool saveWarning = false; // a failed write is reported once, not every 15 seconds
    bool settingsSaveFailed = false;
    const Checkpoint::Rebuild rebuild = [&](unsigned seed, Difficulty skill, Vec3 feet) {
        buildWorld(seed, skill, -1, 0, feet);
    };
    Controls bindings;
    SaveSlots slots;
    if (!capture) {
        checkpoint.emplace(saveDir, rebuild);
        bindings.load(saveDir);
        slots.refresh(saveDir);
    }

    // ---- The menu: the game starts in it, and Esc comes back to it ----
    Mode mode = capture ? Mode::Playing : Mode::Menu;
    bool begun = capture; // a game is under way that the menu can go back to
    int chosen = 0;
    auto &run = session.run;
    auto &records = session.records;
    records.load(saveDir);
    Modifier modifier = Modifier::Standard;
    GameType pending = GameType::Survival;
    int arenaChoice = 0;
    const auto saveRecords = [&] {
        if (checkpoint && checkpoint->owned() && !records.save(saveDir))
            announce("RECORDS COULD NOT BE SAVED");
    };
    const auto showCaptureMenu = [&](Options::MenuPage page) {
        begun = page == Options::MenuPage::Pause;
        mode = page == Options::MenuPage::Modes      ? Mode::Modes
               : page == Options::MenuPage::Settings ? Mode::Settings
               : page == Options::MenuPage::Calendar ? Mode::Calendar
               : page == Options::MenuPage::Controls ? Mode::Controls
               : page == Options::MenuPage::Records  ? Mode::Records
                                                     : Mode::Menu;
        chosen = mode == Mode::Settings && opt.captureUiScale ? int(Settings::UiScale) : 0;
    };
    if (!opt.menus.empty())
        showCaptureMenu(opt.menus.front());
    PhotoMode photo;
    const bool cameraCapture = !opt.cameras.empty();
    std::size_t shot = 0;
    std::uint32_t lastPhotoMask = 0;

    const auto warnSave = [&](std::string_view error) {
        const auto message = localized(error) + ".\n" + localized("CHECK DISK SPACE AND FOLDER ACCESS") + ".";
        window.warnSave(message.c_str());
    };
    const auto reportSave = [&](bool ok) {
        if (!ok && !saveWarning)
            warnSave("SAVE FAILED");
        saveWarning = !ok;
    };
    const auto saveGame = [&] {
        if (run.active() || scene.arenaLevel >= 0 || !checkpoint || !checkpoint->writable() || !begun ||
            station.complete || station.dead)
            return;
        if (!checkpoint->requestSave(player, station, scene))
            reportSave(false);
    };
    int savedRoom = sectorAt(player.position());
    auto nextSave = Clock::now() + kAutosaveInterval;
    const auto nextFrame = [&] {
        if (!window.minimized())
            render->await(); // before the input is read, so that it is fresh
        return window.processMessages();
    };
    while (nextFrame()) {
        if (checkpoint)
            if (const auto result = checkpoint->pollSave())
                reportSave(*result);
        const auto now = Clock::now();
        const double wallSeconds = capture ? 1. / kAnimationHz : std::chrono::duration<double>(now - last).count();
        const float dt = std::clamp(float(wallSeconds), 0.f, GameLoop::maxFrameSeconds);
        last = now;
        const PixelSize size{window.width(), window.height()};
        if (!capture && (!size.width || !size.height || window.minimized())) {
            sound.ambience(state.room, {});
            window.waitForMessages();
            last = Clock::now();
            continue;
        }
        const float aspect = float(size.width) / float(std::max(1u, size.height));

        // ---- Input ---------------------------------------------------------------
        const Mode previousMode = mode;
        Input input = window.takeInput();
        if (!capture)
            bindings.read(window, input, dt, mode == Mode::Playing);
        bool settingsDirty = false;
        if (!capture && window.fullscreen() != settings.fullscreen) {
            settings.fullscreen = window.fullscreen();
            settingsDirty = true;
        }
        if (input.audio)
            sound.toggle();
        if (input.path) {
            if (mode == Mode::Photo) {
                photo.pathTraced = !photo.pathTraced;
                render->resetAccumulation();
                render->resetHistory();
            } else {
                settings.pathTraced = !settings.pathTraced;
                state.flags = (state.flags & ~kPathTraced) | (settings.pathTraced ? kPathTraced : 0u);
                render->resetAccumulation();
                render->resetHistory();
                settingsDirty = true;
            }
        }
        if (mode == Mode::Photo)
            state.flags = (state.flags & ~kPathTraced) | (photo.pathTraced ? kPathTraced : 0u);
        const bool pathTraced = (state.flags & kPathTraced) != 0;
        // Let the first capture frame populate actors and items before accumulating a still; Photo Mode freezes time.
        scene.freezeFx = mode == Mode::Photo || (capture && pathTraced && (shot > 0 || count > 0));
        if (input.help && mode != Mode::Photo) {
            state.flags ^= kHelpShown;
            state.flags &= ~kHudHidden;
        }
        if (input.hud) {
            if (mode == Mode::Photo)
                photo.hudHidden = !photo.hudHidden;
            else
                state.flags ^= kHudHidden;
        }
        if (input.rate) {
            settings.showFps = !settings.showFps;
            settingsDirty = true;
        }
        const auto applySettings = [&](const Settings &previous) {
            if (!capture && settings.fullscreen != window.fullscreen())
                window.setFullscreen(settings.fullscreen);
            render->setVsync(settings.vsync);
            sound.setVolumes(settings.sfxGain(), settings.musicGain());
            if ((settings.soundVolume != previous.soundVolume || settings.musicVolume != previous.musicVolume) &&
                sound.isMuted())
                sound.setMuted(false);
            state.flags = (state.flags & ~kPathTraced) | (settings.pathTraced ? kPathTraced : 0u);
            if (settings.fov != previous.fov || settings.pathTraced != previous.pathTraced ||
                settings.computeBvh != previous.computeBvh || settings.indirectLight != previous.indirectLight ||
                settings.antiAliasing != previous.antiAliasing || settings.renderScale != previous.renderScale) {
                render->resetAccumulation();
                render->resetHistory();
            }
            settingsDirty = true;
        };
        const auto resetFrameState = [&] {
            pendingSplash = {};
            waveClock = stepSplash = triggerMemory = 0;
            feedback = {};
            loop = {};
            render->resetAccumulation();
            render->resetHistory();
        };
        // Starts again at the intake with a fresh garrison.
        const auto restart = [&] {
            session.reset(scene);
            if (scene.loadedLevel > 0) {
                const auto &arrival = kArrivals[scene.loadedLevel];
                player.arrive(arrival.feet, arrival.yaw);
            }
            resetFrameState();
        };
        const auto startRun = [&](GameType type, int level, unsigned seed) {
            if (begun && !run.active() && (!checkpoint || !checkpoint->save(player, station, scene))) {
                reportSave(false);
                announce("SAVE FAILED - CAMPAIGN STILL OPEN");
                mode = Mode::Menu;
                chosen = 0;
                return;
            }
            run = {};
            run.type = type;
            run.seed = seed;
            run.stage = level;
            if (type == GameType::Daily)
                level = Challenge::dailyLevel(seed);
            if (run.arena() || !freshPreview || type == GameType::Daily || level != scene.loadedLevel)
                buildWorld(seed, Difficulty::Normal, run.arena() ? level : -1, level);
            else
                run.seed = campaignSeed;
            freshPreview = false;
            restart();
            session.start(scene, modifier);
            state.flags &= ~(kHelpShown | kHudHidden);
            noticeLife = 0;
            mode = Mode::Playing;
            begun = true;
            chosen = 0;
        };
        if (input.reset && !capture && !run.active() && mode == Mode::Playing && window.confirmRestart(settings.language)) {
            mode = Mode::Skill;
            chosen = static_cast<int>(Difficulty::Normal);
        }

        // ---- Menu & Photo Mode transitions ------------------------------------------
        const bool canPhoto = begun && !station.dead && !station.complete && !capture;
        const auto mainMenu = [&] { return MainMenu{run.active(), begun, canPhoto || (begun && !opt.menus.empty())}; };
        std::vector<std::string> lines;
        const auto selectMenuItem = [&](MenuAction action) {
            const auto menu = mainMenu();
            lines = menu.labels();
            chosen = menu.row_of(action);
        };
        const auto enterPhotoMode = [&] {
            const CameraView cur = player.view(aspect, loop.interpolation(), settings.tanHalfVerticalFov());
            photo.eye = cur.eye;
            photo.yaw = player.yaw();
            photo.pitch = player.pitch();
            photo.fov = settings.fov;
            photo.pathTraced = true;
            photo.hudHidden = false;
            photo.notice.clear();
            photo.noticeLife = 0.f;
            photo.autofocus(scene, station, player.position(), normalize(cur.forward));
            mode = Mode::Photo;
            state.flags = (state.flags & ~(kHelpShown | kMapOverview | kHudHidden)) | kPathTraced;
            scene.freezeFx = true;
            window.captureMouseIfFocused();
            render->resetAccumulation();
            render->resetHistory();
        };
        const auto leavePhotoMode = [&](Mode target) {
            mode = target;
            photo.hudHidden = false;
            lastPhotoMask = 0;
            state.flags = (state.flags & ~(kPathTraced | kPhotoHud | kPhotoBodyShown | kPhotoHideSelf | kHudHidden)) |
                          (settings.pathTraced ? kPathTraced : 0u) | (opt.clean ? kHudHidden : 0u);
            scene.freezeFx = false;
            render->resetAccumulation();
            render->resetHistory();
        };
        bool takePhotoSnapshot = false;
        noticeLife = std::max(0.f, noticeLife - dt);
        photo.noticeLife = std::max(0.f, photo.noticeLife - dt);
        const auto restoreSlot = [&](int slot) {
            if (scene.arenaLevel >= 0)
                buildWorld(std::random_device{}(), Difficulty::Normal);
            if (!checkpoint->finishSaves()) {
                reportSave(false);
                return;
            }
            std::optional<Checkpoint> other;
            if (slot != SaveSlots::automatic)
                other.emplace(slots.folder(slot), rebuild);
            const auto resumed = (other ? *other : *checkpoint).load(player, station, scene);
            if (resumed == Checkpoint::Resume::loaded || resumed == Checkpoint::Resume::backup) {
                // The resumed game saves itself to the automatic slot: move an unreadable save out of its way.
                if (!checkpoint->setAsideDamaged())
                    reportSave(false);
                resetFrameState();
                enterLevel(sectors[sectorAt(player.position())].level);
                session.restored();
                freshPreview = false;
                savedRoom = sectorAt(player.position());
                nextSave = Clock::now() + kAutosaveInterval;
                begun = true;
                mode = Mode::Playing;
            } else {
                // The campaign that is still open needs the automatic slot, too.
                if (begun && !run.active() && !checkpoint->setAsideDamaged())
                    reportSave(false);
                notice =
                    resumed == Checkpoint::Resume::damaged ? "THE SAVED GAME CANNOT BE READ" : "THERE IS NO SAVED GAME";
                noticeLife = 3;
            }
        };
        const auto thumbnail = [&] {
            slots.current = {};
            if (!count)
                return;
            try {
                render->captureBmp({}, &slots.current);
            } catch (const std::exception &) {
                slots.current = {};
            }
        };
        const bool canSave = begun && !run.active() && !station.dead && !station.complete && !capture;
        if (!capture && !run.active() && mode == Mode::Playing && input.quickLoad) {
            restoreSlot(SaveSlots::quick);
        } else if (canSave && mode == Mode::Playing && input.quickSave) {
            thumbnail();
            const bool ok = checkpoint->owned() && slots.write(SaveSlots::quick, player, station, scene);
            announce(ok ? "QUICK SAVED" : "QUICK SAVE FAILED");
        } else if (mode == Mode::Slots) {
            if (input.back) {
                if (slots.confirm)
                    slots.confirm = false;
                else {
                    mode = Mode::Menu;
                    selectMenuItem(MenuAction::Load);
                }
            } else if (input.adjust && canSave) {
                slots.saving = !slots.saving;
                slots.confirm = false;
                chosen = slots.saving ? 2 : 0;
            } else if (input.step) {
                const int start = slots.saving ? 2 : 0, n = SaveSlots::count - start;
                chosen = start + (chosen - start + input.step + n) % n;
                slots.confirm = false;
            } else if (input.accept) {
                if (!slots.saving) {
                    if (slots.occupied(chosen))
                        restoreSlot(chosen);
                    else
                        announce("EMPTY SLOT");
                } else if (slots.occupied(chosen) && !slots.confirm)
                    slots.confirm = true;
                else {
                    if (canSave && checkpoint->owned() && slots.write(chosen, player, station, scene)) {
                        mode = Mode::Menu;
                        selectMenuItem(MenuAction::Load);
                        announce("GAME SAVED");
                    } else
                        announce("SAVE FAILED");
                    slots.confirm = false;
                }
            }
        } else if (mode == Mode::Controls) {
            if (bindings.listening) {
                if (input.back)
                    bindings.listening = false;
                else if (input.key && bindings.assign(chosen, input.key)) {
                    bindings.listening = false;
                    if (!bindings.save(saveDir))
                        announce("CANNOT SAVE KEYS");
                }
            } else if (input.back || (input.accept && chosen == Controls::back)) {
                mode = Mode::Settings;
                chosen = Settings::Bindings;
                lines = settings.menu_lines(chosen, renderCaps());
            } else if (input.step)
                chosen = (chosen + input.step + Controls::back + 1) % (Controls::back + 1);
            else if (input.accept) {
                if (chosen == Controls::reset) {
                    bindings.defaults();
                    if (!bindings.save(saveDir))
                        announce("CANNOT SAVE KEYS");
                } else
                    bindings.listening = true;
            }
        } else if (mode == Mode::Menu) {
            const auto menu = mainMenu();
            lines = menu.labels();
            const int choices = static_cast<int>(lines.size());
            chosen = (chosen + input.step + choices) % choices;
            if (input.step)
                sound.play(Cue::MenuMove);
            const auto choice = menu.action(chosen);
            if (input.back && begun)
                mode = Mode::Playing;
            else if (input.photo && canPhoto) {
                sound.play(Cue::MenuChoose);
                enterPhotoMode();
            } else if (input.accept) {
                sound.play(Cue::MenuChoose);
                if (choice == MenuAction::Resume)
                    mode = Mode::Playing;
                else if (choice == MenuAction::Photo) {
                    enterPhotoMode();
                } else if (choice == MenuAction::NewGame) {
                    mode = Mode::Skill;
                } else if (choice == MenuAction::Modes) {
                    mode = Mode::Modes;
                } else if (choice == MenuAction::Records) {
                    mode = Mode::Records;
                    chosen = 0;
                } else if (choice == MenuAction::EndMatch) {
                    run.end(false, "RUN ENDED");
                    mode = station.match ? Mode::Results : Mode::RunResults;
                } else if (choice == MenuAction::Load) {
                    mode = Mode::Slots;
                    slots.saving = slots.confirm = false;
                    reportSave(checkpoint->finishSaves());
                    slots.refresh(saveDir);
                } else if (choice == MenuAction::Settings) {
                    mode = Mode::Settings;
                } else if (choice == MenuAction::About)
                    mode = Mode::About;
                else if (choice == MenuAction::Quit) {
                    window.close();
                    break;
                }
                chosen = mode == Mode::Skill ? static_cast<int>(Difficulty::Normal) : 0;
            }
        } else if (mode == Mode::Modes) {
            constexpr int countModes = static_cast<int>(kModes.size());
            chosen = (chosen + input.step + countModes) % countModes;
            if (input.step)
                sound.play(Cue::MenuMove);
            if (input.back) {
                mode = Mode::Menu;
                selectMenuItem(MenuAction::Modes);
            } else if (input.accept) {
                pending = static_cast<GameType>(chosen);
                sound.play(Cue::MenuChoose);
                if (pending == GameType::Daily) {
                    mode = Mode::Calendar;
                    chosen = 0;
                } else if (pending == GameType::Expedition) {
                    startRun(pending, 0, std::random_device{}());
                } else {
                    mode = Mode::ArenaLevel;
                    chosen = 0;
                }
            } else if (input.adjust && chosen != int(GameType::Daily) && chosen < int(GameType::Infection)) {
                modifier = records.cycle(modifier, input.adjust);
                sound.play(Cue::MenuMove);
            }
        } else if (mode == Mode::Calendar) {
            chosen = (chosen + input.step + 14) % 14;
            if (input.back) {
                mode = Mode::Modes;
                chosen = int(GameType::Daily);
            } else if (input.accept)
                startRun(GameType::Daily, 0, Challenge::today() - chosen);
        } else if (mode == Mode::ArenaRules) {
            chosen = (chosen + input.step + 4) % 4;
            if (input.back) {
                mode = Mode::ArenaLevel;
                chosen = arenaChoice;
            } else if (chosen == 3 && input.accept)
                startRun(pending, arenaChoice, std::random_device{}());
            else if (input.adjust || input.accept)
                session.arenaRules.change(chosen, input.adjust ? input.adjust : 1);
        } else if (mode == Mode::Records) {
            if (input.adjust)
                chosen = 1 - chosen;
            if (input.back || input.accept) {
                mode = Mode::Menu;
                selectMenuItem(MenuAction::Records);
            }
        } else if (mode == Mode::Reward) {
            const int n = int(run.offers().size());
            chosen = (chosen + input.step + n) % n;
            if (input.step)
                sound.play(Cue::MenuMove);
            if (input.back) {
                run.end(false, "RUN ENDED");
                mode = Mode::RunResults;
                chosen = 0;
            } else if (input.accept && run.choose(chosen, station, scene, player.position())) {
                sound.play(Cue::MenuChoose);
                if (!run.between) {
                    if (run.type == GameType::Expedition) {
                        if (run.stage == 0) {
                            const auto kit = station.loadout;
                            const float ward = station.protection;
                            buildWorld(++run.seed, Difficulty::Normal);
                            restart();
                            station.loadout = kit;
                            station.loadout.keys = 0;
                            station.protection = ward;
                        } else
                            station.advance();
                        enterLevel(run.stage);
                        run.nextFloor(station);
                        const auto &arrival = kArrivals[run.stage];
                        player.arrive(arrival.feet, arrival.yaw);
                        station.tick(scene, player.position(), 0);
                    }
                    mode = Mode::Playing;
                    chosen = 0;
                }
            } else if (input.accept)
                announce("UNAVAILABLE - CHECK CREDIT OR CAPACITY");
        } else if (mode == Mode::RunResults) {
            if (input.back || input.accept) {
                restart();
                run = {};
                begun = false;
                mode = Mode::Menu;
                selectMenuItem(MenuAction::Modes);
            }
        } else if (mode == Mode::Settings) {
            if (input.step) {
                chosen = (chosen + input.step + Settings::kRowCount) % Settings::kRowCount;
                sound.play(Cue::MenuMove);
            }
            const auto returnToMenu = [&] {
                mode = Mode::Menu;
                selectMenuItem(MenuAction::Settings);
            };
            if (input.back) {
                returnToMenu();
            } else if (input.accept && chosen == Settings::Bindings) {
                mode = Mode::Controls;
                chosen = 0;
            } else if (input.accept && chosen == Settings::kBackRow) {
                sound.play(Cue::MenuChoose);
                returnToMenu();
            } else if ((input.adjust != 0 || input.accept) && chosen == Settings::RayTracer &&
                       health.hardwareBlocked(context->deviceKey())) {
                if (health.allow_retry(context->deviceKey())) {
                    retryHardwareRt = true;
                    settings.computeBvh = false;
                    settingsDirty = true;
                    announce("HARDWARE RT WILL BE TRIED AGAIN AFTER RESTART");
                } else
                    announce("COULD NOT SAVE SETTINGS");
                sound.play(Cue::MenuChoose);
            } else if (input.adjust != 0 || input.accept) {
                const Settings previous = settings;
                if (settings.change(chosen, input.adjust, input.accept, renderCaps())) {
                    applySettings(previous);
                    sound.play(chosen == Settings::kResetRow || input.accept ? Cue::MenuChoose : Cue::MenuMove);
                }
            }
            if (mode == Mode::Settings)
                lines = settings.menu_lines(chosen, renderCaps());
        } else if (mode == Mode::ArenaLevel) {
            chosen = (chosen + input.step + kLevels) % kLevels;
            if (input.step)
                sound.play(Cue::MenuMove);
            if (input.back) {
                mode = Mode::Modes;
                chosen = int(pending);
            } else if (input.accept) {
                sound.play(Cue::MenuChoose);
                if (pending == GameType::Deathmatch) {
                    arenaChoice = chosen;
                    mode = Mode::ArenaRules;
                    chosen = 3;
                } else
                    startRun(pending, chosen, std::random_device{}());
            }
        } else if (mode == Mode::Results) {
            const int moveChoice = input.adjust ? input.adjust : input.step;
            constexpr int actionCount = static_cast<int>(kResultLabels.size());
            chosen = (chosen + moveChoice + actionCount) % actionCount;
            const auto resultAction = static_cast<ResultAction>(chosen);
            if (moveChoice)
                sound.play(Cue::MenuMove);
            if (input.back || (input.accept && resultAction == ResultAction::MainMenu)) {
                restart();
                run = {};
                mode = Mode::Menu;
                begun = false;
                lines = mainMenu().labels();
                chosen = 0;
            } else if (input.accept) {
                unsigned seed = campaignSeed;
                if (resultAction == ResultAction::NewLayout) {
                    seed = std::random_device{}();
                    if (seed == campaignSeed)
                        ++seed;
                }
                startRun(run.type, scene.arenaLevel, seed);
            }
        } else if (mode == Mode::Skill) {
            constexpr int skillCount = 4;
            chosen = (chosen + input.step + skillCount) % skillCount;
            if (input.step)
                sound.play(Cue::MenuMove);
            if (input.back) {
                mode = Mode::Menu;
                selectMenuItem(MenuAction::NewGame);
            } else if (input.accept) {
                sound.play(Cue::MenuChoose);
                const auto selected = static_cast<Difficulty>(chosen);
                if (!freshPreview)
                    buildWorld(std::random_device{}(), selected);
                else
                    setDifficulty(selected, &scene);
                freshPreview = false;
                restart();
                checkpoint->confirmNewGame();
                begun = true;
                mode = Mode::Playing;
                chosen = 0;
                station.tick(scene, player.position(), 0);
                saveGame();
            }
        } else if (mode == Mode::About) {
            if (input.back || input.accept) {
                mode = Mode::Menu;
                selectMenuItem(MenuAction::About);
            }
        } else if (mode == Mode::Photo) {
            if (input.photo) {
                sound.play(Cue::MenuChoose);
                leavePhotoMode(Mode::Playing);
            } else if (input.back) {
                leavePhotoMode(Mode::Menu);
                selectMenuItem(MenuAction::Photo);
            } else {
                turnCamera(photo.yaw, photo.pitch, input.dx, input.dy, settings.mouseScale(), settings.invertY);
                if (input.adjust && photo.changeAperture(input.adjust)) {
                    sound.play(Cue::MenuMove);
                    render->resetAccumulation();
                }
                const int focusSteps = input.wheel - input.step;
                if (focusSteps && photo.changeFocus(focusSteps))
                    render->resetAccumulation();
                if (input.zoom && photo.zoom(input.zoom))
                    render->resetAccumulation();
                if (input.focusPick || input.fire) {
                    photo.autofocus(scene, station, player.position(), normalize(photo.view(aspect).forward));
                    photo.notice = std::format("FOCUS {:.1f} M", photo.focus);
                    photo.noticeLife = 1.6f;
                    sound.play(Cue::MenuMove);
                    render->resetAccumulation();
                }
                if (input.snapshot || input.accept)
                    takePhotoSnapshot = true;
            }
        } else if (mode == Mode::Ending) {
            if (input.back || input.accept) {
                restart();
                begun = false;
                mode = Mode::Menu;
                lines = mainMenu().labels();
                chosen = 0;
            }
        } else if (run.active() && !station.match && (station.dead || station.complete)) {
            // Fade and results are advanced by the fixed-step challenge clock.
        } else if (station.dead && !station.match) {
            // The player has been killed: once the picture has gone dark, Enter goes back to the menu.
            if (station.fade >= 1 && (input.accept || input.back)) {
                restart();
                begun = false;
                mode = Mode::Menu;
                lines = mainMenu().labels();
                chosen = 0;
            }
        } else if (station.complete) {
            // A level is over. Once the picture has gone dark, Enter leads on to the next level, and from
            // the last one to the page that sums the game up.
            if (station.fade >= 1 && (input.accept || input.back)) {
                if (station.level() + 1 < kLevels) {
                    const Arrival &next = kArrivals[static_cast<std::size_t>(station.level() + 1)];
                    station.advance();
                    enterLevel(station.level());
                    player.arrive(next.feet, next.yaw);
                    saveGame();
                } else
                    mode = Mode::Ending;
            }
        } else if (input.photo && canPhoto) {
            sound.play(Cue::MenuChoose);
            enterPhotoMode();
        } else if (input.back && !capture) {
            mode = Mode::Menu;
            lines = mainMenu().labels();
            chosen = 0;
        }
        if (canSave && previousMode == Mode::Playing && mode == Mode::Menu)
            thumbnail();
        if (settingsDirty && !capture) {
            const bool failed = !settings.save(saveDir);
            if (failed && !settingsSaveFailed)
                warnSave("COULD NOT SAVE SETTINGS");
            settingsSaveFailed = failed;
        }
        const bool playing = mode == Mode::Playing;
        const bool photoMode = mode == Mode::Photo;
        if ((playing || photoMode) && previousMode != mode && !capture)
            window.captureMouseIfFocused();
        // Behind the first menu the camera turns slowly at the start of the level.
        if (playing && !station.dead)
            player.look(input.dx, input.dy, settings.mouseScale(), settings.invertY);
        else if (!begun)
            player.look(25 * dt, 0);
        const auto held = [&](HeldKey key) { return !capture && bindings.held(key); };
        if (playing && held(HeldKey::Map))
            state.flags |= kMapOverview;
        else
            state.flags &= ~kMapOverview;
        auto controls = MovementInput::read(held);
        controls.walker.strafe = std::clamp(controls.walker.strafe + bindings.strafe, -1.f, 1.f);
        controls.walker.advance = std::clamp(controls.walker.advance + bindings.advance, -1.f, 1.f);
        const Movement move = playing && !station.complete && !station.dead ? controls.walker : Movement{};

        // ---- Simulation at a fixed step ------------------------------------------
        const Vec3 old = player.position();
        const bool previouslyWet = player.wading();
        const unsigned beforeRipples = scene.rippleHead;
        const float beforePump = station.pumpSeconds;
        const auto beforeLifts = station.lift;
        const auto outcome = loop.advance(session, scene, move, playing && input.jump, playing ? dt : 0.f,
                                          playing && previousMode == Mode::Playing ? wallSeconds - dt : 0.);
        if (outcome != StepResult::Playing) {
            mode = outcome == StepResult::Reward      ? Mode::Reward
                   : outcome == StepResult::MatchOver ? Mode::Results
                                                      : Mode::RunResults;
            chosen = 0;
        }
        const Vec3 p = player.position();
        const float moved = length(p - old);
        // The camera is blended between the last two physics steps, and moves with the body.
        const CameraView upright = player.view(aspect, loop.interpolation(), settings.tanHalfVerticalFov());
        bool footstep = false;
        if (playing && !scene.freezeFx && !station.dead) {
            station.sway(input.dx, input.dy, dt, player.grounded(), player.verticalSpeed());
            footstep = feedback.walk(sound, scene, player, station, upright, move.walk, dt);
        }
        const CameraView playerView = settings.cameraMotion ? feedback.sway(upright) : upright;
        if (photoMode) {
            controls.fly(photo, scene, station, aspect, dt);
        }
        if (cameraCapture && count == 0) {
            const auto &camera = opt.cameras[shot];
            photo.eye = camera.eye;
            photo.yaw = camera.yaw;
            photo.pitch = camera.pitch;
            photo.fov = camera.fov;
        }
        const CameraView v = photoMode || cameraCapture ? photo.view(aspect) : playerView;

        if (playing && !station.dead && input.use && run.openShop(scene, p)) {
            mode = Mode::Reward;
            chosen = 0;
        }
        if (std::exchange(run.siren, false))
            sound.play(Cue::Siren);
        const bool fieldUse = playing && !station.dead && run.field() && input.use;
        if (fieldUse && run.interact(scene, p)) {
            sound.play(Cue::Gate);
            if (run.finished) {
                mode = Mode::RunResults;
                chosen = 0;
            }
        }
        const bool atPour = playing && !run.field() && !run.waves() && station.atPourControl(scene, v);
        if (atPour && input.use && station.startPour(scene, v))
            sound.play(Cue::Gate);
        const bool atPump = playing && !run.field() && !run.waves() && station.atPump(scene, v);
        if (atPump && input.use)
            station.usePump(scene, v);
        bool atTerminal = false;
        if (playing && !run.field() && !run.waves()) {
            for (const Vec3 screen : scene.terminals) {
                const Vec3 delta = screen - v.eye;
                const float range = length(delta);
                if (range > 2.65f || dot(normalize(delta), normalize(v.forward)) < .83f ||
                    scene.castRay(v.eye, normalize(delta), range) < range - .08f)
                    continue;
                atTerminal = true;
                if (input.use) {
                    auto &page = scene.activeTerminal;
                    const bool same = Vec3{page.x, page.y, page.z} == screen;
                    page = {screen.x, screen.y, screen.z, same && page.w > 0 ? 0.f : 1.f};
                    render->resetAccumulation();
                    sound.play(Cue::MenuChoose);
                }
                break;
            }
        }
        // ---- Combat ---------------------------------------------------------------
        if (playing && !scene.freezeFx) {
            bool changed = input.weapon && station.select(static_cast<Weapon>(input.weapon - 1));
            changed |= input.wheel != 0 && station.cycleWeapon(input.wheel);
            changed |= input.quickSwap && station.quickSwitch();
            if (changed) {
                sound.play(Cue::MenuMove);
                triggerMemory = 0;
            }
        }
        // An automatic weapon fires for as long as the button is held. With the others, a press that comes a moment
        // before the weapon is ready still counts. The click that closes a menu does not.
        const bool pressed = input.fire && previousMode == Mode::Playing;
        triggerMemory = pressed ? kTriggerMemory : std::max(0.f, triggerMemory - dt);
        const bool trigger = playing && mode == Mode::Playing &&
                             (triggerMemory > 0 || (gunOf(station.loadout.weapon).automatic && window.captured() &&
                                                    held(HeldKey::Fire)));
        const bool fired = trigger && station.fire(scene, playerView);
        if (fired)
            triggerMemory = 0;
        if (playing)
            player.punch(std::exchange(station.recoil, 0.f));
        station.hold(scene, playerView, !photoMode && !cameraCapture);
        const int room = sectorAt(v.eye);
        feedback.update(sound, station, scene, v, dt, fired, playing, beforePump, beforeLifts);

        // ---- Clocks ----------------------------------------------------------------
        // Everything animated advances in 60 Hz steps and stands still in Photo Mode or while a still capture converges.
        // The wave simulation of the intake channel only runs where the channel can be seen.
        state.waveSteps = 0;
        if (!scene.freezeFx && playing) {
            state.playerEye = playerView.eye;
            waveClock += dt;
            const unsigned steps = std::min(kMaxAnimationSteps, static_cast<unsigned>(waveClock * kAnimationHz));
            waveClock -= float(steps) / kAnimationHz;
            state.time = std::fmod(state.time + float(steps) / kAnimationHz, kAnimationPeriod);
            state.rotorAngle = std::fmod(state.rotorAngle + kTurbineSpeed * float(steps) / kAnimationHz, tau);
            if (adjoining(room, sector::intake)) {
                state.waveSteps = steps;
                stepSplash = std::max(0.f, stepSplash - dt);
                if (player.wading() && (!previouslyWet || (moved > .0001f && stepSplash == 0))) {
                    pendingSplash = {p.x, p.z, previouslyWet ? .061f : .12f, 0};
                    stepSplash = .31f;
                }
                if (fired)
                    if (const auto target = aimAtPool(scene, v))
                        pendingSplash = {target->x, target->z, .13f, 0};
            }
        }

        // ---- Frame state ---------------------------------------------------------
        std::uint32_t photoMask = 0;
        if (photoMode) {
            const bool outsideBody = !station.dead && photo.outsidePlayer(playerView.eye, player.position().y);
            photoMask = outsideBody ? kPhotoBodyShown : kPhotoHideSelf;
            state.flags = (state.flags & ~(kPhotoBodyShown | kPhotoHideSelf | kPhotoHud | kHudHidden)) | photoMask |
                          kPhotoHud | (photo.pathTraced ? kPathTraced : 0u) | (photo.hudHidden ? kHudHidden : 0u);
        } else {
            state.flags &= ~(kPhotoBodyShown | kPhotoHideSelf | kPhotoHud);
        }
        // Anything that changes the picture restarts the path tracer's accumulation.
        if (length(v.eye - lastEye) > .000001f || length(v.forward - lastForward) > .000001f ||
            length(v.up - lastUp) > .000001f || input.dx != 0 || input.dy != 0 || state.lift != station.lift ||
            room != state.room || state.revision != scene.revision || state.time != lastTime ||
            state.rotorAngle != lastRotorAngle || scene.machineTime != lastMachineTime ||
            scene.cableAngle != lastCableAngle || scene.brokenLights != lastBrokenLights ||
            scene.openPods != lastOpenPods || (!photoMode && feedback.takingDamage()) || photoMask != lastPhotoMask)
            render->resetAccumulation();
        lastPhotoMask = photoMask;
        lastEye = v.eye;
        lastForward = v.forward;
        lastUp = v.up;
        lastTime = state.time;
        lastRotorAngle = state.rotorAngle;
        lastMachineTime = scene.machineTime;
        lastCableAngle = scene.cableAngle;
        lastBrokenLights = scene.brokenLights;
        lastOpenPods = scene.openPods;
        HudContext{room, playing, photoMode, atPour, atPump, atTerminal}.present(state, session, scene, photo,
                                                                                 noticeLife > 0 ? notice : "");
        state.language = settings.language;
        state.uiScale = settings.uiScale * .01f;
        state.framesPerSecond = settings.showFps ? framesPerSecond : 0;
        state.brightness = static_cast<std::uint32_t>(settings.brightness);
        state.crosshair = static_cast<std::uint32_t>(settings.crosshair);
        state.aaMode = static_cast<std::uint32_t>(settings.effectiveAa());
        state.renderScale = static_cast<std::uint32_t>(settings.renderScale);
        if (!capture)
            session.countKills();
        const bool enteringResults = previousMode != mode && (mode == Mode::Results || mode == Mode::RunResults);
        if (enteringResults && !capture) {
            session.record_result();
            saveRecords();
        }
        if (mode == Mode::Reward && previousMode != Mode::Reward && !capture) {
            records.record(run, run.score(), false, false);
            saveRecords();
            sound.play(Cue::Protect);
        }
        if (mode == Mode::Menu && previousMode != Mode::Menu)
            saveRecords();
        MenuPage{mode, chosen, begun, modifier, pending}.present(state, mainMenu(), session, std::move(lines),
                                                                 noticeLife > 0 ? notice : "");
        state.useKey = bindings.useKey();
        if (state.flags & kHelpShown)
            state.manual = bindings.manual();
        state.preview = nullptr;
        if (mode == Mode::Slots) {
            state.lines = slots.rows();
            state.menuHeading = slots.saving ? "SAVE GAME" : "LOAD GAME";
            if (slots.saving) {
                state.lines.erase(state.lines.begin(), state.lines.begin() + 2);
                state.chosen -= 2;
            }
            state.preview = slots.preview(chosen);
            state.prompt = slots.confirm    ? "ENTER - OVERWRITE   ESC - CANCEL"
                           : noticeLife > 0 ? notice
                           : canSave        ? "LEFT RIGHT - SAVE / LOAD    ENTER - CHOOSE"
                                            : "ENTER - LOAD   ESC - BACK";
        }
        if (mode == Mode::Controls) {
            state.menuHeading = "CONTROLS";
            state.lines = bindings.lines();
            state.prompt = bindings.listening ? "PRESS A KEY    ESC - CANCEL" : "ENTER - REBIND    ESC - BACK";
        }
        feedback.present(state, playerView, photoMode);
        state.dofAperture = photoMode ? photo.aperture() : 0.f;
        state.dofFocus = photoMode ? photo.focus : 5.f;
        state.photoSamples = render->samplesPerPixel() + 1u;
        state.photoLens = photoMode ? photo.lensLabel() : "";

        // ---- Sound --------------------------------------------------------------------
        SceneryMix sceneryMix{state.time};
        if (playing && !capture && !scene.freezeFx) {
            const Vec3 right = normalize(playerView.right);
            for (const auto &source : scene.emitters) {
                if (source.podId >= 0 && (scene.openPods & (1ull << source.podId)))
                    continue;
                const Vec3 offset = source.position - playerView.eye;
                const float distance = length(offset);
                const float gain = source.attenuation(distance);
                if (gain > 0) {
                    const float heard = station.soundTransmission(scene, source.position, playerView.eye);
                    sceneryMix.add(source.loop, gain * heard, dot(offset, right) / std::max(.5f, distance));
                }
            }
        }
        sound.ambience(room, sceneryMix, Acoustics::of(sectors[static_cast<std::size_t>(room)]));
        sound.music(playing ? 1 + station.level() : 0);
        if (pendingSplash.z > 0 && state.waveSteps)
            sound.play(Cue::Splash);
        for (const PoolSurface &water : scene.pools) {
            if (water.room != room)
                continue;
            const bool inside = std::abs(p.x - water.center.x) < water.w && std::abs(p.z - water.center.z) < water.d;
            if (footstep && inside && p.y < water.center.y + .06f)
                scene.disturb(p, .24f);
            if (fired && disturbFromView(scene, water, v))
                render->resetAccumulation();
        }
        if (scene.rippleHead != beforeRipples && !footstep) {
            const auto &wave = scene.ripples[(scene.rippleHead - 1) % scene.ripples.size()];
            sound.play(wave.w < .20f ? Cue::Trickle : Cue::Splash);
        }
        state.splash = pendingSplash;

        // ---- Render ----------------------------------------------------------------
        const bool computeTracer = settings.usesComputeBvh(renderCaps());
        state.flags = (state.flags & ~(kComputeBvh | kRayLight)) | (computeTracer ? kComputeBvh : 0u) |
                      (settings.usesIndirectLight(renderCaps()) ? kRayLight : 0u);
        state.seconds = dt;
        FrameState renderState = state;
        if (takePhotoSnapshot)
            renderState.flags |= kHudHidden;
        bool presented = false;
        try {
            presented = render->render(v, {size.width, size.height}, renderState);
        } catch (const std::exception &e) {
            // A lost device or a failing driver on the hardware path: carry on with the compute tracer.
            if (!context->hasHardwareRayTracing())
                throw;
            switchToCompute(e.what(), !computeTracer);
            makeRenderer();
            window.endProgress();
            resetFrameState();
            continue;
        }
        if (presented && !computeTracer && health.probing() && ++probeFrames >= kProbeFrames)
            health.confirm();
        if (presented) {
            if (takePhotoSnapshot) {
                int shotNumber = 0;
                const auto shotPath = nextPhotoScreenshotPath(saveDir, shotNumber);
                try {
                    render->captureBmp(shotPath);
                    sound.play(Cue::MenuChoose);
                    photo.notice = std::format("SAVED SHOT-{:04}.BMP", shotNumber);
                    photo.noticeLife = 3.5f;
                } catch (const std::exception &) {
                    photo.notice = "COULD NOT SAVE SCREENSHOT";
                    photo.noticeLife = 3.5f;
                }
            }
            if (state.waveSteps)
                pendingSplash = {};
            if (benchmark)
                benchmark->frame(now);
            ++displayFrames;
            ++count;
            if (capture && count == static_cast<unsigned>(opt.frames)) {
                render->captureBmp(opt.capturePath(shot));
                std::println("{} | {} x {} | {} frames | {} | {}", context->deviceName(), size.width, size.height,
                             count, pathTraced ? "path tracing" : "ray tracing",
                             computeTracer ? "compute BVH" : "hardware RT");
                ++shot;
                if (shot < opt.benchmarkLevels.size()) {
                    benchmark->report();
                    const auto level = opt.benchmarkLevels[shot];
                    if (scene.loadedLevel == level)
                        benchmark.emplace();
                    enterLevel(level);
                    const auto &arrival = kArrivals[level];
                    player.arrive(arrival.feet, arrival.yaw);
                    // Populate the new level even if the previous capture was frozen.
                    scene.freezeFx = false;
                    station.tick(scene, player.position(), 0);
                    resetFrameState();
                } else if (shot >= std::max(opt.cameras.size(), opt.menus.size())) {
                    if (benchmark)
                        benchmark->report();
                    return;
                }
                if (!opt.menus.empty())
                    showCaptureMenu(opt.menus[shot]);
                count = 0;
                render->resetAccumulation();
                render->resetHistory();
            }
        }
        const int occupied = sectorAt(player.position());
        if (checkpoint && (now >= nextSave || occupied != savedRoom)) {
            if (now >= nextSave)
                saveRecords();
            saveGame();
            savedRoom = occupied;
            nextSave = now + kAutosaveInterval;
        }
        if (!capture && now - report > std::chrono::milliseconds(600)) {
            const float elapsed = std::chrono::duration<float>(now - report).count();
            const auto effectiveAa = settings.effectiveAa();
            const std::wstring aaSuffix =
                pathTraced ? (renderState.renderScale < 100 ? std::format(L" / {}%", renderState.renderScale) : L"")
                : renderState.renderScale < 100     ? std::format(L" / TSR {}%", renderState.renderScale)
                : effectiveAa == AntiAliasing::Taa  ? L" / TAA"
                : effectiveAa == AntiAliasing::Fxaa ? L" / FXAA"
                                                    : L"";
            const std::wstring renderMode =
                (pathTraced ? std::format(L"PT / {} spp", render->samplesPerPixel()) : std::wstring{L"Live RT"}) +
                aaSuffix + (computeTracer ? L" (compute)" : L"");
            framesPerSecond = static_cast<int>(std::lround(float(displayFrames) / elapsed));
            window.setTitle(std::format(L"Stahlhölle  |  {}  |  {} FPS  |  {}", renderMode, framesPerSecond,
                                        widen(context->deviceName())));
            displayFrames = 0;
            report = now;
        }
    }
    saveGame();
    saveRecords();
    if (checkpoint)
        reportSave(checkpoint->finishSaves());
}
