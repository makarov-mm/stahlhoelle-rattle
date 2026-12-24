"""Sculpt, UV-bake, and export all 24 weapon, pickup, item, key, and projectile `.mdl` (`SMD2`) assets in Blender 5.3+."""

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

# Material IDs shared across the dark-industrial / sci-fi / eldritch weapon & item shader
MAT_GUNMETAL = 0     # Machined dark gunmetal steel receiver / barrel
MAT_BLACK_POLY = 1   # Knurled matte-black tactical polymer / rubber grip
MAT_CHROME = 2       # Brushed steel / titanium / silver alloy edge / bolt / blade
MAT_BRASS = 3        # Burnished brass / copper coils, shell rims & fittings
MAT_OLIVE = 4        # Military olive-drab armour / ordnance casing / pack canvas
MAT_WOOD_LEATHER = 5 # Oiled walnut stock / dark leather straps
MAT_GOLD = 6         # Forged temple gold / ornate relic trim
MAT_FLESH_GORE = 7   # Visceral organic gore / biomechanical chitin
MAT_GLOW_AMBER = 8   # Emissive molten amber / muzzle flash / rocket exhaust / tritium
MAT_GLOW_CYAN = 9    # Emissive arc-cyan / jade sight / plasma coil
MAT_GLOW_CRIMSON = 10 # Emissive crimson laser / ward rune / armed grenade beacon
MAT_GLOW_VIOLET = 11  # Emissive eldritch violet homing spore core
MAT_CRIMSON_PAINT = 12 # Weathered industrial hazard crimson enamel / shell hull
MAT_WHITE_ENAMEL = 13  # Medical white ceramic-enamel trauma casing


def make_arsenal_shader(silver_mode: bool = False):
    def shader(pos: np.ndarray, norm: np.ndarray, ao: np.ndarray, curv: np.ndarray, mat: np.ndarray):
        px, py, pz = pos[:, :, 0], pos[:, :, 1], pos[:, :, 2]
        h, w = ao.shape

        fbm_m = sb.fbm3_np(px * 14.0, py * 14.0, pz * 14.0, octaves=4)
        fbm_f = sb.fbm3_np(px * 52.0, py * 52.0, pz * 52.0, octaves=3)
        ridge = sb.ridged3_np(px * 22.0, py * 22.0, pz * 22.0, octaves=3)
        brushed = 0.5 + 0.5 * np.sin(px * 160.0 + fbm_m * 3.5)
        knurl = 0.5 + 0.5 * (np.sin((px + py) * 145.0) * np.sin((px - py + pz) * 145.0))

        rgb = np.zeros((h, w, 3), dtype=np.float32)
        height = np.full((h, w), 0.5, dtype=np.float32)
        glow = np.zeros((h, w), dtype=np.uint32)

        edge_wear = sb.smoothstep_np(0.08, 0.55, curv) * (0.55 + 0.45 * fbm_f)

        # 0: Gunmetal steel with machined brush grain & worn steel edge highlights
        m = mat == MAT_GUNMETAL
        gm_base = np.array([0.11, 0.12, 0.135], dtype=np.float32)
        gm_hi = np.array([0.42, 0.45, 0.48], dtype=np.float32)
        t = np.clip(0.18 + 0.22 * brushed + 0.65 * edge_wear, 0.0, 1.0)
        rgb[m] = (gm_base[None, None, :] * (1.0 - t[:, :, None]) + gm_hi[None, None, :] * t[:, :, None])[m]
        height[m] = (0.48 + 0.16 * brushed + 0.20 * edge_wear + 0.08 * fbm_f)[m]

        # 1: Knurled tactical black polymer / grip
        m = mat == MAT_BLACK_POLY
        pl_lo = np.array([0.038, 0.040, 0.044], dtype=np.float32)
        pl_hi = np.array([0.16, 0.17, 0.185], dtype=np.float32)
        t = np.clip(0.25 + 0.45 * knurl + 0.30 * edge_wear, 0.0, 1.0)
        rgb[m] = (pl_lo[None, None, :] * (1.0 - t[:, :, None]) + pl_hi[None, None, :] * t[:, :, None])[m]
        height[m] = (0.34 + 0.42 * knurl + 0.06 * fbm_f)[m]

        # 2: Brushed chrome / silver / steel blade
        m = mat == MAT_CHROME
        ch_lo = np.array([0.28, 0.31, 0.34] if silver_mode else [0.24, 0.26, 0.28], dtype=np.float32)
        ch_hi = np.array([0.82, 0.86, 0.90] if silver_mode else [0.72, 0.75, 0.78], dtype=np.float32)
        t = np.clip(0.38 + 0.28 * brushed + 0.45 * sb.smoothstep_np(-0.05, 0.50, curv), 0.0, 1.0)
        rgb[m] = (ch_lo[None, None, :] * (1.0 - t[:, :, None]) + ch_hi[None, None, :] * t[:, :, None])[m]
        height[m] = (0.56 + 0.22 * brushed + 0.14 * fbm_f)[m]

        # 3: Burnished brass / copper coils & fittings
        m = mat == MAT_BRASS
        br_lo = np.array([0.24, 0.13, 0.045], dtype=np.float32)
        br_hi = np.array([0.76, 0.52, 0.20], dtype=np.float32)
        coil_ring = 0.5 + 0.5 * np.sin((px * 95.0 + pz * 40.0))
        t = np.clip(0.32 + 0.30 * coil_ring + 0.45 * edge_wear, 0.0, 1.0)
        rgb[m] = (br_lo[None, None, :] * (1.0 - t[:, :, None]) + br_hi[None, None, :] * t[:, :, None])[m]
        height[m] = (0.46 + 0.30 * coil_ring + 0.12 * fbm_f)[m]

        # 4: Olive-drab composite armour / military casing
        m = mat == MAT_OLIVE
        ol_lo = np.array([0.11, 0.14, 0.085], dtype=np.float32)
        ol_hi = np.array([0.36, 0.40, 0.27], dtype=np.float32)
        t = np.clip(0.28 + 0.32 * fbm_m + 0.52 * edge_wear, 0.0, 1.0)
        rgb[m] = (ol_lo[None, None, :] * (1.0 - t[:, :, None]) + ol_hi[None, None, :] * t[:, :, None])[m]
        height[m] = (0.46 + 0.22 * fbm_m + 0.18 * edge_wear)[m]

        # 5: Oiled walnut / dark leather
        m = mat == MAT_WOOD_LEATHER
        grain = 0.5 + 0.5 * np.sin(px * 45.0 + py * 18.0 + fbm_m * 6.0)
        wd_lo = np.array([0.11, 0.055, 0.028], dtype=np.float32)
        wd_hi = np.array([0.32, 0.17, 0.085], dtype=np.float32)
        t = np.clip(0.25 + 0.48 * grain + 0.28 * edge_wear, 0.0, 1.0)
        rgb[m] = (wd_lo[None, None, :] * (1.0 - t[:, :, None]) + wd_hi[None, None, :] * t[:, :, None])[m]
        height[m] = (0.44 + 0.26 * grain + 0.10 * fbm_f)[m]

        # 6: Ornate forged gold
        m = mat == MAT_GOLD
        gd_lo = np.array([0.30, 0.19, 0.04], dtype=np.float32)
        gd_hi = np.array([0.88, 0.68, 0.22], dtype=np.float32)
        t = np.clip(0.35 + 0.28 * ridge + 0.48 * sb.smoothstep_np(0.0, 0.50, curv), 0.0, 1.0)
        rgb[m] = (gd_lo[None, None, :] * (1.0 - t[:, :, None]) + gd_hi[None, None, :] * t[:, :, None])[m]
        height[m] = (0.52 + 0.28 * ridge + 0.12 * fbm_f)[m]

        # 7: Visceral gore / organic chitin
        m = mat == MAT_FLESH_GORE
        fl_lo = np.array([0.14, 0.022, 0.028], dtype=np.float32)
        fl_hi = np.array([0.48, 0.14, 0.13], dtype=np.float32)
        t = np.clip(0.25 + 0.48 * ridge + 0.34 * sb.smoothstep_np(-0.1, 0.45, curv), 0.0, 1.0)
        rgb[m] = (fl_lo[None, None, :] * (1.0 - t[:, :, None]) + fl_hi[None, None, :] * t[:, :, None])[m]
        height[m] = (0.40 + 0.42 * ridge + 0.10 * fbm_f)[m]

        # 12: Hazard crimson enamel paint with chipped steel edge wear
        m = mat == MAT_CRIMSON_PAINT
        cr_lo = np.array([0.24, 0.028, 0.025], dtype=np.float32)
        cr_hi = np.array([0.66, 0.11, 0.085], dtype=np.float32)
        t = np.clip(0.32 + 0.28 * fbm_m + 0.48 * edge_wear, 0.0, 1.0)
        rgb[m] = (cr_lo[None, None, :] * (1.0 - t[:, :, None]) + cr_hi[None, None, :] * t[:, :, None])[m]
        height[m] = (0.48 + 0.20 * fbm_m + 0.20 * edge_wear)[m]

        # 13: Clean weathered medical white / light-grey ceramic enamel
        m = mat == MAT_WHITE_ENAMEL
        wh_lo = np.array([0.44, 0.47, 0.49], dtype=np.float32)
        wh_hi = np.array([0.84, 0.86, 0.88], dtype=np.float32)
        t = np.clip(0.45 + 0.25 * fbm_m + 0.35 * edge_wear, 0.0, 1.0)
        rgb[m] = (wh_lo[None, None, :] * (1.0 - t[:, :, None]) + wh_hi[None, None, :] * t[:, :, None])[m]
        height[m] = (0.52 + 0.16 * fbm_m + 0.16 * edge_wear)[m]

        # Multi-ray AO & curvature shading
        shade = np.clip(0.24 + 0.76 * ao, 0.12, 1.0) * np.clip(1.0 + 0.16 * curv, 0.78, 1.15)
        rgb *= shade[:, :, None]

        # Emissive materials (bit 31 = 1)
        for mid, col in (
            (MAT_GLOW_AMBER, (0.98, 0.56, 0.12)),
            (MAT_GLOW_CYAN, (0.18, 0.94, 0.88)),
            (MAT_GLOW_CRIMSON, (0.96, 0.12, 0.10)),
            (MAT_GLOW_VIOLET, (0.76, 0.22, 0.98)),
        ):
            m = mat == mid
            if np.any(m):
                pulse = 0.82 + 0.18 * fbm_f
                rgb[m] = (np.array(col, dtype=np.float32)[None, None, :] * pulse[:, :, None])[m]
                height[m] = 0.82
                glow[m] = np.uint32(1)

        return rgb, height, glow

    return shader


# ---------------------------------------------------------------------------
# Clean Hard-Surface & Organic BMesh Primitive Builders in Engine Space
# (+X forward, +Y up, +Z right)
# ---------------------------------------------------------------------------
def new_bm() -> tuple[bmesh.types.BMesh, object]:
    bm = bmesh.new()
    mat_layer = bm.faces.layers.int.new("mat_id")
    return bm, mat_layer


def add_cylinder(
    bm: bmesh.types.BMesh,
    mat_layer,
    a: tuple[float, float, float],
    b: tuple[float, float, float],
    r_a: float,
    r_b: float,
    mat_id: int,
    *,
    sides: int = 16,
    rings: int = 1,
    scale_yz: tuple[float, float] = (1.0, 1.0),
    cap_a: bool = True,
    cap_b: bool = True,
    smooth: bool = True,
    corrugate: float = 0.0,
) -> list[bmesh.types.BMVert]:
    va, vb = Vector(a), Vector(b)
    axis = vb - va
    length = axis.length
    if length < 1e-6:
        return []
    t_dir = axis / length
    up = Vector((0.0, 1.0, 0.0)) if abs(t_dir.y) < 0.92 else Vector((0.0, 0.0, 1.0))
    z_dir = t_dir.cross(up).normalized()
    y_dir = z_dir.cross(t_dir).normalized()

    created: list[bmesh.types.BMVert] = []
    ring_verts: list[list[bmesh.types.BMVert]] = []
    for k in range(rings + 1):
        u = k / max(1, rings)
        center = va + axis * u
        r = r_a + (r_b - r_a) * u
        if corrugate != 0.0:
            r *= 1.0 + corrugate * math.sin(u * rings * math.pi)
        rv: list[bmesh.types.BMVert] = []
        for j in range(sides):
            ang = (j / sides) * math.tau
            ca, sa = math.cos(ang), math.sin(ang)
            off = y_dir * (sa * r * scale_yz[0]) + z_dir * (ca * r * scale_yz[1])
            v = bm.verts.new(center + off)
            rv.append(v)
            created.append(v)
        ring_verts.append(rv)

    for k in range(rings):
        r0, r1 = ring_verts[k], ring_verts[k + 1]
        for j in range(sides):
            jn = (j + 1) % sides
            f = bm.faces.new((r0[j], r1[j], r1[jn], r0[jn]))
            f[mat_layer] = mat_id
            f.smooth = smooth

    if cap_a and r_a > 1e-5:
        ca_v = bm.verts.new(va)
        created.append(ca_v)
        for j in range(sides):
            jn = (j + 1) % sides
            f = bm.faces.new((ca_v, ring_verts[0][jn], ring_verts[0][j]))
            f[mat_layer] = mat_id
            f.smooth = False

    if cap_b and r_b > 1e-5:
        cb_v = bm.verts.new(vb)
        created.append(cb_v)
        for j in range(sides):
            jn = (j + 1) % sides
            f = bm.faces.new((cb_v, ring_verts[-1][j], ring_verts[-1][jn]))
            f[mat_layer] = mat_id
            f.smooth = False

    return created


def add_beveled_box(
    bm: bmesh.types.BMesh,
    mat_layer,
    center: tuple[float, float, float],
    size: tuple[float, float, float],
    mat_id: int,
    *,
    bevel: float = 0.008,
    rot_euler: tuple[float, float, float] = (0.0, 0.0, 0.0),
    bevel_segments: int = 2,
) -> list[bmesh.types.BMVert]:
    ret = bmesh.ops.create_cube(bm, size=1.0)
    verts = ret["verts"]
    sx, sy, sz = size
    for v in verts:
        v.co.x *= sx
        v.co.y *= sy
        v.co.z *= sz
    faces = list({f for v in verts for f in v.link_faces})
    for f in faces:
        f[mat_layer] = mat_id
        f.smooth = False
    if bevel > 1e-5:
        edges = list({e for f in faces for e in f.edges})
        bev = bmesh.ops.bevel(
            bm,
            geom=edges,
            offset=min(bevel, min(sx, sy, sz) * 0.32),
            offset_type="OFFSET",
            segments=bevel_segments,
            profile=0.5,
            affect="EDGES",
        )
        for f in bev["faces"]:
            f[mat_layer] = mat_id
            f.smooth = True
        verts = list({*(v for v in verts if v.is_valid), *bev["verts"]})
    mat = Matrix.Translation(Vector(center)) @ Euler(rot_euler, "XYZ").to_matrix().to_4x4()
    bmesh.ops.transform(bm, matrix=mat, verts=verts)
    return verts


