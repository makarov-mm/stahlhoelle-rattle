// The model file of the game (SMD3): one LZ4 block with geometry and poses, then the skin as JPEG images.

#include "sculpt.h"

#include <cstring>
#include <fstream>

#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_JPEG
#include "../../third_party/stb_image.h"
#include "third_party/stb_image_write.h"

namespace {

struct Header {
    char magic[4];
    std::uint32_t vertices, indices, coarse, bones, poses, side;
    float lo[3], size[3];           // bind pose
    float shiftLo[3], shiftSize[3]; // range of the pose shifts
    std::uint32_t packed;           // bytes of the LZ4 block
    std::uint32_t images[4];        // bytes of each JPEG: colour, normal + roughness, metal + openness + glow, tint
};

// The game has X forward, Y up and Z to the right.
constexpr V3 toGame(V3 p) { return {p.z, p.y, -p.x}; }
constexpr V3 fromGame(V3 p) { return {-p.z, p.y, p.x}; }

template <typename T> void put(std::vector<std::uint8_t> &out, T value) {
    const auto at = out.size();
    out.resize(at + sizeof(T));
    std::memcpy(&out[at], &value, sizeof(T));
}
std::uint16_t unit16(float x) { return std::uint16_t(std::lround(clamp01(x) * 65535)); }
std::int16_t signed16(float x) { return std::int16_t(std::lround(std::clamp(x, -1.f, 1.f) * 32767)); }

std::vector<std::uint8_t> lz4(const std::vector<std::uint8_t> &in) {
    std::vector<std::uint8_t> out;
    std::vector<std::uint32_t> table(1 << 16, 0); // position + 1 of the last such four bytes
    const auto extra = [&](std::size_t n) {
        for (; n >= 255; n -= 255)
            out.push_back(255);
        out.push_back(std::uint8_t(n));
    };
    const auto emit = [&](std::size_t from, std::size_t literals, std::size_t offset, std::size_t match) {
        out.push_back(std::uint8_t(std::min<std::size_t>(literals, 15) << 4 |
                                   (match ? std::min<std::size_t>(match - 4, 15) : 0)));
        if (literals >= 15)
            extra(literals - 15);
        out.insert(out.end(), in.begin() + std::ptrdiff_t(from), in.begin() + std::ptrdiff_t(from + literals));
        if (!match)
            return;
        out.push_back(std::uint8_t(offset)), out.push_back(std::uint8_t(offset >> 8));
        if (match - 4 >= 15)
            extra(match - 19);
    };
    std::size_t anchor = 0, at = 0;
    const std::size_t end = in.size() > 12 ? in.size() - 12 : 0;
    while (at < end) {
        std::uint32_t word;
        std::memcpy(&word, &in[at], 4);
        auto &slot = table[word * 2654435761u >> 16];
        const std::size_t from = slot;
        slot = std::uint32_t(at + 1);
        if (from && at + 1 - from <= 65535 && std::memcmp(&in[from - 1], &in[at], 4) == 0) {
            std::size_t n = 4;
            while (at + n < in.size() - 5 && in[from - 1 + n] == in[at + n])
                ++n;
            emit(anchor, at - anchor, at + 1 - from, n);
            anchor = at += n;
        } else
            ++at;
    }
    emit(anchor, in.size() - anchor, 0, 0);
    return out;
}

std::vector<std::uint8_t> unlz4(const std::uint8_t *in, std::size_t size) {
    std::vector<std::uint8_t> out;
    for (std::size_t at = 0; at < size;) {
        const auto token = in[at++];
        const auto length = [&](std::size_t n) {
            if (n == 15)
                for (std::uint8_t x = 255; x == 255;)
                    n += x = in[at++];
            return n;
        };
        const std::size_t literals = length(token >> 4);
        out.insert(out.end(), in + at, in + at + literals);
        at += literals;
        if (at >= size)
            break;
        const std::size_t offset = in[at] | in[at + 1] << 8;
        at += 2;
        for (std::size_t n = length(token & 15) + 4; n--;)
            out.push_back(out[out.size() - offset]);
    }
    return out;
}

std::vector<std::uint8_t> jpeg(const std::vector<std::uint8_t> &pixels, unsigned side, int channels, int quality) {
    std::vector<std::uint8_t> out;
    if (!pixels.empty())
        stbi_write_jpg_to_func(
            [](void *to, void *data, int n) {
                auto &v = *static_cast<std::vector<std::uint8_t> *>(to);
                v.insert(v.end(), static_cast<std::uint8_t *>(data), static_cast<std::uint8_t *>(data) + n);
            },
            &out, int(side), int(side), channels, pixels.data(), quality);
    return out;
}

} // namespace

