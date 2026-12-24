// The save slot: a checksummed text file that is replaced atomically, with the previous autosave kept as a backup.
#include "storage/Checkpoint.h"
#include "game/Player.h"
#include "game/Station.h"
#include "world/Scene.h"

#include "platform/windows/Window.h"

#include <shlobj.h> // needs <windows.h>, which Window.h provides

#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "ole32.lib")

#include <algorithm>
#include <cmath>
#include <condition_variable>
#include <cstdint>
#include <format>
#include <fstream>
#include <iomanip>
#include <limits>
#include <locale>
#include <mutex>
#include <sstream>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <type_traits>
#include <utility>

namespace fs = std::filesystem;

namespace {
constexpr auto kFolder = "Stahlhoelle";
constexpr std::string_view kSignature = "STAHLHOELLE";
constexpr int kVersion = 24; // Raise this with every change to the fields or to the generated campaigns.
constexpr std::size_t kMaxSaveBytes = 8 * 1024 * 1024;

// FNV-1a.
std::uint32_t checksum(std::string_view bytes) {
    std::uint32_t h = 2166136261u;

    for (const unsigned char c : bytes) {
        h ^= c;
        h *= 16777619u;
    }

    return h;
}

fs::path suffix(fs::path file, const wchar_t *ending) {
    file += ending;
    return file;
}
} // namespace

fs::path Checkpoint::userDirectory() {
    if (const DWORD size = GetEnvironmentVariableW(L"STAHLHOELLE_SAVE_DIR", nullptr, 0)) {
        std::wstring path(size, L'\0');
        DWORD n = GetEnvironmentVariableW(L"STAHLHOELLE_SAVE_DIR", path.data(), size);

        if (n && n < size) {
            path.resize(n);
            return {path};
        }
    }

    PWSTR dir = nullptr;

    if (FAILED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &dir)))
        return {};

    const fs::path root(dir);
    CoTaskMemFree(dir);
    return root / kFolder;
}

bool Checkpoint::owned() const {
    return lock_ != nullptr;
}

bool Checkpoint::writable() const {
    return owned() && !preserveDamaged_;
}

bool Checkpoint::setAsideDamaged() {
    if (!preserveDamaged_)
        return true;
    if (!owned())
        return false;
    const auto backup = suffix(file_, L".bak");
    std::error_code ec;
    std::wstring ending = L".damaged";
    for (int n = 2; fs::exists(suffix(file_, ending.c_str()), ec) || fs::exists(suffix(backup, ending.c_str()), ec); ++n)
        ending = std::format(L".damaged-{}", n);
    for (const auto &file : {file_, backup}) {
        if (!fs::exists(file, ec))
            continue;
        fs::rename(file, suffix(file, ending.c_str()), ec);
        if (ec)
            return false;
    }
    preserveDamaged_ = useBackup_ = false;
    return true;
}

// Saving and loading walk the same list, so the two cannot drift apart. The level itself is rebuilt on start.
template <class Visit> void Checkpoint::fields(Visit &visit, Player &p, Station &s) {
    visit(p.feet_, p.yaw_, p.pitch_, p.vertical_, p.grounded_, p.stairOffset_, p.ladderDirection_, s.visited,
          s.loadout.health, s.loadout.armour, s.loadout.keys, s.loadout.weapon, s.protection, s.elapsed, s.score.shots,
          s.score.items, s.score.wounds, s.pumpSeconds, s.pourProgress, s.brokenLights_, s.openPods_);
    for (auto &rounds : s.loadout.ammo)
        visit(rounds);
    for (auto &owned : s.loadout.owned)
        visit(owned);
    for (auto &taken : s.taken_)
        visit(taken);
    for (auto &rounds : s.remaining_)
        visit(rounds);
    for (auto &phase : s.phase_)
        visit(phase);
    for (auto &opening : s.opening_)
        visit(opening);
    for (auto &lift : s.lift)
        visit(lift);
}