def add_ellipsoid(
    bm: bmesh.types.BMesh,
    mat_layer,
    center: tuple[float, float, float],
    radii: tuple[float, float, float],
    mat_id: int,
    *,
    segments: int = 18,
    rings: int = 12,
    rot_euler: tuple[float, float, float] = (0.0, 0.0, 0.0),
) -> list[bmesh.types.BMVert]:
    ret = bmesh.ops.create_uvsphere(bm, u_segments=segments, v_segments=rings, radius=1.0)
    verts = ret["verts"]
    rx, ry, rz = radii
    for v in verts:
        v.co.x *= rx
        v.co.y *= ry
        v.co.z *= rz
    for f in {f for v in verts for f in v.link_faces}:
        f[mat_layer] = mat_id
        f.smooth = True
    mat = Matrix.Translation(Vector(center)) @ Euler(rot_euler, "XYZ").to_matrix().to_4x4()
    bmesh.ops.transform(bm, matrix=mat, verts=verts)
    return verts


def add_muzzle_star(
    bm: bmesh.types.BMesh,
    mat_layer,
    muzzle_pos: tuple[float, float, float],
    radius: float,
    length: float,
    mat_id: int = MAT_GLOW_AMBER,
    petals: int = 6,
) -> None:
    """Sculpt a 3D multi-petal muzzle flash star tucked inside the barrel at rest, extruded out on fire frames!"""
    mx, my, mz = muzzle_pos
    # Tag vertices via X > mx + 0.002 when extruded; in rest pose keep tucked just behind mx (-0.06 .. -0.01)
    # Wait: better yet, place it at rest tucked inside [mx - 0.08, mx - 0.01] at tiny 0.15x radius so it is 100% hidden
    # inside the barrel bore on rest frames, and deform_fn scales & pushes it forward on flash frames!
    add_ellipsoid(bm, mat_layer, (mx - 0.045, my, mz), (0.032, radius * 0.14, radius * 0.14), mat_id, segments=12, rings=8)
    for k in range(petals):
        ang = (k / petals) * math.tau + 0.25
        dy = math.sin(ang) * radius * 0.16
        dz = math.cos(ang) * radius * 0.16
        add_cylinder(
            bm, mat_layer,
            (mx - 0.055, my, mz),
            (mx - 0.012, my + dy, mz + dz),
            radius * 0.07, 0.0015, mat_id, sides=6,
        )


def expand_flash_region(
    pos: np.ndarray,
    muzzle: tuple[float, float, float],
    active_scale: float,
    forward_ext: float,
) -> np.ndarray:
    """Expand the hidden internal muzzle-flash star out of the barrel bore when active_scale > 0."""
    if active_scale <= 0.0:
        return pos
    mx, my, mz = muzzle
    out = pos.copy()
    # Select only the tucked flash vertices right behind muzzle bore center
    dx = pos[:, 0] - (mx - 0.045)
    dy = pos[:, 1] - my
    dz = pos[:, 2] - mz
    r_yz = np.hypot(dy, dz)
    # Wait: barrel walls have radius >= barrel_r; flash core is tiny inside the bore!
    mask = (pos[:, 0] > mx - 0.062) & (pos[:, 0] < mx - 0.008) & (r_yz < 0.016)
    if np.any(mask):
        u = np.clip((pos[mask, 0] - (mx - 0.060)) / 0.050, 0.0, 1.0)
        out[mask, 0] = mx + u * forward_ext * active_scale
        out[mask, 1] = my + dy[mask] * (6.2 * active_scale)
        out[mask, 2] = mz + dz[mask] * (6.2 * active_scale)
    return out


def rigid_recoil(
    pos: np.ndarray,
    nrm: np.ndarray,
    pivot: tuple[float, float, float],
    kick_back: float,
    pitch_up: float,
    roll: float = 0.0,
    yaw: float = 0.0,
) -> tuple[np.ndarray, np.ndarray]:
    # In (+X forward, +Y up, +Z right): pitching muzzle UP rotates +X toward +Y -> rotation around Z by +pitch_up!
    rm = np.array(Euler((roll, yaw, pitch_up), "XYZ").to_matrix(), dtype=np.float32)
    piv = np.array(pivot, dtype=np.float32)
    shift = np.array([-kick_back, 0.0, 0.0], dtype=np.float32)
    new_pos = ((pos - piv[None, :]) @ rm.T) + piv[None, :] + shift[None, :]
    new_nrm = nrm @ rm.T
    return new_pos, new_nrm


def finish_obj(bm: bmesh.types.BMesh, name: str, target_tris: int = 5800) -> bpy.types.Object:
    sb.reset_scene()
    obj = sb.finalize_bmesh_to_object(bm, name)
    if len(obj.data.polygons) > target_tris:
        bpy.context.view_layer.objects.active = obj
        obj.select_set(True)
        dec = obj.modifiers.new("Dec", "DECIMATE")
        dec.decimate_type = "COLLAPSE"
        dec.ratio = max(0.15, target_tris / float(len(obj.data.polygons)))
        bpy.ops.object.modifier_apply(modifier=dec.name)
    return obj


# ---------------------------------------------------------------------------
# 1. Powered Vibro-Axe (`v_axe.mdl`, 10 frames)
# ---------------------------------------------------------------------------
def build_v_axe(out_dir: pathlib.Path) -> None:
    bm, ml = new_bm()
    # Armored right forearm & gauntlet gripping shaft in lower-right view (`Z ~ +0.36, Y ~ -0.78, X ~ +0.42`)
    add_cylinder(bm, ml, (-0.28, -1.05, 0.56), (0.34, -0.66, 0.38), 0.095, 0.076, MAT_OLIVE, sides=16, rings=3)
    add_beveled_box(bm, ml, (0.08, -0.83, 0.46), (0.32, 0.14, 0.14), MAT_GUNMETAL, bevel=0.018, rot_euler=(0.22, 0.32, 0.52))
    # Exo-glove fist & knuckle armour
    add_ellipsoid(bm, ml, (0.38, -0.62, 0.36), (0.078, 0.070, 0.074), MAT_BLACK_POLY, segments=16, rings=10)
    for k in range(4):
        fz = 0.32 + k * 0.024
        add_cylinder(bm, ml, (0.41, -0.65 + k * 0.012, fz), (0.46, -0.60 + k * 0.012, fz - 0.03), 0.018, 0.015, MAT_GUNMETAL, sides=10)

    # Forged tungsten-titanium axe shaft running forward-upward from grip to head (`(0.24, -0.82, 0.40) -> (1.16, -0.10, 0.24)`)
    p_bot = Vector((0.20, -0.86, 0.41))
    p_top = Vector((1.14, -0.11, 0.23))
    add_cylinder(bm, ml, tuple(p_bot), tuple(p_top), 0.028, 0.032, MAT_GUNMETAL, sides=16, rings=4)
    # Knurled grip sleeve & pommel cap
    add_cylinder(bm, ml, tuple(p_bot + (p_top - p_bot) * 0.05), tuple(p_bot + (p_top - p_bot) * 0.38), 0.034, 0.034, MAT_BLACK_POLY, sides=16, rings=8, corrugate=0.06)
    add_cylinder(bm, ml, tuple(p_bot - (p_top - p_bot) * 0.04), tuple(p_bot + (p_top - p_bot) * 0.04), 0.042, 0.036, MAT_BRASS, sides=16)
    # Power conduit along spine of shaft
    add_cylinder(bm, ml, (0.52, -0.58, 0.36), (1.02, -0.18, 0.27), 0.012, 0.012, MAT_BRASS, sides=10, rings=6, corrugate=0.12)
    add_cylinder(bm, ml, (0.76, -0.39, 0.31), (0.94, -0.25, 0.28), 0.008, 0.008, MAT_GLOW_CYAN, sides=8)

    # Heavy Industrial Vibro-Cleaver Head at `p_top` — continuous swept razor blade (zero stepped blocks!)
    shaft_dir = (p_top - p_bot).normalized()
    # Blade faces forward-left (`+X` forward, `-Z` into screen center) for ferocious first-person cleaving!
    b_fwd = Vector((0.86, -0.18, -0.48)).normalized()
    b_side = shaft_dir.cross(b_fwd).normalized()
    b_fwd = b_side.cross(shaft_dir).normalized()

    collar_c = p_top - shaft_dir * 0.055
    add_beveled_box(
        bm, ml,
        tuple(collar_c),
        (0.11, 0.17, 0.076),
        MAT_GUNMETAL, bevel=0.014,
        rot_euler=(0.14, 0.46, 0.62),
    )
    # Glowing cyan power cells recessed on viewer-facing side of axe collar
    for u_off in (-0.038, 0.00, 0.038):
        gp = collar_c + shaft_dir * u_off - b_side * 0.038 - b_fwd * 0.015
        add_ellipsoid(bm, ml, tuple(gp), (0.010, 0.007, 0.010), MAT_GLOW_CYAN, segments=8, rings=6)

    # Continuous curved bearded vibro-axe cheek + razor double-bevel edge + glowing molten-amber plasma edge!
    n_arc = 15
    cheek_rings: list[list[bmesh.types.BMVert]] = []
    plasma_pts: list[Vector] = []
    for i in range(n_arc):
        v = (i / (n_arc - 1)) * 2.0 - 1.0  # -1 (bearded bottom hook) .. +1 (upper horn tip)
        # Curved crescent arc along shaft_dir + b_fwd
        along = shaft_dir * (v * 0.19 - 0.025 * (1.0 - v * v))
        reach = 0.165 + 0.055 * math.cos(v * 1.25) - 0.018 * v
        back_pt = collar_c + along * 0.52 + b_fwd * 0.032
        mid_pt = collar_c + along * 0.85 + b_fwd * (reach * 0.68)
        edge_pt = collar_c + along + b_fwd * reach
        plasma_pts.append(edge_pt)
        taper = 1.0 - 0.35 * (v * v)
        half_t = 0.024 * taper
        bevel_t = 0.012 * taper
        ring = [
            bm.verts.new(back_pt + b_side * half_t),
            bm.verts.new(mid_pt + b_side * bevel_t),
            bm.verts.new(edge_pt),
            bm.verts.new(mid_pt - b_side * bevel_t),
            bm.verts.new(back_pt - b_side * half_t),
        ]
        cheek_rings.append(ring)

    for i in range(n_arc - 1):
        r0, r1 = cheek_rings[i], cheek_rings[i + 1]
        for j in range(5):
            jn = (j + 1) % 5
            f = bm.faces.new((r0[j], r1[j], r1[jn], r0[jn]))
            f[ml] = MAT_CHROME if j in (1, 2) else MAT_GUNMETAL
            f.smooth = j not in (1, 2)
    # Cap bottom beard & top horn of the swept blade
    f_bot = bm.faces.new(tuple(reversed(cheek_rings[0])))
    f_bot[ml] = MAT_CHROME
    f_top = bm.faces.new(tuple(cheek_rings[-1]))
    f_top[ml] = MAT_CHROME

    # Continuous glowing molten-amber plasma filament running right along the curved razor edge!
    for i in range(n_arc - 1):
        add_cylinder(
            bm, ml,
            tuple(plasma_pts[i]), tuple(plasma_pts[i + 1]),
            0.0048, 0.0048, MAT_GLOW_AMBER, sides=8, cap_a=(i == 0), cap_b=(i == n_arc - 2),
        )

    # Rear armour-piercing spike opposite `b_fwd`
    spike_base = collar_c - b_fwd * 0.035 + shaft_dir * 0.015
    spike_tip = collar_c - b_fwd * 0.185 + shaft_dir * 0.035
    add_cylinder(bm, ml, tuple(spike_base), tuple(spike_tip), 0.030, 0.003, MAT_CHROME, sides=12)

    obj = finish_obj(bm, "VAxe", target_tris=4800)

    # 10-frame diagonal melee cleave matching guns[0].frames = 6 (rest=0, cock=1, slash=2..4, return=5, extra=6..9)
    swing_kf = [
        # (dx, dy, dz, rx, ry, rz)
        (0.00, 0.00, 0.00, 0.00, 0.00, 0.00),     # 0: poised rest
        (-0.22, 0.42, 0.12, -0.35, -0.25, 0.62),  # 1: raised high cocked back
        (0.14, 0.14, -0.06, 0.18, 0.22, -0.12),   # 2: fast diagonal slash through center
        (0.18, -0.24, -0.26, 0.45, 0.52, -0.58),  # 3: impact / follow-through low-left
        (0.06, -0.18, -0.14, 0.24, 0.28, -0.34),  # 4: recovering sweep
        (-0.04, -0.05, -0.04, 0.08, 0.08, -0.10), # 5: returning into rest
        (0.16, -0.12, -0.18, 0.32, 0.38, -0.42),  # 6..9: secondary alt frames if ever sampled
        (0.08, -0.26, 0.18, -0.22, -0.18, -0.35),
        (0.04, -0.12, 0.08, -0.10, -0.08, -0.15),
        (0.00, 0.00, 0.00, 0.00, 0.00, 0.00),
    ]
    piv = np.array([0.12, -0.92, 0.44], dtype=np.float32)

    def deform(f: int, pos: np.ndarray, nrm: np.ndarray):
        dx, dy, dz, rx, ry, rz = swing_kf[min(f, len(swing_kf) - 1)]
        rm = np.array(Euler((rx, ry, rz), "XYZ").to_matrix(), dtype=np.float32)
        p = ((pos - piv[None, :]) @ rm.T) + piv[None, :] + np.array([dx, dy, dz], dtype=np.float32)[None, :]
        n = nrm @ rm.T
        return p, n

    sb.export_smd2_animated(obj, out_dir / "v_axe.mdl", 768, make_arsenal_shader(), frame_count=10, deform_fn=deform)


