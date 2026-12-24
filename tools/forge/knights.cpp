// The order that guards the lower levels: knights in gothic plate and their horned masters.

#include "cast.h"
#include "gear.h"
#include "motion.h"

namespace {
using namespace human;
using namespace gear;

struct Harness { // how a suit of plate is made
    Shape shape;
    float lift;    // room between the body and the plates
    bool infernal; // spikes instead of rims, and fire in the cracks
};
const Harness kGothic{{.bulk = 1.0f, .cut = .8f}, .008f, false},
    kInfernal{{.bulk = 1.10f, .cut = .8f, .waist = 1.02f}, .010f, true};

// A thickened edge along the zero line of `edge`, inside it.
float rim(float d, float edge, float width = .0055f, float height = .0040f) {
    return fine ? d - height * band(edge + width, width * .55f, width * .6f) : d;
}
// Fire that shows through broken iron.
void cracks(Hit &h, V3 p, float amount) {
    if (!fine || h.mat != Steel || h.d < -.02f)
        return;
    const V3 w = p + V3{snoise(p * 9.f), snoise(p * 9.f + V3{4, 4, 4}), snoise(p * 9.f + V3{8, 1, 3})} * .035f;
    const float open = smooth(.50f, .72f, noise(p * 4.6f + V3{2, 9, 4})) * amount;
    const float line = cells(w * 12.f).border() * .083f - .0044f * open;
    if (line > .004f)
        return;
    h.d += .0045f * smooth(.004f, -.001f, line);
    if (line < 0)
        h.mat = Light;
}

void legHarness(Hit &h, V3 q, int side, const Harness &a) {
    if (q.y > .99f)
        return;
    const int thigh = Thigh + side, shin = Shin + side;
    const float under = body(q, side, a.shape).d - a.lift;
    static const Limb upper(kHip, kKnee, {.38f, 0, .92f}), lower(kKnee, kAnkle, {.06f, 0, 1});
    { // cuisse
        const Around u = upper.at(q, .09f);
        const V3 l = upper.local(q);
        const float skin = blend(both(under - .020f, l.z - .122f + .05f * u.v, .02f), under - .008f, .01f) -
                           .009f * std::exp(-sq(u.u / .012f));
        const float edge = std::max(polygon({u.u, u.v}, {{-.074f, .115f},
                                                         {-.03f, .085f},
                                                         {.06f, .070f},
                                                         {.105f, .105f},
                                                         {.110f, .300f},
                                                         {.060f, .352f},
                                                         {-.050f, .352f},
                                                         {-.084f, .300f}}),
                                    -.02f - l.z);
        float d = rim(plate(skin, 0, edge, .005f), edge);
        d = groove(d, polyline({u.u, u.v}, {{-.09f, .200f}, {0, .175f}, {.12f, .200f}}), .0016f, .004f);
        d = groove(d, polyline({u.u, u.v}, {{-.09f, .290f}, {0, .312f}, {.12f, .290f}}), .0016f, .004f);
        join(h, d, Steel, thigh);
        join(h, strap(under + .001f, u.v - .230f, .012f), Leather, thigh);
    }
    { // poleyn with its wing
        const V3 k = q - V3{.119f, .522f, .052f};
        float d = std::max(ellipsoid(k, {.064f, .078f, .058f}), -.02f - k.z) -
                  .010f * std::exp(-sq(k.x / .010f)) * smooth(.07f, .0f, std::fabs(k.y));
        d = groove(d, std::fabs(k.y) - .034f, .0016f, .004f), d = rim(d, std::fabs(k.y) - .066f);
        join(h, d, Steel, Knee + side);
        const V3 w = Placed{{.184f, .522f, .016f}, euler(0, 78, -8)}(q);
        const float fan = std::atan2(w.y, w.x + .050f);
        float wing = std::max(ellipsoid(w, {.054f, .056f, .015f}), -box(w - V3{0, 0, -.018f}, {.08f, .08f, .012f}));
        wing = rib(wing, wrap(fan, .32f) * .05f, .005f, .0035f);
        join(h, wing, Steel, Knee + side);
        join(h, ellipsoid(w, {.012f, .012f, .020f}), Brass, Knee + side);
        if (a.infernal)
            join(h, spike(q, {.120f, .530f, .096f}, {.120f, .548f, .150f}, {.124f, .585f, .182f}, .020f), Steel,
                 Knee + side);
    }
    { // greave
        const Around g = lower.at(q, .062f);
        const V3 l = lower.local(q);
        const float calf = std::min(under, g.r - .050f);
        const float skin = blend(both(calf - .016f, l.z - .098f + .10f * g.v, .02f), calf - .008f, .01f) -
                           .010f * std::exp(-sq(g.u / .010f)) * (l.z > 0);
        const float edge = std::fabs(g.v - .222f) - .168f + (l.z < 0 ? .012f : 0);
        float d = rim(plate(skin, 0, edge, .005f), edge);
        d = groove(d, std::fabs(std::fabs(g.u) - .100f), .0014f, .004f);
        join(h, d, Steel, shin);
        for (const float v : {.110f, .200f, .290f}) {
            const float before = h.d;
            h.d = bolt(h.d, l,
                       {.0f + std::copysign(.0f, l.x) + (l.x > 0 ? 1.f : -1.f) * (.062f - .06f * std::fabs(v - .16f)),
                        v, .002f},
                       {l.x > 0 ? 1.f : -1.f, 0, 0}, .006f);
            if (h.d < before)
                h.mat = Brass, h.bone = short(shin);
        }
        if (a.infernal)
            for (int i = 0; i < 2; ++i) {
                const V3 at = q - V3{.170f, .330f - .10f * float(i), -.028f};
                join(h, spike(at, {-.02f, 0, 0}, {.030f, .008f, -.010f}, {.060f, .040f, -.030f}, .013f), Steel, shin);
            }
    }
    if (q.y < .20f) { // sabaton
        const Boot b = boot(q, .012f, .20f);
        const V3 tip = a.infernal ? V3{.160f, .040f, .270f} : V3{.156f, .022f, .268f};
        float d = blend(b.upper, cone(q, {.147f, .040f, .140f}, tip, .036f, .005f), .03f);
        d = both(d, .010f - q.y, .004f);
        const float run = dot(q - V3{.131f, .06f, -.02f}, normalize(V3{.08f, -.34f, .94f}));
        d -= .0030f * smooth(-.6f, .6f, std::sin(run * 235)) * (run > .01f);
        d = groove(d, std::fabs(run - wrap(run, .0267f) - run) < 0 ? 1.f : std::fabs(wrap(run + .006f, .0267f)), .0010f,
                   run > .01f ? .0030f : 0);
        join(h, d, Steel, q.y > .12f ? shin : q.z > .105f ? Toe + side : Foot + side);
    }
}

void armHarness(Hit &h, V3 q, int side, const Harness &a) {
    if (q.x < .08f || q.y < .84f)
        return;
    const float under = body(q, side, a.shape).d - a.lift;
    // ---- Pauldron: lames that slide over each other ----
    if (q.y > 1.24f) {
        const V3 r = rotate(euler(0, 0, 24), q - V3{.226f, 1.470f, -.012f}) * (a.infernal ? 1 / 1.16f : 1.f);
        for (int i = 0; i < 4; ++i) {
            const float k = float(i), top = i ? -.010f - .031f * (k - 1) : 1, low = -.016f - .031f * k;
            float d = ellipsoid(r + V3{.002f * k, .024f * k, 0}, {.104f - .005f * k, .094f, .108f - .005f * k});
            d -= .008f * std::exp(-sq(r.z / .012f)) * (i == 0);
            const float edge =
                std::max({low - r.y + .20f * std::fabs(r.z) * (i == 0 ? 1.f : .3f), r.y - top, -.058f - r.x});
            d = chamferBoth(std::max(d, -d - .012f), edge, .004f);
            d = rim(d, low - r.y + .20f * std::fabs(r.z) * (i == 0 ? 1.f : .3f), .0045f, .0035f);
            if (fine && i && std::fabs(std::fabs(r.z) - .070f) < .006f && std::fabs(r.y - low - .014f) < .006f)
                d -= .004f * smooth(.006f, .003f, std::hypot(std::fabs(r.z) - .070f, r.y - low - .014f));
            const bool brass = fine && i && std::hypot(std::fabs(r.z) - .070f, r.y - low - .014f) < .0045f;
            join(h, d * (a.infernal ? 1.16f : 1.f), brass ? Brass : Steel, Pad + side);
        }
        if (!a.infernal && !side) { // a guard for the neck on the shield side
            const V3 g = Placed{{.158f, 1.560f, .004f}, euler(0, 0, 14)}(q);
            float d = std::max(shell(ellipsoid(g - V3{-.10f, -.05f, 0}, {.110f, .110f, .110f}), .0045f),
                               std::max(-.030f - g.y, std::fabs(g.z) - .074f + .3f * std::max(0.f, g.y)));
            join(h, d, Steel, Pad);
        }
        if (a.infernal)
            for (int i = 0; i < 3; ++i) {
                const float z = -.062f + .062f * float(i);
                const V3 from{.250f, 1.545f, -.012f + z}, out{.62f, .75f, z * 3.2f};
                join(h,
                     spike(q, from, from + out * .065f, from + out * .110f + V3{-.004f, .055f, 0},
                           i == 1 ? .024f : .018f),
                     Steel, Pad + side);
            }
    }
    if (q.x < .28f)
        return;
    static const Limb arm(kElbow, kWrist, {.62f, .70f, .34f}), high(kShoulder, kElbow, {.6f, .75f, .1f});
    { // rerebrace
        const Around u = high.at(q, .05f);
        const float edge = std::fabs(u.v - .195f) - .042f;
        join(h, rim(plate(under - .007f, 0, edge, .004f), edge, .0045f, .003f), Steel, Arm + side);
    }
    { // couter: a cup and a fluted fan
        const V3 e = Placed{{.404f, 1.254f, -.040f}, frameOf(kWrist - kShoulder, {0, 0, -1})}(q);
        float d = std::max(ellipsoid(e, {.056f, .064f, .050f}), -.030f - e.z) - .008f * std::exp(-sq(e.x / .009f));
        join(h, groove(d, std::fabs(e.y) - .030f, .0016f, .004f), Steel, Fore + side);
        if (a.infernal)
            join(h, spike(e, {0, 0, .036f}, {0, .010f, .090f}, {0, .050f, .125f}, .021f), Steel, Fore + side);
        else {
            const V3 v = Placed{{.446f, 1.262f, .004f}, frameOf(kWrist - kShoulder, {.66f, .74f, .1f})}(q);
            float wing = std::max(ellipsoid(v, {.050f, .052f, .013f}), -box(v - V3{0, 0, -.016f}, {.08f, .08f, .011f}));
            join(h, rib(wing, wrap(std::atan2(v.y, v.x + .045f), .34f) * .045f, .005f, .0032f), Steel, Fore + side);
        }
    }
    { // vambrace and gauntlet
        const Around u = arm.at(q, .044f);
        const V3 l = arm.local(q);
        float edge = std::fabs(u.v - .140f) - .088f;
        float d = rim(plate(under - .007f - .006f * std::exp(-sq(u.u / .008f)) * (l.z > 0), 0, edge, .004f), edge);
        d = groove(d, std::fabs(std::fabs(u.u) - .062f), .0014f, .0035f);
        join(h, d, Steel, Fore + side);
        const V3 g = handSpace(q);
        if (length(g) < .30f) {
            const float round = std::hypot(g.x * .86f, g.z + .002f);
            const float flare = .036f + .30f * std::max(0.f, -.004f - g.y) + .10f * std::max(0.f, g.y);
            edge = std::fabs(g.y + .036f) - .046f;
            float cuff = chamferBoth(std::fabs(round - flare - .004f) - .0042f, edge, .003f);
            cuff = rim(cuff, edge, .005f, .0035f);
            join(h, cuff, Steel, Fore + side);
            float hand = fist(g, .0030f);
            int mat = Leather;
            const float back = std::max(chamferBoth(box(g - V3{-.001f, .056f, -.004f}, {.044f, .040f, .027f}, .014f),
                                                    rect({g.x + .001f, g.y - .056f}, {.040f, .038f}, .012f), .005f),
                                        g.z + .010f);
            if (back < hand)
                hand = groove(groove(back, g.y - .044f, .0013f, .004f), g.y - .068f, .0013f, .004f), mat = Steel;
            for (int i = 0; i < 4; ++i) {
                const float x = .031f - .0205f * float(i);
                const float bone = std::min(ellipsoid(g - V3{x, .096f, -.012f}, {.0112f, .0135f, .0125f}),
                                            ellipsoid(g - V3{x, .124f, .016f}, {.0112f, .0105f, .017f}));
                if (bone < hand)
                    hand = bone, mat = Steel;
                if (a.infernal) {
                    const float claw = spike(g, {x, .100f, -.018f}, {x, .122f, -.034f}, {x, .150f, -.030f}, .0075f);
                    if (claw < hand)
                        hand = claw, mat = Steel;
                }
            }
            join(h, hand, mat, Hand + side);
        }
    }
}

// ---- Knight -----------------------------------------------------------------------------------------------------
Hit mailShirt(V3 p) {
    const Half f(p);
    const V3 q = f.q;
    Hit h = body(q, f.side, kGothic.shape);
    h.d -= .008f;
    h.mat = q.y < .92f ? Cloth : Mail;
    if (q.y < .92f)
        h.d -= folds(p, q.y - .60f, .006f, .10f);
    if (q.y > 1.42f && q.x < .24f) { // aventail hanging from the helmet
        const float t = smooth(1.62f, 1.44f, q.y);
        const float d = both(both(std::hypot(q.x * mix(1.f, .74f, t), (q.z - .006f)) - mix(.088f, .128f, t) -
                                      .004f * std::sin(std::atan2(q.x, q.z) * 9) * t,
                                  q.y - 1.625f, .004f),
                             1.452f + .03f * std::sin(q.x * 40) - q.y, .004f) *
                        .85f;
        join(h, d, Mail, q.y > 1.55f ? Neck : Chest, .008f);
    }
    return h;
}

// A hanging panel of cloth; `out` is +1 for the front one and -1 for the one behind.
float panel(V3 p, float out, float half, float top, float bottom, float away) {
    const float drop = smooth(top, bottom, p.y), wave = std::sin(p.x * 46 + 3 * noise(p * 6.f) + out);
    const float z0 = away + .035f * drop - 1.9f * sq(p.x) * (1 - .5f * drop) + .014f * wave * smooth(.02f, .7f, drop);
    const float ragged = .05f * noise(V3{p.x * 26, out * 5, 0}) + .030f * noise(V3{p.x * 70, 0, out});
    const float edge = std::max({std::fabs(p.x) - half - .03f * drop, p.y - top, bottom + ragged - p.y});
    return both((std::fabs(p.z * out - z0) - .0045f) * .80f, edge, .004f);
}
Hit tabard(V3 p) {
    Hit h;
    const int side = p.x < 0;
    const int bone = p.y > .90f ? short(Pelvis) : short(Thigh + side);
    float d = std::min(panel(p, 1, .105f, 1.035f, .47f, .137f), panel(p, -1, .120f, 1.035f, .42f, .130f));
    if (fine) { // moth holes
        const float hole = noise(p * V3{34, 34, 10});
        d = std::max(d, (hole - .83f) * .06f);
    }
    join(h, d, Cloth, bone);
    return h;
}

Hit gothicPlate(V3 p) {
    const Half f(p);
    const V3 q = f.q;
    const int side = f.side;
    Hit h;
    const V2 front{q.x, q.y};
    if (q.y > .74f && q.x < .30f) {
        const float under = body(q, side, kGothic.shape).d - .008f;
        if (q.y > 1.06f) {
            // ---- Breastplate: swollen, with a keel and flutes that fan out from the waist ----
            const float globe = ellipsoid(q, {0, 1.338f, .014f}, {.190f, .212f, .150f});
            float skin =
                blend(globe, under - .007f, .01f) - .013f * std::exp(-sq(q.x / .013f)) * smooth(1.48f, 1.40f, q.y);
            const float fan = std::atan2(q.x, q.y - 1.075f);
            if (fine)
                skin -= .0042f * smooth(.55f, .9f, std::cos(fan * 30)) * smooth(1.44f, 1.34f, q.y) *
                        smooth(.012f, .03f, q.x);
            float edge = std::max(polygon(front, {{0, 1.488f},
                                                  {.050f, 1.492f},
                                                  {.100f, 1.500f},
                                                  {.128f, 1.470f},
                                                  {.160f, 1.400f},
                                                  {.196f, 1.350f},
                                                  {.190f, 1.230f},
                                                  {.140f, 1.150f},
                                                  {0, 1.140f}}),
                                  -.005f - q.z);
            join(h, rim(plate(skin, 0, edge, .005f), edge, .007f, .0055f), Steel, Chest);
            edge = std::max(polygon(front, {{0, 1.315f},
                                            {.018f, 1.270f},
                                            {.070f, 1.232f},
                                            {.170f, 1.215f},
                                            {.185f, 1.165f},
                                            {.140f, 1.100f},
                                            {0, 1.090f}}),
                            -.005f - q.z);
            join(h, rim(plate(skin - .007f, 0, edge, .005f), edge, .005f, .0040f),
                 std::fabs(edge + .005f) < .004f ? Brass : Steel, Ribs);
            for (const V2 b : {V2{.100f, 1.196f}, V2{.150f, 1.180f}, V2{.050f, 1.216f}})
                if (length(front - b) < .012f && q.z > 0) {
                    const float dot_ = std::max(length(front - b) - .0055f, skin - .0115f);
                    join(h, dot_, Brass, Ribs);
                }
            // ---- Back plate ----
            const float rear = blend(ellipsoid(q, {0, 1.330f, -.018f}, {.186f, .215f, .136f}), under - .007f, .01f) -
                               .008f * std::exp(-sq(q.x / .010f));
            edge = std::max(polygon(front, {{0, 1.500f},
                                            {.100f, 1.500f},
                                            {.150f, 1.430f},
                                            {.190f, 1.340f},
                                            {.176f, 1.180f},
                                            {.120f, 1.110f},
                                            {0, 1.095f}}),
                            q.z - .002f);
            float d = rim(plate(rear, 0, edge, .005f), edge, .006f, .005f);
            join(h, groove(d, polyline(front, {{0, 1.36f}, {.09f, 1.33f}, {.18f, 1.36f}}), .0016f, .0045f), Steel,
                 Chest);
            for (const float y : {1.20f, 1.31f})
                join(h, std::max(strap(under - .012f, q.y - y, .013f, .005f), std::fabs(q.z + .004f) - .05f), Leather,
                     Ribs);
            // ---- Gorget ----
            for (int i = 0; i < 2; ++i) {
                const float y = 1.502f + .026f * float(i), lean = q.y - y + .28f * q.z;
                const float ring =
                    std::hypot(q.x, (q.z + .008f) * .95f) - (.112f - .012f * float(i)) - .30f * std::max(0.f, -lean);
                join(h,
                     rim(chamferBoth(std::fabs(ring) - .0050f, std::fabs(lean) - .020f, .003f), lean - .020f, .004f,
                         .003f),
                     Steel, Chest);
            }
        }
        // ---- Fauld: hoops over the hips, and tassets that ride on the thighs ----
        if (q.y < 1.13f) {
            for (int i = 0; i < 4; ++i) {
                const float y = 1.088f - .036f * float(i), grow = .007f * float(i);
                const float hoop = ellipsoid(q, {0, .985f, -.004f}, {.176f + grow, .175f, .132f + grow});
                const float edge = std::fabs(q.y - y + .12f * q.x * (q.z > 0 ? 1.f : 0.f)) - .0215f;
                float d = chamferBoth(std::fabs(hoop) - .0055f, edge, .004f);
                d = rim(d, y - .0215f - q.y - .12f * q.x * (q.z > 0 ? 1.f : 0.f), .004f, .0035f);
                join(h, d, Steel, i < 2 ? Spine : Pelvis);
            }
            const float hips = ellipsoid(q, {0, .975f, -.006f}, {.196f, .150f, .152f});
            join(h, strap(hips, q.y - .990f + .22f * p.x * (q.z > 0 ? 1.f : -1.f), .017f, .005f), Leather, Pelvis);
            const V3 t = Placed{{.118f, .868f, .122f}, euler(-7, 26, 3)}(q);
            const float edge = polygon({t.x, t.y}, {{-.066f, .066f},
                                                    {.066f, .066f},
                                                    {.072f, -.020f},
                                                    {.044f, -.080f},
                                                    {0, -.104f},
                                                    {-.044f, -.080f},
                                                    {-.072f, -.020f}});
            float d =
                chamferBoth(std::fabs(t.z + 3.2f * sq(t.x) - .010f * std::exp(-sq(t.x / .010f))) - .0055f, edge, .004f);
            d = rim(d, edge, .006f, .0045f),
            d = groove(d, polyline({std::fabs(t.x), t.y}, {{0, .000f}, {.08f, .030f}}), .0016f, .004f);
            join(h, d, std::fabs(edge + .006f) < .0045f ? Brass : Steel, Thigh + side);
        }
    }
    legHarness(h, q, side, kGothic);
    return h;
}
Hit gothicLimbs(V3 p) {
    const Half f(p);
    Hit h;
    armHarness(h, f.q, f.side, kGothic);
    return h;
}

Hit hounskull(V3 p) { // a pointed bascinet with a beaked visor
    const V3 q{std::fabs(p.x), p.y, p.z};
    int mat = Steel;
    float d = blend(ellipsoid(q, {0, 1.710f, -.010f}, {.112f, .128f, .132f}),
                    cone(q, {0, 1.790f, -.030f}, {0, 1.915f, -.062f}, .062f, .006f), .05f);
    d = blend(d, cone(q, {0, 1.70f, -.010f}, {0, 1.60f, -.004f}, .112f, .104f), .03f);
    d = std::max(d, 1.585f - q.y);
    d -= .006f * std::exp(-sq(q.x / .009f)) * smooth(1.72f, 1.78f, q.y);
    d = rim(d, 1.585f - q.y, .008f, .0045f);
    for (int i = 0; i < 7; ++i) { // rivets that hold the mail
        const float a = -.6f + .52f * float(i);
        const V3 at{.107f * std::sin(a), 1.602f, -.007f + .107f * std::cos(a)};
        if (fine && length(q - at) < .02f) {
            const float r = ellipsoid(q - at, {.006f, .006f, .006f});
            if (r < d)
                d = r, mat = Brass;
        }
    }
    // ---- Visor ----
    float beak = blend(cone(q, {0, 1.672f, .040f}, {0, 1.648f, .232f}, .098f, .013f),
                       ellipsoid(q, {0, 1.690f, .050f}, {.112f, .078f, .070f}), .03f);
    beak -= .007f * std::exp(-sq(q.x / .008f)) * smooth(1.63f, 1.67f, q.y);
    const float visor = std::max({beak, .012f - q.z + .25f * std::max(0.f, q.y - 1.70f), 1.592f - q.y, q.y - 1.752f});
    if (visor < d)
        d = rim(visor, .012f - q.z + .25f * std::max(0.f, q.y - 1.70f), .006f, .004f), mat = Steel;
    // A brow over each slit and the glow in the dark behind.
    const float line = q.y - 1.714f - .10f * q.x;
    if (q.z > .02f) {
        d = blend(d, std::max(capsule(q, {.004f, 1.727f, .128f}, {.088f, 1.735f, .070f}, .0095f), .02f - q.z), .006f);
        const float slit = std::max({std::fabs(line) - .0052f, .014f - q.x, q.x - .084f, .02f - q.z});
        d = std::max(d, -slit);
        const float eye = ball(q, {.040f, 1.718f, .090f}, .0135f);
        if (eye < d)
            d = eye, mat = Light;
    }
    if (p.x < 0 && fine) { // breaths, punched on the right side only
        const V2 on{(q.z - .135f) * 1.0f, (q.y - 1.652f)};
        const V2 cell{wrap(on.x, .0185f), wrap(on.y, .0165f)};
        if (std::fabs(on.x) < .046f && std::fabs(on.y) < .026f && q.x > .012f)
            d = std::max(d, .0042f - length(cell));
    }
    const V3 pin = q - V3{.108f, 1.706f, .016f};
    const float pivot = cylinder(V3{pin.y, pin.x, pin.z}, .0175f, .010f, .004f);
    if (pivot < d)
        d = sink(pivot, std::max(length(V2{pin.y, pin.z}) - .006f, .006f - pin.x)), mat = Brass;
    return {d, short(mat), Head};
}

// ---- Blades -----------------------------------------------------------------------------------------------------
struct Sword {
    float length, width, thick, handle, guard;
};
float bladeOf(V3 p, const Sword &s, float from) { // along Z, edges up and down
    const float z = (p.z - from) / s.length;
    float w = s.width * mix(1.f, .66f, clamp01(z)) * std::sqrt(clamp01((1 - z) / .10f + .0f));
    if (fine)
        w -= .0035f * smooth(.62f, .80f, noise(V3{p.z * 46, p.y > 0 ? 3.f : 8.f, 0}));
    w = std::max(w, .0008f);
    const float t = s.thick * mix(1.f, .7f, clamp01(z));
    const float d = (std::fabs(p.x) * w + std::fabs(p.y) * t - w * t) / std::hypot(w, t);
    return std::max({d, from - p.z, p.z - from - s.length});
}
Hit longsword(V3 p) {
    const Sword s{.86f, .0290f, .0068f, .095f, .115f};
    Hit h;
    float blade = bladeOf(p, s, .100f);
    blade = sink(blade, std::max({std::fabs(p.y) - .0062f, .0030f - std::fabs(p.x), p.z - .62f}));
    join(h, blade, Blade, Weapon);
    float grip = cylinder(V3{p.x * 1.15f, p.z, p.y}, .0150f, .094f, .004f);
    grip -= .0014f * std::sin((p.z + .0024f * std::atan2(p.x, p.y)) * 420);
    join(h, grip, Leather, Weapon);
    const float y = std::fabs(p.y);
    const V3 q{p.x, y, p.z};
    float guard = blend(capsule(q, {0, 0, .100f}, {0, .085f, .108f}, .0095f),
                        capsule(q, {0, .085f, .108f}, {0, .120f, .124f}, .0088f), .008f);
    guard = blend(guard, ellipsoid(q, {0, .122f, .126f}, {.010f, .015f, .013f}), .006f);
    guard = blend(guard, bevelBox(p - V3{0, 0, .104f}, {.013f, .024f, .014f}, .004f), .006f);
    join(h, guard, Brass, Weapon);
    float wheel = cylinder(V3{p.y, p.x, p.z + .118f}, .0265f, .0130f, .005f);
    wheel = std::min(
        sink(wheel, std::max(std::fabs(std::hypot(p.y, p.z + .118f) - .0175f) - .0018f, .010f - std::fabs(p.x))),
        ellipsoid(p - V3{0, 0, -.118f}, {.0165f, .011f, .011f}));
    join(h, wheel, Brass, Weapon);
    return h;
}

const V3 kShieldNormal = normalize(rotate(kHandTurn, {0, 0, -1})), kForearm = normalize(kWrist - kElbow);
const V3 kShieldOut = normalize(kShieldNormal - kForearm * dot(kShieldNormal, kForearm));
const Placed kShield{mix(kElbow, kWrist, .62f) + kShieldOut * .074f,
                     fromAxes(kForearm, cross(kShieldOut, kForearm), kShieldOut)};
V3 onShield(V3 p) { // x across, y up, z out of the shield
    V3 s = kShield(p);
    return {-s.x, -s.y, s.z};
}
Hit heater(V3 p) {
    const V3 s = onShield(p);
    Hit h;
    const V2 f{std::fabs(s.x), s.y};
    const float edge =
        polygon(f, {{0, .285f}, {.205f, .285f}, {.215f, .10f}, {.180f, -.08f}, {.105f, -.255f}, {0, -.375f}}, .008f);
    const float curve = s.z + 2.1f * sq(s.x) + .30f * sq(s.y);
    float d = chamferBoth(std::fabs(curve) - .0085f, edge, .004f) * .9f;
    int mat = Plate;
    if (s.z < -2.1f * sq(s.x) - .30f * sq(s.y))
        mat = Leather;
    if (edge > -.017f)
        mat = Steel;
    d = rim(d, edge, .009f, .0055f);
    if (fine) {
        const float gash = std::min({onLine(s, {-.13f, .20f, 0}, {.02f, .06f, 0}).d,
                                     onLine(s, {.02f, -.02f, -.01f}, {.13f, -.15f, -.03f}).d,
                                     onLine(s, {-.15f, -.02f, -.04f}, {-.03f, -.09f, 0}).d + .002f});
        if (mat == Plate)
            d += .006f * smooth(.0065f, .001f, std::max(gash - .02f + .02f, 0.f));
    }
    const float bars = std::min(std::fabs(s.x) - .017f, std::fabs(s.y - .075f) - .017f);
    if (bars < .004f && s.z > -.12f && mat == Plate) {
        d = emboss(d, bars, .0055f, .004f);
        if (bars < 0)
            mat = Steel;
    }
    join(h, d, mat, Fore);
    float boss = std::max(ellipsoid(s, {0, .075f, .004f}, {.052f, .052f, .034f}), -.012f - s.z);
    boss = std::min(boss, spike(s, {0, .075f, .02f}, {0, .075f, .05f}, {0, .075f, .085f}, .014f));
    join(h, boss, Steel, Fore);
    for (int i = 0; i < 4; ++i) {
        const V3 at{(i % 2 ? 1.f : -1.f) * (i < 2 ? .165f : .115f), i < 2 ? .235f : -.165f, 0};
        const V3 on = at + V3{0, 0, .010f - 2.1f * sq(at.x) - .30f * sq(at.y)};
        join(h, ellipsoid(s, on, {.012f, .012f, .008f}), Brass, Fore);
    }
    for (const float x : {-.075f, .070f})
        join(h,
             std::max(shell(ellipsoid(s, {x, 0, -.045f}, {.5f, .062f, .050f}), .004f),
                      std::max(std::fabs(s.x - x) - .016f, s.z + .02f)),
             Leather, Fore);
    return h;
}

// ---- Hell knight --------------------------------------------------------------------------------------------------
Hit blackMail(V3 p) {
    const Half f(p);
    const V3 q = f.q;
    Hit h = body(q, f.side, kInfernal.shape);
    h.d -= .008f;
    h.mat = Mail;
    return h;
}

Hit infernalPlate(V3 p) {
    const Half f(p);
    const V3 q = f.q;
    const int side = f.side;
    Hit h;
    const V2 front{q.x, q.y};
    if (q.y > .66f && q.x < .32f) {
        const float under = body(q, side, kInfernal.shape).d - .010f;
        if (q.y > 1.05f) {
            // ---- Cuirass shaped like a flayed chest: ribs of iron over a burning core ----
            const float globe = ellipsoid(q, {0, 1.345f, .012f}, {.212f, .215f, .158f});
            float skin = blend(globe, under - .008f, .01f);
            const float rows = q.y + .55f * q.x * smooth(.02f, .16f, q.x) - 1.10f;
            if (q.y < 1.372f && fine)
                skin -= .010f * smooth(.10f, .75f, std::cos(rows * kTau / .052f)) * smooth(.016f, .035f, q.x) *
                        smooth(1.372f, 1.35f, q.y);
            skin -= .016f * std::exp(-sq(q.x / .014f));
            float edge = std::max(polygon(front, {{0, 1.500f},
                                                  {.060f, 1.505f},
                                                  {.116f, 1.516f},
                                                  {.150f, 1.480f},
                                                  {.178f, 1.410f},
                                                  {.214f, 1.355f},
                                                  {.206f, 1.220f},
                                                  {.140f, 1.115f},
                                                  {.040f, 1.085f},
                                                  {0, 1.050f}}),
                                  -.005f - q.z);
            join(h, rim(plate(skin, 0, edge, .006f), edge, .008f, .0065f), Steel, q.y > 1.26f ? Chest : Ribs);
            // The pectoral plates curl up into points.
            edge = std::max(polygon(front, {{.012f, 1.470f},
                                            {.070f, 1.495f},
                                            {.150f, 1.460f},
                                            {.196f, 1.385f},
                                            {.120f, 1.352f},
                                            {.050f, 1.360f},
                                            {.012f, 1.392f}}),
                            -.005f - q.z);
            join(h, rim(plate(skin - .010f, 0, edge, .006f), edge, .006f, .005f), Steel, Chest);
            // A wound in the breastbone that burns.
            const float wound =
                polygon(front, {{0, 1.440f}, {.016f, 1.400f}, {.022f, 1.330f}, {.012f, 1.250f}, {0, 1.205f}}) +
                .006f * snoise(p * 70.f);
            if (q.z > 0 && wound < .012f) {
                h.d = std::max(h.d, -std::max(wound, std::fabs(globe + .012f) - .026f));
                const float core = std::max(wound - .004f, globe + .018f + .006f * snoise(p * 40.f));
                if (core < h.d)
                    h = {core, Light, Chest};
            }
            const float rear = blend(ellipsoid(q, {0, 1.335f, -.020f}, {.206f, .220f, .146f}), under - .008f, .01f);
            edge = std::max(polygon(front, {{0, 1.520f},
                                            {.120f, 1.516f},
                                            {.180f, 1.430f},
                                            {.206f, 1.340f},
                                            {.190f, 1.180f},
                                            {.120f, 1.090f},
                                            {0, 1.070f}}),
                            q.z - .002f);
            join(h, rim(plate(rear, 0, edge, .006f), edge, .007f, .006f), Steel, Chest);
            for (int i = 0; i < 4; ++i) // vertebrae
                join(h,
                     spike(q, {0, 1.440f - .085f * float(i), -.150f}, {0, 1.455f - .085f * float(i), -.200f},
                           {0, 1.500f - .085f * float(i), -.225f + .008f * float(i)}, .021f - .002f * float(i)),
                     Steel, i < 2 ? Chest : Ribs);
            // ---- Collar of points ----
            const float lean = q.y - 1.540f + .30f * q.z, angle = std::atan2(q.x, q.z + .010f);
            const float ring = std::hypot(q.x, (q.z + .010f) * .94f) - .126f - .34f * lean;
            const float crown = .040f + .030f * std::fabs(std::cos(angle * 4)) * smooth(.4f, 1.2f, angle);
            join(h,
                 rim(chamferBoth(std::fabs(ring) - .0070f, std::max(-.052f - lean, lean - crown), .004f) * .9f,
                     lean - crown, .006f, .004f),
                 Steel, Chest);
        }
        if (q.y < 1.14f) {
            for (int i = 0; i < 4; ++i) {
                const float y = 1.080f - .040f * float(i), grow = .009f * float(i);
                const float hoop = ellipsoid(q, {0, .985f, -.004f}, {.184f + grow, .185f, .138f + grow});
                const float cusp = .16f * q.x - .010f * std::fabs(std::sin(std::atan2(q.x, q.z) * 3));
                float d = chamferBoth(std::fabs(hoop) - .0065f, std::fabs(q.y - y + cusp) - .0245f, .004f);
                join(h, rim(d, y - .0245f - q.y - cusp, .005f, .004f), Steel, i < 2 ? Spine : Pelvis);
            }
            // The buckle is a skull.
            const V3 s = q - V3{0, .990f, .178f};
            float skull = blend(ellipsoid(s, {0, .012f, 0}, {.036f, .036f, .030f}),
                                ellipsoid(s, {0, -.022f, .006f}, {.023f, .022f, .020f}), .012f);
            skull = carve(skull, ellipsoid(s, {.0145f, .004f, .030f}, {.0105f, .0095f, .016f}), .004f),
            skull = carve(skull, ellipsoid(s, {0, -.012f, .032f}, {.005f, .008f, .010f}), .003f);
            skull = sink(
                skull, std::max({std::fabs(wrap(s.x, .0075f)) - .0008f, std::fabs(s.y + .028f) - .010f, .012f - s.z}));
            join(h, skull, Brass, Pelvis);
            // Long tassets.
            const V3 t = Placed{{.128f, .812f, .136f}, euler(-8, 30, 3)}(q);
            const float edge = polygon({t.x, t.y}, {{-.068f, .100f},
                                                    {.072f, .100f},
                                                    {.084f, -.010f},
                                                    {.060f, -.085f},
                                                    {.022f, -.150f},
                                                    {-.030f, -.092f},
                                                    {-.070f, -.020f}});
            float d =
                chamferBoth(std::fabs(t.z + 3.0f * sq(t.x) - .012f * std::exp(-sq(t.x / .012f))) - .0065f, edge, .004f);
            d = rim(d, edge, .007f, .0055f);
            for (int i = 0; i < 2; ++i)
                d = groove(
                    d,
                    polyline({std::fabs(t.x), t.y}, {{0, .030f - .062f * float(i)}, {.09f, .064f - .062f * float(i)}}),
                    .0018f, .005f);
            join(h, d, Steel, Thigh + side);
        }
    }
    legHarness(h, q, side, kInfernal);
    cracks(h, p, q.y < .95f ? .72f : 1.f);
    return h;
}
Hit infernalLimbs(V3 p) {
    const Half f(p);
    Hit h;
    armHarness(h, f.q, f.side, kInfernal);
    cracks(h, p, .8f);
    return h;
}

Hit hornedHelm(V3 p) {
    const V3 q{std::fabs(p.x), p.y, p.z};
    int mat = Steel;
    // A closed helm with the features of a skull.
    float d = blend(ellipsoid(q, {0, 1.718f, -.008f}, {.110f, .118f, .132f}),
                    ellipsoid(q, {0, 1.640f, .050f}, {.074f, .082f, .080f}), .03f);
    d = blend(d, capsule(q, {.012f, 1.728f, .132f}, {.084f, 1.752f, .080f}, .017f), .014f);             // scowling brow
    d = blend(d, capsule(q, {.040f, 1.672f, .108f}, {.096f, 1.700f, .030f}, .016f), .016f);             // cheekbone
    d = blend(d, cone(q, {0, 1.735f, .128f}, {0, 1.668f, .146f}, .014f, .010f), .010f);                 // nasal
    d = carve(d, ellipsoid(q, {.043f, 1.704f, .132f}, {.030f, .0165f, .042f}, euler(0, 0, 16)), .006f); // eye holes
    d = blend(d, cone(q, {.070f, 1.640f, .040f}, {.022f, 1.556f, .108f}, .026f, .020f), .02f);          // jaw
    d = blend(d, cone(q, {0, 1.562f, .108f}, {0, 1.530f, .120f}, .024f, .006f), .015f);
    // The grille of teeth, lit from inside.
    const float mouth = polygon(
        {q.x, q.y}, {{0, 1.640f}, {.034f, 1.644f}, {.058f, 1.632f}, {.050f, 1.590f}, {.026f, 1.576f}, {0, 1.572f}});
    if (q.z > .05f && mouth < .01f) {
        d = std::max(d, -std::max(mouth, .062f - q.z));
        for (int i = 0; i < 5; ++i) {
            const float x = .006f + .0125f * float(i), z = .124f - 9.f * sq(x);
            const float tooth = std::min(spike(q, {x, 1.650f, z}, {x, 1.620f, z + .008f},
                                               {x, 1.598f - .006f * float(i % 2), z + .002f}, .0062f, .001f, 5),
                                         spike(q, {x + .006f, 1.562f, z - .004f}, {x + .006f, 1.588f, z + .006f},
                                               {x + .006f, 1.612f, z}, .0058f, .001f, 5));
            if (tooth < d)
                d = tooth, mat = Steel;
        }
        const float fire = std::max(mouth, q.z - .082f);
        if (fire < d)
            d = fire, mat = Light;
    }
    const float eye = ellipsoid(q, {.042f, 1.704f, .088f}, {.024f, .012f, .018f}, euler(0, 0, 16));
    if (eye < d)
        d = eye, mat = Light;
    for (int i = 0; i < 4; ++i) { // comb
        const V3 from{0, 1.822f - .020f * float(i) * float(i) * .35f, .060f - .050f * float(i)};
        const float s = spike(q, from, from + V3{0, .034f, -.004f}, from + V3{0, .058f, -.034f}, .013f);
        if (s < d)
            d = s, mat = Steel;
    }
    // ---- Horns ----
    const V3 a{.082f, 1.766f, .004f}, b{.285f, 1.775f, -.075f}, c{.232f, 2.000f, .060f};
    float t = 0, horn = 1e9f;
    {
        V3 last = a;
        float radius = .036f;
        for (int i = 1; i <= 14; ++i) {
            const float u = float(i) / 14, w = 1 - u;
            const V3 at = a * (w * w) + b * (2 * u * w) + c * (u * u);
            const float next = mix(.036f, .0015f, std::pow(u, 1.2f));
            const OnLine l = onLine(q, last, at);
            const float e = (l.d - mix(radius, next, l.t)) * .97f;
            if (e < horn)
                horn = e, t = u;
            last = at, radius = next;
        }
        horn -= .0028f * std::pow(std::fabs(std::sin(t * 44)), .6f) * (1 - t);
    }
    const float socket = std::max(horn - .006f, length(q - a) - .046f);
    if (socket < d)
        d = socket, mat = Steel;
    if (horn < d)
        d = horn, mat = Horn;
    Hit h{d, short(mat), Head};
    cracks(h, p, .7f);
    return h;
}

enum Cape { kCape = human::Count, kCape1, kCape2, kCape3, kCapeCount };
constexpr float kCapeTop = 1.500f, kCapeStep = .30f;
Hit cape(V3 p) {
    Hit h;
    const float drop = clamp01((kCapeTop - p.y) / 1.12f), half = mix(.150f, .330f, std::pow(drop, .8f));
    const float fold = std::sin(p.x * mix(44.f, 27.f, drop) + 2.4f * noise(p * V3{3, 2, 0})) * mix(.010f, .034f, drop);
    const float z0 = -.172f - .150f * drop - .9f * sq(p.x) * (1 - drop) * -1.f + fold;
    const float ragged =
        .16f * noise(V3{p.x * 9, 3, 0}) + .08f * noise(V3{p.x * 31, 0, 7}) + .035f * noise(V3{p.x * 90, 5, 0});
    float d = both((std::fabs(p.z - z0) - .0050f) * .62f,
                   std::max({std::fabs(p.x) - half, p.y - kCapeTop, .36f + ragged - p.y}), .005f);
    if (fine)
        d = std::max(d, (noise(p * V3{24, 24, 6}) - .80f - .1f * (1 - drop)) * .06f);
    const int bone =
        p.y > kCapeTop - .10f ? int(Chest) : kCape + std::clamp(int((kCapeTop - .10f - p.y) / kCapeStep), 0, 3);
    join(h, d, Cloth, bone);
    // Rolled hem and the clasps on the shoulders.
    const V3 q{std::fabs(p.x), p.y, p.z};
    join(h, cylinder(q, {.128f, 1.492f, -.196f}, {.150f, 1.505f, -.150f}, .030f, .008f), Brass, Chest);
    return h;
}

Hit greatsword(V3 p) {
    const Sword s{1.16f, .058f, .0095f, .15f, .16f};
    Hit h;
    float blade = bladeOf(p, s, .150f);
    // Saw teeth on the back, runes along the fuller.
    if (p.y > .02f && p.z > .24f && p.z < 1.02f) {
        const float u = wrap(p.z, .070f);
        blade = std::max(blade, -std::max(polygon({u, p.y}, {{-.030f, .070f}, {.012f, .036f}, {.022f, .070f}}),
                                          std::fabs(p.x) - .02f));
    }
    blade = sink(blade, std::max({std::fabs(p.y) - .0135f, .0048f - std::fabs(p.x), p.z - 1.02f}));
    int mat = Blade;
    if (std::fabs(p.x) > .0010f && fine && p.z > .20f && p.z < .98f) {
        const float cell = std::floor(p.z / .062f), u = wrap(p.z - .031f, .062f);
        const auto r = [&](int k) { return hash1(int(cell), k, 7); };
        float glyph = std::min(
            rect({u, p.y}, {.0016f, .0100f}),
            polyline({u, p.y}, {{-.014f * r(1), .010f}, {.012f, .010f - .020f * r(2)}, {-.012f * r(3), -.009f}}) -
                .0016f);
        glyph = std::min(glyph, r(4) > .5f ? std::fabs(length(V2{u - .008f, p.y - .003f}) - .0055f) - .0014f : 1.f);
        if (glyph < 0)
            mat = Light, blade += .0012f;
    }
    join(h, blade, mat, Weapon);
    float grip = cylinder(V3{p.x * 1.1f, p.z - .02f, p.y}, .0185f, .150f, .004f);
    grip -= .0018f * std::sin((p.z + .0030f * std::atan2(p.x, p.y)) * 330);
    join(h, grip, Leather, Weapon);
    const V3 q{p.x, std::fabs(p.y), p.z};
    float guard = std::min(spike(q, {0, .010f, .155f}, {0, .130f, .140f}, {0, .200f, .235f}, .022f, .002f, 10),
                           spike(q, {0, .030f, .165f}, {0, .075f, .200f}, {0, .072f, .262f}, .013f, .0015f, 7));
    guard = blend(guard, bevelBox(p - V3{0, 0, .160f}, {.022f, .036f, .022f}, .008f), .010f);
    join(h, guard, Steel, Weapon);
    join(h, ellipsoid(p, {0, 0, .160f}, {.027f, .013f, .013f}), Light, Weapon);
    float pommel = ellipsoid(p, {0, 0, -.148f}, {.024f, .028f, .026f});
    pommel = std::min(pommel, spike(p, {0, 0, -.150f}, {0, 0, -.180f}, {0, 0, -.215f}, .016f));
    join(h, pommel, Steel, Weapon);
    return h;
}

} // namespace

