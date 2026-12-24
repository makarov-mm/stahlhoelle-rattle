// The player in sealed combat armour. The arena bots wear the same in their own colours.

#include "cast.h"
#include "gear.h"
#include "motion.h"

namespace {
using namespace human;
using namespace gear;

Hit vanguardHelmet(V3 p) {
    const V3 q{std::fabs(p.x), p.y + .010f, p.z};
    int mat = Plate;
    // Crown, brow and a wedge of a face, all cut from flat panels.
    float d = ellipsoid(q, {0, 1.702f, .004f}, {.112f, .122f, .132f});
    d = both(d, q.x - .101f, .020f);
    d = both(d, plane(q, {0, 1.812f, .020f}, normalize(V3{0, 1, .10f})), .030f);
    const float wedge = std::max({q.z - .146f, plane(q, {.046f, 1.66f, .146f}, normalize(V3{.72f, 0, .69f})),
                                  plane(q, {0, 1.590f, .118f}, normalize(V3{.10f, -.80f, .60f})),
                                  plane(q, {.098f, 1.66f, .060f}, normalize(V3{.98f, -.18f, 0})), q.y - 1.735f,
                                  plane(q, {0, 1.735f, .118f}, normalize(V3{0, .62f, .78f})), .02f - q.z,
                                  plane(q, {0, 1.596f, 0}, normalize(V3{0, -1, -.12f}))});
    d = blend(d, wedge, .012f);
    d = chamferBoth(d, plane(q, {0, 1.590f, -.05f}, normalize(V3{0, -1, -.35f})), .006f);
    mat = Plate;
    const V2 f{q.x, q.y};
    // The face plate below the visor is dark, the crown carries a raised keel.
    const float mask =
        polygon(f, {{0, 1.668f}, {.030f, 1.672f}, {.074f, 1.700f}, {.104f, 1.694f}, {.104f, 1.560f}, {0, 1.560f}});
    if (q.z > .02f) {
        d = groove(d, mask, .0016f, .0030f);
        if (mask < 0)
            mat = Trim;
    }
    const float keel =
        std::max(q.x - .017f - .012f * smooth(1.74f, 1.82f, q.y), 1.752f - q.y - .4f * std::max(0.f, -q.z));
    d = emboss(d, keel, .0065f, .003f);
    d = groove(d, plane(q, {.060f, 1.77f, .03f}, normalize(V3{.80f, .55f, .15f})) + .0f, .0012f, .0025f);
    // Visor: a sunken strip of black glass with a line of light behind it.
    const float visor = polygon(f,
                                {{0, 1.676f},
                                 {.026f, 1.680f},
                                 {.066f, 1.708f},
                                 {.104f, 1.710f},
                                 {.106f, 1.738f},
                                 {.060f, 1.742f},
                                 {.022f, 1.728f},
                                 {0, 1.726f}},
                                .002f);
    if (q.z > .025f && visor < .004f) {
        const float glass = std::max(d + .0055f, visor);
        d = std::max(d, -visor);
        const float eye = polygon(f, {{.010f, 1.694f},
                                      {.030f, 1.698f},
                                      {.066f, 1.718f},
                                      {.094f, 1.721f},
                                      {.094f, 1.729f},
                                      {.062f, 1.729f},
                                      {.026f, 1.713f},
                                      {.010f, 1.710f}});
        if (glass < d)
            d = glass, mat = eye < 0 ? Light : Glass;
    }
    // Jaw vents and the breather.
    const V3 jaw = Placed{{.055f, 1.622f, .128f}, euler(-14, 40)}(q);
    if (std::fabs(jaw.z) < .03f)
        d = sink(d, std::max(slots(jaw.y + jaw.x * .3f, jaw.x, .0105f, 3, .0026f, .016f), std::fabs(jaw.z) - .02f));
    const float snout = bevelBox(q - V3{0, 1.612f, .138f}, {.021f, .017f, .016f}, .007f);
    if (snout < d)
        d = snout, mat = Steel;
    if (std::fabs(q.x) < .02f && q.z > .14f)
        d = sink(d, std::max(slots(q.y - 1.612f, q.x, .008f, 3, .0019f, .013f), .148f - q.z));
    // Ear pods.
    const V3 ear = q - V3{.103f, 1.690f, -.012f};
    float pod = cylinder(V3{ear.y, ear.x, ear.z}, .034f, .013f, .005f);
    pod = sink(pod, std::max(std::fabs(std::hypot(ear.y, ear.z) - .022f) - .0022f, .009f - ear.x));
    if (pod < d)
        d = pod, mat = std::hypot(ear.y, ear.z) < .010f && ear.x > .010f ? Light : Trim;
    if (p.x < 0) { // the antenna on the right ear
        const float rod = cone(q, {.108f, 1.700f, -.030f}, {.116f, 1.840f, -.075f}, .0045f, .0018f);
        if (rod < d)
            d = rod, mat = Polymer;
    }
    return {d, short(mat), Head};
}

Hit vanguardArmour(V3 p) {
    const Half f(p);
    const V3 q = f.q;
    const int side = f.side;
    const Shape shape{.bulk = 1.04f};
    const float under = body(q, side, {.cut = .8f}).d - .006f;
    Hit h;
    if (q.y > .80f && q.x < .30f) {
        const float hull = torsoHull(q, shape);
        const V2 front{q.x, q.y};
        // ---- Breastplate: flat facets that meet in crisp edges, laid over the hull of the chest ----
        if (q.y > 1.18f) {
            const V3 real = q;
            const V3 q = (real - V3{0, 1.37f, 0}) * (1 / 1.09f) + V3{0, 1.37f, 0}; // a heroic chest
            const V2 front{q.x, q.y};
            const float facets =
                std::max({q.z - .158f, plane(q, {.078f, 1.425f, .146f}, normalize(V3{.30f, .46f, .84f})),
                          plane(q, {.086f, 1.315f, .152f}, normalize(V3{.36f, -.26f, .90f})),
                          plane(q, {.150f, 1.375f, .098f}, normalize(V3{.84f, .04f, .54f}))});
            const float skin = both(facets, hull - .052f, .012f);
            float d = plate(blend(skin, under - .010f, .01f), 0,
                            std::max(polygon(front, {{0, 1.482f},
                                                     {.046f, 1.490f},
                                                     {.084f, 1.507f},
                                                     {.150f, 1.478f},
                                                     {.176f, 1.405f},
                                                     {.166f, 1.322f},
                                                     {.120f, 1.262f},
                                                     {.050f, 1.238f},
                                                     {0, 1.244f}}),
                                     -.02f - q.z),
                            .007f);
            int mat = Plate;
            const float sternum = polygon(
                front, {{0, 1.478f}, {.022f, 1.478f}, {.027f, 1.400f}, {.020f, 1.300f}, {.034f, 1.243f}, {0, 1.240f}});
            d = groove(d, sternum, .0017f, .0045f);
            if (sternum < 0)
                mat = Trim;
            d = groove(d, polyline(front, {{.026f, 1.388f}, {.092f, 1.372f}, {.130f, 1.392f}, {.180f, 1.392f}}), .0014f,
                       .0035f);
            d = emboss(d,
                       polygon(front, {{.044f, 1.402f},
                                       {.090f, 1.388f},
                                       {.128f, 1.408f},
                                       {.146f, 1.440f},
                                       {.120f, 1.470f},
                                       {.052f, 1.466f}}),
                       .0050f);
            d = emboss(d,
                       polygon(front, {{.036f, 1.368f},
                                       {.088f, 1.355f},
                                       {.120f, 1.368f},
                                       {.112f, 1.300f},
                                       {.062f, 1.276f},
                                       {.042f, 1.296f}}),
                       .0032f);
            const float lamp = polygon(front, {{0, 1.442f}, {.010f, 1.436f}, {.010f, 1.372f}, {0, 1.364f}}, .001f);
            if (lamp < .003f && q.z > .1f) {
                d = sink(d, std::max(lamp, .150f - q.z));
                const float glow = std::max(lamp + .0012f, std::fabs(q.z - .149f) - .004f);
                if (glow < d)
                    d = glow, mat = Light;
            }
            for (const V2 b : {V2{.054f, 1.456f}, V2{.128f, 1.444f}, V2{.096f, 1.296f}})
                if (length(front - b) < .02f && q.z > .05f) {
                    const float before = d;
                    const V3 out = b.y > 1.4f ? normalize(V3{.30f, .46f, .84f}) : normalize(V3{.36f, -.26f, .90f});
                    const V3 on = b.y > 1.4f ? V3{.078f, 1.425f, .146f} : V3{.086f, 1.315f, .152f};
                    d = bolt(d, q, {b.x, b.y, on.z + (.0060f - out.x * (b.x - on.x) - out.y * (b.y - on.y)) / out.z},
                             out);
                    if (d < before)
                        mat = Steel;
                }
            if (d < h.d)
                h = {d, short(mat), Chest};
            // ---- Collar ring ----
            const float ring = std::hypot(q.x, (q.z + .012f) * .94f) - .090f - .10f * (q.y - 1.50f);
            float lip =
                chamferBoth(std::fabs(ring) - .0085f, std::fabs(q.y - 1.518f + .34f * (q.z + .01f)) - .040f, .005f);
            lip = groove(lip, q.y - 1.522f + .34f * (q.z + .01f), .0012f, .003f);
            join(h, lip, std::fabs(q.x) < .030f && q.z > 0 ? Steel : Trim, Chest);
            // ---- Back plate and power pack ----
            const float rear =
                std::max({-q.z - .148f, plane(q, {.090f, 1.40f, -.135f}, normalize(V3{.42f, .30f, -.86f})),
                          plane(q, {.085f, 1.28f, -.135f}, normalize(V3{.40f, -.25f, -.88f}))});
            float b = plate(blend(both(rear, hull - .040f, .012f), under - .008f, .01f), 0,
                            std::max(polygon(front, {{0, 1.500f},
                                                     {.070f, 1.500f},
                                                     {.150f, 1.470f},
                                                     {.172f, 1.390f},
                                                     {.150f, 1.300f},
                                                     {.080f, 1.225f},
                                                     {0, 1.215f}}),
                                     q.z - .015f),
                            .007f);
            b = groove(b, polyline(front, {{.120f, 1.480f}, {.112f, 1.36f}, {.130f, 1.28f}}), .0014f, .004f);
            join(h, b, Plate, Chest);
            const V3 k = q - V3{0, 1.372f, -.170f};
            float pack = bevelBox(k, {.092f, .108f, .036f}, .018f);
            int packMat = Trim;
            if (k.z < 0) {
                pack = groove(pack, std::fabs(k.y - .034f) - .001f, .0010f, .004f);
                const float vent = std::max(slots(k.y + .030f, k.x - .046f, .0125f, 5, .0034f, .030f), k.z + .024f);
                pack = sink(pack, vent);
                const float strip = rect({k.x, k.y - .070f}, {.060f, .0045f}, .002f);
                if (strip < 0 && pack > -.006f && k.z < -.02f)
                    packMat = Light;
            }
            if (pack < h.d)
                h = {pack, short(packMat), Chest};
            const V3 can = q - V3{.066f, 1.352f, -.222f};
            float tank = cylinder(can, .0255f, .088f, .010f);
            tank = sink(tank, std::max(std::fabs(wrap(can.y, .040f)) - .0016f, .0235f - std::hypot(can.x, can.z)));
            join(h, tank, Steel, Chest);
            static const Curve feed{
                {.066f, 1.445f, -.222f}, {.082f, 1.495f, -.200f}, {.112f, 1.510f, -.130f}, {.118f, 1.490f, -.060f}};
            join(h, hose(q, feed, .0085f, 130, .10f), Polymer, Chest);
        }
        // ---- Abdomen: overlapping chevrons ----
        if (q.y > .98f && q.y < 1.28f && q.z > 0) {
            for (int i = 0; i < 3; ++i) {
                const float y = 1.212f - .062f * float(i), v = q.y - y + .20f * q.x;
                const float skin =
                    blend(both(hull - .026f,
                               plane(q, {.05f, y, .126f - .004f * float(i)}, normalize(V3{.34f, -.20f, .92f})), .010f),
                          under - .007f, .006f);
                float d = plate(skin, 0, std::max(std::fabs(v) - .0285f, q.x - .104f + .012f * float(i)), .005f);
                d = groove(d, q.x - .030f, .0012f, .003f);
                join(h, d, i == 1 ? Trim : Plate, i ? Spine : Ribs);
            }
        }
        // ---- Small of the back: a column of vertebrae ----
        if (q.y > .98f && q.y < 1.26f && q.z < 0) {
            for (int i = 0; i < 4; ++i) {
                const float y = 1.205f - .054f * float(i), v = q.y - y - .30f * q.x;
                const float skin =
                    blend(both(hull - .022f, plane(q, {.030f, y, -.118f}, normalize(V3{.42f, .10f, -.90f})), .008f),
                          under - .006f, .006f);
                float d = plate(skin, 0, std::max(std::fabs(v) - .0235f, q.x - .062f), .005f);
                d = groove(d, q.x - .022f, .0012f, .003f);
                join(h, d, i % 2 ? Trim : Plate, i > 1 ? Spine : Ribs);
            }
        }
        // ---- Belt, buckle, pouches and the plate below ----
        if (q.y < 1.10f) {
            const float hips = ellipsoid(q, {0, .975f, -.006f}, {.160f, .120f, .114f});
            float belt = strap(hips, q.y - 1.004f, .021f, .005f);
            belt = groove(belt, std::fabs(q.y - 1.004f) - .0145f, .0009f, .0012f);
            join(h, belt, Webbing, Pelvis);
            float buckle = bevelBox(q - V3{0, 1.004f, .118f}, {.031f, .025f, .010f}, .005f);
            buckle = groove(buckle, rect({q.x, q.y - 1.004f}, {.019f, .013f}, .003f), .0012f, .002f);
            join(h, buckle, Steel, Pelvis);
            const struct {
                V3 at;
                float yaw;
                V3 half;
            } packs[]{{{.094f, .985f, .098f}, 38, {.028f, .036f, .015f}},
                      {{.151f, .984f, .038f}, 76, {.030f, .040f, .017f}},
                      {{.142f, .982f, -.050f}, 116, {.032f, .042f, .021f}}};
            for (const auto &k : packs) {
                int mat;
                const float d = pouch(Placed{k.at, euler(0, k.yaw)}(q), k.half, mat, Polymer);
                join(h, d, mat, Pelvis);
            }
            const float skin = hips - .016f;
            float cod =
                plate(skin, 0,
                      std::max(polygon(front, {{0, .974f}, {.052f, .974f}, {.044f, .912f}, {.018f, .868f}, {0, .866f}}),
                               .02f - q.z),
                      .005f);
            cod = groove(cod, polyline(front, {{0, .925f}, {.050f, .945f}}), .0012f, .003f);
            join(h, cod, Trim, Pelvis);
            // Two plates over the seat, parted along the spine.
            const float seat = blend(hips - .012f, under - .007f, .008f);
            float rear = plate(seat, 0,
                               std::max(polygon(front, {{.010f, .975f},
                                                        {.100f, .975f},
                                                        {.128f, .945f},
                                                        {.120f, .900f},
                                                        {.066f, .868f},
                                                        {.016f, .885f}}),
                                        q.z + .02f),
                               .005f);
            rear = groove(rear, polyline(front, {{.012f, .945f}, {.060f, .925f}, {.120f, .940f}}), .0013f, .003f);
            join(h, rear, Trim, Pelvis);
        }
    }
    if (q.y < .95f) {
        const int thigh = Thigh + side, shin = Shin + side;
        // ---- Thigh plate and its straps ----
        static const Limb upper(kHip, kKnee, {.52f, 0, .85f});
        const Around a = upper.at(q, .085f);
        const float flesh = under;
        const V2 at{a.u, a.v};
        const float facets = std::max({upper.local(q).z - mix(.108f, .084f, clamp01(a.v / .4f)),
                                       plane(upper.local(q), {.040f, 0, .098f}, normalize(V3{.62f, .04f, .78f})),
                                       plane(upper.local(q), {-.040f, 0, .098f}, normalize(V3{-.62f, .04f, .78f}))});
        float d = plate(blend(both(facets, flesh - .030f, .010f), flesh - .010f, .010f), 0,
                        std::max(polygon(at, {{-.052f, .075f},
                                              {.066f, .050f},
                                              {.076f, .110f},
                                              {.066f, .285f},
                                              {.030f, .325f},
                                              {-.040f, .325f},
                                              {-.064f, .270f},
                                              {-.066f, .110f}}),
                                 -upper.local(q).z),
                        .006f);
        d = groove(d, polyline(at, {{-.060f, .150f}, {-.012f, .180f}, {.030f, .180f}, {.072f, .150f}}), .0014f, .0035f);
        d = emboss(
            d,
            polygon(
                at,
                {{-.034f, .205f}, {.036f, .205f}, {.042f, .280f}, {.018f, .304f}, {-.026f, .304f}, {-.042f, .276f}}),
            .0045f);
        int mat = Plate;
        if (rect({a.u - .001f, a.v - .118f}, {.022f, .0045f}, .002f) < 0 && d > -.004f && upper.local(q).z > .05f)
            mat = Light;
        join(h, d, mat, thigh);
        for (const float v : {.120f, .262f})
            join(h, strap(flesh - .002f, a.v - v, .0125f), Webbing, thigh);
        const float ham = plate(
            blend(flesh - .009f, a.r - .092f, .02f), 0,
            std::max(polygon({kPi * .085f - std::fabs(a.u), a.v},
                             {{0, .130f}, {.040f, .125f}, {.052f, .180f}, {.044f, .285f}, {.026f, .315f}, {0, .315f}}),
                     upper.local(q).z),
            .005f);
        join(h, groove(ham, std::fabs(a.v - .225f) - .050f, .0012f, .003f), Trim, thigh);
        // ---- Knee ----
        const V3 k = q - V3{.119f, .520f, .060f};
        float knee = both(ellipsoid(k, {.062f, .080f, .046f}), k.z - .036f, .006f);
        knee = both(knee, plane(k, {.034f, 0, .030f}, normalize(V3{.75f, 0, .66f})), .004f),
        knee = both(knee, plane(k, {-.034f, 0, .030f}, normalize(V3{-.75f, 0, .66f})), .004f);
        knee = groove(knee, std::fabs(k.y) - .036f, .0013f, .003f);
        join(h, knee, std::fabs(k.y) < .036f ? Plate : Trim, Knee + side);
        const float knob = cylinder(V3{k.y, k.x - .046f, k.z + .034f}, .020f, .011f, .004f);
        join(h, knob, Steel, Knee + side);
        // ---- Greave ----
        static const Limb lower(kKnee, kAnkle, {.06f, 0, 1});
        const Around g = lower.at(q, .060f);
        const V3 l = lower.local(q);
        const float calf = std::min(under, g.r - .054f);
        const float ridgeLine = std::max(plane(l, {0, .05f, .088f}, normalize(V3{.55f, .10f, .83f})),
                                         plane(l, {0, .05f, .088f}, normalize(V3{-.55f, .10f, .83f})));
        float s = plate(blend(both(ridgeLine, calf - .030f, .010f), calf - .010f, .010f), 0,
                        polygon({g.u, g.v}, {{-.034f, .062f},
                                             {.034f, .062f},
                                             {.070f, .110f},
                                             {.078f, .235f},
                                             {.056f, .345f},
                                             {.030f, .372f},
                                             {-.030f, .372f},
                                             {-.056f, .345f},
                                             {-.078f, .235f},
                                             {-.070f, .110f}}),
                        .006f);
        s = groove(s, polyline({std::fabs(g.u), g.v}, {{0, .150f}, {.034f, .170f}, {.034f, .285f}, {.070f, .300f}}),
                   .0014f, .0035f);
        s = sink(s, std::max(slots(g.v - .225f, std::fabs(g.u) - .056f, .014f, 4, .0030f, .011f), .012f - calf));
        join(h, s, Plate, shin);
        const float back =
            plate(calf, .014f,
                  std::max(polygon({kPi * .060f - std::fabs(g.u), g.v},
                                   {{0, .075f}, {.055f, .085f}, {.060f, .200f}, {.040f, .300f}, {0, .310f}}),
                           l.z),
                  .005f);
        join(h, back, Trim, shin);
    }
    return h;
}

Hit vanguardLimbs(V3 p) { // pauldrons, elbows, bracers, gloves and boots: pieces that pass over the rest
    const Half f(p);
    const V3 q = f.q;
    const int side = f.side;
    Hit h;
    if (q.y > 1.28f && q.x > .09f) {
        const V3 c = (q - V3{.216f, 1.464f, -.012f}) * (1 / 1.14f);
        const V3 r = rotate(euler(0, 0, 20), c);
        for (int i = 0; i < 2; ++i) {
            const V3 at = r + V3{-.010f * float(i), .042f * float(i), 0};
            const float grow = i ? -.004f : 0;
            float d = std::max({ellipsoid(at, {.098f + grow, .088f + grow, .102f + grow}),
                                plane(at, {.060f, .058f, 0}, normalize(V3{.62f, .78f, 0})) - grow,
                                plane(at, {.088f, 0, 0}, normalize(V3{.97f, -.24f, 0})) - grow,
                                plane(at, {.050f, .020f, .078f}, normalize(V3{.42f, .22f, .88f})) - grow,
                                plane(at, {.050f, .020f, -.078f}, normalize(V3{.42f, .22f, -.88f})) - grow});
            d = std::max(d, -(ellipsoid(at, {.074f, .066f, .080f}))); // hollow
            d = chamferBoth(d, std::max(i ? -.052f - at.y : -.020f - at.y + .30f * std::max(0.f, -at.x), -.052f - at.x),
                            .005f);
            int mat = i ? Trim : Plate;
            if (!i) {
                d = groove(d,
                           polyline({at.z, at.y}, {{-.12f, .030f},
                                                   {-.045f, .030f},
                                                   {-.028f, .012f},
                                                   {.028f, .012f},
                                                   {.045f, .030f},
                                                   {.12f, .030f}}),
                           .0014f, .0032f);
            }
            join(h, d * 1.14f, mat, Pad + side);
        }
    }
    if (q.y > .85f && q.x > .28f) {
        // ---- Elbow and bracer ----
        const V3 e = Placed{{.404f, 1.254f, -.050f}, frameOf(kWrist - kShoulder, {0, 0, -1})}(q);
        const float cop = groove(both(ellipsoid(e, {.050f, .064f, .038f}), e.z - .028f, .006f), std::fabs(e.y) - .026f,
                                 .0012f, .003f);
        join(h, cop, Trim, Fore + side);
        static const Limb arm(kElbow, kWrist, {.62f, .70f, .34f});
        const Around a = arm.at(q, .045f);
        const V3 l = arm.local(q);
        const float flesh = body(q, side, {.cut = .8f}).d - .006f;
        const float facets = std::max({l.z - mix(.066f, .054f, clamp01(a.v / .25f)),
                                       plane(l, {.026f, 0, .060f}, normalize(V3{.66f, .08f, .75f})),
                                       plane(l, {-.026f, 0, .060f}, normalize(V3{-.66f, .08f, .75f}))});
        float d = plate(blend(both(facets, flesh - .024f, .008f), flesh - .008f, .008f), 0,
                        std::max(polygon({a.u, a.v}, {{-.034f, .056f},
                                                      {.034f, .056f},
                                                      {.062f, .090f},
                                                      {.058f, .215f},
                                                      {.036f, .240f},
                                                      {-.036f, .240f},
                                                      {-.058f, .215f},
                                                      {-.062f, .090f}}),
                                 -.012f - l.z),
                        .005f);
        d = groove(d, std::fabs(a.u) - .026f, .0012f, .0030f);
        join(h, d, Plate, Fore + side);
        if (!side) { // the wrist screen
            const V3 s = l - V3{0, .150f, .064f};
            const float frame = bevelBox(s, {.021f, .034f, .008f}, .004f);
            join(h, frame, s.z > .0055f && rect({s.x, s.y}, {.015f, .027f}, .002f) < 0 ? Light : Polymer, Fore);
        }
        for (const float v : {.100f, .205f})
            join(h, strap(flesh - .003f, a.v - v, .009f), Webbing, Fore + side);
        // ---- Gloves ----
        const V3 g = handSpace(q);
        if (length(g) < .30f) {
            const float glove = fist(g, .0030f, side);
            int mat = Ribbed;
            float hand = glove;
            const float cuff =
                chamferBoth(std::hypot(g.x * .86f, g.z + .002f) - .037f, std::fabs(g.y + .004f) - .017f, .004f);
            if (cuff < hand)
                hand = cuff, mat = Polymer;
            const float shield = chamferBoth(both(box(g - V3{-.001f, .052f, -.004f}, {.040f, .040f, .023f}, .012f),
                                                  -.018f - g.z + .004f * 0, .004f) -
                                                 .0f,
                                             rect({g.x + .001f, g.y - .055f}, {.034f, .034f}, .008f), .004f);
            const float knuckle = std::max(shield, g.z + .012f);
            if (knuckle < hand)
                hand = knuckle, mat = Trim;
            join(h, hand, mat, Hand + side);
        }
    }
    if (q.y < .36f) {
        const Boot b = boot(q);
        const int toe = q.z > .105f ? Toe + side : Foot + side;
        float upper = b.upper;
        int mat = Polymer;
        upper = groove(upper, plane(q, {.14f, .060f, .096f}, normalize(V3{0, .35f, .94f})), .0013f, .0025f);
        const float cap = plate(b.upper, .0055f, std::max({.100f - q.z, q.y - .082f, .024f - q.y}), .004f);
        if (cap < upper)
            upper = cap, mat = Trim;
        for (const float y : {.128f, .196f}) {
            const float band_ = strap(b.upper, q.y - y - .22f * (q.z + .02f), .0125f);
            if (band_ < upper)
                upper = band_, mat = Webbing;
        }
        join(h, upper, mat, q.y > .11f ? Shin + side : toe);
        join(h, b.sole, Ribbed, toe);
    }
    return h;
}

Hit suit(V3 p) { // the flexible layer under the plates
    const Half f(p);
    const V3 q = f.q;
    Hit h = body(q, f.side, {.bulk = 1.0f, .cut = .8f});
    h.d -= .006f;
    h.mat = Cloth;
    const float hips = q.y - .93f;
    if (q.y > 1.49f)
        h.mat = Ribbed; // neck
    if (std::fabs(q.y - 1.13f) < .10f && q.x > .085f)
        h.mat = Ribbed; // flanks
    if (std::fabs(q.y - .515f) < .055f && q.z < .02f && q.y < .7f)
        h.mat = Ribbed; // backs of the knees
    if (q.y < .92f && q.y > .28f)
        h.d -= folds(q, q.y - .60f, .0045f, .10f) + folds(q, hips, .0050f, .12f);
    if (q.x > .22f && q.y > 1.05f)
        h.d -= folds(q, dot(q - kElbow, normalize(kWrist - kShoulder)), .0040f, .08f);
    return h;
}

// The carbine, in the axes of the grip: Z to the muzzle, Y up, X to the left.
Hit carbine(V3 p) {
    Hit h;
    const V2 s{p.z, p.y}; // seen from the side
    const auto slab = [&](std::initializer_list<V2> outline, float half, float bevel, int mat) {
        join(h, chamferBoth(polygon(s, outline), std::fabs(p.x) - half, bevel), mat, Weapon);
    };
    slab({{-.060f, .040f},
          {.050f, .030f},
          {.200f, .036f},
          {.215f, .060f},
          {.200f, .098f},
          {-.040f, .104f},
          {-.075f, .090f}},
         .021f, .007f, Trim);
    slab({{.020f, .112f},
          {.205f, .110f},
          {.345f, .092f},
          {.345f, .040f},
          {.225f, .036f},
          {.195f, .060f},
          {.020f, .066f}},
         .025f, .009f, Plate);
    slab({{-.014f, .036f}, {.026f, .036f}, {.010f, -.062f}, {-.034f, -.054f}}, .0145f, .008f, Ribbed); // grip
    slab({{-.255f, .092f}, {-.070f, .092f}, {-.070f, .064f}, {-.175f, .054f}, {-.215f, -.005f}, {-.262f, -.005f}},
         .015f, .006f, Polymer); // stock
    slab({{-.268f, .096f}, {-.250f, .096f}, {-.250f, -.012f}, {-.268f, -.012f}}, .018f, .004f, Ribbed);
    slab({{.078f, .038f}, {.128f, .038f}, {.142f, -.095f}, {.096f, -.100f}}, .0145f, .005f, Polymer); // magazine
    slab({{.0f, .106f}, {.330f, .106f}, {.330f, .117f}, {.0f, .117f}}, .010f, .002f, Steel);          // rail
    h.d = sink(h.d, std::max({std::fabs(wrap(p.z, .012f)) - .0028f, .1125f - p.y, .008f - p.z}));
    // Trigger guard.
    const float guard = std::fabs(rect({p.z - .046f, p.y - .012f}, {.024f, .020f}, .010f)) - .0026f;
    join(h, std::max(guard, std::fabs(p.x) - .006f), Steel, Weapon);
    join(h, cylinder(p, {0, .070f, .30f}, {0, .070f, .425f}, .0125f, .002f), Steel, Weapon);
    float brake = cylinder(p, {0, .070f, .420f}, {0, .070f, .482f}, .0185f, .004f);
    brake = sink(brake, std::max(std::fabs(wrap(p.z - .435f, .015f)) - .0035f, std::fabs(p.y - .070f) - .009f));
    brake = std::max(brake, -cylinder(p, {0, .070f, .44f}, {0, .070f, .50f}, .0085f));
    join(h, brake, Steel, Weapon);
    // Sight, cooling slots and the counter.
    join(h, bevelBox(p - V3{0, .134f, .060f}, {.014f, .017f, .040f}, .006f), Polymer, Weapon);
    h.d = sink(h.d, std::max(std::hypot(p.x, p.y - .136f) - .0095f, std::fabs(std::fabs(p.z - .060f) - .040f) - .004f));
    if (std::hypot(p.x, p.y - .136f) < .0095f && std::fabs(p.z - .060f) < .037f && h.d > -.002f)
        h.mat = Light;
    h.d = sink(h.d, std::max({slots(p.z - .285f, p.y - .064f, .017f, 5, .0038f, .013f), .021f - std::fabs(p.x)}));
    if (std::fabs(p.x) > .018f && rect({p.z - .125f, p.y - .086f}, {.030f, .0042f}, .002f) < 0 && h.d > -.004f)
        h.mat = Light;
    return h;
}

} // namespace

