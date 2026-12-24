"""Generate Level 6-9 entrance diorama `.smdl` models (Heart, Floodgate, Memory, Throne) in Blender 5.3+."""

from __future__ import annotations

import argparse
import math
import pathlib
import sys

import bmesh
import bpy
import numpy as np
from mathutils import Matrix, Vector

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
from smdl_baker import (
    add_box_beveled,
    add_chain_3d,
    add_ellipsoid_mesh,
    add_lathe,
    add_meta_capsule,
    add_meta_curve,
    add_meta_ellipsoid,
    export_smdl_object,
    fbm3_np,
    finalize_bmesh_to_object,
    mix_col,
    new_metaball,
    remesh_metaball,
    reset_scene,
    ridged3_np,
    smoothstep_np,
    sweep_tube,
)


# ===========================================================================
# 5. LEVEL 6 (THRESHOLD) — `heart_chamber.smdl` & `heart_organ.smdl`
# ===========================================================================
HM_CHARRED_BONE = 0
HM_IRON_CHAIN = 1
HM_ARTERY_DARK = 2
HM_MYOCARDIUM = 3
HM_EMBER_GLOW = 4


def build_heart_chamber() -> bpy.types.Object:
    reset_scene()
    bm = bmesh.new()
    mat_layer = bm.faces.layers.int.new("mat_id")

    for s in (-1.0, 1.0):
        for i in range(5):
            x = 4.68 - i * 0.61
            top_h = 5.79 - i * 0.63
            # Colossal cathedral-like charred bone ribs curving over the lava pit
            sweep_tube(
                bm, mat_layer,
                [
                    (s * x, -0.02, -0.98),
                    (s * (x + 0.42), top_h * 0.56, -0.58),
                    (s * (x + 0.12), top_h * 0.94, -0.18),
                    (s * (x - 1.21), top_h, 0.35),
                ],
                0.32, 0.024, HM_CHARRED_BONE, steps=20, sides=11, flatten=0.60, ridge_sharpness=0.45,
            )
            # Pulsing arterial blood conduits feeding between the rib pillars and the central web
            sweep_tube(
                bm, mat_layer,
                [
                    (s * 0.56, 3.02, -0.75),
                    (s * (x - 0.55), 1.85, -1.28),
                    (s * x, 0.08, -1.18),
                ],
                0.088, 0.165, HM_ARTERY_DARK, steps=16, sides=9, corrugation_amp=0.10, corrugation_freq=9.0,
            )
        # 4 heavy 3D-link forged iron chains anchoring the heart
        add_chain_3d(bm, mat_layer, (s * 0.75, 3.46, 0.27), (s * 2.85, 6.28, 0.36), 20, 0.115, 0.034, HM_IRON_CHAIN)
        add_chain_3d(bm, mat_layer, (s * 0.77, 2.44, 0.31), (s * 2.44, 0.05, 0.78), 17, 0.115, 0.034, HM_IRON_CHAIN)

    # Trailing dark arterial blood stream dripping from the apex toward the lava
    sweep_tube(bm, mat_layer, [(0.51, 1.44, 0.08), (0.51, 0.78, 0.08), (0.51, 0.10, 0.08)], 0.034, 0.018, HM_ARTERY_DARK, steps=10, sides=8)

    return finalize_bmesh_to_object(bm, "heart_chamber")


def build_heart_organ() -> bpy.types.Object:
    """Authored relative to heart beat pivot `{0, 3.04f, 0}` (`scenery::beat`)."""
    reset_scene()
    mb, mb_obj = new_metaball("ColossalHeart", resolution=0.028)

    # Asymmetric left & right muscular ventricles, auricles, and downward-pointing cardiac apex
    add_meta_ellipsoid(mb, (-0.48, 0.14, 0.02), (0.74, 0.88, 0.64), rot_euler=(0.12, 0.0, 0.24), stiffness=2.0)
    add_meta_ellipsoid(mb, (0.44, 0.06, 0.04), (0.70, 0.80, 0.66), rot_euler=(-0.08, 0.0, -0.22), stiffness=2.0)
    add_meta_curve(mb, [(-0.14, 0.22, -0.06), (0.12, -0.82, 0.02), (0.48, -1.64, 0.09)], 0.78, 0.12, segs=10)
    # Upper atrial chambers
    add_meta_ellipsoid(mb, (-0.58, 0.78, -0.10), (0.46, 0.38, 0.42), stiffness=2.0)
    add_meta_ellipsoid(mb, (0.56, 0.72, -0.12), (0.44, 0.36, 0.40), stiffness=2.0)

    # Massive arching aorta, pulmonary trunk & 3 superior great vessels
    add_meta_curve(mb, [(-0.38, 0.64, -0.22), (-0.34, 2.15, -0.46), (0.94, 1.32, -0.38)], 0.32, 0.22, segs=10)
    add_meta_curve(mb, [(0.34, 0.52, -0.06), (1.16, 1.18, -0.30), (0.82, 1.54, -0.38)], 0.26, 0.22, segs=8)
    for i in (-1, 0, 1):
        add_meta_curve(
            mb,
            [(0.10 + i * 0.25, 1.58, -0.34), (0.16 + i * 0.28, 2.08, -0.36), (0.34 + i * 0.42, 2.44 - 0.10 * i, -0.39)],
            0.125, 0.082, segs=6,
        )
    # Carve interventricular sulcus groove along front face
    add_meta_curve(mb, [(0.18, 0.72, 0.68), (-0.08, -0.10, 0.72), (0.32, -1.25, 0.42)], 0.11, 0.06, segs=8)

    def sculpt_myo(coords: np.ndarray, _n: np.ndarray) -> np.ndarray:
        x, y, z = coords[:, 0], coords[:, 1], coords[:, 2]
        # Helical myocardial muscle fiber bundles!
        fibers = 0.014 * np.sin((y * 14.0 + x * 9.0 + z * 7.0) + fbm3_np(x * 2.5, y * 2.5, z * 2.5, 3) * 3.5)
        veins = 0.012 * (ridged3_np(x * 3.8, y * 3.8, z * 3.8, 3) - 0.35)
        return (fibers + veins).astype(np.float32)

    heart_obj = remesh_metaball(mb, mb_obj, voxel_size=0.024, target_faces=10500, sculpt_fn=sculpt_myo)

    bm = bmesh.new()
    bm.from_mesh(heart_obj.data)
    mat_layer = bm.faces.layers.int.new("mat_id")
    for f in bm.faces:
        f[mat_layer] = HM_MYOCARDIUM

    # Raised branching epicardial coronary arteries & glowing molten fissures across the heart surface!
    sweep_tube(
        bm, mat_layer,
        [(0.22, 0.88, 0.44), (-0.18, 0.16, 0.74), (0.14, -0.78, 0.56), (0.42, -1.42, 0.28)],
        0.095, 0.022, HM_ARTERY_DARK, steps=18, sides=9,
    )
    for i in range(6):
        hy = 0.56 - 0.26 * i
        hz = 0.68 - 0.05 * i
        for s in (-1.0, 1.0):
            sweep_tube(
                bm, mat_layer,
                [(0.04, hy, hz), (s * 0.52, hy - 0.12, hz - 0.04), (s * (1.02 - 0.08 * i), hy - 0.36, 0.18)],
                0.046, 0.009, HM_EMBER_GLOW if (i % 2 == 1) else HM_ARTERY_DARK, steps=10, sides=7,
            )

    # 4 heavy forged-iron chain hooks piercing the myocardium at chain attachment points
    for s in (-1.0, 1.0):
        for hy, hz in ((0.42, 0.27), (-0.60, 0.31)):
            sweep_tube(
                bm, mat_layer,
                [(s * 0.55, hy - 0.05, hz - 0.10), (s * 0.78, hy, hz), (s * 0.72, hy + 0.14, hz + 0.08)],
                0.068, 0.028, HM_IRON_CHAIN, steps=8, sides=8,
            )

    return finalize_bmesh_to_object(bm, "heart_organ")