void save(const Asset &a, const std::filesystem::path &file) {
    Header h{.magic = {'S', 'M', 'D', '3'},
             .vertices = std::uint32_t(a.vertices.size()),
             .indices = std::uint32_t(a.indices.size()),
             .coarse = std::uint32_t(a.coarse.size()),
             .bones = a.bones,
             .poses = std::uint32_t(a.poses.size()),
             .side = a.side};
    Bounds box, shifts;
    for (const auto &v : a.vertices)
        box.add(toGame(v.p));
    for (const auto &pose : a.poses)
        for (const auto &m : pose)
            shifts.add(toGame(m.shift));
    const auto range = [](const Bounds &b, float (&lo)[3], float (&size)[3]) {
        for (int k = 0; k < 3; ++k)
            lo[k] = b.lo[k], size[k] = std::max(b.size()[k], 1e-6f);
    };
    range(box, h.lo, h.size), range(shifts, h.shiftLo, h.shiftSize);

    std::vector<std::uint8_t> raw;
    for (const auto &v : a.vertices)
        for (int k = 0; k < 3; ++k)
            put(raw, unit16((toGame(v.p)[k] - h.lo[k]) / h.size[k]));
    for (const auto &v : a.vertices)
        for (int k = 0; k < 3; ++k)
            put(raw, signed16(toGame(v.n)[k]));
    for (const auto &v : a.vertices)
        put(raw, unit16(v.uv.x)), put(raw, unit16(v.uv.y));
    for (const auto &v : a.vertices)
        put(raw, v.bone);
    for (const auto &v : a.vertices)
        put(raw, v.weight);
    for (const auto *list : {&a.indices, &a.coarse})
        for (const auto i : *list)
            a.vertices.size() <= 65535 ? put(raw, std::uint16_t(i)) : put(raw, i);
    for (const auto &pose : a.poses)
        for (const auto &m : pose) {
            const V3 axis = toGame({m.turn.x, m.turn.y, m.turn.z}), shift = toGame(m.shift);
            for (const float q : {axis.x, axis.y, axis.z, m.turn.w})
                put(raw, signed16(q));
            for (int k = 0; k < 3; ++k)
                put(raw, unit16((shift[k] - h.shiftLo[k]) / h.shiftSize[k]));
            for (const float s : {m.scale.z, m.scale.y, m.scale.x})
                put(raw, unit16(s / 4));
        }
    const auto packed = lz4(raw);
    h.packed = std::uint32_t(packed.size());
    const std::vector<std::uint8_t> images[4]{jpeg(a.color, a.side, 3, 91), jpeg(a.surface, a.side, 3, 91),
                                              jpeg(a.extra, a.side, 3, 84), jpeg(a.tint, a.side, 1, 75)};
    for (int k = 0; k < 4; ++k)
        h.images[k] = std::uint32_t(images[k].size());
    std::filesystem::create_directories(std::filesystem::absolute(file).parent_path());
    std::ofstream out(file, std::ios::binary);
    out.write(reinterpret_cast<const char *>(&h), sizeof h);
    out.write(reinterpret_cast<const char *>(packed.data()), std::streamsize(packed.size()));
    for (const auto &image : images)
        out.write(reinterpret_cast<const char *>(image.data()), std::streamsize(image.size()));
    if (!out)
        throw std::runtime_error("cannot write " + file.string());
    std::printf("  wrote %s: %u KB (geometry %zu, skin %zu + %zu + %zu + %zu)\n", file.filename().string().c_str(),
                unsigned(out.tellp() / 1024), packed.size() / 1024, images[0].size() / 1024, images[1].size() / 1024,
                images[2].size() / 1024, images[3].size() / 1024);
}

