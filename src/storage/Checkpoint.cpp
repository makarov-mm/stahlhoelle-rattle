// The save slot: a checksummed file that is replaced atomically, with the previous autosave kept as a backup.
#include "storage/Checkpoint.h"
#include "game/Player.h"
#include "game/Station.h"
#include "platform/RattleLink.h"
#include "world/Scene.h"

#include "platform/windows/Window.h"

#include <shlobj.h> // needs <windows.h>, which Window.h provides

#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "ole32.lib")

#include <algorithm>
#include <condition_variable>
#include <cstdint>
#include <format>
#include <fstream>
#include <mutex>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <utility>

namespace fs = std::filesystem;

namespace {
constexpr auto kFolder = "Stahlhoelle";
constexpr std::string_view kSignature = "STAHLHOELLE";
constexpr int kVersion = 26; // Raise this with every change to the fields, to saved.rs or to the generated campaigns.
constexpr std::size_t kMaxSaveBytes = 8 * 1024 * 1024;

// FNV-1a.
std::uint32_t checksum(std::span<const std::uint8_t> bytes) {
    std::uint32_t h = 2166136261u;

    for (const std::uint8_t c : bytes) {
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

namespace {
// Visits the length of a list and its entries. Returns false if it is longer than any can be.
template <class Visit, class List, class Entry>
bool sequence(Visit &visit, List &list, std::size_t limit, Entry entry) {
    auto count = static_cast<unsigned>(list.size());
    visit(count);
    if (count > limit)
        return false;
    list.resize(count);
    for (auto &it : list)
        entry(it);
    return true;
}

// What the renderer keeps of a level: marks, wreckage and everything else that has been put somewhere.
struct WorldImage {
    std::vector<Placement> placements;
    gpu::vec4 terminal{};
    std::array<gpu::vec4, 8> ripples{};
    float clock{};
    unsigned head{};

    WorldImage() = default;
    explicit WorldImage(const Scene &scene)
        : placements(scene.placements), terminal(scene.activeTerminal), ripples(scene.ripples),
          clock(scene.rippleClock), head(scene.rippleHead) {}

    bool fields(auto &visit) {
        const auto point = [&](gpu::vec4 &p) { visit(p.x, p.y, p.z, p.w); };
        point(terminal);
        std::ranges::for_each(ripples, point);
        visit(clock, head);
        return sequence(visit, placements, 16000,
                        [&](Placement &p) { visit(p.shown, p.frame, p.room, p.origin, p.x, p.y, p.z); });
    }

    bool apply(Scene &scene) const {
        const auto known = [](const Placement &p) { return p.room >= -1 && p.room < std::ssize(sectors); };
        if (scene.placements.size() != placements.size() || !std::ranges::all_of(placements, known))
            return false;
        scene.placements = placements;
        scene.activeTerminal = terminal;
        scene.ripples = ripples;
        scene.rippleClock = clock;
        scene.rippleHead = head;
        ++scene.revision;
        return true;
    }
};
} // namespace

// Saving and loading walk the same list, so the two cannot drift apart. The worker adds what only it knows.
template <class Visit> bool Checkpoint::fields(Visit &visit, Player &p, Station &s) {
    p.fields(visit);
    s.status(visit);
    visit(p.pitch_, p.punch_, p.previousEyeBase_, s.beamFrom_, s.beamEnd_, s.marks_, s.shots_, s.flashHead_,
          s.sinceShot_, s.speed_, s.recoil, s.score.shots, s.score.items, s.score.wounds);
    for (std::size_t room = 0; room < s.visited.size(); ++room) {
        bool seen = s.visited[room];
        visit(seen);
        s.visited.set(room, seen);
    }
    for (auto &f : s.flashes_)
        visit(f.at, f.rgb, f.life, f.span);
    auto &e = s.effects_;
    visit(e.stainHead_, e.dropHead_, e.steps_, e.tread_, e.stride_, e.treadFluid_, e.puffHead_, e.sparkHead_,
          e.chunkHead_, e.seed_);
    for (auto &d : e.stains_)
        visit(d.point, d.normal, d.prop, d.size, d.print, d.collider, d.surfaceOrigin, d.heading, d.fluid);
    for (auto &d : e.drops_)
        visit(d.at, d.velocity, d.life, d.fluid);
    for (auto &d : e.sparks_)
        visit(d.at, d.velocity, d.life);
    for (auto &d : e.puffs_)
        visit(d.at, d.velocity, d.age, d.life, d.size, d.growth, d.from, d.to);
    for (auto &d : e.chunks_)
        visit(d.at, d.velocity, d.life, d.turn, d.spin, d.frame);
    return sequence(visit, s.message, 200, [&](char &letter) { visit(letter); });
}

// Whether a game can be like this. A file can hold anything.
bool Checkpoint::plausible(const Station &s) {
    const Loadout &kit = s.loadout;
    for (std::size_t i = 0; i < supplies.size(); ++i)
        if (kit.ammo[i] < 0 || kit.ammo[i] > supplies[i].most)
            return false;
    return kit.owned[static_cast<std::size_t>(Weapon::Axe)] && kit.owned[static_cast<std::size_t>(kit.weapon)] &&
           kit.health > 0 && kit.health <= kMaxHealth && kit.armour >= 0 && kit.armour <= kArmourSuit &&
           (kit.keys >> kLevels) == 0 && (s.brokenLights_ >> kLevels) == 0 && s.elapsed >= 0 && s.protection >= 0 &&
           s.protection <= 30 && s.pumpSeconds >= 0 && s.pumpSeconds <= Station::pumpCycle && s.pourProgress >= 0 &&
           s.pourProgress <= 1;
}

struct Checkpoint::Writer {
    std::mutex mutex;
    std::condition_variable changed;
    std::optional<rattle::Bytes> current, queued;
    std::optional<bool> result;
    bool stopping{};
    std::thread thread;

    explicit Writer(Checkpoint &slot) : thread([this, &slot] {
        std::unique_lock lock(mutex);
        for (;;) {
            changed.wait(lock, [&] { return current || stopping; });
            if (!current)
                return;
            const auto &game = *current;
            lock.unlock();
            bool ok = false;
            try {
                ok = slot.write(game);
            } catch (const std::exception &) {
                // Surface failures through the normal save warning.
            }
            lock.lock();
            result = ok;
            current = std::exchange(queued, std::nullopt);
            changed.notify_all();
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

bool Checkpoint::requestSave(Player &p, Station &s, const Scene &scene) {
    if (s.match || !writable() || !s.game_)
        return false;
    rattle::Writer game;
    game(campaignSeed, difficulty);
    if (!fields(game, p, s) || !WorldImage(scene).fields(game) || !game.finite)
        return false;
    rattle::Writer request(rattle::Request::Save);
    request(s.game_->id(), scene.twin->id());
    const auto reply = rattle::exchange(request.bytes);
    try {
        game.bytes.append_range(rattle::Reader::reply(reply).rest());
    } catch (const std::runtime_error &) {
        return false; // a simulation that has blown up must not replace a good save
    }
    if (!writer_) {
        try {
            writer_ = std::make_unique<Writer>(*this);
        } catch (const std::system_error &) {
            return false;
        }
    }
    {
        std::lock_guard lock(writer_->mutex);
        (writer_->current ? writer_->queued : writer_->current) = std::move(game.bytes);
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

bool Checkpoint::save(Player &p, Station &s, const Scene &scene) { return requestSave(p, s, scene) && finishSaves(); }

bool Checkpoint::write(const rattle::Bytes &game) {
    std::string bytes = std::format("{} {} {}\n", kSignature, kVersion, checksum(game));
    bytes.append(game.begin(), game.end());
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
    const auto size = fs::file_size(file, ec);
    if (ec || !size || size > kMaxSaveBytes)
        return false;
    std::ifstream in(file, std::ios::binary);
    rattle::Bytes bytes(size);
    if (!in.read(reinterpret_cast<char *>(bytes.data()), std::streamsize(size)))
        return false;
    const auto end = std::ranges::find(bytes, std::uint8_t{'\n'});
    if (end == bytes.end())
        return false;
    const std::span game(end + 1, bytes.end());
    if (std::string(bytes.begin(), end) != std::format("{} {} {}", kSignature, kVersion, checksum(game)))
        return false;
    // Everything is read and checked on copies: a rejected file leaves the running game untouched.
    Player p;
    Station s;
    WorldImage image;
    rattle::Reader from(game);
    unsigned savedSeed{};
    Difficulty savedSkill{};
    try {
        from(savedSeed, savedSkill);
        if (!fields(from, p, s) || !image.fields(from) || !plausible(s))
            return false;
    } catch (const std::runtime_error &) {
        return false;
    }
    const auto apply = [&] {
        if (scene.pods.size() < Scene::kMaxPods && (s.openPods_ >> scene.pods.size()) != 0)
            return false;
        const unsigned id = rattle::Ticket::next();
        rattle::Writer request(rattle::Request::Load);
        request(id, scene.twin->id());
        request.bytes.append_range(from.rest());
        const auto reply = rattle::exchange(request.bytes);
        try {
            rattle::Reader::reply(reply).finish();
        } catch (const std::runtime_error &) {
            return false;
        }
        s.game_ = std::make_unique<rattle::Ticket>(id);
        return image.apply(scene);
    };
    if (savedSeed == campaignSeed && savedSkill == difficulty) {
        if (!apply())
            return false;
    } else {
        if (!rebuild_)
            return false;
        // A well-formed file can still belong to another version of its campaign.
        // Keep the live game resumable if this slot and its backup both fail.
        const auto oldSeed = campaignSeed;
        const auto oldSkill = difficulty;
        const WorldImage previous(scene);
        const auto oldFlashes = scene.flashes;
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
            station.show(scene);
            scene.flashes = oldFlashes;
            scene.machineTime = oldMachineTime;
            return false;
        }
    }
    station = std::move(s);
    player = p;
    station.show(scene);
    scene.flashes.clear();
    scene.cableAngle = 0;
    scene.machineTime = station.elapsed;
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