def shade_heart(pos: np.ndarray, _norm: np.ndarray, ao: np.ndarray, curv: np.ndarray, mat: np.ndarray):
    px, py, pz = pos[:, :, 0], pos[:, :, 1], pos[:, :, 2]
    h, w = mat.shape
    rgb = np.zeros((h, w, 3), dtype=np.float32)
    height = np.full((h, w), 0.5, dtype=np.float32)
    glow = np.zeros((h, w), dtype=np.uint32)

    fbm = fbm3_np(px * 2.2, py * 2.2, pz * 2.2, 4)
    fine = fbm3_np(px * 14.0, py * 14.0, pz * 14.0, 3)
    veins = ridged3_np(px * 5.0, py * 5.0, pz * 5.0, 3)

    m = mat == HM_CHARRED_BONE
    char_h = smoothstep_np(0.2, 2.6, py)
    c_rib = mix_col(np.array([0.07, 0.055, 0.05]), np.array([0.62, 0.56, 0.44]), char_h * (0.45 + 0.4 * smoothstep_np(0.0, 0.5, curv) + 0.15 * fbm))
    rgb[m] = c_rib[m]
    height[m] = (0.46 + 0.32 * fine)[m]

    m = mat == HM_IRON_CHAIN
    rgb[m] = mix_col(np.array([0.05, 0.055, 0.06]), np.array([0.24, 0.25, 0.26]), 0.3 + 0.55 * smoothstep_np(0.0, 0.55, curv))[m]
    height[m] = (0.50 + 0.25 * fine)[m]

    m = mat == HM_ARTERY_DARK
    rgb[m] = mix_col(np.array([0.11, 0.008, 0.010]), np.array([0.34, 0.032, 0.028]), 0.35 + 0.5 * veins)[m]
    height[m] = (0.56 + 0.28 * veins)[m]

    m = mat == HM_MYOCARDIUM
    c_myo = mix_col(np.array([0.16, 0.015, 0.018]), np.array([0.55, 0.11, 0.09]), 0.28 + 0.48 * veins + 0.24 * smoothstep_np(0.0, 0.5, curv))
    # Subsurface ember warmth deep in concave myocardial clefts
    ember_crease = smoothstep_np(0.05, -0.35, curv) * smoothstep_np(0.65, 0.25, ao)
    c_myo = mix_col(c_myo, np.array([0.92, 0.22, 0.04]), ember_crease * 0.65)
    rgb[m] = c_myo[m]
    height[m] = (0.40 + 0.42 * veins + 0.14 * fine)[m]

    shade = np.clip(0.26 + 0.74 * ao, 0.14, 1.0) * np.clip(1.0 + 0.16 * curv, 0.78, 1.15)
    rgb *= shade[:, :, None]

    m = mat == HM_EMBER_GLOW
    rgb[m] = mix_col(np.array([0.88, 0.12, 0.03]), np.array([1.0, 0.48, 0.08]), fbm)[m]
    height[m] = 0.75
    glow[m] = np.uint32(1)
    return rgb, height, glow


# ===========================================================================
# 6. LEVEL 7 (SPILLWAY) — `floodgate_cephalopod`, `floodgate_tentacle_l`, `floodgate_tentacle_r`
# ===========================================================================
FG_SKIN = 0
FG_BEAK = 1
FG_SUCKER_RIM = 2
FG_EYE_AMBER_GLOW = 3
FG_PUPIL_DARK = 4
FG_JADE_PHOTOPHORE = 5


