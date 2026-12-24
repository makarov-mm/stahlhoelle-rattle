#ifndef STAHLHOELLE_SHARED_H
#define STAHLHOELLE_SHARED_H
#ifdef __cplusplus
#include <cstddef>
#include <cstdint>
namespace gpu {
using uint = std::uint32_t;
struct alignas(16) vec4 { float x,y,z,w; };
struct alignas(16) uvec4 { uint x,y,z,w; };
#define CONSTANT inline constexpr
#else
#define CONSTANT const
#endif
CONSTANT uint kBindingScene=0u, kBindingOutput=1u, kBindingAccumulation=2u, kBindingVertices=3u,
              kBindingIndices=4u, kBindingInstances=5u, kBindingWaves=6u, kBindingLamps=7u, kBindingGuide=8u,
              kBindingHud=9u, kBindingSkins=10u,
              kBindingBvhNodes=12u, kBindingBvhTris=13u, kBindingBvhInstances=14u,
              kBindingHistoryIn=15u, kBindingHistoryOut=16u,
              kBindingLight=17u, kBindingGlowIn=18u, kBindingGlowOut=19u;
CONSTANT int kBvhStackSize=32;
CONSTANT uint kInvalidBvhIndex=0xFFFFFFFFu;
CONSTANT uint kVertexStride=8u; // position, normal, skin coordinates
CONSTANT uint kConcrete=0u, kSteel=1u, kDeck=2u, kOxide=3u, kHazard=4u, kWater=5u, kEmitter=6u, kPaint=7u,
              kCeramic=8u, kGlass=9u, kMirror=10u, kInterlock=11u, kPlanet=12u, kDawn=13u, kStarfield=14u,
              kCoolant=15u, kBasinTile=16u, kPanel=17u, kPortal=18u,
              kBrick=20u, kWood=21u, kRust=22u, kCobble=23u, kPlaster=24u,
              kSandstone=26u, kMarble=27u, kMossy=28u, kLava=29u,
              kSnow=30u, kIce=31u, kBasalt=32u, kFlesh=33u, kTerminal=34u;
CONSTANT float kGlassIor=1.52f;
CONSTANT float kRimGlow=.22f; // share of its colour that the outline of a model gives off
// Light that is traced with a single ray per pixel and smoothed afterwards by light.comp: what the surroundings throw
// back on the first surface, and what the haze in front of it scatters. All of it lives in the layers of one
// half-float image the size of the trace. A history has two layers, one of them for the previous frame.
CONSTANT uint kLightRaw=0u, kLightScratch=1u, kLightHistory=2u, kHazeRaw=4u, kHazeScratch=5u, kHazeHistory=6u,
              kSurfaceHistory=8u, // normal (octahedral), distance and number of frames gathered
              kLightShare=10u,    // how much of the thrown light the first surface returns, by colour
              kLightLayers=11u;
CONSTANT uint kLightPasses=5u;    // gather over time, then smooth with ever wider steps
CONSTANT uint kGlowLevels=6u;     // of the glow around bright things, each half the size of the one before
CONSTANT uint kWaveX=144u, kWaveZ=416u;
CONSTANT float kPoolHalfX=6.0f, kPoolHalfZ=17.333333f, kWaterY=0.26f;
struct FrameConstants {
    vec4 eye, forward, right, up;
    vec4 effects;   // time, first visible lamp, current room, 1 right after the player was hit fading to 0
    vec4 splash;    // x, z and strength of a new ripple in the intake pool
    uvec4 counters; // previous accumulated frames, frame index, simulation tick, end of visible lamp range
    uvec4 state;    // x: flags (PT / help / HUD off / map); y: brightness %; z: crosshair style; w: TLAS root node
};
CONSTANT uint kTerminalColumns=20u, kTerminalRows=3u; // four ASCII characters per word in the skin buffer
CONSTANT uint kMapRooms=64u, kMapDoors=80u;
// A HUD text row holds 48 characters, four per uvec4. The rows, from the top:
CONSTANT uint kTextRows=64u, kTextRowWords=12u;
CONSTANT uint kTitleRow=0u, kSectorRow=1u, kModeRow=2u, kHintRow=3u, kHelpRow=4u, kHelpRows=8u;
CONSTANT uint kHealthRow=12u, kArmourRow=13u, kAmmoRow=14u, kHealthLabel=15u, kArmourLabel=16u, kAmmoLabel=17u,
              kWeaponRow=18u, kMessageRow=19u, kBannerRow=20u, kSummaryRow=21u, kPromptRow=22u, kMenuRow=23u,
              kMenuRows=25u, kRoundsRow=48u, kKeyRow=56u; // of each weapon: its rounds, and its key
CONSTANT uint kWeapons=8u;
CONSTANT uint kFlashes=8u, kPuffs=40u;
CONSTANT uint kPlumes=6u, kPlumeSize=12u, kGasParticles=kPuffs+kPlumes*kPlumeSize;
CONSTANT uint kBurstCloud=0u, kFireCloud=1u, kSteamCloud=2u;
struct Cloud {
    vec4 bounds; // bounding sphere for skipping the whole emitter on a miss
    uvec4 particles; // first particle, count, kind, reserved
};
// Centre and radius; linear RGB intensity and a flicker seed (0: steady); x: 1 + the door that it shines through,
// y: 1 for a moving light that burns all the time, unlike a flash.
struct Lamp { vec4 position; vec4 energy; uvec4 gate; };
CONSTANT uint kDoorWords = 15u;
struct HudPacket {              // map, ripples and HUD text; rewritten every frame
    vec4 nodes[kMapRooms];      // a sector on the map: x0, z0, x1, z1 in metres
    vec4 bays[kMapRooms];       // optional second section of the same room
    vec4 visits[kMapRooms];     // x: 0 unseen / 1 visited / 2 current / 3 key; y: storey (-1..2); z: compound + 2*stairwell; w: wall height
    vec4 storey;                // x: active storey (-1..2); y: smooth storey; z: min storey; w: max storey
    vec4 keyPin;                // xz, storey, pulsing intensity (zero while undiscovered or collected)
    vec4 links[kMapDoors];      // a door: x, z, 0 closed / 1 open / 2 locked, 2*(storey+4) + alongX
    vec4 ripples[8];            // x, z, age, strength
    vec4 navigation;            // the player on the map: x, z and heading
    vec4 map;                   // centre (x, z); local pixels/metre or inverse overview half-span; player pin height
    vec4 screen;                // 0..1 how dark the picture has gone; 0 game / 1 menu / 2 about; chosen menu row;
                                // rows of the menu
    uvec4 counts;               // rooms on the map, doors on the map, flashes, 1 if the player is dead
    vec4 guards[4]; // x,z on the map, marker height, visible
    vec4 terminal; // xyz selected display, w log page
    vec4 portal; // x: world X, y: level index, z: world Y centre, w: active
    vec4 prevEye, prevForward, prevRight, prevUp; // camera of the previous frame for temporal reprojection
    vec4 temporal; // xy: subpixel ray jitter (-0.5..0.5); z: 0 off / 1 fxaa / 2 taa; w: 1 if history is valid
    vec4 shaft; // xyz lamp origin, w intensity
    vec4 cameraFx; // xy: screen-space incoming hit direction; z: thin-lens aperture radius (m); w: focus distance (m)
    vec4 lighting; // x: 1 if the light gathered up to the previous frame is still good; y: how far the exposure goes
                   // in this frame towards what suits the picture, 0..1
    uvec4 arsenal[2];           // each weapon: 0 not owned / 1 out of rounds / 2 ready / 3 in hand
    Lamp flashes[kFlashes];     // short-lived lights
    uvec4 lengths[kTextRows/4u]; // characters in each text row
    uvec4 text[kTextRows*kTextRowWords];
    Cloud clouds[1u+kPlumes]; // transient effects plus looping scenery
    vec4 puffSphere[kGasParticles];    // xyz centre, w radius in metres
    // Keep scalar arrays after all vectors. Odd door word counts would otherwise
    // require extra std430 padding before the next vec4 on the GPU.
    uint openDoors[kDoorWords], lockedDoors[kDoorWords];
    float transmission[kDoorWords*32u]; // light admitted through each doorway
    float puffStage[kGasParticles];   // white heat (0) to dissipated smoke (1)
    uint puffCount, cloudCount;
    uint preview[3600];
    uint showPreview;
    float uiScale;
    float hit, kill, bonus, faint; // the player's shots and finds; how close he is to death, with the beat of his heart
    uint hudPad0, hudPad1;
};
struct InstanceData {
    vec4 albedo;
    uvec4 geometry; // material, first index, first vertex, translate material coordinates with deck
    uvec4 skin;     // first texel, width, height, motion tag (0 static, 1 held weapon, 2 dynamic)
};
struct BvhNode {
    float loX, loY, loZ; uint leftOrFirst; // AABB min; leftChild if primCount == 0, or firstPrim if primCount > 0
    float hiX, hiY, hiZ; uint primCount;   // AABB max; 0 = internal node, >0 = leaf
};
struct BvhTri {
    float v0x, v0y, v0z; uint primId; // p0 and localPrimitiveId
    vec4 e1; // xyz: p1 - p0
    vec4 e2; // xyz: p2 - p0
};
struct BvhInstance {
    vec4 worldToObj0, worldToObj1, worldToObj2;
    vec4 objToWorld0, objToWorld1, objToWorld2;
    uvec4 info; // x: blasRoot, y: customIndex, z: mask, w: unused
};
// Pixels along one side of a level of the glow, for a trace that has `size` of them. The largest level lies on the
// left of the image and the others are stacked beside it.
#ifdef __cplusplus
constexpr
#endif
uint glowSize(uint size,uint level) { return (size+(2u<<level)-1u)>>(level+1u); }
#ifdef __cplusplus
static_assert(offsetof(HudPacket, guards) % 16 == 0 &&
              offsetof(HudPacket, lengths) % 16 == 0 &&
              offsetof(HudPacket, text) % 16 == 0 &&
              offsetof(HudPacket, puffSphere) % 16 == 0 &&
              sizeof(HudPacket) % 16 == 0,
              "HUD vectors and packet size must match the 16-byte alignment of std430");
}
#endif
#undef CONSTANT
#endif