# ---------------------------------------------------------------------------
# Shared Weapon Geometry Assemblers (used for BOTH 1st-person Held & 3rd-person Ground Pickups!)
# ---------------------------------------------------------------------------
def populate_shotgun(bm: bmesh.types.BMesh, ml, *, include_stock: bool, include_flash: bool) -> list[int]:
    """Build sleek polygonal tactical combat shotgun centered around Y=-0.27, Z=0.0, barrel tip at X=+0.69."""
    # Heavy chrome-lined barrel + recessed muzzle choke
    add_cylinder(bm, ml, (0.03, -0.226, 0.0), (0.69, -0.226, 0.0), 0.019, 0.0185, MAT_CHROME, sides=16, rings=2)
    add_cylinder(bm, ml, (0.65, -0.226, 0.0), (0.693, -0.226, 0.0), 0.021, 0.020, MAT_GUNMETAL, sides=16)
    add_cylinder(bm, ml, (0.64, -0.226, 0.0), (0.694, -0.226, 0.0), 0.014, 0.014, MAT_BLACK_POLY, sides=14)

    # Contoured polygonal SPAS/M4 barrel heat-shroud (sleek continuous chamfered profile, ZERO blocky protrusions!)
    shroud_prof = [
        (-0.024, -0.236),
        (-0.025, -0.214),
        (-0.015, -0.199),
        (0.015, -0.199),
        (0.025, -0.214),
        (0.024, -0.236),
        (0.017, -0.244),
        (-0.017, -0.244),
    ]
    shroud_xs = [0.04, 0.12, 0.56, 0.625]
    shroud_rings: list[list[bmesh.types.BMVert]] = []
    for r_idx, sx in enumerate(shroud_xs):
        taper = 0.93 if r_idx == 3 else 1.0
        y_drop = -0.003 if r_idx == 3 else 0.0
        ring = [bm.verts.new((sx, py * taper + (1.0 - taper) * (-0.225) + y_drop, pz * taper)) for (pz, py) in shroud_prof]
        shroud_rings.append(ring)
    for r_idx in range(len(shroud_rings) - 1):
        r0, r1 = shroud_rings[r_idx], shroud_rings[r_idx + 1]
        n_p = len(shroud_prof)
        for j in range(n_p):
            jn = (j + 1) % n_p
            f = bm.faces.new((r0[j], r1[j], r1[jn], r0[jn]))
            f[ml] = MAT_GUNMETAL
            f.smooth = j in (0, 1, 3, 4)
    f_cap0 = bm.faces.new(tuple(reversed(shroud_rings[0])))
    f_cap0[ml] = MAT_GUNMETAL
    f_cap1 = bm.faces.new(tuple(shroud_rings[-1]))
    f_cap1[ml] = MAT_GUNMETAL

    # Flush dark cooling slots recessed along the angled upper cheeks of the barrel shroud
    for k in range(8):
        xk = 0.12 + k * 0.056
        for s in (-1.0, 1.0):
            add_ellipsoid(
                bm, ml,
                (xk, -0.209, s * 0.0205),
                (0.018, 0.0045, 0.004),
                MAT_BLACK_POLY,
                rot_euler=(s * 0.52, 0.0, 0.0),
                segments=10, rings=6,
            )

    # Low-profile 3.5mm continuous sighting rib along spine
    add_beveled_box(bm, ml, (0.24, -0.196, 0.0), (0.76, 0.006, 0.018), MAT_BLACK_POLY, bevel=0.002)

    # Under-barrel tubular magazine + front barrel clamp + brass follower cap
    add_cylinder(bm, ml, (0.05, -0.266, 0.0), (0.63, -0.266, 0.0), 0.0185, 0.0185, MAT_GUNMETAL, sides=16)
    add_cylinder(bm, ml, (0.63, -0.266, 0.0), (0.658, -0.266, 0.0), 0.020, 0.017, MAT_BRASS, sides=16)
    add_beveled_box(bm, ml, (0.575, -0.246, 0.0), (0.032, 0.054, 0.042), MAT_BLACK_POLY, bevel=0.006)

    # Chamfered polygonal steel receiver (sleek 8-sided tapered profile, NO chunky blocks)
    rec_prof = [
        (-0.031, -0.292),
        (-0.034, -0.238),
        (-0.021, -0.201),
        (0.021, -0.201),
        (0.034, -0.238),
        (0.031, -0.292),
    ]
    rec_xs = [(-0.20, 0.86, -0.012), (-0.15, 1.0, 0.0), (0.05, 1.0, 0.0), (0.08, 0.90, -0.004)]
    rec_rings: list[list[bmesh.types.BMVert]] = []
    for sx, sc, dy in rec_xs:
        ring = [bm.verts.new((sx, -0.246 + (py + 0.246) * sc + dy, pz * sc)) for (pz, py) in rec_prof]
        rec_rings.append(ring)
    for r_idx in range(len(rec_rings) - 1):
        r0, r1 = rec_rings[r_idx], rec_rings[r_idx + 1]
        for j in range(len(rec_prof)):
            jn = (j + 1) % len(rec_prof)
            f = bm.faces.new((r0[j], r1[j], r1[jn], r0[jn]))
            f[ml] = MAT_GUNMETAL
            f.smooth = False
    bm.faces.new(tuple(reversed(rec_rings[0])))[ml] = MAT_GUNMETAL
    bm.faces.new(tuple(rec_rings[-1]))[ml] = MAT_GUNMETAL

    # Brushed chrome bolt carrier & brass rim inside ejection port
    add_cylinder(bm, ml, (-0.085, -0.238, 0.021), (0.015, -0.238, 0.021), 0.0135, 0.0135, MAT_CHROME, sides=12)
    add_cylinder(bm, ml, (-0.015, -0.238, 0.032), (0.005, -0.238, 0.044), 0.0045, 0.0040, MAT_CHROME, sides=8)

    # Glowing jade ghost-ring rear sight & front tritium blade
    for s in (-1.0, 1.0):
        add_beveled_box(bm, ml, (-0.145, -0.189, s * 0.012), (0.018, 0.016, 0.0045), MAT_GUNMETAL, bevel=0.0015)
        add_ellipsoid(bm, ml, (-0.152, -0.187, s * 0.012), (0.0026, 0.0026, 0.0026), MAT_GLOW_CYAN, segments=8, rings=6)
    add_beveled_box(bm, ml, (0.648, -0.194, 0.0), (0.024, 0.016, 0.006), MAT_GUNMETAL, bevel=0.0018)
    add_ellipsoid(bm, ml, (0.640, -0.188, 0.0), (0.0045, 0.0036, 0.0036), MAT_GLOW_AMBER, segments=8, rings=6)

    # Side-saddle spare 12-gauge shells on left receiver
    for k in range(4):
        sx = -0.125 + k * 0.030
        add_cylinder(bm, ml, (sx, -0.276, -0.036), (sx, -0.234, -0.036), 0.0092, 0.0092, MAT_OLIVE, sides=10)
        add_cylinder(bm, ml, (sx, -0.234, -0.036), (sx, -0.221, -0.036), 0.0096, 0.0096, MAT_BRASS, sides=10)

    # Contoured ergonomic tactical pump forend (collect vertex indices so pump cycles backward on frames 2..5!)
    before = len(bm.verts)
    fore_prof = [
        (-0.026, -0.248),
        (-0.032, -0.272),
        (-0.022, -0.302),
        (0.022, -0.302),
        (0.032, -0.272),
        (0.026, -0.248),
    ]
    fore_rings: list[list[bmesh.types.BMVert]] = []
    n_fore = 11
    for i in range(n_fore):
        u = i / (n_fore - 1)
        fx = 0.17 + u * 0.32
        rib = 1.0 - 0.06 * (i % 2) if 1 <= i <= n_fore - 2 else 0.88
        ring = [bm.verts.new((fx, -0.274 + (py + 0.274) * rib, pz * rib)) for (pz, py) in fore_prof]
        fore_rings.append(ring)
    for i in range(n_fore - 1):
        r0, r1 = fore_rings[i], fore_rings[i + 1]
        rib_mat = MAT_BRASS if (i % 2 == 1 and 1 <= i <= n_fore - 3) else MAT_BLACK_POLY
        for j in range(len(fore_prof)):
            jn = (j + 1) % len(fore_prof)
            f = bm.faces.new((r0[j], r1[j], r1[jn], r0[jn]))
            f[ml] = rib_mat
            f.smooth = True
    bm.faces.new(tuple(reversed(fore_rings[0])))[ml] = MAT_BLACK_POLY
    bm.faces.new(tuple(fore_rings[-1]))[ml] = MAT_BLACK_POLY
    bm.verts.ensure_lookup_table()
    pump_indices = list(range(before, len(bm.verts)))

    # Trigger guard, ergonomic pistol grip & optional full buttstock
    add_beveled_box(bm, ml, (-0.11, -0.308, 0.0), (0.070, 0.036, 0.018), MAT_GUNMETAL, bevel=0.005)
    add_beveled_box(bm, ml, (-0.175, -0.345, 0.0), (0.060, 0.128, 0.044), MAT_BLACK_POLY, bevel=0.012, rot_euler=(0.0, 0.0, -0.38))
    if include_stock:
        add_beveled_box(bm, ml, (-0.38, -0.295, 0.0), (0.38, 0.092, 0.048), MAT_BLACK_POLY, bevel=0.014, rot_euler=(0.0, 0.0, -0.10))
        add_beveled_box(bm, ml, (-0.57, -0.315, 0.0), (0.032, 0.132, 0.052), MAT_GUNMETAL, bevel=0.008)

    if include_flash:
        add_muzzle_star(bm, ml, (0.694, -0.226, 0.0), radius=0.095, length=0.28, mat_id=MAT_GLOW_AMBER, petals=6)
    return pump_indices


def populate_supershotgun(bm: bmesh.types.BMesh, ml, *, include_stock: bool, include_flash: bool) -> None:
    """Heavy double-barreled break-action breacher (`Z = +-0.028`, `Y ~ -0.26`, `X` up to `+0.525`)."""
    for s in (-1.0, 1.0):
        bz = s * 0.028
        add_cylinder(bm, ml, (-0.01, -0.238, bz), (0.522, -0.238, bz), 0.025, 0.024, MAT_GUNMETAL, sides=16, rings=3)
        add_cylinder(bm, ml, (0.46, -0.238, bz), (0.524, -0.238, bz), 0.0265, 0.0255, MAT_CHROME, sides=16)
        add_cylinder(bm, ml, (0.48, -0.238, bz), (0.525, -0.238, bz), 0.017, 0.017, MAT_BLACK_POLY, sides=14)
        # Exposed brass breech shell rims & twin cocked hammers
        add_cylinder(bm, ml, (-0.022, -0.238, bz), (-0.005, -0.238, bz), 0.022, 0.022, MAT_BRASS, sides=14)
        add_beveled_box(bm, ml, (-0.055, -0.205, s * 0.022), (0.028, 0.034, 0.010), MAT_CHROME, bevel=0.003, rot_euler=(0.0, 0.0, -0.45))
        if include_flash:
            add_muzzle_star(bm, ml, (0.524, -0.238, bz), radius=0.09, length=0.22, mat_id=MAT_GLOW_AMBER, petals=5)

    # Center ventilated rib & glowing crimson front bead
    add_beveled_box(bm, ml, (0.25, -0.212, 0.0), (0.50, 0.010, 0.020), MAT_GUNMETAL, bevel=0.003)
    add_ellipsoid(bm, ml, (0.50, -0.203, 0.0), (0.006, 0.005, 0.005), MAT_GLOW_CRIMSON, segments=8, rings=6)
    # Barrel clamp collar & walnut Beaver-tail forend
    add_beveled_box(bm, ml, (0.39, -0.244, 0.0), (0.045, 0.058, 0.116), MAT_BRASS, bevel=0.006)
    add_beveled_box(bm, ml, (0.18, -0.278, 0.0), (0.28, 0.056, 0.106), MAT_WOOD_LEATHER, bevel=0.016)
    # Heavy boxlock receiver & top break-lever
    add_beveled_box(bm, ml, (-0.085, -0.262, 0.0), (0.16, 0.086, 0.102), MAT_CHROME, bevel=0.012)
    add_beveled_box(bm, ml, (-0.075, -0.212, 0.0), (0.075, 0.014, 0.024), MAT_BRASS, bevel=0.004)
    add_beveled_box(bm, ml, (-0.17, -0.335, 0.0), (0.075, 0.115, 0.058), MAT_WOOD_LEATHER, bevel=0.012, rot_euler=(0.0, 0.0, -0.42))
    if include_stock:
        add_beveled_box(bm, ml, (-0.38, -0.30, 0.0), (0.38, 0.105, 0.064), MAT_WOOD_LEATHER, bevel=0.014, rot_euler=(0.0, 0.0, -0.12))
        add_beveled_box(bm, ml, (-0.57, -0.32, 0.0), (0.032, 0.14, 0.068), MAT_BRASS, bevel=0.007)


def populate_nailgun(bm: bmesh.types.BMesh, ml, *, include_stock: bool, include_flash: bool) -> None:
    """Twin-barrel electromagnetic flechette carbine (`Z = +-0.068`, `Y ~ -0.46`, `X` up to `+1.13`)."""
    for s in (-1.0, 1.0):
        bz = s * 0.068
        add_cylinder(bm, ml, (0.42, -0.44, bz), (1.135, -0.44, bz), 0.032, 0.028, MAT_GUNMETAL, sides=14, rings=4)
        add_cylinder(bm, ml, (0.55, -0.44, bz), (0.98, -0.44, bz), 0.038, 0.038, MAT_BRASS, sides=14, rings=8, corrugate=0.10)
        add_cylinder(bm, ml, (1.06, -0.44, bz), (1.138, -0.44, bz), 0.035, 0.031, MAT_CHROME, sides=14)
        if include_flash:
            add_muzzle_star(bm, ml, (1.136, -0.44, bz), radius=0.085, length=0.22, mat_id=MAT_GLOW_CYAN, petals=5)

    # Central accelerator chassis, twin barrel yokes & glowing cyan capacitor rails
    add_beveled_box(bm, ml, (0.34, -0.48, 0.0), (0.44, 0.13, 0.21), MAT_GUNMETAL, bevel=0.016)
    add_beveled_box(bm, ml, (0.76, -0.45, 0.0), (0.06, 0.085, 0.22), MAT_BLACK_POLY, bevel=0.008)
    add_beveled_box(bm, ml, (1.02, -0.45, 0.0), (0.05, 0.080, 0.21), MAT_GUNMETAL, bevel=0.008)
    for s in (-1.0, 1.0):
        add_cylinder(bm, ml, (0.24, -0.41, s * 0.092), (0.72, -0.41, s * 0.092), 0.009, 0.009, MAT_GLOW_CYAN, sides=8)

    # Top flechette hopper magazine with visible steel nail tips!
    add_beveled_box(bm, ml, (0.38, -0.38, 0.0), (0.26, 0.075, 0.16), MAT_OLIVE, bevel=0.010)
    for k in range(6):
        nx = 0.29 + k * 0.036
        add_cylinder(bm, ml, (nx, -0.34, -0.055), (nx, -0.34, 0.055), 0.007, 0.002, MAT_CHROME, sides=8)

    add_beveled_box(bm, ml, (0.18, -0.60, 0.0), (0.08, 0.16, 0.06), MAT_BLACK_POLY, bevel=0.010, rot_euler=(0.0, 0.0, -0.32))
    if include_stock:
        add_beveled_box(bm, ml, (-0.04, -0.51, 0.0), (0.34, 0.11, 0.07), MAT_BLACK_POLY, bevel=0.012)


