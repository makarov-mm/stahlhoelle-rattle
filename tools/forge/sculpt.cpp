// From fields to a game model: mesh, bone weights, simplification, unwrapping and baking.

#include "sculpt.h"

#include "third_party/meshoptimizer.h"
#include "third_party/xatlas.h"

#include <chrono>
#include <cstdio>
#include <cstring>
#include <map>
#include <memory>
#include <numeric>

namespace {

struct Dense {
    std::vector<V3> p;
    std::vector<std::uint32_t> tri;
    std::vector<short> bone;
};

class Stage { // reports how long the parts of a build take
  public:
    explicit Stage(const std::string &what) : begin_{std::chrono::steady_clock::now()} {
        std::printf("  %-10s", what.c_str()), std::fflush(stdout);
    }
    ~Stage() {
        std::printf(" %5.1f s\n", std::chrono::duration<double>(std::chrono::steady_clock::now() - begin_).count()),
            std::fflush(stdout);
    }

  private:
    std::chrono::steady_clock::time_point begin_;
};

template <typename Field> V3 gradient(const Field &f, V3 p, float e) {
    const float a = f(p + V3{e, -e, -e}), b = f(p + V3{-e, -e, e}), c = f(p + V3{-e, e, -e}), d = f(p + V3{e, e, e});
    return V3{a - b - c + d, -a - b + c + d, -a + b - c + d} * (.25f / e);
}

// Surface nets over the blocks of a sparse grid that the surface may pass through.
Dense mesh(const Layer &layer, float cell) {
    constexpr int B = 8, C = B + 1;
    struct Block {
        std::array<float, C * C * C> s;
        std::array<std::int32_t, B * B * B> vertex;
        std::uint32_t first = 0, count = 0;
    };
    const V3 lo = layer.box.lo - V3{2, 2, 2} * cell, size = layer.box.size() + V3{4, 4, 4} * cell;
    const int bx = int(size.x / cell / B) + 1, by = int(size.y / cell / B) + 1, bz = int(size.z / cell / B) + 1;
    std::vector<std::unique_ptr<Block>> grid(std::size_t(bx) * by * bz);
    const auto corner = [&](int i, int j, int k) { return lo + V3{float(i), float(j), float(k)} * cell; };
    const float reach = float(B) * cell * .5f * 1.7321f;
    parallel(
        grid.size(),
        [&](std::size_t n) {
            const int x = int(n) % bx, y = int(n) / bx % by, z = int(n) / bx / by;
            const V3 middle = corner(x * B, y * B, z * B) + V3{1, 1, 1} * (cell * B * .5f);
            if (std::fabs(layer.field(middle).d) > reach * 1.5f + .012f)
                return;
            auto block = std::make_unique<Block>();
            std::array<float, 8> part{};
            for (int s = 0; s < 8; ++s)
                part[s] =
                    layer
                        .field(corner(x * B, y * B, z * B) +
                               V3{float(s & 1) + .5f, float(s >> 1 & 1) + .5f, float(s >> 2) + .5f} * (cell * B * .5f))
                        .d;
            bool in = false, out = false;
            for (int k = 0, at = 0; k < C; ++k)
                for (int j = 0; j < C; ++j)
                    for (int i = 0; i < C; ++i, ++at) {
                        const float far = part[(i > 3) + 2 * (j > 3) + 4 * (k > 3)];
                        const float d = std::fabs(far) > reach * .75f + .012f
                                            ? far
                                            : layer.field(corner(x * B + i, y * B + j, z * B + k)).d;
                        block->s[at] = d;
                        (d < 0 ? in : out) = true;
                    }
            if (!in || !out)
                return;
            block->vertex.fill(-1);
            for (int k = 0; k < B; ++k)
                for (int j = 0; j < B; ++j)
                    for (int i = 0; i < B; ++i) {
                        int inside = 0;
                        for (int c = 0; c < 8; ++c)
                            inside += block->s[(k + (c >> 2)) * C * C + (j + (c >> 1 & 1)) * C + i + (c & 1)] < 0;
                        if (inside && inside < 8)
                            block->vertex[k * B * B + j * B + i] = std::int32_t(block->count++);
                    }
            grid[n] = std::move(block);
        },
        16);

    Dense out;
    for (auto &b : grid)
        if (b)
            b->first = std::uint32_t(out.p.size()), out.p.resize(out.p.size() + b->count);
    out.bone.resize(out.p.size());
    parallel(
        grid.size(),
        [&](std::size_t n) {
            const Block *b = grid[n].get();
            if (!b)
                return;
            const int x = int(n) % bx * B, y = int(n) / bx % by * B, z = int(n) / bx / by * B;
            for (int k = 0; k < B; ++k)
                for (int j = 0; j < B; ++j)
                    for (int i = 0; i < B; ++i) {
                        const int v = b->vertex[k * B * B + j * B + i];
                        if (v < 0)
                            continue;
                        V3 sum{};
                        int cuts = 0;
                        const auto s = [&](int a, int c, int d) { return b->s[(k + d) * C * C + (j + c) * C + i + a]; };
                        const auto cut = [&](V3 a, V3 c, float sa, float sc) {
                            if ((sa < 0) == (sc < 0))
                                return;
                            sum += mix(a, c, sa / (sa - sc)), ++cuts;
                        };
                        for (int a = 0; a < 2; ++a)
                            for (int c = 0; c < 2; ++c) {
                                const float fa = float(a), fc = float(c);
                                cut({0, fa, fc}, {1, fa, fc}, s(0, a, c), s(1, a, c));
                                cut({fa, 0, fc}, {fa, 1, fc}, s(a, 0, c), s(a, 1, c));
                                cut({fa, fc, 0}, {fa, fc, 1}, s(a, c, 0), s(a, c, 1));
                            }
                        const V3 start = corner(x + i, y + j, z + k) + sum * (cell / float(cuts));
                        V3 p = start;
                        for (int it = 0; it < 2; ++it) { // slide onto the surface
                            const V3 g = gradient([&](V3 q) { return layer.field(q).d; }, p, cell * .25f);
                            const V3 q = p - g * (layer.field(p).d / std::max(dot(g, g), .25f));
                            if (length(q - start) < cell)
                                p = q;
                        }
                        out.p[b->first + std::uint32_t(v)] = p;
                        out.bone[b->first + std::uint32_t(v)] = layer.field(p).bone;
                    }
        },
        16);
    const auto cellVertex = [&](int i, int j, int k) -> std::uint32_t {
        const Block *b = grid[std::size_t(k / B) * by * bx + std::size_t(j / B) * bx + i / B].get();
        const int v = b ? b->vertex[(k % B) * B * B + (j % B) * B + i % B] : -1;
        return v < 0 ? ~0u : b->first + std::uint32_t(v);
    };
    for (std::size_t n = 0; n < grid.size(); ++n) {
        const Block *b = grid[n].get();
        if (!b)
            continue;
        const int x = int(n) % bx * B, y = int(n) / bx % by * B, z = int(n) / bx / by * B;
        for (int k = 0; k < B; ++k)
            for (int j = 0; j < B; ++j)
                for (int i = 0; i < B; ++i) {
                    const float here = b->s[k * C * C + j * C + i];
                    const int g[3]{x + i, y + j, z + k};
                    for (int axis = 0; axis < 3; ++axis) {
                        const float next = b->s[(k + (axis == 2)) * C * C + (j + (axis == 1)) * C + i + (axis == 0)];
                        const int u = (axis + 1) % 3, v = (axis + 2) % 3;
                        if ((here < 0) == (next < 0) || !g[u] || !g[v])
                            continue;
                        std::uint32_t q[4];
                        bool whole = true;
                        for (int c = 0; c < 4; ++c) { // the four cells around the edge, in order
                            int at[3]{g[0], g[1], g[2]};
                            at[u] -= c == 1 || c == 2, at[v] -= c >= 2;
                            q[c] = cellVertex(at[0], at[1], at[2]);
                            whole &= q[c] != ~0u;
                        }
                        if (!whole)
                            continue;
                        if (here >= 0)
                            std::swap(q[1], q[3]);
                        // Split along the shorter diagonal.
                        if (length(out.p[q[0]] - out.p[q[2]]) < length(out.p[q[1]] - out.p[q[3]]))
                            out.tri.insert(out.tri.end(), {q[0], q[1], q[2], q[0], q[2], q[3]});
                        else
                            out.tri.insert(out.tri.end(), {q[0], q[1], q[3], q[1], q[2], q[3]});
                    }
                }
    }
    return out;
}

using Weights = std::array<std::pair<short, float>, 6>;

// Lets the bone labels bleed into each other along the surface, so that limbs that merely touch stay apart.
std::vector<Weights> spread(const Dense &m, float soft, float cell) {
    std::vector<std::uint32_t> first(m.p.size() + 1), near;
    for (const auto v : m.tri)
        ++first[v + 1];
    std::partial_sum(first.begin(), first.end(), first.begin());
    near.resize(m.tri.size());
    auto fill = first;
    for (std::size_t i = 0; i < m.tri.size(); i += 3)
        for (int c = 0; c < 3; ++c)
            near[fill[m.tri[i + c]]++] = m.tri[i + (c + 1) % 3]; // each neighbour once around a closed fan
    std::vector<Weights> now(m.p.size()), next(m.p.size());
    for (std::size_t i = 0; i < now.size(); ++i)
        now[i] = {}, now[i][0] = {m.bone[i], 1.f};
    const int rounds = int(sq(soft / cell) * 1.6f);
    for (int r = 0; r < rounds; ++r) {
        parallel(
            now.size(),
            [&](std::size_t i) {
                std::array<std::pair<short, float>, 24> sum;
                int n = 0;
                const auto add = [&](const Weights &w, float k) {
                    for (const auto &[bone, share] : w) {
                        if (share <= 0)
                            break;
                        int at = 0;
                        while (at < n && sum[at].first != bone)
                            ++at;
                        if (at == n) {
                            if (n == 24)
                                continue;
                            sum[n++] = {bone, 0.f};
                        }
                        sum[at].second += share * k;
                    }
                };
                const auto a = first[i], b = first[i + 1];
                bool same = now[i][1].second <= 0;
                for (auto j = a; same && j < b; ++j)
                    same = now[near[j]][1].second <= 0 && now[near[j]][0].first == now[i][0].first;
                if (same) {
                    next[i] = now[i];
                    return;
                }
                add(now[i], .25f);
                for (auto j = a; j < b; ++j)
                    add(now[near[j]], .75f / float(b - a));
                std::sort(sum.begin(), sum.begin() + n,
                          [](const auto &p, const auto &q) { return p.second > q.second; });
                Weights w{};
                float total = 0;
                for (int j = 0; j < std::min(n, 6); ++j)
                    if (sum[j].second > .002f)
                        w[j] = sum[j], total += sum[j].second;
                for (auto &x : w)
                    x.second /= total;
                next[i] = w;
            },
            1024);
        now.swap(next);
    }
    return now;
}

struct Bin { // what is found at a texel
    std::uint32_t triangle = ~0u;
    float b1 = 0, b2 = 0;
};

// Which triangle owns each texel. Texels just outside a chart take the nearest edge point.
std::vector<Bin> rasterize(const Asset &m, int side) {
    std::vector<Bin> bins(std::size_t(side) * side);
    for (int pass = 0; pass < 2; ++pass)
        for (std::uint32_t t = 0; t < m.indices.size() / 3; ++t) {
            const auto uv = [&](int c) { return m.vertices[m.indices[t * 3 + c]].uv * float(side); };
            const V2 a = uv(0), b = uv(1), c = uv(2), e1 = b - a, e2 = c - a;
            const float det = e1.x * e2.y - e1.y * e2.x;
            if (std::fabs(det) < 1e-9f)
                continue;
            const int x0 = std::max(0, int(std::min({a.x, b.x, c.x})) - 2),
                      x1 = std::min(side - 1, int(std::max({a.x, b.x, c.x})) + 2);
            const int y0 = std::max(0, int(std::min({a.y, b.y, c.y})) - 2),
                      y1 = std::min(side - 1, int(std::max({a.y, b.y, c.y})) + 2);
            for (int y = y0; y <= y1; ++y)
                for (int x = x0; x <= x1; ++x) {
                    Bin &bin = bins[std::size_t(y) * side + x];
                    if (bin.triangle != ~0u)
                        continue;
                    const V2 p = V2{float(x) + .5f, float(y) + .5f} - a;
                    float u = (p.x * e2.y - p.y * e2.x) / det, v = (e1.x * p.y - e1.y * p.x) / det;
                    if (u < 0 || v < 0 || u + v > 1) {
                        if (!pass)
                            continue;
                        u = clamp01(u), v = clamp01(v);
                        if (u + v > 1) {
                            const float s = u + v;
                            u /= s, v /= s;
                        }
                        const V2 q = e1 * u + e2 * v - p;
                        if (dot(q, q) > 2.1f)
                            continue;
                    }
                    bin = {t, u, v};
                }
        }
    return bins;
}

// Spreads colours a few texels beyond the charts so that filtering and mip levels do not pick up the background.
void pad(std::vector<std::uint8_t> &image, int channels, std::vector<std::uint8_t> filled, int side, int rounds) {
    for (int r = 0; r < rounds; ++r) {
        auto next = filled;
        parallel(
            std::size_t(side),
            [&](std::size_t y) {
                for (int x = 0; x < side; ++x) {
                    const std::size_t at = y * side + x;
                    if (filled[at])
                        continue;
                    int sum[3]{}, n = 0;
                    for (int j = -1; j <= 1; ++j)
                        for (int i = -1; i <= 1; ++i) {
                            const int u = x + i, v = int(y) + j;
                            if (u < 0 || v < 0 || u >= side || v >= side || !filled[std::size_t(v) * side + u])
                                continue;
                            for (int c = 0; c < channels; ++c)
                                sum[c] += image[(std::size_t(v) * side + u) * channels + c];
                            ++n;
                        }
                    if (!n)
                        continue;
                    for (int c = 0; c < channels; ++c)
                        image[at * channels + c] = std::uint8_t(sum[c] / n);
                    next[at] = 1;
                }
            },
            32);
        filled.swap(next);
    }
}

// Fewer triangles over the same vertices. The normals keep bevels and creases where they are.
// `tidy` drops specks that are smaller than the error; the light version keeps every piece it was given.
std::vector<std::uint32_t> reduce(const std::vector<std::uint32_t> &in, const std::vector<V3> &at,
                                  const std::vector<V3> &normals, unsigned triangles, bool tidy) {
    if (in.size() <= triangles * 3)
        return in;
    constexpr float kNormal = .005f; // metres of error that a normal turned by one radian counts for
    // The simplifier measures errors against the size of everything it is given, so it gets the vertices in use alone.
    std::vector<std::uint32_t> used, local, slot(at.size(), ~0u);
    std::vector<V3> p, n;
    Bounds box;
    for (const auto i : in) {
        if (slot[i] == ~0u)
            slot[i] = std::uint32_t(used.size()), used.push_back(i), p.push_back(at[i]), n.push_back(normals[i]),
            box.add(at[i]);
        local.push_back(slot[i]);
    }
    std::vector<std::uint32_t> out(in.size());
    const float weight = kNormal / maxOf(box.size());
    const float weights[3]{weight, weight, weight};
    out.resize(meshopt_simplifyWithAttributes(out.data(), local.data(), local.size(), &p[0].x, p.size(), sizeof(V3),
                                              &n[0].x, sizeof(V3), weights, 3, nullptr, triangles * 3, 1.f,
                                              tidy ? meshopt_SimplifyPrune : 0, nullptr));
    for (auto &i : out)
        i = used[i];
    return out;
}

std::uint8_t byte(float x) { return std::uint8_t(clamp01(x) * 255 + .5f); }

} // namespace

