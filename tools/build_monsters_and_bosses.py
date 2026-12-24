"""Sculpt, rig, UV-bake, and export the 8 beasts, flyers, swimmers, and colossal bosses (`.mdl` `SMD2`) in Blender 5.3+.

Uses high-detail anatomical curve/muscle sculpting + Catmull-Clark `SUBSURF` polygonal fins/wings/carapaces
(zero box/sphere primitives) and full collapsed floor death animations.
"""

from __future__ import annotations

import argparse
import math
import pathlib
import sys

import bmesh
import bpy
import numpy as np
from mathutils import Vector

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import smdl_baker as sb
from build_breach_specimens import to_engine_coords
from build_humanoids import (
    BONE_TAG_AUTO,
    MAT_ARMOR_PRI,
    MAT_ARMOR_SEC,
    MAT_BONE_HORN,
    MAT_BRASS_GOLD,
    MAT_CHROME_BLADE,
    MAT_CLOTH_UND,
    MAT_FLESH,
    MAT_GLOW_EYE,
    SharpBipedRig,
    add_subsurf_quad_patch,
    export_rigged_character,
    finalize_character,
    make_character_shader,
)
from build_weapons_and_items import add_cylinder, add_ellipsoid


def which_clip(f: int, clips: dict[str, tuple[int, int]]) -> tuple[str, int, int]:
    for cname, (first, count) in clips.items():
        if first <= f < first + count:
            return cname, f - first, count
    return "stand", 0, 1


def _init_bm_from_obj(obj: bpy.types.Object, default_mat: int) -> tuple[bmesh.types.BMesh, object, object]:
    bm = bmesh.new()
    bm.from_mesh(obj.data)
    ml = bm.faces.layers.int.new("mat_id")
    bl = bm.verts.layers.int.new("bone_tag")
    for v in bm.verts:
        v[bl] = BONE_TAG_AUTO
    for f in bm.faces:
        f[ml] = default_mat
    return bm, ml, bl


def _ensure_auto_tags(bm: bmesh.types.BMesh, bl) -> None:
    for v in bm.verts:
        v[bl] = BONE_TAG_AUTO


# ---------------------------------------------------------------------------
# 1. BIOMECHANICAL CYBER-MASTIFF WAR-HOUND (`dog.mdl`, 86 frames)
# Clips: attack={0,8}, death={8,9}, pain={26,6}, run={48,12}, stand={69,9}, walk={78,8}
# ---------------------------------------------------------------------------
def build_dog(out_dir: pathlib.Path) -> None:
    sb.reset_scene()
    mb, mb_obj = sb.new_metaball("DogMeta", resolution=0.012)

    # Deep anatomical ribcage, tucked greyhound/mastiff waist, muscular scapulae & haunches, predatory skull & jaws
    sb.add_meta_ellipsoid(mb, (0.0, 0.56, 0.16), (0.155, 0.185, 0.25), stiffness=2.0)
    for k in range(5):
        rz = 0.24 - k * 0.068
        for s in (-1.0, 1.0):
            sb.add_meta_curve(mb, [(0.0, 0.70, rz), (s * 0.155, 0.56, rz + 0.01), (s * 0.05, 0.41, rz + 0.02)], 0.020, 0.014, segs=5)
    sb.add_meta_capsule(mb, (0.0, 0.57, 0.08), (0.0, 0.56, -0.34), 0.115, stiffness=2.0)
    sb.add_meta_ellipsoid(mb, (0.0, 0.57, -0.38), (0.135, 0.148, 0.175), stiffness=2.0)
    sb.add_meta_capsule(mb, (0.0, 0.62, 0.26), (0.0, 0.74, 0.45), 0.102, stiffness=2.0)
    sb.add_meta_ellipsoid(mb, (0.0, 0.77, 0.52), (0.108, 0.105, 0.145), stiffness=2.0)
    sb.add_meta_capsule(mb, (0.0, 0.76, 0.56), (0.0, 0.73, 0.75), 0.064, stiffness=2.1)
    sb.add_meta_capsule(mb, (0.0, 0.67, 0.52), (0.0, 0.65, 0.71), 0.048, stiffness=2.1)
    sb.add_meta_ellipsoid(mb, (0.0, 0.70, 0.68), (0.048, 0.036, 0.085), stiffness=2.4, negative=True)
    sb.add_meta_curve(mb, [(0.0, 0.59, -0.48), (0.0, 0.63, -0.72), (0.0, 0.71, -0.88)], 0.038, 0.012, segs=10)

    for s in (-1.0, 1.0):
        # Scapula + upper foreleg + lower foreleg + paw
        sb.add_meta_ellipsoid(mb, (s * 0.145, 0.60, 0.20), (0.055, 0.11, 0.085), stiffness=2.05)
        sb.add_meta_capsule(mb, (s * 0.14, 0.54, 0.20), (s * 0.145, 0.28, 0.17), 0.062, stiffness=2.0)
        sb.add_meta_capsule(mb, (s * 0.145, 0.28, 0.17), (s * 0.145, 0.05, 0.23), 0.045, stiffness=2.0)
        sb.add_meta_ellipsoid(mb, (s * 0.145, 0.038, 0.265), (0.046, 0.032, 0.062), stiffness=2.1)
        # Muscular thigh + hock + hind paw
        sb.add_meta_ellipsoid(mb, (s * 0.145, 0.54, -0.36), (0.062, 0.125, 0.105), stiffness=2.05)
        sb.add_meta_capsule(mb, (s * 0.14, 0.54, -0.37), (s * 0.155, 0.27, -0.45), 0.066, stiffness=2.0)
        sb.add_meta_capsule(mb, (s * 0.155, 0.27, -0.45), (s * 0.148, 0.05, -0.37), 0.044, stiffness=2.0)
        sb.add_meta_ellipsoid(mb, (s * 0.148, 0.038, -0.335), (0.045, 0.032, 0.060), stiffness=2.1)

    obj = sb.remesh_metaball(
        mb, mb_obj, voxel_size=0.0115, target_faces=2300,
        sculpt_fn=lambda c, _n: (0.0035 * (sb.ridged3_np(c[:, 0] * 15.0, c[:, 1] * 15.0, c[:, 2] * 15.0) - 0.35)).astype(np.float32),
    )
    bm, ml, bl = _init_bm_from_obj(obj, MAT_FLESH)

    # Contoured Catmull-Clark SUBSURF dorsal armour carapace (replaces the old rectangular spine boxes!)
    cara_grid = []
    for pz, hw, py in ((0.34, 0.105, 0.72), (0.18, 0.135, 0.745), (-0.04, 0.118, 0.715), (-0.28, 0.102, 0.695)):
        cara_grid.append([
            (-hw, py - 0.065, pz), (-hw * 0.55, py - 0.01, pz), (0.0, py + 0.022, pz),
            (hw * 0.55, py - 0.01, pz), (hw, py - 0.065, pz),
        ])
    add_subsurf_quad_patch(bm, ml, bl, cara_grid, MAT_ARMOR_PRI, inner_mat=MAT_ARMOR_SEC, thickness=0.012, subdiv_levels=2)

    # Swept dorsal spine blades, armored neck collar, cybernetic optic graft & curved fangs/claws
    for k in range(5):
        pz = 0.28 - k * 0.125
        sb.sweep_tube(bm, ml, [(0.0, 0.73 - k * 0.008, pz), (0.0, 0.80 - k * 0.010, pz - 0.06)], 0.020, 0.003, MAT_CHROME_BLADE, steps=5, sides=6, flatten=0.38)
    add_cylinder(bm, ml, (0.0, 0.67, 0.33), (0.0, 0.73, 0.41), 0.128, 0.122, MAT_ARMOR_SEC, sides=16)
    for s in (-1.0, 1.0):
        sb.sweep_tube(bm, ml, [(s * 0.065, 0.85, 0.48), (s * 0.105, 0.94, 0.43)], 0.024, 0.004, MAT_ARMOR_PRI, steps=5, sides=7)
        for k in range(4):
            fz = 0.73 - k * 0.042
            sb.sweep_tube(bm, ml, [(s * 0.042, 0.73, fz), (s * 0.038, 0.675, fz + 0.006)], 0.009, 0.002, MAT_CHROME_BLADE, steps=4, sides=6)
            sb.sweep_tube(bm, ml, [(s * 0.036, 0.655, fz - 0.01), (s * 0.034, 0.698, fz - 0.005)], 0.008, 0.002, MAT_CHROME_BLADE, steps=4, sides=6)
    add_ellipsoid(bm, ml, (0.064, 0.80, 0.60), (0.024, 0.020, 0.024), MAT_GLOW_EYE, segments=10, rings=8)
    add_ellipsoid(bm, ml, (-0.060, 0.80, 0.60), (0.017, 0.014, 0.017), MAT_GLOW_EYE, segments=8, rings=6)
    _ensure_auto_tags(bm, bl)

    obj, vtags = finalize_character(obj, bm, target_tris=2900)
    shader = make_character_shader(
        pri_lo=(0.10, 0.11, 0.12), pri_hi=(0.38, 0.41, 0.45),
        cloth_lo=(0.08, 0.06, 0.05), cloth_hi=(0.22, 0.16, 0.12),
        flesh_lo=(0.14, 0.065, 0.048), flesh_hi=(0.38, 0.21, 0.15),
        glow_col=(0.98, 0.14, 0.08),
    )
    clips = {"attack": (0, 8), "death": (8, 9), "pain": (26, 6), "run": (48, 12), "stand": (69, 9), "walk": (78, 8)}

    def make_anim(rp: np.ndarray):
        rig = SharpBipedRig(rp, vtags)
        rig.add_bone("body", None, (0.0, 0.56, -0.10), (0.0, 0.58, 0.22), 0.26, gain=1.15)
        rig.add_bone("head", "body", (0.0, 0.67, 0.34), (0.0, 0.77, 0.76), 0.22, gain=1.45)
        rig.add_bone("jaw", "head", (0.0, 0.67, 0.52), (0.0, 0.65, 0.72), 0.08, gain=2.2)
        rig.add_bone("tail", "body", (0.0, 0.59, -0.46), (0.0, 0.71, -0.88), 0.16, gain=1.5)
        for tag, s, s_i in (("L", 1.0, 1), ("R", -1.0, -1)):
            rig.add_bone(f"fleg_{tag}", "body", (s * 0.14, 0.54, 0.20), (s * 0.145, 0.28, 0.17), 0.14, gain=1.5, side=s_i)
            rig.add_bone(f"fpaw_{tag}", f"fleg_{tag}", (s * 0.145, 0.28, 0.17), (s * 0.145, 0.02, 0.26), 0.13, gain=1.65, side=s_i)
            rig.add_bone(f"hleg_{tag}", "body", (s * 0.14, 0.54, -0.37), (s * 0.155, 0.27, -0.45), 0.15, gain=1.5, side=s_i)
            rig.add_bone(f"hpaw_{tag}", f"hleg_{tag}", (s * 0.155, 0.27, -0.45), (s * 0.148, 0.02, -0.34), 0.13, gain=1.65, side=s_i)
        rig.finalize_weights()

        def deform(f: int, pos: np.ndarray, nrm: np.ndarray):
            cname, k, cnt = which_clip(f, clips)
            rot: dict[str, tuple[float, float, float]] = {}
            trn: dict[str, tuple[float, float, float]] = {}
            if cname == "stand":
                ph = (k / cnt) * math.tau
                b = math.sin(ph)
                trn["body"] = (0.0, 0.014 * b, 0.0)
                rot["head"] = (0.05 * b, 0.12 * math.sin(ph + 0.5), 0.0)
                rot["jaw"] = (0.12 * (0.5 + 0.5 * b), 0.0, 0.0)
                rot["tail"] = (0.10 * b, 0.24 * math.cos(ph), 0.0)
            elif cname == "walk":
                ph = (k / cnt) * math.tau
                s, c = math.sin(ph), math.cos(ph)
                trn["body"] = (0.0, 0.02 * abs(c), 0.0)
                rot["fleg_L"] = (-0.42 * s, 0.0, 0.0)
                rot["fpaw_L"] = (max(0.0, 0.36 * c), 0.0, 0.0)
                rot["hleg_R"] = (-0.42 * s, 0.0, 0.0)
                rot["fleg_R"] = (0.42 * s, 0.0, 0.0)
                rot["fpaw_R"] = (max(0.0, -0.36 * c), 0.0, 0.0)
                rot["hleg_L"] = (0.42 * s, 0.0, 0.0)
                rot["tail"] = (0.0, 0.24 * s, 0.0)
            elif cname == "run":
                ph = (k / cnt) * math.tau
                s, c = math.sin(ph), math.cos(ph)
                trn["body"] = (0.0, 0.08 * max(0.0, s), 0.0)
                rot["body"] = (-0.18 * c, 0.0, 0.0)
                rot["head"] = (0.15 * c, 0.0, 0.0)
                rot["fleg_L"] = (-0.72 * s, 0.0, 0.0)
                rot["fleg_R"] = (-0.72 * math.sin(ph + 0.35), 0.0, 0.0)
                rot["hleg_L"] = (0.76 * s, 0.0, 0.0)
                rot["hleg_R"] = (0.76 * math.sin(ph + 0.35), 0.0, 0.0)
                rot["tail"] = (-0.25, 0.20 * s, 0.0)
            elif cname == "attack":
                u = k / max(1, cnt - 1)
                p = math.sin(min(1.0, u * 1.25) * math.pi)
                trn["body"] = (0.0, 0.14 * p, 0.24 * p)
                rot["body"] = (-0.24 * p, 0.0, 0.0)
                rot["head"] = (-0.18 * p, 0.0, 0.0)
                rot["jaw"] = (0.54 * math.sin(min(1.0, u * 1.8) * math.pi), 0.0, 0.0)
                rot["fleg_L"] = (-0.65 * p, 0.0, 0.0)
                rot["fleg_R"] = (-0.65 * p, 0.0, 0.0)
                rot["hleg_L"] = (0.55 * p, 0.0, 0.0)
                rot["hleg_R"] = (0.55 * p, 0.0, 0.0)
            elif cname == "pain":
                u = math.sin(((k + 1) / (cnt + 1)) * math.pi)
                rot["body"] = (0.22 * u, 0.16 * u, 0.12 * u)
                rot["head"] = (-0.38 * u, 0.25 * u, 0.0)
            elif cname == "death":
                # Buckles legs & collapses flat onto right flank with curled paws and limp head/tail!
                u = k / max(1, cnt - 1)
                us = u * u * (3.0 - 2.0 * u)
                trn["body"] = (0.0, -0.42 * us, 0.0)
                rot["body"] = (0.14 * us, 0.12 * us, 1.54 * us)
                rot["head"] = (0.22 * us, -0.24 * us, 0.12 * us)
                rot["jaw"] = (0.28 * us, 0.0, 0.0)
                rot["tail"] = (0.35 * us, -0.25 * us, 0.0)
                rot["fleg_L"] = (-0.52 * us, 0.0, 0.12 * us)
                rot["fpaw_L"] = (0.78 * us, 0.0, 0.0)
                rot["fleg_R"] = (-0.24 * us, 0.0, -0.10 * us)
                rot["fpaw_R"] = (0.48 * us, 0.0, 0.0)
                rot["hleg_L"] = (0.48 * us, 0.0, 0.14 * us)
                rot["hpaw_L"] = (-0.65 * us, 0.0, 0.0)
                rot["hleg_R"] = (0.18 * us, 0.0, -0.08 * us)
                rot["hpaw_R"] = (-0.42 * us, 0.0, 0.0)
            out_p, out_n = rig.evaluate(pos, nrm, rot, trn, ground_clamp=True)
            if cname == "death" and k == cnt - 1:
                print(f"[DEATH QA] dog.mdl: final corpse max_Y={float(out_p[:, 1].max()):.3f}m")
            return out_p, out_n

        return deform

    export_rigged_character(obj, out_dir / "dog.mdl", shader, 86, make_anim)