def build_floodgate_cephalopod() -> bpy.types.Object:
    """Static Kraken head/mantle behind porthole glass (`z < 1.38f` strictly!)."""
    reset_scene()
    mb, mb_obj = new_metaball("KrakenHead", resolution=0.028)

    # Colossal bulbous abyssal octopus/kraken mantle, muscular brow ridges & oral tentacle-crown skirt
    add_meta_ellipsoid(mb, (0.0, 2.78, -0.38), (1.18, 1.32, 0.88), rot_euler=(0.14, 0.0, 0.0), stiffness=2.0)
    add_meta_ellipsoid(mb, (0.0, 2.24, 0.08), (1.12, 0.72, 0.62), stiffness=2.0)
    for s in (-1.0, 1.0):
        # Heavy overhanging cephalopod orbital crests & lateral siphon funnels
        add_meta_curve(mb, [(s * 0.26, 2.70, 0.72), (s * 0.62, 3.06, 0.64), (s * 1.08, 2.80, 0.24)], 0.14, 0.17, segs=7)
        add_meta_curve(mb, [(s * 0.88, 2.28, -0.18), (s * 1.32, 1.98, 0.22), (s * 1.46, 1.78, 0.44)], 0.22, 0.15, segs=6)
        # Lateral mantle stabilizer fins
        add_meta_ellipsoid(mb, (s * 1.18, 3.25, -0.46), (0.42, 0.36, 0.14), rot_euler=(0.2, s * 0.3, s * 0.4), stiffness=2.0)
    # Oral cavity depression around the central parrot beak
    add_meta_ellipsoid(mb, (0.0, 1.96, 0.68), (0.34, 0.28, 0.22), stiffness=2.3, negative=True)

    def sculpt_kraken(coords: np.ndarray, _n: np.ndarray) -> np.ndarray:
        x, y, z = coords[:, 0], coords[:, 1], coords[:, 2]
        # Warty abyssal cephalopod dermal papillae & battle scars!
        warts = 0.016 * (ridged3_np(x * 3.6, y * 3.6, z * 3.6, 3) - 0.36)
        folds = 0.009 * np.sin(y * 18.0 + fbm3_np(x * 2.5, y * 2.5, z * 2.5, 3) * 4.0)
        return (warts + folds).astype(np.float32)

    krak_obj = remesh_metaball(mb, mb_obj, voxel_size=0.024, target_faces=9500, sculpt_fn=sculpt_kraken)

    bm = bmesh.new()
    bm.from_mesh(krak_obj.data)
    mat_layer = bm.faces.layers.int.new("mat_id")
    for f in bm.faces:
        f[mat_layer] = FG_SKIN

    # Two huge glowing Amber cephalopod eyes + horizontal undulating W-slit pupils (`z <= 0.84`)
    for s in (-1.0, 1.0):
        add_ellipsoid_mesh(bm, mat_layer, (s * 0.66, 2.53, 0.64), (0.295, 0.275, 0.155), FG_EYE_AMBER_GLOW, rot_euler=(0.0, s * 0.22, 0.0), segments=24, rings=14)
        # Horizontal cephalopod W-slit pupil
        sweep_tube(
            bm, mat_layer,
            [
                (s * 0.47, 2.54, 0.78),
                (s * 0.59, 2.50, 0.805),
                (s * 0.66, 2.55, 0.802),
                (s * 0.74, 2.50, 0.790),
                (s * 0.84, 2.54, 0.745),
            ],
            0.044, 0.032, FG_PUPIL_DARK, steps=12, sides=8, flatten=0.45,
        )
        # 8 bioluminescent Jade photophore spots arching across the mantle
        for j in range(8):
            px_p = 0.20 + 0.115 * j
            py_p = 0.42 + 0.48 * math.sin(j * 0.44)
            rem = max(0.02, 1.0 - (px_p / 1.20) ** 2 - (py_p / 1.34) ** 2)
            pz_p = -0.38 + 0.90 * math.sqrt(rem)
            add_ellipsoid_mesh(bm, mat_layer, (s * px_p, 2.76 + py_p, pz_p), (0.046, 0.036, 0.028), FG_JADE_PHOTOPHORE, segments=10, rings=6)

    # Terrifying hooked chitinous Kraken parrot-beak emerging from the oral funnel (`{0, 1.96, 0.66}`)!
    sweep_tube(
        bm, mat_layer,
        [(0.0, 2.12, 0.54), (0.0, 2.02, 0.76), (0.0, 1.86, 0.83)],
        0.16, 0.012, FG_BEAK, steps=10, sides=10, flatten=0.72, ridge_sharpness=0.6,
    )
    sweep_tube(
        bm, mat_layer,
        [(0.0, 1.80, 0.52), (0.0, 1.88, 0.72), (0.0, 1.97, 0.77)],
        0.13, 0.014, FG_BEAK, steps=8, sides=10, flatten=0.75, ridge_sharpness=0.5,
    )

    return finalize_bmesh_to_object(bm, "floodgate_cephalopod")


