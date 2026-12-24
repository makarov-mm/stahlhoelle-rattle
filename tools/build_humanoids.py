"""Build, rig, UV-bake, and export all 8 humanoid / bipedal-arachnid `.mdl` (`SMD2`) characters in Blender 5.3+.

Every character is built from true Catmull-Clark Subdivision-Surface (`SUBSURF`) polygonal armour/garment shells
and sculpted anatomical musculature (zero primitive box limbs or sphere helmets), rigged with left/right-isolated
multi-joint skeletons + dedicated weapon bones, and animated with multi-stage ragdoll-collapsed floor death poses.
"""

from __future__ import annotations

import argparse
import math
import pathlib
import sys

import bmesh
import bpy
import numpy as np
from mathutils import Euler, Matrix, Vector

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import smdl_baker as sb
from build_breach_specimens import _rot_mat, _segment_weight, to_engine_coords
from build_weapons_and_items import add_beveled_box, add_cylinder, add_ellipsoid

# Material IDs (local authoring space: +X = character's left, +Y = up, +Z = forward)
MAT_ARMOR_PRI = 0     # Primary contoured armour / coat (also Deathmatch shirt-tint mask on player.mdl)
MAT_ARMOR_SEC = 1     # Dark gunmetal structural frame, mechanical joints, boots & weapon receivers
MAT_CLOTH_UND = 2     # Wrinkled tactical fatigues, quilted undersuit, leather tabard / apron
MAT_FLESH = 3         # Organic skin, scarred muscle, necrotic viscera
MAT_BONE_HORN = 4     # Bone, horns, skull, teeth & chitin
MAT_CHROME_BLADE = 5  # Brushed steel blades, chainsaw teeth, gun barrels
MAT_BRASS_GOLD = 6    # Forged brass / weathered gold trim, shell casings, buckles
MAT_GLOW_EYE = 7      # Emissive visor slit / optical lenses / demonic furnace core


# ---------------------------------------------------------------------------
# Procedural 3D PBR-to-Baked Ray-Traced Shader
# ---------------------------------------------------------------------------
def make_character_shader(
    pri_lo: tuple[float, float, float],
    pri_hi: tuple[float, float, float],
    cloth_lo: tuple[float, float, float],
    cloth_hi: tuple[float, float, float],
    flesh_lo: tuple[float, float, float],
    flesh_hi: tuple[float, float, float],
    glow_col: tuple[float, float, float],
    metallic_pri: bool = True,
):
    def shader(pos: np.ndarray, norm: np.ndarray, ao: np.ndarray, curv: np.ndarray, mat: np.ndarray):
        px, py, pz = pos[:, :, 0], pos[:, :, 1], pos[:, :, 2]
        h, w = ao.shape

        fbm_m = sb.fbm3_np(px * 9.5, py * 9.5, pz * 9.5, octaves=4)
        fbm_f = sb.fbm3_np(px * 38.0, py * 38.0, pz * 38.0, octaves=3)
        ridge = sb.ridged3_np(px * 16.0, py * 16.0, pz * 16.0, octaves=3)
        weave = 0.5 + 0.5 * (np.sin(py * 125.0 + px * 42.0) * np.cos(pz * 125.0 - py * 36.0))

        rgb = np.zeros((h, w, 3), dtype=np.float32)
        height = np.full((h, w), 0.5, dtype=np.float32)
        glow = np.zeros((h, w), dtype=np.uint32)

        edge = sb.smoothstep_np(0.05, 0.50, curv) * (0.55 + 0.45 * fbm_f)
        cavity = sb.smoothstep_np(0.0, -0.35, curv)

        # 0: Contoured Primary Armour / Greatcoat
        m = mat == MAT_ARMOR_PRI
        p0 = np.array(pri_lo, dtype=np.float32)
        p1 = np.array(pri_hi, dtype=np.float32)
        scratches = sb.smoothstep_np(0.66, 0.90, ridge) * 0.25 if metallic_pri else 0.0
        t = np.clip(0.22 + (0.26 * fbm_m if metallic_pri else 0.38 * ridge) + 0.56 * edge + scratches - 0.22 * cavity, 0.0, 1.0)
        rgb[m] = (p0[None, None, :] * (1.0 - t[:, :, None]) + p1[None, None, :] * t[:, :, None])[m]
        height[m] = (0.48 + 0.24 * t + 0.14 * fbm_f)[m]

        # 1: Gunmetal / Charcoal Frame, Boots & Receivers
        m = mat == MAT_ARMOR_SEC
        s0 = np.array([0.052, 0.058, 0.066], dtype=np.float32)
        s1 = np.array([0.32, 0.35, 0.38], dtype=np.float32)
        t = np.clip(0.18 + 0.26 * fbm_m + 0.58 * edge - 0.18 * cavity, 0.0, 1.0)
        rgb[m] = (s0[None, None, :] * (1.0 - t[:, :, None]) + s1[None, None, :] * t[:, :, None])[m]
        height[m] = (0.44 + 0.25 * edge + 0.12 * fbm_f)[m]

        # 2: Wrinkled Fatigues / Leather / Tabard
        m = mat == MAT_CLOTH_UND
        c0 = np.array(cloth_lo, dtype=np.float32) * 0.78
        c1 = np.array(cloth_hi, dtype=np.float32) * 1.10
        folds = 0.5 + 0.5 * np.sin(py * 56.0 + np.abs(px) * 22.0 + fbm_m * 3.0)
        t = np.clip(0.18 + 0.32 * folds + 0.24 * weave + 0.34 * edge, 0.0, 1.0)
        rgb[m] = (c0[None, None, :] * (1.0 - t[:, :, None]) + c1[None, None, :] * t[:, :, None])[m]
        height[m] = (0.36 + 0.32 * folds + 0.18 * weave + 0.08 * fbm_f)[m]

        # 3: Organic Skin / Scarred Muscle / Viscera
        m = mat == MAT_FLESH
        f0 = np.array(flesh_lo, dtype=np.float32) * 0.80
        f1 = np.array(flesh_hi, dtype=np.float32) * 1.10
        stri_m = 0.5 + 0.5 * np.sin(py * 52.0 + pz * 26.0 + ridge * 3.4)
        t = np.clip(0.22 + 0.40 * ridge + 0.20 * stri_m + 0.36 * sb.smoothstep_np(-0.05, 0.46, curv), 0.0, 1.0)
        rgb[m] = (f0[None, None, :] * (1.0 - t[:, :, None]) + f1[None, None, :] * t[:, :, None])[m]
        height[m] = (0.38 + 0.38 * ridge + 0.16 * stri_m)[m]

        # 4: Bone / Horns / Chitin
        m = mat == MAT_BONE_HORN
        b0 = np.array([0.15, 0.13, 0.10], dtype=np.float32)
        b1 = np.array([0.66, 0.61, 0.50], dtype=np.float32)
        stri = 0.5 + 0.5 * np.sin(py * 82.0 + fbm_m * 3.2)
        t = np.clip(0.30 + 0.28 * stri + 0.46 * sb.smoothstep_np(0.0, 0.50, curv), 0.0, 1.0)
        rgb[m] = (b0[None, None, :] * (1.0 - t[:, :, None]) + b1[None, None, :] * t[:, :, None])[m]
        height[m] = (0.48 + 0.28 * stri + 0.12 * fbm_f)[m]

        # 5: Brushed Steel / Blades / Barrels
        m = mat == MAT_CHROME_BLADE
        ch0 = np.array([0.20, 0.22, 0.24], dtype=np.float32)
        ch1 = np.array([0.80, 0.83, 0.86], dtype=np.float32)
        t = np.clip(0.36 + 0.24 * fbm_f + 0.48 * sb.smoothstep_np(-0.05, 0.50, curv), 0.0, 1.0)
        rgb[m] = (ch0[None, None, :] * (1.0 - t[:, :, None]) + ch1[None, None, :] * t[:, :, None])[m]
        height[m] = (0.58 + 0.22 * fbm_f)[m]

        # 6: Forged Brass / Weathered Gold
        m = mat == MAT_BRASS_GOLD
        g0 = np.array([0.24, 0.15, 0.04], dtype=np.float32)
        g1 = np.array([0.84, 0.63, 0.20], dtype=np.float32)
        t = np.clip(0.30 + 0.26 * ridge + 0.48 * edge, 0.0, 1.0)
        rgb[m] = (g0[None, None, :] * (1.0 - t[:, :, None]) + g1[None, None, :] * t[:, :, None])[m]
        height[m] = (0.50 + 0.26 * ridge + 0.12 * fbm_f)[m]

        shade = np.clip(0.24 + 0.76 * ao, 0.12, 1.0) * np.clip(1.0 + 0.16 * curv, 0.78, 1.16)
        rgb *= shade[:, :, None]

        # 7: Emissive Optics / Visors / Molten Cores
        m = mat == MAT_GLOW_EYE
        if np.any(m):
            pulse = 0.84 + 0.16 * fbm_f
            rgb[m] = (np.array(glow_col, dtype=np.float32)[None, None, :] * pulse[:, :, None])[m]
            height[m] = 0.84
            glow[m] = np.uint32(1)

        return rgb, height, glow

    return shader


# ---------------------------------------------------------------------------
# True Polygonal Catmull-Clark Subdivision-Surface (`SUBSURF`) Armor Builders
# ---------------------------------------------------------------------------
def _merge_subsurf_object(
    bm_out: bmesh.types.BMesh,
    mat_layer,
    bone_layer,
    bm_src: bmesh.types.BMesh,
    *,
    outer_mat: int,
    inner_mat: int | None = None,
    bone_tag: int = -1,
    subdiv_levels: int = 1,
    thickness: float = 0.0,
    xf: Matrix | None = None,
) -> None:
    """Apply Blender Catmull-Clark SUBSURF (+ optional SOLIDIFY) to `bm_src` and merge into `bm_out`."""
    tmp_me = bpy.data.meshes.new("_SubMe")
    tmp_obj = bpy.data.objects.new("_SubObj", tmp_me)
    bpy.context.collection.objects.link(tmp_obj)

    bm_src.to_mesh(tmp_me)
    bm_src.free()
    tmp_me.update()

    bpy.context.view_layer.objects.active = tmp_obj
    if subdiv_levels > 0:
        sub = tmp_obj.modifiers.new("Sub", "SUBSURF")
        sub.levels = subdiv_levels
        sub.render_levels = subdiv_levels
        bpy.ops.object.modifier_apply(modifier=sub.name)

    if thickness > 1e-5:
        sol = tmp_obj.modifiers.new("Sol", "SOLIDIFY")
        sol.thickness = thickness
        sol.offset = 0.5
        if inner_mat is not None:
            sol.material_offset = 1
            sol.material_offset_rim = 1
        bpy.ops.object.modifier_apply(modifier=sol.name)

    bm_res = bmesh.new()
    bm_res.from_mesh(tmp_obj.data)
    if xf is not None:
        bmesh.ops.transform(bm_res, matrix=xf, verts=bm_res.verts)

    v_map = {v.index: bm_out.verts.new(v.co) for v in bm_res.verts}
    if bone_layer is not None:
        for nv in v_map.values():
            nv[bone_layer] = bone_tag
    use_inner = inner_mat if inner_mat is not None else outer_mat
    for f in bm_res.faces:
        nf = bm_out.faces.new(tuple(v_map[v.index] for v in f.verts))
        nf[mat_layer] = use_inner if f.material_index > 0 else outer_mat
        nf.smooth = True
    bm_res.free()

    bpy.data.objects.remove(tmp_obj, do_unlink=True)
    bpy.data.meshes.remove(tmp_me)


def add_subsurf_quad_patch(
    bm_out: bmesh.types.BMesh,
    mat_layer,
    bone_layer,
    grid_pts: list[list[tuple[float, float, float]]],
    outer_mat: int,
    *,
    inner_mat: int | None = None,
    bone_tag: int = -1,
    thickness: float = 0.014,
    subdiv_levels: int = 2,
    xf: Matrix | None = None,
) -> None:
    """Create a contoured open quad-grid armour plate / helmet dome / cloak panel with SUBSURF + SOLIDIFY."""
    bm_p = bmesh.new()
    v_grid = [[bm_p.verts.new(pt) for pt in row] for row in grid_pts]
    for r in range(len(grid_pts) - 1):
        for c in range(len(grid_pts[0]) - 1):
            f = bm_p.faces.new((v_grid[r][c], v_grid[r + 1][c], v_grid[r + 1][c + 1], v_grid[r][c + 1]))
            f.smooth = True
    _merge_subsurf_object(
        bm_out, mat_layer, bone_layer, bm_p,
        outer_mat=outer_mat, inner_mat=inner_mat, bone_tag=bone_tag,
        subdiv_levels=subdiv_levels, thickness=thickness, xf=xf,
    )


def add_subsurf_lofted_tube(
    bm_out: bmesh.types.BMesh,
    mat_layer,
    bone_layer,
    rings_pts: list[list[tuple[float, float, float]]],
    mat_id: int,
    *,
    bone_tag: int = -1,
    closed_ring: bool = True,
    cap_ends: bool = True,
    subdiv_levels: int = 1,
    thickness: float = 0.0,
) -> None:
    """Loft a series of polygonal cross-section rings and subdivide with Catmull-Clark SUBSURF."""
    bm_p = bmesh.new()
    v_rings = [[bm_p.verts.new(pt) for pt in ring] for ring in rings_pts]
    n_cols = len(rings_pts[0])
    c_limit = n_cols if closed_ring else (n_cols - 1)
    for r in range(len(v_rings) - 1):
        r0, r1 = v_rings[r], v_rings[r + 1]
        for c in range(c_limit):
            cn = (c + 1) % n_cols
            bm_p.faces.new((r0[c], r1[c], r1[cn], r0[cn])).smooth = True
    if closed_ring and cap_ends:
        c_bot = np.mean(np.array(rings_pts[0], dtype=np.float32), axis=0)
        c_top = np.mean(np.array(rings_pts[-1], dtype=np.float32), axis=0)
        vb = bm_p.verts.new(tuple(c_bot))
        vt = bm_p.verts.new(tuple(c_top))
        for c in range(n_cols):
            cn = (c + 1) % n_cols
            bm_p.faces.new((vb, v_rings[0][cn], v_rings[0][c])).smooth = True
            bm_p.faces.new((vt, v_rings[-1][c], v_rings[-1][cn])).smooth = True
    _merge_subsurf_object(
        bm_out, mat_layer, bone_layer, bm_p,
        outer_mat=mat_id, bone_tag=bone_tag,
        subdiv_levels=subdiv_levels, thickness=thickness,
    )