std::vector<std::vector<Moved>> poses(const Character &c) {
    std::vector<std::vector<Moved>> out(std::size_t(c.frames) * kSteps, Pose(c.rig).skin());
    for (const Clip &clip : c.clips) {
        const unsigned n = clip.count * kSteps;
        parallel(
            n,
            [&](std::size_t i) {
                const float u = clip.loops ? float(i) / float(n)
                                           : std::min(1.f, float(i) / float(std::max(1u, (clip.count - 1) * kSteps)));
                Pose pose(c.rig);
                c.animate(pose, clip, u);
                out[std::size_t(clip.first) * kSteps + i] = pose.skin();
            },
            1);
    }
    return out;
}

Asset build(const Character &c) {
    std::printf("%s\n", c.file.c_str());
    Asset asset;
    asset.bones = unsigned(c.rig.bones.size());
    asset.side = c.skin;

    // ---- Dense mesh of every layer, without what other layers hide -------------------------------------------
    std::vector<V3> points, scaled, normals;
    std::vector<std::uint32_t> tris;
    std::vector<Weights> weights;
    std::vector<short> layerOf;
    {
        const Stage stage("mesh");
        fine = false;
        for (std::size_t l = 0; l < c.layers.size(); ++l) {
            const Layer &layer = c.layers[l];
            const float cell = layer.cell * c.cellScale;
            Dense m = mesh(layer, cell);
            std::vector<Weights> w;
            if (layer.bone >= 0) {
                Weights one{};
                one[0] = {short(layer.bone), 1.f};
                w.assign(m.p.size(), one);
            } else
                w = spread(m, layer.soft, cell);
            std::vector<std::uint8_t> hidden(m.p.size());
            if (!layer.apart)
                parallel(m.p.size(), [&](std::size_t i) {
                    for (std::size_t o = 0; o < c.layers.size() && !hidden[i]; ++o)
                        if (o != l && !c.layers[o].apart)
                            hidden[i] = c.layers[o].field(m.p[i]).d < -.014f;
                });
            const auto base = std::uint32_t(points.size());
            normals.resize(base + m.p.size());
            parallel(m.p.size(), [&](std::size_t i) {
                normals[base + i] = normalize(gradient([&](V3 q) { return layer.field(q).d; }, m.p[i], cell * .8f));
            });
            const V3 middle = layer.box.middle();
            for (std::size_t i = 0; i < m.p.size(); ++i) {
                points.push_back(m.p[i]);
                scaled.push_back((m.p[i] - middle) * layer.share + middle + V3{float(l) * 9, 0, 0});
                weights.push_back(w[i]);
                layerOf.push_back(short(l));
            }
            for (std::size_t i = 0; i < m.tri.size(); i += 3)
                if (!(hidden[m.tri[i]] && hidden[m.tri[i + 1]] && hidden[m.tri[i + 2]]))
                    for (int k = 0; k < 3; ++k)
                        tris.push_back(base + m.tri[i + k]);
        }
        fine = true;
        std::printf("%8zu triangles", tris.size() / 3);
    }

    // ---- Simplify every layer to its own budget ---------------------------------------------------------------
    {
        const Stage stage("simplify");
        std::vector<std::uint32_t> all;
        for (std::size_t l = 0, at = 0; l < c.layers.size(); ++l) {
            std::vector<std::uint32_t> own;
            for (; at < tris.size() && layerOf[tris[at]] == short(l); at += 3)
                own.insert(own.end(), {tris[at], tris[at + 1], tris[at + 2]});
            own = reduce(own, scaled, normals, unsigned(float(c.layers[l].triangles) * c.full), true);
            all.insert(all.end(), own.begin(), own.end());
        }
        tris.swap(all);
        std::printf("%8zu triangles", tris.size() / 3);
    }

    // ---- Unwrap into one square ------------------------------------------------------------------------------
    std::vector<std::uint32_t> source; // dense vertex behind each final one
    {
        const Stage stage("unwrap");
        std::unique_ptr<xatlas::Atlas, decltype(&xatlas::Destroy)> atlas{xatlas::Create(), &xatlas::Destroy};
        std::vector<std::uint32_t> used, slot(points.size(), ~0u), local;
        for (const auto v : tris) {
            if (slot[v] == ~0u)
                slot[v] = std::uint32_t(used.size()), used.push_back(v);
            local.push_back(slot[v]);
        }
        std::vector<V3> at;
        for (const auto v : used)
            at.push_back(scaled[v]);
        xatlas::MeshDecl decl;
        decl.vertexPositionData = at.data(), decl.vertexPositionStride = sizeof(V3),
        decl.vertexCount = std::uint32_t(at.size());
        decl.indexData = local.data(), decl.indexCount = std::uint32_t(local.size()),
        decl.indexFormat = xatlas::IndexFormat::UInt32;
        if (xatlas::AddMesh(atlas.get(), decl) != xatlas::AddMeshError::Success)
            throw std::runtime_error("cannot unwrap " + c.file);
        xatlas::ChartOptions chart;
        chart.maxCost = 7, chart.normalDeviationWeight = 1.4f, chart.maxIterations = 3;
        xatlas::ComputeCharts(atlas.get(), chart);
        xatlas::PackOptions pack;
        pack.padding = std::max(2u, c.skin / 400), pack.resolution = c.skin, pack.bilinear = true;
        xatlas::PackCharts(atlas.get(), pack);
        for (float density = atlas->texelsPerUnit * 1.10f;; density *= .97f) { // the tightest fit in one page
            pack.texelsPerUnit = density;
            xatlas::PackCharts(atlas.get(), pack);
            if (atlas->atlasCount == 1)
                break;
        }
        const xatlas::Mesh &m = atlas->meshes[0];
        for (std::uint32_t i = 0; i < m.vertexCount; ++i) {
            const auto &v = m.vertexArray[i];
            source.push_back(used[v.xref]);
            Vertex out;
            out.p = points[used[v.xref]];
            out.uv = {v.uv[0] / float(c.skin), v.uv[1] / float(c.skin)};
            Weights w = weights[used[v.xref]];
            float top = 0;
            for (int k = 0; k < 4; ++k)
                top += w[k].second;
            int left = 255;
            for (int k = 3; k >= 0; --k) {
                out.bone[k] = std::uint8_t(std::max<short>(0, w[k].first));
                out.weight[k] = std::uint8_t(k ? std::lround(w[k].second / top * 255) : left);
                left -= out.weight[k];
            }
            asset.vertices.push_back(out);
        }
        asset.indices.assign(m.indexArray, m.indexArray + m.indexCount);
        std::printf("%5u charts, %2.0f%% full, %.0f texels/m", m.chartCount,
                    atlas->utilization ? atlas->utilization[0] * 100 : 0.f, atlas->texelsPerUnit);
    }
    { // smooth normals over the final triangles, shared across the seams of the skin
        std::map<std::uint32_t, V3> sum;
        for (std::size_t i = 0; i < asset.indices.size(); i += 3) {
            const std::uint32_t *t = &asset.indices[i];
            const V3 p[3]{asset.vertices[t[0]].p, asset.vertices[t[1]].p, asset.vertices[t[2]].p};
            const V3 n = normalize(cross(p[1] - p[0], p[2] - p[0]));
            for (int k = 0; k < 3; ++k)
                sum[source[t[k]]] +=
                    n * std::acos(std::clamp(dot(normalize(p[(k + 1) % 3] - p[k]), normalize(p[(k + 2) % 3] - p[k])),
                                             -1.f, 1.f));
        }
        for (std::size_t i = 0; i < asset.vertices.size(); ++i)
            asset.vertices[i].n = normalize(sum[source[i]]);
        std::vector<V3> at, turned;
        for (const auto v : source)
            at.push_back(scaled[v]), turned.push_back(normals[v]);
        for (std::size_t l = 0; l < c.layers.size(); ++l) {
            std::vector<std::uint32_t> own;
            for (std::size_t i = 0; i < asset.indices.size(); i += 3)
                if (layerOf[source[asset.indices[i]]] == short(l))
                    own.insert(own.end(), &asset.indices[i], &asset.indices[i] + 3);
            own = reduce(own, at, turned, unsigned(float(c.layers[l].triangles) * c.coarse), false);
            asset.coarse.insert(asset.coarse.end(), own.begin(), own.end());
        }
    }

    // ---- Bake ------------------------------------------------------------------------------------------------
    {
        const Stage stage("bake");
        const int side = int(c.skin);
        const auto bins = rasterize(asset, side);
        const std::size_t count = bins.size();
        std::vector<std::uint8_t> filled(count);
        asset.color.resize(count * 3), asset.surface.resize(count * 3), asset.extra.resize(count * 3),
            asset.tint.resize(count);
        const auto openness = [&](V3 p, V3 n, int own) { // light that reaches a point from its surroundings
            const V3 t = normalize(cross(n, std::fabs(n.y) < .8f ? V3{0, 1, 0} : V3{1, 0, 0})), b = cross(n, t);
            float seen = 0;
            const V3 dirs[5]{n, normalize(n + t), normalize(n - t), normalize(n + b), normalize(n - b)};
            const bool apart = c.layers[std::size_t(own)].apart;
            for (int k = 0; k < 5; ++k) {
                float open = 1;
                for (const float h : {.006f, .018f, .05f, .12f}) {
                    float d = h;
                    for (std::size_t l = 0; l < c.layers.size(); ++l)
                        if (apart ? int(l) == own : !c.layers[l].apart)
                            d = std::min(d, c.layers[l].field(p + dirs[k] * h).d);
                    open = std::min(open, .12f + 1.05f * std::max(0.f, d) / (h * (k ? .72f : 1.f)));
                }
                seen += std::min(open, 1.f) * (k ? 1.f : 1.6f);
            }
            return seen / 5.6f;
        };
        std::vector<float> open(count / 4, -1.f); // at half the resolution
        // How far the final triangles may lie from the sculpted surface that they stand for.
        Bounds figure;
        for (const auto &v : asset.vertices)
            figure.add(v.p);
        const float limit = std::clamp(.011f * maxOf(figure.size()), .020f, .050f);
        std::atomic<unsigned> covered = 0, astray = 0;
        // The surface behind a texel, `off` texels from its middle.
        const auto look = [&](std::size_t at, V2 off, V3 &p, V3 &n, V3 &t, V3 &b, int &layer) {
            const Bin &bin = bins[at];
            const std::uint32_t *tri = &asset.indices[std::size_t(bin.triangle) * 3];
            const Vertex &v0 = asset.vertices[tri[0]], &v1 = asset.vertices[tri[1]], &v2 = asset.vertices[tri[2]];
            const V2 d1 = v1.uv - v0.uv, d2 = v2.uv - v0.uv;
            const float det = d1.x * d2.y - d1.y * d2.x, texel = 1 / (det * float(side));
            const float b1 = bin.b1 + (off.x * d2.y - off.y * d2.x) * texel,
                        b2 = bin.b2 + (d1.x * off.y - d1.y * off.x) * texel, b0 = 1 - b1 - b2;
            p = v0.p * b0 + v1.p * b1 + v2.p * b2;
            n = normalize(v0.n * b0 + v1.n * b1 + v2.n * b2);
            const V3 along = ((v1.p - v0.p) * d2.y - (v2.p - v0.p) * d1.y) * (det < 0 ? -1.f : 1.f);
            const V3 across = ((v2.p - v0.p) * d1.x - (v1.p - v0.p) * d2.x) * (det < 0 ? -1.f : 1.f);
            t = normalize(along - n * dot(n, along)), b = cross(n, t);
            if (dot(b, across) < 0)
                b = -b;
            layer = layerOf[source[tri[0]]];
            const auto &field = c.layers[std::size_t(layer)].field;
            float shift = 0, d = field(p).d;
            for (int i = 0; i < 8 && std::fabs(d) > 2e-5f; ++i) {
                const float next = std::clamp(shift - d * .92f, -limit, limit), there = field(p + n * next).d;
                if (d * there < 0) { // the surface is between the two
                    float from = shift, to = next;
                    const float sign = d;
                    for (int k = 0; k < 6; ++k) {
                        shift = .5f * (from + to), d = field(p + n * shift).d;
                        (d * sign > 0 ? from : to) = shift;
                    }
                    break;
                }
                if (next == shift)
                    break;
                shift = next, d = there;
            }
            p = p + n * shift;
        };
        parallel(
            count / 4,
            [&](std::size_t i) {
                const std::size_t x = i % (side / 2) * 2, y = i / (side / 2) * 2;
                for (const std::size_t at :
                     {y * side + x, y * side + x + 1, (y + 1) * side + x, (y + 1) * side + x + 1})
                    if (bins[at].triangle != ~0u) {
                        V3 p, n, t, b;
                        int layer;
                        look(at, {}, p, n, t, b, layer);
                        ++covered, astray += std::fabs(c.layers[std::size_t(layer)].field(p).d) > .002f;
                        open[i] =
                            openness(p,
                                     normalize(gradient([&](V3 q) { return c.layers[std::size_t(layer)].field(q).d; },
                                                        p, .003f)),
                                     layer);
                        return;
                    }
            },
            256);
        std::printf("%5.2f%% of the skin off the surface",
                    100.f * float(astray) / float(std::max(1u, unsigned(covered))));
        parallel(
            count,
            [&](std::size_t at) {
                const Bin &bin = bins[at];
                if (bin.triangle == ~0u)
                    return;
                float ao = 1;
                { // openness between the four nearest samples of the smaller map
                    const int half = side / 2;
                    const float fx = float(at % side) * .5f - .25f, fy = float(at / side) * .5f - .25f;
                    float sum = 0, total = 0;
                    for (int j = 0; j < 2; ++j)
                        for (int i = 0; i < 2; ++i) {
                            const int x = std::clamp(int(std::floor(fx)) + i, 0, half - 1),
                                      y = std::clamp(int(std::floor(fy)) + j, 0, half - 1);
                            const float a = open[std::size_t(y) * half + x],
                                        k = (1.001f - std::fabs(fx - float(x))) * (1.001f - std::fabs(fy - float(y)));
                            if (a >= 0 && k > 0)
                                sum += a * k, total += k;
                        }
                    if (total > 0)
                        ao = sum / total;
                }
                constexpr V2 kPattern[4]{{-.125f, -.375f}, {.375f, -.125f}, {-.375f, .125f}, {.125f, .375f}};
                const bool edge = bin.b1 <= 0 || bin.b2 <= 0 || bin.b1 + bin.b2 >= 1; // padding around a chart
                const int samples = edge || c.draft ? 1 : 4;
                V3 color{}, bent{};
                float rough = 0, metal = 0, glow = 0, tint = 0;
                for (int s = 0; s < samples; ++s) {
                    V3 p, n, t, b;
                    int layer;
                    look(at, samples > 1 ? kPattern[s] : V2{}, p, n, t, b, layer);
                    const auto &field = c.layers[std::size_t(layer)].field;
                    const auto distance = [&](V3 q) { return field(q).d; };
                    Spot spot;
                    spot.p = p, spot.layer = layer, spot.ao = ao;
                    const Hit here = field(p);
                    spot.mat = here.mat;
                    spot.n = normalize(gradient(distance, p, .0007f));
                    if (dot(spot.n, n) < -.2f)
                        spot.n = n; // slipped through a thin wall
                    const V3 u = normalize(cross(spot.n, std::fabs(spot.n.y) < .8f ? V3{0, 1, 0} : V3{1, 0, 0})),
                             w = cross(spot.n, u);
                    constexpr float e = .0035f;
                    spot.curve = std::clamp((distance(p + u * e) + distance(p - u * e) + distance(p + w * e) +
                                             distance(p - w * e) - 4 * here.d) /
                                                (2 * e),
                                            -1.f, 1.f);
                    const Paint paint = c.paint(spot);
                    V3 fine = spot.n;
                    if (c.relief) {
                        constexpr float r = .0006f;
                        const float h = c.relief(p, spot.n, spot.mat);
                        fine = normalize(spot.n - u * ((c.relief(p + u * r, spot.n, spot.mat) - h) / r) -
                                         w * ((c.relief(p + w * r, spot.n, spot.mat) - h) / r));
                    }
                    const float up = std::max(.08f, dot(fine, n));
                    bent += normalize(V3{dot(fine, t), dot(fine, b), up}), color += max3(paint.color, {});
                    rough += paint.rough, metal += clamp01(paint.metal), glow += clamp01(paint.glow),
                        tint += clamp01(paint.tint);
                }
                const float share = 1 / float(samples);
                bent = normalize(bent);
                for (int k = 0; k < 3; ++k)
                    asset.color[at * 3 + k] = byte(std::pow(clamp01(color[k] * share), 1 / 2.2f));
                asset.surface[at * 3] = byte(bent.x * .5f + .5f), asset.surface[at * 3 + 1] = byte(bent.y * .5f + .5f),
                                   asset.surface[at * 3 + 2] = byte(rough * share);
                asset.extra[at * 3] = byte(metal * share), asset.extra[at * 3 + 1] = byte(ao),
                                 asset.extra[at * 3 + 2] = byte(glow * share);
                asset.tint[at] = byte(tint * share);
                filled[at] = 1;
            },
            512);
        for (std::size_t i = 0; i < count; ++i)
            if (!filled[i])
                asset.surface[i * 3] = asset.surface[i * 3 + 1] = 128;
        const int rounds = std::max(4, side / 128);
        pad(asset.color, 3, filled, side, rounds), pad(asset.surface, 3, filled, side, rounds);
        pad(asset.extra, 3, filled, side, rounds), pad(asset.tint, 1, filled, side, rounds);
        if (std::ranges::all_of(asset.tint, [](auto t) { return t == 0; }))
            asset.tint.clear();
    }
    asset.poses = poses(c);
    std::printf("  = %zu vertices, %zu + %zu triangles, %zu poses\n", asset.vertices.size(), asset.indices.size() / 3,
                asset.coarse.size() / 3, asset.poses.size());
    return asset;
}