def build_floodgate_tentacle(side: float) -> bpy.types.Object:
    """Curled abyssal sucker-tentacle relative to root `(0,0,0)`; `z <= +0.72` so it never clips glass `1.404`!"""
    reset_scene()
    bm = bmesh.new()
    mat_layer = bm.faces.layers.int.new("mat_id")

    s = side
    ctrl = [
        (0.0, 0.0, 0.0),
        (s * 0.18, -0.82, 0.46),
        (s * 0.58, -1.06, 0.66),
        (s * 1.04, -0.42, 0.62),
        (s * 1.32, 0.36, 0.46),
        (s * 1.08, 0.96, 0.24),
        (s * 0.76, 1.08, 0.06),
    ]
    sweep_tube(
        bm, mat_layer, ctrl,
        0.22, 0.014, FG_SKIN,
        steps=42, sides=14, corrugation_amp=0.05, corrugation_freq=18.0, ridge_sharpness=0.25,
    )

    # Double staggered rows of sculpted muscular suction cups facing +Z toward the floodlit porthole glass!
    from smdl_baker import catmull_rom_chain
    pts = catmull_rom_chain([Vector(p) for p in ctrl], 18)
    for k in range(2, len(pts) - 2):
        u = k / (len(pts) - 1)
        p = pts[k]
        tang = (pts[k + 1] - pts[k - 1]).normalized()
        lat = tang.cross(Vector((0.0, 0.0, 1.0))).normalized()
        arm_r = 0.22 + (0.014 - 0.22) * (u ** 0.85)
        cup_r = max(0.018, 0.072 * (1.0 - 0.72 * u))
        for row_s in (-1.0, 1.0):
            if u > 0.78 and row_s < 0:
                continue
            cup_pos = p + Vector((0.0, 0.0, arm_r * 0.82)) + lat * (row_s * arm_r * 0.42)
            # Muscular raised sucker rim + concave dark chamber + bioluminescent jade inner ring
            add_lathe(
                bm, mat_layer, tuple(cup_pos), (row_s * 0.18, 0.0, 1.0),
                [
                    (-0.02, cup_r * 0.75),
                    (0.015, cup_r),
                    (0.032, cup_r * 0.92),
                    (0.028, cup_r * 0.56),
                    (0.005, cup_r * 0.35),
                    (0.005, 0.0),
                ],
                FG_SUCKER_RIM, sides=12,
            )
            if k % 2 == (0 if row_s > 0 else 1):
                add_lathe(
                    bm, mat_layer, tuple(cup_pos + Vector((0.0, 0.0, 0.026))), (row_s * 0.18, 0.0, 1.0),
                    [(0.0, cup_r * 0.52), (0.008, cup_r * 0.66), (0.008, cup_r * 0.46)],
                    FG_JADE_PHOTOPHORE, sides=10,
                )

    name = "floodgate_tentacle_l" if side < 0 else "floodgate_tentacle_r"
    return finalize_bmesh_to_object(bm, name)


def shade_floodgate(pos: np.ndarray, _norm: np.ndarray, ao: np.ndarray, curv: np.ndarray, mat: np.ndarray):
    px, py, pz = pos[:, :, 0], pos[:, :, 1], pos[:, :, 2]
    h, w = mat.shape
    rgb = np.zeros((h, w, 3), dtype=np.float32)
    height = np.full((h, w), 0.5, dtype=np.float32)
    glow = np.zeros((h, w), dtype=np.uint32)

    fbm = fbm3_np(px * 3.2, py * 3.2, pz * 3.2, 4)
    fine = fbm3_np(px * 18.0, py * 18.0, pz * 18.0, 3)
    mottle = ridged3_np(px * 6.0, py * 6.0, pz * 6.0, 3)

    m = mat == FG_SKIN
    # Wet abyssal slate-teal & bruised deep-purple cephalopod chromatophores!
    c_skin = mix_col(np.array([0.045, 0.075, 0.095]), np.array([0.16, 0.25, 0.27]), 0.3 + 0.45 * smoothstep_np(-0.05, 0.5, curv) + 0.25 * fbm)
    c_skin = mix_col(c_skin, np.array([0.14, 0.06, 0.13]), np.clip((mottle - 0.38) * 1.8, 0.0, 0.65))
    rgb[m] = c_skin[m]
    height[m] = (0.44 + 0.34 * mottle + 0.16 * fine)[m]

    m = mat == FG_BEAK
    rgb[m] = mix_col(np.array([0.03, 0.03, 0.035]), np.array([0.32, 0.28, 0.22]), smoothstep_np(0.0, 0.55, curv) * 0.8 + 0.2 * fine)[m]
    height[m] = (0.55 + 0.25 * fine)[m]

    m = mat == FG_SUCKER_RIM
    rgb[m] = mix_col(np.array([0.18, 0.11, 0.13]), np.array([0.58, 0.50, 0.46]), 0.35 + 0.55 * smoothstep_np(-0.1, 0.5, curv))[m]
    height[m] = (0.52 + 0.28 * fine)[m]

    m = mat == FG_PUPIL_DARK
    rgb[m] = np.array([0.012, 0.015, 0.020], dtype=np.float32)
    height[m] = 0.28

    shade = np.clip(0.28 + 0.72 * ao, 0.15, 1.0) * np.clip(1.0 + 0.16 * curv, 0.78, 1.15)
    rgb *= shade[:, :, None]

    m = mat == FG_EYE_AMBER_GLOW
    rgb[m] = mix_col(np.array([0.78, 0.28, 0.04]), np.array([1.0, 0.65, 0.14]), fbm)[m]
    height[m] = 0.76
    glow[m] = np.uint32(1)

    m = mat == FG_JADE_PHOTOPHORE
    rgb[m] = np.array([0.12, 0.96, 0.84], dtype=np.float32)
    height[m] = 0.82
    glow[m] = np.uint32(1)
    return rgb, height, glow


# ===========================================================================
# 7. LEVEL 8 (RECEIVING) — `memory_librarian.smdl` & `memory_lectern.smdl`
# ===========================================================================
MM_SKULL_BONE = 0
MM_DARK_CAVITY = 1
MM_COPPER_CYBER = 2
MM_GUNMETAL = 3
MM_JADE_OPTIC = 4
MM_PARCHMENT = 5
MM_LEATHER_GOLD = 6


