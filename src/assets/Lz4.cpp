#include "assets/Lz4.h"

#include <cstring>
#include <format>
#include <stdexcept>

std::vector<std::uint8_t> decompressLz4(std::span<const std::uint8_t> src, std::size_t expectedSize,
                                        std::string_view name) {
    std::vector<std::uint8_t> dst(expectedSize);
    std::size_t sp = 0, dp = 0;
    while (sp < src.size()) {
        const std::uint8_t token = src[sp++];
        std::size_t litLen = token >> 4;
        if (litLen == 15) {
            for (;;) {
                if (sp >= src.size())
                    throw std::runtime_error(std::format("{} has truncated LZ4 literals", name));
                const std::uint8_t extra = src[sp++];
                litLen += extra;
                if (extra != 255)
                    break;
            }
        }
        if (sp + litLen > src.size() || dp + litLen > dst.size())
            throw std::runtime_error(std::format("{} has corrupt LZ4 literals", name));
        std::memcpy(dst.data() + dp, src.data() + sp, litLen);
        sp += litLen;
        dp += litLen;
        if (sp == src.size())
            break;
        if (sp + 2 > src.size())
            throw std::runtime_error(std::format("{} has truncated LZ4 match offset", name));
        const std::size_t offset = static_cast<std::size_t>(src[sp]) | static_cast<std::size_t>(src[sp + 1]) << 8;
        sp += 2;
        if (offset == 0 || offset > dp)
            throw std::runtime_error(std::format("{} has invalid LZ4 match offset", name));
        std::size_t matchLen = (token & 0x0Fu) + 4;
        if ((token & 0x0Fu) == 15) {
            for (;;) {
                if (sp >= src.size())
                    throw std::runtime_error(std::format("{} has truncated LZ4 match length", name));
                const std::uint8_t extra = src[sp++];
                matchLen += extra;
                if (extra != 255)
                    break;
            }
        }
        if (dp + matchLen > dst.size())
            throw std::runtime_error(std::format("{} has corrupt LZ4 match run", name));
        for (std::size_t i = 0; i < matchLen; ++i) {
            dst[dp] = dst[dp - offset];
            ++dp;
        }
    }
    if (dp != expectedSize)
        throw std::runtime_error(std::format("{} decompressed size mismatch", name));
    return dst;
}