Asset load(const std::filesystem::path &file) {
    std::ifstream in(file, std::ios::binary);
    std::vector<std::uint8_t> bytes{std::istreambuf_iterator<char>(in), {}};
    Header h;
    if (bytes.size() < sizeof h || std::memcmp(bytes.data(), "SMD3", 4))
        throw std::runtime_error("not a model: " + file.string());
    std::memcpy(&h, bytes.data(), sizeof h);
    const auto raw = unlz4(&bytes[sizeof h], h.packed);
    std::size_t at = 0;
    const auto get = [&]<typename T>(T) {
        T x;
        std::memcpy(&x, &raw[at], sizeof x);
        at += sizeof x;
        return x;
    };
    const auto u = [&] { return float(get(std::uint16_t{})) / 65535; };
    const auto s = [&] { return float(get(std::int16_t{})) / 32767; };
    Asset a;
    a.bones = h.bones, a.side = h.side, a.vertices.resize(h.vertices);
    for (auto &v : a.vertices) {
        V3 p;
        for (int k = 0; k < 3; ++k)
            p[k] = h.lo[k] + u() * h.size[k];
        v.p = fromGame(p);
    }
    for (auto &v : a.vertices) {
        V3 n;
        for (int k = 0; k < 3; ++k)
            n[k] = s();
        v.n = fromGame(n);
    }
    for (auto &v : a.vertices)
        v.uv.x = u(), v.uv.y = u();
    for (auto &v : a.vertices)
        v.bone = get(v.bone);
    for (auto &v : a.vertices)
        v.weight = get(v.weight);
    for (auto [list, n] : {std::pair{&a.indices, h.indices}, std::pair{&a.coarse, h.coarse}})
        for (std::uint32_t i = 0; i < n; ++i)
            list->push_back(h.vertices <= 65535 ? get(std::uint16_t{}) : get(std::uint32_t{}));
    a.poses.assign(h.poses, std::vector<Moved>(h.bones));
    for (auto &pose : a.poses)
        for (auto &m : pose) {
            V3 axis, shift, scale;
            for (int k = 0; k < 3; ++k)
                axis[k] = s();
            m.turn.w = s();
            for (int k = 0; k < 3; ++k)
                shift[k] = h.shiftLo[k] + u() * h.shiftSize[k];
            for (int k = 0; k < 3; ++k)
                scale[k] = u() * 4;
            axis = fromGame(axis), m.turn = normalize(Quat{axis.x, axis.y, axis.z, m.turn.w}),
            m.shift = fromGame(shift), m.scale = {scale.z, scale.y, scale.x};
        }
    at = sizeof h + h.packed;
    for (auto [image, n] :
         {std::pair{&a.color, 0}, std::pair{&a.surface, 1}, std::pair{&a.extra, 2}, std::pair{&a.tint, 3}}) {
        if (!h.images[n])
            continue;
        int x, y, c;
        const int channels = n == 3 ? 1 : 3;
        std::uint8_t *data = stbi_load_from_memory(&bytes[at], int(h.images[n]), &x, &y, &c, channels);
        if (!data)
            throw std::runtime_error("damaged skin in " + file.string());
        image->assign(data, data + std::size_t(x) * y * channels);
        stbi_image_free(data);
        at += h.images[n];
    }
    return a;
}

void writePng(const std::filesystem::path &file, int w, int h, const std::vector<std::uint8_t> &rgb) {
    stbi_write_png(file.string().c_str(), w, h, 3, rgb.data(), w * 3);
}