def build_memory_librarian() -> bpy.types.Object:
    """Colossal Cybernetic Arch-Librarian Skull relative to pivot `{0, 2.52f, 0}` (`scenery::skull`)."""
    reset_scene()
    mb, mb_obj = new_metaball("LibrarianSkull", resolution=0.018)

    # Anatomically proportioned colossal human-machine cranium, cheekbones, maxilla & jawbone
    add_meta_ellipsoid(mb, (0.0, 0.10, -0.05), (0.66, 0.68, 0.60), stiffness=2.0)
    add_meta_ellipsoid(mb, (0.0, 0.22, -0.22), (0.60, 0.56, 0.52), stiffness=2.0)
    # Brow ridge, cheekbones, maxilla & articulated mandible
    add_meta_capsule(mb, (-0.36, 0.05, 0.48), (0.36, 0.05, 0.48), 0.12, stiffness=2.1)
    add_meta_ellipsoid(mb, (0.0, -0.34, 0.30), (0.38, 0.32, 0.34), stiffness=2.0)
    add_meta_curve(mb, [(-0.38, -0.36, 0.06), (-0.28, -0.68, 0.38), (0.0, -0.76, 0.52), (0.28, -0.68, 0.38), (0.38, -0.36, 0.06)], 0.13, 0.13, segs=10)

    for s in (-1.0, 1.0):
        # Zygomatic arches
        add_meta_curve(mb, [(s * 0.42, -0.14, 0.42), (s * 0.56, -0.16, 0.18), (s * 0.54, -0.10, -0.08)], 0.095, 0.085, segs=6)
        # Carve temporal fossae, deep ocular orbits & piriform nasal aperture
        add_meta_ellipsoid(mb, (s * 0.62, 0.08, 0.10), (0.14, 0.24, 0.24), stiffness=2.1, negative=True)
        add_meta_ellipsoid(mb, (s * 0.28, -0.11, 0.52), (0.21, 0.19, 0.22), stiffness=2.3, negative=True)
    add_meta_ellipsoid(mb, (0.0, -0.34, 0.58), (0.105, 0.165, 0.16), stiffness=2.4, negative=True)
    add_meta_ellipsoid(mb, (0.0, -0.56, 0.48), (0.24, 0.075, 0.18), stiffness=2.4, negative=True)

    def sculpt_cranium(coords: np.ndarray, _n: np.ndarray) -> np.ndarray:
        x, y, z = coords[:, 0], coords[:, 1], coords[:, 2]
        # Coronal & sagittal cranial sutures + aged bone pitting
        coronal = -0.008 * np.exp(-(((z - 0.05 + 0.03 * np.sin(x * 22.0)) / 0.022) ** 2)) * smoothstep_np(0.05, 0.35, y)
        sagittal = -0.007 * np.exp(-(((x + 0.025 * np.sin(z * 24.0)) / 0.020) ** 2)) * smoothstep_np(0.15, 0.45, y) * smoothstep_np(0.08, -0.10, z)
        grain = 0.004 * (fbm3_np(x * 10.0, y * 10.0, z * 10.0, 3) - 0.5)
        return (coronal + sagittal + grain).astype(np.float32)

    sk_obj = remesh_metaball(mb, mb_obj, voxel_size=0.015, target_faces=10000, sculpt_fn=sculpt_cranium)

    bm = bmesh.new()
    bm.from_mesh(sk_obj.data)
    mat_layer = bm.faces.layers.int.new("mat_id")
    for f in bm.faces:
        c = f.calc_center_median()
        in_eye = abs(abs(c.x) - 0.28) < 0.19 and abs(c.y + 0.11) < 0.17 and c.z > 0.36
        in_nose = abs(c.x) < 0.10 and abs(c.y + 0.34) < 0.15 and c.z > 0.42
        f[mat_layer] = MM_DARK_CAVITY if (in_eye or in_nose) else MM_SKULL_BONE

    # Twin bolted copper/gunmetal temporal neural-drive drums & multi-lens Jade cybernetic ocular implants!
    for s in (-1.0, 1.0):
        add_lathe(
            bm, mat_layer, (s * 0.56, 0.0, 0.0), (s, 0.0, 0.0),
            [(0.0, 0.34), (0.12, 0.36), (0.15, 0.31), (0.24, 0.35), (0.36, 0.33), (0.41, 0.24), (0.42, 0.0)],
            MM_COPPER_CYBER, sides=28,
        )
        add_lathe(
            bm, mat_layer, (s * 0.28, -0.11, 0.42), (s * 0.08, 0.0, 1.0),
            [(0.0, 0.18), (0.14, 0.17), (0.17, 0.13), (0.24, 0.11), (0.26, 0.08)],
            MM_GUNMETAL, sides=22,
        )
        add_ellipsoid_mesh(bm, mat_layer, (s * 0.295, -0.11, 0.68), (0.072, 0.072, 0.036), MM_JADE_OPTIC, segments=16, rings=10)
        # Forehead cortical brass data sockets
        for k in range(3):
            ang = 0.22 + k * 0.24
            add_lathe(
                bm, mat_layer, (s * (0.14 + k * 0.11), 0.34 - k * 0.04, 0.49 - k * 0.04), (s * 0.2, 0.3, 1.0),
                [(0.0, 0.035), (0.04, 0.032), (0.045, 0.0)],
                MM_COPPER_CYBER, sides=12,
            )

    # 14 individually sculpted upper & lower anatomical teeth along the dental arches
    for i in range(-3, 4):
        ang = i * 0.21
        tx = 0.25 * math.sin(ang)
        tz = 0.33 + 0.23 * math.cos(ang)
        add_box_beveled(bm, mat_layer, (tx, -0.49, tz), (0.062, 0.105, 0.055), MM_SKULL_BONE, rot_euler=(0.0, ang, 0.0), bevel=0.014)
        add_box_beveled(bm, mat_layer, (tx * 0.94, -0.62, tz * 0.96), (0.056, 0.095, 0.050), MM_SKULL_BONE, rot_euler=(0.0, ang, 0.0), bevel=0.012)

    return finalize_bmesh_to_object(bm, "memory_librarian")