# ---------------------------------------------------------------------------
# 2. BIOMECHANICAL RAZOR-CLAW FIEND RAVAGER (`fiend.mdl`, 69 frames)
# Clips: stand={0,13}, walk={13,8}, run={21,6}, pain={39,6}, death={45,9}, attack={54,15}
# ---------------------------------------------------------------------------
def build_fiend(out_dir: pathlib.Path) -> None:
    sb.reset_scene()
    mb, mb_obj = sb.new_metaball("FiendMeta", resolution=0.015)

    # Hunched mutated predatory demon: fused exoskeletal ribcage, negative flank hollows, digitigrade hindlegs, raptorial scythe arms
    sb.add_meta_ellipsoid(mb, (0.0, 0.72, -0.14), (0.185, 0.145, 0.175), stiffness=2.0)
    sb.add_meta_ellipsoid(mb, (0.0, 1.05, 0.14), (0.275, 0.235, 0.235), rot_euler=(0.46, 0.0, 0.0), stiffness=2.0)
    for k in range(6):
        ry = 1.18 - k * 0.065
        rz = 0.22 - k * 0.045
        for s in (-1.0, 1.0):
            sb.add_meta_curve(mb, [(0.0, ry + 0.04, rz - 0.14), (s * (0.26 - k * 0.015), ry, rz), (s * 0.05, ry - 0.05, rz + 0.14)], 0.024, 0.016, segs=5)
    sb.add_meta_ellipsoid(mb, (0.0, 1.24, 0.43), (0.155, 0.145, 0.205), stiffness=2.0)
    sb.add_meta_capsule(mb, (0.0, 1.12, 0.44), (0.0, 1.05, 0.63), 0.088, stiffness=2.1)
    sb.add_meta_ellipsoid(mb, (0.0, 1.16, 0.58), (0.092, 0.068, 0.115), stiffness=2.4, negative=True)
    for s in (-1.0, 1.0):
        # Frowning demonic brow ridge & recessed orbital sockets (no stuck-on ball eyes!)
        sb.add_meta_capsule(mb, (s * 0.04, 1.31, 0.54), (s * 0.125, 1.29, 0.49), 0.026, stiffness=2.15)
        sb.add_meta_ellipsoid(mb, (s * 0.092, 1.26, 0.55), (0.026, 0.022, 0.032), stiffness=2.3, negative=True)
    sb.add_meta_curve(mb, [(0.0, 0.70, -0.26), (0.0, 0.56, -0.64), (0.0, 0.62, -1.06)], 0.10, 0.022, segs=14)

    wrist_pos = {}
    for tag, s in (("L", 1.0), ("R", -1.0)):
        sb.add_meta_capsule(mb, (s * 0.17, 0.70, -0.14), (s * 0.24, 0.42, 0.12), 0.108, stiffness=2.0)
        sb.add_meta_capsule(mb, (s * 0.24, 0.42, 0.12), (s * 0.20, 0.18, -0.18), 0.080, stiffness=2.0)
        sb.add_meta_capsule(mb, (s * 0.20, 0.18, -0.18), (s * 0.21, 0.05, 0.08), 0.066, stiffness=2.1)
        for ts in (-0.038, 0.0, 0.038):
            sb.add_meta_capsule(mb, (s * 0.21 + ts, 0.045, 0.09), (s * 0.21 + ts * 1.15, 0.022, 0.175), 0.022, stiffness=2.1)
        sh = (s * 0.32, 1.12, 0.14)
        el = (s * 0.46, 0.80, 0.04)
        wr = (s * 0.35, 0.68, 0.42)
        sb.add_meta_ellipsoid(mb, sh, (0.115, 0.125, 0.115), stiffness=2.05)
        sb.add_meta_capsule(mb, (s * 0.16, 1.10, 0.14), sh, 0.108, stiffness=2.0)
        sb.add_meta_capsule(mb, sh, el, 0.102, stiffness=2.0)
        sb.add_meta_capsule(mb, el, wr, 0.084, stiffness=2.0)
        # Sculpted 3-knuckle raptorial hand around the scythe claws
        for fs in (-0.056, 0.0, 0.056):
            sb.add_meta_capsule(mb, (wr[0] + fs * 0.7, wr[1], wr[2]), (wr[0] + fs, wr[1] - 0.03, wr[2] + 0.085), 0.030, stiffness=2.1)
        wrist_pos[tag] = wr

    obj = sb.remesh_metaball(
        mb, mb_obj, voxel_size=0.0145, target_faces=2400,
        sculpt_fn=lambda c, _n: (0.0048 * (sb.ridged3_np(c[:, 0] * 12.0, c[:, 1] * 12.0, c[:, 2] * 12.0) - 0.35)).astype(np.float32),
    )
    bm, ml, bl = _init_bm_from_obj(obj, MAT_FLESH)

    # Curved swept dorsal chitin crests (NO rectangular boxes!), ridged ram horns & curved triple scythe-talons!
    for k in range(8):
        t = k / 7.0
        by = 1.26 - t * 0.56
        bz = 0.18 - t * 0.48
        sh = 0.16 - 0.07 * t
        sb.sweep_tube(bm, ml, [(0.0, by, bz), (0.0, by + sh * 0.7, bz - 0.07), (0.0, by + sh, bz - 0.15)], 0.036 - 0.014 * t, 0.004, MAT_ARMOR_PRI, steps=6, sides=7, flatten=0.40)

    for tag, s in (("L", 1.0), ("R", -1.0)):
        sb.sweep_tube(
            bm, ml,
            [(s * 0.11, 1.31, 0.36), (s * 0.30, 1.44, 0.20), (s * 0.36, 1.36, -0.02), (s * 0.28, 1.22, -0.10)],
            0.062, 0.007, MAT_BONE_HORN, steps=12, sides=9,
        )
        sb.sweep_tube(
            bm, ml,
            [(s * 0.075, 1.26, 0.545), (s * 0.108, 1.268, 0.525)],
            0.012, 0.006, MAT_GLOW_EYE, steps=3, sides=6,
        )
        for fk in range(4):
            fz = 0.61 - fk * 0.032
            sb.sweep_tube(bm, ml, [(s * (0.024 + fk * 0.022), 1.20, fz), (s * (0.020 + fk * 0.022), 1.11, fz + 0.01)], 0.013, 0.002, MAT_CHROME_BLADE, steps=4, sides=6)
        wx, wy, wz = wrist_pos[tag]
        for spread in (-0.056, 0.0, 0.056):
            sb.sweep_tube(
                bm, ml,
                [(wx + spread, wy, wz - 0.02), (wx + spread * 0.85 - s * 0.02, wy - 0.06, wz + 0.19), (wx + spread * 0.65 - s * 0.05, wy - 0.18, wz + 0.38)],
                0.026, 0.003, MAT_CHROME_BLADE, steps=8, sides=7, flatten=0.36,
            )
    _ensure_auto_tags(bm, bl)

    obj, vtags = finalize_character(obj, bm, target_tris=3300)
    shader = make_character_shader(
        pri_lo=(0.14, 0.065, 0.038), pri_hi=(0.45, 0.25, 0.14),
        cloth_lo=(0.10, 0.05, 0.04), cloth_hi=(0.25, 0.14, 0.10),
        flesh_lo=(0.22, 0.075, 0.048), flesh_hi=(0.54, 0.25, 0.15),
        glow_col=(1.00, 0.52, 0.08),
        metallic_pri=False,
    )
    clips = {"stand": (0, 13), "walk": (13, 8), "run": (21, 6), "pain": (39, 6), "death": (45, 9), "attack": (54, 15)}

    def make_anim(rp: np.ndarray):
        rig = SharpBipedRig(rp, vtags)
        rig.add_bone("pelvis", None, (0.0, 0.72, -0.14), (0.0, 0.90, 0.0), 0.28, gain=1.15)
        rig.add_bone("chest", "pelvis", (0.0, 0.88, 0.0), (0.0, 1.20, 0.24), 0.34, gain=1.25)
        rig.add_bone("head", "chest", (0.0, 1.20, 0.28), (0.0, 1.38, 0.62), 0.28, gain=1.45)
        rig.add_bone("tail", "pelvis", (0.0, 0.70, -0.26), (0.0, 0.62, -1.06), 0.24, gain=1.5)
        for tag, s, s_i in (("L", 1.0, 1), ("R", -1.0, -1)):
            rig.add_bone(f"arm_{tag}", "chest", (s * 0.32, 1.12, 0.14), (s * 0.46, 0.80, 0.04), 0.22, gain=1.5, side=s_i)
            rig.add_bone(f"claw_{tag}", f"arm_{tag}", (s * 0.46, 0.80, 0.04), (s * 0.35, 0.50, 0.80), 0.24, gain=1.65, side=s_i)
            rig.add_bone(f"leg_{tag}", "pelvis", (s * 0.17, 0.70, -0.14), (s * 0.21, 0.02, 0.08), 0.24, gain=1.55, side=s_i)
        rig.finalize_weights()

        def deform(f: int, pos: np.ndarray, nrm: np.ndarray):
            cname, k, cnt = which_clip(f, clips)
            rot: dict[str, tuple[float, float, float]] = {}
            trn: dict[str, tuple[float, float, float]] = {}
            if cname == "stand":
                ph = (k / cnt) * math.tau
                b = math.sin(ph)
                trn["pelvis"] = (0.0, 0.025 * b, 0.0)
                rot["chest"] = (0.06 * b, 0.08 * math.sin(ph + 0.6), 0.0)
                rot["arm_L"] = (0.08 * b, 0.0, -0.06 * b)
                rot["arm_R"] = (-0.08 * b, 0.0, 0.06 * b)
                rot["tail"] = (0.08 * b, 0.24 * math.cos(ph), 0.0)
            elif cname in ("walk", "run"):
                run = cname == "run"
                ph = (k / cnt) * math.tau
                s, c = math.sin(ph), math.cos(ph)
                la = 0.68 if run else 0.40
                trn["pelvis"] = (0.0, (0.09 if run else 0.03) * abs(s), 0.0)
                rot["chest"] = (0.18 if run else 0.06, 0.16 * s, 0.0)
                rot["leg_L"] = (-la * s, 0.0, 0.0)
                rot["leg_R"] = (la * s, 0.0, 0.0)
                rot["arm_L"] = (la * 0.8 * s, 0.0, 0.0)
                rot["arm_R"] = (-la * 0.8 * s, 0.0, 0.0)
                rot["tail"] = (-0.15, 0.28 * s, 0.0)
            elif cname == "attack":
                u = k / max(1, cnt - 1)
                if u < 0.45:
                    w = u / 0.45
                    trn["pelvis"] = (0.0, -0.08 * w, -0.12 * w)
                    rot["chest"] = (-0.34 * w, 0.0, 0.0)
                    rot["arm_L"] = (-0.95 * w, 0.35 * w, -0.45 * w)
                    rot["arm_R"] = (-0.95 * w, -0.35 * w, 0.45 * w)
                else:
                    w = math.sin(((u - 0.45) / 0.55) * math.pi)
                    trn["pelvis"] = (0.0, 0.16 * w, 0.32 * w)
                    rot["chest"] = (0.38 * w, 0.0, 0.0)
                    rot["arm_L"] = (0.75 * w, -0.42 * w, 0.25 * w)
                    rot["arm_R"] = (0.75 * w, 0.42 * w, -0.25 * w)
            elif cname == "pain":
                u = math.sin(((k + 1) / (cnt + 1)) * math.pi)
                rot["chest"] = (-0.35 * u, 0.22 * u, 0.12 * u)
                rot["arm_L"] = (-0.50 * u, 0.0, -0.40 * u)
            elif cname == "death":
                # Collapses off digitigrade haunches flat onto belly/flank with scythe arms & hindlegs splayed across Y = 0!
                u = k / max(1, cnt - 1)
                us = u * u * (3.0 - 2.0 * u)
                trn["pelvis"] = (0.0, -0.62 * us, 0.12 * us)
                rot["pelvis"] = (1.18 * us, 0.16 * us, 0.42 * us)
                rot["chest"] = (0.18 * us, -0.16 * us, 0.12 * us)
                rot["head"] = (-0.18 * us, -0.36 * us, 0.10 * us)
                rot["tail"] = (-0.85 * us, 0.32 * us, 0.15 * us)
                rot["arm_L"] = (-1.12 * us, 0.35 * us, -0.52 * us)
                rot["claw_L"] = (-0.15 * us, 0.0, 0.0)
                rot["arm_R"] = (-1.08 * us, -0.35 * us, 0.52 * us)
                rot["claw_R"] = (-0.15 * us, 0.0, 0.0)
                rot["leg_L"] = (-0.42 * us, -0.85 * us, -0.45 * us)
                rot["leg_R"] = (-0.28 * us, 0.65 * us, 0.32 * us)
            out_p, out_n = rig.evaluate(pos, nrm, rot, trn, ground_clamp=True)
            if cname == "death" and k == cnt - 1:
                print(f"[DEATH QA] fiend.mdl: final corpse max_Y={float(out_p[:, 1].max()):.3f}m")
            return out_p, out_n

        return deform

    export_rigged_character(obj, out_dir / "fiend.mdl", shader, 69, make_anim)


