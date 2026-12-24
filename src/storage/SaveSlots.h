#pragma once
#include "storage/Checkpoint.h"
#include <array>
#include <cstdint>
#include <string>
#include <vector>

struct Thumbnail {
    static constexpr int width = 80, height = 45;
    std::array<std::uint32_t, width * height> pixels{};
    void sample(const void *rgba, unsigned w, unsigned h, unsigned pitch, bool bgra);
};
class SaveSlots {
  public:
    static constexpr int automatic = 0, quick = 1, count = 5;
    bool saving{}, confirm{};
    Thumbnail current;
    void refresh(const std::filesystem::path &root);
    std::filesystem::path folder(int slot) const;
    bool write(int slot, Player &, Station &, const Scene &);
    const Thumbnail *preview(int slot) const;
    std::vector<std::string> rows() const;
    bool occupied(int slot) const { return entries_[slot].occupied; }

  private:
    struct Entry {
        bool occupied{};
        int level{};
        Thumbnail image;
    };
    std::filesystem::path root_;
    std::array<Entry, count> entries_{};
};