def add_wrap_armor_shell(
    bm_out: bmesh.types.BMesh,
    mat_layer,
    bone_layer,
    p_a: tuple[float, float, float],
    p_b: tuple[float, float, float],
    facing_dir: tuple[float, float, float],
    radii: list[tuple[float, float, float]],  # [(u, width_half, depth_front)]
    arc_span: float,
    mat_id: int,
    *,
    keel_ridge: float = 0.014,
    thickness: float = 0.014,
    bone_tag: int = -1,
) -> None:
    """Wrap a contoured, keeled Catmull-Clark polygonal plate (greave, cuisse, vambrace, bracer) around limb `p_a -> p_b`."""
    va, vb = Vector(p_a), Vector(p_b)
    axis = (vb - va)
    if axis.length < 1e-5:
        return
    u_dir = axis.normalized()
    fwd = Vector(facing_dir)
    fwd = (fwd - u_dir * fwd.dot(u_dir))
    if fwd.length < 1e-4:
        fwd = Vector((0.0, 0.0, 1.0))
    fwd.normalize()
    side = u_dir.cross(fwd).normalized()

    n_cols = 7
    grid: list[list[tuple[float, float, float]]] = []
    for u, w_half, d_front in radii:
        c_pt = va.lerp(vb, u)
        row = []
        for c in range(n_cols):
            v = (c / (n_cols - 1)) - 0.5  # -0.5 .. +0.5
            ang = v * arc_span
            keel = keel_ridge * max(0.0, 1.0 - abs(v) * 3.4)
            pt = c_pt + side * (math.sin(ang) * w_half) + fwd * (math.cos(ang) * d_front + keel)
            row.append((pt.x, pt.y, pt.z))
        grid.append(row)
    add_subsurf_quad_patch(
        bm_out, mat_layer, bone_layer, grid, mat_id,
        inner_mat=MAT_ARMOR_SEC, bone_tag=bone_tag, thickness=thickness, subdiv_levels=2,
    )


def add_polygonal_boot(
    bm_out: bmesh.types.BMesh,
    mat_layer,
    bone_layer,
    ankle: tuple[float, float, float],
    yaw_rad: float,
    bulk: float,
    mat_upper: int,
    bone_tag: int,
) -> None:
    """Contoured Catmull-Clark tactical/armored boot standing flat on Y = 0.0 (zero box primitives!)."""
    ax, ay, az = ankle
    cy, sy = math.cos(yaw_rad), math.sin(yaw_rad)

    def loc(lx: float, ly: float, lz: float) -> tuple[float, float, float]:
        rx = lx * cy + lz * sy
        rz = -lx * sy + lz * cy
        return (ax + rx, ly, az + rz)

    # 6 contoured anatomical cross-section rings from calf cuff down to lugged sole & rounded toe cap
    profiles = [
        # (y, z_center, wx, zb, zf)
        (ay + 0.13, -0.01, 0.064 * bulk, 0.066 * bulk, 0.070 * bulk),
        (ay + 0.04, -0.005, 0.058 * bulk, 0.062 * bulk, 0.068 * bulk),
        (0.085, 0.025, 0.064 * bulk, 0.075 * bulk, 0.105 * bulk),
        (0.042, 0.065, 0.068 * bulk, 0.105 * bulk, 0.145 * bulk),
        (0.006, 0.065, 0.070 * bulk, 0.108 * bulk, 0.148 * bulk),
    ]
    sides = 12
    rings = []
    for py, zc, wx, zb, zf in profiles:
        ring = []
        for j in range(sides):
            ang = (j / sides) * math.tau
            ca, sa = math.cos(ang), math.sin(ang)
            rz = zf if sa >= 0.0 else zb
            ring.append(loc(ca * wx, py, zc + sa * rz))
        rings.append(ring)
    add_subsurf_lofted_tube(
        bm_out, mat_layer, bone_layer, rings, mat_upper,
        bone_tag=bone_tag, closed_ring=True, cap_ends=True, subdiv_levels=1,
    )


def add_contoured_cuirass(
    bm_out: bmesh.types.BMesh,
    mat_layer,
    bone_layer,
    chest: tuple[float, float, float],
    waist: tuple[float, float, float],
    *,
    bulk: float = 1.0,
    hs: float = 1.0,
    mat_front: int = MAT_ARMOR_PRI,
    mat_back: int = MAT_ARMOR_SEC,
    fluted_keel: float = 0.022,
    bone_tag: int = -1,
) -> None:
    """Sculpted anatomical Catmull-Clark breastplate + dorsal backplate wrapping torso cleanly (no rectangular chest bricks!)."""
    cx, cy, cz = chest
    wx, wy, wz = waist
    # Front breastplate: 5 anatomical rows (collarbone -> upper pecs -> lower pecs -> solar plexus -> abdominal arch)
    rows_spec = [
        (cy + 0.14 * hs, 0.135 * bulk, cz + 0.095 * bulk, 0.015),
        (cy + 0.05 * hs, 0.185 * bulk, cz + 0.145 * bulk, fluted_keel),
        (cy - 0.04 * hs, 0.175 * bulk, cz + 0.138 * bulk, fluted_keel * 0.9),
        (wy + 0.07 * hs, 0.148 * bulk, wz + 0.122 * bulk, fluted_keel * 0.6),
        (wy - 0.01 * hs, 0.132 * bulk, wz + 0.108 * bulk, 0.010),
    ]
    front_grid = []
    for py, hw, fz, keel in rows_spec:
        row = []
        for c in range(7):
            v = (c / 6.0) * 2.0 - 1.0  # -1 .. +1
            px = cx + v * hw
            wrap_z = fz - 0.085 * bulk * (v * v) + keel * max(0.0, 1.0 - abs(v) * 2.4)
            # Pectoral contour on rows 1-2
            pec = 0.012 * bulk * math.sin(abs(v) * math.pi) if py > wy + 0.10 * hs else 0.0
            row.append((px, py, wrap_z + pec))
        front_grid.append(row)
    add_subsurf_quad_patch(
        bm_out, mat_layer, bone_layer, front_grid, mat_front,
        inner_mat=MAT_ARMOR_SEC, bone_tag=bone_tag, thickness=0.018, subdiv_levels=2,
    )

    # Contoured dorsal carapace / backplate wrapping the scapulae & spine
    back_grid = []
    for py, hw, _fz, keel in rows_spec:
        bz = cz - 0.125 * bulk
        row = []
        for c in range(7):
            v = 1.0 - (c / 6.0) * 2.0  # reversed so outward normal faces -Z!
            px = cx + v * (hw * 0.95)
            wrap_z = bz + 0.075 * bulk * (v * v) - keel * 0.7 * max(0.0, 1.0 - abs(v) * 2.6)
            row.append((px, py, wrap_z))
        back_grid.append(row)
    add_subsurf_quad_patch(
        bm_out, mat_layer, bone_layer, back_grid, mat_back,
        inner_mat=MAT_ARMOR_SEC, bone_tag=bone_tag, thickness=0.016, subdiv_levels=2,
    )


def add_contoured_pauldron(
    bm_out: bmesh.types.BMesh,
    mat_layer,
    bone_layer,
    shoulder: tuple[float, float, float],
    side_sign: float,  # +1.0 for L, -1.0 for R
    *,
    bulk: float = 1.0,
    mat_id: int = MAT_ARMOR_PRI,
    flare: float = 0.03,
    bone_tag: int = -1,
) -> None:
    """Curved polygonal Catmull-Clark shoulder pauldron following deltoid anatomy (no floating boxes or round balls!)."""
    sx, sy, sz = shoulder
    grid = []
    # 4 rows from collar edge outward/downward over the upper deltoid
    for r, (du, dy, w_z, out_x) in enumerate((
        (0.0, 0.065, 0.075 * bulk, -0.02 * bulk),
        (0.35, 0.052, 0.105 * bulk, 0.045 * bulk),
        (0.70, 0.005, 0.112 * bulk, 0.088 * bulk + flare),
        (1.0, -0.065, 0.092 * bulk, 0.095 * bulk + flare * 1.2),
    )):
        row = []
        for c in range(5):
            v = (c / 4.0) * 2.0 - 1.0  # -1 (back) .. +1 (front)
            if side_sign < 0:
                v = -v  # preserve outward winding
            pz = sz + v * w_z
            py = sy + dy - 0.028 * (v * v)
            px = sx + side_sign * (out_x - 0.024 * (v * v))
            row.append((px, py, pz))
        grid.append(row)
    add_subsurf_quad_patch(
        bm_out, mat_layer, bone_layer, grid, mat_id,
        inner_mat=MAT_ARMOR_SEC, bone_tag=bone_tag, thickness=0.014, subdiv_levels=2,
    )


def add_polygonal_helmet(
    bm_out: bmesh.types.BMesh,
    mat_layer,
    bone_layer,
    head: tuple[float, float, float],
    *,
    style: str,  # "stahlhelm", "riot", "recon", "sallet", "demon_helm"
    bulk: float = 1.0,
    bone_tag: int = -1,
) -> None:
    """True closed-crown Catmull-Clark subdivided polygonal combat helmet (zero forehead seams or sphere heads!)."""
    hx, hy, hz = head
    # Closed 360-degree polygonal helmet crown + brow ridge + flared neck/cheek skirt!
    if style == "stahlhelm":
        rings_spec = [
            # (py, rx, rz_back, rz_front, dz, brow_lift, crest)
            (hy + 0.138, 0.042 * bulk, 0.048 * bulk, 0.048 * bulk, -0.005, 0.000, 0.004),
            (hy + 0.105, 0.095 * bulk, 0.110 * bulk, 0.108 * bulk, -0.004, 0.000, 0.006),
            (hy + 0.048, 0.110 * bulk, 0.125 * bulk, 0.124 * bulk, 0.002, 0.005, 0.008),
            (hy - 0.002, 0.124 * bulk, 0.134 * bulk, 0.136 * bulk, -0.006, 0.036, 0.006),
            (hy - 0.056, 0.136 * bulk, 0.140 * bulk, 0.102 * bulk, -0.024, 0.072, 0.000),
        ]
    elif style in ("sallet", "demon_helm"):
        rings_spec = [
            (hy + 0.158, 0.036 * bulk, 0.052 * bulk, 0.052 * bulk, -0.005, 0.000, 0.022),
            (hy + 0.115, 0.096 * bulk, 0.118 * bulk, 0.116 * bulk, -0.005, 0.000, 0.020),
            (hy + 0.048, 0.112 * bulk, 0.134 * bulk, 0.132 * bulk, 0.002, 0.004, 0.016),
            (hy - 0.014, 0.118 * bulk, 0.144 * bulk, 0.134 * bulk, -0.010, 0.034, 0.008),
            (hy - 0.072, 0.126 * bulk, 0.154 * bulk, 0.112 * bulk, -0.028, 0.068, 0.000),
        ]
    else:  # "riot" (Enforcer) or "recon" (Player)
        rings_spec = [
            (hy + 0.145, 0.044 * bulk, 0.052 * bulk, 0.052 * bulk, -0.002, 0.000, 0.010),
            (hy + 0.110, 0.100 * bulk, 0.118 * bulk, 0.116 * bulk, -0.002, 0.000, 0.012),
            (hy + 0.048, 0.114 * bulk, 0.130 * bulk, 0.130 * bulk, 0.004, 0.002, 0.010),
            (hy - 0.010, 0.116 * bulk, 0.132 * bulk, 0.128 * bulk, 0.002, 0.028, 0.004),
            (hy - 0.064, 0.108 * bulk, 0.124 * bulk, 0.105 * bulk, -0.012, 0.058, 0.000),
        ]

    sides = 14
    bm_h = bmesh.new()
    v_rings = []
    for py, rx, rzb, rzf, dz, brow_lift, crest in rings_spec:
        rv = []
        for j in range(sides):
            ang = (j / sides) * math.tau  # ang=0 -> +Z (front), ang=pi -> -Z (back)
            ca, sa = math.cos(ang), math.sin(ang)
            rz = rzf if ca >= 0.0 else rzb
            front_w = max(0.0, ca) ** 2.0
            ridge_w = max(0.0, 1.0 - abs(sa) * 2.8)
            vy = py + brow_lift * front_w + crest * ridge_w
            rv.append(bm_h.verts.new((hx + sa * rx, vy, hz + dz + ca * rz)))
        v_rings.append(rv)
    for r in range(len(v_rings) - 1):
        r0, r1 = v_rings[r], v_rings[r + 1]
        for j in range(sides):
            jn = (j + 1) % sides
            # Leave front face portal open on bottom strip (`r == 3` where `cos(ang) > 0.45`) so visor/mask sits recessed!
            if r == len(v_rings) - 2:
                ang_m = ((j + 0.5) / sides) * math.tau
                if math.cos(ang_m) > 0.48:
                    continue
            bm_h.faces.new((r0[j], r1[j], r1[jn], r0[jn])).smooth = True
    c_top = bm_h.verts.new((hx, rings_spec[0][0] + 0.014, hz - 0.005))
    for j in range(sides):
        jn = (j + 1) % sides
        bm_h.faces.new((c_top, v_rings[0][jn], v_rings[0][j])).smooth = True
    _merge_subsurf_object(
        bm_out, mat_layer, bone_layer, bm_h,
        outer_mat=MAT_ARMOR_PRI, inner_mat=MAT_ARMOR_SEC,
        bone_tag=bone_tag, subdiv_levels=1, thickness=0.012,
    )

    def _tag_verts(verts):
        if bone_layer is not None:
            for v in verts:
                if v.is_valid:
                    v[bone_layer] = bone_tag

    if style == "stahlhelm":
        # Contoured polygonal respirator faceplate + angled cheek filter canisters + recessed sinister optical lenses
        mask_grid = [
            [(hx - 0.068, hy + 0.015, hz + 0.068), (hx, hy + 0.022, hz + 0.105), (hx + 0.068, hy + 0.015, hz + 0.068)],
            [(hx - 0.072, hy - 0.032, hz + 0.072), (hx, hy - 0.028, hz + 0.126), (hx + 0.072, hy - 0.032, hz + 0.072)],
            [(hx - 0.052, hy - 0.075, hz + 0.060), (hx, hy - 0.078, hz + 0.104), (hx + 0.052, hy - 0.075, hz + 0.060)],
        ]
        add_subsurf_quad_patch(bm_out, mat_layer, bone_layer, mask_grid, MAT_ARMOR_SEC, bone_tag=bone_tag, thickness=0.010, subdiv_levels=2)
        for s in (-1.0, 1.0):
            _tag_verts(add_cylinder(
                bm_out, mat_layer,
                (hx + s * 0.048, hy - 0.045, hz + 0.095),
                (hx + s * 0.078, hy - 0.072, hz + 0.128),
                0.026, 0.028, MAT_ARMOR_SEC, sides=12,
            ))
            # Recessed angled glowing optical lenses tucked under the Stahlhelm brow!
            _tag_verts(add_ellipsoid(
                bm_out, mat_layer,
                (hx + s * 0.040, hy + 0.020, hz + 0.098),
                (0.023, 0.013, 0.014), MAT_GLOW_EYE,
                rot_euler=(0.0, s * 0.25, -s * 0.14), segments=10, rings=6,
            ))
    elif style in ("riot", "recon"):
        # Wrap-around curved polygonal faceplate + recessed narrow glowing tactical visor slit
        visor_grid = [
            [(hx - 0.092 * bulk, hy + 0.034, hz + 0.048), (hx - 0.048 * bulk, hy + 0.032, hz + 0.108), (hx, hy + 0.030, hz + 0.122), (hx + 0.048 * bulk, hy + 0.032, hz + 0.108), (hx + 0.092 * bulk, hy + 0.034, hz + 0.048)],
            [(hx - 0.088 * bulk, hy + 0.002, hz + 0.052), (hx - 0.046 * bulk, hy + 0.004, hz + 0.112), (hx, hy + 0.005, hz + 0.126), (hx + 0.046 * bulk, hy + 0.004, hz + 0.112), (hx + 0.088 * bulk, hy + 0.002, hz + 0.052)],
        ]
        add_subsurf_quad_patch(bm_out, mat_layer, bone_layer, visor_grid, MAT_GLOW_EYE, bone_tag=bone_tag, thickness=0.008, subdiv_levels=2)
        chin_grid = [
            [(hx - 0.086 * bulk, hy - 0.002, hz + 0.050), (hx, hy - 0.004, hz + 0.124), (hx + 0.086 * bulk, hy - 0.002, hz + 0.050)],
            [(hx - 0.068 * bulk, hy - 0.068, hz + 0.045), (hx, hy - 0.072, hz + 0.106), (hx + 0.068 * bulk, hy - 0.068, hz + 0.045)],
        ]
        add_subsurf_quad_patch(bm_out, mat_layer, bone_layer, chin_grid, MAT_ARMOR_SEC, bone_tag=bone_tag, thickness=0.012, subdiv_levels=2)
    else:  # "sallet" or "demon_helm"
        # Sharp pointed Gothic bevor / visor plate with narrow glowing eye slit
        bevor_grid = [
            [(hx - 0.088 * bulk, hy + 0.012, hz + 0.055), (hx, hy + 0.008, hz + 0.138), (hx + 0.088 * bulk, hy + 0.012, hz + 0.055)],
            [(hx - 0.072 * bulk, hy - 0.065, hz + 0.048), (hx, hy - 0.078, hz + 0.118), (hx + 0.072 * bulk, hy - 0.065, hz + 0.048)],
        ]
        add_subsurf_quad_patch(bm_out, mat_layer, bone_layer, bevor_grid, MAT_ARMOR_PRI, bone_tag=bone_tag, thickness=0.012, subdiv_levels=2)
        slit_grid = [
            [(hx - 0.076 * bulk, hy + 0.032, hz + 0.072), (hx, hy + 0.028, hz + 0.134), (hx + 0.076 * bulk, hy + 0.032, hz + 0.072)],
            [(hx - 0.074 * bulk, hy + 0.014, hz + 0.074), (hx, hy + 0.011, hz + 0.136), (hx + 0.074 * bulk, hy + 0.014, hz + 0.074)],
        ]
        add_subsurf_quad_patch(bm_out, mat_layer, bone_layer, slit_grid, MAT_GLOW_EYE, bone_tag=bone_tag, thickness=0.006, subdiv_levels=1)


