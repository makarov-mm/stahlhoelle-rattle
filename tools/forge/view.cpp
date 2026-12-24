// Pictures for the sculptor: the bare fields, or a finished model under studio light with the shading of the game.

#include "sculpt.h"

#include <numeric>

namespace {

struct Camera {
    V3 eye, right, up, forward;
    float scale; // metres per pixel at the target
    int w, h;
    float away;
    Camera(const View &v, Bounds box) : w{v.width}, h{v.height} {
        V3 target = v.target;
        float span = v.span;
        const float yaw = v.yaw * kPi / 180, pitch = v.pitch * kPi / 180;
        forward = -V3{std::sin(yaw) * std::cos(pitch), std::sin(pitch), std::cos(yaw) * std::cos(pitch)};
        right = normalize(cross(forward, {0, 1, 0})), up = cross(right, forward);
        if (span <= 0) {
            target = box.middle();
            float x = 0, y = 0;
            for (int i = 0; i < 8; ++i) {
                const V3 q =
                    V3{i & 1 ? box.hi.x : box.lo.x, i & 2 ? box.hi.y : box.lo.y, i & 4 ? box.hi.z : box.lo.z} - target;
                x = std::max(x, std::fabs(dot(q, right))), y = std::max(y, std::fabs(dot(q, up)));
            }
            span = 2.08f * std::max(y, x * float(h) / float(w));
        }
        scale = span / float(h), away = span * 2.6f, eye = target - forward * away;
    }
    [[nodiscard]] V3 ray(float x, float y) const {
        return normalize(forward * away + right * ((x - float(w) * .5f) * scale) - up * ((y - float(h) * .5f) * scale));
    }
};

struct Look {
    V3 color{.5f, .5f, .5f};
    float rough = .5f, metal = 0, ao = 1, glow = 0;
};

float specular(V3 n, V3 v, V3 l, float rough) {
    const V3 h = normalize(v + l);
    const float nl = std::max(dot(n, l), 0.f), nv = std::max(dot(n, v), .05f), nh = std::max(dot(n, h), 0.f);
    const float a = sq(rough), a2 = sq(a), k = a * .5f;
    return a2 / sq(sq(nh) * (a2 - 1) + 1) * .25f / ((nl * (1 - k) + k) * (nv * (1 - k) + k));
}
V3 fresnel(V3 f0, float c) { return f0 + (V3{1, 1, 1} - f0) * std::pow(1 - clamp01(c), 5.f); }

// A dark studio with a soft box overhead, two strips at the sides and a dim floor.
V3 studio(V3 d, float rough) {
    const float soft = .06f + rough * .75f;
    V3 c = mix(V3{.030f, .034f, .042f}, V3{.16f, .19f, .24f}, smooth(-.5f, 1.f, d.y));
    c += V3{1.15f, 1.05f, .92f} * (1.6f * smooth(-soft, soft, d.y - .72f + rough * .2f) / (1 + rough * 2));
    c += V3{.35f, .75f, 1.f} * (1.5f * band(d.x - .88f, .05f, soft) * band(d.y - .15f, .45f, soft) / (1 + 3 * rough));
    c += V3{1.f, .55f, .28f} * (1.5f * band(d.x + .88f, .05f, soft) * band(d.y - .10f, .45f, soft) / (1 + 3 * rough));
    return c;
}

template <typename Blocked> V3 shade(const Look &m, V3 p, V3 n, V3 view, const Camera &cam, Blocked &&blocked) {
    struct Light {
        V3 dir, color;
        bool shadow;
    };
    const auto from = [&](float x, float y, float z) {
        return normalize(cam.right * x + V3{0, 1, 0} * y - cam.forward * z);
    };
    const Light lights[]{{from(-.62f, .78f, .75f), V3{1.f, .90f, .78f} * 1.75f, true},
                         {from(.95f, .20f, .55f), V3{.42f, .62f, .85f} * .45f, false},
                         {from(.75f, .45f, -.85f), V3{.45f, .78f, 1.f} * 1.9f, true},
                         {from(-.90f, .30f, -.75f), V3{1.f, .52f, .24f} * 1.6f, true}};
    if (dot(n, view) < 0)
        n = normalize(n - view * (1.02f * dot(n, view)));
    const float rough = std::max(m.rough, .06f);
    const V3 f0 = mix(V3{.042f, .042f, .042f}, m.color, m.metal), diffuse = m.color * (1 - m.metal);
    V3 sum = diffuse * mix(V3{.040f, .044f, .052f}, V3{.13f, .145f, .17f}, n.y * .5f + .5f) * m.ao;
    const V3 mirrored = n * (2 * dot(n, view)) - view;
    sum += studio(mirrored, rough) * fresnel(f0, dot(n, view) + rough * .35f) * (mix(.35f, 1.f, m.ao) * m.ao);
    for (const Light &l : lights) {
        const float nl = dot(n, l.dir);
        if (nl <= 0 || (l.shadow && blocked(p, l.dir)))
            continue;
        sum += (diffuse + fresnel(f0, dot(normalize(view + l.dir), view)) * specular(n, view, l.dir, rough)) * l.color *
               nl * mix(1.f, m.ao, .35f);
    }
    return sum + m.color * (m.glow * 2.4f);
}

void develop(std::vector<std::uint8_t> &out, std::size_t at, V3 c) { // filmic curve, then sRGB
    for (int k = 0; k < 3; ++k) {
        const float x = c[k] * .92f, y = x * (2.51f * x + .03f) / (x * (2.43f * x + .59f) + .14f);
        out[at * 3 + k] = std::uint8_t(std::pow(clamp01(y), 1 / 2.2f) * 255 + .5f);
    }
}
V3 backdrop(float y) { return mix(V3{.030f, .040f, .050f}, V3{.011f, .015f, .020f}, y); }

// ---- A small bounding volume hierarchy ----------------------------------------------------------------------
struct Tree {
    struct Node {
        Bounds box;
        std::uint32_t first, count;
    };
    std::vector<Node> nodes;
    std::vector<std::uint32_t> order;
    std::vector<V3> middle; // of each triangle
    const std::vector<V3> &p;
    const std::vector<std::uint32_t> &tri;
    Tree(const std::vector<V3> &points, const std::vector<std::uint32_t> &triangles) : p{points}, tri{triangles} {
        order.resize(tri.size() / 3);
        std::iota(order.begin(), order.end(), 0u);
        for (std::size_t t = 0; t < tri.size(); t += 3)
            middle.push_back((p[tri[t]] + p[tri[t + 1]] + p[tri[t + 2]]) * (1 / 3.f));
        nodes.push_back({{}, 0, std::uint32_t(order.size())});
        split(0);
    }
    void split(std::size_t n) {
        const auto first = nodes[n].first, count = nodes[n].count;
        Bounds box, mid;
        for (auto i = first; i < first + count; ++i) {
            for (int k = 0; k < 3; ++k)
                box.add(p[tri[order[i] * 3 + k]]);
            mid.add(middle[order[i]]);
        }
        nodes[n].box = box;
        if (count <= 4)
            return;
        const V3 s = mid.size();
        const int axis = s.x > s.y && s.x > s.z ? 0 : s.y > s.z ? 1 : 2;
        const auto half = first + count / 2;
        std::nth_element(order.begin() + first, order.begin() + half, order.begin() + first + count,
                         [&](auto a, auto b) { return middle[a][axis] < middle[b][axis]; });
        const auto child = std::uint32_t(nodes.size());
        nodes.push_back({{}, first, half - first}), nodes.push_back({{}, half, first + count - half});
        nodes[n].first = child, nodes[n].count = 0;
        split(child), split(child + 1);
    }
    struct Found {
        float t = 1e9f, u = 0, v = 0;
        std::uint32_t triangle = ~0u;
    };
    [[nodiscard]] Found cast(V3 o, V3 d, float limit, bool any) const {
        Found best;
        best.t = limit;
        const V3 inv{1 / d.x, 1 / d.y, 1 / d.z};
        std::uint32_t stack[64], n = 0;
        stack[n++] = 0;
        while (n) {
            const Node &node = nodes[stack[--n]];
            const V3 a = (node.box.lo - o) * inv, b = (node.box.hi - o) * inv, lo = min3(a, b), hi = max3(a, b);
            const float enter = std::max(maxOf(lo), 0.f), leave = std::min(hi.x, std::min(hi.y, hi.z));
            if (enter > leave || enter > best.t)
                continue;
            if (!node.count) {
                stack[n++] = node.first, stack[n++] = node.first + 1;
                continue;
            }
            for (auto i = node.first; i < node.first + node.count; ++i) {
                const V3 v0 = p[tri[order[i] * 3]], e1 = p[tri[order[i] * 3 + 1]] - v0,
                         e2 = p[tri[order[i] * 3 + 2]] - v0;
                const V3 h = cross(d, e2);
                const float det = dot(e1, h);
                if (std::fabs(det) < 1e-14f)
                    continue;
                const V3 s = o - v0, q = cross(s, e1);
                const float u = dot(s, h) / det, v = dot(d, q) / det, t = dot(e2, q) / det;
                if (u < 0 || v < 0 || u + v > 1 || t < 1e-4f || t >= best.t)
                    continue;
                best = {t, u, v, order[i]};
                if (any)
                    return best;
            }
        }
        return best;
    }
};

} // namespace

