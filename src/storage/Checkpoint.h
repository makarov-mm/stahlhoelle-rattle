#pragma once
#include "levels/Level.h"
#include "platform/RattleLink.h"
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>

class Player;
class Station;
struct Scene;

// A single local game slot. Only the first live instance may update it.
class Checkpoint {
public:
    enum class Resume {
        fresh, // no save
        loaded,
        backup, // the save was unreadable; the previous autosave was restored
        damaged // neither could be read; both are kept until confirmNewGame()
    };

    // Generates another campaign and loads the level that the given place belongs to.
    using Rebuild = std::function<void(unsigned seed, Difficulty, Vec3 feet)>;
    // An empty directory gives a slot that never loads or saves.
    explicit Checkpoint(const std::filesystem::path &directory, Rebuild rebuild = {});
    ~Checkpoint();
    Checkpoint(const Checkpoint &) = delete;
    Checkpoint &operator=(const Checkpoint &) = delete;

    // The user's application-data folder, or STAHLHOELLE_SAVE_DIR if set.
    [[nodiscard]] static std::filesystem::path userDirectory();
    [[nodiscard]] Resume load(Player &, Station &, Scene &);

    // False if the slot is not writable, the state is not finite or the file could not be replaced.
    bool save(Player &, Station &, const Scene &);
    // At most one write in flight and one more recent game waiting to replace it on disk.
    bool requestSave(Player &, Station &, const Scene &);
    std::optional<bool> pollSave();
    [[nodiscard]] bool finishSaves();
    [[nodiscard]] bool writable() const;
    // True for the one live instance that may write to the profile, even while a damaged save is being preserved.
    [[nodiscard]] bool owned() const;

    // Allows a damaged save to be overwritten.
    void confirmNewGame() { preserveDamaged_ = false; }
    // Renames a damaged save and its backup, so that another game can use the slot without destroying them.
    bool setAsideDamaged();

private:
    struct Writer;
    std::unique_ptr<Writer> writer_;
    bool write(const rattle::Bytes &game);
    std::filesystem::path file_;
    void *lock_{};
    bool preserveDamaged_{}, useBackup_{};
    template <class Visit> static bool fields(Visit &, Player &, Station &);
    [[nodiscard]] static bool plausible(const Station &);
    Rebuild rebuild_;
    bool restore(const std::filesystem::path &, Player &, Station &, Scene &);
};
