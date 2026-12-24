#pragma once
// Raw LZ4 blocks, as the model files store them.

#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

// Unpacks a block that is known to hold `expectedSize` bytes; `name` is the file to blame for damage.
[[nodiscard]] std::vector<std::uint8_t> decompressLz4(std::span<const std::uint8_t> src, std::size_t expectedSize,
                                                      std::string_view name);
