"""Generate the bio-engineered incubator mutant models (specimen_a07.smdl, specimen_a08.smdl) in Blender 5.3+."""

from __future__ import annotations

import argparse
import math
import pathlib
import struct
import sys

import bmesh
import bpy
import mathutils
import numpy as np
from mathutils import Matrix, Vector
from mathutils.bvhtree import BVHTree

# At stiffness=2.0 and threshold=0.6, a Blender MetaBall quartic element has surface radius 0.6725 * R.
SURFACE_TO_META = 1.0 / 0.6725


# ---------------------------------------------------------------------------
# Pure-Python LZ4 raw block encoder (matches SceneryModels.cpp decompressLz4Block)
# ---------------------------------------------------------------------------
def lz4_compress_block(data: bytes) -> bytes:
    mv = memoryview(data)
    n = len(mv)
    if n == 0:
        return b""
    out = bytearray()
    ht = {}
    anchor = 0
    pos = 0
    limit = n - 12

    def emit_len(extra: int) -> None:
        while extra >= 255:
            out.append(255)
            extra -= 255
        out.append(extra)

    while pos < limit:
        key = bytes(mv[pos : pos + 4])
        ref = ht.get(key, -1)
        ht[key] = pos
        if ref >= 0 and 0 < pos - ref <= 65535 and mv[ref : ref + 4] == mv[pos : pos + 4]:
            lit_len = pos - anchor
            m_len = 4
            max_m = n - 5 - pos
            while m_len < max_m and mv[ref + m_len] == mv[pos + m_len]:
                m_len += 1

            lit_tok = min(lit_len, 15)
            mat_tok = min(m_len - 4, 15)
            out.append((lit_tok << 4) | mat_tok)
            if lit_len >= 15:
                emit_len(lit_len - 15)
            if lit_len:
                out.extend(mv[anchor:pos])

            offset = pos - ref
            out.append(offset & 0xFF)
            out.append((offset >> 8) & 0xFF)
            if m_len - 4 >= 15:
                emit_len(m_len - 4 - 15)

            step = max(1, m_len // 4)
            for k in range(pos + 1, min(pos + m_len, limit), step):
                ht[bytes(mv[k : k + 4])] = k
            pos += m_len
            anchor = pos
        else:
            pos += 1

    lit_len = n - anchor
    lit_tok = min(lit_len, 15)
    out.append(lit_tok << 4)
    if lit_len >= 15:
        emit_len(lit_len - 15)
    if lit_len:
        out.extend(mv[anchor:n])
    return bytes(out)


# ---------------------------------------------------------------------------
# Material tags used during 3D anatomical mutant texture baking
# ---------------------------------------------------------------------------
MAT_BODY = 0        # Mutated hide, hypertrophied musculature, scarred skin & limbs
MAT_EXO_CHITIN = 1  # Erupted calcified osteoderm plates, spinal thorns & brow horns
MAT_CONDUIT = 2     # Surgical steel restraint collars, electrode ports & nutrient hoses
MAT_CHROME_TIP = 3  # Jagged ivory-bone fangs, tusks & curved claw talons
MAT_UMBILICAL = 4   # Arterial life-support umbilical bio-cable
MAT_BIO_GLOW = 5    # Bioluminescent mutated eyes & glowing mutagen pustules (emissive bit 31)


# ---------------------------------------------------------------------------
# 3D deterministic noise & math helpers in NumPy
# ---------------------------------------------------------------------------
def smoothstep_np(edge0, edge1, x: np.ndarray) -> np.ndarray:
    denom = edge1 - edge0
    t = np.clip((x - edge0) / np.where(np.abs(denom) < 1e-6, 1e-6, denom), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def hash3_np(ix: np.ndarray, iy: np.ndarray, iz: np.ndarray) -> np.ndarray:
    h = (ix.astype(np.uint32) * np.uint32(1597334677)) ^ (
        iy.astype(np.uint32) * np.uint32(3812015801)
    ) ^ (iz.astype(np.uint32) * np.uint32(2798796415))
    h = ((h >> np.uint32(16)) ^ h) * np.uint32(0x45D9F3B)
    h = ((h >> np.uint32(16)) ^ h) * np.uint32(0x45D9F3B)
    h = (h >> np.uint32(16)) ^ h
    return (h & np.uint32(0xFFFFFF)).astype(np.float32) * (1.0 / 16777215.0)


def noise3_np(x: np.ndarray, y: np.ndarray, z: np.ndarray) -> np.ndarray:
    ix = np.floor(x).astype(np.int32)
    iy = np.floor(y).astype(np.int32)
    iz = np.floor(z).astype(np.int32)
    fx = x - ix
    fy = y - iy
    fz = z - iz
    ux = fx * fx * (3.0 - 2.0 * fx)
    uy = fy * fy * (3.0 - 2.0 * fy)
    uz = fz * fz * (3.0 - 2.0 * fz)

    c000 = hash3_np(ix, iy, iz)
    c100 = hash3_np(ix + 1, iy, iz)
    c010 = hash3_np(ix, iy + 1, iz)
    c110 = hash3_np(ix + 1, iy + 1, iz)
    c001 = hash3_np(ix, iy, iz + 1)
    c101 = hash3_np(ix + 1, iy, iz + 1)
    c011 = hash3_np(ix, iy + 1, iz + 1)
    c111 = hash3_np(ix + 1, iy + 1, iz + 1)

    x00 = c000 + ux * (c100 - c000)
    x10 = c010 + ux * (c110 - c010)
    x01 = c001 + ux * (c101 - c001)
    x11 = c011 + ux * (c111 - c011)
    y0 = x00 + uy * (x10 - x00)
    y1 = x01 + uy * (x11 - x01)
    return y0 + uz * (y1 - y0)


def fbm3_np(x: np.ndarray, y: np.ndarray, z: np.ndarray, octaves: int = 4) -> np.ndarray:
    val = np.zeros_like(x, dtype=np.float32)
    amp = 0.5
    freq = 1.0
    for _ in range(octaves):
        val += amp * noise3_np(x * freq, y * freq, z * freq)
        freq *= 2.07
        amp *= 0.5
    return val


def ridged3_np(x: np.ndarray, y: np.ndarray, z: np.ndarray, octaves: int = 3) -> np.ndarray:
    val = np.zeros_like(x, dtype=np.float32)
    amp = 0.55
    freq = 1.0
    norm = 0.0
    for _ in range(octaves):
        n = 1.0 - np.abs(2.0 * noise3_np(x * freq, y * freq, z * freq) - 1.0)
        val += amp * (n * n * n)
        norm += amp
        freq *= 2.15
        amp *= 0.5
    return val / max(1e-6, norm)


# ---------------------------------------------------------------------------
# Procedural geometry builders in Stahlhölle local coordinates (+X right, +Y up, +Z viewer)
# ---------------------------------------------------------------------------
def reset_scene() -> None:
    bpy.ops.wm.read_factory_settings(use_empty=True)


def catmull_rom_chain(pts: list[Vector], steps: int) -> list[Vector]:
    if len(pts) < 2:
        return list(pts)
    ext = [pts[0] * 2.0 - pts[1], *pts, pts[-1] * 2.0 - pts[-2]]
    result = []
    segs = len(pts) - 1
    for i in range(steps + 1):
        u = (i / steps) * segs
        seg = min(int(u), segs - 1)
        t = u - seg
        t2 = t * t
        t3 = t2 * t
        p0, p1, p2, p3 = ext[seg], ext[seg + 1], ext[seg + 2], ext[seg + 3]
        p = 0.5 * (
            (2.0 * p1)
            + (-p0 + p2) * t
            + (2.0 * p0 - 5.0 * p1 + 4.0 * p2 - p3) * t2
            + (-p0 + 3.0 * p1 - 3.0 * p2 + p3) * t3
        )
        result.append(p)
    return result


def add_meta_capsule(
    mb: bpy.types.MetaBall,
    a: tuple[float, float, float],
    b: tuple[float, float, float],
    surface_radius: float,
    stiffness: float = 2.0,
    negative: bool = False,
) -> None:
    va = Vector(a)
    vb = Vector(b)
    mid = (va + vb) * 0.5
    diff = vb - va
    length = diff.length
    el = mb.elements.new(type="CAPSULE")
    el.co = mid
    el.radius = surface_radius * SURFACE_TO_META
    el.size_x = max(0.002, length * 0.5)
    el.stiffness = stiffness
    el.use_negative = negative
    if length > 1e-5:
        el.rotation = Vector((1.0, 0.0, 0.0)).rotation_difference(diff.normalized())


def add_meta_curve(
    mb: bpy.types.MetaBall,
    pts: list[tuple[float, float, float]],
    r_start: float,
    r_end: float,
    segs: int = 8,
    stiffness: float = 2.0,
) -> list[Vector]:
    chain = catmull_rom_chain([Vector(p) for p in pts], segs)
    for i in range(len(chain) - 1):
        t = (i + 0.5) / (len(chain) - 1)
        r = r_start + (r_end - r_start) * t
        add_meta_capsule(mb, tuple(chain[i]), tuple(chain[i + 1]), r, stiffness=stiffness)
    return chain


def add_meta_ellipsoid(
    mb: bpy.types.MetaBall,
    center: tuple[float, float, float],
    surface_radii: tuple[float, float, float],
    rot_euler: tuple[float, float, float] = (0.0, 0.0, 0.0),
    stiffness: float = 2.0,
    negative: bool = False,
) -> None:
    el = mb.elements.new(type="ELLIPSOID")
    el.co = Vector(center)
    el.radius = SURFACE_TO_META
    el.size_x, el.size_y, el.size_z = surface_radii
    el.stiffness = stiffness
    el.use_negative = negative
    if any(abs(a) > 1e-5 for a in rot_euler):
        el.rotation = mathutils.Euler(rot_euler, "XYZ").to_quaternion()


def sweep_biomech_tube(
    bm: bmesh.types.BMesh,
    mat_layer,
    control_pts: list[tuple[float, float, float]],
    r_start: float,
    r_end: float,
    mat_id: int,
    *,
    steps: int = 20,
    sides: int = 10,
    corrugation_amp: float = 0.0,
    corrugation_freq: float = 0.0,
    flatten: float = 1.0,
    up_hint: tuple[float, float, float] = (0.0, 1.0, 0.0),
    cap_start: bool = True,
    cap_end: bool = True,
    ridge_sharpness: float = 0.0,
) -> None:
    pts = catmull_rom_chain([Vector(p) for p in control_pts], steps)
    n_pts = len(pts)
    tangents: list[Vector] = []
    for i in range(n_pts):
        if i == 0:
            t = pts[1] - pts[0]
        elif i == n_pts - 1:
            t = pts[-1] - pts[-2]
        else:
            t = pts[i + 1] - pts[i - 1]
        tangents.append(t.normalized() if t.length > 1e-7 else Vector((0.0, 1.0, 0.0)))

    up = Vector(up_hint).normalized()
    if abs(tangents[0].dot(up)) > 0.94:
        up = Vector((1.0, 0.0, 0.0))
    n_vec = (up - tangents[0] * tangents[0].dot(up)).normalized()
    b_vec = tangents[0].cross(n_vec).normalized()

    rings: list[list[bmesh.types.BMVert]] = []
    for i, p in enumerate(pts):
        if i > 0:
            q = tangents[i - 1].rotation_difference(tangents[i])
            n_vec = (q @ n_vec).normalized()
            b_vec = tangents[i].cross(n_vec).normalized()

        t_frac = i / max(1, n_pts - 1)
        base_r = r_start + (r_end - r_start) * (t_frac ** 0.85)
        if corrugation_amp != 0.0:
            base_r *= 1.0 + corrugation_amp * math.sin(t_frac * corrugation_freq * math.tau)

        ring: list[bmesh.types.BMVert] = []
        for j in range(sides):
            ang = (j / sides) * math.tau
            ca, sa = math.cos(ang), math.sin(ang)
            r_mod = 1.0 + ridge_sharpness * (max(0.0, ca) ** 3)
            offset = n_vec * (ca * base_r * r_mod) + b_vec * (sa * base_r * flatten)
            ring.append(bm.verts.new(p + offset))
        rings.append(ring)

    for i in range(n_pts - 1):
        r0, r1 = rings[i], rings[i + 1]
        for j in range(sides):
            jn = (j + 1) % sides
            try:
                f = bm.faces.new((r0[j], r0[jn], r1[jn], r1[j]))
                f[mat_layer] = mat_id
                f.smooth = True
            except ValueError:
                pass

    if cap_start and r_start > 1e-4:
        c0 = bm.verts.new(pts[0] - tangents[0] * (r_start * 0.25))
        for j in range(sides):
            jn = (j + 1) % sides
            try:
                f = bm.faces.new((c0, rings[0][jn], rings[0][j]))
                f[mat_layer] = mat_id
                f.smooth = True
            except ValueError:
                pass

    if cap_end and r_end > 1e-4:
        c1 = bm.verts.new(pts[-1] + tangents[-1] * (r_end * 0.45))
        for j in range(sides):
            jn = (j + 1) % sides
            try:
                f = bm.faces.new((c1, rings[-1][j], rings[-1][jn]))
                f[mat_layer] = mat_id
                f.smooth = True
            except ValueError:
                pass


def build_core_mesh_from_metaball(
    mb_data: bpy.types.MetaBall,
    mb_obj: bpy.types.Object,
    voxel_size: float,
    target_faces: int,
    sculpt_fn,
) -> bpy.types.Object:
    depsgraph = bpy.context.evaluated_depsgraph_get()
    eval_obj = mb_obj.evaluated_get(depsgraph)
    mesh_data = bpy.data.meshes.new_from_object(eval_obj)
    core_obj = bpy.data.objects.new("CoreBody", mesh_data)
    bpy.context.collection.objects.link(core_obj)

    bpy.data.objects.remove(mb_obj, do_unlink=True)
    bpy.data.metaballs.remove(mb_data)

    remesh = core_obj.modifiers.new("VoxelRemesh", "REMESH")
    remesh.mode = "VOXEL"
    remesh.voxel_size = voxel_size
    remesh.adaptivity = 0.0
    remesh.use_smooth_shade = True

    bpy.context.view_layer.objects.active = core_obj
    core_obj.select_set(True)
    bpy.ops.object.modifier_apply(modifier=remesh.name)

    me = core_obj.data
    n_verts = len(me.vertices)
    coords = np.empty(n_verts * 3, dtype=np.float32)
    norms = np.empty(n_verts * 3, dtype=np.float32)
    me.vertices.foreach_get("co", coords)
    me.vertices.foreach_get("normal", norms)
    coords = coords.reshape((-1, 3))
    norms = norms.reshape((-1, 3))

    disp = sculpt_fn(coords, norms)
    coords = coords + norms * disp[:, None]
    me.vertices.foreach_set("co", coords.ravel())
    me.update()

    smooth = core_obj.modifiers.new("Polish", "LAPLACIANSMOOTH")
    smooth.iterations = 2
    smooth.lambda_factor = 0.20
    bpy.ops.object.modifier_apply(modifier=smooth.name)

    curr_faces = len(core_obj.data.polygons)
    if curr_faces > target_faces:
        dec = core_obj.modifiers.new("Decimate", "DECIMATE")
        dec.decimate_type = "COLLAPSE"
        dec.ratio = max(0.08, target_faces / float(curr_faces))
        bpy.ops.object.modifier_apply(modifier=dec.name)

    for poly in core_obj.data.polygons:
        poly.use_smooth = True
    return core_obj


# ---------------------------------------------------------------------------
# Specimen A-07: Mature Bio-Engineered Brute Mutant (hunched asymmetric lab mutant)
# ---------------------------------------------------------------------------
def build_specimen_a07() -> bpy.types.Object:
    reset_scene()
    mb = bpy.data.metaballs.new("A07Meta")
    mb.resolution = 0.013
    mb.threshold = 0.6
    mb_obj = bpy.data.objects.new("A07MetaObj", mb)
    bpy.context.collection.objects.link(mb_obj)

    # 1. Compact Deformed Brachycephalic Mutant Skull (asymmetric swollen cranium, heavy brow, split lower jaw)
    add_meta_ellipsoid(mb, (0.015, 0.68, 0.14), (0.125, 0.135, 0.145), rot_euler=(0.18, 0.0, -0.08), stiffness=2.0)
    # Asymmetric swollen right cranial lobe & heavy supraorbital brow ridge
    add_meta_ellipsoid(mb, (0.055, 0.74, 0.10), (0.092, 0.086, 0.096), stiffness=2.05)
    add_meta_capsule(mb, (-0.082, 0.69, 0.25), (0.095, 0.70, 0.25), 0.038, stiffness=2.15)
    # Broad blunt mutant snout / maxilla & split distended lower mandible halves
    add_meta_capsule(mb, (-0.045, 0.60, 0.20), (0.045, 0.60, 0.29), 0.068, stiffness=2.1)
    for s in (-1.0, 1.0):
        # Split cleft lower jaw lobes & heavy masseter jaw muscles
        add_meta_capsule(mb, (s * 0.068, 0.56, 0.14), (s * 0.046, 0.47, 0.28), 0.045, stiffness=2.1)
        add_meta_capsule(mb, (s * 0.095, 0.63, 0.15), (s * 0.080, 0.52, 0.22), 0.042, stiffness=2.1)
        # Deep orbital eye sockets
        add_meta_ellipsoid(mb, (s * 0.054, 0.665, 0.265), (0.028, 0.024, 0.032), stiffness=2.3, negative=True)
    # Third asymmetric mutated upper-right ocular pit
    add_meta_ellipsoid(mb, (0.088, 0.715, 0.235), (0.022, 0.020, 0.026), stiffness=2.3, negative=True)
    # Gaping oral maw & vertical chin cleft
    add_meta_ellipsoid(mb, (0.0, 0.535, 0.285), (0.058, 0.046, 0.085), stiffness=2.45, negative=True)
    add_meta_ellipsoid(mb, (0.0, 0.465, 0.295), (0.018, 0.042, 0.045), stiffness=2.4, negative=True)

    # 2. Thick Hunched Trapezius Neck, Asymmetric Hypertrophied Right Shoulder Hump & Muscular Thorax
    add_meta_capsule(mb, (0.0, 0.36, -0.02), (0.0, 0.60, 0.10), 0.096, stiffness=2.0)
    # Massive mutagen-swollen dorsal trapezius hump (asymmetric toward +X right bruiser side)
    add_meta_ellipsoid(mb, (0.065, 0.44, -0.10), (0.185, 0.165, 0.155), rot_euler=(0.25, 0.0, -0.18), stiffness=2.0)
    add_meta_ellipsoid(mb, (-0.045, 0.39, -0.08), (0.140, 0.135, 0.135), stiffness=2.0)

    # Broad muscular barrel ribcage, pectoral slabs & scarred abdominal core
    add_meta_ellipsoid(mb, (0.015, 0.22, 0.02), (0.205, 0.215, 0.155), rot_euler=(0.14, 0.0, 0.0), stiffness=2.0)
    for s in (-1.0, 1.0):
        pec_scale = 1.16 if s > 0 else 0.94
        add_meta_ellipsoid(mb, (s * 0.095, 0.27, 0.11), (0.095 * pec_scale, 0.078 * pec_scale, 0.072), stiffness=2.05)
    for i in range(5):
        ry = 0.26 - i * 0.052
        rw = 0.215 - i * 0.012
        for s in (-1.0, 1.0):
            add_meta_curve(
                mb,
                [
                    (s * 0.04, ry + 0.01, -0.11),
                    (s * rw, ry, 0.01),
                    (s * (rw * 0.72), ry - 0.02, 0.13 - i * 0.006),
                ],
                0.022, 0.016, segs=5, stiffness=2.1,
            )

    # Muscular waist, heavy iliac pelvis & short vestigial coccyx (no tail)
    add_meta_capsule(mb, (0.0, 0.12, -0.01), (0.0, -0.28, -0.03), 0.118, stiffness=2.0)
    add_meta_ellipsoid(mb, (0.0, -0.05, 0.15), (0.075, 0.095, 0.052), stiffness=2.1, negative=True)
    add_meta_ellipsoid(mb, (0.0, -0.30, -0.04), (0.155, 0.112, 0.122), stiffness=2.0)
    for s in (-1.0, 1.0):
        add_meta_capsule(mb, (s * 0.09, -0.24, -0.01), (s * 0.155, -0.32, 0.04), 0.046, stiffness=2.1)
    # Abdominal surgical nutrient port mound
    add_meta_capsule(mb, (0.0, -0.04, 0.06), (-0.05, -0.09, 0.16), 0.048, stiffness=2.1)

    # 3. Asymmetric Mutated Bruiser Arms (+X right arm hypertrophied, -X left arm wiry slasher)
    hand_tips: list[tuple[float, Vector, Vector]] = []
    for s in (-1.0, 1.0):
        bulk = 1.22 if s > 0 else 0.96
        ay = 0.04 * s
        sh = (s * (0.255 if s > 0 else 0.230), 0.33 + (0.03 if s > 0 else 0.0), -0.02)
        el = (s * (0.43 if s > 0 else 0.39), 0.05 + ay * 0.5, -0.10)
        wr = (s * 0.32, -0.13 + ay, 0.26)
        palm = (s * 0.275, -0.185 + ay, 0.325)

        add_meta_capsule(mb, (s * 0.11, 0.35, 0.01), sh, 0.072 * bulk, stiffness=2.0)
        add_meta_ellipsoid(mb, sh, (0.098 * bulk, 0.094 * bulk, 0.088 * bulk), stiffness=2.0)
        add_meta_capsule(mb, sh, el, 0.068 * bulk, stiffness=2.0)
        add_meta_capsule(mb, el, wr, 0.058 * bulk, stiffness=2.0)
        add_meta_capsule(mb, wr, palm, 0.048 * bulk, stiffness=2.0)
        add_meta_ellipsoid(mb, palm, (0.056 * bulk, 0.055, 0.040), stiffness=2.1)

        p_vec = Vector(palm)
        for idx, spread in enumerate((-0.044, -0.014, 0.014, 0.044)):
            knuckle = p_vec + Vector((spread * 0.88, -0.032, 0.028))
            pip = knuckle + Vector((spread * 0.42 - s * 0.020, -0.082 - 0.012 * (idx in (1, 2)), 0.064))
            dip = pip + Vector((-s * 0.038 + spread * 0.14, -0.068, 0.030))
            add_meta_capsule(mb, tuple(p_vec), tuple(knuckle), 0.019 * bulk, stiffness=2.1)
            add_meta_capsule(mb, tuple(knuckle), tuple(pip), 0.016 * bulk, stiffness=2.1)
            add_meta_capsule(mb, tuple(pip), tuple(dip), 0.013, stiffness=2.1)
            hand_tips.append((s, pip, dip))

        th_k = p_vec + Vector((-s * 0.046, 0.010, 0.020))
        th_d = th_k + Vector((-s * 0.054, -0.050, 0.050))
        add_meta_capsule(mb, tuple(p_vec), tuple(th_k), 0.019 * bulk, stiffness=2.1)
        add_meta_capsule(mb, tuple(th_k), tuple(th_d), 0.014, stiffness=2.1)
        hand_tips.append((s, th_k, th_d))

    # 4. Heavy Muscular Mutant Legs Suspended in Stasis
    foot_tips: list[tuple[Vector, Vector]] = []
    for s in (-1.0, 1.0):
        dy = 0.06 * s
        hip = (s * 0.130, -0.31, -0.04)
        knee = (s * 0.235, -0.66 + dy, 0.20)
        ank = (s * 0.175, -1.02 + dy, -0.08)
        foot = (s * 0.195, -1.18 + dy, 0.10)

        add_meta_capsule(mb, (0.0, -0.30, -0.04), hip, 0.078, stiffness=2.0)
        add_meta_capsule(mb, hip, knee, 0.086, stiffness=2.0)
        add_meta_capsule(mb, knee, ank, 0.064, stiffness=2.0)
        add_meta_capsule(mb, ank, foot, 0.048, stiffness=2.0)
        add_meta_ellipsoid(mb, foot, (0.054, 0.038, 0.064), stiffness=2.1)

        f_vec = Vector(foot)
        for spread in (-0.034, 0.0, 0.034):
            tk = f_vec + Vector((spread, -0.012, 0.040))
            td = tk + Vector((spread * 0.35, -0.036, 0.058))
            add_meta_capsule(mb, tuple(f_vec), tuple(tk), 0.018, stiffness=2.1)
            add_meta_capsule(mb, tuple(tk), tuple(td), 0.014, stiffness=2.1)
            foot_tips.append((tk, td))

    def sculpt_a07(coords: np.ndarray, _norms: np.ndarray) -> np.ndarray:
        x, y, z = coords[:, 0], coords[:, 1], coords[:, 2]
        muscle_bundles = 0.0036 * np.sin(y * 34.0 + x * 26.0 - z * 16.0)
        veins = 0.0035 * (ridged3_np(x * 9.0, y * 9.0, z * 9.0, octaves=3) - 0.32)
        warts = 0.0028 * np.clip(fbm3_np(x * 22.0, y * 22.0, z * 22.0, octaves=3) - 0.52, 0.0, 1.0)
        return (muscle_bundles + veins + warts).astype(np.float32)

    core_obj = build_core_mesh_from_metaball(mb, mb_obj, voxel_size=0.0078, target_faces=14500, sculpt_fn=sculpt_a07)

    bm = bmesh.new()
    bm.from_mesh(core_obj.data)
    mat_layer = bm.faces.layers.int.new("mat_id")
    for f in bm.faces:
        f[mat_layer] = MAT_BODY

    # 5. Mutated Eyes, Erupted Bone Osteoderms, Surgical Collar, Ulna Blades & Life-Support Hoses
    # 3 Asymmetric Glowing Mutated Eyes deeply socketed in orbital pits
    for ex, ey, ez, er in (
        (-0.052, 0.665, 0.258, 0.016),
        (0.054, 0.662, 0.260, 0.018),
        (0.086, 0.714, 0.230, 0.012),
    ):
        sweep_biomech_tube(
            bm, mat_layer,
            [(ex, ey, ez - 0.012), (ex, ey, ez + 0.014)],
            er, er * 0.72, MAT_BIO_GLOW, steps=4, sides=8,
        )

    # Bioluminescent dorsal mutagen pustules blistering out of the swollen back hump
    for bx, by, bz, br in (
        (0.10, 0.49, -0.16, 0.030),
        (0.16, 0.42, -0.12, 0.026),
        (0.03, 0.38, -0.19, 0.024),
        (-0.08, 0.43, -0.15, 0.022),
    ):
        sweep_biomech_tube(
            bm, mat_layer,
            [(bx * 0.85, by - 0.015, bz + 0.02), (bx, by + 0.012, bz - 0.018)],
            br, br * 0.65, MAT_BIO_GLOW, steps=4, sides=9,
        )

    # Erupted jagged bone osteoderm spikes on hypertrophied right shoulder, right forearm ulna & spine
    for sp_pts, r0 in (
        ([(0.22, 0.38, -0.02), (0.31, 0.48, -0.06), (0.37, 0.56, -0.11)], 0.028),
        ([(0.28, 0.32, 0.03), (0.38, 0.39, 0.01), (0.44, 0.44, -0.03)], 0.024),
        ([(0.17, 0.44, -0.08), (0.24, 0.55, -0.15), (0.28, 0.63, -0.21)], 0.022),
        ([(0.42, 0.06, -0.10), (0.49, 0.02, -0.18), (0.54, -0.03, -0.25)], 0.022),
    ):
        sweep_biomech_tube(
            bm, mat_layer, sp_pts, r0, 0.0025, MAT_EXO_CHITIN, steps=7, sides=7, flatten=0.48, ridge_sharpness=0.55,
        )

    # Jagged calcified dorsal vertebral ridge plates (no chimneys!)
    for k in range(9):
        vy = 0.50 - k * 0.082
        vz = -0.11 - 0.035 * math.sin(k * 0.35)
        vx = 0.015 * math.sin(k * 1.1)
        sweep_biomech_tube(
            bm, mat_layer,
            [(vx, vy, vz + 0.025), (vx + 0.008 * ((k % 2) * 2 - 1), vy + 0.035, vz - 0.075)],
            0.022, 0.003, MAT_EXO_CHITIN, steps=5, sides=6, flatten=0.40,
        )

    # Heavy Surgical Steel Restraint Collar around the mutant's neck
    collar_pts = [
        (0.115 * math.sin(a), 0.52 - 0.025 * math.cos(a), 0.06 + 0.115 * math.cos(a))
        for a in [math.pi * (-0.85 + 1.70 * i / 12.0) for i in range(13)]
    ]
    sweep_biomech_tube(bm, mat_layer, collar_pts, 0.024, 0.024, MAT_CONDUIT, steps=16, sides=8, corrugation_amp=0.10, corrugation_freq=10.0)

    # Jagged irregular fangs along upper maxilla and split cleft lower mandibles (no inner piston!)
    for s in (-1.0, 1.0):
        for k in range(4):
            u = k / 3.0
            tx = s * (0.016 + u * 0.048)
            tz = 0.295 - (u ** 1.4) * 0.070
            flen = 0.044 - u * 0.012
            sweep_biomech_tube(
                bm, mat_layer,
                [(tx, 0.575, tz), (tx * 0.94, 0.575 - flen, tz + 0.004)],
                0.0085 - u * 0.0018, 0.0012, MAT_CHROME_TIP, steps=5, sides=6,
            )
            ltz = 0.285 - (u ** 1.4) * 0.065
            lflen = 0.042 if k == 1 else 0.030
            sweep_biomech_tube(
                bm, mat_layer,
                [(s * (0.022 + u * 0.042), 0.485, ltz), (s * (0.024 + u * 0.040), 0.485 + lflen, ltz + 0.006)],
                0.0080 - u * 0.0015, 0.0012, MAT_CHROME_TIP, steps=5, sides=6,
            )

    # Curved bone talons on hands & feet
    for s, pip, dip in hand_tips:
        tang = (dip - pip).normalized()
        claw_mid = dip + tang * 0.032 + Vector((-s * 0.012, -0.015, 0.004))
        claw_tip = claw_mid + tang * 0.026 + Vector((-s * 0.016, -0.022, -0.006))
        sweep_biomech_tube(
            bm, mat_layer,
            [tuple(dip - tang * 0.010), tuple(claw_mid), tuple(claw_tip)],
            0.012, 0.0014, MAT_CHROME_TIP, steps=6, sides=7, flatten=0.65,
        )

    for tk, td in foot_tips:
        tang = (td - tk).normalized()
        c_mid = td + tang * 0.030 + Vector((0.0, -0.015, 0.006))
        c_tip = c_mid + tang * 0.024 + Vector((0.0, -0.022, -0.008))
        sweep_biomech_tube(
            bm, mat_layer,
            [tuple(td - tang * 0.010), tuple(c_mid), tuple(c_tip)],
            0.0125, 0.0015, MAT_CHROME_TIP, steps=6, sides=7, flatten=0.65,
        )

    # Top Surgical Life-Support Nutrient Lines (y -> +1.22) & Ventral Umbilical Feed Tube (y -> -1.32)
    for s in (-1.0, 1.0):
        sweep_biomech_tube(
            bm, mat_layer,
            [
                (s * 0.105, 0.51, 0.02),
                (s * 0.26, 0.74, -0.24),
                (s * 0.24, 0.98, -0.20),
                (s * 0.18, 1.22, -0.12),
            ],
            0.026, 0.032, MAT_CONDUIT, steps=20, sides=10, corrugation_amp=0.12, corrugation_freq=18.0,
        )

    sweep_biomech_tube(
        bm, mat_layer,
        [
            (0.0, -0.03, 0.03),
            (-0.05, -0.09, 0.15),
            (-0.18, -0.25, 0.24),
            (-0.34, -0.56, 0.16),
            (-0.30, -0.96, -0.05),
            (-0.20, -1.32, -0.11),
        ],
        0.036, 0.030, MAT_UMBILICAL, steps=26, sides=10, corrugation_amp=0.10, corrugation_freq=16.0,
    )

    bmesh.ops.triangulate(bm, faces=bm.faces[:])
    bm.to_mesh(core_obj.data)
    bm.free()
    core_obj.data.update()
    return core_obj


# ---------------------------------------------------------------------------
# Specimen A-08: Curled Juvenile Feral Ghoul Mutant (gnarled lab splice mutant)
# ---------------------------------------------------------------------------
def build_specimen_a08() -> bpy.types.Object:
    reset_scene()
    mb = bpy.data.metaballs.new("A08Meta")
    mb.resolution = 0.011
    mb.threshold = 0.6
    mb_obj = bpy.data.objects.new("A08MetaObj", mb)
    bpy.context.collection.objects.link(mb_obj)

    # 1. Bulbous Asymmetric Feral Mutant Cranium (centered over hunched neck, pointed ear pinnae, 4 eyes)
    add_meta_ellipsoid(mb, (0.0, 0.34, 0.12), (0.118, 0.126, 0.128), rot_euler=(0.24, 0.0, 0.0), stiffness=2.0)
    add_meta_ellipsoid(mb, (-0.042, 0.41, 0.08), (0.082, 0.078, 0.084), stiffness=2.05)
    add_meta_ellipsoid(mb, (0.046, 0.39, 0.09), (0.076, 0.074, 0.080), stiffness=2.05)

    # Snarling feral muzzle & lower jaw
    add_meta_capsule(mb, (-0.032, 0.27, 0.18), (0.032, 0.24, 0.27), 0.056, stiffness=2.1)
    add_meta_capsule(mb, (-0.026, 0.20, 0.15), (0.026, 0.16, 0.24), 0.044, stiffness=2.1)
    for s in (-1.0, 1.0):
        # Swept pointed feral mutant ear-crests / pinnae
        add_meta_capsule(mb, (s * 0.105, 0.35, 0.10), (s * 0.185, 0.43, -0.02), 0.024, stiffness=2.15)
        # Dual orbital pits per side
        add_meta_ellipsoid(mb, (s * 0.048, 0.31, 0.235), (0.022, 0.020, 0.025), stiffness=2.3, negative=True)
        add_meta_ellipsoid(mb, (s * 0.084, 0.335, 0.205), (0.018, 0.017, 0.022), stiffness=2.3, negative=True)
    add_meta_ellipsoid(mb, (0.0, 0.205, 0.265), (0.044, 0.030, 0.060), stiffness=2.4, negative=True)

    # 2. Hunched C-Curved Feral Spine, Protruding Scapulae & Distended Mutagen Belly Sac
    add_meta_curve(
        mb,
        [(0.0, 0.28, 0.05), (0.0, 0.12, -0.10), (0.0, -0.12, -0.13), (0.0, -0.32, -0.06), (0.0, -0.42, 0.04)],
        0.080, 0.068, segs=10, stiffness=2.0,
    )
    add_meta_ellipsoid(mb, (0.0, -0.10, 0.03), (0.122, 0.145, 0.118), stiffness=2.0)
    for s in (-1.0, 1.0):
        # Sharp protruding mutant shoulder blades
        add_meta_ellipsoid(mb, (s * 0.085, 0.14, -0.12), (0.042, 0.075, 0.048), rot_euler=(0.2, 0.0, -s * 0.3), stiffness=2.1)

    for i in range(5):
        ry = 0.15 - i * 0.046
        rw = 0.138 - i * 0.006
        for s in (-1.0, 1.0):
            add_meta_curve(
                mb,
                [
                    (s * 0.02, ry + 0.012, -0.13),
                    (s * rw, ry - 0.004, -0.02),
                    (s * (rw * 0.75), ry - 0.020, 0.10),
                ],
                0.014, 0.010, segs=5, stiffness=2.15,
            )

    umb_hub = Vector((-0.02, -0.16, 0.145))
    add_meta_ellipsoid(mb, (-0.02, -0.14, 0.11), (0.054, 0.056, 0.048), stiffness=2.1)

    # 3. Long Wiry Clawed Ghoul Forelimbs Drawn to Chest
    a08_claws: list[tuple[Vector, Vector]] = []
    for s in (-1.0, 1.0):
        sh = (s * 0.145, 0.15, -0.06)
        el = (s * 0.245, -0.05, -0.01)
        wr = (s * 0.130, 0.04 + 0.025 * s, 0.20)
        palm = (s * 0.095, 0.045 + 0.025 * s, 0.238)
        add_meta_capsule(mb, (s * 0.06, 0.16, -0.07), sh, 0.048, stiffness=2.0)
        add_meta_capsule(mb, sh, el, 0.040, stiffness=2.0)
        add_meta_capsule(mb, el, wr, 0.034, stiffness=2.0)
        add_meta_capsule(mb, wr, palm, 0.030, stiffness=2.0)
        p_vec = Vector(palm)
        for spread in (-0.024, -0.008, 0.008, 0.024):
            fk = p_vec + Vector((spread * 0.72, 0.005 + spread * 0.18, 0.024))
            fd = fk + Vector((-s * 0.032, -0.014, 0.035))
            add_meta_capsule(mb, tuple(p_vec), tuple(fk), 0.0115, stiffness=2.1)
            add_meta_capsule(mb, tuple(fk), tuple(fd), 0.009, stiffness=2.1)
            a08_claws.append((fk, fd))

    # 4. Crouched Fetal Hind-Limbs (NO coiled worm tail!)
    for s in (-1.0, 1.0):
        hip = (s * 0.098, -0.34, 0.01)
        knee = (s * 0.200, -0.15 + 0.025 * s, 0.20)
        ank = (s * 0.145, -0.43 + 0.025 * s, 0.11)
        foot = (s * 0.115, -0.48 + 0.025 * s, 0.24)
        add_meta_capsule(mb, (0.0, -0.34, -0.01), hip, 0.052, stiffness=2.0)
        add_meta_capsule(mb, hip, knee, 0.050, stiffness=2.0)
        add_meta_capsule(mb, knee, ank, 0.038, stiffness=2.0)
        add_meta_capsule(mb, ank, foot, 0.031, stiffness=2.0)
        f_vec = Vector(foot)
        for spread in (-0.020, 0.0, 0.020):
            tk = f_vec + Vector((spread, -0.008, 0.026))
            td = tk + Vector((spread * 0.25, -0.028, 0.038))
            add_meta_capsule(mb, tuple(f_vec), tuple(tk), 0.011, stiffness=2.1)
            add_meta_capsule(mb, tuple(tk), tuple(td), 0.0088, stiffness=2.1)
            a08_claws.append((tk, td))

    def sculpt_a08(coords: np.ndarray, _norms: np.ndarray) -> np.ndarray:
        x, y, z = coords[:, 0], coords[:, 1], coords[:, 2]
        vessels = 0.0030 * (ridged3_np(x * 11.0, y * 11.0, z * 11.0, octaves=3) - 0.30)
        folds = 0.0024 * np.sin((y * 1.2 + z * 0.5) * 48.0)
        return (vessels + folds).astype(np.float32)

    core_obj = build_core_mesh_from_metaball(mb, mb_obj, voxel_size=0.0068, target_faces=13000, sculpt_fn=sculpt_a08)

    bm = bmesh.new()
    bm.from_mesh(core_obj.data)
    mat_layer = bm.faces.layers.int.new("mat_id")
    for f in bm.faces:
        f[mat_layer] = MAT_BODY

    # 5. 4 Glowing Mutated Eyes, Dorsal Bone Thorns, Needle Claws & Placental Umbilical Cord
    for s in (-1.0, 1.0):
        sweep_biomech_tube(
            bm, mat_layer,
            [(s * 0.046, 0.310, 0.224), (s * 0.048, 0.312, 0.246)],
            0.012, 0.009, MAT_BIO_GLOW, steps=4, sides=7,
        )
        sweep_biomech_tube(
            bm, mat_layer,
            [(s * 0.080, 0.335, 0.195), (s * 0.084, 0.337, 0.215)],
            0.009, 0.007, MAT_BIO_GLOW, steps=4, sides=7,
        )

    for k in range(9):
        vy = 0.22 - k * 0.058
        vz = -0.12 - 0.04 * math.sin(k * 0.32)
        sweep_biomech_tube(
            bm, mat_layer,
            [(0.0, vy, vz + 0.02), (0.0, vy + 0.022, vz - 0.058)],
            0.015, 0.0022, MAT_EXO_CHITIN, steps=5, sides=6, flatten=0.38,
        )

    for fk, fd in a08_claws:
        tang = (fd - fk).normalized()
        sweep_biomech_tube(
            bm, mat_layer,
            [tuple(fd - tang * 0.007), tuple(fd + tang * 0.018 + Vector((0, -0.008, 0.004))), tuple(fd + tang * 0.032 + Vector((0, -0.018, -0.004)))],
            0.0078, 0.001, MAT_CHROME_TIP, steps=5, sides=6,
        )

    for s in (-1.0, 1.0):
        for k in range(3):
            tx = s * (0.011 + k * 0.015)
            tz = 0.258 - k * 0.020
            sweep_biomech_tube(bm, mat_layer, [(tx, 0.23, tz), (tx * 0.94, 0.196, tz + 0.004)], 0.0055, 0.0009, MAT_CHROME_TIP, steps=4, sides=6)

    for k in range(5):
        ang = k * (math.tau / 5.0) + 0.3
        root = Vector((-0.02 + 0.052 * math.cos(ang), -0.13 + 0.058 * math.sin(ang), 0.105))
        sweep_biomech_tube(
            bm, mat_layer,
            [tuple(root), tuple((root + umb_hub) * 0.5 + Vector((0.0, -0.008, 0.018))), tuple(umb_hub)],
            0.013, 0.020, MAT_UMBILICAL, steps=7, sides=7,
        )
    base_spine = catmull_rom_chain(
        [
            umb_hub,
            Vector((-0.15, -0.42, 0.22)),
            Vector((-0.26, -0.78, 0.10)),
            Vector((-0.24, -1.08, -0.05)),
            Vector((-0.18, -1.32, -0.11)),
        ],
        26,
    )
    for strand, phase in ((0, 0.0), (1, math.pi)):
        pts_u = []
        for idx, p in enumerate(base_spine):
            t_u = idx / (len(base_spine) - 1)
            twist = t_u * 5.5 * math.tau + phase
            r_tw = 0.015 * (1.0 - 0.25 * t_u) * min(1.0, idx / 3.0)
            pts_u.append((p.x + r_tw * math.cos(twist), p.y, p.z + r_tw * math.sin(twist)))
        sweep_biomech_tube(
            bm, mat_layer, pts_u,
            0.022 if strand == 0 else 0.017, 0.019 if strand == 0 else 0.015,
            MAT_UMBILICAL, steps=28, sides=9, corrugation_amp=0.08, corrugation_freq=16.0,
        )

    for s in (-1.0, 1.0):
        sweep_biomech_tube(
            bm, mat_layer,
            [
                (s * 0.060, 0.42, 0.04),
                (s * 0.19, 0.72, -0.20),
                (s * 0.17, 0.98, -0.16),
                (s * 0.13, 1.22, -0.11),
            ],
            0.016, 0.021, MAT_CONDUIT, steps=18, sides=9, corrugation_amp=0.11, corrugation_freq=16.0,
        )

    rot_y = Matrix.Rotation(math.radians(22.0), 4, "Y")
    bmesh.ops.transform(bm, matrix=rot_y, verts=bm.verts[:])

    bmesh.ops.triangulate(bm, faces=bm.faces[:])
    bm.to_mesh(core_obj.data)
    bm.free()
    core_obj.data.update()
    return core_obj


# ---------------------------------------------------------------------------
# UV Unwrapping, Ray-Traced AO + Curvature + Seamless 3D Mutant Skin Baking
# ---------------------------------------------------------------------------
def unwrap_mesh(obj: bpy.types.Object) -> None:
    bpy.context.view_layer.objects.active = obj
    obj.select_set(True)
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.uv.smart_project(angle_limit=math.radians(66.0), island_margin=0.010, scale_to_bounds=False)
    bpy.ops.uv.pack_islands(rotate=True, scale=True, margin=0.008)
    bpy.ops.object.mode_set(mode="OBJECT")


def compute_vertex_ao_and_curvature(bm: bmesh.types.BMesh) -> tuple[np.ndarray, np.ndarray]:
    bm.verts.ensure_lookup_table()
    bm.faces.ensure_lookup_table()
    bm.normal_update()
    bvh = BVHTree.FromBMesh(bm, epsilon=1e-5)

    n_verts = len(bm.verts)
    ao = np.ones(n_verts, dtype=np.float32)
    curv = np.zeros(n_verts, dtype=np.float32)

    n_rays = 28
    local_dirs = []
    golden = math.pi * (3.0 - math.sqrt(5.0))
    for k in range(n_rays):
        z = (k + 0.5) / n_rays
        r = math.sqrt(max(0.0, 1.0 - z * z))
        phi = k * golden
        local_dirs.append(Vector((r * math.cos(phi), r * math.sin(phi), z)))

    max_dist = 0.42
    for i, v in enumerate(bm.verts):
        n = v.normal
        if n.length_squared < 1e-10:
            n = Vector((0.0, 1.0, 0.0))
        up = Vector((0.0, 1.0, 0.0)) if abs(n.y) < 0.9 else Vector((1.0, 0.0, 0.0))
        t1 = n.cross(up).normalized()
        t2 = n.cross(t1).normalized()

        origin = v.co + n * 0.0022
        occ = 0.0
        for ld in local_dirs:
            d = t1 * ld.x + t2 * ld.y + n * ld.z
            hit_loc, _hit_norm, _hit_idx, hit_dist = bvh.ray_cast(origin, d, max_dist)
            if hit_loc is not None:
                occ += 1.0 - (hit_dist / max_dist) ** 0.75
        ao[i] = max(0.06, 1.0 - (occ / n_rays) * 0.94)

        if v.link_edges:
            acc = 0.0
            for e in v.link_edges:
                other = e.other_vert(v)
                diff = other.co - v.co
                elen = diff.length
                if elen > 1e-6:
                    acc += -n.dot(diff) / elen
            curv[i] = max(-1.0, min(1.0, (acc / len(v.link_edges)) * 2.6))

    return ao, curv


def bake_mutant_skin(
    bm: bmesh.types.BMesh,
    mat_layer,
    uv_layer,
    vert_ao: np.ndarray,
    vert_curv: np.ndarray,
    tex_size: int,
    mature: bool,
) -> np.ndarray:
    w = h = tex_size
    pos_buf = np.zeros((h, w, 3), dtype=np.float32)
    norm_buf = np.zeros((h, w, 3), dtype=np.float32)
    ao_buf = np.ones((h, w), dtype=np.float32)
    curv_buf = np.zeros((h, w), dtype=np.float32)
    mat_buf = np.zeros((h, w), dtype=np.int32)
    valid = np.zeros((h, w), dtype=bool)

    bm.faces.ensure_lookup_table()
    for f in bm.faces:
        if len(f.loops) != 3:
            continue
        l0, l1, l2 = f.loops[0], f.loops[1], f.loops[2]
        uv0, uv1, uv2 = l0[uv_layer].uv, l1[uv_layer].uv, l2[uv_layer].uv

        x0, y0 = uv0.x * w - 0.5, uv0.y * h - 0.5
        x1, y1 = uv1.x * w - 0.5, uv1.y * h - 0.5
        x2, y2 = uv2.x * w - 0.5, uv2.y * h - 0.5

        ix0 = max(0, int(math.floor(min(x0, x1, x2))) - 1)
        ix1 = min(w - 1, int(math.ceil(max(x0, x1, x2))) + 1)
        iy0 = max(0, int(math.floor(min(y0, y1, y2))) - 1)
        iy1 = min(h - 1, int(math.ceil(max(y0, y1, y2))) + 1)
        if ix0 > ix1 or iy0 > iy1:
            continue

        v0, v1, v2 = l0.vert, l1.vert, l2.vert
        p0, p1, p2 = np.array(v0.co, dtype=np.float32), np.array(v1.co, dtype=np.float32), np.array(v2.co, dtype=np.float32)
        n0, n1, n2 = np.array(v0.normal, dtype=np.float32), np.array(v1.normal, dtype=np.float32), np.array(v2.normal, dtype=np.float32)

        for b0, b1, b2, sx, sy in (
            (1.0 / 3.0, 1.0 / 3.0, 1.0 / 3.0, (x0 + x1 + x2) / 3.0, (y0 + y1 + y2) / 3.0),
            (1.0, 0.0, 0.0, x0, y0),
            (0.0, 1.0, 0.0, x1, y1),
            (0.0, 0.0, 1.0, x2, y2),
        ):
            px_i = max(0, min(w - 1, int(round(sx))))
            py_i = max(0, min(h - 1, int(round(sy))))
            if not valid[py_i, px_i]:
                pos_buf[py_i, px_i] = b0 * p0 + b1 * p1 + b2 * p2
                norm_buf[py_i, px_i] = b0 * n0 + b1 * n1 + b2 * n2
                ao_buf[py_i, px_i] = b0 * vert_ao[v0.index] + b1 * vert_ao[v1.index] + b2 * vert_ao[v2.index]
                curv_buf[py_i, px_i] = b0 * vert_curv[v0.index] + b1 * vert_curv[v1.index] + b2 * vert_curv[v2.index]
                mat_buf[py_i, px_i] = f[mat_layer]
                valid[py_i, px_i] = True

        denom = (y1 - y2) * (x0 - x2) + (x2 - x1) * (y0 - y2)
        if abs(denom) < 1e-8:
            continue
        inv_d = 1.0 / denom

        gx = np.arange(ix0, ix1 + 1, dtype=np.float32)[None, :]
        gy = np.arange(iy0, iy1 + 1, dtype=np.float32)[:, None]
        w0 = ((y1 - y2) * (gx - x2) + (x2 - x1) * (gy - y2)) * inv_d
        w1 = ((y2 - y0) * (gx - x2) + (x0 - x2) * (gy - y2)) * inv_d
        w2 = 1.0 - w0 - w1

        inside = (w0 >= -0.06) & (w1 >= -0.06) & (w2 >= -0.06)
        if not np.any(inside):
            continue

        cw0 = np.clip(w0, 0.0, 1.0)
        cw1 = np.clip(w1, 0.0, 1.0)
        cw2 = np.clip(w2, 0.0, 1.0)
        csum = np.maximum(1e-6, cw0 + cw1 + cw2)
        cw0 /= csum
        cw1 /= csum
        cw2 /= csum

        sub_valid = valid[iy0 : iy1 + 1, ix0 : ix1 + 1]
        strict_inside = (w0 >= 0.0) & (w1 >= 0.0) & (w2 >= 0.0)
        write_mask = strict_inside | (inside & ~sub_valid)
        if not np.any(write_mask):
            continue

        p_interp = cw0[:, :, None] * p0 + cw1[:, :, None] * p1 + cw2[:, :, None] * p2
        n_interp = cw0[:, :, None] * n0 + cw1[:, :, None] * n1 + cw2[:, :, None] * n2
        ao_interp = cw0 * vert_ao[v0.index] + cw1 * vert_ao[v1.index] + cw2 * vert_ao[v2.index]
        cv_interp = cw0 * vert_curv[v0.index] + cw1 * vert_curv[v1.index] + cw2 * vert_curv[v2.index]

        pos_buf[iy0 : iy1 + 1, ix0 : ix1 + 1][write_mask] = p_interp[write_mask]
        norm_buf[iy0 : iy1 + 1, ix0 : ix1 + 1][write_mask] = n_interp[write_mask]
        ao_buf[iy0 : iy1 + 1, ix0 : ix1 + 1][write_mask] = ao_interp[write_mask]
        curv_buf[iy0 : iy1 + 1, ix0 : ix1 + 1][write_mask] = cv_interp[write_mask]
        mat_buf[iy0 : iy1 + 1, ix0 : ix1 + 1][write_mask] = f[mat_layer]
        sub_valid[write_mask] = True

    px, py, pz = pos_buf[:, :, 0], pos_buf[:, :, 1], pos_buf[:, :, 2]

    fbm_med = fbm3_np(px * 7.5, py * 7.5, pz * 7.5, octaves=4)
    fbm_fine = fbm3_np(px * 32.0, py * 32.0, pz * 32.0, octaves=3)
    capillaries = np.clip((ridged3_np(px * 13.0, py * 13.0, pz * 13.0, octaves=3) - 0.38) * 3.0, 0.0, 1.0) ** 1.8
    muscle_fibers = 0.5 + 0.5 * np.sin(py * 42.0 + px * 24.0 - pz * 16.0 + fbm_med * 2.6)

    rgb = np.zeros((h, w, 3), dtype=np.float32)
    height = np.full((h, w), 0.5, dtype=np.float32)
    glow = np.zeros((h, w), dtype=np.uint32)

    if mature:
        # A-07 Mature Brute Mutant: pallid necrotic grey-olive hide, raw livid crimson muscle & calcified bone scars
        c_deep = np.array([0.075, 0.082, 0.068], dtype=np.float32)
        c_muscle = np.array([0.26, 0.055, 0.058], dtype=np.float32)
        c_hide = np.array([0.23, 0.27, 0.20], dtype=np.float32)
        c_scar = np.array([0.48, 0.49, 0.40], dtype=np.float32)

        musc_w = np.clip((0.56 - ao_buf) * 1.7 + 0.52 * capillaries * smoothstep_np(0.28, -0.25, curv_buf), 0.0, 0.88)
        base_body = c_deep[None, None, :] * (1.0 - musc_w[:, :, None]) + c_muscle[None, None, :] * musc_w[:, :, None]

        hide_w = np.clip(0.38 + 0.30 * muscle_fibers + 0.26 * fbm_med, 0.0, 1.0) * smoothstep_np(0.14, 0.76, ao_buf)
        base_body = base_body * (1.0 - hide_w[:, :, None]) + c_hide[None, None, :] * hide_w[:, :, None]

        scar_w = np.clip(smoothstep_np(0.06, 0.54, curv_buf) * (0.62 + 0.38 * fbm_med) * smoothstep_np(0.25, 0.86, ao_buf), 0.0, 0.90)
        body_col = base_body * (1.0 - scar_w[:, :, None]) + c_scar[None, None, :] * scar_w[:, :, None]
        body_h = 0.44 + 0.22 * muscle_fibers + 0.20 * capillaries + 0.14 * fbm_fine
    else:
        # A-08 Juvenile Feral Ghoul Mutant: mottled bruised ash-lavender skin, purple-crimson veins & pale bone ridges
        sac_w = smoothstep_np(0.08, -0.06, py) * smoothstep_np(-0.34, -0.18, py) * smoothstep_np(-0.04, 0.08, pz)

        c_flesh_deep = np.array([0.14, 0.052, 0.095], dtype=np.float32)
        c_flesh_mid = np.array([0.37, 0.28, 0.34], dtype=np.float32)
        c_bone_pale = np.array([0.58, 0.52, 0.48], dtype=np.float32)
        c_vein = np.array([0.21, 0.024, 0.070], dtype=np.float32)

        t_mid = np.clip(0.40 + 0.35 * fbm_med + 0.20 * muscle_fibers, 0.0, 1.0) * smoothstep_np(0.12, 0.72, ao_buf)
        base_body = c_flesh_deep[None, None, :] * (1.0 - t_mid[:, :, None]) + c_flesh_mid[None, None, :] * t_mid[:, :, None]

        bone_w = np.clip(smoothstep_np(0.06, 0.50, curv_buf) * smoothstep_np(0.25, 0.85, ao_buf), 0.0, 0.86)
        base_body = base_body * (1.0 - bone_w[:, :, None]) + c_bone_pale[None, None, :] * bone_w[:, :, None]

        vein_strength = capillaries * (0.48 + 0.42 * sac_w) * (1.0 - 0.35 * bone_w)
        body_col = base_body * (1.0 - vein_strength[:, :, None]) + c_vein[None, None, :] * vein_strength[:, :, None]
        body_h = 0.45 + 0.20 * muscle_fibers + 0.23 * vein_strength + 0.12 * fbm_fine

    m = mat_buf == MAT_BODY
    rgb[m] = body_col[m]
    height[m] = body_h[m]

    # 1. Erupted Calcified Osteoderm Spikes & Dorsal Bone Thorns
    m = mat_buf == MAT_EXO_CHITIN
    exo_lo = np.array([0.19, 0.17, 0.13] if mature else [0.22, 0.16, 0.18], dtype=np.float32)
    exo_hi = np.array([0.65, 0.60, 0.48] if mature else [0.62, 0.56, 0.50], dtype=np.float32)
    t_exo = np.clip(0.30 + 0.30 * fbm_med + 0.52 * smoothstep_np(-0.05, 0.55, curv_buf), 0.0, 1.0)
    rgb[m] = (exo_lo[None, None, :] * (1.0 - t_exo[:, :, None]) + exo_hi[None, None, :] * t_exo[:, :, None])[m]
    height[m] = (0.50 + 0.30 * t_exo + 0.12 * fbm_fine)[m]

    # 2. Surgical Steel Restraint Collars & Nutrient Catheter Hoses
    m = mat_buf == MAT_CONDUIT
    rings = 0.5 + 0.5 * np.sin((px * 18.0 + py * 46.0 + pz * 28.0) * 2.4)
    cond_lo = np.array([0.055, 0.062, 0.068], dtype=np.float32)
    cond_hi = np.array([0.30, 0.33, 0.35], dtype=np.float32)
    t_cond = np.clip(0.24 + 0.46 * rings + 0.34 * smoothstep_np(0.0, 0.5, curv_buf), 0.0, 1.0)
    rgb[m] = (cond_lo[None, None, :] * (1.0 - t_cond[:, :, None]) + cond_hi[None, None, :] * t_cond[:, :, None])[m]
    height[m] = (0.34 + 0.48 * rings + 0.08 * fbm_fine)[m]

    # 3. Bone-Ivory Fangs & Hooked Claw Talons
    m = mat_buf == MAT_CHROME_TIP
    tip_lo = np.array([0.24, 0.21, 0.17], dtype=np.float32)
    tip_hi = np.array([0.78, 0.74, 0.64], dtype=np.float32)
    t_tip = np.clip(0.45 + 0.25 * fbm_fine + 0.38 * smoothstep_np(0.0, 0.55, curv_buf), 0.0, 1.0)
    rgb[m] = (tip_lo[None, None, :] * (1.0 - t_tip[:, :, None]) + tip_hi[None, None, :] * t_tip[:, :, None])[m]
    height[m] = (0.60 + 0.24 * fbm_fine)[m]

    # 4. Arterial Life-Support Umbilical Bio-Cable
    m = mat_buf == MAT_UMBILICAL
    umb_lo = np.array([0.095, 0.022, 0.028], dtype=np.float32)
    umb_hi = np.array([0.33, 0.075, 0.090], dtype=np.float32)
    t_umb = np.clip(0.28 + 0.48 * capillaries + 0.28 * smoothstep_np(0.0, 0.5, curv_buf), 0.0, 1.0)
    rgb[m] = (umb_lo[None, None, :] * (1.0 - t_umb[:, :, None]) + umb_hi[None, None, :] * t_umb[:, :, None])[m]
    height[m] = (0.42 + 0.38 * capillaries + 0.10 * fbm_fine)[m]

    cavity_shade = np.clip(0.26 + 0.74 * ao_buf, 0.14, 1.0) * np.clip(1.0 + 0.18 * curv_buf, 0.76, 1.15)
    rgb *= cavity_shade[:, :, None]

    # 5. Bioluminescent Mutated Eyes & Mutagen Pustules (fullbright bit 31 = 1)
    m = mat_buf == MAT_BIO_GLOW
    rgb[m] = np.array([0.32, 0.96, 0.34] if mature else [0.98, 0.42, 0.12], dtype=np.float32)
    height[m] = 0.84
    glow[m] = np.uint32(1)

    for _ in range(16):
        empty = ~valid
        if not np.any(empty):
            break
        acc_rgb = np.zeros_like(rgb)
        acc_h = np.zeros_like(height)
        acc_cnt = np.zeros((h, w), dtype=np.float32)
        for dy in (-1, 0, 1):
            for dx in (-1, 0, 1):
                if dx == 0 and dy == 0:
                    continue
                s_valid = np.roll(np.roll(valid, dy, axis=0), dx, axis=1)
                s_rgb = np.roll(np.roll(rgb, dy, axis=0), dx, axis=1)
                s_h = np.roll(np.roll(height, dy, axis=0), dx, axis=1)
                mask = empty & s_valid
                acc_rgb[mask] += s_rgb[mask]
                acc_h[mask] += s_h[mask]
                acc_cnt[mask] += 1.0
        fill = empty & (acc_cnt > 0.0)
        rgb[fill] = acc_rgb[fill] / acc_cnt[fill, None]
        height[fill] = acc_h[fill] / acc_cnt[fill]
        valid[fill] = True

    if not np.all(valid):
        rgb[~valid] = np.array([0.12, 0.12, 0.11], dtype=np.float32)
        height[~valid] = 0.5

    srgb = np.clip(np.power(np.clip(rgb, 0.0, 1.0), 1.0 / 2.2) * 255.0 + 0.5, 0.0, 255.0).astype(np.uint32)
    h7 = np.clip(height * 127.0 + 0.5, 0.0, 127.0).astype(np.uint32)
    packed = srgb[:, :, 0] | (srgb[:, :, 1] << np.uint32(8)) | (srgb[:, :, 2] << np.uint32(16)) | (h7 << np.uint32(24)) | (glow << np.uint32(31))
    return packed.ravel()


# ---------------------------------------------------------------------------
# Export `.smdl` (`SMD1`) binary file
# ---------------------------------------------------------------------------
def export_smdl(obj: bpy.types.Object, out_path: pathlib.Path, tex_size: int, mature: bool) -> tuple[bytes, int, int]:
    unwrap_mesh(obj)

    bm = bmesh.new()
    bm.from_mesh(obj.data)
    bmesh.ops.triangulate(bm, faces=bm.faces[:])
    bm.verts.ensure_lookup_table()
    bm.faces.ensure_lookup_table()
    bm.normal_update()

    mat_layer = bm.faces.layers.int.get("mat_id")
    uv_layer = bm.loops.layers.uv.active
    if mat_layer is None or uv_layer is None:
        raise RuntimeError("Missing mat_id or active UV layer")

    vert_ao, vert_curv = compute_vertex_ao_and_curvature(bm)
    texels = bake_mutant_skin(bm, mat_layer, uv_layer, vert_ao, vert_curv, tex_size=tex_size, mature=mature)

    vert_map: dict[tuple[int, int, int], int] = {}
    positions: list[tuple[float, float, float]] = []
    normals: list[tuple[float, float, float]] = []
    uvs: list[tuple[int, int]] = []
    indices: list[int] = []

    for f in bm.faces:
        tri: list[int] = []
        p_co = [l.vert.co.copy() for l in f.loops]
        p_no = [l.vert.normal.copy() for l in f.loops]
        for l in f.loops:
            uv = l[uv_layer].uv
            qu = max(0, min(65535, int(round(uv.x * 65535.0))))
            qv = max(0, min(65535, int(round(uv.y * 65535.0))))
            key = (l.vert.index, qu, qv)
            idx = vert_map.get(key)
            if idx is None:
                idx = len(positions)
                vert_map[key] = idx
                co = l.vert.co
                no = l.vert.normal if l.vert.normal.length_squared >= 1e-10 else f.normal
                no = no.normalized()
                positions.append((float(co.x), float(co.y), float(co.z)))
                normals.append((float(no.x), float(no.y), float(no.z)))
                uvs.append((qu, qv))
            tri.append(idx)

        geom = (p_co[1] - p_co[0]).cross(p_co[2] - p_co[0])
        avg_n = p_no[0] + p_no[1] + p_no[2]
        if geom.dot(avg_n) < 0.0:
            tri[1], tri[2] = tri[2], tri[1]
        indices.extend(tri)

    bm.free()

    pos_arr = np.array(positions, dtype=np.float32)
    min_pt = pos_arr.min(axis=0)
    max_pt = pos_arr.max(axis=0)
    ext_pt = np.maximum(max_pt - min_pt, 1e-6)

    q_pos = np.clip(np.round((pos_arr - min_pt[None, :]) / ext_pt[None, :] * 65535.0), 0.0, 65535.0).astype(np.uint16)
    q_uv = np.array(uvs, dtype=np.uint16)
    norm_arr = np.array(normals, dtype=np.float32)
    norm_arr /= np.maximum(np.linalg.norm(norm_arr, axis=1, keepdims=True), 1e-8)
    q_norm = np.clip(np.round(norm_arr * 32767.0), -32767.0, 32767.0).astype(np.int16)

    v_count = len(positions)
    i_count = len(indices)

    vert_dtype = np.dtype([
        ("px", "<u2"), ("py", "<u2"), ("pz", "<u2"),
        ("u", "<u2"), ("v", "<u2"),
        ("nx", "<i2"), ("ny", "<i2"), ("nz", "<i2"),
    ])
    packed_verts = np.empty(v_count, dtype=vert_dtype)
    packed_verts["px"] = q_pos[:, 0]
    packed_verts["py"] = q_pos[:, 1]
    packed_verts["pz"] = q_pos[:, 2]
    packed_verts["u"] = q_uv[:, 0]
    packed_verts["v"] = q_uv[:, 1]
    packed_verts["nx"] = q_norm[:, 0]
    packed_verts["ny"] = q_norm[:, 1]
    packed_verts["nz"] = q_norm[:, 2]

    idx_arr = np.array(indices, dtype="<u2" if v_count <= 65535 else "<u4")
    tex_arr = texels.astype("<u4")

    raw_payload = packed_verts.tobytes() + idx_arr.tobytes() + tex_arr.tobytes()
    compressed = lz4_compress_block(raw_payload)
    use_compressed = len(compressed) < len(raw_payload)
    body = compressed if use_compressed else raw_payload
    comp_size = len(compressed) if use_compressed else 0

    header = struct.pack(
        "<4sIIIIffffffI",
        b"SMD1",
        v_count,
        i_count,
        tex_size,
        tex_size,
        float(min_pt[0]),
        float(min_pt[1]),
        float(min_pt[2]),
        float(ext_pt[0]),
        float(ext_pt[1]),
        float(ext_pt[2]),
        comp_size,
    )
    out_path.parent.mkdir(parents=True, exist_ok=True)
    out_path.write_bytes(header + body)
    print(
        f"Wrote {out_path.name}: {v_count} verts, {i_count // 3} tris, {tex_size}x{tex_size} skin, "
        f"{len(raw_payload) // 1024} KB -> {out_path.stat().st_size // 1024} KB "
        f"(bounds X[{min_pt[0]:.2f},{max_pt[0]:.2f}] Y[{min_pt[1]:.2f},{max_pt[1]:.2f}] Z[{min_pt[2]:.2f},{max_pt[2]:.2f}])"
    )
    return tex_arr.tobytes(), tex_size, v_count


def main() -> None:
    argv = sys.argv[sys.argv.index("--") + 1 :] if "--" in sys.argv else []
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", type=pathlib.Path, required=True, help="Target models directory (assets/models)")
    parser.add_argument("--tex-size", type=int, default=512)
    args = parser.parse_args(argv)

    a07 = build_specimen_a07()
    export_smdl(a07, args.output / "specimen_a07.smdl", tex_size=args.tex_size, mature=True)

    a08 = build_specimen_a08()
    export_smdl(a08, args.output / "specimen_a08.smdl", tex_size=args.tex_size, mature=False)


if __name__ == "__main__":
    main()