def populate_supernailgun(bm: bmesh.types.BMesh, ml, *, include_stock: bool, include_flash: bool) -> None:
    """Quad-barrel rotary hyper-flechette Gatling cannon (`z_mid = +0.075`, `Y ~ -0.50`, `X` up to `+1.30`)."""
    cy, cz = -0.48, 0.075
    cluster_r = 0.058
    for k in range(4):
        ang = (k / 4.0) * math.tau + math.pi * 0.25
        by = cy + math.sin(ang) * cluster_r
        bz = cz + math.cos(ang) * cluster_r
        add_cylinder(bm, ml, (0.34, by, bz), (1.305, by, bz), 0.024, 0.022, MAT_GUNMETAL, sides=12, rings=3)
        add_cylinder(bm, ml, (1.22, by, bz), (1.308, by, bz), 0.027, 0.024, MAT_CHROME, sides=12)

    # Central spindle + 3 perforated rotary barrel clamps
    add_cylinder(bm, ml, (0.32, cy, cz), (1.26, cy, cz), 0.022, 0.018, MAT_BRASS, sides=12)
    for xc in (0.62, 0.94, 1.20):
        add_cylinder(bm, ml, (xc - 0.025, cy, cz), (xc + 0.025, cy, cz), 0.095, 0.095, MAT_CHROME, sides=20)

    # Heavy motor drive housing, glowing overdrive thermal vents & drum feed cassette
    add_cylinder(bm, ml, (-0.06, cy, cz), (0.38, cy, cz), 0.135, 0.125, MAT_GUNMETAL, sides=20, rings=2)
    add_beveled_box(bm, ml, (0.16, cy - 0.11, cz), (0.38, 0.09, 0.18), MAT_OLIVE, bevel=0.014)
    for k in range(4):
        vx = 0.04 + k * 0.075
        add_beveled_box(bm, ml, (vx, cy + 0.04, cz - 0.125), (0.045, 0.032, 0.020), MAT_GLOW_AMBER, bevel=0.003)
        add_beveled_box(bm, ml, (vx, cy + 0.04, cz + 0.125), (0.045, 0.032, 0.020), MAT_GLOW_AMBER, bevel=0.003)
    # Side helical drum magazine
    add_cylinder(bm, ml, (0.18, cy - 0.04, cz + 0.10), (0.18, cy - 0.04, cz + 0.24), 0.11, 0.10, MAT_OLIVE, sides=18)
    add_cylinder(bm, ml, (0.18, cy - 0.04, cz + 0.24), (0.18, cy - 0.04, cz + 0.255), 0.06, 0.05, MAT_BRASS, sides=16)
    # Top chainsaw-style carry handle bar
    add_cylinder(bm, ml, (0.36, cy + 0.15, cz - 0.09), (0.36, cy + 0.15, cz + 0.09), 0.016, 0.016, MAT_BLACK_POLY, sides=10)
    for s in (-1.0, 1.0):
        add_cylinder(bm, ml, (0.34, cy + 0.06, cz + s * 0.09), (0.36, cy + 0.15, cz + s * 0.09), 0.014, 0.014, MAT_GUNMETAL, sides=10)

    if include_stock:
        add_beveled_box(bm, ml, (-0.22, cy - 0.05, cz), (0.28, 0.12, 0.09), MAT_BLACK_POLY, bevel=0.014)
    if include_flash:
        add_muzzle_star(bm, ml, (1.308, cy, cz), radius=0.14, length=0.46, mat_id=MAT_GLOW_AMBER, petals=8)


def populate_grenadelauncher(bm: bmesh.types.BMesh, ml, *, include_stock: bool, include_flash: bool) -> list[int]:
    """6-chamber 40mm revolving grenade launcher (`Z = 0`, `Y ~ -0.42`, `X` up to `+0.895`). Returns drum indices."""
    # Large-bore 40mm rifled barrel + slotted compensator + dark bore
    add_cylinder(bm, ml, (0.32, -0.37, 0.0), (0.895, -0.37, 0.0), 0.046, 0.044, MAT_GUNMETAL, sides=20, rings=3)
    add_cylinder(bm, ml, (0.80, -0.37, 0.0), (0.898, -0.37, 0.0), 0.052, 0.050, MAT_CHROME, sides=20)
    add_cylinder(bm, ml, (0.82, -0.37, 0.0), (0.899, -0.37, 0.0), 0.036, 0.036, MAT_BLACK_POLY, sides=18)
    # Top sight rail & folding ladder quadrant sight with glowing amber reticle
    add_beveled_box(bm, ml, (0.56, -0.318, 0.0), (0.44, 0.018, 0.034), MAT_GUNMETAL, bevel=0.004)
    add_beveled_box(bm, ml, (0.42, -0.275, 0.0), (0.016, 0.072, 0.044), MAT_CHROME, bevel=0.003)
    add_ellipsoid(bm, ml, (0.42, -0.258, 0.0), (0.005, 0.005, 0.008), MAT_GLOW_AMBER, segments=8, rings=6)
    # Under-barrel foregrip & structural frame bridge
    add_beveled_box(bm, ml, (0.52, -0.44, 0.0), (0.28, 0.042, 0.056), MAT_BLACK_POLY, bevel=0.008)
    add_beveled_box(bm, ml, (0.55, -0.52, 0.0), (0.055, 0.13, 0.046), MAT_BLACK_POLY, bevel=0.010, rot_euler=(0.0, 0.0, 0.18))
    add_beveled_box(bm, ml, (0.18, -0.31, 0.0), (0.34, 0.024, 0.052), MAT_GUNMETAL, bevel=0.005)
    add_beveled_box(bm, ml, (0.18, -0.53, 0.0), (0.34, 0.028, 0.062), MAT_GUNMETAL, bevel=0.006)

    # 6-chamber fluted revolving cylinder drum centered at `(0.18, -0.42, 0.0)`!
    before = len(bm.verts)
    add_cylinder(bm, ml, (0.04, -0.42, 0.0), (0.32, -0.42, 0.0), 0.112, 0.112, MAT_OLIVE, sides=24, rings=2)
    for k in range(6):
        ang = (k / 6.0) * math.tau
        cy = -0.42 + math.sin(ang) * 0.068
        cz = math.cos(ang) * 0.068
        add_cylinder(bm, ml, (0.036, cy, cz), (0.324, cy, cz), 0.032, 0.032, MAT_GUNMETAL, sides=14)
        # Brass-nosed 40mm warhead visible inside each chamber!
        add_ellipsoid(bm, ml, (0.318, cy, cz), (0.024, 0.026, 0.026), MAT_BRASS, segments=12, rings=8)
    bm.verts.ensure_lookup_table()
    drum_indices = list(range(before, len(bm.verts)))

    # Rear breech shield, pistol grip & stock
    add_cylinder(bm, ml, (0.01, -0.42, 0.0), (0.042, -0.42, 0.0), 0.118, 0.118, MAT_GUNMETAL, sides=24)
    add_beveled_box(bm, ml, (-0.05, -0.56, 0.0), (0.075, 0.16, 0.054), MAT_BLACK_POLY, bevel=0.010, rot_euler=(0.0, 0.0, -0.35))
    if include_stock:
        add_beveled_box(bm, ml, (-0.24, -0.46, 0.0), (0.34, 0.095, 0.058), MAT_WOOD_LEATHER, bevel=0.012, rot_euler=(0.0, 0.0, -0.08))
    if include_flash:
        add_muzzle_star(bm, ml, (0.898, -0.37, 0.0), radius=0.13, length=0.36, mat_id=MAT_GLOW_AMBER, petals=6)
    return drum_indices


def populate_rocketlauncher(bm: bmesh.types.BMesh, ml, *, include_stock: bool, include_flash: bool) -> None:
    """Heavy smart-ordnance guided rocket tube (`z_mid = +0.052`, `Y ~ -0.46`, `X` up to `+1.38`)."""
    cy, cz = -0.45, 0.052
    # Main composite launch tube + flared blast collar + reinforcing structural rings
    add_cylinder(bm, ml, (-0.14, cy, cz), (1.32, cy, cz), 0.082, 0.080, MAT_OLIVE, sides=24, rings=4)
    add_cylinder(bm, ml, (1.24, cy, cz), (1.382, cy, cz), 0.086, 0.104, MAT_GUNMETAL, sides=24)
    add_cylinder(bm, ml, (1.30, cy, cz), (1.384, cy, cz), 0.072, 0.072, MAT_BLACK_POLY, sides=20)
    for xr in (0.08, 0.44, 0.80, 1.12):
        add_cylinder(bm, ml, (xr - 0.025, cy, cz), (xr + 0.025, cy, cz), 0.094, 0.094, MAT_GUNMETAL, sides=24)

    # Top smart-rail, locking feed clamps & copper hydraulic line
    add_beveled_box(bm, ml, (0.62, cy + 0.095, cz), (0.96, 0.026, 0.054), MAT_GUNMETAL, bevel=0.005)
    add_cylinder(bm, ml, (0.12, cy + 0.075, cz + 0.055), (1.08, cy + 0.075, cz + 0.055), 0.011, 0.011, MAT_BRASS, sides=10)

    # Side-mounted laser targeter / optical rangefinder pod (left side `-Z`, directly visible to player's eye!)
    add_beveled_box(bm, ml, (0.68, cy + 0.02, cz - 0.115), (0.34, 0.095, 0.078), MAT_GUNMETAL, bevel=0.012)
    add_cylinder(bm, ml, (0.84, cy + 0.025, cz - 0.118), (0.89, cy + 0.025, cz - 0.118), 0.030, 0.028, MAT_CHROME, sides=16)
    add_ellipsoid(bm, ml, (0.89, cy + 0.025, cz - 0.118), (0.008, 0.022, 0.022), MAT_GLOW_CRIMSON, segments=12, rings=8)
    for k in range(3):
        add_beveled_box(bm, ml, (0.56 + k * 0.045, cy + 0.045, cz - 0.156), (0.028, 0.014, 0.008), MAT_GLOW_CYAN, bevel=0.002)

    # Foregrip & trigger assembly
    add_beveled_box(bm, ml, (0.72, cy - 0.15, cz), (0.065, 0.15, 0.054), MAT_BLACK_POLY, bevel=0.010, rot_euler=(0.0, 0.0, 0.15))
    add_beveled_box(bm, ml, (0.28, cy - 0.16, cz), (0.075, 0.17, 0.056), MAT_BLACK_POLY, bevel=0.010, rot_euler=(0.0, 0.0, -0.25))
    if include_stock:
        add_cylinder(bm, ml, (-0.34, cy, cz), (-0.12, cy, cz), 0.108, 0.088, MAT_GUNMETAL, sides=24)
    if include_flash:
        add_muzzle_star(bm, ml, (1.384, cy, cz), radius=0.16, length=0.54, mat_id=MAT_GLOW_AMBER, petals=8)


def populate_thunderbolt(bm: bmesh.types.BMesh, ml, *, include_stock: bool) -> list[int]:
    """Experimental Tesla-Magneto Arc Cannon (`z_mid = +0.04`, `Y ~ -0.38`, `X` up to `+0.93`). Returns claw indices."""
    cy, cz = -0.38, 0.040
    # Heavy armored capacitor chassis & copper superconducting bus-coils
    add_beveled_box(bm, ml, (0.05, cy - 0.03, cz), (0.64, 0.16, 0.22), MAT_GUNMETAL, bevel=0.018)
    add_cylinder(bm, ml, (0.34, cy, cz), (0.76, cy, cz), 0.068, 0.052, MAT_BRASS, sides=18, rings=10, corrugate=0.14)
    # Glowing cyan plasma core rail & status bars along top & left side
    add_cylinder(bm, ml, (0.14, cy + 0.065, cz), (0.74, cy + 0.065, cz), 0.022, 0.018, MAT_GLOW_CYAN, sides=14)
    for s in (-1.0, 1.0):
        add_cylinder(bm, ml, (-0.12, cy - 0.02, cz + s * 0.125), (0.48, cy - 0.01, cz + s * 0.095), 0.022, 0.018, MAT_BLACK_POLY, sides=12, rings=6, corrugate=0.10)
        for k in range(4):
            add_beveled_box(bm, ml, (-0.04 + k * 0.085, cy + 0.03, cz + s * 0.114), (0.048, 0.022, 0.010), MAT_GLOW_CYAN, bevel=0.002)

    # Focal superconducting plasma orb at `(0.83, cy, cz)`
    add_cylinder(bm, ml, (0.74, cy, cz), (0.80, cy, cz), 0.072, 0.064, MAT_CHROME, sides=20)
    add_ellipsoid(bm, ml, (0.84, cy, cz), (0.046, 0.046, 0.046), MAT_GLOW_CYAN, segments=16, rings=12)

    # 3 Articulated Tungsten-Chrome Claw Electrodes ringing the plasma orb (`X` out to `+0.93`)
    before = len(bm.verts)
    for k in range(3):
        ang = (k / 3.0) * math.tau + math.pi * 0.5
        ry = math.sin(ang)
        rz = math.cos(ang)
        p0 = (0.77, cy + ry * 0.068, cz + rz * 0.068)
        p1 = (0.86, cy + ry * 0.086, cz + rz * 0.086)
        p2 = (0.93, cy + ry * 0.038, cz + rz * 0.038)
        add_cylinder(bm, ml, p0, p1, 0.018, 0.014, MAT_CHROME, sides=10)
        add_cylinder(bm, ml, p1, p2, 0.014, 0.004, MAT_CHROME, sides=10)
        add_ellipsoid(bm, ml, p2, (0.009, 0.007, 0.007), MAT_GLOW_CYAN, segments=8, rings=6)
    bm.verts.ensure_lookup_table()
    claw_indices = list(range(before, len(bm.verts)))

    if include_stock:
        add_beveled_box(bm, ml, (-0.36, cy - 0.05, cz), (0.36, 0.13, 0.14), MAT_OLIVE, bevel=0.016)
    return claw_indices