# ---------------------------------------------------------------------------
# 3. COLOSSAL 3.3M SHAMBLER TITAN (`shambler.mdl`, 94 frames)
# Clips: stand={0,17}, walk={17,12}, run={29,6}, attack={65,12}, pain={77,6}, death={83,11}
# ---------------------------------------------------------------------------
def build_shambler(out_dir: pathlib.Path) -> None:
    sb.reset_scene()
    mb, mb_obj = sb.new_metaball("ShamblerMeta", resolution=0.022)

    # Detailed anatomical Yeti-Behemoth musculature (pectoral slabs, rib ridges, traps, deltoids, biceps, eyeless maw)
    sb.add_meta_ellipsoid(mb, (0.0, 1.42, -0.06), (0.42, 0.32, 0.33), stiffness=2.0)
    sb.add_meta_capsule(mb, (0.0, 1.45, -0.04), (0.0, 2.28, 0.06), 0.38, stiffness=2.0)
    for s in (-1.0, 1.0):
        # Massive pectoral muscle slabs & latissimus wings
        sb.add_meta_ellipsoid(mb, (s * 0.28, 2.28, 0.22), (0.30, 0.24, 0.22), rot_euler=(0.0, 0.0, -s * 0.22), stiffness=2.05)
        sb.add_meta_ellipsoid(mb, (s * 0.38, 2.18, -0.06), (0.26, 0.36, 0.26), stiffness=2.0)
        sb.add_meta_capsule(mb, (s * 0.16, 2.68, 0.06), (s * 0.56, 2.48, 0.04), 0.20, stiffness=2.0)  # trapezius
    sb.add_meta_ellipsoid(mb, (0.0, 2.84, 0.28), (0.37, 0.35, 0.40), stiffness=2.0)
    sb.add_meta_ellipsoid(mb, (0.0, 2.76, 0.58), (0.27, 0.23, 0.24), stiffness=2.35, negative=True)

    claws = []
    for tag, s in (("L", 1.0), ("R", -1.0)):
        sb.add_meta_capsule(mb, (s * 0.34, 1.40, -0.04), (s * 0.39, 0.72, 0.06), 0.24, stiffness=2.0)
        sb.add_meta_capsule(mb, (s * 0.39, 0.72, 0.06), (s * 0.39, 0.14, -0.02), 0.20, stiffness=2.0)
        sb.add_meta_ellipsoid(mb, (s * 0.40, 0.09, 0.10), (0.19, 0.09, 0.22), stiffness=2.1)
        for ts in (-0.11, 0.0, 0.11):
            sb.add_meta_capsule(mb, (s * 0.40 + ts, 0.07, 0.18), (s * 0.40 + ts * 1.15, 0.04, 0.34), 0.055, stiffness=2.1)
        sh = (s * 0.74, 2.42, 0.04)
        el = (s * 0.96, 1.72, 0.08)
        wr = (s * 0.78, 1.22, 0.48)
        sb.add_meta_ellipsoid(mb, sh, (0.25, 0.26, 0.24), stiffness=2.05)
        sb.add_meta_capsule(mb, sh, el, 0.24, stiffness=2.0)
        sb.add_meta_capsule(mb, el, wr, 0.21, stiffness=2.0)
        sb.add_meta_ellipsoid(mb, wr, (0.18, 0.15, 0.19), stiffness=2.1)
        for sp_x in (-0.11, -0.036, 0.036, 0.11):
            sb.add_meta_capsule(mb, (wr[0] + sp_x * 0.8, wr[1] - 0.02, wr[2] + 0.04), (wr[0] + sp_x, wr[1] - 0.08, wr[2] + 0.18), 0.048, stiffness=2.1)
        claws.append((s, wr))

    def sculpt_yeti(c: np.ndarray, _n: np.ndarray) -> np.ndarray:
        x, y, z = c[:, 0], c[:, 1], c[:, 2]
        shag = 0.014 * (sb.ridged3_np(x * 7.5, y * 11.0, z * 7.5, octaves=3) - 0.36)
        stri = 0.006 * np.sin(y * 28.0 + np.sin(x * 9.0) * 2.5)
        return (shag + stri).astype(np.float32)

    obj = sb.remesh_metaball(mb, mb_obj, voxel_size=0.024, target_faces=2600, sculpt_fn=sculpt_yeti)
    bm, ml, bl = _init_bm_from_obj(obj, MAT_ARMOR_PRI)
    for f in bm.faces:
        cent = f.calc_center_median()
        if (cent.y > 2.52 and cent.z > 0.34) or (abs(cent.x) > 0.56 and cent.y < 1.56 and cent.z > 0.20):
            f[ml] = MAT_FLESH

    # Contoured Catmull-Clark SUBSURF forged-iron restraint chest harness (replaces the 4 straight cylinder pipes!)
    harness_grid = [
        [(-0.56, 2.58, 0.18), (-0.28, 2.28, 0.44), (0.0, 2.12, 0.48), (0.28, 2.28, 0.44), (0.56, 2.58, 0.18)],
        [(-0.52, 2.44, 0.20), (-0.26, 2.14, 0.45), (0.0, 1.98, 0.48), (0.26, 2.14, 0.45), (0.52, 2.44, 0.20)],
    ]
    add_subsurf_quad_patch(bm, ml, bl, harness_grid, MAT_ARMOR_SEC, inner_mat=MAT_ARMOR_SEC, thickness=0.032, subdiv_levels=2)
    for k in range(5):
        sb.sweep_tube(bm, ml, [(0.0, 2.66 - k * 0.22, -0.30), (0.0, 2.78 - k * 0.22, -0.58)], 0.072 - k * 0.008, 0.010, MAT_BONE_HORN, steps=5, sides=7)
    for k in range(8):
        ang = (k / 7.0 - 0.5) * 2.3
        fx = math.sin(ang) * 0.24
        fz = 0.50 + math.cos(ang) * 0.14
        sb.sweep_tube(bm, ml, [(fx, 2.97, fz), (fx * 0.88, 2.80, fz + 0.03)], 0.032, 0.005, MAT_BONE_HORN, steps=5, sides=7)
        sb.sweep_tube(bm, ml, [(fx * 0.92, 2.56, fz), (fx * 0.84, 2.73, fz + 0.03)], 0.030, 0.005, MAT_BONE_HORN, steps=5, sides=7)
    for s, (wx, wy, wz) in claws:
        # Forged broken iron shackle band & arcing bio-electric lightning vein across knuckles (no balls or cylinder cuffs!)
        shackle_pts = [
            (wx - 0.19, wy + 0.12, wz - 0.10), (wx, wy + 0.25, wz - 0.02),
            (wx + 0.19, wy + 0.12, wz - 0.10), (wx, wy - 0.04, wz - 0.18),
            (wx - 0.19, wy + 0.12, wz - 0.10),
        ]
        sb.sweep_tube(bm, ml, shackle_pts, 0.034, 0.034, MAT_ARMOR_SEC, steps=16, sides=8, flatten=0.55)
        sb.sweep_tube(
            bm, ml,
            [(wx - 0.09, wy + 0.04, wz + 0.12), (wx, wy + 0.02, wz + 0.16), (wx + 0.09, wy + 0.04, wz + 0.12)],
            0.016, 0.012, MAT_GLOW_EYE, steps=6, sides=6,
        )
        for sp_x in (-0.11, -0.036, 0.036, 0.11):
            sb.sweep_tube(bm, ml, [(wx + sp_x, wy - 0.07, wz + 0.15), (wx + sp_x * 0.85 - s * 0.05, wy - 0.25, wz + 0.42)], 0.038, 0.004, MAT_CHROME_BLADE, steps=6, sides=7, flatten=0.4)
        for ts in (-0.11, 0.0, 0.11):
            sb.sweep_tube(bm, ml, [(s * 0.40 + ts * 1.15, 0.04, 0.32), (s * 0.40 + ts * 1.2, 0.015, 0.43)], 0.028, 0.004, MAT_BONE_HORN, steps=4, sides=6)
        sb.sweep_tube(bm, ml, [(s * 0.48, 2.66, -0.06), (s * 0.68, 2.98, -0.18), (s * 0.74, 3.28, -0.32)], 0.14, 0.016, MAT_BONE_HORN, steps=8, sides=8)
    _ensure_auto_tags(bm, bl)

    obj, vtags = finalize_character(obj, bm, target_tris=3500)
    shader = make_character_shader(
        pri_lo=(0.30, 0.28, 0.24), pri_hi=(0.75, 0.72, 0.65),
        cloth_lo=(0.14, 0.12, 0.10), cloth_hi=(0.30, 0.26, 0.22),
        flesh_lo=(0.24, 0.022, 0.022), flesh_hi=(0.56, 0.085, 0.075),
        glow_col=(0.28, 0.88, 1.00),
        metallic_pri=False,
    )
    clips = {"stand": (0, 17), "walk": (17, 12), "run": (29, 6), "attack": (65, 12), "pain": (77, 6), "death": (83, 11)}

    def make_anim(rp: np.ndarray):
        rig = SharpBipedRig(rp, vtags)
        rig.add_bone("pelvis", None, (0.0, 1.42, -0.06), (0.0, 1.85, 0.0), 0.52, gain=1.15)
        rig.add_bone("chest", "pelvis", (0.0, 1.85, 0.0), (0.0, 2.70, 0.10), 0.68, gain=1.25)
        rig.add_bone("head", "chest", (0.0, 2.70, 0.16), (0.0, 3.18, 0.50), 0.48, gain=1.4)
        for tag, s, s_i in (("L", 1.0, 1), ("R", -1.0, -1)):
            rig.add_bone(f"arm_{tag}", "chest", (s * 0.74, 2.42, 0.04), (s * 0.96, 1.72, 0.08), 0.42, gain=1.5, side=s_i)
            rig.add_bone(f"forearm_{tag}", f"arm_{tag}", (s * 0.96, 1.72, 0.08), (s * 0.78, 1.02, 0.80), 0.44, gain=1.65, side=s_i)
            rig.add_bone(f"thigh_{tag}", "pelvis", (s * 0.34, 1.40, -0.04), (s * 0.39, 0.72, 0.06), 0.36, gain=1.5, side=s_i)
            rig.add_bone(f"shin_{tag}", f"thigh_{tag}", (s * 0.39, 0.72, 0.06), (s * 0.40, 0.04, 0.14), 0.36, gain=1.65, side=s_i)
        rig.finalize_weights()

        def deform(f: int, pos: np.ndarray, nrm: np.ndarray):
            cname, k, cnt = which_clip(f, clips)
            rot: dict[str, tuple[float, float, float]] = {}
            trn: dict[str, tuple[float, float, float]] = {}
            if cname == "stand":
                ph = (k / cnt) * math.tau
                b = math.sin(ph)
                trn["pelvis"] = (0.0, 0.03 * b, 0.0)
                rot["chest"] = (0.05 * b, 0.06 * math.sin(ph + 0.5), 0.0)
                rot["arm_L"] = (0.06 * b, 0.0, -0.05 * b)
                rot["arm_R"] = (-0.06 * b, 0.0, 0.05 * b)
            elif cname in ("walk", "run"):
                run = cname == "run"
                ph = (k / cnt) * math.tau
                s, c = math.sin(ph), math.cos(ph)
                la = 0.52 if run else 0.32
                trn["pelvis"] = (0.05 * s, (0.08 if run else 0.04) * abs(c), 0.0)
                rot["chest"] = (0.14 if run else 0.06, 0.16 * s, -0.06 * s)
                rot["thigh_L"] = (-la * s, 0.0, 0.0)
                rot["shin_L"] = (max(0.0, la * 0.8 * c), 0.0, 0.0)
                rot["thigh_R"] = (la * s, 0.0, 0.0)
                rot["shin_R"] = (max(0.0, -la * 0.8 * c), 0.0, 0.0)
                rot["arm_L"] = (la * 0.9 * s, 0.0, 0.0)
                rot["arm_R"] = (-la * 0.9 * s, 0.0, 0.0)
            elif cname == "attack":
                u = k / max(1, cnt - 1)
                if u < 0.42:
                    w = u / 0.42
                    rot["chest"] = (-0.22 * w, 0.0, 0.0)
                    rot["arm_L"] = (-1.35 * w, 0.35 * w, -0.25 * w)
                    rot["arm_R"] = (-1.35 * w, -0.35 * w, 0.25 * w)
                else:
                    w = math.sin(((u - 0.42) / 0.58) * math.pi)
                    rot["chest"] = (0.28 * w, 0.0, 0.0)
                    rot["arm_L"] = (-0.45 * w, -0.45 * w, 0.15 * w)
                    rot["arm_R"] = (-0.45 * w, 0.45 * w, -0.15 * w)
            elif cname == "pain":
                u = math.sin(((k + 1) / (cnt + 1)) * math.pi)
                rot["chest"] = (-0.28 * u, 0.18 * u, 0.10 * u)
            elif cname == "death":
                # Drops heavily to knees -> pitches face-and-shoulder down flat across Y = 0 with legs rolled sideways & giant arms splayed!
                u = k / max(1, cnt - 1)
                buckle = math.sin(min(1.0, u / 0.42) * math.pi * 0.5) if u < 0.42 else (1.0 - min(1.0, (u - 0.42) / 0.52))
                fall = float(sb.smoothstep_np(0.18, 0.96, np.array([u], dtype=np.float32))[0])
                trn["pelvis"] = (0.08 * fall, -1.25 * fall - 0.28 * buckle, 0.28 * fall)
                rot["pelvis"] = (1.56 * fall + 0.24 * buckle, 0.16 * fall, 0.18 * fall)
                rot["chest"] = (-0.06 * fall, -0.14 * fall, -0.10 * fall)
                rot["head"] = (-0.24 * fall, 0.42 * fall, 0.16 * fall)
                rot["thigh_L"] = (-0.60 * buckle - 0.14 * fall, -1.05 * fall, -0.48 * fall)
                rot["shin_L"] = (1.15 * buckle + 1.02 * fall, 0.0, 0.0)
                rot["thigh_R"] = (-0.48 * buckle + 0.06 * fall, 0.45 * fall, 0.22 * fall)
                rot["shin_R"] = (0.95 * buckle + 0.34 * fall, 0.0, 0.0)
                rot["arm_L"] = (-1.38 * fall, 0.34 * fall, -0.52 * fall)
                rot["forearm_L"] = (-0.18 * fall, 0.0, 0.0)
                rot["arm_R"] = (-1.34 * fall, -0.38 * fall, 0.48 * fall)
                rot["forearm_R"] = (-0.16 * fall, 0.0, 0.0)
            out_p, out_n = rig.evaluate(pos, nrm, rot, trn, ground_clamp=True)
            if cname == "death" and k == cnt - 1:
                print(f"[DEATH QA] shambler.mdl: final corpse max_Y={float(out_p[:, 1].max()):.3f}m")
            return out_p, out_n

        return deform

    export_rigged_character(obj, out_dir / "shambler.mdl", shader, 94, make_anim)


