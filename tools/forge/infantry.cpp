// The garrison: infected riflemen in field gear and enforcers in powered riot armour.

#include "cast.h"
#include "gear.h"
#include "motion.h"

namespace {
using namespace human;
using namespace gear;

constexpr V3 kAxisX{1, 0, 0};

// A cylinder standing on `at` that looks along `out`: a lens, a lamp, a canister.
float disc(V3 p, V3 at, V3 out, float r, float from, float to, float bevel = .002f) {
    const V3 n = normalize(out);
    return cylinder(p, at + n * from, at + n * to, r, bevel);
}
float along(V3 p, V3 at, V3 out) { return dot(p - at, normalize(out)); }

// ---- Grunt ----------------------------------------------------------------------------------------------------
Hit fatigues(V3 p) {
    const Half f(p);
    const V3 q = f.q;
    Hit h = body(q, f.side, {.bulk = .96f, .cut = .6f, .waist = 1.04f});
    h.mat = Cloth;
    const float sleeve = q.x > .3f ? dot(q - kElbow, normalize(kWrist - kElbow)) / length(kWrist - kElbow)
                                   : 0; // bare below the rolled cuff
    if (sleeve > .30f && q.y < 1.26f) {
        h.mat = Skin;
        if (!f.side) { // the infection has taken this arm
            const Cells c = cells(p * 30.f + V3{snoise(p * 40.f), 0, snoise(p * 40.f + V3{5, 5, 5})} * .3f);
            const float swell =
                smooth(.62f, .12f, c.nearest) * smooth(.30f, .62f, noise(p * 13.f)) * smooth(.36f, .6f, sleeve);
            h.d -= .012f * swell + .005f * ridge(p * 24.f, 2);
            if (swell > .25f)
                h.mat = Flesh;
        }
        const float cuff = std::max(std::fabs(sleeve - .30f) * .25f - .014f, onLine(q, kElbow, kWrist).d - .052f);
        if (cuff < h.d)
            h.d = blend(h.d, cuff, .004f), h.mat = Cloth;
        return h;
    }
    // Loose jacket and trousers, gathered above the boots.
    h.d -= .009f + .006f * smooth(.95f, .80f, q.y) + .016f * band(q.y - .315f, .02f, .07f) -
           .012f * smooth(.27f, .22f, q.y);
    if (q.y < 1.0f)
        h.d -=
            folds(p, q.y - .60f, .011f, .11f) + folds(p, q.y - .92f, .010f, .10f) + folds(p, q.y - .33f, .012f, .07f);
    else if (q.x > .20f)
        h.d -= folds(p, dot(q - kElbow, normalize(kWrist - kShoulder)), .009f, .10f);
    else
        h.d -= folds(p, q.y - 1.12f, .008f, .10f);
    if (q.y < .86f && q.y > .58f) { // cargo pockets
        const V3 k = Placed{{.176f, .735f, .004f}, euler(0, 90, 2)}(q);
        float pocket = box(k, {.056f, .070f, .017f}, .012f);
        const float flap = box(k - V3{0, .052f, .003f}, {.058f, .022f, .018f}, .005f);
        pocket = groove(std::min(pocket, flap), std::fabs(k.x) - .046f, .0009f, .0012f);
        h.d = blend(h.d, pocket, .010f);
    }
    // A scarf wound around the neck.
    if (q.y > 1.40f && q.x < .20f) {
        const V3 w = p + V3{snoise(p * 11.f), snoise(p * 11.f + V3{3, 3, 3}), snoise(p * 11.f + V3{7, 1, 5})} * .016f;
        const V3 c{w.x, (w.y - 1.518f + .25f * w.z) * .95f, w.z + .006f};
        float scarf = std::hypot(std::hypot(c.x, c.z * .92f) - .078f, c.y) - .038f;
        scarf -= .009f * sq(ridge(V3{std::atan2(c.x, c.z) * 1.1f, c.y * 34, 0}, 2));
        join(h, scarf, Webbing, q.y > 1.53f ? Neck : Chest, .006f);
    }
    return h;
}

// Rows of webbing with bar tacks, sewn on the surface `d`.
float molle(float d, float u, float v, float pitch = .030f) {
    d = rib(d, wrap(v, pitch), pitch * .36f, .0026f);
    return std::fabs(wrap(v, pitch)) < pitch * .36f ? groove(d, wrap(u, .038f), .0011f, .0022f) : d;
}

Hit fieldKit(V3 p) {
    const Half f(p);
    const V3 q = f.q;
    const int side = f.side;
    Hit h;
    const Shape shape{.bulk = 1.0f};
    const V2 front{q.x, q.y};
    if (q.y > .80f && q.x < .34f) {
        const float hull = torsoHull(q, shape), under = body(q, side, {.cut = .7f}).d - .012f;
        if (q.y > 1.08f) {
            // ---- Plate carrier ----
            const float breast =
                both(both(hull - .036f, plane(q, {0, 1.32f, .150f}, normalize(V3{.20f, .10f, .97f})), .010f),
                     -.01f - q.z, .004f);
            float d = plate(blend(breast, under - .008f, .01f), 0,
                            polygon(front,
                                    {{0, 1.452f},
                                     {.060f, 1.452f},
                                     {.080f, 1.474f},
                                     {.116f, 1.452f},
                                     {.124f, 1.385f},
                                     {.146f, 1.335f},
                                     {.146f, 1.165f},
                                     {0, 1.160f}},
                                    .004f),
                            .009f);
            if (q.y < 1.385f)
                d = molle(d, q.x, q.y - 1.18f);
            join(h, d, Webbing, q.y > 1.27f ? Chest : Ribs);
            const float spine = both(both(hull - .032f, -q.z - .140f, .010f), q.z - .01f, .004f);
            d = plate(
                blend(spine, under - .008f, .01f), 0,
                polygon(front,
                        {{0, 1.472f}, {.085f, 1.478f}, {.128f, 1.440f}, {.146f, 1.335f}, {.146f, 1.165f}, {0, 1.160f}},
                        .004f),
                .009f);
            join(h, molle(d, q.x, q.y - 1.18f), Webbing, q.y > 1.27f ? Chest : Ribs);
            d = strap(hull - .020f, q.y - 1.232f, .054f, .007f);
            join(h, molle(d, q.z, q.y - 1.232f, .034f), Webbing, Ribs);
            join(h, strap(under - .004f, std::fabs(q.x - .098f) - (q.y > 1.42f ? 0 : .5f), .027f, .008f), Webbing,
                 Chest);
            // ---- Pouches with magazines, the admin panel, radio and lamp ----
            const struct {
                V3 at;
                float yaw;
            } mags[]{{{0, 1.222f, .158f}, 0}, {{.077f, 1.222f, .146f}, 17}};
            for (const auto &m : mags) {
                const V3 k = Placed{m.at, euler(0, m.yaw)}(q);
                const float mag = bevelBox(k - V3{0, .062f, -.001f}, {.0245f, .022f, .0095f}, .004f);
                join(h, groove(mag, std::fabs(k.x) - .014f, .001f, .0015f), Polymer, Ribs);
                float pouchD = box(k, {.032f, .054f, .0165f}, .006f);
                pouchD = groove(pouchD, k.y + .030f, .001f, .0014f);
                pouchD = rib(pouchD, k.x, .008f, .0025f);
                join(h, pouchD, Cloth, Ribs);
            }
            float admin = box(q - V3{0, 1.408f, .154f}, {.066f, .030f, .011f}, .006f);
            admin = emboss(admin, rect({p.x - .012f, q.y - 1.412f}, {.034f, .011f}), .0015f);
            join(h, admin, rect({p.x - .012f, q.y - 1.412f}, {.034f, .011f}) < 0 ? Cloth : Webbing, Chest);
            if (!side) {
                const V3 k = Placed{{.110f, 1.404f, .118f}, euler(4, 34)}(q);
                float set = bevelBox(k, {.024f, .052f, .016f}, .006f);
                set = sink(set, std::max(rect({k.x, k.y - .014f}, {.015f, .010f}, .002f), .013f - k.z));
                set = sink(set, std::max(slots(k.y + .024f, k.x, .007f, 4, .0018f, .014f), .013f - k.z));
                join(h, set, Polymer, Chest);
                join(h, cylinder(q, {.100f, 1.455f, .110f}, {.100f, 1.485f, .108f}, .0085f, .002f), Trim, Chest);
                join(h, cone(q, {.100f, 1.48f, .108f}, {.150f, 1.80f, .030f}, .0042f, .0024f), Polymer, Chest);
            } else {
                const V3 at{.106f, 1.474f, .066f}, out{.10f, -.06f, 1};
                join(h, disc(q, at, out, .0145f, -.030f, .022f, .003f), Polymer, Chest);
                join(h, disc(q, at, out, .0180f, .018f, .034f, .003f), Trim, Chest);
                join(h, disc(q, at, out, .0130f, .020f, .0355f), Light, Chest);
            }
            // ---- Pack and bedroll ----
            const V3 k = q - V3{0, 1.335f, -.208f};
            float pack = box(k, {.112f - .10f * std::max(0.f, k.y), .132f, .056f}, .034f);
            pack -= .006f * fbm(p * 14.f);
            pack = groove(pack, k.y - .062f + .02f * std::cos(k.x * 14), .0016f, .004f);
            pack = std::min(pack, box(k - V3{0, -.052f, -.052f}, {.074f, .056f, .026f}, .018f) - .003f * fbm(p * 20.f));
            int mat = Cloth;
            if (std::fabs(q.x - .060f) < .0115f)
                pack -= .0035f, mat = Webbing;
            join(h, pack, mat, Chest);
            const V3 r{q.x, q.y - 1.158f, q.z + .176f};
            float roll = std::max(std::hypot(r.y, r.z) - .045f - .004f * fbm(p * 22.f), q.x - .145f);
            roll = sink(roll,
                        std::max(std::fabs(wrap(std::hypot(r.y, r.z) - .0009f * std::atan2(r.y, r.z), .011f)) - .0012f,
                                 .140f - q.x));
            int cloth = Cloth;
            if (std::fabs(q.x - .080f) < .011f)
                roll -= .004f, cloth = Webbing;
            join(h, roll, cloth, Spine);
        }
        if (q.y < 1.12f) {
            const float hips = ellipsoid(q, {0, .975f, -.006f}, {.170f, .130f, .124f});
            join(h, strap(hips, q.y - 1.006f, .022f, .006f), Webbing, Pelvis);
            join(h,
                 groove(bevelBox(q - V3{0, 1.006f, .130f}, {.030f, .024f, .008f}, .004f),
                        rect({q.x, q.y - 1.006f}, {.019f, .013f}, .004f), .0012f, .002f),
                 Polymer, Pelvis);
            const struct {
                V3 at;
                float yaw;
                V3 half;
            } packs[]{{{.104f, .990f, .106f}, 40, {.030f, .040f, .018f}},
                      {{.166f, .984f, .030f}, 82, {.034f, .046f, .020f}},
                      {{.120f, .985f, -.104f}, 142, {.040f, .052f, .026f}}};
            for (const auto &k : packs) {
                int mat;
                const float d = pouch(Placed{k.at, euler(0, k.yaw)}(q), k.half, mat);
                join(h, d, mat, Pelvis);
            }
        }
    }
    if (q.y < .95f) {
        if (side && q.x < .30f) { // the sidearm
            const V3 k = Placed{{.196f, .790f, .010f}, euler(-6, 90, 3)}(q);
            float holster = std::max(bevelBox(k, {.034f, .078f, .019f}, .008f), polygon({k.x, k.y}, {{-.034f, .078f},
                                                                                                     {.034f, .078f},
                                                                                                     {.034f, .030f},
                                                                                                     {.018f, -.078f},
                                                                                                     {-.012f, -.078f},
                                                                                                     {-.034f, .020f}}));
            join(h, holster, Polymer, ThighR);
            const float grip = chamferBoth(
                polygon({k.x, k.y}, {{.030f, .070f}, {-.012f, .070f}, {-.034f, .128f}, {.004f, .138f}, {.028f, .096f}}),
                std::fabs(k.z) - .013f, .004f);
            join(h, grip, Ribbed, ThighR);
            join(h, strap(body(q, side, {.cut = .6f}).d - .020f, q.y - .800f, .015f), Webbing, ThighR);
            join(h, strap(body(q, side, {.cut = .6f}).d - .020f, q.y - .738f, .012f), Webbing, ThighR);
        }
        // ---- Knee pads ----
        const V3 k = q - V3{.119f, .520f, .060f};
        float knee = both(ellipsoid(k, {.066f, .088f, .056f}), k.z - .046f, .010f);
        knee = groove(knee, std::fabs(std::fabs(k.y) - .030f) - .012f, .0012f, .003f),
        knee = groove(knee, std::max(std::fabs(k.y) - .018f, std::fabs(k.x) - .026f), .0012f, .003f);
        if (k.z > -.02f)
            join(h, knee, Trim, Knee + side);
        const float calf = body(q, side, {.cut = .6f}).d - .018f;
        join(h, strap(calf, q.y - .555f - .15f * q.z, .011f), Webbing, Knee + side);
        join(h, strap(calf, q.y - .478f + .15f * q.z, .011f), Webbing, Knee + side);
    }
    return h;
}

Hit gruntLimbs(V3 p) {
    const Half f(p);
    const V3 q = f.q;
    const int side = f.side;
    Hit h;
    if (q.y > 1.26f && q.x > .12f) { // soft plates over the shoulders
        const V3 r = rotate(euler(0, 0, 24), q - V3{.222f, 1.452f, -.012f});
        float d = std::max(ellipsoid(r, {.078f, .080f, .084f}), -ellipsoid(r, {.060f, .062f, .066f}));
        d = chamferBoth(d, std::max({-.034f - r.y, -.040f - r.x, std::fabs(r.z) - .066f}), .006f);
        if (std::fabs(r.z) < .06f)
            d = molle(d, r.z, r.y, .030f);
        join(h, d, Webbing, Pad + side);
    }
    if (q.y > .85f && q.x > .28f) {
        const V3 e = Placed{{.404f, 1.250f, -.054f}, frameOf(kWrist - kShoulder, {0, 0, -1})}(q);
        const float pad = groove(both(ellipsoid(e, {.054f, .066f, .040f}), e.z - .030f, .008f), std::fabs(e.y) - .024f,
                                 .0012f, .003f);
        join(h, pad, Trim, Fore + side);
        const V3 g = handSpace(q);
        if (length(g) < .30f) {
            float hand = fist(g, .0030f, side);
            int mat = g.z < -.004f + .1f * std::fabs(g.x) ? Cloth : Ribbed;
            const float cuff =
                chamferBoth(std::hypot(g.x * .84f, g.z + .002f) - .036f, std::fabs(g.y - .002f) - .020f, .004f);
            if (cuff < hand)
                hand = cuff, mat = Webbing;
            const float shield = std::max(chamferBoth(box(g - V3{-.001f, .066f, -.004f}, {.038f, .024f, .024f}, .012f),
                                                      rect({g.x + .001f, g.y - .070f}, {.034f, .020f}, .008f), .004f),
                                          g.z + .013f);
            if (shield < hand)
                hand = shield, mat = Polymer;
            join(h, hand, mat, Hand + side);
        }
    }
    if (q.y < .36f) {
        const Boot b = boot(q, .010f, .255f);
        float upper = b.upper;
        const float tongue = std::fabs(q.x - .131f);
        if (q.z > 0 && q.y > .055f && tongue < .026f) { // laces
            upper = rib(upper, tongue - .021f, .004f, .0035f);
            if (tongue < .021f)
                upper = rib(upper, wrap(q.y + .35f * std::fabs(q.x - .131f), .0165f), .0034f, .0030f);
        }
        const float cap = plate(b.upper, .0035f, std::max(.118f - q.z, .024f - q.y), .003f),
                    counter = plate(b.upper, .0030f, std::max({q.z + .030f, q.y - .115f, .024f - q.y}), .003f);
        upper = std::min(upper, std::min(cap, counter));
        const int toe = q.z > .105f ? Toe + side : Foot + side;
        join(h, upper, Leather, q.y > .11f ? Shin + side : toe);
        join(h, b.sole, Ribbed, toe);
    }
    return h;
}

const V3 kLens{.0345f, 1.690f, .106f}, kLensOut{.40f, .05f, .915f};

Hit gruntHead(V3 p) {
    const V3 q{std::fabs(p.x), p.y, p.z};
    Hit h;
    join(h,
         blend(ellipsoid(q, {0, 1.700f, .000f}, {.082f, .100f, .100f}),
               ellipsoid(q, {0, 1.630f, .034f}, {.056f, .058f, .066f}), .04f),
         Webbing, Head);
    // ---- Respirator ----
    float mask = blend(ellipsoid(q, {0, 1.672f, .052f}, {.077f, .092f, .068f}),
                       ellipsoid(q, {0, 1.622f, .090f}, {.046f, .040f, .044f}), .03f);
    const float rim = q.z - .040f - .10f * (q.y - 1.68f);
    float face = both(mask, -rim, .004f);
    face = std::min(face, chamferBoth(mask - .005f, std::fabs(rim) - .007f, .003f));
    face =
        blend(face, capsule(q, {0, 1.700f, .118f}, {0, 1.745f, .098f}, .009f), .012f); // the bridge between the lenses
    face = groove(face, polyline({q.x, q.y}, {{0, 1.660f}, {.030f, 1.652f}, {.060f, 1.664f}}), .0013f, .0025f);
    join(h, face, Ribbed, Head);
    float eye = disc(q, kLens, kLensOut, .0305f, -.020f, .012f, .004f);
    eye = std::max(eye, -disc(q, kLens, kLensOut, .0245f, .004f, .03f));
    join(h, eye, Polymer, Head);
    join(h, disc(q, kLens, kLensOut, .0252f, -.01f, .0062f), Light, Head);
    const V3 at{.054f, 1.626f, .098f}, out{.70f, -.24f, .67f};
    join(h, disc(q, at, out, .022f, -.02f, .014f), Polymer, Head);
    float can = disc(q, at, out, .0300f, .010f, .042f, .004f);
    can = groove(can, along(q, at, out) - .021f, .0014f, .003f);
    const V3 c = Placed{at, frameOf({0, 1, 0}, out)}(q);
    can = sink(can, std::max(std::fabs(wrap(std::hypot(c.x, c.y), .0085f)) - .0018f, .038f - along(q, at, out)));
    join(h, can, Trim, Head);
    const V3 mouth{0, 1.612f, .126f}, speak{0, -.25f, .97f};
    float voice = disc(q, mouth, speak, .0215f, -.02f, .014f, .003f);
    voice = sink(voice, std::max(slots(q.y - 1.608f, q.x, .0075f, 4, .0017f, .014f), .010f - along(q, mouth, speak)));
    join(h, voice, Steel, Head);
    // ---- High-cut helmet ----
    float shell = ellipsoid(q, {0, 1.722f, -.008f}, {.108f, .112f, .133f});
    const float cut = polygon({q.z, q.y}, {{.20f, 1.752f},
                                           {.060f, 1.746f},
                                           {.032f, 1.722f},
                                           {-.030f, 1.716f},
                                           {-.052f, 1.672f},
                                           {-.20f, 1.664f},
                                           {-.20f, 1.90f},
                                           {.20f, 1.90f}});
    shell = chamferBoth(shell, cut, .004f);
    int mat = Plate;
    if (cut > -.010f)
        mat = Polymer, shell -= .0015f;
    const float patch = std::max(rect({q.x, q.z + .012f}, {.034f, .062f}, .006f), 1.79f - q.y);
    if (patch < 0)
        mat = Webbing;
    shell = emboss(shell, patch, .0018f),
    shell = emboss(shell, std::max(rect({q.z + .030f, q.y - 1.775f}, {.040f, .018f}, .004f), .05f - q.x), .0018f);
    for (const V2 b : {V2{.058f, 1.765f}, V2{-.092f, 1.720f}})
        shell = bolt(
            shell, q,
            {.1075f * std::sqrt(std::max(.05f, 1 - sq((b.x + .008f) / .133f) - sq((b.y - 1.722f) / .112f))), b.y, b.x},
            kAxisX, .0045f);
    join(h, shell, mat, Head);
    float rail = bevelBox(q - V3{.1075f, 1.738f, -.010f}, {.0065f, .011f, .044f}, .003f);
    rail = sink(rail, std::max({std::fabs(wrap(q.z, .014f)) - .0032f, .110f - q.x}));
    join(h, rail, Polymer, Head);
    join(h, bevelBox(Placed{{0, 1.779f, .117f}, euler(28)}(q), {.019f, .021f, .009f}, .004f), Trim, Head);
    // Night vision, turned up.
    const V3 lens{.0255f, 1.842f, .150f}, up{.06f, .66f, .75f};
    join(h, bevelBox(Placed{{0, 1.812f, .136f}, euler(38)}(q), {.012f, .030f, .009f}, .004f), Polymer, Head);
    join(h, bevelBox(Placed{{0, 1.836f, .144f}, euler(48)}(q), {.026f, .010f, .012f}, .004f), Polymer, Head);
    float tube = disc(q, lens, up, .0170f, -.034f, .030f, .003f);
    tube = std::min(tube, disc(q, lens, up, .0205f, .022f, .040f, .003f)),
    tube = std::min(tube, disc(q, lens, up, .0195f, -.040f, -.024f, .003f));
    tube = std::max(tube, -disc(q, lens, up, .0150f, .034f, .06f));
    join(h, tube, Trim, Head);
    join(h, disc(q, lens, up, .0155f, .02f, .0355f), Glass, Head);
    float battery = bevelBox(Placed{{0, 1.742f, -.140f}, euler(-12)}(q), {.036f, .024f, .012f}, .005f);
    join(h, groove(battery, q.x - .012f, .001f, .002f), Polymer, Head);
    // Hearing protection.
    const V3 ear = q - V3{.094f, 1.682f, -.004f};
    float cup = box(ear, {.017f, .036f, .027f}, .013f);
    cup = groove(cup, ear.x + .004f, .0013f, .003f),
    cup = emboss(cup, std::max(rect({ear.z, ear.y}, {.014f, .020f}, .006f), .005f - ear.x), .0015f);
    join(h, cup, Polymer, Head);
    join(h, capsule(q, {.098f, 1.720f, .030f}, {.066f, 1.640f, .064f}, .0055f), Webbing, Head);
    return h;
}

Hit shotgun(V3 p) {
    Hit h;
    const V2 s{p.z, p.y};
    const auto slab = [&](std::initializer_list<V2> outline, float half, float bevel, int mat) {
        join(h, chamferBoth(polygon(s, outline), std::fabs(p.x) - half, bevel), mat, Weapon);
    };
    slab({{-.070f, .036f}, {.135f, .030f}, {.150f, .044f}, {.150f, .092f}, {-.045f, .098f}, {-.074f, .082f}}, .0195f,
         .006f, Trim);
    slab({{-.300f, .090f}, {-.068f, .090f}, {-.068f, .050f}, {-.170f, .038f}, {-.235f, -.030f}, {-.300f, -.034f}},
         .0165f, .007f, Polymer);
    slab({{-.314f, .094f}, {-.298f, .094f}, {-.298f, -.038f}, {-.314f, -.038f}}, .0185f, .004f, Ribbed);
    slab({{-.014f, .038f}, {.026f, .038f}, {.010f, -.062f}, {-.034f, -.054f}}, .0145f, .008f, Ribbed);
    h.d = sink(h.d, std::max(rect({p.z - .062f, p.y - .066f}, {.036f, .011f}, .004f), .0165f - std::fabs(p.x)));
    const float guard = std::fabs(rect({p.z - .046f, p.y - .012f}, {.024f, .020f}, .010f)) - .0026f;
    join(h, std::max(guard, std::fabs(p.x) - .006f), Steel, Weapon);
    join(h, cylinder(p, {0, .078f, .13f}, {0, .078f, .560f}, .0122f, .002f), Steel, Weapon);
    join(h, cylinder(p, {0, .047f, .13f}, {0, .047f, .500f}, .0138f, .003f), Steel, Weapon);
    float shroud = cylinder(p, {0, .080f, .150f}, {0, .080f, .430f}, .0195f, .002f);
    shroud = std::max(shroud, .066f - p.y);
    shroud = sink(
        shroud, std::max(slots(wrap(p.z, .05f), std::fabs(p.x) + std::fabs(p.y - .098f) * .6f, .016f, 3, .0036f, .012f),
                         .0165f - std::hypot(p.x, p.y - .080f)));
    join(h, shroud, Trim, Weapon);
    float pump = bevelBox(p - V3{0, .044f, .285f}, {.0245f, .0235f, .078f}, .010f);
    pump = sink(pump, std::max({std::fabs(wrap(p.z - .285f, .013f)) - .0030f, .0215f - std::fabs(p.x),
                                std::fabs(p.z - .285f) - .062f}));
    join(h, pump, Polymer, Weapon);
    float ring = bevelBox(p - V3{0, .063f, .478f}, {.0195f, .031f, .011f}, .005f);
    join(h, bolt(ring, p, {.0195f, .063f, .478f}, kAxisX, .005f), Trim, Weapon);
    float brake = cylinder(p, {0, .078f, .540f}, {0, .078f, .598f}, .0180f, .003f);
    brake = sink(brake, std::max(std::fabs(wrap(p.z - .556f, .016f)) - .0036f, std::fabs(p.y - .078f) - .009f));
    join(h, std::max(brake, -cylinder(p, {0, .078f, .56f}, {0, .078f, .62f}, .0092f)), Steel, Weapon);
    slab({{-.030f, .096f}, {.145f, .094f}, {.145f, .104f}, {-.030f, .106f}}, .0095f, .002f, Steel);
    h.d = sink(h.d, std::max({std::fabs(wrap(p.z, .012f)) - .0028f, .1015f - p.y, p.z - .14f, -.025f - p.z}));
    const float sight =
        std::max(std::fabs(std::hypot(p.x, p.y - .122f) - .011f) - .0028f, std::fabs(p.z + .010f) - .006f);
    join(h, sight, Trim, Weapon);
    join(h, bevelBox(p - V3{0, .104f, .578f}, {.0025f, .013f, .009f}, .001f), Trim, Weapon);
    // Spare shells on the left side.
    join(h, bevelBox(p - V3{.0215f, .062f, .046f}, {.0045f, .019f, .062f}, .002f), Polymer, Weapon);
    for (int i = 0; i < 5; ++i) {
        const V3 k = p - V3{.0305f, .064f, -.002f + .0225f * float(i)};
        const float shell = cylinder(k, .0096f, .030f, .0015f);
        join(h, shell, k.y < -.018f ? Brass : Plate, Weapon);
    }
    return h;
}

// ---- Enforcer -------------------------------------------------------------------------------------------------
constexpr Shape kEnforcer{.bulk = 1.14f, .cut = .7f, .waist = 1.12f};

Hit undersuit(V3 p) {
    const Half f(p);
    const V3 q = f.q;
    Hit h = body(q, f.side, kEnforcer);
    h.d -= .008f;
    h.mat = Cloth;
    if (q.y > 1.48f || (std::fabs(q.y - 1.13f) < .10f && q.x > .06f) || (std::fabs(q.y - .515f) < .06f && q.y < .7f))
        h.mat = Ribbed;
    if (q.y < .92f && q.y > .28f)
        h.d -= folds(p, q.y - .60f, .006f, .10f) + folds(p, q.y - .92f, .006f, .10f);
    if (q.x > .22f && q.y > 1.05f)
        h.d -= folds(p, dot(q - kElbow, normalize(kWrist - kShoulder)), .005f, .08f);
    // Artificial muscle: cables that run along the limbs.
    if (h.mat == Ribbed && q.y < 1.4f)
        h.d = rib(h.d, wrap(std::atan2(q.x - (q.y < .8f ? .118f : 0), q.z) * .10f, .016f), .006f, .003f);
    return h;
}

Hit riotArmour(V3 p) {
    const Half f(p);
    const V3 q = f.q;
    const int side = f.side;
    Hit h;
    const V2 front{q.x, q.y};
    const float under = body(q, side, kEnforcer).d - .008f;
    if (q.y > .78f && q.x < .34f) {
        const float hull = torsoHull(q, {.bulk = 1.18f, .waist = 1.12f});
        if (q.y > 1.14f) {
            // ---- Breastplate: two heavy slabs that meet over the reactor ----
            const float facets =
                std::max({q.z - .212f, plane(q, {.090f, 1.440f, .196f}, normalize(V3{.26f, .58f, .77f})),
                          plane(q, {.100f, 1.330f, .198f}, normalize(V3{.34f, -.34f, .88f})),
                          plane(q, {.190f, 1.380f, .120f}, normalize(V3{.86f, .06f, .50f}))});
            float d = plate(blend(both(facets, hull - .085f, .014f), under - .012f, .01f), 0,
                            std::max(polygon(front, {{0, 1.500f},
                                                     {.070f, 1.512f},
                                                     {.120f, 1.540f},
                                                     {.186f, 1.505f},
                                                     {.214f, 1.420f},
                                                     {.204f, 1.325f},
                                                     {.150f, 1.245f},
                                                     {.055f, 1.212f},
                                                     {0, 1.218f}}),
                                     -.01f - q.z),
                            .010f);
            int mat = Plate;
            const float bay = polygon(front, {{0, 1.470f},
                                              {.034f, 1.460f},
                                              {.052f, 1.425f},
                                              {.052f, 1.345f},
                                              {.030f, 1.290f},
                                              {.036f, 1.215f},
                                              {0, 1.210f}});
            d = groove(d, bay, .0022f, .006f);
            if (bay < 0)
                mat = Trim;
            d = groove(d, polyline(front, {{.052f, 1.380f}, {.120f, 1.362f}, {.150f, 1.384f}, {.230f, 1.384f}}), .0018f,
                       .005f);
            d = emboss(d,
                       polygon(front, {{.072f, 1.402f},
                                       {.116f, 1.388f},
                                       {.146f, 1.410f},
                                       {.180f, 1.412f},
                                       {.168f, 1.470f},
                                       {.120f, 1.500f},
                                       {.076f, 1.482f}}),
                       .007f, .004f);
            d = emboss(d,
                       polygon(front, {{.066f, 1.352f},
                                       {.118f, 1.338f},
                                       {.146f, 1.352f},
                                       {.134f, 1.280f},
                                       {.074f, 1.252f},
                                       {.056f, 1.290f}}),
                       .005f, .004f);
            for (const V2 b : {V2{.088f, 1.470f}, V2{.158f, 1.462f}, V2{.128f, 1.300f}, V2{.076f, 1.280f}})
                if (length(front - b) < .03f && q.z > .06f) {
                    const bool high = b.y > 1.4f;
                    const V3 out = high ? normalize(V3{.26f, .58f, .77f}) : normalize(V3{.34f, -.34f, .88f}),
                             on = high ? V3{.090f, 1.440f, .196f} : V3{.100f, 1.330f, .198f};
                    const float before = d;
                    d = bolt(d, q,
                             {b.x, b.y,
                              on.z + ((high ? .007f : .005f) - out.x * (b.x - on.x) - out.y * (b.y - on.y)) / out.z},
                             out, .0075f);
                    if (d < before)
                        mat = Steel;
                }
            join(h, d, mat, Chest);
            const V3 core{0, 1.388f, .206f};
            float ring = std::max(disc(q, core, {0, 0, 1}, .040f, -.03f, .016f, .005f),
                                  -disc(q, core, {0, 0, 1}, .028f, .002f, .05f));
            const float around = std::atan2(q.x, q.y - core.y);
            ring = sink(
                ring, std::max(std::fabs(wrap(around, kTau / 8)) * .034f - .0030f, .012f - along(q, core, {0, 0, 1})));
            join(h, ring, Steel, Chest);
            join(h,
                 std::min(disc(q, core, {0, 0, 1}, .0285f, -.01f, .004f),
                          ellipsoid(q, core + V3{0, 0, .002f}, {.020f, .020f, .012f})),
                 Light, Chest);
            // ---- Gorget: the helmet sits deep in it ----
            const float lean = q.y - 1.556f + .30f * q.z;
            const float round = std::hypot(q.x, (q.z + .010f) * .92f) - .134f - .22f * lean;
            float collar = chamferBoth(std::fabs(round) - .015f, std::fabs(lean) - .055f, .008f);
            collar = groove(collar, lean - .022f, .0016f, .004f), collar = groove(collar, q.x - .030f, .0016f, .004f);
            join(h, collar, std::fabs(lean - .038f) < .016f ? Trim : Plate, Chest);
            // ---- Power unit with two exhausts ----
            const V3 k = q - V3{0, 1.385f, -.222f};
            float unit = bevelBox(k, {.128f, .148f, .066f}, .030f);
            unit = groove(unit, std::fabs(k.y - .012f) - .070f, .0018f, .005f),
            unit = sink(unit, std::max({slots(k.y - .012f, k.x, .0165f, 8, .0045f, .040f), k.z + .048f}));
            int metal = Trim;
            if (k.z < -.052f && std::fabs(k.x) < .038f && std::fabs(k.y - .012f) < .064f && unit > -.006f &&
                std::fabs(wrap(k.y - .012f + .0165f * .5f, .0165f)) < .0040f)
                metal = Light;
            join(h, unit, metal, Chest);
            join(h,
                 plate(both(hull - .060f, -q.z - .175f, .02f), 0,
                       std::max(polygon(front, {{0, 1.535f},
                                                {.120f, 1.535f},
                                                {.190f, 1.490f},
                                                {.205f, 1.380f},
                                                {.150f, 1.240f},
                                                {0, 1.215f}}),
                                q.z - .01f),
                       .010f),
                 Plate, Chest);
            const V3 base{.092f, 1.500f, -.240f}, top{.112f, 1.700f, -.292f};
            float pipe = cylinder(q, base, top, .026f, .004f);
            pipe = sink(pipe,
                        std::max(std::fabs(wrap(length(q - base), .022f)) - .0035f, .0225f - onLine(q, base, top).d));
            pipe = std::min(pipe, cylinder(q, mix(base, top, .74f), mix(base, top, .98f), .031f, .004f));
            pipe = std::max(pipe, -cylinder(q, mix(base, top, .80f), mix(base, top, 1.2f), .0215f));
            join(h, pipe, Steel, Chest);
            join(h, cylinder(q, mix(base, top, .5f), mix(base, top, .84f), .0225f), Light, Chest);
            static const Curve feed{
                {.052f, 1.250f, -.262f}, {.110f, 1.190f, -.250f}, {.168f, 1.190f, -.150f}, {.176f, 1.245f, -.060f}};
            join(h, hose(q, feed, .0125f, 95, .14f), Polymer, Ribs);
        }
        // ---- Abdomen ----
        if (q.y > .97f && q.y < 1.27f)
            for (int i = 0; i < 3; ++i) {
                const float y = 1.206f - .066f * float(i), v = q.y - y + (q.z > 0 ? .16f : .10f) * q.x;
                const float skin = blend(both(hull - .024f, std::fabs(q.z) - .148f, .012f), under - .009f, .008f);
                float d = plate(skin, 0, std::fabs(v) - .0315f, .006f);
                d = groove(d, q.x - .042f, .0015f, .004f), d = groove(d, q.x - .112f, .0015f, .004f);
                join(h, d, q.x < .042f && q.z > 0 ? Plate : Trim, i ? Spine : Ribs);
            }
        // ---- Belt, tassets and the plate between the legs ----
        if (q.y < 1.10f) {
            const float hips = ellipsoid(q, {0, .975f, -.006f}, {.186f, .140f, .136f});
            float belt = strap(hips, q.y - 1.008f, .028f, .009f);
            join(h, groove(belt, std::fabs(q.y - 1.008f) - .017f, .0012f, .002f), Trim, Pelvis);
            float buckle = bevelBox(q - V3{0, 1.008f, .146f}, {.044f, .034f, .013f}, .010f);
            buckle = sink(buckle, std::max(rect({q.x, q.y - 1.008f}, {.022f, .006f}), .152f - q.z));
            join(h, buckle, rect({q.x, q.y - 1.008f}, {.022f, .006f}) < 0 && q.z > .148f ? Light : Steel, Pelvis);
            float cod =
                plate(both(hips - .020f, q.z - .152f, .01f), 0,
                      std::max(polygon(front, {{0, .975f}, {.066f, .975f}, {.056f, .890f}, {.022f, .820f}, {0, .816f}}),
                               .02f - q.z),
                      .007f);
            join(h, groove(cod, polyline(front, {{0, .925f}, {.062f, .950f}}), .0015f, .004f), Plate, Pelvis);
            const V3 t = Placed{{.186f, .925f, .012f}, euler(0, 78, 8)}(q);
            float tasset = std::max(bevelBox(t, {.088f, .092f, .013f}, .007f), polygon({t.x, t.y}, {{-.088f, .092f},
                                                                                                    {.088f, .092f},
                                                                                                    {.080f, -.030f},
                                                                                                    {.044f, -.092f},
                                                                                                    {-.044f, -.092f},
                                                                                                    {-.080f, -.030f}}));
            tasset = std::max(tasset, ellipsoid(q, {0, .93f, -.004f}, {.214f, .30f, .172f}));
            tasset = groove(tasset, t.y - .010f, .0015f, .004f),
            tasset = emboss(tasset,
                            polygon({t.x, t.y}, {{-.050f, -.008f}, {.050f, -.008f}, {.030f, -.064f}, {-.030f, -.064f}}),
                            .004f);
            join(h, tasset, Plate, Pelvis);
            float rear =
                plate(blend(hips - .018f, under - .010f, .008f), 0,
                      std::max(polygon(front, {{0, .985f}, {.110f, .985f}, {.140f, .930f}, {.080f, .845f}, {0, .835f}}),
                               q.z + .02f),
                      .006f);
            join(h, groove(rear, q.x, .0020f, .005f), Trim, Pelvis);
        }
    }
    if (q.y < .92f) {
        const int thigh = Thigh + side, shin = Shin + side;
        static const Limb upper(kHip, kKnee, {.45f, 0, .89f});
        const Around a = upper.at(q, .10f);
        const V3 l = upper.local(q);
        const float facets = std::max({l.z - mix(.142f, .112f, clamp01(a.v / .4f)),
                                       plane(l, {.056f, 0, .126f}, normalize(V3{.66f, .04f, .75f})),
                                       plane(l, {-.056f, 0, .126f}, normalize(V3{-.66f, .04f, .75f}))});
        float d = plate(blend(both(facets, under - .042f, .012f), under - .012f, .01f), 0,
                        std::max(polygon({a.u, a.v}, {{-.064f, .095f},
                                                      {.090f, .060f},
                                                      {.104f, .130f},
                                                      {.092f, .300f},
                                                      {.046f, .345f},
                                                      {-.050f, .345f},
                                                      {-.082f, .285f},
                                                      {-.086f, .130f}}),
                                 -l.z),
                        .008f);
        d = groove(d, polyline({a.u, a.v}, {{-.09f, .185f}, {-.02f, .215f}, {.035f, .215f}, {.10f, .185f}}), .0017f,
                   .0045f);
        d = emboss(
            d,
            polygon(
                {a.u, a.v},
                {{-.046f, .238f}, {.050f, .238f}, {.056f, .300f}, {.030f, .326f}, {-.030f, .326f}, {-.052f, .296f}}),
            .006f, .004f);
        join(h, d, Plate, thigh);
        join(h, strap(under - .002f, a.v - .145f, .016f, .005f), Webbing, thigh),
            join(h, strap(under - .002f, a.v - .285f, .016f, .005f), Webbing, thigh);
        // ---- Knee: a wedge with a hinge ----
        const V3 k = q - V3{.119f, .525f, .066f};
        float knee =
            std::max({ellipsoid(k, {.078f, .110f, .070f}), plane(k, {0, .010f, .058f}, normalize(V3{0, .42f, .90f})),
                      plane(k, {0, .010f, .058f}, normalize(V3{0, -.38f, .92f})),
                      plane(k, {.040f, 0, .040f}, normalize(V3{.80f, 0, .60f})),
                      plane(k, {-.040f, 0, .040f}, normalize(V3{-.80f, 0, .60f}))});
        knee = groove(knee, std::fabs(k.y - .010f) - .034f, .0016f, .004f);
        join(h, knee, std::fabs(k.y - .010f) < .034f ? Plate : Trim, Knee + side);
        const V3 hinge{.186f, .515f, .010f};
        float joint = disc(q, hinge, kAxisX, .030f, -.018f, .010f, .004f);
        joint =
            sink(joint, std::max(std::fabs(std::hypot(q.y - hinge.y, q.z - hinge.z) - .018f) - .0022f, .192f - q.x));
        join(h, joint, Steel, Knee + side);
        // ---- Greave and its piston ----
        static const Limb lower(kKnee, kAnkle, {.06f, 0, 1});
        const Around g = lower.at(q, .070f);
        const V3 m = lower.local(q);
        const float calf = std::min(under, g.r - .062f);
        const float keel = std::max(plane(m, {0, .05f, .118f}, normalize(V3{.58f, .12f, .80f})),
                                    plane(m, {0, .05f, .118f}, normalize(V3{-.58f, .12f, .80f})));
        float s = plate(blend(both(keel, calf - .040f, .012f), calf - .012f, .01f), 0,
                        polygon({g.u, g.v}, {{-.044f, .058f},
                                             {.044f, .058f},
                                             {.092f, .100f},
                                             {.106f, .240f},
                                             {.080f, .352f},
                                             {.040f, .378f},
                                             {-.040f, .378f},
                                             {-.080f, .352f},
                                             {-.106f, .240f},
                                             {-.092f, .100f}}),
                        .008f);
        s = groove(s, polyline({std::fabs(g.u), g.v}, {{0, .130f}, {.046f, .155f}, {.046f, .300f}, {.10f, .320f}}),
                   .0017f, .0045f);
        s = sink(s, std::max(slots(g.v - .240f, std::fabs(g.u) - .024f, .017f, 4, .0040f, .012f), .024f - calf));
        join(h, s, Plate, shin);
        join(h,
             plate(calf, .016f,
                   std::max(polygon({kPi * .070f - std::fabs(g.u), g.v},
                                    {{0, .070f}, {.066f, .080f}, {.074f, .220f}, {.050f, .320f}, {0, .330f}}),
                            m.z),
                   .006f),
             Trim, shin);
        const V3 top{.196f, .470f, -.012f}, foot{.182f, .150f, -.034f};
        join(h, cylinder(q, top, mix(top, foot, .56f), .0150f, .003f), Trim, shin),
            join(h, cylinder(q, mix(top, foot, .5f), foot, .0095f), Steel, shin);
        join(h, disc(q, foot, kAxisX, .019f, -.02f, .012f, .003f), Trim, shin);
    }
    return h;
}

Hit riotLimbs(V3 p) {
    const Half f(p);
    const V3 q = f.q;
    const int side = f.side;
    Hit h;
    if (q.y > 1.24f && q.x > .08f) {
        // ---- Pauldrons: a slab over a rounded lower lame ----
        const V3 r = rotate(euler(0, 0, 16), q - V3{.262f, 1.496f, -.014f});
        float lame = std::max({ellipsoid(r - V3{0, -.030f, 0}, {.108f, .104f, .116f}),
                               -ellipsoid(r - V3{0, -.030f, 0}, {.088f, .086f, .096f}), -.090f - r.y, -.056f - r.x});
        join(h, groove(lame, r.y + .062f, .0015f, .004f), Trim, Pad + side);
        float slab = std::max({bevelBox(r - V3{.008f, .004f, 0}, {.108f, .080f, .126f}, .034f),
                               plane(r, {.050f, .070f, 0}, normalize(V3{.42f, .91f, 0})),
                               plane(r, {.106f, .010f, 0}, normalize(V3{.96f, .28f, 0})), -.046f - r.y});
        slab = std::max(slab, -box(r - V3{-.020f, -.050f, 0}, {.092f, .090f, .098f}, .03f));
        const V2 face{r.z, r.y};
        slab = groove(slab, std::max(std::fabs(r.z) - .092f, -.030f - r.y), .0018f, .005f);
        int mat = Plate;
        // The number of the unit.
        const float number = std::min(digit({(-r.z * (side ? -1.f : 1.f) + .017f) * 38, (r.y - .012f) * 38}, 0),
                                      digit({(-r.z * (side ? -1.f : 1.f) - .017f) * 38, (r.y - .012f) * 38}, 7)) /
                             38;
        if (r.x > .06f && number < 0 && slab > -.004f)
            mat = Skin; // stencilled: see the paint
        slab = sink(slab, std::max(rect({face.x, face.y + .030f}, {.060f, .0045f}, .002f), .098f - r.x));
        if (rect({face.x, face.y + .030f}, {.060f, .0045f}, .002f) < 0 && r.x > .09f && slab > -.007f)
            mat = Light;
        join(h, slab, mat, Pad + side);
    }
    if (q.y > .85f && q.x > .28f) {
        const V3 e = Placed{{.408f, 1.250f, -.056f}, frameOf(kWrist - kShoulder, {0, 0, -1})}(q);
        join(h,
             groove(std::max({ellipsoid(e, {.062f, .078f, .050f}), plane(e, {0, 0, .040f}, normalize(V3{.4f, 0, .92f})),
                              plane(e, {0, 0, .040f}, normalize(V3{-.4f, 0, .92f}))}),
                    std::fabs(e.y) - .034f, .0015f, .004f),
             Trim, Fore + side);
        static const Limb arm(kElbow, kWrist, {.62f, .70f, .34f});
        const Around a = arm.at(q, .055f);
        const V3 l = arm.local(q);
        const float flesh = body(q, side, kEnforcer).d - .008f;
        // ---- Gauntlet ----
        const float facets =
            std::max({l.z - .084f, -.062f - l.z, plane(l, {.040f, 0, .072f}, normalize(V3{.72f, .06f, .69f})),
                      plane(l, {-.040f, 0, .072f}, normalize(V3{-.72f, .06f, .69f})),
                      plane(l, {.060f, 0, -.030f}, normalize(V3{.86f, 0, -.50f})),
                      plane(l, {-.060f, 0, -.030f}, normalize(V3{-.86f, 0, -.50f}))});
        float d = plate(blend(both(facets, flesh - .032f, .010f), flesh - .010f, .010f), 0,
                        std::fabs(a.v - .150f) - .098f + .25f * std::max(0.f, -l.z), .008f);
        d = groove(d, a.v - .092f, .0016f, .0045f),
        d = groove(d, std::max(std::fabs(l.x) - .026f, std::fabs(a.v - .165f) - .058f), .0015f, .004f);
        int mat = l.z > .03f && std::fabs(l.x) < .026f && std::fabs(a.v - .165f) < .058f ? Trim : Plate;
        if (mat == Trim)
            d = sink(d, std::max(slots(a.v - .165f, l.x, .016f, 6, .0040f, .016f), .070f - l.z));
        join(h, d, mat, a.v > .16f ? Fore + side : Fore + side);
        const V3 g = handSpace(q);
        if (length(g) < .30f) {
            float hand = fist(g, .0055f, side);
            int skin = Polymer;
            const float cuff =
                chamferBoth(std::hypot(g.x * .84f, g.z + .002f) - .044f, std::fabs(g.y + .002f) - .022f, .005f);
            if (cuff < hand)
                hand = cuff, skin = Trim;
            const float shield = std::max(chamferBoth(box(g - V3{-.001f, .056f, -.004f}, {.046f, .042f, .032f}, .012f),
                                                      rect({g.x + .001f, g.y - .058f}, {.041f, .036f}, .008f), .006f),
                                          g.z + .014f);
            if (shield < hand)
                hand = groove(shield, g.y - .056f, .0014f, .004f), skin = Plate;
            for (int i = 0; i < 4; ++i) {
                const float knuckle =
                    bevelBox(g - V3{.032f - .0212f * float(i), .096f, -.016f}, {.0088f, .012f, .010f}, .004f);
                if (knuckle < hand)
                    hand = knuckle, skin = Steel;
            }
            join(h, hand, skin, Hand + side);
        }
    }
    if (q.y < .36f) {
        const Boot b = boot(q, .020f, .25f);
        const int toe = q.z > .105f ? Toe + side : Foot + side;
        float upper = b.upper;
        int mat = Trim;
        const float cap = std::max(plate(b.upper, .010f, std::max({.092f - q.z, q.y - .098f, .022f - q.y}), .006f),
                                   plane(q, {0, .080f, .120f}, normalize(V3{0, .80f, .60f})));
        if (cap < upper)
            upper = cap, mat = Plate;
        const float heel = plate(b.upper, .009f, std::max({q.z + .036f, q.y - .120f, .022f - q.y}), .006f);
        if (heel < upper)
            upper = heel, mat = Plate;
        const float instep = plate(
            b.upper, .008f,
            std::max({std::fabs(q.x - .131f) - .034f,
                      std::fabs(dot(q - V3{.13f, .120f, .050f}, normalize(V3{0, .7f, -.7f}))) - .040f, -.01f - q.z}),
            .005f);
        if (instep < upper)
            upper = instep, mat = Polymer;
        join(h, upper, mat, q.y > .13f ? Shin + side : toe);
        join(h, b.sole - .004f, Ribbed, toe);
    }
    return h;
}

Hit riotHelmet(V3 p) {
    const V3 q{std::fabs(p.x), p.y, p.z};
    int mat = Plate;
    float d = ellipsoid(q, {0, 1.705f, -.004f}, {.122f, .128f, .142f});
    // A blunt prow: one brow plate, one jaw plate and the slit between them.
    const float wedge = std::max({q.z - .160f, plane(q, {.040f, 1.68f, .160f}, normalize(V3{.62f, 0, .78f})),
                                  plane(q, {.100f, 1.68f, .080f}, normalize(V3{.95f, 0, .30f})),
                                  plane(q, {0, 1.750f, .150f}, normalize(V3{0, .93f, .37f})),
                                  plane(q, {0, 1.600f, .130f}, normalize(V3{0, -.86f, .50f})),
                                  plane(q, {.070f, 1.790f, .06f}, normalize(V3{.62f, .78f, 0})), .0f - q.z});
    d = blend(d, wedge, .012f);
    const V2 f{q.x, q.y};
    const float slit = polygon(
        f, {{0, 1.694f}, {.034f, 1.698f}, {.118f, 1.722f}, {.118f, 1.734f}, {.034f, 1.716f}, {0, 1.710f}}, .001f);
    const float brow = q.y - 1.716f - .16f * q.x;
    if (q.z > -.02f) {
        d = brow > 0 ? d - .006f * smooth(.06f, .0f, brow) : d;
        d = groove(d, polyline(f, {{0, 1.664f}, {.040f, 1.668f}, {.064f, 1.640f}, {.064f, 1.560f}}), .0018f, .005f);
        if (brow < -.02f && f.x < .064f && q.z > .06f)
            mat = Trim;
        d = std::max(d, -std::max(slit, .03f - q.z));
        const float glass =
            std::max({d - 9.f, slit, q.z - .146f, plane(q, {.040f, 1.68f, .146f}, normalize(V3{.62f, 0, .78f})),
                      plane(q, {.092f, 1.70f, .076f}, normalize(V3{.95f, 0, .30f})), .03f - q.z});
        if (glass < d)
            d = glass, mat = Light;
        const V3 jaw = Placed{{0, 1.612f, .150f}, euler(18)}(q);
        d = sink(d, std::max({slots(jaw.x - .024f, jaw.y, .012f, 3, .0032f, .020f), std::fabs(jaw.z) - .03f}));
    }
    // Crest, bolts and the filters below the cheeks.
    const float crest =
        std::max({q.x - .013f, ellipsoid(q, {0, 1.708f, -.012f}, {.10f, .152f, .166f}), 1.75f - q.y, q.z - .10f});
    if (crest < d)
        d = groove(crest, std::fabs(q.z + .03f) - .04f, .0015f, .004f), mat = Trim;
    d = groove(d, plane(q, {.085f, 1.76f, 0}, normalize(V3{.75f, .66f, 0})), .0016f, .004f);
    const V3 at{.084f, 1.640f, .078f}, out{.72f, -.22f, .66f};
    float can = disc(q, at, out, .030f, -.03f, .036f, .006f);
    can = groove(can, along(q, at, out) - .016f, .0018f, .004f);
    const V3 c = Placed{at, frameOf({0, 1, 0}, out)}(q);
    can = sink(can, std::max(std::fabs(wrap(std::hypot(c.x, c.y), .010f)) - .0022f, .030f - along(q, at, out)));
    if (can < d)
        d = can, mat = Steel;
    const V3 ear = q - V3{.120f, 1.712f, -.020f};
    float pod = cylinder(V3{ear.y, ear.x, ear.z}, .036f, .012f, .005f);
    pod = sink(pod, std::max(std::fabs(std::hypot(ear.y, ear.z) - .020f) - .0025f, .007f - ear.x));
    if (pod < d)
        d = pod, mat = Trim;
    return {d, short(mat), Head};
}

// A plasma carbine: a fat receiver, three coils around the barrel and a cell in front of the grip.
Hit plasmaGun(V3 p) {
    Hit h;
    const V2 s{p.z, p.y};
    const auto slab = [&](std::initializer_list<V2> outline, float half, float bevel, int mat) {
        join(h, chamferBoth(polygon(s, outline), std::fabs(p.x) - half, bevel), mat, Weapon);
    };
    slab({{-.090f, .040f},
          {.060f, .026f},
          {.210f, .030f},
          {.240f, .062f},
          {.215f, .118f},
          {-.030f, .128f},
          {-.100f, .104f}},
         .029f, .011f, Plate);
    h.d = groove(h.d, polyline(s, {{-.10f, .074f}, {.02f, .074f}, {.05f, .092f}, {.24f, .092f}}), .0014f, .004f);
    slab({{-.016f, .036f}, {.028f, .036f}, {.012f, -.066f}, {-.038f, -.056f}}, .016f, .008f, Ribbed);
    slab({{-.250f, .108f}, {-.085f, .108f}, {-.085f, .060f}, {-.190f, .048f}, {-.225f, -.020f}, {-.262f, -.020f}},
         .019f, .008f, Trim);
    slab({{-.274f, .112f}, {-.250f, .112f}, {-.250f, -.028f}, {-.274f, -.028f}}, .022f, .005f, Ribbed);
    const float guard = std::fabs(rect({p.z - .048f, p.y - .010f}, {.026f, .022f}, .010f)) - .0030f;
    join(h, std::max(guard, std::fabs(p.x) - .007f), Steel, Weapon);
    slab({{.090f, .034f}, {.165f, .034f}, {.180f, -.055f}, {.110f, -.062f}}, .021f, .008f, Trim); // the cell
    if (rect({p.z - .134f, p.y + .012f}, {.018f, .024f}, .004f) < 0 && std::fabs(p.x) > .015f && h.d > -.003f)
        h.mat = Light;
    join(h, cylinder(p, {0, .080f, .20f}, {0, .080f, .520f}, .0150f, .002f), Steel, Weapon);
    for (int i = 0; i < 4; ++i) {
        const float z = .268f + .052f * float(i);
        float coil = std::max(cylinder(p, {0, .080f, z - .014f}, {0, .080f, z + .014f}, .0330f, .006f),
                              -cylinder(p, {0, .080f, z - .004f}, {0, .080f, z + .004f}, .0360f) + .006f);
        join(h, coil, Trim, Weapon);
        join(h, cylinder(p, {0, .080f, z + .014f}, {0, .080f, z + .038f}, .0205f), i < 3 ? Light : Steel, Weapon);
    }
    slab({{.215f, .044f}, {.470f, .036f}, {.470f, .020f}, {.230f, .014f}}, .017f, .006f, Plate); // under the coils
    float muzzle = std::max(cylinder(p, {0, .080f, .480f}, {0, .080f, .545f}, .0270f, .008f),
                            -cylinder(p, {0, .080f, .50f}, {0, .080f, .58f}, .0150f));
    muzzle = sink(muzzle, std::max(std::fabs(wrap(std::atan2(p.x, p.y - .080f), kTau / 6)) * .024f - .0040f,
                                   std::fabs(p.z - .528f) - .012f));
    join(h, muzzle, Steel, Weapon);
    slab({{-.02f, .124f}, {.18f, .120f}, {.18f, .132f}, {-.02f, .136f}}, .012f, .003f, Steel);
    h.d = sink(h.d, std::max({std::fabs(wrap(p.z, .013f)) - .003f, .130f - p.y}));
    join(h, bevelBox(p - V3{0, .154f, .050f}, {.017f, .020f, .046f}, .008f), Polymer, Weapon);
    if (std::hypot(p.x, p.y - .156f) < .011f && std::fabs(p.z - .050f) > .040f && h.d > -.004f)
        h.mat = Light;
    return h;
}

} // namespace