void renderFields(const Character &c, const View &view, const std::filesystem::path &png) {
    Bounds box;
    for (const auto &l : c.layers)
        box.add(l.box.lo), box.add(l.box.hi);
    const Camera cam(view, box);
    std::vector<std::uint8_t> rgb(std::size_t(cam.w) * cam.h * 3);
    const auto nearest = [&](V3 p, int &layer) {
        Hit best;
        for (std::size_t l = 0; l < c.layers.size(); ++l) {
            const Bounds &b = c.layers[l].box;
            const V3 q = max3(max3(b.lo - p, p - b.hi), {});
            const float out = length(q);
            if (out > best.d)
                continue;
            Hit h = out > .06f ? Hit{out} : c.layers[l].field(p);
            if (h.d < best.d)
                best = h, layer = int(l);
        }
        return best;
    };
    const auto distance = [&](V3 p) {
        int l = 0;
        return nearest(p, l).d;
    };
    parallel(
        std::size_t(cam.w) * cam.h,
        [&](std::size_t at) {
            const V3 d = cam.ray(float(at % cam.w) + .5f, float(at / cam.w) + .5f);
            develop(rgb, at, backdrop(float(at / cam.w) / float(cam.h)));
            float t = std::max(0.f, cam.away - length(box.size()));
            int layer = 0;
            for (int i = 0; i < 260 && t < cam.away + length(box.size()); ++i) {
                const V3 p = cam.eye + d * t;
                const Hit h = nearest(p, layer);
                if (h.d > cam.scale * .35f) {
                    t += h.d * .82f;
                    continue;
                }
                Spot s;
                s.p = p, s.mat = h.mat, s.layer = layer;
                const auto own = [&](V3 q) { return c.layers[std::size_t(layer)].field(q).d; };
                const float e = std::max(.0007f, cam.scale * .6f);
                s.n = normalize(V3{own(p + V3{e, 0, 0}) - own(p - V3{e, 0, 0}),
                                   own(p + V3{0, e, 0}) - own(p - V3{0, e, 0}),
                                   own(p + V3{0, 0, e}) - own(p - V3{0, 0, e})});
                const V3 u = normalize(cross(s.n, std::fabs(s.n.y) < .8f ? V3{0, 1, 0} : V3{1, 0, 0})),
                         w = cross(s.n, u);
                constexpr float k = .0035f;
                s.curve = std::clamp((own(p + u * k) + own(p - u * k) + own(p + w * k) + own(p - w * k) - 4 * own(p)) /
                                         (2 * k),
                                     -1.f, 1.f);
                float open = 1;
                for (const float a : {.006f, .018f, .05f, .12f})
                    open = std::min(open, .15f + 1.05f * std::max(0.f, distance(p + s.n * a)) / a);
                s.ao = std::min(open, 1.f);
                Look look{{.42f, .41f, .39f}, .55f, 0, s.ao, 0};
                V3 n = s.n;
                if (!view.clay) {
                    const Paint paint = c.paint(s);
                    look = {paint.color, paint.rough, paint.metal, s.ao, paint.glow};
                    if (c.relief) {
                        const float q = std::max(.0006f, cam.scale * .5f), h0 = c.relief(p, s.n, s.mat);
                        n = normalize(s.n - u * ((c.relief(p + u * q, s.n, s.mat) - h0) / q) -
                                      w * ((c.relief(p + w * q, s.n, s.mat) - h0) / q));
                    }
                }
                develop(rgb, at, shade(look, p, n, -d, cam, [&](V3 q, V3 l) {
                            for (float a = .012f; a < .9f;) {
                                const float r = distance(q + s.n * .004f + l * a);
                                if (r < .0012f)
                                    return true;
                                a += std::max(r, .006f);
                            }
                            return false;
                        }));
                break;
            }
        },
        256);
    writePng(png, cam.w, cam.h, rgb);
}