# ---------------------------------------------------------------------------
# Sharp Multi-Joint Skeleton with Left/Right Sign Isolation & Dedicated Weapon Bone
# ---------------------------------------------------------------------------
BONE_TAG_AUTO = -1
BONE_TAG_WEAPON_R = 1
BONE_TAG_WEAPON_L = 2
BONE_TAG_HEAD = 3
BONE_TAG_CHEST = 4


class SharpBipedRig:
    """Hierarchical multi-joint rig with strict left/right limb isolation and rigid weapon bone attachment."""

    def __init__(self, rest_pos: np.ndarray, vert_tags) -> None:
        self.rest_pos = rest_pos
        if isinstance(vert_tags, tuple):
            src_coords, src_tags = vert_tags
            from mathutils.kdtree import KDTree
            kd = KDTree(len(src_coords))
            for i, pt in enumerate(src_coords):
                kd.insert(Vector((float(pt[0]), float(pt[1]), float(pt[2]))), i)
            kd.balance()
            mapped = np.empty(len(rest_pos), dtype=np.int32)
            for i, pt in enumerate(rest_pos):
                _co, idx, _d = kd.find(Vector((float(pt[0]), float(pt[1]), float(pt[2]))))
                mapped[i] = src_tags[idx]
            self.vert_tags = mapped
        else:
            self.vert_tags = vert_tags
        self.bones: list[dict] = []
        self.index_by_name: dict[str, int] = {}
        self.weights: np.ndarray | None = None

    def add_bone(
        self,
        name: str,
        parent: str | None,
        pivot: tuple[float, float, float],
        tip: tuple[float, float, float],
        radius: float,
        gain: float = 1.0,
        side: int = 0,          # +1: left (+X), -1: right (-X), 0: center
        only_tag: int | None = None,
    ) -> None:
        p_idx = self.index_by_name[parent] if parent is not None else -1
        idx = len(self.bones)
        self.index_by_name[name] = idx
        self.bones.append({
            "name": name,
            "parent": p_idx,
            "pivot": np.array(pivot, dtype=np.float32),
            "tip": np.array(tip, dtype=np.float32),
            "radius": radius,
            "gain": gain,
            "side": side,
            "only_tag": only_tag,
        })

    def finalize_weights(self) -> None:
        n_v = len(self.rest_pos)
        b_count = len(self.bones)
        w_mat = np.zeros((n_v, b_count), dtype=np.float32)

        px = self.rest_pos[:, 0]
        py = self.rest_pos[:, 1]
        for idx, b in enumerate(self.bones):
            if b["only_tag"] is not None:
                continue
            w = _segment_weight(self.rest_pos, b["pivot"], b["tip"], b["radius"]) * b["gain"]
            if b["side"] > 0:
                # Isolate left (+X) limbs from right (-X) vertices!
                w *= sb.smoothstep_np(-0.025, 0.035, px)
            elif b["side"] < 0:
                w *= sb.smoothstep_np(-0.025, 0.035, -px)
            # Prevent arm bones from grabbing upper thighs (`py < 0.86`) and leg bones from grabbing hands (`py > 0.96`)
            if b["name"].startswith(("arm_", "forearm_")):
                w *= sb.smoothstep_np(0.78, 0.94, py)
            elif b["name"].startswith(("thigh_", "shin_")):
                w *= sb.smoothstep_np(1.02, 0.88, py)
            w_mat[:, idx] = w

        w_mat = w_mat ** 2.15
        w_sum = np.maximum(np.sum(w_mat, axis=1, keepdims=True), 1e-8)
        w_mat = w_mat / w_sum

        # Explicit rigid tags (weapons, helmet shells, cuirass plates) bind 100% cleanly without rubbery shear!
        tag_map = {
            BONE_TAG_WEAPON_R: "weapon_R",
            BONE_TAG_WEAPON_L: "weapon_L",
            BONE_TAG_HEAD: "head",
            BONE_TAG_CHEST: "chest",
        }
        for tag_val, b_name in tag_map.items():
            if b_name in self.index_by_name:
                b_idx = self.index_by_name[b_name]
                mask = self.vert_tags == tag_val
                if np.any(mask):
                    w_mat[mask, :] = 0.0
                    w_mat[mask, b_idx] = 1.0

        self.weights = w_mat.astype(np.float32)

    def evaluate(
        self,
        pos: np.ndarray,
        nrm: np.ndarray,
        rotations: dict[str, tuple[float, float, float]],
        translations: dict[str, tuple[float, float, float]] | None = None,
        ground_clamp: bool = True,
        floor_collapse: float = 0.0,
    ) -> tuple[np.ndarray, np.ndarray]:
        assert self.weights is not None
        b_count = len(self.bones)
        world_m = [np.eye(4, dtype=np.float32) for _ in range(b_count)]
        world_r = [np.eye(3, dtype=np.float32) for _ in range(b_count)]

        for idx, b in enumerate(self.bones):
            rx, ry, rz = rotations.get(b["name"], (0.0, 0.0, 0.0))
            tx, ty, tz = (translations or {}).get(b["name"], (0.0, 0.0, 0.0))
            r_loc = _rot_mat(rx, ry, rz)
            piv = b["pivot"]
            loc = np.eye(4, dtype=np.float32)
            loc[:3, :3] = r_loc
            loc[:3, 3] = piv + np.array([tx, ty, tz], dtype=np.float32) - (r_loc @ piv)

            p_idx = b["parent"]
            world_m[idx] = (world_m[p_idx] @ loc) if p_idx >= 0 else loc
            world_r[idx] = world_m[idx][:3, :3]

        out_pos = np.zeros_like(pos, dtype=np.float32)
        out_nrm = np.zeros_like(nrm, dtype=np.float32)
        for idx in range(b_count):
            w = self.weights[:, idx : idx + 1]
            m = world_m[idx]
            r = world_r[idx]
            out_pos += w * ((pos @ r.T) + m[:3, 3][None, :])
            out_nrm += w * (nrm @ r.T)

        if ground_clamp:
            min_y = float(out_pos[:, 1].min())
            out_pos[:, 1] -= min_y

        n_len = np.linalg.norm(out_nrm, axis=1, keepdims=True)
        out_nrm = np.where(n_len > 1e-8, out_nrm / np.maximum(n_len, 1e-8), nrm)
        return out_pos, out_nrm


# ---------------------------------------------------------------------------
# Sculpted Anatomical Humanoid Base + Polygonal Weapons
# ---------------------------------------------------------------------------
def build_humanoid_core(
    name: str,
    *,
    height_scale: float = 1.0,
    bulk: float = 1.0,
    hunch: float = 0.0,
    head_r: tuple[float, float, float] = (0.098, 0.118, 0.108),
    arm_pose: str = "rifle",  # "rifle", "sword", "dual", "zombie"
    core_mat: int = MAT_CLOTH_UND,
    target_core_faces: int = 2200,
) -> tuple[bpy.types.Object, dict[str, tuple[float, float, float]]]:
    """Sculpt an athletic, dynamically posed humanoid body (staggered combat stance, real muscle & cloth folds)."""
    sb.reset_scene()
    mb, mb_obj = sb.new_metaball(name + "Meta", resolution=0.014)

    hs = height_scale
    pelvis = (0.0, 0.87 * hs, -0.01)
    waist = (0.0, 1.03 * hs, 0.00 + hunch * 0.3)
    chest = (0.0, 1.25 * hs, 0.02 + hunch * 0.7)
    neck = (0.0, 1.43 * hs, 0.03 + hunch * 0.9)
    head = (0.0, 1.56 * hs - hunch * 0.16, 0.05 + hunch * 1.12)

    sb.add_meta_ellipsoid(mb, pelvis, (0.148 * bulk, 0.108 * hs, 0.118 * bulk), stiffness=2.0)
    sb.add_meta_capsule(mb, pelvis, waist, 0.116 * bulk, stiffness=2.0)
    sb.add_meta_ellipsoid(mb, chest, (0.185 * bulk, 0.175 * hs, 0.136 * bulk), stiffness=2.0)
    sb.add_meta_capsule(mb, chest, neck, 0.068 * bulk, stiffness=2.0)
    sb.add_meta_ellipsoid(mb, head, head_r, stiffness=2.0)

    joints: dict[str, tuple[float, float, float]] = {
        "pelvis": pelvis, "waist": waist, "chest": chest, "neck": neck, "head": head,
    }

    # Dynamic staggered combat stance (left foot slightly forward, right foot braced slightly back, subtle knee flex!)
    for tag, s in (("L", 1.0), ("R", -1.0)):
        z_stride = 0.055 if tag == "L" else -0.055
        hip = (s * 0.115 * bulk, 0.84 * hs, -0.01 + z_stride * 0.25)
        knee = (s * 0.142 * bulk, 0.46 * hs, 0.045 + z_stride * 0.75)
        ank = (s * 0.152 * bulk, 0.10 * hs, -0.015 + z_stride)
        sb.add_meta_capsule(mb, pelvis, hip, 0.084 * bulk, stiffness=2.0)
        sb.add_meta_capsule(mb, hip, knee, 0.088 * bulk, stiffness=2.0)
        sb.add_meta_ellipsoid(mb, ((hip[0] + knee[0]) * 0.5, (hip[1] + knee[1]) * 0.5 + 0.02, (hip[2] + knee[2]) * 0.5 + 0.015),
                              (0.082 * bulk, 0.145 * hs, 0.086 * bulk), stiffness=2.05)  # quad muscle belly
        sb.add_meta_capsule(mb, knee, ank, 0.068 * bulk, stiffness=2.0)
        sb.add_meta_ellipsoid(mb, (knee[0], knee[1] - 0.12 * hs, knee[2] - 0.022),
                              (0.064 * bulk, 0.095 * hs, 0.068 * bulk), stiffness=2.05)  # gastrocnemius calf muscle
        joints[f"hip_{tag}"] = hip
        joints[f"knee_{tag}"] = knee
        joints[f"ank_{tag}"] = ank

    # Arms positioned naturally by combat archetype
    for tag, s in (("L", 1.0), ("R", -1.0)):
        sh = (s * 0.232 * bulk, 1.33 * hs, 0.00 + hunch * 0.6)
        if arm_pose == "rifle":
            if tag == "R":  # trigger hand (-X = character's right)
                el = (s * 0.275 * bulk, 1.08 * hs, 0.05)
                wr = (-0.085 * bulk, 1.11 * hs, 0.26)
            else:           # foregrip hand (+X = character's left)
                el = (s * 0.235 * bulk, 1.07 * hs, 0.16)
                wr = (-0.015 * bulk, 1.13 * hs, 0.46)
        elif arm_pose == "sword":
            if tag == "R":
                el = (s * 0.315 * bulk, 1.10 * hs, 0.06)
                wr = (s * 0.235 * bulk, 1.04 * hs, 0.33)
            else:
                el = (s * 0.295 * bulk, 1.12 * hs, 0.10)
                wr = (s * 0.175 * bulk, 1.15 * hs, 0.31)
        elif arm_pose == "dual":
            el = (s * 0.335 * bulk, 1.08 * hs, 0.06)
            wr = (s * 0.285 * bulk, 1.00 * hs, 0.33)
        else:  # zombie asymmetric reaching claws
            el = (s * 0.245 * bulk, (1.13 + 0.04 * s) * hs, 0.16 + 0.04 * s)
            wr = (s * 0.185 * bulk, (1.10 + 0.05 * s) * hs, 0.42 + 0.05 * s)

        sb.add_meta_capsule(mb, (s * 0.115 * bulk, 1.32 * hs, 0.01 + hunch * 0.6), sh, 0.072 * bulk, stiffness=2.0)
        sb.add_meta_capsule(mb, sh, el, 0.068 * bulk, stiffness=2.0)
        sb.add_meta_capsule(mb, el, wr, 0.056 * bulk, stiffness=2.0)
        sb.add_meta_ellipsoid(mb, wr, (0.045 * bulk, 0.042 * bulk, 0.054 * bulk), stiffness=2.1)
        joints[f"sh_{tag}"] = sh
        joints[f"el_{tag}"] = el
        joints[f"wr_{tag}"] = wr

    def sculpt_fn(c: np.ndarray, _n: np.ndarray) -> np.ndarray:
        x, y, z = c[:, 0], c[:, 1], c[:, 2]
        # Realistic diagonal cloth tension folds on sleeves & trousers + anatomical muscle definition
        folds = 0.0042 * np.sin(y * 42.0 + np.sin(x * 19.0 + z * 17.0) * 2.4)
        musc = 0.0032 * (sb.ridged3_np(x * 10.0, y * 10.0, z * 10.0, octaves=3) - 0.36)
        return (folds + musc).astype(np.float32)

    core_obj = sb.remesh_metaball(mb, mb_obj, voxel_size=0.013, target_faces=target_core_faces, sculpt_fn=sculpt_fn)
    bm = bmesh.new()
    bm.from_mesh(core_obj.data)
    ml = bm.faces.layers.int.new("mat_id")
    bl = bm.verts.layers.int.new("bone_tag")
    for v in bm.verts:
        v[bl] = BONE_TAG_AUTO
    for f in bm.faces:
        f[ml] = core_mat
    bm.to_mesh(core_obj.data)
    bm.free()
    core_obj.data.update()
    return core_obj, joints