Character soldier() {
    Character c;
    c.file = "soldier.mdl";
    constexpr float size = 1.67f / 1.80f;
    c.rig = skeleton(size);
    const Fit fit{size};
    c.layers = {{.name = "fatigues",
                 .field = fit.field(fatigues),
                 .box = fit.box({-.62f, .16f, -.20f}, {.62f, 1.62f, .20f}),
                 .cell = .0042f,
                 .triangles = 4800,
                 .share = .9f},
                {.name = "kit",
                 .field = fit.field(fieldKit),
                 .box = fit.box({-.26f, .40f, -.30f}, {.26f, 1.83f, .22f}),
                 .cell = .0032f,
                 .triangles = 5000,
                 .soft = 0},
                {.name = "limbs",
                 .field = fit.field(gruntLimbs),
                 .box = fit.box({-.72f, 0, -.15f}, {.72f, 1.58f, .22f}),
                 .cell = .0032f,
                 .triangles = 3600,
                 .soft = 0},
                {.name = "head",
                 .field = fit.field(gruntHead),
                 .box = fit.box({-.14f, 1.54f, -.17f}, {.14f, 1.90f, .21f}),
                 .bone = Head,
                 .cell = .0025f,
                 .triangles = 4800,
                 .share = 1.35f},
                {.name = "weapon",
                 .field = shotgun,
                 .box = {{-.05f, -.08f, -.33f}, {.05f, .15f, .61f}},
                 .bone = Weapon,
                 .cell = .0024f,
                 .triangles = 3400,
                 .share = .85f,
                 .apart = true}};
    Scheme scheme{.cloth = hex(0x5d5a42),
                  .plate = hex(0x5a5c47),
                  .trim = hex(0x2c2e2a),
                  .light = hex(0xff9a1c),
                  .leather = hex(0x4a3828),
                  .skin = hex(0x8f8f80),
                  .wear = .9f,
                  .dirt = 1.25f};
    scheme.camo = true, scheme.camoDark = hex(0x2f3226), scheme.camoLight = hex(0x8a7d5a);
    c.paint = [scheme](const Spot &s) {
        if (s.layer == 4) {
            Scheme gun = scheme;
            gun.plate = hex(0x8a2418), gun.dirt = .5f;
            return paint(s, gun);
        }
        Paint m = paint(s, scheme);
        if (s.layer == 3 && s.mat == Light) { // dim light deep behind round glasses
            const V3 q = V3{std::fabs(s.p.x), s.p.y, s.p.z} * (1 / size);
            const float r = length(q - kLens - normalize(kLensOut) * dot(q - kLens, normalize(kLensOut)));
            m.glow = mix(.85f, .16f, smooth(.002f, .021f, r)),
            m.color = mix(m.color, hex(0x7a2c04), smooth(.004f, .024f, r)), m.rough = .10f;
        }
        if (s.layer == 0 && (s.mat == Skin || s.mat == Flesh)) { // corruption under the skin
            const float vein = smooth(.80f, .93f, ridge(s.p * 19.f, 2)) * (s.p.x > 0 ? 1.f : .45f);
            m.color = mix(m.color, hex(0x4a1010), .75f * vein);
            if (s.p.x > 0 && s.mat == Flesh)
                m.color = mix(m.color * .8f, hex(0xc08a4a), .45f * smooth(.25f, .7f, s.curve));
        }
        return m;
    };
    c.relief = relief;
    const motion::Rifle hold{.figure = {.size = size, .walkSpeed = .9f, .runSpeed = 3.4f, .crouch = .055f, .lean = 9},
                             .support = motion::cradle({0, .021f, .285f}),
                             .fire = 4,
                             .keys = 9,
                             .death = motion::Fall::Back};
    c.animate = [hold](Pose &pose, const Clip &clip, float u) { motion::rifle(pose, clip, u, hold); };
    c.clips = {{"stand", 0, 8, true},    {"walk", 90, 24, true}, {"run", 73, 8, true},
               {"attack", 81, 9, false}, {"pain", 40, 6, false}, {"death", 8, 10, false}};
    c.frames = 114;
    return c;
}

