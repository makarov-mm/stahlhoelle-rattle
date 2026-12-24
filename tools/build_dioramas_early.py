"""Generate Level 2-5 entrance diorama `.smdl` models (Foundry, Judgment, Permafrost, Adrift) in Blender 5.3+."""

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
# 1. LEVEL 2 (CELLAR) — `foundry_ladle.smdl`
# ===========================================================================
FM_RUST_IRON = 0
FM_GUNMETAL = 1
FM_COPPER = 2
FM_MOLTEN_GLOW = 3


def build_foundry_ladle() -> bpy.types.Object:
    reset_scene()
    bm = bmesh.new()
    mat_layer = bm.faces.layers.int.new("mat_id")

    lip = Vector((-0.78, 2.71, 0.0))
    base = Vector((-1.97, 3.61, 0.0))
    axis = (base - lip).normalized()  # (-0.7976, 0.6032, 0)
    length = (base - lip).length      # 1.492 m

    # Heavy tapered metallurgical crucible shell with hollowed interior & flared pouring lip
    add_lathe(
        bm, mat_layer, tuple(lip), tuple(axis),
        [
            (0.08, 0.76),    # glowing molten pool surface inside crucible
            (0.0, 0.84),     # inner lip
            (-0.04, 0.93),   # rolled rim
            (0.05, 0.95),
            (0.55, 0.92),
            (1.15, 0.87),
            (1.44, 0.78),
            (1.52, 0.56),
            (1.55, 0.0),     # rounded bottom cap
        ],
        FM_RUST_IRON, sides=40,
    )
    # Molten white-hot slag disc inside mouth + crusted pouring spout lip facing +X/-Y
    add_lathe(
        bm, mat_layer, tuple(lip + axis * 0.05), tuple(axis),
        [(0.0, 0.0), (0.0, 0.81), (-0.05, 0.83)],
        FM_MOLTEN_GLOW, sides=36,
    )
    # Extended V-shaped pouring spout chute at lower edge of lip
    sweep_tube(
        bm, mat_layer,
        [(-0.92, 2.66, 0.0), (-0.76, 2.68, 0.0), (-0.60, 2.62, 0.0)],
        0.26, 0.16, FM_GUNMETAL, steps=8, sides=12, flatten=0.55,
    )
    sweep_tube(
        bm, mat_layer,
        [(-0.86, 2.71, 0.0), (-0.72, 2.71, 0.0), (-0.56, 2.64, 0.0)],
        0.19, 0.12, FM_MOLTEN_GLOW, steps=8, sides=10, flatten=0.45,
    )

    # 4 heavy riveted gunmetal reinforcing belly hoops + 24 rivets per hoop
    for t in (0.04, 0.22, 0.74, 0.93):
        z0 = t * length
        r_hoop = 0.99 - 0.08 * t
        add_lathe(
            bm, mat_layer, tuple(lip), tuple(axis),
            [(z0 - 0.01, r_hoop - 0.05), (z0, r_hoop), (z0 + 0.09, r_hoop), (z0 + 0.10, r_hoop - 0.05)],
            FM_GUNMETAL, sides=36,
        )
        ref = Vector((0.0, 0.0, 1.0))
        u_ax = axis.cross(ref).normalized()
        for k in range(18):
            ang = (k / 18.0) * math.tau
            p_riv = lip + axis * (z0 + 0.045) + (u_ax * math.cos(ang) + ref * math.sin(ang)) * r_hoop
            add_ellipsoid_mesh(bm, mat_layer, tuple(p_riv), (0.028, 0.028, 0.028), FM_GUNMETAL, segments=8, rings=6)

    # Heavy trunnion axle bosses on front (+Z) and rear (-Z), bolted copper bearing ring & bail yoke
    for sz in (-1.0, 1.0):
        add_lathe(
            bm, mat_layer, (-1.34, 3.12, sz * 0.72), (0.0, 0.0, sz),
            [(0.0, 0.36), (0.37, 0.34), (0.40, 0.24), (0.40, 0.0)],
            FM_GUNMETAL, sides=24,
        )
        add_lathe(
            bm, mat_layer, (-1.34, 3.12, sz * 1.09), (0.0, 0.0, sz),
            [(0.0, 0.30), (0.04, 0.30), (0.04, 0.18), (0.0, 0.18)],
            FM_COPPER, sides=24,
        )
        for i in range(8):
            ang = (i / 8.0) * math.tau
            px_b = -1.34 + 0.25 * math.cos(ang)
            py_b = 3.12 + 0.25 * math.sin(ang)
            add_ellipsoid_mesh(bm, mat_layer, (px_b, py_b, sz * 1.135), (0.035, 0.035, 0.025), FM_GUNMETAL, segments=8, rings=6)

    # 4 heavy 3D-link iron chains
    add_chain_3d(bm, mat_layer, (-1.34, 3.24, 1.06), (-1.76, 4.65, 0.89), 11, 0.095, 0.028, FM_GUNMETAL)
    add_chain_3d(bm, mat_layer, (-0.81, 3.38, -0.75), (-0.12, 4.65, -0.79), 9, 0.095, 0.028, FM_GUNMETAL)
    add_chain_3d(bm, mat_layer, (-3.07, 0.52, 1.27), (-2.93, 4.57, 1.22), 24, 0.105, 0.031, FM_GUNMETAL)
    add_chain_3d(bm, mat_layer, (3.04, 0.51, 1.28), (2.68, 4.47, 1.31), 24, 0.105, 0.031, FM_GUNMETAL)

    return finalize_bmesh_to_object(bm, "foundry_ladle")