std::vector<std::uint8_t> render(const Asset &a, const View &view) {
    const auto &triangles = view.coarse ? a.coarse : a.indices;
    std::vector<V3> p, n;
    Bounds box;
    for (const auto &v : a.vertices) {
        V3 at = v.p, normal = v.n;
        if (view.pose >= 0) {
            const auto &pose = a.poses.at(std::size_t(view.pose));
            at = {}, normal = {};
            for (int k = 0; k < 4; ++k)
                if (v.weight[k]) {
                    const Moved &m = pose[v.bone[k]];
                    at += m(v.p) * (float(v.weight[k]) / 255),
                        normal += rotate(m.turn, v.n / m.scale) * (float(v.weight[k]) / 255);
                }
            normal = normalize(normal);
        }
        p.push_back(at), n.push_back(normal), box.add(at);
    }
    const Tree tree(p, triangles);
    const Camera cam(view, box);
    std::vector<std::uint8_t> rgb(std::size_t(cam.w) * cam.h * 3);
    constexpr int kGrid = 3;
    parallel(
        std::size_t(cam.w) * cam.h,
        [&](std::size_t at) {
            V3 sum{};
            for (int s = 0; s < kGrid * kGrid; ++s) {
                const V3 d = cam.ray(float(at % cam.w) + (float(s % kGrid) + .5f) / kGrid,
                                     float(at / cam.w) + (float(s / kGrid) + .5f) / kGrid);
                const auto hit = tree.cast(cam.eye, d, 1e9f, false);
                V3 c = backdrop(float(at / cam.w) / float(cam.h));
                if (hit.triangle != ~0u) {
                    const std::uint32_t *t = &triangles[hit.triangle * 3];
                    const float w0 = 1 - hit.u - hit.v;
                    const auto &v0 = a.vertices[t[0]], &v1 = a.vertices[t[1]], &v2 = a.vertices[t[2]];
                    V3 normal = normalize(n[t[0]] * w0 + n[t[1]] * hit.u + n[t[2]] * hit.v);
                    const V2 uv = v0.uv * w0 + v1.uv * hit.u + v2.uv * hit.v;
                    const V3 e1 = p[t[1]] - p[t[0]], e2 = p[t[2]] - p[t[0]], face = normalize(cross(e1, e2));
                    const V2 d1 = v1.uv - v0.uv, d2 = v2.uv - v0.uv;
                    const float det = d1.x * d2.y - d1.y * d2.x < 0 ? -1.f : 1.f;
                    V3 tangent = (e1 * d2.y - e2 * d1.y) * det, across = (e2 * d1.x - e1 * d2.x) * det;
                    tangent = normalize(tangent - normal * dot(normal, tangent));
                    V3 other = cross(normal, tangent);
                    if (dot(other, across) < 0)
                        other = -other;
                    const float fx = uv.x * float(a.side) - .5f, fy = uv.y * float(a.side) - .5f;
                    const int x = int(std::floor(fx)), y = int(std::floor(fy));
                    float value[9]{};
                    for (int k = 0; k < 4; ++k) {
                        const int i = std::clamp(x + (k & 1), 0, int(a.side) - 1),
                                  j = std::clamp(y + (k >> 1), 0, int(a.side) - 1);
                        const float share =
                            (k & 1 ? fx - float(x) : 1 - fx + float(x)) * (k >> 1 ? fy - float(y) : 1 - fy + float(y));
                        const std::size_t q = (std::size_t(j) * a.side + std::size_t(i)) * 3;
                        for (int b = 0; b < 3; ++b)
                            value[b] += share * std::pow(float(a.color[q + b]) / 255, 2.2f),
                                value[3 + b] += share * float(a.surface[q + b]) / 255,
                                value[6 + b] += share * float(a.extra[q + b]) / 255;
                    }
                    Look look{{value[0], value[1], value[2]}, value[5], value[6], value[7], smooth(.1f, .9f, value[8])};
                    const float nx = value[3] * 2 - 1, ny = value[4] * 2 - 1;
                    V3 bent = normalize(tangent * nx + other * ny +
                                        normal * std::sqrt(std::max(.02f, 1 - nx * nx - ny * ny)));
                    if (view.clay)
                        look = {{.42f, .41f, .39f}, .55f, 0, look.ao, 0};
                    if (dot(dot(face, normal) < 0 ? -face : face, d) > 0)
                        bent = -bent; // seen from behind, as in the game
                    const V3 at3 = cam.eye + d * hit.t, out = dot(face, d) < 0 ? face : -face;
                    c = shade(look, at3, bent, -d, cam, [&](V3 o, V3 l) {
                        return dot(out, l) <= 0 || tree.cast(o + out * .0015f, l, 5, true).triangle != ~0u;
                    });
                    if (view.wires) {
                        const float e = std::min({w0, hit.u, hit.v}) * std::sqrt(length(cross(e1, e2))) / cam.scale;
                        c = mix(V3{.1f, .9f, .6f}, c, smooth(.2f, 1.f, e));
                    }
                }
                sum += min3(c, {4, 4, 4});
            }
            develop(rgb, at, sum * (1.f / (kGrid * kGrid)));
        },
        256);
    return rgb;
}