# ---------------------------------------------------------------------------
# Export All 7 Held Firearms + All 7 Ground Weapon Pickups
# ---------------------------------------------------------------------------
def build_held_and_ground_weapons(out_dir: pathlib.Path) -> None:
    shader = make_arsenal_shader()

    # 2. Held Shotgun (`shotgun.mdl`, 8 frames)
    bm, ml = new_bm()
    pump_v = populate_shotgun(bm, ml, include_stock=False, include_flash=True)
    obj = finish_obj(bm, "HeldShotgun", target_tris=5600)
    # Note: decimation changes vertex indices, so select pump forend by rest bounding box!
    sg_recoil = [
        (0.00, 0.00, 0.0, 1.0),  # 0: rest (flash=0)
        (0.07, 0.07, 0.00, 1.0), # 1: fire + flash!
        (0.14, 0.13, 0.04, 0.0), # 2: peak recoil + pump starts
        (0.11, 0.10, 0.11, 0.0), # 3: pump pulled back
        (0.08, 0.07, 0.12, 0.0), # 4: pump back peak
        (0.05, 0.04, 0.06, 0.0), # 5: pump slamming forward
        (0.02, 0.015, 0.01, 0.0),# 6: settling
        (0.00, 0.00, 0.00, 0.0), # 7: rest
    ]

    def deform_sg(f: int, pos: np.ndarray, nrm: np.ndarray):
        kb, pu, pump_back, _ = sg_recoil[min(f, 7)]
        p = pos.copy()
        if f == 1:
            p = expand_flash_region(p, (0.692, -0.225, 0.0), 1.0, 0.28)
        if pump_back > 0.0:
            pm = (pos[:, 0] > 0.20) & (pos[:, 0] < 0.50) & (pos[:, 1] < -0.242)
            p[pm, 0] -= pump_back
        return rigid_recoil(p, nrm, (-0.12, -0.28, 0.0), kb, pu)

    sb.export_smd2_animated(obj, out_dir / "shotgun.mdl", 768, shader, frame_count=8, deform_fn=deform_sg)

    # 3. Held Super Shotgun (`supershotgun.mdl`, 8 frames)
    bm, ml = new_bm()
    populate_supershotgun(bm, ml, include_stock=False, include_flash=True)
    obj = finish_obj(bm, "HeldSuperShotgun", target_tris=5800)
    ssg_recoil = [
        (0.00, 0.00),
        (0.10, 0.11),
        (0.18, 0.20),
        (0.15, 0.17),
        (0.10, 0.11),
        (0.05, 0.06),
        (0.02, 0.02),
        (0.00, 0.00),
    ]

    def deform_ssg(f: int, pos: np.ndarray, nrm: np.ndarray):
        kb, pu = ssg_recoil[min(f, 7)]
        p = pos.copy()
        if f == 1:
            p = expand_flash_region(p, (0.524, -0.238, -0.028), 1.0, 0.22)
            p = expand_flash_region(p, (0.524, -0.238, 0.028), 1.0, 0.22)
        return rigid_recoil(p, nrm, (-0.12, -0.29, 0.0), kb, pu)

    sb.export_smd2_animated(obj, out_dir / "supershotgun.mdl", 768, shader, frame_count=8, deform_fn=deform_ssg)

    # 4. Held Nailgun (`nailgun.mdl`, 9 frames — alternating left/right barrel reciprocation & cyan flash)
    bm, ml = new_bm()
    populate_nailgun(bm, ml, include_stock=False, include_flash=True)
    obj = finish_obj(bm, "HeldNailgun", target_tris=5600)

    def deform_ng(f: int, pos: np.ndarray, nrm: np.ndarray):
        if f == 0:
            return pos.copy(), nrm.copy()
        right_fire = (f % 2) == 1
        p = pos.copy()
        side_z = 0.068 if right_fire else -0.068
        p = expand_flash_region(p, (1.136, -0.44, side_z), 1.0, 0.20)
        # Reciprocate the active barrel backward by 0.065m!
        bm_mask = (pos[:, 0] > 0.44) & ((pos[:, 2] > 0.025) if right_fire else (pos[:, 2] < -0.025))
        p[bm_mask, 0] -= 0.065
        return rigid_recoil(p, nrm, (0.20, -0.52, 0.0), 0.035, 0.028, roll=0.025 if right_fire else -0.025)

    sb.export_smd2_animated(obj, out_dir / "nailgun.mdl", 768, shader, frame_count=9, deform_fn=deform_ng)

    # 5. Held Super Nailgun (`supernailgun.mdl`, 9 frames — rotating 4-barrel Gatling cluster + jackhammer kick!)
    bm, ml = new_bm()
    populate_supernailgun(bm, ml, include_stock=False, include_flash=True)
    obj = finish_obj(bm, "HeldSuperNailgun", target_tris=6000)

    def deform_sng(f: int, pos: np.ndarray, nrm: np.ndarray):
        if f == 0:
            return pos.copy(), nrm.copy()
        p = pos.copy()
        n = nrm.copy()
        flash_s = 1.0 if (f % 2 == 1) else 0.62
        p = expand_flash_region(p, (1.308, -0.48, 0.075), flash_s, 0.44)
        # Spin the entire rotary barrel cluster (`X > 0.35`, within radius 0.105 of `(-0.48, 0.075)`)!
        dy = pos[:, 1] - (-0.48)
        dz = pos[:, 2] - 0.075
        rot_mask = (pos[:, 0] > 0.35) & (np.hypot(dy, dz) < 0.112) & (pos[:, 1] < -0.35)
        ang = f * (math.pi * 0.25)
        ca, sa = math.cos(ang), math.sin(ang)
        py_m = p[rot_mask, 1] - (-0.48)
        pz_m = p[rot_mask, 2] - 0.075
        p[rot_mask, 1] = -0.48 + (ca * py_m - sa * pz_m)
        p[rot_mask, 2] = 0.075 + (sa * py_m + ca * pz_m)
        ny_m, nz_m = n[rot_mask, 1].copy(), n[rot_mask, 2].copy()
        n[rot_mask, 1] = ca * ny_m - sa * nz_m
        n[rot_mask, 2] = sa * ny_m + ca * nz_m
        kb = 0.055 if (f % 2 == 1) else 0.025
        return rigid_recoil(p, n, (0.05, -0.52, 0.075), kb, 0.032 if (f % 2 == 1) else 0.016)

    sb.export_smd2_animated(obj, out_dir / "supernailgun.mdl", 768, shader, frame_count=9, deform_fn=deform_sng)

    # 6. Held Grenade Launcher (`grenadelauncher.mdl`, 8 frames — recoil + 60-degree revolving drum advance!)
    bm, ml = new_bm()
    populate_grenadelauncher(bm, ml, include_stock=False, include_flash=True)
    obj = finish_obj(bm, "HeldGrenadeLauncher", target_tris=5800)
    gl_recoil = [
        (0.00, 0.00, 0.0),
        (0.09, 0.09, 0.15),
        (0.17, 0.16, 0.45),
        (0.15, 0.14, 0.75),
        (0.11, 0.10, 0.95),
        (0.06, 0.06, 1.00),
        (0.02, 0.02, 1.00),
        (0.00, 0.00, 1.00),
    ]

    def deform_gl(f: int, pos: np.ndarray, nrm: np.ndarray):
        kb, pu, drum_u = gl_recoil[min(f, 7)]
        p = pos.copy()
        n = nrm.copy()
        if f == 1:
            p = expand_flash_region(p, (0.898, -0.37, 0.0), 1.0, 0.36)
        # Rotate 6-chamber cylinder drum by 60 deg (`pi/3`) around `(Y=-0.42, Z=0.0)`
        if drum_u > 0.0:
            dy = pos[:, 1] - (-0.42)
            dz = pos[:, 2]
            dm = (pos[:, 0] > 0.032) & (pos[:, 0] < 0.335) & (np.hypot(dy, dz) < 0.116)
            ang = drum_u * (math.pi / 3.0)
            ca, sa = math.cos(ang), math.sin(ang)
            p[dm, 1] = -0.42 + (ca * dy[dm] - sa * dz[dm])
            p[dm, 2] = sa * dy[dm] + ca * dz[dm]
            ny_m, nz_m = n[dm, 1].copy(), n[dm, 2].copy()
            n[dm, 1] = ca * ny_m - sa * nz_m
            n[dm, 2] = sa * ny_m + ca * nz_m
        return rigid_recoil(p, n, (0.02, -0.46, 0.0), kb, pu)

    sb.export_smd2_animated(obj, out_dir / "grenadelauncher.mdl", 768, shader, frame_count=8, deform_fn=deform_gl)

    # 7. Held Rocket Launcher (`rocketlauncher.mdl`, 7 frames — heavy ignition blast & hydraulic tube recoil)
    bm, ml = new_bm()
    populate_rocketlauncher(bm, ml, include_stock=False, include_flash=True)
    obj = finish_obj(bm, "HeldRocketLauncher", target_tris=5800)
    rl_recoil = [
        (0.00, 0.00),
        (0.14, 0.09),
        (0.24, 0.16),
        (0.21, 0.14),
        (0.14, 0.09),
        (0.06, 0.04),
        (0.00, 0.00),
    ]

    def deform_rl(f: int, pos: np.ndarray, nrm: np.ndarray):
        kb, pu = rl_recoil[min(f, 6)]
        p = pos.copy()
        if f == 1:
            p = expand_flash_region(p, (1.384, -0.45, 0.052), 1.0, 0.52)
        return rigid_recoil(p, nrm, (0.10, -0.48, 0.052), kb, pu)

    sb.export_smd2_animated(obj, out_dir / "rocketlauncher.mdl", 768, shader, frame_count=7, deform_fn=deform_rl)

    # 8. Held Thunderbolt (`thunderbolt.mdl`, 5 frames — claw oscillation & spinning plasmaemitter)
    bm, ml = new_bm()
    populate_thunderbolt(bm, ml, include_stock=False)
    obj = finish_obj(bm, "HeldThunderbolt", target_tris=5600)

    def deform_tb(f: int, pos: np.ndarray, nrm: np.ndarray):
        if f == 0:
            return pos.copy(), nrm.copy()
        p = pos.copy()
        n = nrm.copy()
        # Spin & pulse the 3 front tungsten claw electrodes (`X > 0.75`) around `(Y=-0.38, Z=0.040)`
        dy = pos[:, 1] - (-0.38)
        dz = pos[:, 2] - 0.040
        cm = pos[:, 0] > 0.75
        ang = f * (math.tau / 4.0) * 0.35
        spread = 1.0 + 0.14 * (1.0 if (f % 2 == 1) else -0.6)
        ca, sa = math.cos(ang), math.sin(ang)
        ry = (ca * dy[cm] - sa * dz[cm]) * spread
        rz = (sa * dy[cm] + ca * dz[cm]) * spread
        p[cm, 1] = -0.38 + ry
        p[cm, 2] = 0.040 + rz
        ny_m, nz_m = n[cm, 1].copy(), n[cm, 2].copy()
        n[cm, 1] = ca * ny_m - sa * nz_m
        n[cm, 2] = sa * ny_m + ca * nz_m
        return rigid_recoil(p, n, (0.05, -0.40, 0.040), 0.018 if (f % 2 == 1) else 0.006, 0.010)

    sb.export_smd2_animated(obj, out_dir / "thunderbolt.mdl", 768, shader, frame_count=5, deform_fn=deform_tb)

    # --- 7 Floating Ground Weapon Pickups (centered around X=0, Z=0, hovering at Y ~ 0.94m!) ---
    def export_ground_pickup(filename: str, build_fn, scale: float = 1.08) -> None:
        gbm, gml = new_bm()
        build_fn(gbm, gml)
        gobj = finish_obj(gbm, "Ground_" + filename, target_tris=3800)

        def center_at_hover(pos: np.ndarray, nrm: np.ndarray):
            lo = pos.min(axis=0)
            hi = pos.max(axis=0)
            mid = 0.5 * (lo + hi)
            centered = (pos - mid[None, :]) * scale
            centered[:, 1] += 0.94
            return centered, nrm

        sb.export_smd2_animated(gobj, out_dir / filename, 512, shader, frame_count=1, coord_fn=center_at_hover)

    export_ground_pickup("g_shot1.mdl", lambda b, m: populate_shotgun(b, m, include_stock=True, include_flash=False), 1.08)
    export_ground_pickup("g_shot.mdl", lambda b, m: populate_supershotgun(b, m, include_stock=True, include_flash=False), 1.15)
    export_ground_pickup("g_nail.mdl", lambda b, m: populate_nailgun(b, m, include_stock=True, include_flash=False), 0.92)
    export_ground_pickup("g_nail2.mdl", lambda b, m: populate_supernailgun(b, m, include_stock=True, include_flash=False), 0.88)
    export_ground_pickup("g_rock.mdl", lambda b, m: populate_grenadelauncher(b, m, include_stock=True, include_flash=False), 0.96)
    export_ground_pickup("g_rock2.mdl", lambda b, m: populate_rocketlauncher(b, m, include_stock=True, include_flash=False), 0.82)
    export_ground_pickup("g_light.mdl", lambda b, m: populate_thunderbolt(b, m, include_stock=True), 0.96)


