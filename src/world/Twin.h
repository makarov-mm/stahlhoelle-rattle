#pragma once
// A built level in the Rattle worker, which decides there what the enemies or bots do.

struct Placement;
struct Scene;
namespace rattle {
class Reader;
class Writer;
} // namespace rattle

class Twin {
    unsigned id_;

  public:
    // The worker has just built the level under this number.
    explicit Twin(unsigned id) : id_(id) {}
    // Lets the worker forget the level.
    ~Twin();
    Twin(const Twin &) = delete;
    Twin &operator=(const Twin &) = delete;
    // A number for the next level.
    [[nodiscard]] static unsigned nextId();
    [[nodiscard]] unsigned id() const { return id_; }

    // Which state of a level's enemies the worker has from its last reply. See Garrison::dispatch.
    struct Memory {
        unsigned state{};
        int level = -1;
    };
    mutable Memory memory;
};

// Writes the number of a scene's twin, and where the doors and machines are now.
void writePlace(rattle::Writer &, const Scene &);
[[nodiscard]] Placement readPlacement(rattle::Reader &);