Character player() {
    Character c;
    c.file = "player.mdl";
    constexpr float size = 1.71f / 1.80f;
    c.rig = skeleton(size);
    const Fit fit{size};
    c.layers = {{.name = "suit",
                 .field = fit.field(suit),
                 .box = fit.box({-.62f, .10f, -.16f}, {.62f, 1.64f, .16f}),
                 .cell = .0045f,
                 .triangles = 3200,
                 .share = .85f},
                {.name = "plates",
                 .field = fit.field(vanguardArmour),
                 .box = fit.box({-.24f, .10f, -.27f}, {.24f, 1.57f, .20f}),
                 .cell = .0032f,
                 .triangles = 5200,
                 .soft = 0},
                {.name = "limbs",
                 .field = fit.field(vanguardLimbs),
                 .box = fit.box({-.72f, 0, -.15f}, {.72f, 1.60f, .22f}),
                 .cell = .0032f,
                 .triangles = 4600,
                 .soft = 0},
                {.name = "helmet",
                 .field = fit.field(vanguardHelmet),
                 .box = fit.box({-.15f, 1.54f, -.16f}, {.15f, 1.87f, .18f}),
                 .bone = Head,
                 .cell = .0026f,
                 .triangles = 4800,
                 .share = 1.4f},
                {.name = "weapon",
                 .field = carbine,
                 .box = {{-.04f, -.12f, -.28f}, {.04f, .17f, .50f}},
                 .bone = Weapon,
                 .cell = .0024f,
                 .triangles = 3200,
                 .share = .9f,
                 .apart = true}};
    Scheme scheme{.cloth = hex(0x34383d), .plate = hex(0x7d8478), .trim = hex(0x2b2f34), .light = hex(0x35e4ff)};
    scheme.tinted = true;
    c.paint = [scheme](const Spot &s) {
        if (s.layer != 4)
            return paint(s, scheme);
        Scheme gun = scheme;
        gun.plate = hex(0x3b4046), gun.tinted = false, gun.dirt = .5f;
        return paint(s, gun);
    };
    c.relief = relief;
    const motion::Rifle hold{.figure = {.size = size, .runSpeed = 4.6f}, .support = motion::cradle({0, .036f, .270f})};
    c.animate = [hold](Pose &pose, const Clip &clip, float u) { motion::rifle(pose, clip, u, hold); };
    c.clips = {{"run", 6, 6, true}, {"stand", 12, 5, true}, {"death", 41, 9, false}};
    c.frames = 52;
    return c;
}
