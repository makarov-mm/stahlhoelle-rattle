#include "levels/BuildLevel.h"
#include "assets/Actors.h"
#include "assets/AssetCache.h"
#include "assets/SceneryModels.h"
#include "assets/WallPanels.h"
#include "levels/Campaign.h"
#include "levels/ScenePlan.h"
#include "platform/RattleLink.h"
#include "world/Builder.h"

#include <stdexcept>

namespace {
// The worker needs the shape of a swimming fish to know what a shot hits.
void describeFish(const rattle::Ticket &level, const std::vector<Box> &poses) {
    rattle::Writer to(rattle::Request::Fish);
    to(level.id(), static_cast<unsigned>(poses.size()));
    for (const Box &pose : poses)
        to(pose.lo, pose.hi);
    rattle::Reader::reply(rattle::exchange(to.bytes)).finish();
}

Scene assemble(const std::filesystem::path &assets, const std::function<void(float)> &progress, int arenaLevel,
               bool smoothCharacters, LevelView view, const Scene *live) {
    AssetCache local;
    auto &cache = view.cache ? *view.cache : local;
    cache.prepare(assets, smoothCharacters);
    if (view.level < -1 || view.level >= kLevels)
        throw std::invalid_argument("Invalid level view");
    const auto report = [&](float done) {
        if (progress)
            progress(done);
    };
    report(0);
    const ScenePlan plan(view.level, arenaLevel);
    Builder base;
    base.scene.arenaLevel = arenaLevel;
    base.scene.arenaRooms = plan.arenaRooms;
    base.scene.loadedLevel = view.level;
    base.scene.metalDecks = plan.metalDecks;
    plan.build(base);
    Scene scene = base.finish();
    if (live) {
        scene.props = live->props;
    } else {
        scene.props = plan.props;
        plan.populate();
        if (arenaLevel < 0)
            setDifficulty(difficulty, &scene);
    }
    addWallPanels(scene, assets, plan.pictures, cache);
    addSceneryModels(scene, assets, !smoothCharacters, cache);
    // Most of the time goes into the models: their skins are refined and their frames blended.
    const auto fish =
        addActors(scene, assets, smoothCharacters, cache, [&](float done) { report(.06f + .84f * done); });
    report(.9f);
    scene.twin = plan.twin;
    if (!fish.empty())
        describeFish(*scene.twin, fish);
    report(1);
    return scene;
}
} // namespace

Scene buildBase(const std::filesystem::path &assets, const std::function<void(float)> &progress, int arenaLevel,
                bool smoothCharacters, LevelView view) {
    return assemble(assets, progress, arenaLevel, smoothCharacters, view, nullptr);
}

void loadLevelView(Scene &scene, const std::filesystem::path &assets, const std::function<void(float)> &progress,
                   bool smoothCharacters, LevelView view) {
    if (scene.loadedLevel == view.level)
        return;
    auto next = assemble(assets, progress, scene.arenaLevel, smoothCharacters, view, &scene);
    if (next.placements.size() != scene.placements.size() || next.firstMovingBox != scene.firstMovingBox ||
        next.lifts.size() != scene.lifts.size() || next.decorations.size() != scene.decorations.size())
        throw std::logic_error("Level view changed the campaign layout");
    scene.loadedLevel = next.loadedLevel;
    scene.meshes = std::move(next.meshes);
    scene.instances = std::move(next.instances);
    scene.texels = std::move(next.texels);
    scene.twin = std::move(next.twin);
}