namespace {
template <class Visit, class T, class F> bool sequence(Visit &visit, std::vector<T> &v, std::size_t limit, F element) {
    auto count = v.size();
    visit(count);
    if (count > limit)
        return false;
    v.resize(count);
    for (auto &item : v)
        element(item);
    return true;
}
struct WorldImage {
    struct Platform {
        float offset, shift;
        Box box;
    };
    std::vector<Placement> placements;
    std::vector<Box> actors, panels;
    std::vector<Platform> platforms;
    gpu::vec4 terminal{};
    std::array<gpu::vec4, 8> ripples{};
    float clock{};
    unsigned head{};
    void capture(const Scene &sc) {
        placements = sc.placements;
        actors.assign(sc.collision.begin() + sc.firstMovingBox, sc.collision.end());
        for (auto id : sc.doorColliders)
            panels.push_back(sc.collision[id]);
        for (auto &l : sc.lifts)
            platforms.push_back({l.offset, l.shift, sc.collision[l.collider]});
        terminal = sc.activeTerminal;
        ripples = sc.ripples;
        clock = sc.rippleClock;
        head = sc.rippleHead;
    }
    template <class V> bool fields(V &v) {
        auto box = [&](Box &b) { v(b.lo, b.hi); };
        v(terminal, clock, head);
        for (auto &w : ripples)
            v(w);
        return sequence(v, placements, 16000,
                        [&](Placement &p) { v(p.shown, p.frame, p.room, p.origin, p.x, p.y, p.z); }) &&
               sequence(v, actors, enemyCount, box) && sequence(v, panels, doorCount, box) &&
               sequence(v, platforms, 500, [&](Platform &l) {
                   v(l.offset, l.shift);
                   box(l.box);
               });
    }
    bool apply(Scene &sc) const {
        if (sc.placements.size() != placements.size() || sc.collision.size() - sc.firstMovingBox != actors.size() ||
            sc.lifts.size() != platforms.size() || panels.size() != doors.size())
            return false;
        for (auto &p : placements)
            if (p.room < -1 || p.room >= std::ssize(sectors))
                return false;
        sc.placements = placements;
        ++sc.revision;
        std::ranges::copy(actors, sc.collision.begin() + sc.firstMovingBox);
        for (std::size_t i = 0; i < panels.size(); ++i)
            sc.collision[sc.doorColliders[i]] = panels[i];
        for (std::size_t i = 0; i < platforms.size(); ++i) {
            auto &l = sc.lifts[i];
            l.offset = platforms[i].offset;
            l.shift = platforms[i].shift;
            l.stepX = l.delta = 0;
            sc.collision[l.collider] = platforms[i].box;
        }
        sc.activeTerminal = terminal;
        sc.ripples = ripples;
        sc.rippleClock = clock;
        sc.rippleHead = head;
        return true;
    }
};
// Keep the text format independent of compiler padding and native enum representations.
template <class IO, class T> void component(IO &io, T &value) {
    using V = std::remove_cvref_t<T>;
    if constexpr (std::is_same_v<V, Vec3>) {
        io(value.x);
        io(value.y);
        io(value.z);
    } else if constexpr (std::is_same_v<V, gpu::vec4>) {
        io(value.x);
        io(value.y);
        io(value.z);
        io(value.w);
    } else if constexpr (std::is_enum_v<V>) {
        auto n = static_cast<unsigned>(value);
        io(n);
        value = static_cast<V>(n);
    } else
        io(value);
}
} // namespace
template <class Visit> bool Checkpoint::simulation(Visit &v, Player &p, Station &s) {
    v(p.punch_, p.poolWading_, p.previousEyeBase_, s.feet_, s.beamFrom_, s.beamEnd_, s.marks_, s.shots_, s.flashHead_,
      s.packHead_, s.sinceShot_, s.spin_, s.speed_, s.scald_, s.spare_, s.briefed_, s.placed_, s.messageLife_, s.recoil,
      s.message, s.fade, s.dead, s.complete);
    for (auto &e : s.garrison_.enemies_) {
        e.fields(v);
        if (e.mode >= Garrison::Mode::Count || !sequence(v, e.way, 16000, [&](Vec3 &at) { v(at); }))
            return false;
    }
    for (auto &b : s.garrison_.projectiles_) {
        b.fields(v);
        if (b.owner >= Kind::Count)
            return false;
    }
    for (auto &m : s.missiles_)
        v(m.position, m.velocity, m.life, m.trail, m.grenade);
    for (auto &b : s.packs_) {
        v(b.at, b.kind, b.lies);
        if (b.kind >= Kind::Count)
            return false;
    }
    for (auto &f : s.flashes_)
        v(f.at, f.rgb, f.life, f.span);
    if (!sequence(v, s.detonations_, 2048, [&](Vec3 &at) { v(at); }) ||
        !sequence(v, s.trodden_, enemyCount, [&](Vec3 &at) { v(at); }))
        return false;
    if (!sequence(v, s.props_.items_, 4000, [&](auto &item) {
            auto &b = item.body;
            v(item.y, item.fall, item.health, item.fuse, item.gone, b.p.x, b.p.z, b.v.x, b.v.z, b.angle, b.w,
              b.sleepTimer, b.sleeping);
        }))
        return false;
    if (!sequence(v, s.props_.shards, 4000, [&](auto &shard) { v(shard.first, shard.second); }))
        return false;
    auto &cache = s.props_.world_.warm_;
    using Entry = std::pair<std::uint64_t, physics::ContactWorld::Warm>;
    std::vector<Entry> contacts(cache.begin(), cache.end());
    std::ranges::sort(contacts, {}, &Entry::first);
    if (!sequence(v, contacts, 20000, [&](Entry &entry) {
            auto &[id, w] = entry;
            v(id, w.normal.x, w.normal.z);
            for (auto &impulse : w.impulses)
                v(impulse.x, impulse.z);
        }))
        return false;
    cache.clear();
    cache.insert(contacts.begin(), contacts.end());
    auto &e = s.effects_;
    v(e.stainHead_, e.dropHead_, e.steps_, e.tread_, e.stride_, e.treadFluid_, e.puffHead_, e.sparkHead_, e.chunkHead_,
      e.seed_);
    for (auto &d : e.stains_)
        v(d.point, d.normal, d.prop, d.size, d.print, d.collider, d.surfaceOrigin, d.heading, d.fluid);
    for (auto &d : e.drops_)
        v(d.at, d.velocity, d.life, d.fluid);
    for (auto &d : e.sparks_)
        v(d.at, d.velocity, d.life);
    for (auto &d : e.puffs_)
        v(d.at, d.velocity, d.age, d.life, d.size, d.growth, d.from, d.to);
    for (auto &d : e.chunks_)
        v(d.at, d.velocity, d.life, d.turn, d.spin, d.frame);
    const auto known = [](const auto &spill) { return spill.fluid < WoundFluid::Count; };
    return e.treadFluid_ < WoundFluid::Count && std::ranges::all_of(e.stains_, known) &&
           std::ranges::all_of(e.drops_, known);
}