def shade_foundry(pos: np.ndarray, _norm: np.ndarray, ao: np.ndarray, curv: np.ndarray, mat: np.ndarray):
    px, py, pz = pos[:, :, 0], pos[:, :, 1], pos[:, :, 2]
    h, w = mat.shape
    rgb = np.zeros((h, w, 3), dtype=np.float32)
    height = np.full((h, w), 0.5, dtype=np.float32)
    glow = np.zeros((h, w), dtype=np.uint32)

    fbm = fbm3_np(px * 3.8, py * 3.8, pz * 3.8, 4)
    fine = fbm3_np(px * 20.0, py * 20.0, pz * 20.0, 3)

    m = mat == FM_RUST_IRON
    rust_mask = smoothstep_np(0.38, 0.72, fbm + 0.2 * fine)
    c_iron = mix_col(np.array([0.075, 0.070, 0.068]), np.array([0.44, 0.18, 0.075]), rust_mask)
    # Heat glow blush near the pouring lip (-0.78, 2.71, 0)
    lip_d = np.sqrt((px + 0.75) ** 2 + (py - 2.70) ** 2 + pz ** 2)
    heat = smoothstep_np(0.85, 0.20, lip_d)
    c_iron = mix_col(c_iron, np.array([0.85, 0.26, 0.04]), heat * 0.65)
    rgb[m] = c_iron[m]
    height[m] = (0.44 + 0.34 * rust_mask + 0.16 * fine)[m]

    m = mat == FM_GUNMETAL
    rgb[m] = mix_col(np.array([0.055, 0.065, 0.070]), np.array([0.27, 0.29, 0.30]), 0.3 + 0.5 * smoothstep_np(0.0, 0.55, curv) + 0.2 * fbm)[m]
    height[m] = (0.50 + 0.25 * fine)[m]

    m = mat == FM_COPPER
    rgb[m] = mix_col(np.array([0.22, 0.08, 0.03]), np.array([0.58, 0.25, 0.09]), 0.35 + 0.5 * smoothstep_np(0.0, 0.5, curv))[m]
    height[m] = (0.54 + 0.22 * fine)[m]

    shade = np.clip(0.26 + 0.74 * ao, 0.14, 1.0) * np.clip(1.0 + 0.16 * curv, 0.78, 1.15)
    rgb *= shade[:, :, None]

    m = mat == FM_MOLTEN_GLOW
    rgb[m] = mix_col(np.array([0.95, 0.28, 0.03]), np.array([1.0, 0.72, 0.18]), fbm)[m]
    height[m] = (0.65 + 0.20 * fbm)[m]
    glow[m] = np.uint32(1)
    return rgb, height, glow


# ===========================================================================
# 2. LEVEL 3 (ANTECHAMBER) — `judgment_anubis`, `judgment_beam`, `judgment_heart`, `judgment_feather`
# ===========================================================================
JM_BASALT = 0
JM_GOLD = 1
JM_JADE = 2
JM_JADE_GLOW = 3
JM_CRIMSON_FLESH = 4
JM_DARK_BLOOD = 5
JM_IVORY_FEATHER = 6


def build_judgment_anubis() -> bpy.types.Object:
    reset_scene()
    mb, mb_obj = new_metaball("AnubisHead", resolution=0.022)

    # Sculpted Egyptian Jackal Cranium, Long Canine Snout, Brow Ridges & Muscular Neck
    add_meta_ellipsoid(mb, (0.0, 3.58, -0.44), (0.62, 0.72, 0.55), stiffness=2.0)
    add_meta_capsule(mb, (0.0, 3.15, -0.62), (0.0, 3.65, -0.42), 0.42, stiffness=2.0)
    # Long tapered jackal muzzle + parted lower jaw
    add_meta_curve(mb, [(0.0, 3.44, -0.18), (0.0, 3.34, 0.32), (0.0, 3.30, 0.74)], 0.34, 0.16, segs=8)
    add_meta_curve(mb, [(0.0, 3.20, -0.10), (0.0, 3.10, 0.28), (0.0, 3.09, 0.64)], 0.22, 0.11, segs=6)
    for s in (-1.0, 1.0):
        # Supraorbital brow arches & cheekbone ridges
        add_meta_capsule(mb, (s * 0.18, 3.74, 0.08), (s * 0.48, 3.80, -0.16), 0.11, stiffness=2.1)
        add_meta_capsule(mb, (s * 0.20, 3.46, 0.14), (s * 0.48, 3.52, -0.24), 0.12, stiffness=2.1)
        # Tall pointed swept-back jackal ears
        add_meta_curve(mb, [(s * 0.42, 4.00, -0.46), (s * 0.72, 4.62, -0.54), (s * 0.92, 5.16, -0.34)], 0.22, 0.035, segs=8)
        # Carve recessed inner ear & ocular sockets
        add_meta_curve(mb, [(s * 0.44, 4.08, -0.34), (s * 0.71, 4.58, -0.40), (s * 0.88, 5.04, -0.26)], 0.11, 0.02, segs=6)
        add_meta_ellipsoid(mb, (s * 0.35, 3.68, 0.06), (0.14, 0.09, 0.12), stiffness=2.2, negative=True)
    add_meta_ellipsoid(mb, (0.0, 3.19, 0.56), (0.14, 0.065, 0.24), stiffness=2.4, negative=True)

    def sculpt_jackal(coords: np.ndarray, _norms: np.ndarray) -> np.ndarray:
        x, y, z = coords[:, 0], coords[:, 1], coords[:, 2]
        chisel = 0.006 * (ridged3_np(x * 3.5, y * 3.5, z * 3.5, 3) - 0.4)
        return chisel.astype(np.float32)

    head_obj = remesh_metaball(mb, mb_obj, voxel_size=0.018, target_faces=9000, sculpt_fn=sculpt_jackal)

    bm = bmesh.new()
    bm.from_mesh(head_obj.data)
    mat_layer = bm.faces.layers.int.new("mat_id")
    for f in bm.faces:
        f[mat_layer] = JM_BASALT

    # Golden jackal nose, inner-ear gold linings, glowing Jade eyes, kohl eyeliner & canine fangs
    add_ellipsoid_mesh(bm, mat_layer, (0.0, 3.33, 0.80), (0.155, 0.095, 0.095), JM_GOLD, segments=16, rings=10)
    for s in (-1.0, 1.0):
        sweep_tube(
            bm, mat_layer,
            [(s * 0.45, 4.08, -0.32), (s * 0.72, 4.56, -0.38), (s * 0.89, 5.04, -0.28)],
            0.105, 0.014, JM_GOLD, steps=12, sides=8, flatten=0.35,
        )
        add_ellipsoid_mesh(bm, mat_layer, (s * 0.34, 3.68, 0.10), (0.135, 0.052, 0.055), JM_JADE_GLOW, rot_euler=(0.0, s * 0.32, -s * 0.12), segments=16, rings=10)
        sweep_tube(
            bm, mat_layer,
            [(s * 0.18, 3.74, 0.17), (s * 0.38, 3.84, 0.12), (s * 0.64, 3.78, -0.14)],
            0.036, 0.052, JM_GOLD, steps=12, sides=8, flatten=0.5,
        )
        # Golden canine fangs
        for k, fz in enumerate((0.62, 0.46, 0.32)):
            sweep_tube(
                bm, mat_layer,
                [(s * (0.11 + k * 0.02), 3.24, fz), (s * (0.11 + k * 0.02), 3.15 + k * 0.015, fz + 0.01)],
                0.020 - k * 0.003, 0.002, JM_GOLD, steps=5, sides=7,
            )

        # Pharaonic Nemes headdress lappets & Usekh broad collar of alternating Gold and Jade rays
        for i in range(11):
            x_end = s * (0.58 + 0.23 * i)
            sweep_tube(
                bm, mat_layer,
                [
                    (s * 0.46, 2.98, -0.56),
                    (x_end, 2.72 + i * 0.058, -0.58),
                    (x_end + s * 0.38, 2.10 + i * 0.205, -0.65),
                ],
                0.125, 0.026, JM_GOLD if (i % 2) else JM_JADE, steps=12, sides=9, flatten=0.45,
            )

    # Ornate fluted golden central scale pillar (`{0, 0.1..2.88, 0.61}`) + hub boss + glowing Jade jewel
    add_lathe(
        bm, mat_layer, (0.0, 0.08, 0.61), (0.0, 1.0, 0.0),
        [
            (0.0, 0.34), (0.12, 0.32), (0.24, 0.16), (0.40, 0.115),
            (2.25, 0.095), (2.40, 0.20), (2.56, 0.12), (2.78, 0.14), (2.86, 0.04), (2.90, 0.0),
        ],
        JM_GOLD, sides=24,
    )
    add_lathe(
        bm, mat_layer, (0.0, 2.48, 0.43), (0.0, 0.0, 1.0),
        [(0.0, 0.0), (0.0, 0.31), (0.38, 0.31), (0.40, 0.20), (0.40, 0.0)],
        JM_GOLD, sides=28,
    )
    add_ellipsoid_mesh(bm, mat_layer, (0.0, 2.48, 0.84), (0.165, 0.165, 0.045), JM_JADE_GLOW, segments=20, rings=10)

    return finalize_bmesh_to_object(bm, "judgment_anubis")