Character knight() {
    Character c;
    c.file = "knight.mdl";
    constexpr float size = 1.76f / 1.88f;
    c.rig = skeleton(size);
    const Fit fit{size};
    c.layers = {{.name = "mail",
                 .field = fit.field(mailShirt),
                 .box = fit.box({-.62f, .10f, -.18f}, {.62f, 1.66f, .18f}),
                 .cell = .0046f,
                 .triangles = 2600,
                 .share = .75f},
                {.name = "plate",
                 .field = fit.field(gothicPlate),
                 .box = fit.box({-.27f, 0, -.21f}, {.27f, 1.60f, .30f}),
                 .cell = .0033f,
                 .triangles = 6200,
                 .soft = 0},
                {.name = "arms",
                 .field = fit.field(gothicLimbs),
                 .box = fit.box({-.72f, .88f, -.15f}, {.72f, 1.63f, .20f}),
                 .cell = .0033f,
                 .triangles = 5000,
                 .soft = 0},
                {.name = "helmet",
                 .field = fit.field(hounskull),
                 .box = fit.box({-.14f, 1.56f, -.17f}, {.14f, 1.94f, .26f}),
                 .bone = Head,
                 .cell = .0026f,
                 .triangles = 3800,
                 .share = 1.3f},
                {.name = "tabard",
                 .field = fit.field(tabard),
                 .box = fit.box({-.16f, .40f, -.21f}, {.16f, 1.05f, .21f}),
                 .cell = .0036f,
                 .triangles = 3800,
                 .soft = .11f},
                {.name = "shield",
                 .field = fit.field(heater),
                 .box =
                     [&] {
                         Bounds b;
                         for (int i = 0; i < 8; ++i)
                             b.add((kShield.at + rotate(kShield.turn, V3{i & 1 ? .25f : -.25f, i & 2 ? .42f : -.32f,
                                                                         i & 4 ? .10f : -.13f})) *
                                   size);
                         return b;
                     }(),
                 .bone = Fore,
                 .cell = .0036f,
                 .triangles = 2000,
                 .share = .9f,
                 .apart = true},
                {.name = "sword",
                 .field = longsword,
                 .box = {{-.03f, -.15f, -.16f}, {.03f, .15f, .97f}},
                 .bone = Weapon,
                 .cell = .0026f,
                 .triangles = 2600,
                 .share = .8f,
                 .apart = true}};
    const Scheme scheme{.cloth = hex(0x6a1713),
                        .plate = hex(0x7a2018),
                        .light = hex(0xff5a14),
                        .leather = hex(0x3c281a),
                        .steel = hex(0x85898e),
                        .brass = hex(0xa07c3e),
                        .wear = 1.1f,
                        .dirt = 1.15f};
    c.paint = [scheme](const Spot &s) {
        Scheme own = scheme;
        const V3 q = s.p * (1 / size);
        if (s.layer == 0)
            own.cloth = hex(0x2a2320);
        if (s.layer == 5)
            own.dirt = 1.4f, own.wear = 1.5f;
        Paint m = paint(s, own);
        if (s.layer == 4) { // a pale cross on the tabard, and mud along its hem
            const float bars = std::min(std::max(std::fabs(q.x) - .014f, std::fabs(q.y - .800f) - .125f),
                                        std::max(std::fabs(q.x) - .058f, std::fabs(q.y - .845f) - .014f));
            m.color = mix(m.color, hex(0xb9ab90) * (.5f + .5f * noise(s.p * 40.f)),
                          .8f * smooth(.003f, -.002f, bars + .010f * (noise(s.p * 60.f) - .4f)));
            m.color = mix(m.color, hex(0x2c2018), .8f * smooth(.70f, .46f, q.y + .10f * (noise(s.p * 12.f) - .5f)));
        }
        return m;
    };
    c.relief = relief;
    // At rest the sword hangs low and the shield covers the chest.
    const motion::Grasp shield{{.060f, 1.205f, .330f}, {.10f, 1, .10f}, {-.92f, .12f, .36f}, {.80f, -.75f, -.05f}},
        high{{.040f, 1.330f, .350f}, {.10f, 1, .15f}, {-.92f, .20f, .34f}, {.85f, -.65f, -.05f}};
    const motion::Grasp low{{-.330f, 1.010f, .235f}, {.30f, -.18f, .92f}, {.05f, -.92f, -.12f}, {-.50f, -.30f, -1}};
    motion::Fighter f{
        .figure = {.size = size, .walkSpeed = 1.f, .runSpeed = 4.6f, .stance = .16f, .crouch = .045f, .lean = 6},
        .stand = {{}, {3, -14, 0}, {6, 4, 0}, {4, 0, 0}, shield, low},
        .walk = {{}, {}, {7, 2, 0}, {2, 0, 0}, shield, low},
        .run = {{0, -.01f, 0},
                {4, 0, 0},
                {18, -4, 0},
                {4, 0, 0},
                high,
                {{-.335f, 1.060f, .100f}, {.15f, .30f, .94f}, {.02f, -.95f, .25f}, {-.55f, -.10f, -1}}}};
    f.swing = {.004f, .015f, .055f};
    const motion::Posture guard = f.stand;
    const motion::Posture raised{
        {-.02f, -.005f, -.035f},
        {-2, -26, 0},
        {-6, -34, -4},
        {5, 4, 0},
        {{.110f, 1.250f, .345f}, {.05f, 1, .2f}, {-.80f, .10f, .58f}, {.8f, -.7f, 0}},
        {{-.300f, 1.660f, -.030f}, {.10f, .72f, -.70f}, {-.10f, .62f, .78f}, {-1, -.10f, -.25f}}};
    const motion::Posture strike{
        {.02f, -.055f, .105f},
        {14, 8, 0},
        {26, 30, 4},
        {-2, 0, 0},
        {{.215f, 1.150f, .200f}, {.2f, 1, .1f}, {-.70f, .1f, .7f}, {.9f, -.5f, -.3f}},
        {{.015f, 1.235f, .495f}, {.22f, .02f, .98f}, {.10f, -.99f, .02f}, {-.75f, -.55f, -.3f}}};
    const motion::Posture through{
        {.03f, -.070f, .115f},
        {16, 18, 0},
        {30, 46, 6},
        {-4, -6, 0},
        {{.260f, 1.130f, .080f}, {.3f, 1, 0}, {-.5f, .1f, .8f}, {.9f, -.4f, -.4f}},
        {{.200f, .930f, .330f}, {.62f, -.60f, .42f}, {-.35f, -.70f, -.50f}, {-.6f, -.7f, .2f}}};
    f.attack = {{0, guard},
                {2.2f, raised, {}, {}},
                {4.2f, raised, {0, .05f, .06f}},
                {6, strike, {0, 0, .20f}},
                {7.2f, through, {0, 0, .20f}},
                {8.2f, through, {0, 0, .20f}},
                {10, guard}};
    motion::Posture hurt = guard;
    hurt.hips = {-.03f, -.02f, -.09f}, hurt.chest = {-20, -22, -8}, hurt.head = {-14, -20, 8},
    hurt.left.at = {.20f, 1.26f, .30f}, hurt.right.at = {-.40f, 1.12f, .10f};
    f.pain = {{0, guard}, {.8f, hurt}, {2, guard}};
    f.death = motion::Fall::Front, f.girth = 1.15f, f.armed = true, f.rest = {-.62f, .030f, .55f},
    f.lying = euler(0, 35, 90);
    c.animate = [f](Pose &pose, const Clip &clip, float u) { motion::fighter(pose, clip, u, f); };
    c.clips = {{"stand", 0, 9, true},     {"walk", 53, 14, true}, {"run", 9, 8, true},
               {"attack", 42, 11, false}, {"pain", 28, 3, false}, {"death", 76, 10, false}};
    c.frames = 86;
    return c;
}