# ---------------------------------------------------------------------------
# 4. WINGED BIOMECHANICAL SCRAG / WIZARD (`wizard.mdl`, 54 frames)
# Clips: stand={0,15}, walk/run={15,14}, attack={29,13}, pain={42,4}, death={46,8}
# ---------------------------------------------------------------------------
def build_wizard(out_dir: pathlib.Path) -> None:
    sb.reset_scene()
    mb, mb_obj = sb.new_metaball("WizardMeta", resolution=0.014)

    # Mutated airborne manta-wyvern body + ribbed thorax + fanged beast skull + serpentine stinger tail
    sb.add_meta_ellipsoid(mb, (0.0, 1.15, 0.18), (0.155, 0.155, 0.27), stiffness=2.0)
    for k in range(5):
        rz = 0.30 - k * 0.07
        for s in (-1.0, 1.0):
            sb.add_meta_curve(mb, [(0.0, 1.28, rz), (s * 0.16, 1.15, rz + 0.02), (s * 0.04, 1.02, rz + 0.03)], 0.018, 0.012, segs=4)
    # Organic ribbed acid-crop throat pouch integrated into body (replaces the glowing green egg sphere!)
    sb.add_meta_ellipsoid(mb, (0.0, 1.05, 0.25), (0.095, 0.075, 0.135), stiffness=2.0)
    sb.add_meta_curve(mb, [(0.0, 1.24, 0.52), (0.0, 1.32, 0.34), (0.0, 1.38, 0.08)], 0.115, 0.055, segs=8)
    sb.add_meta_ellipsoid(mb, (0.0, 1.20, 0.56), (0.068, 0.068, 0.075), stiffness=2.4, negative=True)
    sb.add_meta_curve(mb, [(0.0, 1.10, -0.06), (0.0, 0.86, -0.38), (0.0, 0.52, -0.58), (0.0, 0.24, -0.44)], 0.105, 0.016, segs=16)

    for s in (-1.0, 1.0):
        # Articulated wing humerus & radius-ulna bones
        sb.add_meta_capsule(mb, (s * 0.12, 1.20, 0.18), (s * 0.50, 1.35, 0.08), 0.050, stiffness=2.0)
        sb.add_meta_capsule(mb, (s * 0.50, 1.35, 0.08), (s * 0.88, 1.24, -0.16), 0.032, stiffness=2.0)

    obj = sb.remesh_metaball(
        mb, mb_obj, voxel_size=0.014, target_faces=1900,
        sculpt_fn=lambda c, _n: (0.0035 * (sb.ridged3_np(c[:, 0] * 16.0, c[:, 1] * 16.0, c[:, 2] * 16.0) - 0.35)).astype(np.float32),
    )
    bm, ml, bl = _init_bm_from_obj(obj, MAT_FLESH)

    # True polygonal Catmull-Clark SUBSURF bat/manta wing membranes with scalloped trailing edges + finger spars!
    for s in (-1.0, 1.0):
        wing_grid = [
            [(s * 0.13, 1.20, 0.18), (s * 0.50, 1.35, 0.08), (s * 0.88, 1.24, -0.16)],
            [(s * 0.14, 1.16, 0.02), (s * 0.48, 1.25, -0.10), (s * 0.82, 1.17, -0.30)],
            [(s * 0.12, 1.08, -0.15), (s * 0.42, 1.15, -0.28), (s * 0.68, 1.10, -0.44)],
        ]
        if s < 0:
            wing_grid = [list(reversed(row)) for row in wing_grid]
        add_subsurf_quad_patch(bm, ml, bl, wing_grid, MAT_CLOTH_UND, inner_mat=MAT_FLESH, thickness=0.010, subdiv_levels=2)
        sb.sweep_tube(bm, ml, [(s * 0.50, 1.35, 0.08), (s * 0.48, 1.25, -0.10), (s * 0.42, 1.14, -0.29)], 0.018, 0.004, MAT_BONE_HORN, steps=6, sides=6)
        sb.sweep_tube(bm, ml, [(s * 0.50, 1.35, 0.08), (s * 0.55, 1.43, 0.21)], 0.020, 0.003, MAT_BONE_HORN, steps=5, sides=7)
        sb.sweep_tube(bm, ml, [(s * 0.068, 1.265, 0.525), (s * 0.092, 1.275, 0.495)], 0.009, 0.005, MAT_GLOW_EYE, steps=3, sides=6)

    # Thin glowing bio-acid gill slits tucked between ribs under the throat crop
    for k in range(3):
        gz = 0.31 - k * 0.065
        for s in (-1.0, 1.0):
            sb.sweep_tube(bm, ml, [(s * 0.035, 1.01, gz), (s * 0.088, 1.04, gz - 0.02)], 0.009, 0.005, MAT_GLOW_EYE, steps=3, sides=6)
    for k in range(8):
        ang = (k / 8.0) * math.tau
        sb.sweep_tube(
            bm, ml,
            [(math.cos(ang) * 0.072, 1.20 + math.sin(ang) * 0.072, 0.56), (math.cos(ang) * 0.036, 1.20 + math.sin(ang) * 0.036, 0.66)],
            0.011, 0.002, MAT_CHROME_BLADE, steps=4, sides=6,
        )
    sb.sweep_tube(bm, ml, [(0.0, 0.25, -0.45), (0.0, 0.15, -0.30)], 0.024, 0.002, MAT_CHROME_BLADE, steps=5, sides=7)
    _ensure_auto_tags(bm, bl)

    obj, vtags = finalize_character(obj, bm, target_tris=3000)
    shader = make_character_shader(
        pri_lo=(0.14, 0.16, 0.11), pri_hi=(0.42, 0.46, 0.32),
        cloth_lo=(0.14, 0.12, 0.08), cloth_hi=(0.36, 0.32, 0.21),
        flesh_lo=(0.25, 0.22, 0.15), flesh_hi=(0.62, 0.56, 0.42),
        glow_col=(0.32, 0.98, 0.18),
        metallic_pri=False,
    )
    clips = {"stand": (0, 15), "walk": (15, 14), "attack": (29, 13), "pain": (42, 4), "death": (46, 8)}

    def make_anim(rp: np.ndarray):
        rig = SharpBipedRig(rp, vtags)
        rig.add_bone("core", None, (0.0, 1.15, 0.18), (0.0, 1.26, 0.62), 0.30, gain=1.2)
        rig.add_bone("wing_L", "core", (0.14, 1.20, 0.14), (0.88, 1.24, -0.18), 0.38, gain=1.6, side=1)
        rig.add_bone("wing_R", "core", (-0.14, 1.20, 0.14), (-0.88, 1.24, -0.18), 0.38, gain=1.6, side=-1)
        rig.add_bone("tail", "core", (0.0, 1.05, -0.08), (0.0, 0.18, -0.45), 0.34, gain=1.5)
        rig.finalize_weights()

        def deform(f: int, pos: np.ndarray, nrm: np.ndarray):
            cname, k, cnt = which_clip(f, clips)
            rot: dict[str, tuple[float, float, float]] = {}
            trn: dict[str, tuple[float, float, float]] = {}
            on_ground = False
            if cname in ("stand", "walk"):
                ph = (k / cnt) * math.tau
                flap = math.sin(ph) * (0.58 if cname == "walk" else 0.42)
                trn["core"] = (0.0, -0.06 * math.sin(ph), 0.0)
                rot["wing_L"] = (0.0, 0.0, flap)
                rot["wing_R"] = (0.0, 0.0, -flap)
                rot["tail"] = (0.18 * math.cos(ph), 0.25 * math.sin(ph), 0.0)
            elif cname == "attack":
                u = k / max(1, cnt - 1)
                spit = math.sin(u * math.tau * 1.5)
                rot["core"] = (0.18 * abs(spit), 0.0, 0.0)
                rot["wing_L"] = (0.0, -0.25 * abs(spit), 0.38 * spit)
                rot["wing_R"] = (0.0, 0.25 * abs(spit), -0.38 * spit)
                rot["tail"] = (0.65 * math.sin(u * math.pi), 0.0, 0.0)
            elif cname == "pain":
                u = math.sin(((k + 1) / (cnt + 1)) * math.pi)
                rot["core"] = (-0.38 * u, 0.25 * u, 0.20 * u)
            elif cname == "death":
                # Spirals down and flattens onto Y = 0 with crumpled wings & curled limp tail!
                u = k / max(1, cnt - 1)
                us = u * u * (3.0 - 2.0 * u)
                trn["core"] = (0.0, -1.02 * us, 0.0)
                rot["core"] = (0.28 * us, 0.42 * us, 0.22 * us)
                rot["wing_L"] = (0.18 * us, 0.22 * us, -0.22 * us)
                rot["wing_R"] = (-0.12 * us, -0.18 * us, 0.28 * us)
                rot["tail"] = (-1.18 * us, 0.38 * us, 0.25 * us)
                on_ground = u > 0.72
            out_p, out_n = rig.evaluate(pos, nrm, rot, trn, ground_clamp=on_ground)
            if cname == "death" and k == cnt - 1:
                print(f"[DEATH QA] wizard.mdl: final corpse max_Y={float(out_p[:, 1].max()):.3f}m")
            return out_p, out_n

        return deform

    export_rigged_character(obj, out_dir / "wizard.mdl", shader, 54, make_anim)