def build_judgment_beam() -> bpy.types.Object:
    """Authored relative to balance pivot `{0, 2.48f, 0.61f}`."""
    reset_scene()
    bm = bmesh.new()
    mat_layer = bm.faces.layers.int.new("mat_id")

    # Tapered golden balance beam tilted (-2.6, -0.34, 0) -> (+2.6, +0.34, 0) so panHook (2.36, 0.308) aligns!
    sweep_tube(
        bm, mat_layer,
        [(-2.62, -0.343, 0.0), (-1.2, -0.157, 0.0), (0.0, 0.0, 0.0), (1.2, 0.157, 0.0), (2.62, 0.343, 0.0)],
        0.048, 0.048, JM_GOLD, steps=24, sides=14,
        profile_fn=lambda t: 0.045 + 0.055 * math.exp(-(((t - 0.5) / 0.14) ** 2)),
    )
    # Lotus/serpent hook finials at x = +-2.36, y = +-0.308
    for s in (-1.0, 1.0):
        hx, hy = s * 2.36, s * 0.308
        add_lathe(
            bm, mat_layer, (hx - s * 0.10, hy - s * 0.013, 0.0), (s, 0.13, 0.0),
            [(0.0, 0.055), (0.10, 0.11), (0.20, 0.055)],
            JM_GOLD, sides=16,
        )
        sweep_tube(
            bm, mat_layer,
            [(hx, hy, 0.0), (hx + s * 0.18, hy + 0.12, 0.0), (hx + s * 0.28, hy + 0.02, 0.0)],
            0.036, 0.008, JM_GOLD, steps=8, sides=8,
        )
    return finalize_bmesh_to_object(bm, "judgment_beam")