def build_memory_lectern() -> bpy.types.Object:
    """Static open illuminated codex grimoire + 12 overhead neural data-umbilicals in `f` coordinates."""
    reset_scene()
    bm = bmesh.new()
    mat_layer = bm.faces.layers.int.new("mat_id")

    # 12 braided copper & rubber neural data-umbilicals sweeping from behind the skull up into the archive ceiling
    for s in (-1.0, 1.0):
        for i in range(6):
            x = 0.22 + i * 0.13
            sweep_tube(
                bm, mat_layer,
                [
                    (s * x, 2.57, -0.21),
                    (s * (1.28 + 0.32 * i), 3.18, 0.56),
                    (s * (x + 0.41), 4.52, 0.11),
                ],
                0.046, 0.058, MM_COPPER_CYBER if (i % 2) else MM_GUNMETAL,
                steps=22, sides=10, corrugation_amp=0.12, corrugation_freq=18.0,
            )

        # Lectern brass scroll brackets & heavy leather-and-gold open book covers
        add_box_beveled(bm, mat_layer, (s * 0.60, 0.48, 0.53), (0.20, 0.94, 0.94), MM_LEATHER_GOLD, bevel=0.018)
        add_lathe(bm, mat_layer, (s * 0.68, 0.92, 0.22), (0.0, 0.0, 1.0), [(0.0, 0.12), (1.04, 0.12)], MM_COPPER_CYBER, sides=18)

        # Smoothly arched open parchment page sheaves (curved folio wings!)
        page_pts = []
        for k in range(14):
            u = (k / 13.0) * 1.12
            py_p = 0.98 + 0.21 * math.sin(u * 2.45) - 0.04 * u
            page_pts.append((s * (0.02 + u), py_p, 0.81))
        sweep_tube(bm, mat_layer, page_pts, 0.085, 0.075, MM_PARCHMENT, steps=20, sides=12, flatten=7.2, up_hint=(0.0, 1.0, 0.0))

        # Heavy leather & gilt-brass outer cover under the pages
        cover_pts = [(s * 0.01, 0.93, 0.81), (s * 0.58, 1.07, 0.81), (s * 1.18, 0.98, 0.81)]
        sweep_tube(bm, mat_layer, cover_pts, 0.045, 0.045, MM_LEATHER_GOLD, steps=12, sides=10, flatten=14.0, up_hint=(0.0, 1.0, 0.0))

    # Central book spine ridge + hanging crimson/gold silk bookmark ribbon over front edge of lectern
    add_lathe(bm, mat_layer, (0.0, 0.94, 0.18), (0.0, 0.0, 1.0), [(0.0, 0.085), (1.26, 0.085)], MM_LEATHER_GOLD, sides=16)
    sweep_tube(
        bm, mat_layer,
        [(0.02, 1.02, 1.38), (0.08, 0.92, 1.50), (0.06, 0.64, 1.51)],
        0.028, 0.022, MM_COPPER_CYBER, steps=10, sides=8, flatten=0.25,
    )

    return finalize_bmesh_to_object(bm, "memory_lectern")


def shade_memory(pos: np.ndarray, _norm: np.ndarray, ao: np.ndarray, curv: np.ndarray, mat: np.ndarray):
    px, py, pz = pos[:, :, 0], pos[:, :, 1], pos[:, :, 2]
    h, w = mat.shape
    rgb = np.zeros((h, w, 3), dtype=np.float32)
    height = np.full((h, w), 0.5, dtype=np.float32)
    glow = np.zeros((h, w), dtype=np.uint32)

    fbm = fbm3_np(px * 4.5, py * 4.5, pz * 4.5, 4)
    fine = fbm3_np(px * 26.0, py * 26.0, pz * 26.0, 3)

    m = mat == MM_SKULL_BONE
    rgb[m] = mix_col(np.array([0.38, 0.34, 0.26]), np.array([0.78, 0.74, 0.62]), 0.4 + 0.42 * smoothstep_np(-0.05, 0.5, curv) + 0.18 * fbm)[m]
    height[m] = (0.50 + 0.26 * fine)[m]

    m = mat == MM_DARK_CAVITY
    rgb[m] = np.array([0.025, 0.030, 0.032], dtype=np.float32)
    height[m] = 0.30

    m = mat == MM_COPPER_CYBER
    rgb[m] = mix_col(np.array([0.24, 0.10, 0.03]), np.array([0.76, 0.46, 0.16]), 0.35 + 0.5 * smoothstep_np(0.0, 0.5, curv) + 0.15 * fine)[m]
    height[m] = (0.52 + 0.25 * fine)[m]

    m = mat == MM_GUNMETAL
    rgb[m] = mix_col(np.array([0.045, 0.055, 0.060]), np.array([0.24, 0.27, 0.28]), 0.3 + 0.5 * smoothstep_np(0.0, 0.5, curv))[m]
    height[m] = (0.48 + 0.26 * fine)[m]

    m = mat == MM_PARCHMENT
    # Illuminated manuscript lines & rubric border printed across the curved open folio pages!
    apx = np.abs(px)
    in_text = (apx > 0.16) & (apx < 0.96) & (pz > 0.34) & (pz < 1.28)
    lines = (0.5 + 0.5 * np.sin(pz * 92.0)) * (0.5 + 0.5 * np.sin(apx * 24.0))
    ink = in_text.astype(np.float32) * smoothstep_np(0.62, 0.85, lines)
    c_page = mix_col(np.array([0.58, 0.52, 0.38]), np.array([0.84, 0.78, 0.64]), 0.45 + 0.45 * fbm)
    c_page = mix_col(c_page, np.array([0.12, 0.08, 0.05]), ink * 0.75)
    rgb[m] = c_page[m]
    height[m] = (0.54 - 0.14 * ink + 0.14 * fine)[m]

    m = mat == MM_LEATHER_GOLD
    rgb[m] = mix_col(np.array([0.16, 0.06, 0.035]), np.array([0.56, 0.36, 0.12]), smoothstep_np(0.08, 0.52, curv) * 0.75 + 0.2 * fbm)[m]
    height[m] = (0.50 + 0.24 * fine)[m]

    shade = np.clip(0.28 + 0.72 * ao, 0.15, 1.0) * np.clip(1.0 + 0.16 * curv, 0.78, 1.15)
    rgb *= shade[:, :, None]

    m = mat == MM_JADE_OPTIC
    rgb[m] = np.array([0.14, 0.98, 0.80], dtype=np.float32)
    height[m] = 0.85
    glow[m] = np.uint32(1)
    return rgb, height, glow