Character hellknight() {
    Character c;
    c.file = "hellknight.mdl";
    constexpr float size = 2.13f / 1.99f;
    c.rig = skeleton(size);
    for (int i = 0; i < 4; ++i)
        c.rig.add("cape_" + std::to_string(i), i ? kCape + i - 1 : int(Chest),
                  V3{0, kCapeTop - .08f - kCapeStep * float(i), -.180f - .045f * float(i)} * size);
    const Fit fit{size};
    c.layers = {{.name = "mail",
                 .field = fit.field(blackMail),
                 .box = fit.box({-.62f, .10f, -.18f}, {.62f, 1.64f, .18f}),
                 .cell = .0052f,
                 .triangles = 2000,
                 .share = .6f},
                {.name = "plate",
                 .field = fit.field(infernalPlate),
                 .box = fit.box({-.29f, 0, -.26f}, {.29f, 1.65f, .30f}),
                 .cell = .0036f,
                 .triangles = 6800,
                 .soft = 0},
                {.name = "arms",
                 .field = fit.field(infernalLimbs),
                 .box = fit.box({-.76f, .86f, -.20f}, {.76f, 1.76f, .22f}),
                 .cell = .0036f,
                 .triangles = 5200,
                 .soft = 0},
                {.name = "helmet",
                 .field = fit.field(hornedHelm),
                 .box = fit.box({-.30f, 1.50f, -.18f}, {.30f, 2.02f, .18f}),
                 .bone = Head,
                 .cell = .0029f,
                 .triangles = 5000,
                 .share = 1.25f},
                {.name = "cape",
                 .field = fit.field(cape),
                 .box = fit.box({-.36f, .33f, -.42f}, {.36f, 1.56f, -.10f}),
                 .cell = .0055f,
                 .triangles = 3400,
                 .share = .7f,
                 .apart = true,
                 .soft = .10f},
                {.name = "sword",
                 .field = greatsword,
                 .box = {{-.04f, -.22f, -.23f}, {.04f, .22f, 1.33f}},
                 .bone = Weapon,
                 .cell = .0030f,
                 .triangles = 3000,
                 .share = .75f,
                 .apart = true}};
    const Scheme scheme{.cloth = hex(0x3d0d0c),
                        .light = hex(0xff6410),
                        .leather = hex(0x2a1a12),
                        .steel = hex(0x34353a),
                        .brass = hex(0x7a5a2c),
                        .wear = .9f,
                        .dirt = .7f};
    c.paint = [scheme](const Spot &s) {
        Paint m = paint(s, scheme);
        if (s.mat == Light) { // embers: yellow where they are deepest
            const float heat = noise(s.p * 24.f);
            m.color = mix(hex(0xc82404), hex(0xff8a24), heat), m.glow = .40f + .40f * heat;
        }
        if (s.mat == Steel && s.layer != 5)
            m.color = mix(m.color, hex(0x5a1c0c), .35f * smooth(.55f, .75f, fbm(s.p * 9.f)));
        if (s.mat == Horn)
            m.color = m.color * mix(.10f, .75f, smooth(1.80f, 2.0f, s.p.y / size)), m.rough = .38f;
        if (s.layer == 4)
            m.color = m.color * mix(1.f, .45f, smooth(1.0f, .45f, s.p.y / size + .2f * (noise(s.p * 8.f) - .5f)));
        return m;
    };
    c.relief = relief;
    const motion::Grasp open{{.330f, 1.090f, .200f}, {-.35f, .55f, .75f}, {.10f, -.72f, .62f}, {.65f, -.25f, -1}},
        low{{-.350f, 1.035f, .215f}, {.10f, -.30f, .95f}, {0, -.92f, -.30f}, {-.55f, -.25f, -1}};
    motion::Fighter f{.figure = {.size = size,
                                 .walkSpeed = 1.f,
                                 .runSpeed = 4.2f,
                                 .stance = .175f,
                                 .crouch = .045f,
                                 .lean = 6,
                                 .weight = 1.2f},
                      .stand = {{}, {3, -14, 0}, {7, 2, 0}, {6, 0, 0}, open, low},
                      .walk = {{}, {}, {8, 0, 0}, {4, 0, 0}, open, low},
                      .run = {{0, -.01f, 0},
                              {4, 0, 0},
                              {20, 0, 0},
                              {6, 0, 0},
                              {{.335f, 1.140f, .160f}, {-.30f, .60f, .70f}, {.10f, -.60f, .78f}, {.65f, -.1f, -1}},
                              {{-.350f, 1.080f, .090f}, {.06f, .10f, .99f}, {0, -.99f, .10f}, {-.6f, -.1f, -1}}}};
    f.swing = {.004f, .02f, .075f};
    const motion::Posture guard = f.stand;
    // One sweep from the right and one back; fire leaves the blade on each.
    const motion::Posture wind{
        {-.03f, -.02f, -.03f},
        {0, -32, 0},
        {2, -58, -6},
        {4, 0, 0},
        {{.150f, 1.300f, .330f}, {-.3f, .8f, .5f}, {-.6f, .2f, .8f}, {.8f, -.5f, 0}},
        {{-.430f, 1.390f, -.070f}, {-.55f, .42f, -.72f}, {-.60f, .30f, .74f}, {-.7f, -.4f, -.8f}}};
    const motion::Posture cut{{.02f, -.05f, .080f},
                              {10, 4, 0},
                              {14, 16, 4},
                              {0, 0, 0},
                              {{.300f, 1.180f, .180f}, {-.2f, .8f, .6f}, {.2f, -.3f, .9f}, {.8f, -.4f, -.6f}},
                              {{-.050f, 1.270f, .500f}, {-.10f, .05f, .99f}, {.98f, -.10f, .10f}, {-.8f, -.5f, -.3f}}};
    const motion::Posture far{{.03f, -.05f, .085f},
                              {10, 20, 0},
                              {14, 52, 5},
                              {0, -8, 0},
                              {{.380f, 1.150f, .060f}, {-.1f, .7f, .7f}, {.3f, -.6f, .7f}, {.8f, -.3f, -.8f}},
                              {{.200f, 1.260f, .400f}, {.90f, .10f, .42f}, {.42f, -.05f, -.90f}, {-.6f, -.7f, .1f}}};
    const motion::Posture back{
        {0, -.045f, .090f},
        {10, -8, 0},
        {12, -14, -4},
        {0, 4, 0},
        {{.320f, 1.200f, .210f}, {-.2f, .8f, .6f}, {.1f, -.2f, .95f}, {.8f, -.4f, -.5f}},
        {{-.180f, 1.310f, .510f}, {-.12f, .08f, .98f}, {-.98f, .10f, -.12f}, {-.9f, -.4f, -.2f}}};
    const motion::Posture past{
        {-.02f, -.03f, .05f},
        {6, -24, 0},
        {6, -46, -5},
        {2, 6, 0},
        {{.200f, 1.260f, .320f}, {-.3f, .8f, .5f}, {-.4f, .1f, .9f}, {.8f, -.5f, 0}},
        {{-.460f, 1.330f, .180f}, {-.90f, .20f, .05f}, {-.10f, .30f, -.90f}, {-.7f, -.6f, -.5f}}};
    f.attack = {{0, guard},
                {2, wind},
                {3.4f, wind, {0, .04f, .05f}},
                {5, cut, {0, 0, .18f}},
                {5.9f, far, {0, 0, .18f}},
                {7, back, {0, 0, .18f}},
                {8, past, {0, 0, .18f}},
                {10, guard}};
    motion::Posture hurt = guard;
    hurt.hips = {-.03f, -.03f, -.08f}, hurt.chest = {-18, 24, 8}, hurt.head = {-12, 20, -8},
    hurt.left.at = {.36f, 1.20f, .16f}, hurt.right.at = {-.42f, 1.10f, .16f};
    f.pain = {{0, guard}, {1.2f, hurt}, {4, guard}};
    f.death = motion::Fall::Back, f.girth = 1.35f, f.armed = true, f.rest = {-.78f, .035f, .20f},
    f.lying = euler(0, -12, 90);
    f.extra = [](motion::Biped &b, const Clip &clip, float u) {
        // The cape hangs, trails behind a runner and spreads under a fallen body.
        const std::string_view act = clip.name;
        const float a = kTau * u, wave = act == "run" ? 2 : 1;
        const Quat body = b.p.worldTurn(Chest);
        const V3 down = rotate(conj(body), V3{0, -1, 0});
        const float upright = clamp01(-down.y), drag = act == "run" ? 24.f : act == "walk" ? 10.f : 5.f;
        for (int i = 0; i < 4; ++i) {
            const float sway = std::sin(a * wave - .9f * float(i)), side = std::sin(a - .7f * float(i));
            const float lean = i ? 0 : std::atan2(-down.z, std::max(-down.y, .05f)) * 180 / kPi;
            Quat q = euler((i ? drag * .22f : drag) * (1 - .25f * float(i)) + std::clamp(-lean, -40.f, 40.f) * upright +
                               (act == "run" ? 7.f : 2.5f) * sway,
                           0, (act == "run" ? 4.f : 1.5f) * side);
            if (act == "death")
                q = slerp(euler(6 + 4 * float(i)), euler(i ? 2.f : 6.f, 0, i % 2 ? 6.f : -5.f), smooth(.2f, .7f, u));
            b.p.turn[std::size_t(kCape + i)] = q;
        }
    };
    c.animate = [f](Pose &pose, const Clip &clip, float u) { motion::fighter(pose, clip, u, f); };
    c.clips = {{"stand", 0, 9, true},      {"walk", 9, 20, true},  {"run", 29, 8, true},
               {"attack", 155, 11, false}, {"pain", 37, 5, false}, {"death", 42, 12, false}};
    c.frames = 166;
    return c;
}