def build_judgment_pan_and_item(heart_side: bool) -> bpy.types.Object:
    """Authored in `f` coordinates (pivot `{0,0,0}`) for `scenery::pan` (`side = -1` heart, `+1` feather)."""
    reset_scene()
    s = -1.0 if heart_side else 1.0
    px = s * 2.36
    py = 1.05 + s * 0.308
    pz = 0.61

    bm = bmesh.new()
    mat_layer = bm.faces.layers.int.new("mat_id")

    # Sculpted dished hammered-gold scale pan + 4 suspension cords meeting at beam hook (px, py + 1.43, pz)
    add_lathe(
        bm, mat_layer, (px, py - 0.06, pz), (0.0, 1.0, 0.0),
        [(0.0, 0.0), (0.01, 0.42), (0.07, 0.68), (0.13, 0.74), (0.15, 0.70), (0.09, 0.63), (0.04, 0.38), (0.04, 0.0)],
        JM_GOLD, sides=32,
    )
    hook = (px, py + 1.43, pz)
    for k in range(4):
        ang = (k / 4.0) * math.tau + math.pi * 0.25
        rim = (px + 0.67 * math.cos(ang), py + 0.08, pz + 0.67 * math.sin(ang))
        sweep_tube(bm, mat_layer, [rim, hook], 0.016, 0.014, JM_GOLD, steps=6, sides=8)

    if heart_side:
        # Pooled dark blood inside left dish + sculpted anatomical heart with severed aorta & coronary vessels!
        add_ellipsoid_mesh(bm, mat_layer, (px, py + 0.01, pz), (0.44, 0.025, 0.42), JM_DARK_BLOOD, segments=20, rings=8)
        mb, mb_obj = new_metaball("ScaleHeart", resolution=0.014)
        add_meta_ellipsoid(mb, (px - 0.06, py + 0.34, pz + 0.02), (0.21, 0.27, 0.19), rot_euler=(0.15, 0.0, 0.28), stiffness=2.0)
        add_meta_ellipsoid(mb, (px + 0.08, py + 0.31, pz - 0.01), (0.18, 0.23, 0.18), rot_euler=(-0.1, 0.0, -0.22), stiffness=2.0)
        add_meta_capsule(mb, (px - 0.02, py + 0.34, pz), (px + 0.08, py + 0.08, pz + 0.04), 0.14, stiffness=2.0)
        # Arching severed aorta & pulmonary trunk
        add_meta_curve(mb, [(px - 0.04, py + 0.50, pz), (px - 0.06, py + 0.76, pz - 0.04), (px + 0.12, py + 0.70, pz - 0.02)], 0.082, 0.058, segs=7)
        add_meta_curve(mb, [(px + 0.07, py + 0.48, pz + 0.04), (px + 0.16, py + 0.68, pz + 0.02)], 0.062, 0.048, segs=5)

        def sculpt_h(coords: np.ndarray, _n: np.ndarray) -> np.ndarray:
            x, y, z = coords[:, 0], coords[:, 1], coords[:, 2]
            return (0.005 * (ridged3_np(x * 16.0, y * 16.0, z * 16.0, 3) - 0.35)).astype(np.float32)

        h_obj = remesh_metaball(mb, mb_obj, voxel_size=0.010, target_faces=4500, sculpt_fn=sculpt_h)
        h_bm = bmesh.new()
        h_bm.from_mesh(h_obj.data)
        vmap = {v: bm.verts.new(v.co) for v in h_bm.verts}
        for f in h_bm.faces:
            try:
                nf = bm.faces.new([vmap[v] for v in f.verts])
                nf[mat_layer] = JM_CRIMSON_FLESH
                nf.smooth = True
            except ValueError:
                pass
        h_bm.free()
        bpy.data.objects.remove(h_obj, do_unlink=True)
    else:
        # Sculpted Feather of Ma'at: gracefully curved golden-ivory quill + 22 layered plumose barb vanes
        quill = [(px - 0.10, py + 0.02, pz), (px - 0.02, py + 0.48, pz + 0.02), (px + 0.12, py + 0.96, pz - 0.01), (px + 0.24, py + 1.24, pz - 0.03)]
        sweep_tube(bm, mat_layer, quill, 0.026, 0.005, JM_GOLD, steps=18, sides=8)
        for i in range(22):
            u = (i + 1) / 23.0
            qx = px - 0.10 + 0.34 * (u ** 1.15)
            qy = py + 0.06 + 1.15 * u
            qz = pz + 0.02 * math.sin(u * math.pi)
            span = 0.24 * math.sin(u * math.pi) ** 0.7
            for side in (-1.0, 1.0):
                sweep_tube(
                    bm, mat_layer,
                    [
                        (qx, qy, qz),
                        (qx + side * span * 0.65, qy + 0.07, qz + side * 0.018),
                        (qx + side * span, qy + 0.14, qz + side * 0.025),
                    ],
                    0.022, 0.003, JM_IVORY_FEATHER, steps=6, sides=6, flatten=0.25,
                )

    return finalize_bmesh_to_object(bm, "judgment_heart" if heart_side else "judgment_feather")


def shade_judgment(pos: np.ndarray, _norm: np.ndarray, ao: np.ndarray, curv: np.ndarray, mat: np.ndarray):
    px, py, pz = pos[:, :, 0], pos[:, :, 1], pos[:, :, 2]
    h, w = mat.shape
    rgb = np.zeros((h, w, 3), dtype=np.float32)
    height = np.full((h, w), 0.5, dtype=np.float32)
    glow = np.zeros((h, w), dtype=np.uint32)

    fbm = fbm3_np(px * 4.5, py * 4.5, pz * 4.5, 4)
    fine = fbm3_np(px * 24.0, py * 24.0, pz * 24.0, 3)

    m = mat == JM_BASALT
    c_bas = mix_col(np.array([0.035, 0.034, 0.040]), np.array([0.16, 0.15, 0.165]), 0.3 + 0.5 * smoothstep_np(0.0, 0.5, curv) + 0.2 * fbm)
    rgb[m] = c_bas[m]
    height[m] = (0.48 + 0.28 * fine)[m]

    m = mat == JM_GOLD
    rgb[m] = mix_col(np.array([0.38, 0.23, 0.05]), np.array([0.96, 0.72, 0.24]), 0.4 + 0.45 * smoothstep_np(-0.05, 0.5, curv) + 0.15 * fine)[m]
    height[m] = (0.55 + 0.22 * fine)[m]

    m = mat == JM_JADE
    rgb[m] = mix_col(np.array([0.03, 0.18, 0.15]), np.array([0.12, 0.52, 0.44]), 0.4 + 0.4 * fbm + 0.2 * smoothstep_np(0.0, 0.5, curv))[m]
    height[m] = (0.52 + 0.20 * fine)[m]

    m = mat == JM_CRIMSON_FLESH
    veins = ridged3_np(px * 16.0, py * 16.0, pz * 16.0, 3)
    rgb[m] = mix_col(np.array([0.16, 0.014, 0.018]), np.array([0.52, 0.08, 0.07]), 0.3 + 0.55 * veins)[m]
    height[m] = (0.42 + 0.44 * veins)[m]

    m = mat == JM_DARK_BLOOD
    rgb[m] = np.array([0.14, 0.008, 0.010], dtype=np.float32)
    height[m] = 0.52

    m = mat == JM_IVORY_FEATHER
    barbs = 0.5 + 0.5 * np.sin((py * 90.0 + px * 40.0))
    rgb[m] = mix_col(np.array([0.58, 0.52, 0.38]), np.array([0.94, 0.90, 0.78]), 0.4 + 0.45 * barbs)[m]
    height[m] = (0.48 + 0.35 * barbs)[m]

    shade = np.clip(0.28 + 0.72 * ao, 0.16, 1.0) * np.clip(1.0 + 0.16 * curv, 0.78, 1.15)
    rgb *= shade[:, :, None]

    m = mat == JM_JADE_GLOW
    rgb[m] = np.array([0.14, 0.96, 0.82], dtype=np.float32)
    height[m] = 0.82
    glow[m] = np.uint32(1)
    return rgb, height, glow