# ---------------------------------------------------------------------------
# 5. VOLATILE ABYSSAL TARSPAWN (`tarbaby.mdl`, 61 frames)
# Clips: stand={0,1}, walk={0,12}, run={25,12}, attack={50,6}, pain={56,4}, death={60,1}
# ---------------------------------------------------------------------------
def build_tarbaby(out_dir: pathlib.Path) -> None:
    sb.reset_scene()
    mb, mb_obj = sb.new_metaball("TarbabyMeta", resolution=0.0125)
    sb.add_meta_ellipsoid(mb, (0.0, 0.40, 0.0), (0.42, 0.36, 0.44), stiffness=2.0)
    sb.add_meta_ellipsoid(mb, (0.0, 0.68, -0.05), (0.30, 0.28, 0.30), stiffness=2.0)
    # Deep recessed vertical maw & sculpted fleshy orbital eye hoods (NO pink ball stickers!)
    sb.add_meta_ellipsoid(mb, (0.0, 0.49, 0.37), (0.14, 0.23, 0.19), stiffness=2.45, negative=True)
    eye_sockets = (
        (0.21, 0.63, 0.20, 0.036),
        (-0.20, 0.58, 0.22, 0.032),
        (0.08, 0.83, 0.14, 0.034),
        (-0.14, 0.76, 0.16, 0.028),
    )
    for ex, ey, ez, er in eye_sockets:
        sb.add_meta_ellipsoid(mb, (ex, ey, ez), (er * 1.6, er * 1.5, er * 1.6), stiffness=2.1)
        sb.add_meta_ellipsoid(mb, (ex * 1.06, ey, ez + er * 0.7), (er * 0.95, er * 0.85, er * 1.1), stiffness=2.35, negative=True)
    for k in range(10):
        ang = (k / 10.0) * math.tau
        rx, rz = math.cos(ang), math.sin(ang)
        sb.add_meta_curve(
            mb,
            [(rx * 0.28, 0.16, rz * 0.28), (rx * 0.48, 0.06, rz * 0.48), (rx * 0.62, 0.14 + 0.04 * (k % 2), rz * 0.62)],
            0.084, 0.018, segs=9,
        )

    obj = sb.remesh_metaball(
        mb, mb_obj, voxel_size=0.0125, target_faces=2400,
        sculpt_fn=lambda c, _n: (0.014 * (sb.ridged3_np(c[:, 0] * 11.0, c[:, 1] * 11.0, c[:, 2] * 11.0) - 0.36)).astype(np.float32),
    )
    bm, ml, bl = _init_bm_from_obj(obj, MAT_ARMOR_PRI)
    for f in bm.faces:
        cent = f.calc_center_median()
        if abs(cent.x) < 0.13 and 0.30 < cent.y < 0.68 and cent.z > 0.19:
            f[ml] = MAT_FLESH
    # Recessed abyssal eyes tucked deep inside the fleshy hoods + curved interlocking fangs
    for ex, ey, ez, er in eye_sockets:
        sb.sweep_tube(
            bm, ml,
            [(ex - 0.015, ey, ez + er * 0.45), (ex + 0.015, ey + 0.004, ez + er * 0.45)],
            er * 0.55, er * 0.45, MAT_GLOW_EYE, steps=3, sides=7,
        )
    for k in range(6):
        fy = 0.33 + k * 0.062
        for s in (-1.0, 1.0):
            sb.sweep_tube(
                bm, ml,
                [(s * 0.135, fy, 0.32), (s * 0.085, fy + 0.008 * (1 if k % 2 else -1), 0.375), (s * 0.025, fy - 0.010, 0.385)],
                0.018, 0.002, MAT_BONE_HORN, steps=5, sides=6,
            )
    _ensure_auto_tags(bm, bl)

    obj, _ = finalize_character(obj, bm, target_tris=2900)
    shader = make_character_shader(
        pri_lo=(0.022, 0.028, 0.034), pri_hi=(0.12, 0.15, 0.16),
        cloth_lo=(0.03, 0.04, 0.045), cloth_hi=(0.14, 0.16, 0.17),
        flesh_lo=(0.14, 0.028, 0.035), flesh_hi=(0.38, 0.095, 0.085),
        glow_col=(0.45, 0.96, 0.62),
        metallic_pri=False,
    )
    clips = {"walk": (0, 12), "run": (25, 12), "attack": (50, 6), "pain": (56, 4), "death": (60, 1)}

    def deform(f: int, pos: np.ndarray, nrm: np.ndarray):
        cname, k, cnt = which_clip(f, clips)
        p = pos.copy()
        if cname == "walk":
            ph = (k / cnt) * math.tau
            sq = 1.0 + 0.14 * math.sin(ph)
            p[:, 1] *= sq
            p[:, 0] /= math.sqrt(sq)
            p[:, 2] = p[:, 2] / math.sqrt(sq) + 0.06 * math.sin(ph) * p[:, 1]
        elif cname == "run":
            ph = (k / cnt) * math.tau
            hop = max(0.0, math.sin(ph))
            sq = 1.0 + 0.22 * math.sin(ph - 0.4)
            p[:, 1] = p[:, 1] * sq + 0.28 * hop
            p[:, 0] /= math.sqrt(sq)
            p[:, 2] /= math.sqrt(sq)
        elif cname == "attack":
            u = k / max(1, cnt - 1)
            lunge = math.sin(u * math.pi)
            p[:, 2] += 0.34 * lunge * np.clip(p[:, 1], 0.0, 1.2)
            p[:, 1] = p[:, 1] * (1.0 - 0.15 * lunge) + 0.22 * lunge
        elif cname == "pain":
            u = math.sin(((k + 1) / (cnt + 1)) * math.pi)
            p[:, 1] *= 1.0 - 0.24 * u
            p[:, 0] *= 1.0 + 0.16 * u
            p[:, 2] *= 1.0 + 0.16 * u
        elif cname == "death":
            p *= 1.22
            p[:, 1] -= float(p[:, 1].min())
        return p, None

    sb.export_smd2_animated(obj, out_dir / "tarbaby.mdl", 512, shader, frame_count=61, deform_fn=deform, coord_fn=to_engine_coords)


