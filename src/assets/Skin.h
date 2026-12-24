#pragma once
// Refines Quake model skins and low-resolution wall panels while they are loaded.

#include <cstdint>
#include <span>
#include <vector>

// Turns a `width` x `height` image of palette indices into one `scale` times finer in each direction
// (`scale` is a power of two: 1, 2, 4 or 8):
//  - edges are reconstructed with a perceptual directional upscaler across shaded ramps without blurring hard seams;
//  - palette banding is smoothed with an edge-stopping bilateral filter while isolating glowing fullbright accents;
//  - multi-scale normal relief and fine surface micro-grain are synthesized into the height channel.
// A texel is 0xHHBBGGRR in sRGB; of HH the top bit marks a colour that glows by itself (the last 32 of the
// Stahlhölle palette) and the other seven are the height.
[[nodiscard]] std::vector<std::uint32_t> refineSkin(std::span<const std::uint8_t> indices, std::uint32_t width,
                                                    std::uint32_t height, std::span<const std::uint8_t> palette,
                                                    unsigned scale);

// Refines an 8-bit sRGB RGBA image (`0xAABBGGRR`) `scale` times finer in each direction (`1`, `2`, `4` or `8`)
// using the same perceptual directional upscaler, bilateral de-banding and multi-scale height relief.
[[nodiscard]] std::vector<std::uint32_t> refineRgba(std::span<const std::uint32_t> pixels, std::uint32_t width,
                                                    std::uint32_t height, unsigned scale);