# ===========================================================================
# 3. LEVEL 4 (LANDING) — `permafrost_leviathan.smdl`
# ===========================================================================
PM_FOSSIL_BONE = 0
PM_IVORY_TUSK = 1
PM_SNOW = 2
PM_DARK_SOCKET = 3


def build_permafrost_leviathan() -> bpy.types.Object:
    reset_scene()
    mb, mb_obj = new_metaball("LeviathanSkull", resolution=0.032)

    # Colossal Prehistoric Leviathan Cranium, Crest, Zygomatic Arches & Snout (`{0, 2.0..4.1, -0.8..+0.7}`)
    add_meta_ellipsoid(mb, (0.0, 3.05, -0.38), (1.05, 1.08, 0.82), stiffness=2.0)
    add_meta_capsule(mb, (0.0, 2.20, 0.12), (0.0, 3.25, -0.25), 0.58, stiffness=2.0)
    add_meta_capsule(mb, (0.0, 1.85, 0.38), (0.0, 2.55, 0.18), 0.44, stiffness=2.0)
    for s in (-1.0, 1.0):
        # Massive flared prehistoric orbital crests & cheekbones
        add_meta_ellipsoid(mb, (s * 0.84, 2.72, -0.14), (0.54, 0.62, 0.48), stiffness=2.0)
        add_meta_curve(mb, [(s * 0.36, 2.92, 0.38), (s * 0.96, 3.42, 0.52), (s * 1.46, 2.86, 0.06)], 0.16, 0.10, segs=7)
        add_meta_curve(mb, [(s * 0.48, 2.46, 0.38), (s * 0.94, 2.18, 0.46), (s * 1.30, 2.64, 0.16)], 0.12, 0.08, segs=7)
        add_meta_curve(mb, [(s * 0.88, 2.18, 0.04), (s * 0.78, 1.38, 0.58), (s * 0.42, 1.28, 0.58)], 0.26, 0.18, segs=6)
        # Fused maxillary tusk alveolus socket sheath so the colossal sabre-tusks emerge seamlessly from the skull!
        add_meta_curve(mb, [(s * 0.46, 2.18, 0.12), (s * 0.56, 1.78, 0.50), (s * 0.78, 1.24, 0.76)], 0.30, 0.25, segs=6)
        # Negative carves: cavernous dark eye sockets & nasal chasm
        add_meta_ellipsoid(mb, (s * 0.86, 2.72, 0.28), (0.34, 0.30, 0.26), stiffness=2.3, negative=True)
    add_meta_ellipsoid(mb, (0.0, 2.08, 0.52), (0.24, 0.46, 0.28), stiffness=2.4, negative=True)

    def sculpt_fossil(coords: np.ndarray, _n: np.ndarray) -> np.ndarray:
        x, y, z = coords[:, 0], coords[:, 1], coords[:, 2]
        cracks = 0.014 * (ridged3_np(x * 2.4, y * 2.4, z * 2.4, 3) - 0.42)
        strata = 0.008 * np.sin(y * 19.0 + fbm3_np(x * 3.0, y * 3.0, z * 3.0, 3) * 3.0)
        return (cracks + strata).astype(np.float32)

    skull_obj = remesh_metaball(mb, mb_obj, voxel_size=0.026, target_faces=9500, sculpt_fn=sculpt_fossil)

    bm = bmesh.new()
    bm.from_mesh(skull_obj.data)
    mat_layer = bm.faces.layers.int.new("mat_id")
    for f in bm.faces:
        f[mat_layer] = PM_FOSSIL_BONE

    # 4 pairs of titanic fossilized ribs + 2 colossal sweeping 2.6-metre sabre tusks + serrated fangs
    for s in (-1.0, 1.0):
        for i in range(4):
            dx = 0.88 + i * 0.56
            sweep_tube(
                bm, mat_layer,
                [
                    (s * dx, 3.22 - i * 0.32, -0.72),
                    (s * (dx + 1.15), 3.16 - i * 0.18, -0.44),
                    (s * (dx + 1.52), 1.95 - i * 0.12, -0.22),
                    (s * (dx + 1.06), 0.18, -0.06),
                ],
                0.155, 0.042, PM_FOSSIL_BONE, steps=18, sides=10, flatten=0.62, ridge_sharpness=0.4,
            )
        # Colossal curved Leviathan sabre tusks rooted deeply inside the maxillary sheaths!
        sweep_tube(
            bm, mat_layer,
            [
                (s * 0.48, 2.02, 0.22),
                (s * 0.62, 1.54, 0.62),
                (s * 1.18, 0.62, 1.04),
                (s * 2.04, 0.90, 1.18),
                (s * 2.78, 1.62, 1.24),
                (s * 2.66, 2.56, 1.18),
            ],
            0.215, 0.014, PM_IVORY_TUSK, steps=28, sides=12, ridge_sharpness=0.35,
        )
        # Jagged predator teeth along upper jaw
        for k in range(4):
            tx = s * (0.22 + k * 0.13)
            tz = 0.58 - k * 0.04
            sweep_tube(bm, mat_layer, [(tx, 1.48, tz), (tx * 1.03, 1.16 - 0.05 * (k % 2), tz + 0.03)], 0.052, 0.005, PM_IVORY_TUSK, steps=6, sides=8)

    # Wind-carved snowdrifts banking along the glacier floor (`x: -4.5..+4.5`)
    for i in range(-9, 10):
        sx = i * 0.48
        sh = 0.22 + 0.18 * (0.5 + 0.5 * math.sin(i * 4.7))
        add_ellipsoid_mesh(bm, mat_layer, (sx, -0.06, 1.05 + 0.08 * math.cos(i * 2.1)), (0.78, sh, 0.56), PM_SNOW, segments=14, rings=8)

    return finalize_bmesh_to_object(bm, "permafrost_leviathan")