def _tag_new_verts(bm: bmesh.types.BMesh, bl, start_idx: int, tag: int) -> None:
    bm.verts.ensure_lookup_table()
    for i in range(start_idx, len(bm.verts)):
        bm.verts[i][bl] = tag


def add_polygonal_rifle(
    bm: bmesh.types.BMesh,
    ml,
    bl,
    j: dict[str, tuple[float, float, float]],
    *,
    heavy_plasma: bool = False,
) -> None:
    """Build a detailed polygonal rifle / heavy plasma carbine bound 100% cleanly to `BONE_TAG_WEAPON_R`."""
    start_v = len(bm.verts)
    rx, ry, rz = j["wr_R"]
    lx, ly, lz = j["wr_L"]
    gx = (rx + lx) * 0.5
    gy = (ry + ly) * 0.5 + 0.032

    # Polygonal hexagonal receiver + buttstock tucked toward right shoulder + angled box magazine + shrouded barrel
    rec_prof = [(-0.028, -0.042), (-0.032, 0.0), (-0.020, 0.044), (0.020, 0.044), (0.032, 0.0), (0.028, -0.042)]
    rec_rings = []
    for zv, sc in ((rz - 0.06, 0.88), (rz + 0.02, 1.0), (lz + 0.08, 1.0), (lz + 0.14, 0.86)):
        rec_rings.append([(gx + px * sc, gy + py * sc, zv) for (px, py) in rec_prof])
    add_subsurf_lofted_tube(bm, ml, bl, rec_rings, MAT_ARMOR_SEC, bone_tag=BONE_TAG_WEAPON_R, subdiv_levels=1)

    # Buttstock extending back from receiver toward right shoulder
    stock_rings = [
        [(rx - 0.015 + px * 0.55, ry - 0.01 + py * 0.95, rz - 0.22) for (px, py) in rec_prof],
        [(gx + px * 0.72, gy - 0.008 + py * 0.75, rz - 0.05) for (px, py) in rec_prof],
    ]
    add_subsurf_lofted_tube(bm, ml, bl, stock_rings, MAT_ARMOR_SEC, bone_tag=BONE_TAG_WEAPON_R, subdiv_levels=1)

    # Angled curved magazine & pistol grip
    start_v = len(bm.verts)
    add_beveled_box(bm, ml, (gx, gy - 0.088, (rz + lz) * 0.5 + 0.02), (0.032, 0.115, 0.062), MAT_ARMOR_SEC, bevel=0.006, rot_euler=(0.24, 0.0, 0.0))
    if heavy_plasma:
        for s in (-1.0, 1.0):
            add_cylinder(bm, ml, (gx + s * 0.022, gy + 0.01, lz + 0.06), (gx + s * 0.022, gy + 0.01, lz + 0.44), 0.019, 0.017, MAT_CHROME_BLADE, sides=12)
        add_cylinder(bm, ml, (gx, gy + 0.028, rz + 0.04), (gx, gy + 0.028, lz + 0.36), 0.012, 0.010, MAT_GLOW_EYE, sides=10)
    else:
        add_cylinder(bm, ml, (gx, gy + 0.018, lz + 0.06), (gx, gy + 0.018, lz + 0.46), 0.018, 0.016, MAT_CHROME_BLADE, sides=14)
        add_cylinder(bm, ml, (gx, gy - 0.014, lz + 0.04), (gx, gy - 0.014, lz + 0.34), 0.015, 0.015, MAT_ARMOR_SEC, sides=12)
    _tag_new_verts(bm, bl, start_v, BONE_TAG_WEAPON_R)


def equip_tactical_trooper(
    bm: bmesh.types.BMesh,
    ml,
    bl,
    j: dict[str, tuple[float, float, float]],
    *,
    archetype: str,  # "player", "soldier", "enforcer"
    hs: float = 1.0,
    bulk: float = 1.0,
) -> None:
    """Equip Player, Soldier, or Enforcer with contoured SUBSURF armour, coat/harness, boots, helmet & rifle."""
    helm_style = "stahlhelm" if archetype == "soldier" else ("riot" if archetype == "enforcer" else "recon")
    add_contoured_cuirass(
        bm, ml, bl, j["chest"], j["waist"],
        bulk=bulk, hs=hs,
        mat_front=MAT_ARMOR_PRI,
        mat_back=MAT_ARMOR_SEC,
        fluted_keel=0.018 if archetype != "soldier" else 0.010,
        bone_tag=BONE_TAG_AUTO,
    )

    # Soldier gets a contoured greatcoat tail / tactical belt skirt around the hips; Enforcer gets heavy tasset plates
    px_j, py_j, pz_j = j["pelvis"]
    if archetype == "soldier":
        coat_grid = []
        for r, (py, flare) in enumerate(((py_j + 0.09, 1.0), (py_j - 0.04, 1.12), (py_j - 0.20, 1.26))):
            row = []
            for c in range(9):
                t = (c / 8.0) * 2.0 - 1.0  # -1..+1 wrapping around back and flanks
                ang = t * 0.78 * math.pi
                row.append((px_j + math.sin(ang) * 0.165 * bulk * flare, py, pz_j - math.cos(ang) * 0.135 * bulk * flare))
            coat_grid.append(row)
        add_subsurf_quad_patch(bm, ml, bl, coat_grid, MAT_CLOTH_UND, inner_mat=MAT_ARMOR_SEC, thickness=0.012, subdiv_levels=2)

    # Contoured shoulder pauldrons, wrap-around thigh cuisses, knee cops, shin greaves & polygonal combat boots!
    for tag, s in (("L", 1.0), ("R", -1.0)):
        add_contoured_pauldron(
            bm, ml, bl, j[f"sh_{tag}"], s,
            bulk=bulk,
            mat_id=MAT_ARMOR_PRI if (archetype != "soldier" or tag == "L") else MAT_ARMOR_SEC,
            flare=0.035 if archetype == "enforcer" else 0.018,
        )
        add_wrap_armor_shell(
            bm, ml, bl, j[f"hip_{tag}"], j[f"knee_{tag}"],
            (s * 0.45, 0.0, 0.88),
            [(0.18, 0.078 * bulk, 0.088 * bulk), (0.52, 0.074 * bulk, 0.085 * bulk), (0.82, 0.064 * bulk, 0.075 * bulk)],
            arc_span=2.1,
            mat_id=MAT_ARMOR_PRI if archetype != "soldier" else MAT_CLOTH_UND,
            keel_ridge=0.010,
        )
        # Contoured polygonal shin greave
        add_wrap_armor_shell(
            bm, ml, bl, j[f"knee_{tag}"], j[f"ank_{tag}"],
            (s * 0.15, 0.0, 0.98),
            [(0.05, 0.068 * bulk, 0.082 * bulk), (0.45, 0.066 * bulk, 0.078 * bulk), (0.85, 0.058 * bulk, 0.068 * bulk)],
            arc_span=2.3,
            mat_id=MAT_ARMOR_PRI if archetype != "soldier" else MAT_ARMOR_SEC,
            keel_ridge=0.014,
        )
        # Forearm bracer
        add_wrap_armor_shell(
            bm, ml, bl, j[f"el_{tag}"], j[f"wr_{tag}"],
            (s * 0.65, 0.25, 0.70),
            [(0.15, 0.058 * bulk, 0.064 * bulk), (0.82, 0.048 * bulk, 0.054 * bulk)],
            arc_span=2.2,
            mat_id=MAT_ARMOR_SEC,
            keel_ridge=0.008,
        )
        add_polygonal_boot(bm, ml, bl, j[f"ank_{tag}"], yaw_rad=-s * 0.18, bulk=bulk, mat_upper=MAT_ARMOR_SEC, bone_tag=BONE_TAG_AUTO)

    # Dorsal power-pack canisters on Enforcer (NO giant glowing chest button!)
    if archetype == "enforcer":
        cx, cy, cz = j["chest"]
        sv = len(bm.verts)
        for s in (-1.0, 1.0):
            add_cylinder(bm, ml, (cx + s * 0.085, cy - 0.06, cz - 0.175), (cx + s * 0.085, cy + 0.17, cz - 0.175), 0.048, 0.045, MAT_BRASS_GOLD, sides=14)
            add_cylinder(bm, ml, (cx + s * 0.085, cy + 0.17, cz - 0.175), (cx + s * 0.085, cy + 0.20, cz - 0.175), 0.040, 0.032, MAT_ARMOR_SEC, sides=14)
        _tag_new_verts(bm, bl, sv, BONE_TAG_CHEST)

    add_polygonal_helmet(bm, ml, bl, j["head"], style=helm_style, bulk=bulk, bone_tag=BONE_TAG_HEAD)
    add_polygonal_rifle(bm, ml, bl, j, heavy_plasma=(archetype == "enforcer"))


def finalize_character(core_obj: bpy.types.Object, bm: bmesh.types.BMesh, target_tris: int = 3300) -> tuple[bpy.types.Object, np.ndarray]:
    """Triangulate, collapse-decimate cleanly while preserving vertex `bone_tag` via nearest-vertex KD transfer."""
    bmesh.ops.triangulate(bm, faces=bm.faces[:])
    bm.verts.ensure_lookup_table()
    bl = bm.verts.layers.int.get("bone_tag")
    pre_coords = np.array([[v.co.x, v.co.y, v.co.z] for v in bm.verts], dtype=np.float32)
    pre_tags = np.array([v[bl] if bl is not None else BONE_TAG_AUTO for v in bm.verts], dtype=np.int32)

    bm.to_mesh(core_obj.data)
    bm.free()
    core_obj.data.update()

    if len(core_obj.data.polygons) > target_tris:
        bpy.context.view_layer.objects.active = core_obj
        core_obj.select_set(True)
        dec = core_obj.modifiers.new("Dec", "DECIMATE")
        dec.decimate_type = "COLLAPSE"
        dec.ratio = max(0.14, target_tris / float(len(core_obj.data.polygons)))
        bpy.ops.object.modifier_apply(modifier=dec.name)

    me = core_obj.data
    coords = np.empty(len(me.vertices) * 3, dtype=np.float32)
    me.vertices.foreach_get("co", coords)
    coords = coords.reshape((-1, 3))

    # Nearest-neighbour lookup from pre-decimated vertices preserves exact `bone_tag` on every weapon/helmet vertex!
    from mathutils.kdtree import KDTree
    kd = KDTree(len(pre_coords))
    for i, pt in enumerate(pre_coords):
        kd.insert(Vector((float(pt[0]), float(pt[1]), float(pt[2]))), i)
    kd.balance()
    post_tags = np.empty(len(coords), dtype=np.int32)
    for i, pt in enumerate(coords):
        _co, idx, _dist = kd.find(Vector((float(pt[0]), float(pt[1]), float(pt[2]))))
        post_tags[i] = pre_tags[idx]

    min_y = float(coords[:, 1].min())
    coords[:, 1] -= min_y
    me.vertices.foreach_set("co", coords.ravel())
    me.update()
    return core_obj, (coords.copy(), post_tags)


def make_biped_rig(
    rest_pos: np.ndarray,
    vert_tags: np.ndarray,
    j: dict[str, tuple[float, float, float]],
    arm_mode: str = "rifle",
) -> SharpBipedRig:
    rig = SharpBipedRig(rest_pos, vert_tags)
    rig.add_bone("pelvis", None, j["pelvis"], j["waist"], 0.20, gain=1.15)
    rig.add_bone("chest", "pelvis", j["waist"], j["neck"], 0.25, gain=1.30)
    rig.add_bone("head", "chest", j["neck"], (j["head"][0], j["head"][1] + 0.16, j["head"][2]), 0.18, gain=1.55)

    for tag, s_i in (("L", 1), ("R", -1)):
        rig.add_bone(f"arm_{tag}", "chest", j[f"sh_{tag}"], j[f"el_{tag}"], 0.14, gain=1.45, side=s_i)
        rig.add_bone(f"forearm_{tag}", f"arm_{tag}", j[f"el_{tag}"], j[f"wr_{tag}"], 0.14, gain=1.60, side=s_i)

    rig.add_bone("weapon_R", "forearm_R", j["wr_R"], (j["wr_R"][0], j["wr_R"][1], j["wr_R"][2] + 0.45), 0.10, only_tag=BONE_TAG_WEAPON_R)
    rig.add_bone("weapon_L", "forearm_L", j["wr_L"], (j["wr_L"][0], j["wr_L"][1], j["wr_L"][2] + 0.45), 0.10, only_tag=BONE_TAG_WEAPON_L)

    for tag, s_i in (("L", 1), ("R", -1)):
        rig.add_bone(f"thigh_{tag}", "pelvis", j[f"hip_{tag}"], j[f"knee_{tag}"], 0.15, gain=1.50, side=s_i)
        rig.add_bone(f"shin_{tag}", f"thigh_{tag}", j[f"knee_{tag}"], (j[f"ank_{tag}"][0], 0.02, j[f"ank_{tag}"][2] + 0.08), 0.15, gain=1.65, side=s_i)

    rig.finalize_weights()
    return rig