# ===========================================================================
# 8. LEVEL 9 (BREACH) — `throne_seat.smdl` & `throne_crown.smdl`
# ===========================================================================
TM_DARK_IRON = 0
TM_VELVET_CRIMSON = 1
TM_GOLD = 2
TM_VIOLET_GLOW = 3
TM_RUBY_GLOW = 4


def build_throne_seat() -> bpy.types.Object:
    reset_scene()
    bm = bmesh.new()
    mat_layer = bm.faces.layers.int.new("mat_id")

    # Carved gunmetal/iron gothic throne plinth, tufted crimson seat & high cathedral backrest
    add_box_beveled(bm, mat_layer, (0.0, 0.89, -0.20), (1.96, 0.60, 1.54), TM_DARK_IRON, bevel=0.04)
    add_box_beveled(bm, mat_layer, (0.0, 1.23, -0.18), (1.78, 0.17, 1.48), TM_VELVET_CRIMSON, bevel=0.05, segments=3)
    add_box_beveled(bm, mat_layer, (0.0, 2.24, -0.95), (1.70, 2.52, 0.24), TM_VELVET_CRIMSON, bevel=0.05, segments=3)
    add_box_beveled(bm, mat_layer, (0.0, 2.24, -1.06), (1.84, 2.64, 0.12), TM_DARK_IRON, bevel=0.03)

    # 9 towering forged-iron gothic spires behind backrest with sculpted golden spear-finials
    for i in range(-4, 5):
        top_h = 4.30 - 0.215 * abs(i)
        px = i * 0.24
        add_lathe(
            bm, mat_layer, (px, 0.62, -1.13), (0.0, 1.0, 0.0),
            [
                (0.0, 0.13),
                (top_h - 1.10, 0.115),
                (top_h - 0.96, 0.155),
                (top_h - 0.84, 0.095),
            ],
            TM_DARK_IRON, sides=16,
        )
        add_lathe(
            bm, mat_layer, (px, top_h - 0.24, -1.13), (0.0, 1.0, 0.0),
            [(0.0, 0.085), (0.10, 0.145), (0.22, 0.085), (0.38, 0.012), (0.40, 0.0)],
            TM_GOLD, sides=16,
        )

    # Sculpted gothic armrests, golden scroll moldings & clawed golden pommel orbs
    for s in (-1.0, 1.0):
        add_box_beveled(bm, mat_layer, (s * 0.94, 1.15, -0.18), (0.26, 1.14, 1.66), TM_DARK_IRON, bevel=0.035)
        sweep_tube(
            bm, mat_layer,
            [(s * 0.94, 1.72, -0.94), (s * 0.94, 1.74, -0.15), (s * 0.94, 1.71, 0.62)],
            0.115, 0.110, TM_GOLD, steps=14, sides=14, corrugation_amp=0.06, corrugation_freq=6.0,
        )
        add_ellipsoid_mesh(bm, mat_layer, (s * 0.94, 1.71, 0.64), (0.17, 0.17, 0.17), TM_GOLD, segments=20, rings=12)
        # Two sinister floating glowing violet wraith-eyes of the unseen Sovereign!
        add_ellipsoid_mesh(
            bm, mat_layer, (s * 0.168, 2.41, -0.12), (0.085, 0.026, 0.030),
            TM_VIOLET_GLOW, rot_euler=(0.0, 0.0, -s * 0.14), segments=14, rings=8,
        )

    return finalize_bmesh_to_object(bm, "throne_seat")


def build_throne_crown() -> bpy.types.Object:
    """Intricately sculpted Floating Sovereign Crown relative to pivot `{0, 2.84f, -0.1f}` (`scenery::crown`)."""
    reset_scene()
    bm = bmesh.new()
    mat_layer = bm.faces.layers.int.new("mat_id")

    # Hammered-gold circlet band with upper & lower moulded rims (hollow open ring!)
    add_lathe(
        bm, mat_layer, (0.0, -0.12, 0.0), (0.0, 1.0, 0.0),
        [
            (0.0, 0.51),
            (0.0, 0.575),
            (0.03, 0.585),
            (0.05, 0.558),
            (0.14, 0.558),
            (0.16, 0.588),
            (0.19, 0.575),
            (0.19, 0.51),
            (0.0, 0.51),
        ],
        TM_GOLD, sides=48,
    )

    # 12 alternating tall & short gothic blade-spires + bezel-set glowing amethyst & ruby gems!
    for i in range(12):
        a = (i / 12.0) * math.tau
        ca, sa = math.cos(a), math.sin(a)
        tall = (i % 2 == 0)
        tip_h = 0.68 if tall else 0.45
        tip_r = 0.69 if tall else 0.63

        sweep_tube(
            bm, mat_layer,
            [
                (0.54 * ca, 0.02, 0.54 * sa),
                (0.51 * ca, 0.24, 0.51 * sa),
                (tip_r * ca, tip_h, tip_r * sa),
            ],
            0.115, 0.010, TM_GOLD,
            steps=14, sides=10, flatten=0.42, up_hint=(ca, 0.0, sa), ridge_sharpness=0.65,
        )
        #Lateral gothic trefoil barbs on the 6 tall spires
        if tall:
            for side in (-1.0, 1.0):
                ta = a + side * 0.085
                sweep_tube(
                    bm, mat_layer,
                    [(0.53 * ca, 0.22, 0.53 * sa), (0.61 * math.cos(ta), 0.36, 0.61 * math.sin(ta))],
                    0.042, 0.006, TM_GOLD, steps=6, sides=7,
                )

        # Golden jewel bezel + glowing cabochon gem (alternating Violet Amethyst & Crimson Ruby)
        add_lathe(
            bm, mat_layer, (0.555 * ca, -0.025, 0.555 * sa), (ca, 0.0, sa),
            [(0.0, 0.072), (0.028, 0.068), (0.032, 0.048)],
            TM_GOLD, sides=14,
        )
        add_ellipsoid_mesh(
            bm, mat_layer, (0.578 * ca, -0.025, 0.578 * sa),
            (0.035, 0.062, 0.052),
            TM_VIOLET_GLOW if tall else TM_RUBY_GLOW,
            rot_euler=(0.0, -a, 0.0), segments=14, rings=10,
        )

    return finalize_bmesh_to_object(bm, "throne_crown")