def shade_permafrost(pos: np.ndarray, norm: np.ndarray, ao: np.ndarray, curv: np.ndarray, mat: np.ndarray):
    px, py, pz = pos[:, :, 0], pos[:, :, 1], pos[:, :, 2]
    ny = norm[:, :, 1]
    h, w = mat.shape
    rgb = np.zeros((h, w, 3), dtype=np.float32)
    height = np.full((h, w), 0.5, dtype=np.float32)
    glow = np.zeros((h, w), dtype=np.uint32)

    fbm = fbm3_np(px * 2.2, py * 2.2, pz * 2.2, 4)
    fine = fbm3_np(px * 14.0, py * 14.0, pz * 14.0, 3)

    m = mat == PM_FOSSIL_BONE
    c_bone = mix_col(np.array([0.34, 0.31, 0.25]), np.array([0.78, 0.74, 0.62]), 0.35 + 0.45 * smoothstep_np(-0.05, 0.5, curv) + 0.2 * fbm)
    # Smooth 3D spatial darkening inside the cavernous eye orbits & piriform nasal chasm (zero jagged polygon edges!)
    eye_d = np.sqrt(((np.abs(px) - 0.85) / 0.32) ** 2 + ((py - 2.72) / 0.28) ** 2 + ((pz - 0.20) / 0.28) ** 2)
    nose_d = np.sqrt((px / 0.22) ** 2 + ((py - 2.08) / 0.42) ** 2 + ((pz - 0.42) / 0.26) ** 2)
    socket_dark = np.maximum(smoothstep_np(1.15, 0.65, eye_d), smoothstep_np(1.15, 0.65, nose_d))
    c_bone = mix_col(c_bone, np.array([0.035, 0.048, 0.072]), socket_dark * 0.92)
    # Frost & snow cap settled smoothly on upward-facing skull & rib ridges!
    frost = smoothstep_np(0.32, 0.76, ny + 0.18 * fbm) * (1.0 - socket_dark)
    c_bone = mix_col(c_bone, np.array([0.88, 0.93, 0.98]), frost * (0.55 + 0.35 * smoothstep_np(3.2, 3.8, py)))
    rgb[m] = c_bone[m]
    height[m] = (0.46 + 0.32 * fine + 0.15 * fbm)[m]

    m = mat == PM_IVORY_TUSK
    flutes = 0.5 + 0.5 * np.sin((px * 28.0 + py * 28.0))
    rgb[m] = mix_col(np.array([0.46, 0.44, 0.38]), np.array([0.88, 0.87, 0.80]), 0.45 + 0.4 * smoothstep_np(0.0, 0.5, curv) + 0.15 * flutes)[m]
    height[m] = (0.55 + 0.25 * flutes)[m]

    m = mat == PM_SNOW
    rgb[m] = mix_col(np.array([0.62, 0.74, 0.90]), np.array([0.94, 0.96, 0.99]), 0.5 + 0.5 * fbm)[m]
    height[m] = (0.52 + 0.28 * fine)[m]

    m = mat == PM_DARK_SOCKET
    rgb[m] = mix_col(np.array([0.04, 0.05, 0.07]), np.array([0.14, 0.16, 0.20]), fbm)[m]
    height[m] = (0.35 + 0.20 * fine)[m]

    shade = np.clip(0.28 + 0.72 * ao, 0.15, 1.0) * np.clip(1.0 + 0.16 * curv, 0.78, 1.15)
    rgb *= shade[:, :, None]
    return rgb, height, glow


# ===========================================================================
# 4. LEVEL 5 (AIRLOCK) — `adrift_astronaut.smdl`
# ===========================================================================
AS_SUIT_WHITE = 0
AS_DARK_SEAL = 1
AS_METAL_PACK = 2
AS_CRIMSON_TRIM = 3
AS_VISOR_DARK = 4
AS_ARC_GLOW = 5
AS_JADE_GLOW = 6
AS_AMBER_GLOW = 7