# ---------------------------------------------------------------------------
# 6. ABYSSAL ARMORED ROTFISH (`fish.mdl`, 66 frames)
# Clips: attack={0,18}, death={18,21}, swim={39,18}, pain={57,9}
# ---------------------------------------------------------------------------
def build_fish(out_dir: pathlib.Path) -> None:
    sb.reset_scene()
    mb, mb_obj = sb.new_metaball("FishMeta", resolution=0.015)
    cy = 0.72
    sb.add_meta_ellipsoid(mb, (0.0, cy, 0.22), (0.195, 0.30, 0.52), stiffness=2.0)
    sb.add_meta_capsule(mb, (0.0, cy + 0.05, 0.54), (0.0, cy + 0.04, 0.82), 0.148, stiffness=2.0)
    sb.add_meta_capsule(mb, (0.0, cy - 0.11, 0.52), (0.0, cy - 0.06, 0.89), 0.118, stiffness=2.1)
    sb.add_meta_ellipsoid(mb, (0.0, cy - 0.02, 0.82), (0.095, 0.075, 0.14), stiffness=2.4, negative=True)
    sb.add_meta_curve(mb, [(0.0, cy, -0.22), (0.0, cy, -0.72), (0.0, cy, -1.24)], 0.175, 0.042, segs=14)

    obj = sb.remesh_metaball(
        mb, mb_obj, voxel_size=0.015, target_faces=1900,
        sculpt_fn=lambda c, _n: (0.004 * np.sin(c[:, 2] * 52.0 + c[:, 1] * 26.0)).astype(np.float32),
    )
    bm, ml, bl = _init_bm_from_obj(obj, MAT_ARMOR_PRI)

    # Swept Catmull-Clark SUBSURF dorsal sail, forked caudal tail-fan & pectoral fins with ribbed fin-rays (MAT_FLESH avoids ripstop cloth weave!)
    dorsal_grid = [
        [(0.0, cy + 0.22, 0.32), (0.0, cy + 0.20, -0.05), (0.0, cy + 0.15, -0.46)],
        [(0.0, cy + 0.45, 0.20), (0.0, cy + 0.48, -0.18), (0.0, cy + 0.32, -0.58)],
    ]
    add_subsurf_quad_patch(bm, ml, bl, dorsal_grid, MAT_FLESH, inner_mat=MAT_FLESH, thickness=0.010, subdiv_levels=2)
    for rz0, rz1, ry1 in ((0.28, 0.18, 0.44), (0.06, -0.06, 0.47), (-0.18, -0.32, 0.41), (-0.38, -0.52, 0.32)):
        sb.sweep_tube(bm, ml, [(0.0, cy + 0.18, rz0), (0.0, cy + ry1, rz1)], 0.012, 0.003, MAT_BONE_HORN, steps=4, sides=6)

    caudal_grid = [
        [(0.0, cy + 0.06, -1.16), (0.0, cy, -1.22), (0.0, cy - 0.06, -1.16)],
        [(0.0, cy + 0.36, -1.56), (0.0, cy, -1.38), (0.0, cy - 0.36, -1.56)],
    ]
    add_subsurf_quad_patch(bm, ml, bl, caudal_grid, MAT_FLESH, inner_mat=MAT_FLESH, thickness=0.010, subdiv_levels=2)
    for sy in (-1.0, 1.0):
        sb.sweep_tube(bm, ml, [(0.0, cy + sy * 0.04, -1.18), (0.0, cy + sy * 0.34, -1.55)], 0.014, 0.003, MAT_BONE_HORN, steps=5, sides=6)

    for s in (-1.0, 1.0):
        pec_grid = [
            [(s * 0.16, cy - 0.08, 0.36), (s * 0.15, cy - 0.10, 0.18)],
            [(s * 0.44, cy - 0.22, 0.16), (s * 0.38, cy - 0.24, -0.02)],
        ]
        if s < 0:
            pec_grid = [list(reversed(r)) for r in pec_grid]
        add_subsurf_quad_patch(bm, ml, bl, pec_grid, MAT_FLESH, inner_mat=MAT_FLESH, thickness=0.009, subdiv_levels=2)
        sb.sweep_tube(bm, ml, [(s * 0.16, cy - 0.08, 0.35), (s * 0.43, cy - 0.22, 0.16)], 0.012, 0.003, MAT_BONE_HORN, steps=4, sides=6)
        sb.sweep_tube(bm, ml, [(s * 0.125, cy + 0.08, 0.73), (s * 0.135, cy + 0.085, 0.70)], 0.016, 0.012, MAT_GLOW_EYE, steps=3, sides=7)
        for fk in range(5):
            tz = 0.88 - fk * 0.062
            sb.sweep_tube(bm, ml, [(s * 0.072, cy - 0.05, tz), (s * 0.062, cy + 0.045, tz + 0.01)], 0.013, 0.002, MAT_CHROME_BLADE, steps=4, sides=6)

    # Organic curved illicium stalk + tapered bioluminescent esca lure (no ball on stick!)
    sb.sweep_tube(bm, ml, [(0.0, cy + 0.18, 0.62), (0.0, cy + 0.36, 0.76), (0.0, cy + 0.33, 0.90)], 0.015, 0.008, MAT_BONE_HORN, steps=7, sides=7)
    sb.sweep_tube(bm, ml, [(0.0, cy + 0.33, 0.89), (0.0, cy + 0.31, 0.95), (0.0, cy + 0.28, 0.98)], 0.026, 0.004, MAT_GLOW_EYE, steps=5, sides=8)
    _ensure_auto_tags(bm, bl)

    obj, _ = finalize_character(obj, bm, target_tris=2900)
    shader = make_character_shader(
        pri_lo=(0.07, 0.11, 0.10), pri_hi=(0.28, 0.38, 0.33),
        cloth_lo=(0.08, 0.12, 0.11), cloth_hi=(0.24, 0.32, 0.28),
        flesh_lo=(0.12, 0.15, 0.13), flesh_hi=(0.32, 0.38, 0.33),
        glow_col=(0.25, 0.98, 0.78),
        metallic_pri=False,
    )
    clips = {"attack": (0, 18), "death": (18, 21), "swim": (39, 18), "pain": (57, 9)}

    def deform(f: int, pos: np.ndarray, nrm: np.ndarray):
        cname, k, cnt = which_clip(f, clips)
        p = pos.copy()
        if cname in ("swim", "attack"):
            freq = 2.0 if cname == "attack" else 1.0
            ph = (k / cnt) * math.tau * freq
            tail_w = np.clip((0.85 - p[:, 2]) / 2.4, 0.0, 1.0) ** 1.4
            amp = 0.28 if cname == "attack" else 0.19
            p[:, 0] += amp * tail_w * np.sin(ph - p[:, 2] * 2.6)
            if cname == "attack":
                lunge = math.sin((k / max(1, cnt - 1)) * math.pi * 2.0)
                p[:, 2] += 0.14 * abs(lunge)
        elif cname == "pain":
            u = math.sin(((k + 1) / (cnt + 1)) * math.pi)
            p[:, 0] += 0.22 * u * np.sin(p[:, 2] * 3.5)
        elif cname == "death":
            u = min(1.0, (k / max(1, cnt - 1)) * 1.15)
            us = u * u * (3.0 - 2.0 * u)
            ang = math.pi * us
            ca, sa = math.cos(ang), math.sin(ang)
            dy = p[:, 1] - cy
            px = p[:, 0].copy()
            p[:, 0] = ca * px - sa * dy
            p[:, 1] = cy + (sa * px + ca * dy) - 0.12 * us
        return p, None

    sb.export_smd2_animated(obj, out_dir / "fish.mdl", 512, shader, frame_count=66, deform_fn=deform, coord_fn=to_engine_coords)


