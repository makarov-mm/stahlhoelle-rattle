#include "assets/Skin.h"

#include "core/Parallel.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <stdexcept>
#include <utility>

namespace {
constexpr std::uint8_t kFirstGlowing = 224; // emissive ramps in tools/palette.py
constexpr float kGrain = .038f;             // strength of added tactile micro-grain

struct Sample {
    float r{}, g{}, b{}; // linear RGB [0, 1]
    float y{};           // perceptual sqrt-luma [0, 1] for fast edge comparisons
    std::uint8_t glow{}; // 1 for self-luminous texels, 0 otherwise
};

float fromSrgb(const std::uint8_t c) {
    static const auto lut = [] {
        std::array<float, 256> table{};
        for (int i = 0; i < 256; ++i)
            table[static_cast<std::size_t>(i)] = std::pow(static_cast<float>(i) / 255.f, 2.2f);
        return table;
    }();
    return lut[c];
}

std::uint32_t toSrgb(const float c) {
    return static_cast<std::uint32_t>(std::lround(std::pow(std::clamp(c, 0.f, 1.f), 1.f / 2.2f) * 255.f));
}

Sample makeSample(float r, float g, float b, bool glowing) {
    const float luma = std::max(0.f, .2126f * r + .7152f * g + .0722f * b);
    return {r, g, b, std::sqrt(luma), static_cast<std::uint8_t>(glowing ? 1 : 0)};
}

Sample lerpSample(const Sample &a, const Sample &b, float t) {
    const float r = a.r + (b.r - a.r) * t;
    const float g = a.g + (b.g - a.g) * t;
    const float bl = a.b + (b.b - a.b) * t;
    const float luma = std::max(0.f, .2126f * r + .7152f * g + .0722f * bl);
    return {r, g, bl, std::sqrt(luma), a.glow};
}

// Squared perceptual colour distance; glowing and non-glowing texels are treated as distinct materials so
// fullbright eyes, runes and lamps never bleed across their dark frames.
float colorDist2(const Sample &a, const Sample &b) {
    if (a.glow != b.glow)
        return 100.f;
    const float dy = a.y - b.y;
    const float dr = a.r - b.r, dg = a.g - b.g, db = a.b - b.b;
    return 2.4f * dy * dy + .45f * (dr * dr + dg * dg + db * db);
}

// Calls `row(y)` for each of the `height` rows of an image, every one of which writes `width` texels. The rows of
// a large image are shared out among the cores: every pass below writes the rows of its output from its input
// alone, so the result does not depend on it.
template <typename Row> void forRows(std::uint32_t width, std::uint32_t height, Row &&row) {
    constexpr std::size_t kWorthSharing = 1u << 16; // texels
    parallelFor(height, row, std::size_t{width} * height < kWorthSharing ? 1u : 0u);
}

// Repeatable zero-mean noise in [-1, 1] for a texel.
float grain(std::uint32_t x, std::uint32_t y) {
    std::uint32_t n = x * 0x9e3779b1u ^ y * 0x85ebca6bu;
    n = (n ^ n >> 15) * 0x2c1b3c6du;
    n = (n ^ n >> 12) * 0x297a2d39u;
    return static_cast<float>((n ^ n >> 15) & 0xffffu) / 32767.5f - 1.f;
}

// Perceptual directional 2x upscaler (xBR / HQx family):
//  - detects 45-degree and 2:1 shallow/steep contours across shaded palette ramps, not just identical indices;
//  - gently interpolates low-contrast interior ramps while keeping sharp seams and glowing accents crisp.
std::vector<Sample> hqDouble(const std::vector<Sample> &in, const std::uint32_t w, const std::uint32_t h, bool wrap) {
    std::vector<Sample> out(std::size_t{w} * h * 4);
    const auto at = [&](std::int64_t x, std::int64_t y) -> const Sample & {
        if (wrap) {
            x = (x % static_cast<std::int64_t>(w) + static_cast<std::int64_t>(w)) % static_cast<std::int64_t>(w);
            y = (y % static_cast<std::int64_t>(h) + static_cast<std::int64_t>(h)) % static_cast<std::int64_t>(h);
        } else {
            x = std::clamp<std::int64_t>(x, 0, static_cast<std::int64_t>(w) - 1);
            y = std::clamp<std::int64_t>(y, 0, static_cast<std::int64_t>(h) - 1);
        }
        return in[static_cast<std::size_t>(y) * w + static_cast<std::size_t>(x)];
    };

    const auto cornerTexel = [](const Sample &p, const Sample &horz, const Sample &vert, const Sample &diag,
                                const Sample &oppH, const Sample &oppV, const Sample &shallowH,
                                const Sample &steepV) -> Sample {
        const float dHV = colorDist2(horz, vert);
        const float dPH = colorDist2(p, horz);
        const float dPV = colorDist2(p, vert);
        const float dCross = colorDist2(p, diag);
        const float dUniform = std::min(colorDist2(horz, oppH), colorDist2(vert, oppV));

        // Strong diagonal contour cutting across this corner (`horz` and `vert` belong to the same shaded ramp,
        // while `p` lies on the opposite side of the contour and no single-texel checkerboard bridges `p -- diag`).
        constexpr float kRampAgree2 = .036f; // ~19% perceptual tolerance along a shaded contour
        if (horz.glow == vert.glow && dHV < kRampAgree2 && dUniform > .0004f &&
            dHV + .0015f < std::min(dPH, dPV) && dHV * 1.15f < dCross + .002f) {
            const Sample edgeAvg = lerpSample(horz, vert, .5f);
            // Shallow 2:1 or steep 1:2 continuation sharpens long angled lines even further.
            const bool shallow = colorDist2(horz, steepV) < kRampAgree2 && colorDist2(p, oppV) < dPV;
            const bool steep = colorDist2(vert, shallowH) < kRampAgree2 && colorDist2(p, oppH) < dPH;
            const float weight = (shallow || steep) ? .72f : .54f;
            return p.glow == edgeAvg.glow ? lerpSample(p, edgeAvg, weight) : (edgeAvg.glow ? edgeAvg : p);
        }

        // Smooth interior gradient reconstruction: removes 8-bit palette steps without crossing hard material seams.
        constexpr float kGradSigma2 = .012f;
        const float wH = p.glow == horz.glow && dPH < .024f ? .20f / (1.f + dPH / kGradSigma2) : 0.f;
        const float wV = p.glow == vert.glow && dPV < .024f ? .20f / (1.f + dPV / kGradSigma2) : 0.f;
        const float wSum = 1.f + wH + wV;
        if (wH + wV <= 1e-4f)
            return p;
        return makeSample((p.r + wH * horz.r + wV * vert.r) / wSum, (p.g + wH * horz.g + wV * vert.g) / wSum,
                          (p.b + wH * horz.b + wV * vert.b) / wSum, p.glow != 0);
    };

    forRows(w * 4, h, [&](std::size_t line) { // a row of the input makes two of the output
        const auto y = static_cast<std::int64_t>(line);
        for (std::int64_t x = 0; std::cmp_less(x, w); ++x) {
            const Sample &p = at(x, y);
            const Sample &u = at(x, y - 1), &d = at(x, y + 1), &l = at(x - 1, y), &r = at(x + 1, y);
            const Sample &ul = at(x - 1, y - 1), &ur = at(x + 1, y - 1);
            const Sample &dl = at(x - 1, y + 1), &dr = at(x + 1, y + 1);

            const std::size_t row0 = static_cast<std::size_t>(y * 2) * (w * 2) + static_cast<std::size_t>(x * 2);
            const std::size_t row1 = row0 + w * 2;
            out[row0] = cornerTexel(p, l, u, ul, r, d, ur, dl);
            out[row0 + 1] = cornerTexel(p, r, u, ur, l, d, ul, dr);
            out[row1] = cornerTexel(p, l, d, dl, r, u, dr, ul);
            out[row1 + 1] = cornerTexel(p, r, d, dr, l, u, dl, ur);
        }
    });
    return out;
}

std::vector<std::uint32_t> refineSamples(std::vector<Sample> img, std::uint32_t width, std::uint32_t height,
                                         unsigned scale, bool wrap) {
    if (scale == 0)
        throw std::invalid_argument("refineSamples: the scale must be at least 1");
    if (width == 0 || height == 0 || img.size() != std::size_t{width} * height)
        throw std::invalid_argument("refineSamples: invalid image dimensions");

    if (scale == 1) {
        std::vector<std::uint32_t> texels(img.size());
        for (std::size_t i = 0; i < img.size(); ++i)
            texels[i] = (img[i].glow ? 0x80000000u : 0u) | 0x40000000u | toSrgb(img[i].b) << 16 |
                        toSrgb(img[i].g) << 8 | toSrgb(img[i].r);
        return texels;
    }

    std::uint32_t w = width, h = height;
    for (unsigned s = 1; s < scale; s *= 2) {
        img = hqDouble(img, w, h, wrap);
        w *= 2;
        h *= 2;
    }

    // Separable edge-stopping bilateral pass for de-banding, paired with a wider luminance envelope to extract
    // crisp high-frequency rivets, panel grooves and folds for the normal-relief height map.
    const int reach = std::clamp(static_cast<int>(scale) / 2, 1, 3);
    constexpr float kInvRangeSigma2 = 1.f / .016f;
    const auto bilateralPass = [&](const std::vector<Sample> &in, bool alongX) {
        std::vector<Sample> out(in.size());
        forRows(w, h, [&](std::size_t y) {
            for (std::uint32_t x = 0; x < w; ++x) {
                const Sample &center = in[y * w + x];
                float sr = center.r, sg = center.g, sb = center.b, wSum = 1.f;
                for (int k = -reach; k <= reach; ++k) {
                    if (k == 0)
                        continue;
                    int sx = static_cast<int>(x) + (alongX ? k : 0);
                    int sy = static_cast<int>(y) + (alongX ? 0 : k);
                    if (wrap) {
                        sx = (sx % static_cast<int>(w) + static_cast<int>(w)) % static_cast<int>(w);
                        sy = (sy % static_cast<int>(h) + static_cast<int>(h)) % static_cast<int>(h);
                    } else {
                        sx = std::clamp(sx, 0, static_cast<int>(w) - 1);
                        sy = std::clamp(sy, 0, static_cast<int>(h) - 1);
                    }
                    const Sample &tap = in[std::size_t(sy) * w + std::size_t(sx)];
                    if (tap.glow != center.glow)
                        continue;
                    const float spatial = static_cast<float>(reach + 1 - std::abs(k)) / static_cast<float>(reach + 1);
                    const float d2 = colorDist2(center, tap);
                    const float weight = spatial / (1.f + d2 * kInvRangeSigma2);
                    sr += tap.r * weight;
                    sg += tap.g * weight;
                    sb += tap.b * weight;
                    wSum += weight;
                }
                const float inv = 1.f / wSum;
                out[y * w + x] = makeSample(sr * inv, sg * inv, sb * inv, center.glow != 0);
            }
        });
        return out;
    };

    const std::vector<Sample> smooth = bilateralPass(bilateralPass(img, true), false);

    // Wide macro luma envelope (radius = reach * 2) so fine crevices and rivets stand out sharply in relief.
    const int macroReach = std::min(6, reach * 2 + 1);
    const auto blurLuma = [&](const std::vector<float> &in, bool alongX) {
        std::vector<float> out(in.size());
        forRows(w, h, [&](std::size_t y) {
            for (std::uint32_t x = 0; x < w; ++x) {
                float sum = 0.f, weights = 0.f;
                for (int k = -macroReach; k <= macroReach; ++k) {
                    int sx = static_cast<int>(x) + (alongX ? k : 0);
                    int sy = static_cast<int>(y) + (alongX ? 0 : k);
                    if (wrap) {
                        sx = (sx % static_cast<int>(w) + static_cast<int>(w)) % static_cast<int>(w);
                        sy = (sy % static_cast<int>(h) + static_cast<int>(h)) % static_cast<int>(h);
                    } else {
                        sx = std::clamp(sx, 0, static_cast<int>(w) - 1);
                        sy = std::clamp(sy, 0, static_cast<int>(h) - 1);
                    }
                    const float weight = static_cast<float>(macroReach + 1 - std::abs(k));
                    sum += in[std::size_t(sy) * w + std::size_t(sx)] * weight;
                    weights += weight;
                }
                out[y * w + x] = sum / weights;
            }
        });
        return out;
    };
    std::vector<float> sharpLuma(img.size());
    for (std::size_t i = 0; i < img.size(); ++i)
        sharpLuma[i] = img[i].y;
    const std::vector<float> macroLuma = blurLuma(blurLuma(sharpLuma, true), false);

    std::vector<std::uint32_t> texels(img.size());
    forRows(w, h, [&](std::size_t row) {
        const auto y = static_cast<std::uint32_t>(row);
        for (std::uint32_t x = 0; x < w; ++x) {
            const std::size_t i = row * w + x;
            const bool glowing = img[i].glow != 0;
            const float noise =
                glowing ? 0.f : .62f * grain(x, y) + .38f * grain(x / std::max(1u, scale / 2) + 977u,
                                                                  y / std::max(1u, scale / 2) + 131u);
            const float gain = 1.f + kGrain * noise;

            // Blend bilateral de-banded fill with subtle unsharp local detail so edges and rivets stay crisp.
            const auto finishChannel = [&](float sharpC, float smoothC) {
                const float detail = sharpC - smoothC;
                return std::max(0.f, (smoothC + .38f * detail) * gain);
            };
            const float cr = finishChannel(img[i].r, smooth[i].r);
            const float cg = finishChannel(img[i].g, smooth[i].g);
            const float cb = finishChannel(img[i].b, smooth[i].b);

            // Multi-scale height: broad form from bilateral luma + punchy local grooves/rivets + fine micro-grain.
            const float highPass = img[i].y - macroLuma[i];
            const float relief =
                std::clamp(smooth[i].y * .98f + highPass * 1.45f + .026f * noise, 0.f, 1.f);
            texels[i] = (glowing ? 0x80000000u : 0u) | static_cast<std::uint32_t>(std::lround(relief * 127.f)) << 24 |
                        toSrgb(cb) << 16 | toSrgb(cg) << 8 | toSrgb(cr);
        }
    });
    return texels;
}
} // namespace