def make_biped_animator(
    rig: SharpBipedRig,
    clips: dict[str, tuple[int, int]],
    *,
    arm_mode: str = "rifle",
    attack_style: str = "shoot",   # "shoot", "slash", "lob", "throw"
    death_style: str = "forward_sprawl",  # "forward_sprawl", "side_crumple", "back_twist"
    stride_scale: float = 1.0,
    char_label: str = "biped",
):
    def which_clip(f: int) -> tuple[str, int, int]:
        for cname, (first, count) in clips.items():
            if first <= f < first + count:
                return cname, f - first, count
        return "stand", 0, 1

    def deform(frame: int, rest_pos: np.ndarray, rest_nrm: np.ndarray):
        cname, k, count = which_clip(frame)
        rot: dict[str, tuple[float, float, float]] = {}
        trn: dict[str, tuple[float, float, float]] = {}
        floor_collapse = 0.0

        if cname == "stand":
            ph = (k / max(1, count)) * math.tau
            b = math.sin(ph)
            trn["pelvis"] = (0.0, 0.012 * b, 0.0)
            rot["chest"] = (0.03 * b, 0.05 * math.sin(ph + 0.6), 0.0)
            rot["head"] = (-0.03 * b, 0.10 * math.sin(ph), 0.0)
            rot["arm_L"] = (0.03 * b, 0.0, 0.0)
            rot["arm_R"] = (0.03 * b if arm_mode == "rifle" else -0.04 * b, 0.0, 0.0)

        elif cname in ("walk", "run"):
            run = cname == "run"
            ph = (k / max(1, count)) * math.tau
            s, c = math.sin(ph), math.cos(ph)
            leg_a = (0.64 if run else 0.38) * stride_scale
            lean = 0.18 if run else 0.07
            trn["pelvis"] = (0.022 * s, (0.050 if run else 0.025) * abs(c), 0.0)
            rot["pelvis"] = (lean * 0.45, -0.12 * s, 0.04 * s)
            rot["chest"] = (lean, 0.14 * s, -0.03 * s)
            rot["head"] = (-lean * 0.75, -0.08 * s, 0.0)
            rot["thigh_L"] = (-leg_a * s, 0.0, 0.0)
            rot["shin_L"] = (max(0.0, leg_a * 0.95 * c), 0.0, 0.0)
            rot["thigh_R"] = (leg_a * s, 0.0, 0.0)
            rot["shin_R"] = (max(0.0, -leg_a * 0.95 * c), 0.0, 0.0)
            if arm_mode == "rifle":
                rot["arm_L"] = (-0.06 + 0.05 * abs(c), -0.08 * s, 0.0)
                rot["arm_R"] = (-0.06 + 0.05 * abs(c), -0.08 * s, 0.0)
            else:
                sw = 0.46 if run else 0.28
                rot["arm_L"] = (sw * s, 0.0, 0.0)
                rot["arm_R"] = (-sw * s, 0.0, 0.0)

        elif cname == "attack":
            u = k / max(1, count - 1)
            if attack_style == "shoot":
                kick = math.sin(min(1.0, max(0.0, (u - 0.16) / 0.46)) * math.pi)
                rot["chest"] = (-0.13 * kick, -0.10, 0.0)
                rot["head"] = (0.06 * kick, 0.08, 0.0)
                rot["arm_R"] = (-0.16 * kick, 0.0, 0.0)
                rot["arm_L"] = (-0.16 * kick, 0.0, 0.0)
            elif attack_style == "slash":
                if u < 0.38:
                    w = u / 0.38
                    rot["chest"] = (-0.18 * w, -0.34 * w, 0.0)
                    rot["arm_R"] = (-1.18 * w, -0.35 * w, 0.35 * w)
                    rot["forearm_R"] = (-0.35 * w, 0.0, 0.0)
                    rot["arm_L"] = (0.25 * w, 0.25 * w, 0.0)
                elif u < 0.75:
                    w = (u - 0.38) / 0.37
                    trn["pelvis"] = (0.0, -0.04 * w, 0.16 * math.sin(w * math.pi * 0.7))
                    rot["chest"] = (0.30 * w, 0.40 * w, 0.0)
                    rot["arm_R"] = (-1.18 + 1.98 * w, -0.35 + 0.75 * w, 0.35 - 0.55 * w)
                    rot["forearm_R"] = (-0.08, 0.0, 0.0)
                    rot["thigh_R"] = (-0.28 * w, 0.0, 0.0)
                else:
                    w = 1.0 - (u - 0.75) / 0.25
                    rot["chest"] = (0.22 * w, 0.28 * w, 0.0)
                    rot["arm_R"] = (0.65 * w, 0.30 * w, -0.15 * w)
            elif attack_style == "lob":
                kick = math.sin(min(1.0, u / 0.65) * math.pi)
                rot["chest"] = (-0.15 * kick, 0.14 * kick, 0.0)
                rot["arm_R"] = (-0.42 * kick, 0.0, 0.0)
                rot["arm_L"] = (0.24 * math.sin(u * math.tau * 2.0), 0.16, 0.0)
            else:  # Zombie visceral throw
                if u < 0.55:
                    w = u / 0.55
                    rot["chest"] = (-0.26 * w, -0.28 * w, 0.0)
                    rot["arm_R"] = (-0.98 * w, -0.20 * w, 0.25 * w)
                else:
                    w = (u - 0.55) / 0.45
                    s_w = math.sin(min(1.0, w * 1.4) * math.pi * 0.5)
                    rot["chest"] = (0.34 * s_w, 0.32 * s_w, 0.0)
                    rot["arm_R"] = (-0.98 + 1.68 * s_w, 0.25 * s_w, 0.0)

        elif cname == "pain":
            u = math.sin(((k + 1) / (count + 1)) * math.pi)
            trn["pelvis"] = (0.0, -0.04 * u, -0.09 * u)
            rot["pelvis"] = (-0.16 * u, 0.14 * u, 0.0)
            rot["chest"] = (-0.30 * u, -0.22 * u, 0.12 * u)
            rot["head"] = (-0.34 * u, 0.24 * u, -0.12 * u)
            rot["arm_L"] = (-0.32 * u, 0.18 * u, -0.20 * u)
            rot["arm_R"] = (-0.30 * u, -0.16 * u, 0.20 * u)

        elif cname == "death":
            # Pure multi-stage hierarchical bone ragdoll collapse (ZERO post-hack vertex separation -> ZERO stretched triangles!):
            # Stage 1 (0..0.38): violently shot -> knees buckle deeply, torso twists, off-hand releases gun
            # Stage 2 (0.38..1.0): full asymmetric sprawl onto floor plane Y = 0 with weapon flat on the deck!
            u = k / max(1, count - 1)
            buckle = math.sin(min(1.0, u / 0.40) * math.pi * 0.5) if u < 0.40 else (1.0 - min(1.0, (u - 0.40) / 0.52))
            fall = float(sb.smoothstep_np(0.14, 0.94, np.array([u], dtype=np.float32))[0])

            if death_style == "forward_sprawl":
                # Pitches face/chest-down (`pelvis rx = +1.55`), left leg drawn out to side & bent flat on floor, arms & weapon resting flat!
                trn["pelvis"] = (0.04 * fall, -0.76 * fall - 0.22 * buckle, 0.18 * fall)
                rot["pelvis"] = (1.55 * fall + 0.30 * buckle, 0.18 * fall, 0.20 * fall)
                rot["chest"] = (-0.06 * fall - 0.18 * buckle, -0.14 * fall, -0.12 * fall)
                rot["head"] = (-0.28 * fall, 0.58 * fall, 0.16 * fall)
                # Roll thigh_L around Y (`ry = -1.05`) so bending shin_L (`rx = +1.15`) folds knee horizontally along floor (+X), NOT into floor!
                rot["thigh_L"] = (-0.55 * buckle - 0.15 * fall, -1.05 * fall, -0.52 * fall)
                rot["shin_L"] = (1.15 * buckle + 1.05 * fall, 0.0, 0.0)
                rot["thigh_R"] = (-0.45 * buckle + 0.05 * fall, 0.45 * fall, 0.18 * fall)
                rot["shin_R"] = (0.95 * buckle + 0.32 * fall, 0.0, 0.0)
                # Lift arms from -Y_world (`+Z_chest`) up to horizontal floor plane (`rx = -1.42`) and roll weapon flat!
                rot["arm_L"] = (-1.38 * fall, 0.32 * fall, -0.45 * fall)
                rot["forearm_L"] = (-0.18 * fall, 0.0, -0.18 * fall)
                rot["arm_R"] = (-1.34 * fall, -0.36 * fall, 0.42 * fall)
                rot["forearm_R"] = (-0.16 * fall, 0.0, 0.22 * fall)
                rot["weapon_R"] = (-0.08 * fall, 0.08 * fall, 1.38 * fall)

            elif death_style == "side_crumple":
                # Heavy 3/4 prone-side collapse onto chest & right shoulder (`rx = +1.54, rz = +0.26`) — sword, shield, chainsaw & grenade cannon all lie horizontal on Y = 0!
                trn["pelvis"] = (-0.05 * fall, -0.78 * fall - 0.24 * buckle, 0.16 * fall)
                rot["pelvis"] = (1.54 * fall + 0.28 * buckle, -0.22 * fall, 0.26 * fall)
                rot["chest"] = (-0.06 * fall, 0.16 * fall, 0.10 * fall)
                rot["head"] = (-0.24 * fall, -0.54 * fall, 0.16 * fall)
                rot["thigh_L"] = (-0.58 * buckle - 0.18 * fall, -1.02 * fall, -0.48 * fall)
                rot["shin_L"] = (1.18 * buckle + 1.08 * fall, 0.0, 0.0)
                rot["thigh_R"] = (-0.45 * buckle + 0.06 * fall, 0.42 * fall, 0.18 * fall)
                rot["shin_R"] = (0.90 * buckle + 0.36 * fall, 0.0, 0.0)
                rot["arm_L"] = (-1.40 * fall, 0.30 * fall, -0.58 * fall)
                rot["forearm_L"] = (-0.16 * fall, 0.0, -0.18 * fall)
                rot["arm_R"] = (-1.52 * fall, -0.28 * fall, 0.56 * fall)
                rot["forearm_R"] = (-0.14 * fall, 0.0, 0.20 * fall)
                rot["weapon_R"] = (-0.06 * fall, 0.06 * fall, 1.32 * fall)
                rot["weapon_L"] = (-0.04 * fall, -0.08 * fall, -0.55 * fall)

            else:  # "back_twist"
                # Supine collapse onto back (`pelvis rx = -1.56, rz = -0.22`): chest relaxes onto deck, knees roll sideways flat onto floor, arms & gun splay wide onto floor!
                trn["pelvis"] = (0.05 * fall, -0.78 * fall - 0.20 * buckle, -0.18 * fall)
                rot["pelvis"] = (-1.56 * fall + 0.18 * buckle, 0.20 * fall, -0.20 * fall)
                rot["chest"] = (-0.06 * fall - 0.16 * buckle, -0.14 * fall, -0.08 * fall)
                rot["head"] = (0.12 * fall, -0.58 * fall, -0.14 * fall)
                # Roll thighs outward around Y (`ry = +-1.15`) so bent knees rest sideways on the floor (`max_Y ~ 0.34m`), NEVER pointing up!
                rot["thigh_L"] = (-0.45 * buckle + 0.06 * fall, 1.18 * fall, -0.36 * fall)
                rot["shin_L"] = (0.95 * buckle + 0.96 * fall, 0.0, 0.0)
                rot["thigh_R"] = (-0.40 * buckle + 0.04 * fall, -0.82 * fall, 0.24 * fall)
                rot["shin_R"] = (0.85 * buckle + 0.38 * fall, 0.0, 0.0)
                # Swing arms wide out to +-X and down onto the floor (`rx = +1.36` brings `+Z_chest` down to `-Z_world` horizontal, `rz` abducts out!)
                rot["arm_L"] = (1.34 * fall, 0.25 * fall, -0.92 * fall)
                rot["forearm_L"] = (0.14 * fall, 0.0, -0.18 * fall)
                rot["arm_R"] = (1.38 * fall, -0.28 * fall, 0.96 * fall)
                rot["forearm_R"] = (0.16 * fall, 0.0, 0.22 * fall)
                rot["weapon_R"] = (0.12 * fall, -0.10 * fall, 1.28 * fall)
                rot["weapon_L"] = (0.10 * fall, 0.10 * fall, -1.20 * fall)

        pos_out, nrm_out = rig.evaluate(
            rest_pos, rest_nrm, rot, trn,
            ground_clamp=True,
            floor_collapse=floor_collapse,
        )
        if cname == "death" and k == count - 1:
            max_y = float(pos_out[:, 1].max())
            w_mask = (rig.vert_tags == BONE_TAG_WEAPON_R) | (rig.vert_tags == BONE_TAG_WEAPON_L)
            w_max = float(pos_out[w_mask, 1].max()) if np.any(w_mask) else 0.0
            print(f"[DEATH QA] {char_label}: final corpse max_Y={max_y:.3f}m, weapon max_Y={w_max:.3f}m")
        return pos_out, nrm_out

    return deform


def export_rigged_character(
    obj: bpy.types.Object,
    out_path: pathlib.Path,
    shader_fn,
    frame_count: int,
    make_rig_and_anim,
    shirt_mat_ids: set[int] | None = None,
) -> None:
    sb.unwrap_object(obj)
    holder = []

    def deform_wrap(f_idx: int, rest_pos: np.ndarray, rest_nrm: np.ndarray):
        if not holder:
            holder.append(make_rig_and_anim(rest_pos))
        return holder[0](f_idx, rest_pos, rest_nrm)

    sb.export_smd2_animated(
        obj,
        out_path,
        tex_size=512,
        shader_fn=shader_fn,
        frame_count=frame_count,
        deform_fn=deform_wrap,
        coord_fn=to_engine_coords,
        shirt_mat_ids=shirt_mat_ids,
        max_ao_dist=0.45,
        pre_unwrapped=True,
    )


