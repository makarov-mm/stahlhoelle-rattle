#include "physics/ContactWorld.h"

#include <algorithm>
#include <limits>
#include <ranges>
#include <stdexcept>
#include <utility>

namespace physics {
namespace {
constexpr double kInfinity = std::numeric_limits<double>::infinity();
constexpr double kCellSize = 8; // broad-phase grid, metres
constexpr int kSolverIterations = 12;
constexpr double kPenetrationSlop = .005; // overlap that is left uncorrected
constexpr double kCorrectionRate = .2;    // share of the remaining overlap removed per step
constexpr double kBounceSpeed = 1;        // slower approaches do not bounce
constexpr double kSleepLinear = .012, kSleepAngular = .05, kSleepDelay = .6;

constexpr double square(double x) { return x * x; }

// Corners in counter-clockwise order, starting at (+halfW, +halfH).
std::array<Vec2, 4> corners(const Body &b) {
    const double c = std::cos(b.angle), s = std::sin(b.angle);
    std::array<Vec2, 4> r{{{b.halfW, b.halfH}, {-b.halfW, b.halfH}, {-b.halfW, -b.halfH}, {b.halfW, -b.halfH}}};
    for (Vec2 &p : r)
        p = b.p + Vec2{p.x * c - p.z * s, p.x * s + p.z * c};
    return r;
}

// Faces 0..3 look along +X, +Z, -X, -Z of the body.
Vec2 faceNormal(const Body &b, int face) {
    static constexpr Vec2 normals[]{{1, 0}, {0, 1}, {-1, 0}, {0, -1}};
    return rotate(normals[face], b.angle);
}

constexpr double faceExtent(const Body &b, int face) { return face % 2 ? b.halfH : b.halfW; }

// Signed distance from face `face` of `a` to the deepest corner of a box.
double faceSeparation(const Body &a, int face, const std::array<Vec2, 4> &otherCorners) {
    const Vec2 n = faceNormal(a, face);
    const double offset = dot(n, a.p) + faceExtent(a, face);
    double best = kInfinity;
    for (Vec2 p : otherCorners)
        best = std::min(best, dot(n, p) - offset);
    return best;
}

// Clips the segment pq to the half-plane dot(n, x) <= offset; false if nothing is left.
bool clip(Vec2 &p, Vec2 &q, Vec2 n, double offset) {
    const double a = dot(n, p) - offset, b = dot(n, q) - offset;
    if (a > 0 && b > 0)
        return false;
    if (a > 0)
        p += (q - p) * (a / (a - b));
    else if (b > 0)
        q += (p - q) * (b / (b - a));
    return true;
}

// Applies `impulse` to b and its opposite to a, at world point p. Static and sleeping bodies do not move.
void applyContact(Body &a, Body &b, Vec2 p, Vec2 impulse) {
    if (!a.isStatic() && !a.sleeping) {
        a.v -= impulse * a.invMass;
        a.w -= cross(p - a.p, impulse) * a.invI;
    }
    if (!b.isStatic() && !b.sleeping) {
        b.v += impulse * b.invMass;
        b.w += cross(p - b.p, impulse) * b.invI;
    }
}

} // namespace

std::uint64_t ContactWorld::pairKey(const Body &a, const Body &b) {
    return (std::uint64_t{std::min(a.id, b.id)} << 32) | std::max(a.id, b.id);
}

void ContactWorld::collide(Body &a, Body &b) {
    if (std::abs(a.height - b.height) > (a.verticalExtent + b.verticalExtent) * .5)
        return;
    if (a.circle && b.circle) {
        const Vec2 d = b.p - a.p;
        const double r = a.radius + b.radius, len = d.length();
        if (len >= r)
            return;
        const Vec2 n = len < 1e-6 ? Vec2{1, 0} : d / len;
        Contact c{&a, &b, n};
        c.count = 1;
        c.p[0].p = a.p + n * a.radius;
        c.p[0].penetration = r - len;
        contacts_.push_back(c);
        return;
    }
    if (a.circle || b.circle) {
        Body &box = a.circle ? b : a;
        Body &circle = a.circle ? a : b;
        const Vec2 local = rotate(circle.p - box.p, -box.angle);
        const Vec2 nearest{std::clamp(local.x, -box.halfW, box.halfW), std::clamp(local.z, -box.halfH, box.halfH)};
        const Vec2 d = local - nearest;
        const double len = d.length();
        Vec2 n;
        double penetration;
        if (len > 1e-6) {
            if (len >= circle.radius)
                return;
            n = d / len;
            penetration = circle.radius - len;
        } else {
            // The centre is inside the box: push out through the nearest face.
            const double px = box.halfW - std::abs(local.x), pz = box.halfH - std::abs(local.z);
            if (px < pz) {
                n = {local.x >= 0 ? 1. : -1., 0};
                penetration = px + circle.radius;
            } else {
                n = {0, local.z >= 0 ? 1. : -1.};
                penetration = pz + circle.radius;
            }
        }
        n = rotate(n, box.angle);
        Contact c{&box, &circle, n};
        c.count = 1;
        c.p[0].p = circle.p - n * circle.radius;
        c.p[0].penetration = penetration;
        contacts_.push_back(c);
        return;
    }

    // Box against box: the face of least penetration becomes the reference face.
    const auto cornersA = corners(a), cornersB = corners(b);
    int bestFace = 0;
    Body *ref = &a;
    Body *inc = &b;
    double best = -kInfinity;
    for (int f = 0; f < 4; f++) {
        const double sep = faceSeparation(a, f, cornersB);
        if (sep > 0)
            return;
        if (sep > best) {
            best = sep;
            bestFace = f;
        }
    }
    for (int f = 0; f < 4; f++) {
        const double sep = faceSeparation(b, f, cornersA);
        if (sep > 0)
            return;
        if (sep > best + 1e-4) { // a face of `a` wins ties, which keeps the choice stable
            best = sep;
            bestFace = f;
            ref = &b;
            inc = &a;
        }
    }
    const Vec2 n = faceNormal(*ref, bestFace), t = perpendicular(n);
    // The incident face is the one that faces the reference face most squarely.
    int incident = 0;
    double opposition = kInfinity;
    for (int f = 0; f < 4; f++) {
        const double v = dot(faceNormal(*inc, f), n);
        if (v < opposition) {
            opposition = v;
            incident = f;
        }
    }
    const auto &verts = inc == &a ? cornersA : cornersB;
    Vec2 p = verts[(incident + 3) & 3], q = verts[incident];
    const double extent = bestFace % 2 ? ref->halfW : ref->halfH, centre = dot(t, ref->p); // along the face
    if (!clip(p, q, t, centre + extent) || !clip(p, q, -t, -centre + extent))
        return;
    const double offset = dot(n, ref->p) + faceExtent(*ref, bestFace);
    Contact c{ref, inc, n};
    for (Vec2 v : {p, q}) {
        const double penetration = offset - dot(n, v);
        if (penetration >= 0) {
            c.p[c.count].p = v;
            c.p[c.count].penetration = penetration;
            c.count++;
        }
    }
    if (c.count)
        contacts_.push_back(c);
}

// Fills the grid and lists every pair of bodies that share a cell.
void ContactWorld::findCandidates(std::span<Body *const> bodies) {
    // Bodies move little in a step: the cells of the last step are emptied and filled again,
    // not built anew, which took thousands of allocations a step. A cell that nothing stood in
    // last time is dropped.
    std::erase_if(grid_, [](auto &entry) {
        const bool unused = entry.second.empty();
        entry.second.clear();
        return unused;
    });
    candidates_.clear();
    const auto cell = [](double coordinate) { return static_cast<int>(std::floor(coordinate / kCellSize)); };
    for (Body *b : bodies) {
        const double c = std::abs(std::cos(b->angle)), s = std::abs(std::sin(b->angle));
        const double width = b->circle ? b->radius : c * b->halfW + s * b->halfH;
        const double depth = b->circle ? b->radius : s * b->halfW + c * b->halfH;
        const int x0 = cell(b->p.x - width), x1 = cell(b->p.x + width);
        const int z0 = cell(b->p.z - depth), z1 = cell(b->p.z + depth);
        for (int z = z0; z <= z1; z++)
            for (int x = x0; x <= x1; x++) {
                const auto key = (std::uint64_t{static_cast<std::uint32_t>(x)} << 32) | static_cast<std::uint32_t>(z);
                grid_[key].push_back(b);
            }
    }
    for (const auto &occupants : grid_ | std::views::values)
        for (std::size_t i = 0; i < occupants.size(); i++)
            for (std::size_t j = i + 1; j < occupants.size(); j++) {
                Body *a = occupants[i], *b = occupants[j];
                if ((a->isStatic() && b->isStatic()) || (a->sleeping && b->sleeping))
                    continue;
                if (a->id > b->id)
                    std::swap(a, b);
                candidates_.push_back({pairKey(*a, *b), a, b});
            }
    // Sorted candidate IDs make the solver deterministic independently of hash iteration. Two
    // bodies that share several cells are listed once for each: after the sort the repeats
    // stand together.
    std::ranges::sort(candidates_, {}, &Candidate::key);
    const auto repeats = std::ranges::unique(candidates_, {}, &Candidate::key);
    candidates_.erase(repeats.begin(), repeats.end());
}

// Wakes sleepers that are pushed, computes the effective masses and restores last step's impulses.
void ContactWorld::prepareContacts(double dt) {
    for (Contact &c : contacts_) {
        Body &a = *c.a;
        Body &b = *c.b;
        if (a.sleeping != b.sleeping) {
            const Body &awake = a.sleeping ? b : a;
            const Body &asleep = a.sleeping ? a : b;
            // A slow push from a heavy body can wake a lighter prop.
            const double leaning = dot(awake.v, c.n) * (a.sleeping ? -1 : 1);
            if (awake.v.length() + std::abs(awake.w) > .35 || (leaning > .02 && asleep.invMass > awake.invMass * 3)) {
                a.wake();
                b.wake();
            }
        }
        const auto found = warm_.find(pairKey(a, b));
        const bool reuse = found != warm_.end() && dot(c.n, found->second.normal) > .95;
        const Vec2 t = perpendicular(c.n);
        const double ma = a.sleeping ? 0 : a.invMass, mb = b.sleeping ? 0 : b.invMass;
        const double ia = a.sleeping ? 0 : a.invI, ib = b.sleeping ? 0 : b.invI;
        for (int k = 0; k < c.count; k++) {
            Point &p = c.p[k];
            const Vec2 ra = p.p - a.p, rb = p.p - b.p;
            const double kn = ma + mb + ia * square(cross(ra, c.n)) + ib * square(cross(rb, c.n));
            const double kt = ma + mb + ia * square(cross(ra, t)) + ib * square(cross(rb, t));
            p.massN = kn > 0 ? 1 / kn : 0;
            p.massT = kt > 0 ? 1 / kt : 0;
            p.vn0 = dot(b.velocityAt(p.p) - a.velocityAt(p.p), c.n);
            p.bias = -kCorrectionRate / dt * std::max(0., p.penetration - kPenetrationSlop);
            if (reuse) {
                p.normal = found->second.impulses[k].x;
                p.tangent = found->second.impulses[k].z;
            }
        }
    }
    for (const Contact &c : contacts_)
        for (int k = 0; k < c.count; k++) {
            const Point &p = c.p[k];
            applyContact(*c.a, *c.b, p.p, c.n * p.normal + perpendicular(c.n) * p.tangent);
        }
}

// Sequential impulses with accumulated clamping: normal impulses only push, friction stays in its cone.
void ContactWorld::solveContacts() {
    for (int iteration = 0; iteration < kSolverIterations; iteration++)
        for (Contact &c : contacts_) {
            Body &a = *c.a;
            Body &b = *c.b;
            const double friction = std::sqrt(a.friction * b.friction);
            const double restitution = std::max(a.restitution, b.restitution);
            const Vec2 t = perpendicular(c.n);
            for (int k = 0; k < c.count; k++) {
                Point &p = c.p[k];
                const double vn = dot(b.velocityAt(p.p) - a.velocityAt(p.p), c.n);
                const double push = std::max(p.vn0 < -kBounceSpeed ? -restitution * p.vn0 : 0., -p.bias);
                const double normal = std::max(0., p.normal - (vn - push) * p.massN);
                applyContact(a, b, p.p, c.n * (normal - p.normal));
                p.normal = normal;
                const double vt = dot(b.velocityAt(p.p) - a.velocityAt(p.p), t);
                const double tangent = std::clamp(p.tangent - vt * p.massT, -friction * normal, friction * normal);
                applyContact(a, b, p.p, t * (tangent - p.tangent));
                p.tangent = tangent;
            }
        }
}

void ContactWorld::storeImpulses() {
    warm_.clear();
    for (const Contact &c : contacts_) {
        Warm &w = warm_[pairKey(*c.a, *c.b)];
        w.normal = c.n;
        for (int k = 0; k < c.count; k++)
            w.impulses[k] = {c.p[k].normal, c.p[k].tangent};
    }
}

// Moves the bodies and puts those that have rested long enough to sleep.
void ContactWorld::integrate(std::span<Body *const> bodies, double dt) {
    for (Body *b : bodies) {
        if (b->isStatic() || b->sleeping)
            continue;
        b->p += b->v * dt;
        b->angle = wrap(b->angle + b->w * dt);
        if (b->v.length() < kSleepLinear && std::abs(b->w) < kSleepAngular) {
            b->sleepTimer += dt;
            if (b->sleepTimer > kSleepDelay) {
                b->sleeping = true;
                b->v = {};
                b->w = 0;
            }
        } else
            b->sleepTimer = 0;
    }
}

void ContactWorld::step(std::span<Body *const> bodies, double dt) {
    if (!(dt > 0 && dt <= .05))
        throw std::invalid_argument("Contact timestep must be in (0,.05]");
    contacts_.clear();
    findCandidates(bodies);
    for (const Candidate &c : candidates_)
        collide(*c.a, *c.b);
    prepareContacts(dt);
    solveContacts();
    storeImpulses();
    integrate(bodies, dt);
}

} // namespace physics