def build_adrift_astronaut() -> bpy.types.Object:
    """Authored in `a = f.at({-.87f, 2.5f, .05f})` local coordinates (`scenery::drift`)."""
    reset_scene()
    mb, mb_obj = new_metaball("AstronautSuit", resolution=0.016)

    # Pressurized EVA torso & pelvis tilted in weightless rigor-mortis: (-0.15, 0.38, 0) -> (0.43, -0.36, 0)
    add_meta_capsule(mb, (-0.18, 0.40, 0.0), (0.42, -0.35, 0.0), 0.29, stiffness=2.0)
    add_meta_ellipsoid(mb, (0.05, 0.12, 0.02), (0.32, 0.30, 0.26), rot_euler=(0.0, 0.0, -0.68), stiffness=2.0)

    # 4 weightless limbs (with realistic wrinkled pressure-suit volume!)
    limbs = [
        # Left (lower-left reaching) arm
        ([(-0.26, 0.08, 0.02), (-0.85, -0.19, 0.19), (-1.18, 0.24, 0.32)], 0.135, 0.105),
        # Right (upper-right floating) arm
        ([(0.20, 0.38, 0.0), (0.74, 0.76, -0.02), (0.95, 1.22, -0.23)], 0.135, 0.105),
        # Front-bent leg
        ([(0.26, -0.40, 0.04), (0.65, -1.01, 0.35), (1.34, -1.13, 0.25)], 0.158, 0.128),
        # Rear-extended leg
        ([(0.52, -0.24, -0.02), (1.23, -0.45, -0.15), (1.95, -0.38, -0.39)], 0.158, 0.128),
    ]
    for pts, r0, r1 in limbs:
        add_meta_curve(mb, pts, r0, r1, segs=10)

    def sculpt_eva(coords: np.ndarray, _n: np.ndarray) -> np.ndarray:
        x, y, z = coords[:, 0], coords[:, 1], coords[:, 2]
        bellows = 0.007 * np.sin((x * 26.0 + y * 26.0) + np.sin(z * 16.0) * 1.8)
        cloth = 0.004 * (fbm3_np(x * 9.0, y * 9.0, z * 9.0, 3) - 0.5)
        return (bellows + cloth).astype(np.float32)

    eva_obj = remesh_metaball(mb, mb_obj, voxel_size=0.013, target_faces=9500, sculpt_fn=sculpt_eva)

    bm = bmesh.new()
    bm.from_mesh(eva_obj.data)
    mat_layer = bm.faces.layers.int.new("mat_id")
    for f in bm.faces:
        f[mat_layer] = AS_SUIT_WHITE

    # Neck disconnect ring, spherical EVA bubble helmet (`(-0.42, 0.70, 0)`), dark gold/obsidian visor & electrical crack!
    add_lathe(
        bm, mat_layer, (-0.23, 0.49, 0.0), (-0.62, 0.78, 0.0),
        [(0.0, 0.28), (0.14, 0.31), (0.18, 0.28)],
        AS_METAL_PACK, sides=26,
    )
    add_ellipsoid_mesh(bm, mat_layer, (-0.42, 0.71, 0.0), (0.40, 0.395, 0.395), AS_SUIT_WHITE, segments=28, rings=18)
    add_ellipsoid_mesh(bm, mat_layer, (-0.44, 0.72, 0.18), (0.35, 0.295, 0.285), AS_VISOR_DARK, rot_euler=(-0.15, -0.18, 0.45), segments=26, rings=16)
    # Jagged glowing electrical arc crack across ruptured visor + side Amber beacon
    sweep_tube(
        bm, mat_layer,
        [(-0.68, 0.83, 0.34), (-0.56, 0.96, 0.45), (-0.42, 0.92, 0.37), (-0.34, 0.80, 0.40)],
        0.022, 0.008, AS_ARC_GLOW, steps=10, sides=7,
    )
    add_lathe(bm, mat_layer, (-0.76, 0.69, 0.0), (-1.0, 0.0, 0.0), [(0.0, 0.095), (0.065, 0.090), (0.07, 0.0)], AS_METAL_PACK, sides=16)
    add_ellipsoid_mesh(bm, mat_layer, (-0.83, 0.69, 0.0), (0.015, 0.068, 0.068), AS_AMBER_GLOW, segments=12, rings=8)

    # PLSS Life-Support Backpack + Chest Display Console + Oxygen Hose + Crimson Mission Stripes
    add_box_beveled(bm, mat_layer, (0.12, -0.03, -0.33), (0.52, 0.98, 0.26), AS_METAL_PACK, rot_euler=(0.0, 0.0, -0.68), bevel=0.035)
    add_box_beveled(bm, mat_layer, (0.14, 0.095, 0.32), (0.38, 0.24, 0.11), AS_METAL_PACK, rot_euler=(0.0, 0.0, -0.68), bevel=0.015)
    add_box_beveled(bm, mat_layer, (0.16, 0.12, 0.38), (0.26, 0.048, 0.018), AS_JADE_GLOW, rot_euler=(0.0, 0.0, -0.68), bevel=0.003)
    for k in (-1, 1):
        add_box_beveled(bm, mat_layer, (0.11 + k * 0.08, 0.04 - k * 0.05, 0.38), (0.055, 0.038, 0.018), AS_AMBER_GLOW, rot_euler=(0.0, 0.0, -0.68), bevel=0.003)

    sweep_tube(
        bm, mat_layer,
        [(-0.76, 0.66, 0.02), (-0.82, 0.12, 0.32), (-0.36, -0.22, 0.32), (-0.04, -0.12, 0.26)],
        0.042, 0.036, AS_DARK_SEAL, steps=20, sides=10, corrugation_amp=0.15, corrugation_freq=18.0,
    )
    add_lathe(bm, mat_layer, (0.30, -0.22, 0.0), (0.62, -0.78, 0.0), [(0.0, 0.31), (0.11, 0.31)], AS_CRIMSON_TRIM, sides=24)

    # Articulated 5-fingered EVA gloves & 2 heavy lunar/orbital boots + severed safety tether
    hands = [
        (Vector((-1.18, 0.24, 0.32)), Vector((-1.33, 0.34, 0.45)), -1.0),
        (Vector((0.95, 1.22, -0.23)), Vector((1.13, 1.34, -0.27)), 1.0),
    ]
    for wr, palm, s in hands:
        d = (palm - wr).normalized()
        add_lathe(bm, mat_layer, tuple(wr - d * 0.04), tuple(d), [(0.0, 0.112), (0.08, 0.112)], AS_CRIMSON_TRIM, sides=16)
        add_ellipsoid_mesh(bm, mat_layer, tuple(palm), (0.095, 0.085, 0.072), AS_DARK_SEAL, segments=14, rings=10)
        up_v = Vector((0.0, 1.0, 0.0))
        side_v = d.cross(up_v).normalized()
        for idx, sp in enumerate((-0.048, -0.016, 0.016, 0.048)):
            fb = palm + d * 0.05 + side_v * sp
            ft = fb + d * 0.11 + Vector((0.0, 0.03 * s, 0.04))
            sweep_tube(bm, mat_layer, [tuple(fb), tuple((fb + ft) * 0.5 + Vector((0, 0, 0.015))), tuple(ft)], 0.022, 0.014, AS_DARK_SEAL, steps=6, sides=7)
        tb = palm + side_v * (-0.055 * s)
        sweep_tube(bm, mat_layer, [tuple(tb), tuple(tb + d * 0.08 + Vector((0, 0.03, 0.03)))], 0.024, 0.015, AS_DARK_SEAL, steps=5, sides=7)

    boots = [
        (Vector((1.34, -1.13, 0.25)), Vector((1.48, -0.90, 0.44))),
        (Vector((1.95, -0.38, -0.39)), Vector((2.04, -0.14, -0.30))),
    ]
    for ank, toe in boots:
        sweep_tube(bm, mat_layer, [tuple(ank), tuple(toe)], 0.125, 0.105, AS_DARK_SEAL, steps=8, sides=14, corrugation_amp=0.08, corrugation_freq=4.0)
        add_ellipsoid_mesh(bm, mat_layer, tuple(toe), (0.10, 0.11, 0.13), AS_METAL_PACK, segments=14, rings=10)

    # Trailing severed braided umbilical tether floating in vacuum
    sweep_tube(
        bm, mat_layer,
        [(0.12, -0.30, -0.22), (-0.75, -1.18, 0.05), (-1.58, -1.62, 0.24), (-2.15, -0.97, 0.37)],
        0.038, 0.034, AS_SUIT_WHITE, steps=26, sides=10, corrugation_amp=0.10, corrugation_freq=24.0,
    )

    return finalize_bmesh_to_object(bm, "adrift_astronaut")