Character enforcer() {
    Character c;
    c.file = "enforcer.mdl";
    constexpr float size = 1.78f / 1.86f;
    c.rig = skeleton(size);
    const Fit fit{size};
    c.layers = {{.name = "suit",
                 .field = fit.field(undersuit),
                 .box = fit.box({-.62f, .10f, -.18f}, {.62f, 1.62f, .18f}),
                 .cell = .0046f,
                 .triangles = 2600,
                 .share = .75f},
                {.name = "armour",
                 .field = fit.field(riotArmour),
                 .box = fit.box({-.27f, .10f, -.33f}, {.27f, 1.73f, .25f}),
                 .cell = .0033f,
                 .triangles = 6600,
                 .soft = 0},
                {.name = "limbs",
                 .field = fit.field(riotLimbs),
                 .box = fit.box({-.72f, 0, -.18f}, {.72f, 1.64f, .24f}),
                 .cell = .0033f,
                 .triangles = 5000,
                 .soft = 0},
                {.name = "helmet",
                 .field = fit.field(riotHelmet),
                 .box = fit.box({-.17f, 1.55f, -.20f}, {.17f, 1.88f, .19f}),
                 .bone = Head,
                 .cell = .0027f,
                 .triangles = 4000,
                 .share = 1.3f},
                {.name = "weapon",
                 .field = plasmaGun,
                 .box = {{-.05f, -.08f, -.29f}, {.05f, .19f, .56f}},
                 .bone = Weapon,
                 .cell = .0025f,
                 .triangles = 4200,
                 .share = .85f,
                 .apart = true}};
    const Scheme scheme{.cloth = hex(0x26282b),
                        .plate = hex(0x4c5257),
                        .trim = hex(0x23262a),
                        .light = hex(0xff3a12),
                        .skin = hex(0xd8d2c0),
                        .wear = 1.05f,
                        .dirt = .85f};
    c.paint = [scheme](const Spot &s) {
        const bool stencil = s.layer == 2 && s.mat == Skin;
        const V3 q = V3{std::fabs(s.p.x), s.p.y, s.p.z} * (1 / size);
        Scheme own = scheme;
        if (stencil)
            own.plate = hex(0xd4cdb8);
        // Signal red on the edges that a crowd sees first.
        else if (s.mat == Plate && ((s.layer == 1 && q.y > 1.14f && q.z > .05f && q.x > .055f &&
                                     q.y < 1.372f - .1f * std::fabs(q.x - .12f) && q.y > 1.30f) ||
                                    (s.layer == 2 && q.y > 1.51f + .28f * (q.x - .26f) && q.x > .15f) ||
                                    (s.layer == 3 && q.y > 1.716f + .16f * q.x && q.z > .02f)))
            own.plate = hex(0x8e1f14);
        Spot t = s;
        if (stencil)
            t.mat = Plate;
        return paint(t, own);
    };
    c.relief = relief;
    const motion::Rifle hold{.figure = {.size = size,
                                        .walkSpeed = .8f,
                                        .runSpeed = 3.8f,
                                        .stance = .175f,
                                        .crouch = .060f,
                                        .lean = 8,
                                        .weight = 1.35f,
                                        .stagger = .14f},
                             .ready = {-.125f, 1.105f, .270f},
                             .aim = {-.105f, 1.170f, .295f},
                             .support = motion::cradle({0, .017f, .335f}),
                             .fire = 5,
                             .keys = 10,
                             .death = motion::Fall::Front,
                             .girth = 1.25f};
    c.animate = [hold](Pose &pose, const Clip &clip, float u) { motion::rifle(pose, clip, u, hold); };
    c.clips = {{"stand", 0, 7, true},     {"walk", 7, 16, true},  {"run", 23, 8, true},
               {"attack", 31, 10, false}, {"pain", 66, 4, false}, {"death", 41, 14, false}};
    c.frames = 70;
    return c;
}