# ---------------------------------------------------------------------------
# All 8 Humanoid & Bipedal-Arachnid Characters
# ---------------------------------------------------------------------------
def build_all_humanoids(out_dir: pathlib.Path) -> None:
    # 1. PLAYER (`player.mdl`, 52 frames: run={6,6}, stand={12,5}, death={41,9}; shirt_mat_ids={MAT_ARMOR_PRI})
    obj, j = build_humanoid_core("Player", height_scale=1.0, bulk=1.02, arm_pose="rifle")
    bm = bmesh.new()
    bm.from_mesh(obj.data)
    ml = bm.faces.layers.int.get("mat_id")
    bl = bm.verts.layers.int.get("bone_tag")
    equip_tactical_trooper(bm, ml, bl, j, archetype="player", hs=1.0, bulk=1.02)
    obj, vtags = finalize_character(obj, bm, target_tris=3300)
    p_shader = make_character_shader(
        pri_lo=(0.13, 0.17, 0.12), pri_hi=(0.44, 0.50, 0.37),
        cloth_lo=(0.055, 0.06, 0.068), cloth_hi=(0.17, 0.18, 0.20),
        flesh_lo=(0.24, 0.15, 0.12), flesh_hi=(0.56, 0.40, 0.33),
        glow_col=(0.18, 0.92, 0.88),
    )
    export_rigged_character(
        obj, out_dir / "player.mdl", p_shader, 52,
        lambda rp, vt=vtags, jj=j: make_biped_animator(
            make_biped_rig(rp, vt, jj, "rifle"),
            {"run": (6, 6), "stand": (12, 5), "death": (41, 9)},
            arm_mode="rifle", death_style="back_twist", char_label="player.mdl",
        ),
        shirt_mat_ids={MAT_ARMOR_PRI},
    )

    # 2. SOLDIER / GRUNT (`soldier.mdl`, 114 frames)
    obj, j = build_humanoid_core("Soldier", height_scale=0.98, bulk=0.98, arm_pose="rifle")
    bm = bmesh.new()
    bm.from_mesh(obj.data)
    ml = bm.faces.layers.int.get("mat_id")
    bl = bm.verts.layers.int.get("bone_tag")
    equip_tactical_trooper(bm, ml, bl, j, archetype="soldier", hs=0.98, bulk=0.98)
    obj, vtags = finalize_character(obj, bm, target_tris=3300)
    s_shader = make_character_shader(
        pri_lo=(0.09, 0.105, 0.095), pri_hi=(0.29, 0.32, 0.28),
        cloth_lo=(0.065, 0.062, 0.052), cloth_hi=(0.20, 0.185, 0.155),
        flesh_lo=(0.22, 0.16, 0.14), flesh_hi=(0.48, 0.36, 0.30),
        glow_col=(0.98, 0.50, 0.10),
    )
    export_rigged_character(
        obj, out_dir / "soldier.mdl", s_shader, 114,
        lambda rp, vt=vtags, jj=j: make_biped_animator(
            make_biped_rig(rp, vt, jj, "rifle"),
            {"stand": (0, 8), "death": (8, 10), "pain": (40, 6), "run": (73, 8), "attack": (81, 9), "walk": (90, 24)},
            arm_mode="rifle", attack_style="shoot", death_style="forward_sprawl", char_label="soldier.mdl",
        ),
    )

    # 3. ENFORCER (`enforcer.mdl`, 70 frames)
    obj, j = build_humanoid_core("Enforcer", height_scale=1.04, bulk=1.16, arm_pose="rifle")
    bm = bmesh.new()
    bm.from_mesh(obj.data)
    ml = bm.faces.layers.int.get("mat_id")
    bl = bm.verts.layers.int.get("bone_tag")
    equip_tactical_trooper(bm, ml, bl, j, archetype="enforcer", hs=1.04, bulk=1.16)
    obj, vtags = finalize_character(obj, bm, target_tris=3400)
    e_shader = make_character_shader(
        pri_lo=(0.08, 0.10, 0.13), pri_hi=(0.35, 0.41, 0.47),
        cloth_lo=(0.11, 0.08, 0.045), cloth_hi=(0.30, 0.23, 0.13),
        flesh_lo=(0.20, 0.15, 0.14), flesh_hi=(0.45, 0.35, 0.32),
        glow_col=(0.98, 0.16, 0.10),
    )
    export_rigged_character(
        obj, out_dir / "enforcer.mdl", e_shader, 70,
        lambda rp, vt=vtags, jj=j: make_biped_animator(
            make_biped_rig(rp, vt, jj, "rifle"),
            {"stand": (0, 7), "walk": (7, 16), "run": (23, 8), "attack": (31, 10), "death": (41, 14), "pain": (66, 4)},
            arm_mode="rifle", attack_style="shoot", death_style="back_twist", char_label="enforcer.mdl",
        ),
    )

    # 4. KNIGHT (`knight.mdl`, 86 frames) — True Gothic Fluted SUBSURF Plate Armour, Tabard, Kite Shield & Broadsword!
    obj, j = build_humanoid_core("Knight", height_scale=1.02, bulk=1.06, arm_pose="sword", core_mat=MAT_ARMOR_SEC)
    bm = bmesh.new()
    bm.from_mesh(obj.data)
    ml = bm.faces.layers.int.get("mat_id")
    bl = bm.verts.layers.int.get("bone_tag")
    add_contoured_cuirass(bm, ml, bl, j["chest"], j["waist"], bulk=1.06, hs=1.02, fluted_keel=0.028)
    add_polygonal_helmet(bm, ml, bl, j["head"], style="sallet", bulk=1.06, bone_tag=BONE_TAG_HEAD)
    # Heraldic crimson surcoat skirt / fauld hanging cleanly over thighs
    px_j, py_j, pz_j = j["pelvis"]
    for s_z in (-1.0, 1.0):
        tab = [
            [(px_j - 0.13 * s_z, py_j + 0.07, pz_j + s_z * 0.128), (px_j, py_j + 0.07, pz_j + s_z * 0.142), (px_j + 0.13 * s_z, py_j + 0.07, pz_j + s_z * 0.128)],
            [(px_j - 0.15 * s_z, py_j - 0.16, pz_j + s_z * 0.148), (px_j, py_j - 0.17, pz_j + s_z * 0.162), (px_j + 0.15 * s_z, py_j - 0.16, pz_j + s_z * 0.148)],
            [(px_j - 0.08 * s_z, py_j - 0.36, pz_j + s_z * 0.155), (px_j, py_j - 0.42, pz_j + s_z * 0.172), (px_j + 0.08 * s_z, py_j - 0.36, pz_j + s_z * 0.155)],
        ]
        add_subsurf_quad_patch(bm, ml, bl, tab, MAT_CLOTH_UND, thickness=0.009, subdiv_levels=2)
    for tag, s in (("L", 1.0), ("R", -1.0)):
        add_contoured_pauldron(bm, ml, bl, j[f"sh_{tag}"], s, bulk=1.08, mat_id=MAT_ARMOR_PRI, flare=0.032)
        add_wrap_armor_shell(bm, ml, bl, j[f"hip_{tag}"], j[f"knee_{tag}"], (s * 0.4, 0.0, 0.9),
                             [(0.15, 0.082, 0.092), (0.82, 0.068, 0.078)], 2.2, MAT_ARMOR_PRI, keel_ridge=0.016)
        add_wrap_armor_shell(bm, ml, bl, j[f"knee_{tag}"], j[f"ank_{tag}"], (s * 0.1, 0.0, 1.0),
                             [(0.02, 0.072, 0.092), (0.48, 0.068, 0.082), (0.88, 0.058, 0.070)], 2.35, MAT_ARMOR_PRI, keel_ridge=0.018)
        add_wrap_armor_shell(bm, ml, bl, j[f"el_{tag}"], j[f"wr_{tag}"], (s * 0.7, 0.2, 0.7),
                             [(0.15, 0.062, 0.068), (0.85, 0.052, 0.058)], 2.2, MAT_ARMOR_PRI, keel_ridge=0.012)
        add_polygonal_boot(bm, ml, bl, j[f"ank_{tag}"], yaw_rad=-s * 0.16, bulk=1.06, mat_upper=MAT_ARMOR_PRI, bone_tag=BONE_TAG_AUTO)

    # Tapered diamond-section Gothic broadsword (`BONE_TAG_WEAPON_R`) & curved polygonal kite shield (`BONE_TAG_WEAPON_L`)
    rx, ry, rz = j["wr_R"]
    sv = len(bm.verts)
    add_cylinder(bm, ml, (rx, ry, rz - 0.11), (rx, ry, rz + 0.08), 0.019, 0.019, MAT_BRASS_GOLD, sides=12)
    add_ellipsoid(bm, ml, (rx, ry, rz - 0.125), (0.028, 0.028, 0.022), MAT_BRASS_GOLD, segments=10, rings=8)
    add_beveled_box(bm, ml, (rx, ry, rz + 0.095), (0.20, 0.024, 0.026), MAT_BRASS_GOLD, bevel=0.005)
    _tag_new_verts(bm, bl, sv, BONE_TAG_WEAPON_R)
    blade_rings = [
        [(rx, ry + 0.036 * w, rz + z_b) for (w, _t) in ((1.0, 0), (0.0, 1), (-1.0, 0), (0.0, -1))]
        for z_b in (0.10, 0.65, 0.86)
    ]
    # Proper diamond cross-section sword blade tapering cleanly to needle point!
    b_rings = []
    for z_b, hw, ht in ((0.10, 0.036, 0.009), (0.58, 0.030, 0.008), (0.80, 0.018, 0.005), (0.90, 0.002, 0.0015)):
        b_rings.append([(rx, ry + hw, rz + z_b), (rx + ht, ry, rz + z_b), (rx, ry - hw, rz + z_b), (rx - ht, ry, rz + z_b)])
    add_subsurf_lofted_tube(bm, ml, bl, b_rings, MAT_CHROME_BLADE, bone_tag=BONE_TAG_WEAPON_R, subdiv_levels=0)

    lx, ly, lz = j["wr_L"]
    shield_grid = [
        [(lx + 0.055, ly + 0.19, lz - 0.08), (lx + 0.085, ly + 0.21, lz + 0.05), (lx + 0.055, ly + 0.19, lz + 0.18)],
        [(lx + 0.058, ly + 0.02, lz - 0.10), (lx + 0.095, ly + 0.02, lz + 0.05), (lx + 0.058, ly + 0.02, lz + 0.20)],
        [(lx + 0.048, ly - 0.22, lz + 0.01), (lx + 0.072, ly - 0.26, lz + 0.05), (lx + 0.048, ly - 0.22, lz + 0.09)],
    ]
    add_subsurf_quad_patch(bm, ml, bl, shield_grid, MAT_ARMOR_PRI, inner_mat=MAT_BRASS_GOLD, bone_tag=BONE_TAG_WEAPON_L, thickness=0.016, subdiv_levels=2)

    obj, vtags = finalize_character(obj, bm, target_tris=3300)
    k_shader = make_character_shader(
        pri_lo=(0.15, 0.16, 0.18), pri_hi=(0.56, 0.59, 0.64),
        cloth_lo=(0.16, 0.035, 0.03), cloth_hi=(0.40, 0.095, 0.075),
        flesh_lo=(0.18, 0.14, 0.12), flesh_hi=(0.38, 0.30, 0.26),
        glow_col=(0.98, 0.42, 0.08),
    )
    export_rigged_character(
        obj, out_dir / "knight.mdl", k_shader, 86,
        lambda rp, vt=vtags, jj=j: make_biped_animator(
            make_biped_rig(rp, vt, jj, "sword"),
            {"stand": (0, 9), "run": (9, 8), "pain": (28, 3), "attack": (42, 11), "walk": (53, 14), "death": (76, 10)},
            arm_mode="sword", attack_style="slash", death_style="back_twist", char_label="knight.mdl",
        ),
    )

    # 5. HELL KNIGHT (`hellknight.mdl`, 166 frames) — Towering Horned Black-Iron Gothic Lord with Runic Greatsword!
    obj, j = build_humanoid_core("HellKnight", height_scale=1.12, bulk=1.18, arm_pose="sword", core_mat=MAT_ARMOR_SEC)
    bm = bmesh.new()
    bm.from_mesh(obj.data)
    ml = bm.faces.layers.int.get("mat_id")
    bl = bm.verts.layers.int.get("bone_tag")
    add_contoured_cuirass(bm, ml, bl, j["chest"], j["waist"], bulk=1.18, hs=1.12, fluted_keel=0.034)
    add_polygonal_helmet(bm, ml, bl, j["head"], style="demon_helm", bulk=1.18, bone_tag=BONE_TAG_HEAD)
    cx, cy, cz = j["chest"]
    hx, hy, hz = j["head"]
    # Recessed molten furnace vents inside chestplate + curved organic ram/demon crown horns & shoulder spikes!
    sv = len(bm.verts)
    for k in range(3):
        add_ellipsoid(bm, ml, (cx, cy + 0.08 - k * 0.062, cz + 0.178), (0.078 - k * 0.012, 0.011, 0.012), MAT_GLOW_EYE, segments=12, rings=6)
    _tag_new_verts(bm, bl, sv, BONE_TAG_CHEST)

    for tag, s in (("L", 1.0), ("R", -1.0)):
        add_contoured_pauldron(bm, ml, bl, j[f"sh_{tag}"], s, bulk=1.22, mat_id=MAT_ARMOR_PRI, flare=0.052)
        add_wrap_armor_shell(bm, ml, bl, j[f"hip_{tag}"], j[f"knee_{tag}"], (s * 0.4, 0.0, 0.9),
                             [(0.15, 0.095, 0.105), (0.82, 0.078, 0.088)], 2.25, MAT_BRASS_GOLD, keel_ridge=0.018)
        add_wrap_armor_shell(bm, ml, bl, j[f"knee_{tag}"], j[f"ank_{tag}"], (s * 0.1, 0.0, 1.0),
                             [(0.02, 0.082, 0.102), (0.50, 0.076, 0.092), (0.88, 0.065, 0.078)], 2.4, MAT_ARMOR_PRI, keel_ridge=0.022)
        add_polygonal_boot(bm, ml, bl, j[f"ank_{tag}"], yaw_rad=-s * 0.16, bulk=1.18, mat_upper=MAT_ARMOR_PRI, bone_tag=BONE_TAG_AUTO)
        # Swept multi-segment curved demon horns bound to `head`!
        sv = len(bm.verts)
        sb.sweep_tube(
            bm, ml,
            [(hx + s * 0.085, hy + 0.08, hz + 0.01), (hx + s * 0.23, hy + 0.18, hz - 0.08),
             (hx + s * 0.25, hy + 0.31, hz - 0.02), (hx + s * 0.18, hy + 0.40, hz + 0.09)],
            0.044, 0.005, MAT_BONE_HORN, steps=12, sides=9,
        )
        _tag_new_verts(bm, bl, sv, BONE_TAG_HEAD)

    # Tattered dark-crimson war-cloak / tassets around pelvis
    px_j, py_j, pz_j = j["pelvis"]
    cape_grid = []
    for py, fl in ((cy + 0.10, 0.85), (py_j + 0.05, 1.05), (0.32, 1.32)):
        cape_grid.append([(cx - 0.22 * fl, py, cz - 0.18 * fl), (cx, py, cz - 0.22 * fl), (cx + 0.22 * fl, py, cz - 0.18 * fl)])
    add_subsurf_quad_patch(bm, ml, bl, cape_grid, MAT_CLOTH_UND, thickness=0.010, subdiv_levels=2)

    # Runic molten-fuller Greatsword (`BONE_TAG_WEAPON_R`)
    rx, ry, rz = j["wr_R"]
    sv = len(bm.verts)
    add_cylinder(bm, ml, (rx, ry, rz - 0.14), (rx, ry, rz + 0.10), 0.022, 0.022, MAT_BRASS_GOLD, sides=12)
    sb.sweep_tube(bm, ml, [(rx - 0.14, ry, rz + 0.14), (rx, ry, rz + 0.10), (rx + 0.14, ry, rz + 0.14)], 0.018, 0.012, MAT_BRASS_GOLD, steps=8, sides=8)
    add_cylinder(bm, ml, (rx, ry, rz + 0.18), (rx, ry, rz + 0.84), 0.010, 0.004, MAT_GLOW_EYE, sides=8)
    _tag_new_verts(bm, bl, sv, BONE_TAG_WEAPON_R)
    hk_rings = []
    for z_b, hw, ht in ((0.11, 0.046, 0.011), (0.68, 0.038, 0.009), (0.94, 0.022, 0.006), (1.08, 0.002, 0.0015)):
        hk_rings.append([(rx, ry + hw, rz + z_b), (rx + ht, ry, rz + z_b), (rx, ry - hw, rz + z_b), (rx - ht, ry, rz + z_b)])
    add_subsurf_lofted_tube(bm, ml, bl, hk_rings, MAT_CHROME_BLADE, bone_tag=BONE_TAG_WEAPON_R, subdiv_levels=0)

    obj, vtags = finalize_character(obj, bm, target_tris=3500)
    hk_shader = make_character_shader(
        pri_lo=(0.055, 0.050, 0.060), pri_hi=(0.30, 0.27, 0.29),
        cloth_lo=(0.20, 0.030, 0.028), cloth_hi=(0.48, 0.085, 0.065),
        flesh_lo=(0.18, 0.10, 0.09), flesh_hi=(0.38, 0.22, 0.19),
        glow_col=(1.00, 0.34, 0.06),
    )
    export_rigged_character(
        obj, out_dir / "hellknight.mdl", hk_shader, 166,
        lambda rp, vt=vtags, jj=j: make_biped_animator(
            make_biped_rig(rp, vt, jj, "sword"),
            {"stand": (0, 9), "walk": (9, 20), "run": (29, 8), "pain": (37, 5), "death": (42, 12), "attack": (155, 11)},
            arm_mode="sword", attack_style="slash", death_style="forward_sprawl", char_label="hellknight.mdl",
        ),
    )

    # 6. OGRE (`ogre.mdl`, 126 frames) — Hulking Foundry Butcher Brute with Left Chainsaw & Right Drum Grenade Launcher!
    obj, j = build_humanoid_core(
        "Ogre", height_scale=1.14, bulk=1.40, hunch=0.09,
        head_r=(0.135, 0.145, 0.148), arm_pose="dual", core_mat=MAT_FLESH, target_core_faces=2500,
    )
    bm = bmesh.new()
    bm.from_mesh(obj.data)
    ml = bm.faces.layers.int.get("mat_id")
    bl = bm.verts.layers.int.get("bone_tag")
    cx, cy, cz = j["chest"]
    hx, hy, hz = j["head"]
    px_j, py_j, pz_j = j["pelvis"]

    # Contoured wrap-around leather butcher apron + riveted iron gut-plate (SUBSURF, no rectangular slab!)
    apron_grid = []
    for py, rad_w, rad_z in (
        (cy + 0.08, 0.20, 0.185),
        (py_j + 0.12, 0.25, 0.225),
        (py_j - 0.08, 0.26, 0.220),
        (0.46, 0.27, 0.205),
    ):
        row = []
        for c in range(7):
            v = (c / 6.0) * 2.0 - 1.0
            ang = v * 1.15
            row.append((cx + math.sin(ang) * rad_w, py, cz + math.cos(ang) * rad_z))
        apron_grid.append(row)
    add_subsurf_quad_patch(bm, ml, bl, apron_grid, MAT_CLOTH_UND, thickness=0.016, subdiv_levels=2)

    gut_grid = [
        [(cx - 0.15, py_j + 0.18, cz + 0.21), (cx, py_j + 0.19, cz + 0.245), (cx + 0.15, py_j + 0.18, cz + 0.21)],
        [(cx - 0.16, py_j - 0.02, cz + 0.20), (cx, py_j - 0.03, cz + 0.238), (cx + 0.16, py_j - 0.02, cz + 0.20)],
    ]
    add_subsurf_quad_patch(bm, ml, bl, gut_grid, MAT_ARMOR_PRI, thickness=0.018, subdiv_levels=2)
    add_contoured_pauldron(bm, ml, bl, j["sh_L"], 1.0, bulk=1.42, mat_id=MAT_ARMOR_PRI, flare=0.055)
    add_contoured_pauldron(bm, ml, bl, j["sh_R"], -1.0, bulk=1.28, mat_id=MAT_ARMOR_SEC, flare=0.032)
    # Crossed iron-studded leather bandolier harnesses over Ogre's scarred chest + iron skull-cap helmet!
    sb.sweep_tube(bm, ml, [(cx - 0.22, cy + 0.20, cz + 0.08), (cx, cy + 0.02, cz + 0.22), (cx + 0.22, py_j + 0.14, cz + 0.16)], 0.032, 0.030, MAT_ARMOR_SEC, steps=8, sides=8, flatten=0.45)
    sb.sweep_tube(bm, ml, [(cx + 0.22, cy + 0.20, cz + 0.08), (cx, cy + 0.02, cz + 0.22), (cx - 0.22, py_j + 0.14, cz + 0.16)], 0.032, 0.030, MAT_ARMOR_SEC, steps=8, sides=8, flatten=0.45)
    add_polygonal_helmet(bm, ml, bl, j["head"], style="stahlhelm", bulk=1.32, bone_tag=BONE_TAG_HEAD)

    # Iron jaw-trap rebreather, curved boar tusks & sunken glowing eyes bound to `head`
    jaw_grid = [
        [(hx - 0.10, hy - 0.01, hz + 0.06), (hx, hy - 0.01, hz + 0.165), (hx + 0.10, hy - 0.01, hz + 0.06)],
        [(hx - 0.09, hy - 0.09, hz + 0.05), (hx, hy - 0.10, hz + 0.155), (hx + 0.09, hy - 0.09, hz + 0.05)],
    ]
    add_subsurf_quad_patch(bm, ml, bl, jaw_grid, MAT_ARMOR_SEC, bone_tag=BONE_TAG_HEAD, thickness=0.014, subdiv_levels=2)
    sv = len(bm.verts)
    for s in (-1.0, 1.0):
        sb.sweep_tube(bm, ml, [(hx + s * 0.068, hy - 0.055, hz + 0.135), (hx + s * 0.095, hy + 0.01, hz + 0.20), (hx + s * 0.082, hy + 0.075, hz + 0.21)], 0.022, 0.004, MAT_BONE_HORN, steps=7, sides=8)
        add_ellipsoid(bm, ml, (hx + s * 0.052, hy + 0.035, hz + 0.132), (0.018, 0.013, 0.015), MAT_GLOW_EYE, segments=8, rings=6)
    _tag_new_verts(bm, bl, sv, BONE_TAG_HEAD)

    for tag, s in (("L", 1.0), ("R", -1.0)):
        add_polygonal_boot(bm, ml, bl, j[f"ank_{tag}"], yaw_rad=-s * 0.18, bulk=1.38, mat_upper=MAT_ARMOR_SEC, bone_tag=BONE_TAG_AUTO)

    # Left-arm industrial chainsaw (`BONE_TAG_WEAPON_L`) + Right-hand drum grenade cannon (`BONE_TAG_WEAPON_R`)
    lx, ly, lz = j["wr_L"]
    sv = len(bm.verts)
    add_beveled_box(bm, ml, (lx, ly, lz + 0.05), (0.14, 0.16, 0.24), MAT_BRASS_GOLD, bevel=0.022)
    add_cylinder(bm, ml, (lx - 0.09, ly + 0.09, lz + 0.02), (lx + 0.09, ly + 0.09, lz + 0.02), 0.016, 0.016, MAT_ARMOR_SEC, sides=10)
    # Rounded-tip chainsaw bar + triangular chain teeth
    add_beveled_box(bm, ml, (lx, ly, lz + 0.42), (0.022, 0.115, 0.54), MAT_CHROME_BLADE, bevel=0.008)
    add_cylinder(bm, ml, (lx - 0.011, ly, lz + 0.69), (lx + 0.011, ly, lz + 0.69), 0.057, 0.057, MAT_CHROME_BLADE, sides=14)
    for k in range(7):
        tz = lz + 0.20 + k * 0.072
        add_cylinder(bm, ml, (lx, ly + 0.055, tz), (lx, ly + 0.088, tz + 0.024), 0.014, 0.002, MAT_CHROME_BLADE, sides=4)
        add_cylinder(bm, ml, (lx, ly - 0.055, tz + 0.02), (lx, ly - 0.088, tz - 0.004), 0.014, 0.002, MAT_CHROME_BLADE, sides=4)
    _tag_new_verts(bm, bl, sv, BONE_TAG_WEAPON_L)

    rx, ry, rz = j["wr_R"]
    sv = len(bm.verts)
    add_cylinder(bm, ml, (rx, ry + 0.02, rz - 0.05), (rx, ry + 0.02, rz + 0.15), 0.086, 0.086, MAT_ARMOR_PRI, sides=18)
    add_cylinder(bm, ml, (rx, ry + 0.04, rz + 0.14), (rx, ry + 0.04, rz + 0.46), 0.046, 0.044, MAT_ARMOR_SEC, sides=16)
    add_cylinder(bm, ml, (rx, ry + 0.04, rz + 0.40), (rx, ry + 0.04, rz + 0.465), 0.032, 0.032, MAT_CHROME_BLADE, sides=14)
    _tag_new_verts(bm, bl, sv, BONE_TAG_WEAPON_R)

    obj, vtags = finalize_character(obj, bm, target_tris=3500)
    og_shader = make_character_shader(
        pri_lo=(0.12, 0.13, 0.11), pri_hi=(0.38, 0.40, 0.34),
        cloth_lo=(0.12, 0.055, 0.028), cloth_hi=(0.30, 0.15, 0.075),
        flesh_lo=(0.18, 0.15, 0.11), flesh_hi=(0.45, 0.39, 0.28),
        glow_col=(0.98, 0.32, 0.08),
    )
    export_rigged_character(
        obj, out_dir / "ogre.mdl", og_shader, 126,
        lambda rp, vt=vtags, jj=j: make_biped_animator(
            make_biped_rig(rp, vt, jj, "dual"),
            {"stand": (0, 9), "walk": (9, 16), "run": (25, 8), "attack": (61, 6), "pain": (67, 5), "death": (112, 14)},
            arm_mode="dual", attack_style="lob", death_style="forward_sprawl", stride_scale=0.85, char_label="ogre.mdl",
        ),
    )

    # 7. ZOMBIE (`zombie.mdl`, 172 frames) — Sculpted Biomechanical Necrotic Test-Subject (NO box trousers or box jaw!)
    sb.reset_scene()
    mb, mb_obj = sb.new_metaball("ZombieMeta", resolution=0.013)
    hs, bulk, hunch = 0.96, 0.80, 0.15
    pelvis = (0.0, 0.84 * hs, -0.02)
    waist = (0.0, 1.00 * hs, 0.02)
    chest = (0.0, 1.22 * hs, 0.09)
    neck = (0.0, 1.38 * hs, 0.14)
    head = (0.02, 1.49 * hs, 0.20)
    j = {"pelvis": pelvis, "waist": waist, "chest": chest, "neck": neck, "head": head}

    sb.add_meta_ellipsoid(mb, pelvis, (0.132, 0.095, 0.102), stiffness=2.0)
    sb.add_meta_capsule(mb, pelvis, waist, 0.088, stiffness=2.0)
    sb.add_meta_ellipsoid(mb, chest, (0.155, 0.165, 0.118), stiffness=2.0)
    # Negative thoracic & abdominal visceral hollows + sunken skull eye sockets!
    sb.add_meta_ellipsoid(mb, (0.0, 1.18 * hs, 0.17), (0.105, 0.115, 0.075), stiffness=2.4, negative=True)
    sb.add_meta_capsule(mb, chest, neck, 0.054, stiffness=2.0)
    sb.add_meta_ellipsoid(mb, head, (0.092, 0.112, 0.105), rot_euler=(0.18, 0.0, -0.16), stiffness=2.0)
    sb.add_meta_ellipsoid(mb, (head[0] - 0.036, head[1] + 0.01, head[2] + 0.088), (0.024, 0.022, 0.025), stiffness=2.4, negative=True)
    sb.add_meta_ellipsoid(mb, (head[0], head[1] - 0.048, head[2] + 0.082), (0.036, 0.028, 0.035), stiffness=2.4, negative=True)

    for tag, s in (("L", 1.0), ("R", -1.0)):
        hip = (s * 0.105, 0.81 * hs, -0.02 + 0.04 * s)
        knee = (s * 0.125, 0.44 * hs, 0.05 + 0.04 * s)
        ank = (s * 0.132, 0.08 * hs, -0.02 + 0.04 * s)
        toe = (s * 0.138, 0.03 * hs, 0.12 + 0.04 * s)
        sb.add_meta_capsule(mb, pelvis, hip, 0.072, stiffness=2.0)
        sb.add_meta_capsule(mb, hip, knee, 0.068, stiffness=2.0)
        sb.add_meta_capsule(mb, knee, ank, 0.054, stiffness=2.0)
        sb.add_meta_capsule(mb, ank, toe, 0.046, stiffness=2.1)
        sh = (s * 0.205, (1.26 + 0.03 * s) * hs, 0.08)
        el = (s * 0.245, (1.09 + 0.04 * s) * hs, 0.20 + 0.03 * s)
        wr = (s * 0.175, (1.06 + 0.05 * s) * hs, 0.44 + 0.04 * s)
        sb.add_meta_capsule(mb, (s * 0.095, 1.25 * hs, 0.08), sh, 0.056, stiffness=2.0)
        sb.add_meta_capsule(mb, sh, el, 0.052, stiffness=2.0)
        sb.add_meta_capsule(mb, el, wr, 0.044, stiffness=2.0)
        j[f"hip_{tag}"], j[f"knee_{tag}"], j[f"ank_{tag}"] = hip, knee, ank
        j[f"sh_{tag}"], j[f"el_{tag}"], j[f"wr_{tag}"] = sh, el, wr

    z_obj = sb.remesh_metaball(
        mb, mb_obj, voxel_size=0.012, target_faces=2400,
        sculpt_fn=lambda c, _n: (0.0045 * (sb.ridged3_np(c[:, 0] * 15.0, c[:, 1] * 15.0, c[:, 2] * 15.0) - 0.36)).astype(np.float32),
    )
    bm = bmesh.new()
    bm.from_mesh(z_obj.data)
    ml = bm.faces.layers.int.new("mat_id")
    bl = bm.verts.layers.int.new("bone_tag")
    for v in bm.verts:
        v[bl] = BONE_TAG_AUTO
    for f in bm.faces:
        cent = f.calc_center_median()
        if 0.22 < cent.y < 0.84:
            f[ml] = MAT_CLOTH_UND  # tattered hospital/containment trousers sculpted straight into legs!
        elif cent.y > 1.38 and cent.z > 0.22 and cent.y < 1.46:
            f[ml] = MAT_BONE_HORN  # exposed grinning maxilla & mandible teeth
        else:
            f[ml] = MAT_FLESH

    # Curved anatomical ribs over the hollowed chest, dorsal surgical spine-clamp implants, clawed fingers & glowing cyber-eye!
    for k in range(5):
        ry = 1.24 * hs - k * 0.044
        for s in (-1.0, 1.0):
            sb.sweep_tube(bm, ml, [(s * 0.02, ry, 0.05), (s * 0.135, ry - 0.005, 0.11), (s * 0.045, ry - 0.012, 0.175)], 0.013, 0.008, MAT_BONE_HORN, steps=7, sides=7, flatten=0.45)
    for k in range(6):
        add_cylinder(bm, ml, (0.0, 1.30 * hs - k * 0.068, 0.01 - k * 0.008), (0.0, 1.30 * hs - k * 0.068, -0.055 - k * 0.008), 0.024, 0.014, MAT_ARMOR_SEC, sides=8)
    sv = len(bm.verts)
    add_ellipsoid(bm, ml, (head[0] + 0.036, head[1] + 0.012, head[2] + 0.092), (0.018, 0.016, 0.016), MAT_GLOW_EYE, segments=10, rings=8)
    _tag_new_verts(bm, bl, sv, BONE_TAG_HEAD)
    for tag, s in (("L", 1.0), ("R", -1.0)):
        wx, wy, wz = j[f"wr_{tag}"]
        add_cylinder(bm, ml, (wx, wy, wz - 0.045), (wx, wy, wz - 0.005), 0.052, 0.052, MAT_ARMOR_SEC, sides=12)
        for sp in (-0.022, 0.0, 0.022):
            sb.sweep_tube(bm, ml, [(wx + sp, wy, wz), (wx + sp * 1.2, wy - 0.015, wz + 0.055), (wx + sp, wy - 0.045, wz + 0.085)], 0.010, 0.003, MAT_BONE_HORN, steps=5, sides=6)
    for v in bm.verts:
        if v[bl] == 0 and v[bl] != BONE_TAG_HEAD:
            v[bl] = BONE_TAG_AUTO

    z_obj, vtags = finalize_character(z_obj, bm, target_tris=3100)
    z_shader = make_character_shader(
        pri_lo=(0.12, 0.13, 0.14), pri_hi=(0.34, 0.36, 0.38),
        cloth_lo=(0.075, 0.085, 0.078), cloth_hi=(0.21, 0.22, 0.19),
        flesh_lo=(0.14, 0.030, 0.032), flesh_hi=(0.42, 0.23, 0.18),
        glow_col=(0.35, 0.98, 0.25),
    )
    export_rigged_character(
        z_obj, out_dir / "zombie.mdl", z_shader, 172,
        lambda rp, vt=vtags, jj=j: make_biped_animator(
            make_biped_rig(rp, vt, jj, "zombie"),
            {"stand": (0, 15), "walk": (15, 19), "run": (34, 18), "attack": (52, 13), "pain": (91, 12), "death": (162, 10)},
            arm_mode="zombie", attack_style="throw", death_style="forward_sprawl", stride_scale=0.72, char_label="zombie.mdl",
        ),
    )

    # 8. SHALRATH / VORE MATRIARCH (`shalrath.mdl`, 35 frames) — Mutated Arachnid Matriarch!
    sb.reset_scene()
    mb, mb_obj = sb.new_metaball("ShalrathMeta", resolution=0.015)
    # Segmented arachnid ovipositor abdomen + ribbed osteoderm torso + horned cranium + 4 multi-jointed scythe legs!
    sb.add_meta_curve(mb, [(0.0, 0.84, -0.04), (0.0, 0.88, -0.26), (0.0, 0.78, -0.54), (0.0, 0.62, -0.72)], 0.22, 0.09, segs=12)
    sb.add_meta_capsule(mb, (0.0, 0.86, 0.0), (0.0, 1.46, 0.08), 0.115, stiffness=2.0)
    sb.add_meta_ellipsoid(mb, (0.0, 1.42, 0.08), (0.185, 0.195, 0.145), stiffness=2.0)
    for k in range(6):
        ry = 1.48 - k * 0.075
        for s in (-1.0, 1.0):
            sb.add_meta_curve(mb, [(0.0, ry, -0.04), (s * (0.19 - k * 0.012), ry - 0.01, 0.06), (s * 0.03, ry - 0.02, 0.18)], 0.022, 0.015, segs=5)
    # Swept horned arachnid cranium crest
    sb.add_meta_curve(mb, [(0.0, 1.72, 0.24), (0.0, 1.86, 0.08), (0.0, 1.98, -0.18)], 0.115, 0.055, segs=10)
    sb.add_meta_ellipsoid(mb, (0.0, 1.66, 0.26), (0.075, 0.065, 0.085), stiffness=2.4, negative=True)

    leg_pivots = []
    for li, (sx, z_off, z_spread) in enumerate((
        (1.0, 0.08, 0.42), (-1.0, 0.08, 0.42),
        (1.0, -0.20, -0.46), (-1.0, -0.20, -0.46),
    )):
        root = (sx * 0.19, 0.84, z_off)
        femur_top = (sx * 0.56, 1.16, z_off + z_spread * 0.55)
        tibia_mid = (sx * 0.62, 0.56, z_off + z_spread * 0.88)
        tip = (sx * 0.48, 0.03, z_off + z_spread)
        sb.add_meta_capsule(mb, root, femur_top, 0.068, stiffness=2.0)
        sb.add_meta_capsule(mb, femur_top, tibia_mid, 0.054, stiffness=2.0)
        sb.add_meta_capsule(mb, tibia_mid, tip, 0.036, stiffness=2.1)
        leg_pivots.append((f"leg_{li}", root, tip, int(sx)))

    for s in (-1.0, 1.0):
        sh = (s * 0.21, 1.52, 0.08)
        el = (s * 0.39, 1.28, 0.16)
        wr = (s * 0.22, 1.32, 0.48)
        sb.add_meta_capsule(mb, (s * 0.09, 1.50, 0.08), sh, 0.062, stiffness=2.0)
        sb.add_meta_capsule(mb, sh, el, 0.055, stiffness=2.0)
        sb.add_meta_capsule(mb, el, wr, 0.045, stiffness=2.0)

    sh_obj = sb.remesh_metaball(
        mb, mb_obj, voxel_size=0.015, target_faces=2500,
        sculpt_fn=lambda c, _n: (0.0045 * (sb.ridged3_np(c[:, 0] * 14.0, c[:, 1] * 14.0, c[:, 2] * 14.0) - 0.35)).astype(np.float32),
    )
    bm = bmesh.new()
    bm.from_mesh(sh_obj.data)
    ml = bm.faces.layers.int.new("mat_id")
    bl = bm.verts.layers.int.new("bone_tag")
    for v in bm.verts:
        v[bl] = BONE_TAG_AUTO
    for f in bm.faces:
        f[ml] = MAT_BONE_HORN
    for s in (-1.0, 1.0):
        sb.sweep_tube(bm, ml, [(s * 0.09, 1.84, 0.14), (s * 0.24, 2.04, 0.00), (s * 0.28, 2.18, -0.14)], 0.044, 0.005, MAT_ARMOR_PRI, steps=10, sides=8)
        sb.sweep_tube(bm, ml, [(s * 0.075, 1.68, 0.23), (s * 0.095, 1.63, 0.33), (s * 0.035, 1.59, 0.39)], 0.022, 0.003, MAT_CHROME_BLADE, steps=7, sides=7)
        add_ellipsoid(bm, ml, (s * 0.058, 1.78, 0.25), (0.018, 0.024, 0.018), MAT_GLOW_EYE, segments=10, rings=8)
        for sp in (-0.025, 0.025):
            sb.sweep_tube(bm, ml, [(s * 0.22 + sp, 1.32, 0.47), (s * 0.16 + sp, 1.28, 0.63)], 0.020, 0.003, MAT_CHROME_BLADE, steps=6, sides=7)
    add_ellipsoid(bm, ml, (0.0, 1.40, 0.19), (0.048, 0.068, 0.030), MAT_GLOW_EYE, segments=12, rings=8)
    for v in bm.verts:
        v[bl] = BONE_TAG_AUTO

    sh_obj, sh_tags = finalize_character(sh_obj, bm, target_tris=3300)
    sh_shader = make_character_shader(
        pri_lo=(0.14, 0.08, 0.16), pri_hi=(0.44, 0.28, 0.48),
        cloth_lo=(0.10, 0.05, 0.12), cloth_hi=(0.28, 0.16, 0.30),
        flesh_lo=(0.22, 0.12, 0.20), flesh_hi=(0.52, 0.36, 0.46),
        glow_col=(0.82, 0.22, 0.98),
        metallic_pri=False,
    )

    def make_shalrath_anim(rp: np.ndarray):
        rig = SharpBipedRig(rp, sh_tags)
        rig.add_bone("body", None, (0.0, 0.84, -0.10), (0.0, 1.18, 0.02), 0.34, gain=1.15)
        rig.add_bone("torso", "body", (0.0, 1.16, 0.04), (0.0, 2.15, 0.10), 0.32, gain=1.35)
        rig.add_bone("arm_L", "torso", (0.21, 1.52, 0.08), (0.18, 1.28, 0.63), 0.22, gain=1.6, side=1)
        rig.add_bone("arm_R", "torso", (-0.21, 1.52, 0.08), (-0.18, 1.28, 0.63), 0.22, gain=1.6, side=-1)
        for lname, lroot, ltip, s_i in leg_pivots:
            rig.add_bone(lname, "body", lroot, ltip, 0.28, gain=1.6, side=s_i)
        rig.finalize_weights()

        def deform(f: int, pos: np.ndarray, nrm: np.ndarray):
            rot: dict[str, tuple[float, float, float]] = {}
            trn: dict[str, tuple[float, float, float]] = {}
            if f < 11:
                u = f / 10.0
                if u < 0.6:
                    w = u / 0.6
                    rot["torso"] = (-0.25 * w, 0.0, 0.0)
                    rot["arm_L"] = (-0.65 * w, 0.35 * w, -0.35 * w)
                    rot["arm_R"] = (-0.65 * w, -0.35 * w, 0.35 * w)
                else:
                    w = math.sin(((u - 0.6) / 0.4) * math.pi)
                    rot["torso"] = (0.34 * w, 0.0, 0.0)
                    rot["arm_L"] = (0.48 * w, -0.30 * w, 0.0)
                    rot["arm_R"] = (0.48 * w, 0.30 * w, 0.0)
            elif f < 16:
                u = math.sin(((f - 11 + 1) / 6.0) * math.pi)
                rot["torso"] = (-0.36 * u, 0.20 * u, 0.10 * u)
                rot["arm_L"] = (-0.45 * u, 0.0, -0.40 * u)
                rot["arm_R"] = (-0.45 * u, 0.0, 0.40 * u)
            elif f < 23:  # Death {16, 7}: spider body drops flat to Y=0, torso pitches completely horizontal onto chest, legs splay out flat!
                u = (f - 16) / 6.0
                us = u * u * (3.0 - 2.0 * u)
                trn["body"] = (0.0, -0.78 * us, 0.12 * us)
                rot["body"] = (0.18 * us, 0.14 * us, 0.16 * us)
                rot["torso"] = (1.44 * us, 0.18 * us, 0.22 * us)
                rot["arm_L"] = (-1.28 * us, 0.35 * us, -0.48 * us)
                rot["arm_R"] = (-1.28 * us, -0.35 * us, 0.48 * us)
                for li in range(4):
                    s = 1.0 if (li % 2 == 0) else -1.0
                    rot[f"leg_{li}"] = (0.16 * us, 0.0, -s * 1.18 * us)
            else:
                ph = ((f - 23) / 12.0) * math.tau
                s, c = math.sin(ph), math.cos(ph)
                trn["body"] = (0.0, 0.04 * abs(s), 0.0)
                rot["torso"] = (0.08 + 0.04 * c, 0.10 * s, 0.0)
                rot["leg_0"] = (0.32 * s, 0.18 * s, 0.0)
                rot["leg_3"] = (0.32 * s, -0.18 * s, 0.0)
                rot["leg_1"] = (-0.32 * s, -0.18 * s, 0.0)
                rot["leg_2"] = (-0.32 * s, 0.18 * s, 0.0)
                rot["arm_L"] = (0.14 * c, 0.0, 0.0)
                rot["arm_R"] = (-0.14 * c, 0.0, 0.0)
            out_p, out_n = rig.evaluate(pos, nrm, rot, trn, ground_clamp=True)
            if f == 22:
                print(f"[DEATH QA] shalrath.mdl: final corpse max_Y={float(out_p[:, 1].max()):.3f}m")
            return out_p, out_n

        return deform

    export_rigged_character(sh_obj, out_dir / "shalrath.mdl", sh_shader, 35, make_shalrath_anim)


def main() -> None:
    argv = sys.argv[sys.argv.index("--") + 1 :] if "--" in sys.argv else []
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=pathlib.Path)
    args = parser.parse_args(argv)
    build_all_humanoids(args.output)


if __name__ == "__main__":
    main()