def shade_adrift(pos: np.ndarray, _norm: np.ndarray, ao: np.ndarray, curv: np.ndarray, mat: np.ndarray):
    px, py, pz = pos[:, :, 0], pos[:, :, 1], pos[:, :, 2]
    h, w = mat.shape
    rgb = np.zeros((h, w, 3), dtype=np.float32)
    height = np.full((h, w), 0.5, dtype=np.float32)
    glow = np.zeros((h, w), dtype=np.uint32)

    fbm = fbm3_np(px * 4.5, py * 4.5, pz * 4.5, 4)
    fine = fbm3_np(px * 26.0, py * 26.0, pz * 26.0, 3)

    m = mat == AS_SUIT_WHITE
    rgb[m] = mix_col(np.array([0.42, 0.45, 0.46]), np.array([0.84, 0.86, 0.84]), 0.45 + 0.35 * smoothstep_np(-0.1, 0.45, curv) + 0.2 * fbm)[m]
    height[m] = (0.48 + 0.28 * fine)[m]

    m = mat == AS_DARK_SEAL
    rgb[m] = mix_col(np.array([0.03, 0.035, 0.04]), np.array([0.14, 0.15, 0.16]), 0.3 + 0.5 * smoothstep_np(0.0, 0.5, curv) + 0.2 * fine)[m]
    height[m] = (0.46 + 0.30 * fine)[m]

    m = mat == AS_METAL_PACK
    rgb[m] = mix_col(np.array([0.10, 0.13, 0.14]), np.array([0.38, 0.42, 0.44]), 0.35 + 0.45 * smoothstep_np(0.0, 0.55, curv) + 0.2 * fbm)[m]
    height[m] = (0.52 + 0.24 * fine)[m]

    m = mat == AS_CRIMSON_TRIM
    rgb[m] = mix_col(np.array([0.22, 0.025, 0.02]), np.array([0.56, 0.07, 0.05]), 0.4 + 0.4 * fbm)[m]
    height[m] = (0.52 + 0.20 * fine)[m]

    m = mat == AS_VISOR_DARK
    # Ghostly skull silhouette dimly visible inside cracked gold-obsidian visor!
    skull_hint = smoothstep_np(0.22, 0.05, np.hypot(px + 0.44, py - 0.72)) * (1.0 - 0.7 * smoothstep_np(0.05, 0.01, np.hypot(np.abs(px + 0.44) - 0.06, py - 0.74)))
    c_vis = mix_col(np.array([0.025, 0.032, 0.042]), np.array([0.26, 0.20, 0.11]), 0.25 * fbm + 0.45 * skull_hint)
    rgb[m] = c_vis[m]
    height[m] = (0.60 + 0.10 * fine)[m]

    shade = np.clip(0.28 + 0.72 * ao, 0.15, 1.0) * np.clip(1.0 + 0.16 * curv, 0.78, 1.15)
    rgb *= shade[:, :, None]

    m = mat == AS_ARC_GLOW
    rgb[m] = np.array([0.45, 0.82, 1.0], dtype=np.float32)
    height[m] = 0.85
    glow[m] = np.uint32(1)

    m = mat == AS_JADE_GLOW
    rgb[m] = np.array([0.12, 0.96, 0.82], dtype=np.float32)
    height[m] = 0.82
    glow[m] = np.uint32(1)

    m = mat == AS_AMBER_GLOW
    rgb[m] = np.array([1.0, 0.48, 0.10], dtype=np.float32)
    height[m] = 0.82
    glow[m] = np.uint32(1)
    return rgb, height, glow


def main() -> None:
    argv = sys.argv[sys.argv.index("--") + 1 :] if "--" in sys.argv else []
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", type=pathlib.Path, required=True)
    args = parser.parse_args(argv)

    ladle = build_foundry_ladle()
    export_smdl_object(ladle, args.output / "foundry_ladle.smdl", tex_size=384, shader_fn=shade_foundry, max_ao_dist=0.75)

    anubis = build_judgment_anubis()
    export_smdl_object(anubis, args.output / "judgment_anubis.smdl", tex_size=512, shader_fn=shade_judgment, max_ao_dist=0.80)

    beam = build_judgment_beam()
    export_smdl_object(beam, args.output / "judgment_beam.smdl", tex_size=256, shader_fn=shade_judgment, max_ao_dist=0.45)

    j_heart = build_judgment_pan_and_item(heart_side=True)
    export_smdl_object(j_heart, args.output / "judgment_heart.smdl", tex_size=320, shader_fn=shade_judgment, max_ao_dist=0.45)

    j_feather = build_judgment_pan_and_item(heart_side=False)
    export_smdl_object(j_feather, args.output / "judgment_feather.smdl", tex_size=320, shader_fn=shade_judgment, max_ao_dist=0.45)

    levi = build_permafrost_leviathan()
    export_smdl_object(levi, args.output / "permafrost_leviathan.smdl", tex_size=512, shader_fn=shade_permafrost, max_ao_dist=1.10)

    astro = build_adrift_astronaut()
    export_smdl_object(astro, args.output / "adrift_astronaut.smdl", tex_size=512, shader_fn=shade_adrift, max_ao_dist=0.60)


if __name__ == "__main__":
    main()