def shade_throne(pos: np.ndarray, _norm: np.ndarray, ao: np.ndarray, curv: np.ndarray, mat: np.ndarray):
    px, py, pz = pos[:, :, 0], pos[:, :, 1], pos[:, :, 2]
    h, w = mat.shape
    rgb = np.zeros((h, w, 3), dtype=np.float32)
    height = np.full((h, w), 0.5, dtype=np.float32)
    glow = np.zeros((h, w), dtype=np.uint32)

    fbm = fbm3_np(px * 4.0, py * 4.0, pz * 4.0, 4)
    fine = fbm3_np(px * 24.0, py * 24.0, pz * 24.0, 3)

    m = mat == TM_DARK_IRON
    rgb[m] = mix_col(np.array([0.045, 0.052, 0.058]), np.array([0.22, 0.24, 0.26]), 0.3 + 0.55 * smoothstep_np(0.0, 0.55, curv) + 0.15 * fbm)[m]
    height[m] = (0.48 + 0.26 * fine)[m]

    m = mat == TM_VELVET_CRIMSON
    # Diamond-tufted royal crimson velvet quilting!
    tuft = np.abs(np.sin((px + py) * 18.0)) * np.abs(np.sin((px - py) * 18.0))
    rgb[m] = mix_col(np.array([0.14, 0.012, 0.016]), np.array([0.48, 0.055, 0.050]), 0.25 + 0.60 * tuft + 0.15 * fbm)[m]
    height[m] = (0.38 + 0.44 * tuft + 0.10 * fine)[m]

    m = mat == TM_GOLD
    rgb[m] = mix_col(np.array([0.38, 0.23, 0.05]), np.array([0.98, 0.74, 0.25]), 0.42 + 0.45 * smoothstep_np(-0.05, 0.5, curv) + 0.13 * fine)[m]
    height[m] = (0.55 + 0.24 * fine)[m]

    shade = np.clip(0.28 + 0.72 * ao, 0.15, 1.0) * np.clip(1.0 + 0.16 * curv, 0.78, 1.15)
    rgb *= shade[:, :, None]

    m = mat == TM_VIOLET_GLOW
    rgb[m] = np.array([0.65, 0.22, 1.0], dtype=np.float32)
    height[m] = 0.85
    glow[m] = np.uint32(1)

    m = mat == TM_RUBY_GLOW
    rgb[m] = np.array([1.0, 0.08, 0.12], dtype=np.float32)
    height[m] = 0.85
    glow[m] = np.uint32(1)
    return rgb, height, glow


def main() -> None:
    argv = sys.argv[sys.argv.index("--") + 1 :] if "--" in sys.argv else []
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", type=pathlib.Path, required=True)
    args = parser.parse_args(argv)

    h_cham = build_heart_chamber()
    export_smdl_object(h_cham, args.output / "heart_chamber.smdl", tex_size=384, shader_fn=shade_heart, max_ao_dist=0.95)

    h_org = build_heart_organ()
    export_smdl_object(h_org, args.output / "heart_organ.smdl", tex_size=512, shader_fn=shade_heart, max_ao_dist=0.75)

    krak = build_floodgate_cephalopod()
    export_smdl_object(krak, args.output / "floodgate_cephalopod.smdl", tex_size=512, shader_fn=shade_floodgate, max_ao_dist=0.80)

    tent_l = build_floodgate_tentacle(-1.0)
    export_smdl_object(tent_l, args.output / "floodgate_tentacle_l.smdl", tex_size=320, shader_fn=shade_floodgate, max_ao_dist=0.45)

    tent_r = build_floodgate_tentacle(1.0)
    export_smdl_object(tent_r, args.output / "floodgate_tentacle_r.smdl", tex_size=320, shader_fn=shade_floodgate, max_ao_dist=0.45)

    lib = build_memory_librarian()
    export_smdl_object(lib, args.output / "memory_librarian.smdl", tex_size=512, shader_fn=shade_memory, max_ao_dist=0.55)

    lect = build_memory_lectern()
    export_smdl_object(lect, args.output / "memory_lectern.smdl", tex_size=384, shader_fn=shade_memory, max_ao_dist=0.55)

    seat = build_throne_seat()
    export_smdl_object(seat, args.output / "throne_seat.smdl", tex_size=384, shader_fn=shade_throne, max_ao_dist=0.65)

    crown = build_throne_crown()
    export_smdl_object(crown, args.output / "throne_crown.smdl", tex_size=320, shader_fn=shade_throne, max_ao_dist=0.38)


if __name__ == "__main__":
    main()
