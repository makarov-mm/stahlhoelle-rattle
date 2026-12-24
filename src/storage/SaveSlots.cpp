#include "storage/SaveSlots.h"
#include "game/Station.h"
#include <format>
#include <fstream>
namespace fs = std::filesystem;
void Thumbnail::sample(const void *rgba, unsigned w, unsigned h, unsigned pitch, bool bgra) {
    if (!w || !h || !rgba)
        return;
    for (unsigned y = 0; y < height; ++y)
        for (unsigned x = 0; x < width; ++x) {
            const auto *p = static_cast<const std::uint8_t *>(rgba) + (y * h / height) * pitch + 4 * (x * w / width);
            pixels[y * width + x] = 0xff000000u | p[bgra ? 2 : 0] | (p[1] << 8) | (p[bgra ? 0 : 2] << 16);
        }
}
fs::path SaveSlots::folder(int slot) const {
    if (slot == automatic)
        return root_;
    return root_ / (slot == quick ? "quick" : std::format("slot-{}", slot - 1));
}
void SaveSlots::refresh(const fs::path &root) {
    root_ = root;
    for (int i = 0; i < count; ++i) {
        auto &e = entries_[i];
        e = {};
        if (root.empty())
            continue;
        auto dir = folder(i);
        std::error_code ec;
        e.occupied = fs::exists(dir / "base.sav", ec) || fs::exists(dir / "base.sav.bak", ec);
        if (!e.occupied)
            continue;
        std::ifstream in(dir / "preview.bin", std::ios::binary);
        int level = in.get();
        if (level > 0 && level <= kLevels &&
            in.read(reinterpret_cast<char *>(e.image.pixels.data()), sizeof(e.image.pixels)))
            e.level = level;
    }
}
bool SaveSlots::write(int slot, Player &p, Station &s, const Scene &scene) {
    if (root_.empty() || slot <= automatic || slot >= count)
        return false;
    const auto dir = folder(slot);
    Checkpoint target(dir);
    if (!target.save(p, s, scene))
        return false;
    auto &entry = entries_[slot];
    entry = {true, s.level() + 1, current};
    std::ofstream out(dir / "preview.bin", std::ios::binary | std::ios::trunc);
    out.put(char(entry.level));
    out.write(reinterpret_cast<const char *>(current.pixels.data()), sizeof(current.pixels));
    return true;
}
const Thumbnail *SaveSlots::preview(int slot) const {
    if (saving)
        return &current;
    return entries_[slot].level ? &entries_[slot].image : nullptr;
}
std::vector<std::string> SaveSlots::rows() const {
    std::vector<std::string> rows;
    for (int i = 0; i < count; ++i) {
        const auto &e = entries_[i];
        std::string label = i == 0 ? "AUTO" : i == 1 ? "QUICK" : std::format("SLOT {}", i - 1);
        rows.push_back(std::format("{}   {}", label,
                                   e.level      ? std::format("LEVEL {}", e.level)
                                   : e.occupied ? "SAVED"
                                                : "EMPTY"));
    }
    return rows;
}