struct Checkpoint::Snapshot {
    unsigned seed = campaignSeed;
    Difficulty skill = difficulty;
    Player player;
    Station station;
    WorldImage world;

    Snapshot(const Player &p, const Station &s) : player(p), station(s) {
        world.capture(*s.props_.scene_);
        station.props_.scene_ = nullptr;
    }
};

struct Checkpoint::Writer {
    std::mutex mutex;
    std::condition_variable changed;
    std::unique_ptr<Snapshot> current, queued;
    std::optional<bool> result;
    bool stopping{};
    std::thread thread;

    explicit Writer(Checkpoint &slot) : thread([this, &slot] {
        std::unique_lock lock(mutex);
        for (;;) {
            changed.wait(lock, [&] { return current || stopping; });
            if (!current)
                return;
            auto &snapshot = *current;
            lock.unlock();
            bool ok = false;
            try {
                ok = slot.writeSnapshot(snapshot);
            } catch (const std::exception &) {
                // Surface encoding and disk failures through the normal save warning.
            }
            lock.lock();
            result = ok;
            auto completed = std::move(current);
            current = std::move(queued);
            lock.unlock();
            changed.notify_all();
            completed.reset();
            lock.lock();
        }
    }) {}

    ~Writer() {
        {
            std::lock_guard lock(mutex);
            stopping = true;
        }
        changed.notify_one();
        thread.join();
    }
};

Checkpoint::Checkpoint(const fs::path &dir, Rebuild rebuild) : rebuild_(std::move(rebuild)) {
    if (dir.empty())
        return;
    file_ = dir / L"base.sav";
    std::error_code ec;
    fs::create_directories(dir, ec);
    if (ec)
        return;
    // Held without sharing for as long as this instance lives: a second copy of the game cannot open it.
    HANDLE handle = CreateFileW((dir / L"base.lock").c_str(), GENERIC_WRITE, 0, nullptr, OPEN_ALWAYS,
                                FILE_ATTRIBUTE_NORMAL, nullptr);
    if (handle != INVALID_HANDLE_VALUE)
        lock_ = handle;
}

Checkpoint::~Checkpoint() {
    writer_.reset(); // Drain the writer before releasing the slot lock.
    if (lock_)
        CloseHandle(lock_);
}

bool Checkpoint::requestSave(const Player &p, const Station &s) {
    if (s.match || !writable() || !s.props_.scene_)
        return false;
    auto snapshot = std::make_unique<Snapshot>(p, s);
    if (!writer_) {
        try {
            writer_ = std::make_unique<Writer>(*this);
        } catch (const std::system_error &) {
            return false;
        }
    }
    {
        std::lock_guard lock(writer_->mutex);
        auto &target = writer_->current ? writer_->queued : writer_->current;
        target.swap(snapshot);
    }
    writer_->changed.notify_one();
    return true;
}