# ---------------------------------------------------------------------------
# Pickups, Relics, Keys & Ordnance (`armor`, `backpack`, `invulner`, `m_s_key`, `m_g_key`, `grenade`, `missile`, `v_spike`, `zom_gib`)
# ---------------------------------------------------------------------------
def build_items_and_ordnance(out_dir: pathlib.Path) -> None:
    shader = make_arsenal_shader()
    silver_shader = make_arsenal_shader(silver_mode=True)

    # 1. Tactical Composite Armour Cuirass (`armor.mdl`: Y in [0.32, 1.11], Z in [-0.50, 0.50], X in [-0.28, 0.32])
    bm, ml = new_bm()
    # Core ribbed ballistic torso vest + armored gorget neck-collar
    add_ellipsoid(bm, ml, (0.0, 0.69, 0.0), (0.20, 0.32, 0.30), MAT_BLACK_POLY, segments=22, rings=16)
    add_cylinder(bm, ml, (0.0, 0.95, 0.0), (0.0, 1.05, 0.0), 0.18, 0.15, MAT_GUNMETAL, sides=20)
    # Sloped reactive pectoral & dorsal plates + sleek angled layered spaulders (no round spheres!)
    for s in (-1.0, 1.0):
        add_beveled_box(bm, ml, (0.15, 0.81, s * 0.135), (0.13, 0.21, 0.22), MAT_OLIVE, bevel=0.018, rot_euler=(0.0, -s * 0.24, -0.14))
        add_beveled_box(bm, ml, (-0.14, 0.79, s * 0.13), (0.11, 0.23, 0.21), MAT_OLIVE, bevel=0.018, rot_euler=(0.0, s * 0.20, 0.10))
        # Tiered angular combat pauldrons sloped naturally over shoulders
        add_beveled_box(bm, ml, (0.01, 0.94, s * 0.33), (0.24, 0.075, 0.20), MAT_OLIVE, bevel=0.016, rot_euler=(s * 0.52, 0.0, 0.0))
        add_beveled_box(bm, ml, (0.01, 0.87, s * 0.39), (0.21, 0.060, 0.16), MAT_GUNMETAL, bevel=0.012, rot_euler=(s * 0.68, 0.0, 0.0))
        # Side tactical cummerbund & ammo mag pouches
        add_beveled_box(bm, ml, (0.03, 0.50, s * 0.28), (0.22, 0.13, 0.075), MAT_GUNMETAL, bevel=0.010)
        add_beveled_box(bm, ml, (0.14, 0.49, s * 0.23), (0.07, 0.12, 0.065), MAT_BRASS, bevel=0.008)
    # Central sternum plate + glowing amber reactor core + articulated abdominal & dorsal spine lames
    add_beveled_box(bm, ml, (0.20, 0.78, 0.0), (0.09, 0.23, 0.15), MAT_GUNMETAL, bevel=0.014)
    add_cylinder(bm, ml, (0.22, 0.81, 0.0), (0.262, 0.81, 0.0), 0.046, 0.040, MAT_BRASS, sides=16)
    add_ellipsoid(bm, ml, (0.262, 0.81, 0.0), (0.016, 0.030, 0.030), MAT_GLOW_AMBER, segments=14, rings=10)
    for k in range(3):
        add_beveled_box(bm, ml, (0.17 - k * 0.01, 0.58 - k * 0.072, 0.0), (0.09, 0.058, 0.33 - k * 0.03), MAT_OLIVE, bevel=0.010)
    for k in range(5):
        add_beveled_box(bm, ml, (-0.19, 0.92 - k * 0.092, 0.0), (0.065, 0.068, 0.12), MAT_CHROME, bevel=0.008)
    obj = finish_obj(bm, "ArmorCuirass", target_tris=4200)
    sb.export_smd2_animated(obj, out_dir / "armor.mdl", 512, shader, frame_count=1)

    # 2. Military Ordnance Field Backpack (`backpack.mdl`: Y in [0.01, 0.78], Z in [-0.30, 0.30], X in [-0.22, 0.20])
    bm, ml = new_bm()
    add_beveled_box(bm, ml, (-0.01, 0.38, 0.0), (0.28, 0.56, 0.44), MAT_OLIVE, bevel=0.042)
    add_beveled_box(bm, ml, (-0.01, 0.65, 0.0), (0.31, 0.15, 0.47), MAT_WOOD_LEATHER, bevel=0.032)
    # Twin side ammo canisters + front utility pouch + brass buckles + spare shells & glowing beacon
    for s in (-1.0, 1.0):
        add_cylinder(bm, ml, (0.0, 0.14, s * 0.255), (0.0, 0.56, s * 0.255), 0.072, 0.068, MAT_GUNMETAL, sides=16)
        add_cylinder(bm, ml, (0.0, 0.56, s * 0.255), (0.0, 0.59, s * 0.255), 0.076, 0.064, MAT_BRASS, sides=16)
        add_beveled_box(bm, ml, (0.02, 0.42, s * 0.14), (0.32, 0.54, 0.048), MAT_WOOD_LEATHER, bevel=0.008)
        add_beveled_box(bm, ml, (0.175, 0.46, s * 0.14), (0.024, 0.052, 0.060), MAT_BRASS, bevel=0.004)
    add_beveled_box(bm, ml, (0.14, 0.24, 0.0), (0.10, 0.24, 0.30), MAT_OLIVE, bevel=0.022)
    for k in range(4):
        bz = -0.09 + k * 0.06
        add_cylinder(bm, ml, (0.185, 0.36, bz), (0.185, 0.45, bz), 0.018, 0.018, MAT_CRIMSON if False else MAT_BRASS, sides=10)
    add_ellipsoid(bm, ml, (0.155, 0.65, 0.0), (0.018, 0.024, 0.055), MAT_GLOW_CYAN, segments=12, rings=8)
    obj = finish_obj(bm, "Backpack", target_tris=3600)
    sb.export_smd2_animated(obj, out_dir / "backpack.mdl", 512, shader, frame_count=1)

    # 3. Eldritch Pentagrammatic Ward Relic (`invulner.mdl`: Y in [0.18, 1.60], Z in [-0.47, 0.47], X in [-0.08, 0.08])
    bm, ml = new_bm()
    cy = 0.89
    ring_r = 0.42
    # Forged obsidian-gold outer halo ring (`24` segments around X axis)
    for k in range(24):
        a0 = (k / 24.0) * math.tau
        a1 = ((k + 1) / 24.0) * math.tau
        p0 = (0.0, cy + math.sin(a0) * ring_r, math.cos(a0) * ring_r)
        p1 = (0.0, cy + math.sin(a1) * ring_r, math.cos(a1) * ring_r)
        add_cylinder(bm, ml, p0, p1, 0.036, 0.036, MAT_GOLD, sides=12, cap_a=False, cap_b=False)
    # 5 interlocking blazing pentagram bars + outer demonic horns reaching `Y = 1.60`!
    star_pts = []
    for k in range(5):
        ang = -math.pi * 0.5 + k * (math.tau / 5.0)
        star_pts.append((0.0, cy - math.sin(ang) * (ring_r * 0.96), math.cos(ang) * (ring_r * 0.96)))
    for k in range(5):
        pa = star_pts[k]
        pb = star_pts[(k + 2) % 5]
        add_cylinder(bm, ml, pa, pb, 0.024, 0.024, MAT_GUNMETAL, sides=10)
        add_cylinder(bm, ml, (pa[0] + 0.022, pa[1], pa[2]), (pb[0] + 0.022, pb[1], pb[2]), 0.009, 0.009, MAT_GLOW_CRIMSON, sides=8)
        add_cylinder(bm, ml, (pa[0] - 0.022, pa[1], pa[2]), (pb[0] - 0.022, pb[1], pb[2]), 0.009, 0.009, MAT_GLOW_CRIMSON, sides=8)
    for s in (-1.0, 1.0):
        add_cylinder(bm, ml, (0.0, cy + 0.30, s * 0.28), (0.0, cy + 0.54, s * 0.38), 0.048, 0.026, MAT_GOLD, sides=12)
        add_cylinder(bm, ml, (0.0, cy + 0.54, s * 0.38), (0.0, 1.60, s * 0.22), 0.026, 0.004, MAT_CHROME, sides=10)
    # Central horned skull/aegis medallion & blazing crimson heart
    add_ellipsoid(bm, ml, (0.0, cy, 0.0), (0.072, 0.14, 0.12), MAT_GOLD, segments=16, rings=12)
    add_ellipsoid(bm, ml, (0.0, cy, 0.0), (0.082, 0.068, 0.068), MAT_GLOW_CRIMSON, segments=14, rings=10)
    add_cylinder(bm, ml, (0.0, cy - ring_r, 0.0), (0.0, 0.18, 0.0), 0.044, 0.005, MAT_GOLD, sides=10)
    obj = finish_obj(bm, "WardRelic", target_tris=4000)
    sb.export_smd2_animated(obj, out_dir / "invulner.mdl", 512, shader, frame_count=1)

    # 4 & 5. Silver Foundry Key (`m_s_key.mdl`) & Gold Temple Key (`m_g_key.mdl`): Y in [-0.06, 0.84], Z in [-0.23, 0.23]
    for fname, body_mat, gem_mat, key_shader in (
        ("m_s_key.mdl", MAT_CHROME, MAT_GLOW_CYAN, silver_shader),
        ("m_g_key.mdl", MAT_GOLD, MAT_GLOW_AMBER, shader),
    ):
        bm, ml = new_bm()
        # Ornate Gothic bow ring at top (`Y = 0.64, radius = 0.19`)
        bow_y, bow_r = 0.64, 0.185
        for k in range(20):
            a0 = (k / 20.0) * math.tau
            a1 = ((k + 1) / 20.0) * math.tau
            add_cylinder(
                bm, ml,
                (0.0, bow_y + math.sin(a0) * bow_r, math.cos(a0) * bow_r),
                (0.0, bow_y + math.sin(a1) * bow_r, math.cos(a1) * bow_r),
                0.028, 0.028, body_mat, sides=10, cap_a=False, cap_b=False,
            )
        # Crown trefoil & glowing runic core gem inside bow
        for s in (-1.0, 0.0, 1.0):
            add_ellipsoid(bm, ml, (0.0, bow_y + (0.20 if s == 0 else 0.04), s * 0.20), (0.032, 0.038, 0.038), body_mat, segments=12, rings=8)
        add_beveled_box(bm, ml, (0.0, bow_y, 0.0), (0.048, 0.26, 0.052), body_mat, bevel=0.008)
        add_beveled_box(bm, ml, (0.0, bow_y, 0.0), (0.048, 0.052, 0.26), body_mat, bevel=0.008)
        add_ellipsoid(bm, ml, (0.0, bow_y, 0.0), (0.038, 0.052, 0.052), gem_mat, segments=14, rings=10)
        # Fluted key shaft (`Y = 0.45 -> -0.05`) + decorative collars + precision bit teeth
        add_cylinder(bm, ml, (0.0, -0.05, 0.0), (0.0, 0.46, 0.0), 0.028, 0.032, body_mat, sides=16, rings=3)
        for yc in (0.43, 0.36, -0.03):
            add_cylinder(bm, ml, (0.0, yc - 0.016, 0.0), (0.0, yc + 0.016, 0.0), 0.048, 0.048, body_mat, sides=16)
        # Key ward bit teeth jutting to `+Z`
        add_beveled_box(bm, ml, (0.0, 0.075, 0.095), (0.030, 0.17, 0.15), body_mat, bevel=0.006)
        for ky, kz in ((0.075, 0.15), (0.125, 0.10), (0.025, 0.11)):
            add_beveled_box(bm, ml, (0.0, ky, kz), (0.034, 0.022, 0.045), MAT_GUNMETAL, bevel=0.003)
        obj = finish_obj(bm, "Key_" + fname, target_tris=3200)
        sb.export_smd2_animated(obj, out_dir / fname, 512, key_shader, frame_count=1)

    # 6. 40mm High-Explosive Fragmentation Grenade (`grenade.mdl`: X in [-0.17, 0.30], radius ~ 0.105)
    bm, ml = new_bm()
    add_cylinder(bm, ml, (-0.12, 0.0, 0.0), (0.16, 0.0, 0.0), 0.088, 0.092, MAT_OLIVE, sides=20, rings=8, corrugate=0.11)
    add_ellipsoid(bm, ml, (0.17, 0.0, 0.0), (0.125, 0.090, 0.090), MAT_BRASS, segments=20, rings=12)
    add_cylinder(bm, ml, (0.14, 0.0, 0.0), (0.165, 0.0, 0.0), 0.096, 0.095, MAT_GLOW_CRIMSON, sides=20)
    add_cylinder(bm, ml, (-0.17, 0.0, 0.0), (-0.11, 0.0, 0.0), 0.068, 0.086, MAT_GUNMETAL, sides=18)
    for k in range(4):
        ang = (k / 4.0) * math.tau + 0.4
        add_beveled_box(
            bm, ml,
            (-0.12, math.sin(ang) * 0.085, math.cos(ang) * 0.085),
            (0.11, 0.014, 0.048), MAT_GUNMETAL, bevel=0.002,
            rot_euler=(ang + math.pi * 0.5, 0.0, 0.0),
        )
    obj = finish_obj(bm, "Grenade", target_tris=2000)
    sb.export_smd2_animated(obj, out_dir / "grenade.mdl", 512, shader, frame_count=1)

    # 7. Finned Armor-Piercing Rocket (`missile.mdl`: X in [-0.39, 0.25], radius ~ 0.095)
    bm, ml = new_bm()
    add_cylinder(bm, ml, (-0.31, 0.0, 0.0), (0.09, 0.0, 0.0), 0.056, 0.058, MAT_OLIVE, sides=20, rings=3)
    add_cylinder(bm, ml, (-0.04, 0.0, 0.0), (0.01, 0.0, 0.0), 0.061, 0.061, MAT_BRASS, sides=20)
    # Ogive copper warhead nosecone (`+X` forward)
    add_cylinder(bm, ml, (0.09, 0.0, 0.0), (0.21, 0.0, 0.0), 0.058, 0.024, MAT_BRASS, sides=20)
    add_cylinder(bm, ml, (0.21, 0.0, 0.0), (0.254, 0.0, 0.0), 0.024, 0.004, MAT_CHROME, sides=16)
    # 4 Swept stabilizer tail fins & blazing rocket exhaust nozzle (`-X`)
    for k in range(4):
        ang = (k / 4.0) * math.tau
        ry, rz = math.sin(ang), math.cos(ang)
        add_beveled_box(
            bm, ml,
            (-0.27, ry * 0.074, rz * 0.074),
            (0.14, 0.010, 0.068), MAT_GUNMETAL, bevel=0.002,
            rot_euler=(ang + math.pi * 0.5, 0.0, 0.0),
        )
    add_cylinder(bm, ml, (-0.36, 0.0, 0.0), (-0.31, 0.0, 0.0), 0.046, 0.054, MAT_GUNMETAL, sides=18)
    add_ellipsoid(bm, ml, (-0.36, 0.0, 0.0), (0.042, 0.036, 0.036), MAT_GLOW_AMBER, segments=14, rings=10)
    obj = finish_obj(bm, "Missile", target_tris=2000)
    sb.export_smd2_animated(obj, out_dir / "missile.mdl", 512, shader, frame_count=1)

    # 8. Shalrath Biomechanical Homing Spore-Pod (`v_spike.mdl`: radius ~ 0.16)
    bm, ml = new_bm()
    add_ellipsoid(bm, ml, (0.0, 0.0, 0.0), (0.095, 0.095, 0.095), MAT_FLESH_GORE, segments=18, rings=14)
    add_ellipsoid(bm, ml, (0.0, 0.0, 0.0), (0.074, 0.104, 0.074), MAT_GLOW_VIOLET, segments=14, rings=10)
    add_ellipsoid(bm, ml, (0.0, 0.0, 0.0), (0.104, 0.072, 0.072), MAT_GLOW_VIOLET, segments=14, rings=10)
    golden = math.pi * (3.0 - math.sqrt(5.0))
    for k in range(14):
        y = 1.0 - (k / 13.0) * 2.0
        r = math.sqrt(max(0.0, 1.0 - y * y))
        phi = k * golden
        d = Vector((math.cos(phi) * r, y, math.sin(phi) * r)).normalized()
        add_cylinder(bm, ml, tuple(d * 0.068), tuple(d * 0.185), 0.026, 0.003, MAT_CHROME, sides=8)
    obj = finish_obj(bm, "VSpike", target_tris=1800)
    sb.export_smd2_animated(obj, out_dir / "v_spike.mdl", 512, shader, frame_count=1)

    # 9. Zombie Visceral Flesh & Bone Projectile (`zom_gib.mdl`: radius ~ 0.10)
    sb.reset_scene()
    mb, mb_obj = sb.new_metaball("ZomGibMeta", resolution=0.012)
    sb.add_meta_ellipsoid(mb, (0.0, 0.0, 0.0), (0.075, 0.062, 0.058), stiffness=2.0)
    sb.add_meta_ellipsoid(mb, (0.042, 0.018, -0.022), (0.048, 0.042, 0.038), stiffness=2.1)
    sb.add_meta_capsule(mb, (-0.06, -0.02, 0.01), (0.05, 0.03, 0.02), 0.038, stiffness=2.0)
    gib_obj = sb.remesh_metaball(
        mb, mb_obj,
        voxel_size=0.008,
        target_faces=900,
        sculpt_fn=lambda c, _n: (0.005 * (sb.ridged3_np(c[:, 0] * 28.0, c[:, 1] * 28.0, c[:, 2] * 28.0) - 0.35)).astype(np.float32),
    )
    bm = bmesh.new()
    bm.from_mesh(gib_obj.data)
    ml = bm.faces.layers.int.new("mat_id")
    for f in bm.faces:
        f[ml] = MAT_FLESH_GORE
    # Splintered white bone shard jutting out of the torn muscle mass
    add_cylinder(bm, ml, (-0.02, 0.0, 0.0), (0.105, 0.032, -0.015), 0.020, 0.005, MAT_CHROME, sides=8)
    bmesh.ops.triangulate(bm, faces=bm.faces[:])
    bm.to_mesh(gib_obj.data)
    bm.free()
    gib_obj.data.update()
    sb.export_smd2_animated(gib_obj, out_dir / "zom_gib.mdl", 512, silver_shader, frame_count=1)