std::vector<std::uint32_t> refineSkin(std::span<const std::uint8_t> indices, std::uint32_t width, std::uint32_t height,
                                      std::span<const std::uint8_t> palette, unsigned scale) {
    if (scale == 0)
        throw std::invalid_argument("refineSkin: the scale must be at least 1");
    if (palette.size() < 768)
        throw std::invalid_argument("refineSkin: palette must contain 256 RGB triplets");
    std::vector<Sample> initial(indices.size());
    for (std::size_t i = 0; i < indices.size(); ++i) {
        const std::uint8_t idx = indices[i];
        const std::uint8_t *c = &palette[std::size_t{idx} * 3];
        initial[i] = makeSample(fromSrgb(c[0]), fromSrgb(c[1]), fromSrgb(c[2]), idx >= kFirstGlowing);
    }
    return refineSamples(std::move(initial), width, height, scale, false);
}

std::vector<std::uint32_t> refineRgba(std::span<const std::uint32_t> pixels, std::uint32_t width, std::uint32_t height,
                                      unsigned scale) {
    if (scale == 0)
        throw std::invalid_argument("refineRgba: the scale must be at least 1");
    std::vector<Sample> initial(pixels.size());
    for (std::size_t i = 0; i < pixels.size(); ++i) {
        const std::uint32_t p = pixels[i];
        initial[i] = makeSample(fromSrgb(static_cast<std::uint8_t>(p & 255u)),
                                fromSrgb(static_cast<std::uint8_t>((p >> 8) & 255u)),
                                fromSrgb(static_cast<std::uint8_t>((p >> 16) & 255u)), false);
    }
    return refineSamples(std::move(initial), width, height, scale, false);
}