std::optional<bool> Checkpoint::pollSave() {
    if (!writer_)
        return {};
    std::lock_guard lock(writer_->mutex);
    return std::exchange(writer_->result, std::nullopt);
}

bool Checkpoint::finishSaves() {
    if (!writer_)
        return true;
    std::unique_lock lock(writer_->mutex);
    writer_->changed.wait(lock, [&] { return !writer_->current; });
    return std::exchange(writer_->result, std::nullopt).value_or(true);
}

bool Checkpoint::save(Player &p, Station &s) {
    return requestSave(p, s) && finishSaves();
}

bool Checkpoint::writeSnapshot(Snapshot &snapshot) {
    std::ostringstream values;
    values.imbue(std::locale::classic());
    values << std::setprecision(std::numeric_limits<double>::max_digits10);
    bool finite = true;
    const auto put = [&](const auto &v) {
        if constexpr (std::is_floating_point_v<std::remove_cvref_t<decltype(v)>>) {
            finite &= std::isfinite(v);
            // A velocity that has decayed into the subnormal range is rest; not every runtime reads such text back.
            values << (std::fpclassify(v) == FP_SUBNORMAL ? 0 : v) << ' ';
        } else if constexpr (std::is_same_v<std::remove_cvref_t<decltype(v)>, std::string>)
            values << std::quoted(v) << ' ';
        else
            values << v << ' ';
    };
    const auto write = [&](auto &...v) { (component(put, v), ...); };
    write(snapshot.seed, snapshot.skill);
    fields(write, snapshot.player, snapshot.station);
    if (!simulation(write, snapshot.player, snapshot.station) || !snapshot.world.fields(write))
        return false;
    // "nan" and "inf" do not load: a simulation that has blown up must not replace a good save.
    if (!finite)
        return false;
    const auto data = std::move(values).str();
    const std::string bytes = std::format("{} {} {}\n{}", kSignature, kVersion, checksum(data), data);
    auto tmp = suffix(file_, L".tmp"), backup = suffix(file_, L".bak");
    HANDLE out = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (out == INVALID_HANDLE_VALUE)
        return false;
    DWORD written = 0;
    bool ok = WriteFile(out, bytes.data(), DWORD(bytes.size()), &written, nullptr) && written == bytes.size() &&
              FlushFileBuffers(out);
    CloseHandle(out);
    if (ok) {
        if (!useBackup_ && GetFileAttributesW(file_.c_str()) != INVALID_FILE_ATTRIBUTES)
            ok = ReplaceFileW(file_.c_str(), tmp.c_str(), backup.c_str(), 0, nullptr, nullptr) != FALSE;
        else
            ok = MoveFileExW(tmp.c_str(), file_.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != FALSE;
    }
    if (ok)
        useBackup_ = false;
    else {
        std::error_code ignored;
        fs::remove(tmp, ignored);
    }
    return ok;
}

bool Checkpoint::restore(const fs::path &file, Player &player, Station &station, Scene &scene) {
    std::error_code ec;
    auto size = fs::file_size(file, ec);
    if (ec || !size || size > kMaxSaveBytes)
        return false;
    std::ifstream in(file, std::ios::binary);
    std::string bytes(size, '\0');
    if (!in.read(bytes.data(), std::streamsize(size)))
        return false;
    auto split = bytes.find('\n');
    if (split == bytes.npos)
        return false;
    const std::string payload = bytes.substr(split + 1);
    if (std::string_view{bytes}.substr(0, split) != std::format("{} {} {}", kSignature, kVersion, checksum(payload)))
        return false;
    std::istringstream values(payload);
    values.imbue(std::locale::classic());
    // Everything is read and checked on copies: a rejected file leaves the running game untouched.
    Player p;
    Station s;
    bool valid = true;
    auto scalar = [&](auto &v) {
        if constexpr (std::is_same_v<std::remove_cvref_t<decltype(v)>, std::string>)
            values >> std::quoted(v);
        else
            values >> v;
        if constexpr (std::is_floating_point_v<std::remove_reference_t<decltype(v)>>)
            valid &= std::isfinite(v) && std::abs(v) < 1.e9;
    };
    auto read = [&](auto &...v) { (component(scalar, v), ...); };
    unsigned savedSeed = 0;
    Difficulty savedSkill = Difficulty::Normal;
    WorldImage image;
    read(savedSeed, savedSkill);
    if (savedSkill > Difficulty::Hell)
        return false;
    fields(read, p, s);
    if (!simulation(read, p, s) || !image.fields(read) || !values || !valid)
        return false;
    values >> std::ws;
    if (!values.eof())
        return false;
    if (p.ladderDirection_ < -1 || p.ladderDirection_ > 1 || s.loadout.weapon >= Weapon::Count ||
        !s.loadout.owned[static_cast<std::size_t>(s.loadout.weapon)] || s.loadout.armour < 0 ||
        s.loadout.armour > kArmourSuit || (s.loadout.keys >> kLevels) != 0 || (s.brokenLights_ >> kLevels) != 0 ||
        s.elapsed < 0 || s.pumpSeconds < 0 || s.pumpSeconds > Station::pumpCycle || s.pourProgress < 0 ||
        s.pourProgress > 1 ||
        !s.loadout.owned[static_cast<std::size_t>(Weapon::Axe)] || s.loadout.health <= 0 ||
        s.loadout.health > kMaxHealth || s.protection < 0 || s.protection > 30 ||
        std::ranges::any_of(s.phase_, [](float phase) { return phase < 0 || phase > 1; }))
        return false;
    for (std::size_t i = 0; i < supplies.size(); ++i)
        if (s.loadout.ammo[i] < 0 || s.loadout.ammo[i] > supplies[i].most)
            return false;
    const auto apply = [&] {
        return (scene.pods.size() >= Scene::kMaxPods || (s.openPods_ >> scene.pods.size()) == 0) &&
               s.garrison_.plausible() && s.props_.items_.size() == scene.props.size() && image.apply(scene);
    };
    if (savedSeed == campaignSeed && savedSkill == difficulty) {
        if (!apply())
            return false;
    } else {
        if (!rebuild_)
            return false;
        // A well-formed file can still reference objects absent from its regenerated map.
        // Keep the live simulation resumable if this slot and its backup both fail.
        const auto oldSeed = campaignSeed;
        const auto oldSkill = difficulty;
        WorldImage previous;
        previous.capture(scene);
        const auto oldFlashes = scene.flashes;
        const float oldDepth = scene.pump.depth;
        const float oldPour = scene.casting.depth;
        const float oldMachineTime = scene.machineTime;
        bool applied = false;
        try {
            rebuild_(savedSeed, savedSkill, p.position());
            applied = apply();
        } catch (const std::logic_error &) {
            // There is no such campaign.
        }
        if (!applied) {
            rebuild_(oldSeed, oldSkill, player.position());
            if (!previous.apply(scene))
                throw std::logic_error("Could not reconstruct the active campaign");
            scene.flashes = oldFlashes;
            scene.machineTime = oldMachineTime;
            scene.setPumpDepth(oldDepth);
            scene.setPour(oldPour);
            return false;
        }
    }
    auto saved = std::exchange(s.props_.items_, {});
    s.props_.prepare(scene);
    for (std::size_t i = 0; i < saved.size(); ++i) {
        auto &item = saved[i];
        auto body = s.props_.items_[i].body;
        body.p = item.body.p;
        body.v = item.body.v;
        body.w = item.body.w;
        body.angle = item.body.angle;
        body.sleepTimer = item.body.sleepTimer;
        body.sleeping = item.body.sleeping;
        item.body = body;
    }
    s.props_.items_ = std::move(saved);
    scene.flashes.clear();
    scene.brokenLights = s.brokenLights_;
    scene.openPods = s.openPods_;
    scene.cableAngle = 0;
    scene.machineTime = s.elapsed;
    scene.setPumpDepth(s.pumpDepth());
    scene.setPour(s.pourProgress);
    ++scene.revision;
    station = std::move(s);
    player = p;
    return true;
}

Checkpoint::Resume Checkpoint::load(Player &p, Station &s, Scene &sc) {
    // Loading must wait for a stable file, but the UI owns the completion notification.
    if (writer_) {
        std::unique_lock lock(writer_->mutex);
        writer_->changed.wait(lock, [&] { return !writer_->current; });
    }
    if (file_.empty())
        return Resume::fresh;
    if (restore(file_, p, s, sc)) {
        preserveDamaged_ = useBackup_ = false;
        return Resume::loaded;
    }
    auto backup = suffix(file_, L".bak");
    if (restore(backup, p, s, sc)) {
        useBackup_ = true;
        preserveDamaged_ = false;
        return Resume::backup;
    }
    std::error_code ec;
    if (fs::exists(file_, ec) || fs::exists(backup, ec)) {
        preserveDamaged_ = true;
        return Resume::damaged;
    }
    return Resume::fresh;
}