def build_pickups_props_and_exhibits(out_dir: pathlib.Path) -> None:
    """Build all 14 formerly primitive pickups, ammo crates, keycards, plasma bolts, barrels/crates, and exhibits."""
    shader = make_arsenal_shader(silver_mode=False)

    # 1. Trauma Medkit Case (`item_health.mdl`, ~0.60 x 0.45 x 0.34 m on Y = 0)
    bm, ml = new_bm()
    add_beveled_box(bm, ml, (0.0, 0.185, 0.0), (0.58, 0.33, 0.29), MAT_WHITE_ENAMEL, bevel=0.026, bevel_segments=3)
    add_beveled_box(bm, ml, (0.0, 0.175, 0.0), (0.60, 0.075, 0.31), MAT_GUNMETAL, bevel=0.010)
    for sx in (-0.25, 0.25):
        add_beveled_box(bm, ml, (sx, 0.19, 0.0), (0.075, 0.355, 0.325), MAT_GUNMETAL, bevel=0.014, bevel_segments=2)
        add_beveled_box(bm, ml, (sx, 0.372, 0.0), (0.056, 0.016, 0.25), MAT_GLOW_CYAN, bevel=0.004)
        for sz in (-0.145, 0.145):
            add_cylinder(bm, ml, (sx, 0.08, sz), (sx, 0.29, sz), 0.018, 0.018, MAT_BLACK_POLY, sides=12)
    # Contoured ergonomic carry handle + heavy clasps
    sb.sweep_tube(
        bm, ml,
        [(-0.12, 0.35, 0.0), (-0.11, 0.43, 0.0), (0.0, 0.445, 0.0), (0.11, 0.43, 0.0), (0.12, 0.35, 0.0)],
        0.022, 0.022, MAT_BLACK_POLY, steps=12, sides=12,
    )
    for sx in (-0.15, 0.15):
        for side in (-1.0, 1.0):
            add_beveled_box(bm, ml, (sx, 0.175, side * 0.155), (0.048, 0.095, 0.022), MAT_CHROME, bevel=0.005)
    # Recessed ECG vitals monitor & glowing cyan heartbeat trace on both faces
    for side in (-1.0, 1.0):
        zf = side * 0.150
        add_beveled_box(bm, ml, (0.0, 0.19, zf), (0.38, 0.195, 0.022), MAT_BLACK_POLY, bevel=0.008)
        pts = [
            (-0.155, 0.18, zf + side * 0.012), (-0.085, 0.18, zf + side * 0.012),
            (-0.055, 0.215, zf + side * 0.012), (-0.025, 0.135, zf + side * 0.012),
            (0.012, 0.255, zf + side * 0.012), (0.048, 0.145, zf + side * 0.012),
            (0.082, 0.18, zf + side * 0.012), (0.155, 0.18, zf + side * 0.012),
        ]
        sb.sweep_tube(bm, ml, pts, 0.010, 0.010, MAT_GLOW_CYAN, steps=16, sides=8)
    obj = finish_obj(bm, "ItemHealth", target_tris=2400)
    sb.export_smd2_animated(obj, out_dir / "item_health.mdl", 512, shader, frame_count=1)

    # 2. Shotgun Shells Tactical Case (`ammo_shells.mdl`, on Y = 0)
    bm, ml = new_bm()
    add_beveled_box(bm, ml, (0.0, 0.11, 0.0), (0.44, 0.22, 0.31), MAT_OLIVE, bevel=0.018, bevel_segments=2)
    add_beveled_box(bm, ml, (0.0, 0.11, 0.0), (0.452, 0.052, 0.32), MAT_GOLD, bevel=0.006)
    add_beveled_box(bm, ml, (0.0, 0.215, 0.0), (0.40, 0.03, 0.27), MAT_BLACK_POLY, bevel=0.006)
    # Tilted open armoured lid at back (-Z)
    add_beveled_box(bm, ml, (0.0, 0.31, -0.155), (0.44, 0.21, 0.036), MAT_OLIVE, bevel=0.010, rot_euler=(-0.38, 0.0, 0.0))
    # 8 brass-rimmed 12-gauge crimson shells in 2x4 rack
    for row, rz in enumerate((-0.058, 0.058)):
        for col in range(4):
            rx = -0.126 + col * 0.084
            h_top = 0.335 if (row + col) % 3 != 0 else 0.305
            add_cylinder(bm, ml, (rx, 0.21, rz), (rx, 0.248, rz), 0.028, 0.028, MAT_BRASS, sides=16)
            add_cylinder(bm, ml, (rx, 0.205, rz), (rx, 0.214, rz), 0.031, 0.031, MAT_BRASS, sides=16)
            add_cylinder(bm, ml, (rx, 0.248, rz), (rx, h_top, rz), 0.0265, 0.026, MAT_CRIMSON_PAINT, sides=16, rings=3, corrugate=0.03)
            add_cylinder(bm, ml, (rx, h_top, rz), (rx, h_top + 0.005, rz), 0.024, 0.019, MAT_BLACK_POLY, sides=14)
    obj = finish_obj(bm, "AmmoShells", target_tris=2400)
    sb.export_smd2_animated(obj, out_dir / "ammo_shells.mdl", 512, shader, frame_count=1)

    # 3. Perforator Nailgun Flechette Crate (`ammo_nails.mdl`, on Y = 0)
    bm, ml = new_bm()
    add_beveled_box(bm, ml, (0.0, 0.125, 0.0), (0.44, 0.25, 0.31), MAT_GUNMETAL, bevel=0.018, bevel_segments=2)
    for sx in (-0.15, 0.0, 0.15):
        add_beveled_box(bm, ml, (sx, 0.125, 0.0), (0.036, 0.262, 0.324), MAT_BLACK_POLY, bevel=0.006)
    for side in (-1.0, 1.0):
        add_beveled_box(bm, ml, (0.0, 0.13, side * 0.158), (0.34, 0.032, 0.012), MAT_GLOW_CYAN, bevel=0.003)
    # Twin feed guide rails + 10 gleaming steel flechette spikes standing in feed belt
    add_beveled_box(bm, ml, (0.0, 0.255, 0.0), (0.38, 0.032, 0.18), MAT_BLACK_POLY, bevel=0.006)
    for row, rz in enumerate((-0.045, 0.045)):
        for col in range(5):
            nx = -0.136 + col * 0.068
            add_cylinder(bm, ml, (nx, 0.255, rz), (nx, 0.345, rz), 0.013, 0.012, MAT_CHROME, sides=12)
            add_cylinder(bm, ml, (nx, 0.345, rz), (nx, 0.395, rz), 0.012, 0.0015, MAT_CHROME, sides=12)
            add_cylinder(bm, ml, (nx, 0.268, rz), (nx, 0.285, rz), 0.016, 0.016, MAT_BRASS, sides=12)
    obj = finish_obj(bm, "AmmoNails", target_tris=2400)
    sb.export_smd2_animated(obj, out_dir / "ammo_nails.mdl", 512, shader, frame_count=1)

    # 4. Ordnance Rocket Warhead Rack (`ammo_rockets.mdl`, on Y = 0)
    bm, ml = new_bm()
    add_beveled_box(bm, ml, (0.0, 0.095, 0.0), (0.46, 0.19, 0.32), MAT_OLIVE, bevel=0.016)
    add_beveled_box(bm, ml, (0.0, 0.10, 0.0), (0.472, 0.046, 0.332), MAT_CRIMSON_PAINT, bevel=0.005)
    for sx in (-0.19, 0.19):
        add_beveled_box(bm, ml, (sx, 0.15, 0.0), (0.036, 0.28, 0.336), MAT_GUNMETAL, bevel=0.007)
    # 3 vertical finned warhead rockets clamped in the ordnance carrier
    for col, rx in enumerate((-0.135, 0.0, 0.135)):
        add_cylinder(bm, ml, (rx, 0.18, 0.0), (rx, 0.33, 0.0), 0.042, 0.043, MAT_OLIVE, sides=18)
        add_cylinder(bm, ml, (rx, 0.28, 0.0), (rx, 0.31, 0.0), 0.045, 0.045, MAT_CRIMSON_PAINT, sides=18)
        add_cylinder(bm, ml, (rx, 0.33, 0.0), (rx, 0.405, 0.0), 0.043, 0.018, MAT_BRASS, sides=18)
        add_cylinder(bm, ml, (rx, 0.405, 0.0), (rx, 0.435, 0.0), 0.018, 0.003, MAT_CHROME, sides=14)
        for f_i in range(4):
            ang = (f_i / 4.0) * math.tau + 0.4
            add_beveled_box(
                bm, ml,
                (rx + math.cos(ang) * 0.044, 0.215, math.sin(ang) * 0.044),
                (0.042, 0.065, 0.007), MAT_GUNMETAL, bevel=0.002, rot_euler=(0.0, -ang, 0.0),
            )
    obj = finish_obj(bm, "AmmoRockets", target_tris=2500)
    sb.export_smd2_animated(obj, out_dir / "ammo_rockets.mdl", 512, shader, frame_count=1)

    # 5. High-Voltage Arc / Plasma Battery Pack (`ammo_cells.mdl`, on Y = 0)
    bm, ml = new_bm()
    add_beveled_box(bm, ml, (0.0, 0.115, 0.0), (0.44, 0.23, 0.31), MAT_GUNMETAL, bevel=0.018)
    for k in range(5):
        zf = -0.10 + k * 0.05
        add_beveled_box(bm, ml, (0.0, 0.115, zf), (0.456, 0.17, 0.016), MAT_BLACK_POLY, bevel=0.003)
    # Twin glowing cyan arc-capacitor cores with brass busbars & protective cages
    for sx in (-0.105, 0.105):
        add_cylinder(bm, ml, (sx, 0.22, 0.0), (sx, 0.365, 0.0), 0.056, 0.056, MAT_GLOW_CYAN, sides=20)
        add_cylinder(bm, ml, (sx, 0.215, 0.0), (sx, 0.245, 0.0), 0.066, 0.066, MAT_BRASS, sides=20)
        add_cylinder(bm, ml, (sx, 0.355, 0.0), (sx, 0.388, 0.0), 0.064, 0.052, MAT_GUNMETAL, sides=20)
        add_cylinder(bm, ml, (sx, 0.388, 0.0), (sx, 0.412, 0.0), 0.022, 0.018, MAT_BRASS, sides=14)
        for ang_i in range(3):
            a = ang_i * math.tau / 3.0
            add_cylinder(
                bm, ml,
                (sx + math.cos(a) * 0.063, 0.24, math.sin(a) * 0.063),
                (sx + math.cos(a) * 0.063, 0.36, math.sin(a) * 0.063),
                0.006, 0.006, MAT_CHROME, sides=8,
            )
    sb.sweep_tube(bm, ml, [(-0.105, 0.405, 0.0), (0.0, 0.425, 0.0), (0.105, 0.405, 0.0)], 0.011, 0.011, MAT_BRASS, steps=8, sides=10)
    obj = finish_obj(bm, "AmmoCells", target_tris=2500)
    sb.export_smd2_animated(obj, out_dir / "ammo_cells.mdl", 512, shader, frame_count=1)

    # 6. Hovering Security Clearance Keycard (`item_keycard.mdl`, centred at Y = 0.56 m)
    bm, ml = new_bm()
    add_beveled_box(bm, ml, (0.0, 0.56, 0.0), (0.58, 0.37, 0.044), MAT_GLOW_AMBER, bevel=0.016, bevel_segments=3)
    add_beveled_box(bm, ml, (0.0, 0.555, 0.0), (0.535, 0.325, 0.052), MAT_GUNMETAL, bevel=0.014, bevel_segments=2)
    add_beveled_box(bm, ml, (-0.21, 0.68, 0.0), (0.09, 0.032, 0.058), MAT_BLACK_POLY, bevel=0.005)  # lanyard slot housing
    for side in (-1.0, 1.0):
        zf = side * 0.027
        add_beveled_box(bm, ml, (0.0, 0.655, zf), (0.49, 0.056, 0.009), MAT_GLOW_AMBER, bevel=0.003)
        add_beveled_box(bm, ml, (-0.145, 0.51, zf), (0.125, 0.098, 0.011), MAT_GOLD, bevel=0.004)
        for c_i in range(3):
            add_beveled_box(bm, ml, (-0.145, 0.48 + c_i * 0.03, zf + side * 0.004), (0.105, 0.008, 0.004), MAT_BRASS, bevel=0.001)
        for b_i in range(7):
            add_beveled_box(
                bm, ml,
                (0.01 + b_i * 0.033, 0.51, zf),
                (0.018 if b_i % 2 == 0 else 0.010, 0.082, 0.009),
                MAT_WHITE_ENAMEL, bevel=0.002,
            )
    obj = finish_obj(bm, "ItemKeycard", target_tris=2000)
    sb.export_smd2_animated(obj, out_dir / "item_keycard.mdl", 512, shader, frame_count=1)

    # 7. Enemy Plasma / Energy Bolt (`bolt_plasma.mdl`, along X in [-0.36..+0.36])
    bm, ml = new_bm()
    add_ellipsoid(bm, ml, (0.02, 0.0, 0.0), (0.34, 0.036, 0.036), MAT_GLOW_AMBER, segments=18, rings=12)
    add_cylinder(bm, ml, (-0.22, 0.0, 0.0), (0.12, 0.0, 0.0), 0.020, 0.026, MAT_BRASS, sides=14)
    for k in range(4):
        a = k * math.tau / 4.0
        add_beveled_box(
            bm, ml, (-0.20, math.sin(a) * 0.034, math.cos(a) * 0.034),
            (0.14, 0.006, 0.028), MAT_CHROME, bevel=0.0015, rot_euler=(a + math.pi * 0.5, 0.0, 0.0),
        )
    obj = finish_obj(bm, "BoltPlasma", target_tris=1200)
    sb.export_smd2_animated(obj, out_dir / "bolt_plasma.mdl", 512, shader, frame_count=1)

    # 8 & 9. Hazardous Fuel Barrel (`prop_fuel.mdl`) & Industrial Storage Drum (`prop_drum.mdl`)
    # Exact physics dimensions: base Y = 0, top Y = 1.15, radius = 0.42 (ribs 0.445)
    for fname, body_mat, band_mat in (
        ("prop_fuel.mdl", MAT_CRIMSON_PAINT, MAT_GOLD),
        ("prop_drum.mdl", MAT_OLIVE, MAT_GUNMETAL),
    ):
        bm, ml = new_bm()
        sb.add_lathe(
            bm, ml, (0.0, 0.0, 0.0), (0.0, 1.0, 0.0),
            [
                (0.00, 0.00), (0.00, 0.395), (0.025, 0.422), (0.115, 0.418),
                (0.140, 0.444), (0.165, 0.418), (0.36, 0.420), (0.55, 0.418),
                (0.575, 0.445), (0.60, 0.418), (0.78, 0.420), (0.985, 0.418),
                (1.010, 0.444), (1.035, 0.418), (1.125, 0.422), (1.150, 0.435),
                (1.152, 0.395), (1.132, 0.382), (1.132, 0.00),
            ],
            body_mat, sides=32,
        )
        # Rolled iron chime reinforcement bands & hazard belly band
        for ry in (0.022, 0.140, 0.575, 1.010, 1.138):
            add_cylinder(bm, ml, (0.0, ry - 0.018, 0.0), (0.0, ry + 0.018, 0.0), 0.446, 0.446, MAT_GUNMETAL, sides=32, cap_a=False, cap_b=False)
        add_cylinder(bm, ml, (0.0, 0.68, 0.0), (0.0, 0.86, 0.0), 0.423, 0.423, band_mat, sides=32, cap_a=False, cap_b=False)
        # Stamped top bung cap & breather plug
        add_cylinder(bm, ml, (0.21, 1.13, 0.08), (0.21, 1.168, 0.08), 0.052, 0.048, MAT_BRASS, sides=8)
        add_cylinder(bm, ml, (-0.18, 1.13, -0.10), (-0.18, 1.158, -0.10), 0.032, 0.030, MAT_CHROME, sides=8)
        obj = finish_obj(bm, fname[:-4], target_tris=2600)
        sb.export_smd2_animated(obj, out_dir / fname, 512, shader, frame_count=1)

    # 10. Reinforced 1x1x1 m Cargo Crate (`prop_crate.mdl`, [-0.5..+0.5] x [0..1] x [-0.5..+0.5])
    bm, ml = new_bm()
    add_beveled_box(bm, ml, (0.0, 0.50, 0.0), (0.93, 0.93, 0.93), MAT_WOOD_LEATHER, bevel=0.016)
    # Outer bolted gunmetal edge rails, corner gussets, and diagonal cross-braces on all 4 vertical faces
    for sx in (-0.455, 0.455):
        for sz in (-0.455, 0.455):
            add_beveled_box(bm, ml, (sx, 0.50, sz), (0.095, 1.00, 0.095), MAT_GUNMETAL, bevel=0.010)
            for sy in (0.055, 0.945):
                add_beveled_box(bm, ml, (sx, sy, sz), (0.115, 0.115, 0.115), MAT_CHROME, bevel=0.008)
    for sy in (0.048, 0.952):
        for s in (-0.455, 0.455):
            add_beveled_box(bm, ml, (0.0, sy, s), (0.98, 0.095, 0.095), MAT_GUNMETAL, bevel=0.008)
            add_beveled_box(bm, ml, (s, sy, 0.0), (0.095, 0.095, 0.98), MAT_GUNMETAL, bevel=0.008)
    for side in (-0.468, 0.468):
        add_beveled_box(bm, ml, (0.0, 0.50, side), (0.86, 0.075, 0.042), MAT_OLIVE, bevel=0.006, rot_euler=(0.0, 0.0, 0.785))
        add_beveled_box(bm, ml, (side, 0.50, 0.0), (0.042, 0.075, 0.86), MAT_OLIVE, bevel=0.006, rot_euler=(0.785, 0.0, 0.0))
    obj = finish_obj(bm, "PropCrate", target_tris=2400)
    sb.export_smd2_animated(obj, out_dir / "prop_crate.mdl", 512, shader, frame_count=1)

    # 11. Field Mission Supply Kiosk (`exhibit_shop.mdl`, ~1.25 x 1.85 x 0.86 m on Y = 0)
    bm, ml = new_bm()
    add_beveled_box(bm, ml, (0.0, 0.09, 0.0), (1.26, 0.18, 0.86), MAT_BLACK_POLY, bevel=0.022)
    add_beveled_box(bm, ml, (0.0, 0.88, 0.0), (1.04, 1.56, 0.68), MAT_GUNMETAL, bevel=0.032, bevel_segments=3)
    add_beveled_box(bm, ml, (0.0, 1.42, 0.0), (1.20, 0.84, 0.78), MAT_OLIVE, bevel=0.030, bevel_segments=3)
    add_beveled_box(bm, ml, (0.0, 1.86, 0.0), (1.14, 0.10, 0.84), MAT_GUNMETAL, bevel=0.018)
    for side in (-1.0, 1.0):
        zf = side * 0.395
        add_beveled_box(bm, ml, (0.0, 1.48, zf), (0.90, 0.50, 0.036), MAT_BLACK_POLY, bevel=0.010)
        add_beveled_box(bm, ml, (0.0, 1.48, zf + side * 0.012), (0.78, 0.39, 0.020), MAT_GLOW_CYAN, bevel=0.006)
        add_beveled_box(bm, ml, (0.0, 1.00, zf + side * 0.03), (1.04, 0.065, 0.22), MAT_GUNMETAL, bevel=0.010)
        add_beveled_box(bm, ml, (0.0, 1.035, zf + side * 0.06), (0.86, 0.022, 0.08), MAT_GLOW_AMBER, bevel=0.004)
        for v_i in range(5):
            add_beveled_box(bm, ml, (0.0, 0.30 + v_i * 0.095, side * 0.345), (0.74, 0.042, 0.028), MAT_BLACK_POLY, bevel=0.004)
    obj = finish_obj(bm, "ExhibitShop", target_tris=2600)
    sb.export_smd2_animated(obj, out_dir / "exhibit_shop.mdl", 512, shader, frame_count=1)

    # 12. Field Mission Turbine-Dynamo Generator (`exhibit_generator.mdl`, ~1.38 x 1.60 x 0.82 m on Y = 0)
    bm, ml = new_bm()
    add_beveled_box(bm, ml, (0.0, 0.13, 0.0), (1.38, 0.26, 0.80), MAT_GUNMETAL, bevel=0.022)
    add_cylinder(bm, ml, (-0.62, 0.74, 0.0), (0.62, 0.74, 0.0), 0.45, 0.45, MAT_GUNMETAL, sides=28)
    for i in range(-4, 5):
        xc = i * 0.135
        add_cylinder(
            bm, ml, (xc - 0.034, 0.74, 0.0), (xc + 0.034, 0.74, 0.0),
            0.488, 0.488, MAT_BRASS if i % 2 else MAT_GLOW_AMBER, sides=28,
        )
    for sx in (-0.45, 0.45):
        sb.add_lathe(
            bm, ml, (sx, 0.95, 0.0), (0.0, 1.0, 0.0),
            [
                (0.0, 0.13), (0.10, 0.14), (0.14, 0.09), (0.22, 0.135),
                (0.26, 0.085), (0.34, 0.13), (0.38, 0.085), (0.50, 0.11),
            ],
            MAT_BLACK_POLY, sides=20,
        )
        add_cylinder(bm, ml, (sx, 1.45, 0.0), (sx, 1.60, 0.0), 0.095, 0.075, MAT_GLOW_CYAN, sides=20)
    # Protective upper roll-cage frame
    for sz in (-0.36, 0.36):
        sb.sweep_tube(
            bm, ml,
            [(-0.64, 0.24, sz), (-0.62, 1.28, sz), (0.62, 1.28, sz), (0.64, 0.24, sz)],
            0.034, 0.034, MAT_GOLD, steps=16, sides=10,
        )
    obj = finish_obj(bm, "ExhibitGenerator", target_tris=2800)
    sb.export_smd2_animated(obj, out_dir / "exhibit_generator.mdl", 512, shader, frame_count=1)

    # 13. Field Mission Armoured Supply Container (`exhibit_container.mdl`, ~1.38 x 0.90 x 0.94 m on Y = 0)
    bm, ml = new_bm()
    add_beveled_box(bm, ml, (0.0, 0.38, 0.0), (1.28, 0.72, 0.84), MAT_OLIVE, bevel=0.028, bevel_segments=3)
    add_beveled_box(bm, ml, (0.0, 0.79, 0.0), (1.34, 0.18, 0.90), MAT_GUNMETAL, bevel=0.026, bevel_segments=3)
    for sx in (-0.52, 0.0, 0.52):
        add_beveled_box(bm, ml, (sx, 0.45, 0.0), (0.11, 0.88, 0.92), MAT_GUNMETAL, bevel=0.014)
    for side in (-1.0, 1.0):
        add_beveled_box(bm, ml, (0.0, 0.70, side * 0.46), (0.58, 0.075, 0.036), MAT_GLOW_CYAN, bevel=0.006)
        for sx in (-0.32, 0.32):
            add_beveled_box(bm, ml, (sx, 0.66, side * 0.455), (0.08, 0.17, 0.042), MAT_CHROME, bevel=0.006)
    obj = finish_obj(bm, "ExhibitContainer", target_tris=2400)
    sb.export_smd2_animated(obj, out_dir / "exhibit_container.mdl", 512, shader, frame_count=1)

    # 14. Field Mission Beacon Column (`exhibit_column.mdl`, r ~ 0.31, h = 1.0 m on Y = 0)
    bm, ml = new_bm()
    add_cylinder(bm, ml, (0.0, 0.0, 0.0), (0.0, 1.0, 0.0), 0.26, 0.24, MAT_GUNMETAL, sides=24)
    for i in range(6):
        y0 = 0.04 + 0.155 * i
        add_cylinder(
            bm, ml, (0.0, y0, 0.0), (0.0, y0 + 0.072, 0.0),
            0.305, 0.305, MAT_GLOW_CRIMSON if i % 2 else MAT_GLOW_AMBER, sides=24,
        )
    for k in range(4):
        a = k * math.tau / 4.0
        add_beveled_box(
            bm, ml, (math.cos(a) * 0.295, 0.50, math.sin(a) * 0.295),
            (0.045, 0.98, 0.045), MAT_BLACK_POLY, bevel=0.006, rot_euler=(0.0, -a, 0.0),
        )
    obj = finish_obj(bm, "ExhibitColumn", target_tris=2200)
    sb.export_smd2_animated(obj, out_dir / "exhibit_column.mdl", 512, shader, frame_count=1)


def main() -> None:
    argv = sys.argv[sys.argv.index("--") + 1 :] if "--" in sys.argv else []
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=pathlib.Path)
    parser.add_argument("--only-pickups", action="store_true", help="Only build the 14 pickup, prop, and exhibit models")
    args = parser.parse_args(argv)
    if not args.only_pickups:
        build_v_axe(args.output)
        build_held_and_ground_weapons(args.output)
        build_items_and_ordnance(args.output)
    build_pickups_props_and_exhibits(args.output)


if __name__ == "__main__":
    main()