# ---------------------------------------------------------------------------
# 7. COLOSSAL MAGMA TITAN CHTHON (`boss.mdl`, 90 frames)
# Clips: stand={17,12}, death={48,9}, attack={57,23}, pain={80,10}
# ---------------------------------------------------------------------------
def build_boss(out_dir: pathlib.Path) -> None:
    sb.reset_scene()
    mb, mb_obj = sb.new_metaball("ChthonMeta", resolution=0.058)

    # Churning volcanic skirt + defined anatomical titan musculature (pectorals, abs, rib arches, deltoids, horned demon skull)
    sb.add_meta_ellipsoid(mb, (0.0, 0.75, 0.0), (2.4, 0.85, 2.2), stiffness=2.0)
    sb.add_meta_capsule(mb, (0.0, 1.1, -0.2), (0.0, 4.9, 0.2), 1.25, stiffness=2.0)
    for s in (-1.0, 1.0):
        sb.add_meta_ellipsoid(mb, (s * 0.95, 5.0, 0.65), (1.05, 0.82, 0.85), rot_euler=(0.0, 0.0, -s * 0.22), stiffness=2.05)
        sb.add_meta_ellipsoid(mb, (s * 1.25, 4.6, -0.15), (0.85, 1.25, 0.85), stiffness=2.0)
        # Frowning basalt brow ridge & deeply carved glowing demon eye sockets
        sb.add_meta_capsule(mb, (s * 0.18, 7.22, 1.38), (s * 0.68, 7.34, 1.18), 0.19, stiffness=2.1)
        sb.add_meta_ellipsoid(mb, (s * 0.42, 7.00, 1.36), (0.20, 0.15, 0.24), stiffness=2.3, negative=True)
    # Jagged volcanic sternum fissure carved into chest (replaces the flat yellow chest pancake!)
    sb.add_meta_ellipsoid(mb, (0.0, 4.85, 1.32), (0.34, 0.72, 0.48), stiffness=2.35, negative=True)
    sb.add_meta_ellipsoid(mb, (0.0, 6.8, 0.55), (1.02, 1.12, 1.10), stiffness=2.0)
    sb.add_meta_ellipsoid(mb, (0.0, 6.45, 1.36), (0.58, 0.48, 0.52), stiffness=2.35, negative=True)

    for tag, s in (("L", 1.0), ("R", -1.0)):
        sh = (s * 2.38, 5.4, 0.2)
        el = (s * 3.38, 4.1, 0.7)
        wr = (s * 2.75, 4.4, 2.2)
        sb.add_meta_ellipsoid(mb, sh, (0.85, 0.85, 0.80), stiffness=2.05)
        sb.add_meta_capsule(mb, sh, el, 0.72, stiffness=2.0)
        sb.add_meta_capsule(mb, el, wr, 0.62, stiffness=2.0)
        sb.add_meta_ellipsoid(mb, wr, (0.52, 0.48, 0.54), stiffness=2.1)
        for sp_x in (-0.34, 0.0, 0.34):
            sb.add_meta_capsule(mb, (wr[0] + sp_x * 0.7, wr[1] - 0.05, wr[2] + 0.20), (wr[0] + sp_x, wr[1] - 0.22, wr[2] + 0.62), 0.18, stiffness=2.1)

    obj = sb.remesh_metaball(
        mb, mb_obj, voxel_size=0.068, target_faces=2900,
        sculpt_fn=lambda c, _n: (0.055 * (sb.ridged3_np(c[:, 0] * 1.9, c[:, 1] * 1.9, c[:, 2] * 1.9) - 0.35)).astype(np.float32),
    )
    bm, ml, bl = _init_bm_from_obj(obj, MAT_ARMOR_PRI)
    for f in bm.faces:
        cent = f.calc_center_median()
        in_maw = 6.05 < cent.y < 6.82 and cent.z > 0.98 and abs(cent.x) < 0.56
        in_eyes = 6.84 < cent.y < 7.16 and cent.z > 1.15 and 0.18 < abs(cent.x) < 0.64
        in_fissure = 4.15 < cent.y < 5.55 and cent.z > 0.92 and abs(cent.x) < 0.34
        if cent.y < 0.85 or in_maw or in_eyes or in_fissure:
            f[ml] = MAT_GLOW_EYE

    # Basalt rib-bridges spanning across the glowing chest magma fissure + jagged fangs & horns
    for k in range(4):
        fy = 4.35 + k * 0.34
        for s in (-1.0, 1.0):
            sb.sweep_tube(bm, ml, [(s * 0.42, fy, 1.32), (s * 0.12, fy - 0.04, 1.38)], 0.09, 0.03, MAT_ARMOR_PRI, steps=4, sides=6)
    for k in range(6):
        fx = -0.42 + k * 0.168
        sb.sweep_tube(bm, ml, [(fx, 6.75, 1.36), (fx * 0.9, 6.48, 1.38)], 0.065, 0.012, MAT_BONE_HORN, steps=4, sides=6)
    for s in (-1.0, 1.0):
        sb.sweep_tube(bm, ml, [(s * 0.68, 7.25, 0.42), (s * 1.48, 7.85, -0.05), (s * 1.68, 8.38, 0.25)], 0.32, 0.04, MAT_BONE_HORN, steps=10, sides=9)
        sb.sweep_tube(bm, ml, [(s * 2.2, 5.85, 0.1), (s * 2.85, 6.7, -0.15), (s * 2.95, 7.15, -0.35)], 0.34, 0.04, MAT_ARMOR_SEC, steps=8, sides=8)
        for sp_x in (-0.34, 0.0, 0.34):
            sb.sweep_tube(bm, ml, [(s * 2.75 + sp_x, 4.18, 2.75), (s * 2.55 + sp_x * 0.8, 3.68, 3.48)], 0.15, 0.02, MAT_BONE_HORN, steps=6, sides=7)
    _ensure_auto_tags(bm, bl)

    obj, vtags = finalize_character(obj, bm, target_tris=3700)

    def chthon_shader(pos: np.ndarray, norm: np.ndarray, ao: np.ndarray, curv: np.ndarray, mat: np.ndarray):
        base_fn = make_character_shader(
            pri_lo=(0.045, 0.032, 0.028), pri_hi=(0.24, 0.14, 0.10),
            cloth_lo=(0.12, 0.05, 0.03), cloth_hi=(0.36, 0.14, 0.06),
            flesh_lo=(0.32, 0.08, 0.03), flesh_hi=(0.75, 0.28, 0.08),
            glow_col=(1.00, 0.38, 0.05),
            metallic_pri=False,
        )
        rgb, height, glow = base_fn(pos, norm, ao, curv, mat)
        px, py, pz = pos[:, :, 0], pos[:, :, 1], pos[:, :, 2]
        cracks = sb.ridged3_np(px * 2.4, py * 2.4, pz * 2.4, octaves=3)
        lava_vein = (mat == MAT_ARMOR_PRI) & ((cracks > 0.72) | ((ao < 0.42) & (cracks > 0.56)))
        if np.any(lava_vein):
            heat = np.clip((cracks - 0.56) * 3.2, 0.2, 1.0)
            c_lava = np.stack([np.ones_like(heat), 0.22 + 0.52 * heat, 0.03 + 0.12 * (heat ** 2)], axis=2)
            rgb[lava_vein] = c_lava[lava_vein]
            height[lava_vein] = 0.24
            glow[lava_vein] = np.uint32(1)
        return rgb, height, glow

    clips = {"stand": (17, 12), "death": (48, 9), "attack": (57, 23), "pain": (80, 10)}

    def make_anim(rp: np.ndarray):
        rig = SharpBipedRig(rp, vtags)
        rig.add_bone("base", None, (0.0, 0.5, 0.0), (0.0, 2.4, 0.0), 2.4, gain=1.2)
        rig.add_bone("torso", "base", (0.0, 2.5, 0.0), (0.0, 6.0, 0.3), 2.2, gain=1.3)
        rig.add_bone("head", "torso", (0.0, 6.0, 0.4), (0.0, 8.3, 0.5), 1.5, gain=1.45)
        rig.add_bone("arm_L", "torso", (2.38, 5.4, 0.2), (2.75, 4.0, 3.2), 1.5, gain=1.6, side=1)
        rig.add_bone("arm_R", "torso", (-2.38, 5.4, 0.2), (-2.75, 4.0, 3.2), 1.5, gain=1.6, side=-1)
        rig.finalize_weights()

        def deform(f: int, pos: np.ndarray, nrm: np.ndarray):
            cname, k, cnt = which_clip(f, clips)
            rot: dict[str, tuple[float, float, float]] = {}
            trn: dict[str, tuple[float, float, float]] = {}
            clamp = True
            if cname == "stand":
                ph = (k / cnt) * math.tau
                b = math.sin(ph)
                rot["torso"] = (0.06 * b, 0.10 * math.sin(ph + 0.7), 0.0)
                rot["head"] = (-0.05 * b, 0.14 * math.cos(ph), 0.0)
                rot["arm_L"] = (0.12 * b, 0.0, -0.08 * b)
                rot["arm_R"] = (-0.12 * b, 0.0, 0.08 * b)
            elif cname == "attack":
                u = k / max(1, cnt - 1)
                h1 = math.sin(np.clip(u / 0.5, 0.0, 1.0) * math.pi)
                h2 = math.sin(np.clip((u - 0.45) / 0.55, 0.0, 1.0) * math.pi)
                rot["torso"] = (0.18 * (h1 + h2), 0.28 * h1 - 0.28 * h2, 0.0)
                rot["arm_R"] = (-0.95 * math.sin(np.clip(u / 0.28, 0.0, 1.0) * math.pi) + 0.65 * h1, 0.25 * h1, 0.0)
                rot["arm_L"] = (-0.95 * math.sin(np.clip((u - 0.42) / 0.28, 0.0, 1.0) * math.pi) + 0.65 * h2, -0.25 * h2, 0.0)
            elif cname == "pain":
                u = math.sin(((k + 1) / (cnt + 1)) * math.pi)
                rot["torso"] = (-0.28 * u, 0.20 * u, 0.10 * u)
                rot["head"] = (-0.35 * u, 0.0, 0.0)
            elif cname == "death":
                clamp = False
                u = k / max(1, cnt - 1)
                us = u * u * (3.0 - 2.0 * u)
                trn["base"] = (0.0, -4.8 * us, 0.0)
                rot["torso"] = (-0.42 * us, 0.25 * us, 0.0)
                rot["arm_L"] = (-0.85 * us, 0.0, -0.35 * us)
                rot["arm_R"] = (-0.85 * us, 0.0, 0.35 * us)
            return rig.evaluate(pos, nrm, rot, trn, ground_clamp=clamp)

        return deform

    export_rigged_character(obj, out_dir / "boss.mdl", chthon_shader, 90, make_anim)


# ---------------------------------------------------------------------------
# 8. SHUB-NIGGURATH ELDRITCH OUTER-GOD (`oldone.mdl`, 67 frames)
# Clips: stand={0,24}, attack={46,15} (pain={46,8}), death={54,13}
# ---------------------------------------------------------------------------
def build_oldone(out_dir: pathlib.Path) -> None:
    sb.reset_scene()
    mb, mb_obj = sb.new_metaball("OldOneMeta", resolution=0.058)
    sb.add_meta_ellipsoid(mb, (0.0, 1.5, 0.0), (1.95, 1.45, 1.95), stiffness=2.0)
    sb.add_meta_ellipsoid(mb, (0.0, 3.6, 0.0), (1.45, 1.85, 1.45), stiffness=2.0)
    sb.add_meta_ellipsoid(mb, (0.0, 5.4, 0.0), (1.05, 1.15, 1.05), stiffness=2.0)
    sb.add_meta_ellipsoid(mb, (0.0, 3.6, 1.25), (0.58, 1.02, 0.58), stiffness=2.45, negative=True)

    tent_bones = []
    for k in range(6):
        ang = (k / 6.0) * math.tau + 0.35
        ca, sa = math.cos(ang), math.sin(ang)
        sb.add_meta_curve(mb, [(ca * 1.4, 1.1, sa * 1.4), (ca * 2.4, 0.45, sa * 2.4), (ca * 2.95, 0.18, sa * 2.95)], 0.48, 0.15, segs=10)
        r0 = (ca * 0.95, 4.8, sa * 0.95)
        r1 = (ca * 2.18, 5.8 + 0.25 * (k % 2), sa * 2.18)
        r2 = (ca * 1.52, 7.15, sa * 1.52)
        sb.add_meta_curve(mb, [r0, r1, r2], 0.42, 0.08, segs=14)
        tent_bones.append((f"tent_{k}", r0, r2, ang))

    obj = sb.remesh_metaball(
        mb, mb_obj, voxel_size=0.066, target_faces=2900,
        sculpt_fn=lambda c, _n: (0.052 * (sb.ridged3_np(c[:, 0] * 2.1, c[:, 1] * 2.3, c[:, 2] * 2.1) - 0.34)).astype(np.float32),
    )
    bm, ml, bl = _init_bm_from_obj(obj, MAT_ARMOR_PRI)
    for f in bm.faces:
        cent = f.calc_center_median()
        if abs(cent.x) < 0.46 and 2.68 < cent.y < 4.52 and cent.z > 0.72:
            f[ml] = MAT_GLOW_EYE if (abs(cent.x) < 0.22 and 3.05 < cent.y < 4.15 and cent.z < 1.05) else MAT_FLESH
    # Curved interlocking rib-teeth framing the abyssal maw & curved chitinous spurs (NO pink ball stickers!)
    for k in range(8):
        fy = 2.78 + k * 0.23
        for s in (-1.0, 1.0):
            sb.sweep_tube(
                bm, ml,
                [(s * 0.56, fy, 1.22), (s * 0.34, fy + 0.03 * (1 if k % 2 else -1), 1.38), (s * 0.12, fy - 0.02, 1.36)],
                0.088, 0.012, MAT_BONE_HORN, steps=6, sides=7,
            )
    for k in range(10):
        ang = (k / 10.0) * math.tau
        ca, sa = math.cos(ang), math.sin(ang)
        sb.sweep_tube(
            bm, ml,
            [(ca * 1.15, 2.25, sa * 1.15), (ca * 1.65, 2.62, sa * 1.65), (ca * 1.92, 3.12, sa * 1.92)],
            0.16, 0.018, MAT_BONE_HORN, steps=7, sides=7,
        )
    _ensure_auto_tags(bm, bl)

    obj, vtags = finalize_character(obj, bm, target_tris=3800)
    shader = make_character_shader(
        pri_lo=(0.045, 0.032, 0.028), pri_hi=(0.22, 0.15, 0.12),
        cloth_lo=(0.06, 0.035, 0.03), cloth_hi=(0.20, 0.12, 0.10),
        flesh_lo=(0.18, 0.028, 0.028), flesh_hi=(0.48, 0.11, 0.095),
        glow_col=(0.98, 0.26, 0.08),
        metallic_pri=False,
    )

    def make_anim(rp: np.ndarray):
        rig = SharpBipedRig(rp, vtags)
        rig.add_bone("core", None, (0.0, 1.2, 0.0), (0.0, 5.5, 0.0), 2.5, gain=1.15)
        for tname, r0, r2, _ in tent_bones:
            rig.add_bone(tname, "core", r0, r2, 1.35, gain=1.65)
        rig.finalize_weights()

        def deform(f: int, pos: np.ndarray, nrm: np.ndarray):
            rot: dict[str, tuple[float, float, float]] = {}
            trn: dict[str, tuple[float, float, float]] = {}
            if f < 24:
                ph = (f / 24.0) * math.tau
                trn["core"] = (0.0, 0.08 * math.sin(ph), 0.0)
                rot["core"] = (0.04 * math.sin(ph), 0.08 * math.cos(ph), 0.0)
                for idx, (tname, _, _, _) in enumerate(tent_bones):
                    tp = ph + idx * (math.tau / 6.0)
                    rot[tname] = (0.28 * math.sin(tp), 0.24 * math.cos(tp), 0.22 * math.sin(tp * 2.0))
            elif f < 54:
                u = (f - 46) / 14.0 if f >= 46 else 0.0
                surge = math.sin(u * math.tau)
                rot["core"] = (0.16 * surge, 0.14 * math.cos(u * math.tau), 0.0)
                for idx, (tname, _, _, _) in enumerate(tent_bones):
                    rot[tname] = (0.52 * math.sin(u * math.tau + idx), 0.0, 0.38 * math.cos(u * math.tau + idx))
            else:
                u = (f - 54) / 12.0
                us = u * u * (3.0 - 2.0 * u)
                trn["core"] = (0.0, -2.4 * us, 0.0)
                rot["core"] = (0.25 * math.sin(u * 12.0), 0.85 * us, 0.0)
                for idx, (tname, _, _, _) in enumerate(tent_bones):
                    rot[tname] = (0.85 * us, 0.45 * us, (-1.0 if idx % 2 else 1.0) * 0.75 * us)
            return rig.evaluate(pos, nrm, rot, trn, ground_clamp=(f < 54))

        return deform

    export_rigged_character(obj, out_dir / "oldone.mdl", shader, 67, make_anim)


def main() -> None:
    argv = sys.argv[sys.argv.index("--") + 1 :] if "--" in sys.argv else []
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=pathlib.Path)
    args = parser.parse_args(argv)
    build_dog(args.output)
    build_fiend(args.output)
    build_shambler(args.output)
    build_wizard(args.output)
    build_tarbaby(args.output)
    build_fish(args.output)
    build_boss(args.output)
    build_oldone(args.output)


if __name__ == "__main__":
    main()
