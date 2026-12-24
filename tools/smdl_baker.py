"""Shared Blender 5.3+ sculpting, UV/AO/curvature baking, and `.smdl` (`SMD1`) export utilities."""

from __future__ import annotations

import math
import pathlib
import struct
from typing import Callable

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
    ht: dict[bytes, int] = {}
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
# 3D deterministic noise & math helpers in NumPy
# ---------------------------------------------------------------------------
def smoothstep_np(edge0, edge1, x: np.ndarray) -> np.ndarray:
    denom = edge1 - edge0
    t = np.clip((x - edge0) / np.where(np.abs(denom) < 1e-6, 1e-6, denom), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def mix_col(c0: np.ndarray, c1: np.ndarray, t: np.ndarray) -> np.ndarray:
    if c0.ndim == 1:
        c0 = c0[None, None, :]
    if c1.ndim == 1:
        c1 = c1[None, None, :]
    tc = np.clip(t, 0.0, 1.0)[:, :, None]
    return c0 * (1.0 - tc) + c1 * tc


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
    fx, fy, fz = x - ix, y - iy, z - iz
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


def new_metaball(name: str, resolution: float = 0.015) -> tuple[bpy.types.MetaBall, bpy.types.Object]:
    mb = bpy.data.metaballs.new(name)
    mb.resolution = resolution
    mb.threshold = 0.6
    obj = bpy.data.objects.new(name + "Obj", mb)
    bpy.context.collection.objects.link(obj)
    return mb, obj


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
        t2, t3 = t * t, t * t * t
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
    va, vb = Vector(a), Vector(b)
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


def remesh_metaball(
    mb_data: bpy.types.MetaBall,
    mb_obj: bpy.types.Object,
    voxel_size: float,
    target_faces: int,
    sculpt_fn: Callable[[np.ndarray, np.ndarray], np.ndarray] | None = None,
    smooth_iters: int = 2,
) -> bpy.types.Object:
    depsgraph = bpy.context.evaluated_depsgraph_get()
    eval_obj = mb_obj.evaluated_get(depsgraph)
    mesh_data = bpy.data.meshes.new_from_object(eval_obj)
    core_obj = bpy.data.objects.new("SculptCore", mesh_data)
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

    if sculpt_fn is not None:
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

    if smooth_iters > 0:
        smooth = core_obj.modifiers.new("Polish", "LAPLACIANSMOOTH")
        smooth.iterations = smooth_iters
        smooth.lambda_factor = 0.20
        bpy.ops.object.modifier_apply(modifier=smooth.name)

    curr_faces = len(core_obj.data.polygons)
    if curr_faces > target_faces:
        dec = core_obj.modifiers.new("Decimate", "DECIMATE")
        dec.decimate_type = "COLLAPSE"
        dec.ratio = max(0.06, target_faces / float(curr_faces))
        bpy.ops.object.modifier_apply(modifier=dec.name)

    for poly in core_obj.data.polygons:
        poly.use_smooth = True
    return core_obj


def sweep_tube(
    bm: bmesh.types.BMesh,
    mat_layer,
    control_pts: list[tuple[float, float, float]],
    r_start: float,
    r_end: float,
    mat_id: int,
    *,
    steps: int = 18,
    sides: int = 10,
    corrugation_amp: float = 0.0,
    corrugation_freq: float = 0.0,
    flatten: float = 1.0,
    up_hint: tuple[float, float, float] = (0.0, 1.0, 0.0),
    cap_start: bool = True,
    cap_end: bool = True,
    ridge_sharpness: float = 0.0,
    profile_fn: Callable[[float], float] | None = None,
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
        if profile_fn is not None:
            base_r = profile_fn(t_frac)
        else:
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

    if cap_start and rings and (profile_fn(0.0) if profile_fn else r_start) > 1e-4:
        r0_val = profile_fn(0.0) if profile_fn else r_start
        c0 = bm.verts.new(pts[0] - tangents[0] * (r0_val * 0.22))
        for j in range(sides):
            jn = (j + 1) % sides
            try:
                f = bm.faces.new((c0, rings[0][jn], rings[0][j]))
                f[mat_layer] = mat_id
                f.smooth = True
            except ValueError:
                pass

    if cap_end and rings and (profile_fn(1.0) if profile_fn else r_end) > 1e-4:
        r1_val = profile_fn(1.0) if profile_fn else r_end
        c1 = bm.verts.new(pts[-1] + tangents[-1] * (r1_val * 0.35))
        for j in range(sides):
            jn = (j + 1) % sides
            try:
                f = bm.faces.new((c1, rings[-1][j], rings[-1][jn]))
                f[mat_layer] = mat_id
                f.smooth = True
            except ValueError:
                pass


def add_lathe(
    bm: bmesh.types.BMesh,
    mat_layer,
    origin: tuple[float, float, float],
    axis: tuple[float, float, float],
    profile_zr: list[tuple[float, float]],
    mat_id: int,
    *,
    sides: int = 28,
    smooth_rings: bool = True,
) -> None:
    """Revolve a `(z_offset, radius)` profile around `axis` through `origin`."""
    ax = Vector(axis).normalized()
    ref = Vector((0.0, 1.0, 0.0)) if abs(ax.y) < 0.9 else Vector((1.0, 0.0, 0.0))
    u = ax.cross(ref).normalized()
    v = ax.cross(u).normalized()
    orig = Vector(origin)

    rings: list[list[bmesh.types.BMVert] | bmesh.types.BMVert] = []
    for z_off, rad in profile_zr:
        center = orig + ax * z_off
        if rad <= 1e-5:
            rings.append(bm.verts.new(center))
        else:
            ring = []
            for j in range(sides):
                ang = (j / sides) * math.tau
                ring.append(bm.verts.new(center + (u * math.cos(ang) + v * math.sin(ang)) * rad))
            rings.append(ring)

    for i in range(len(rings) - 1):
        r0, r1 = rings[i], rings[i + 1]
        if isinstance(r0, bmesh.types.BMVert) and isinstance(r1, list):
            for j in range(sides):
                jn = (j + 1) % sides
                try:
                    f = bm.faces.new((r0, r1[j], r1[jn]))
                    f[mat_layer] = mat_id
                    f.smooth = smooth_rings
                except ValueError:
                    pass
        elif isinstance(r0, list) and isinstance(r1, bmesh.types.BMVert):
            for j in range(sides):
                jn = (j + 1) % sides
                try:
                    f = bm.faces.new((r0[j], r0[jn], r1))
                    f[mat_layer] = mat_id
                    f.smooth = smooth_rings
                except ValueError:
                    pass
        elif isinstance(r0, list) and isinstance(r1, list):
            for j in range(sides):
                jn = (j + 1) % sides
                try:
                    f = bm.faces.new((r0[j], r1[j], r1[jn], r0[jn]))
                    f[mat_layer] = mat_id
                    f.smooth = smooth_rings
                except ValueError:
                    pass


def add_ellipsoid_mesh(
    bm: bmesh.types.BMesh,
    mat_layer,
    center: tuple[float, float, float],
    radii: tuple[float, float, float],
    mat_id: int,
    *,
    rot_euler: tuple[float, float, float] = (0.0, 0.0, 0.0),
    segments: int = 20,
    rings: int = 12,
) -> list[bmesh.types.BMVert]:
    mat = (
        Matrix.Translation(center)
        @ mathutils.Euler(rot_euler, "XYZ").to_matrix().to_4x4()
        @ Matrix.Diagonal((radii[0], radii[1], radii[2], 1.0))
    )
    ret = bmesh.ops.create_uvsphere(bm, u_segments=segments, v_segments=rings, radius=1.0, matrix=mat)
    verts = ret["verts"]
    vert_set = set(verts)
    for f in bm.faces:
        if all(v in vert_set for v in f.verts):
            f[mat_layer] = mat_id
            f.smooth = True
    return verts


def add_box_beveled(
    bm: bmesh.types.BMesh,
    mat_layer,
    center: tuple[float, float, float],
    size: tuple[float, float, float],
    mat_id: int,
    *,
    rot_euler: tuple[float, float, float] = (0.0, 0.0, 0.0),
    bevel: float = 0.015,
    segments: int = 2,
) -> None:
    tmp = bmesh.new()
    bmesh.ops.create_cube(tmp, size=1.0)
    bmesh.ops.scale(tmp, vec=size, verts=tmp.verts[:])
    if bevel > 0.0:
        bmesh.ops.bevel(tmp, geom=tmp.edges[:], offset=bevel, segments=segments, profile=0.5, affect="EDGES")
    mat = Matrix.Translation(center) @ mathutils.Euler(rot_euler, "XYZ").to_matrix().to_4x4()
    bmesh.ops.transform(tmp, matrix=mat, verts=tmp.verts[:])

    vmap = {v: bm.verts.new(v.co) for v in tmp.verts}
    for f in tmp.faces:
        try:
            nf = bm.faces.new([vmap[v] for v in f.verts])
            nf[mat_layer] = mat_id
            nf.smooth = segments > 1
        except ValueError:
            pass
    tmp.free()


def add_chain_3d(
    bm: bmesh.types.BMesh,
    mat_layer,
    start: tuple[float, float, float],
    end: tuple[float, float, float],
    links: int,
    link_radius: float,
    wire_radius: float,
    mat_id: int,
    *,
    sag: float = 0.0,
) -> None:
    """True 3D interlocking elongated torus chain links between `start` and `end`."""
    p0, p1 = Vector(start), Vector(end)
    for i in range(links):
        t = (i + 0.5) / max(1, links)
        p = p0.lerp(p1, t) + Vector((0.0, -4.0 * sag * t * (1.0 - t), 0.0))
        t_prev = max(0.0, t - 0.5 / links)
        t_next = min(1.0, t + 0.5 / links)
        pa = p0.lerp(p1, t_prev) + Vector((0.0, -4.0 * sag * t_prev * (1.0 - t_prev), 0.0))
        pb = p0.lerp(p1, t_next) + Vector((0.0, -4.0 * sag * t_next * (1.0 - t_next), 0.0))
        tang = (pb - pa).normalized() if (pb - pa).length > 1e-6 else Vector((0.0, 1.0, 0.0))
        ref = Vector((0.0, 0.0, 1.0)) if abs(tang.z) < 0.9 else Vector((1.0, 0.0, 0.0))
        side_a = tang.cross(ref).normalized()
        side_b = tang.cross(side_a).normalized()
        normal_plane = side_a if (i % 2 == 0) else side_b
        across = tang.cross(normal_plane).normalized()

        # Closedstadium/oval torus link
        n_loop = 12
        n_sect = 7
        loop_centers = []
        loop_tangents = []
        elong = link_radius * 1.45
        for k in range(n_loop):
            ang = (k / n_loop) * math.tau
            ca, sa = math.cos(ang), math.sin(ang)
            loop_centers.append(p + tang * (ca * elong) + across * (sa * link_radius * 0.78))
            loop_tangents.append((-tang * (sa * elong) + across * (ca * link_radius * 0.78)).normalized())

        rings = []
        for k in range(n_loop):
            lc = loop_centers[k]
            lt = loop_tangents[k]
            inward = normal_plane.cross(lt).normalized()
            ring = []
            for j in range(n_sect):
                phi = (j / n_sect) * math.tau
                ring.append(bm.verts.new(lc + (normal_plane * math.cos(phi) + inward * math.sin(phi)) * wire_radius))
            rings.append(ring)

        for k in range(n_loop):
            kn = (k + 1) % n_loop
            for j in range(n_sect):
                jn = (j + 1) % n_sect
                try:
                    f = bm.faces.new((rings[k][j], rings[kn][j], rings[kn][jn], rings[k][jn]))
                    f[mat_layer] = mat_id
                    f.smooth = True
                except ValueError:
                    pass


# ---------------------------------------------------------------------------
# Fast UV Unwrap + Ray-Traced AO + Vectorized Curvature + Custom Shader Baking
# ---------------------------------------------------------------------------
def unwrap_object(obj: bpy.types.Object) -> None:
    bpy.context.view_layer.objects.active = obj
    obj.select_set(True)
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.uv.smart_project(angle_limit=math.radians(66.0), island_margin=0.010, scale_to_bounds=False)
    bpy.ops.uv.pack_islands(rotate=True, scale=True, margin=0.008)
    bpy.ops.object.mode_set(mode="OBJECT")


def compute_ao_and_curvature(bm: bmesh.types.BMesh, max_ao_dist: float = 0.55) -> tuple[np.ndarray, np.ndarray]:
    bm.verts.ensure_lookup_table()
    bm.faces.ensure_lookup_table()
    bm.edges.ensure_lookup_table()
    bm.normal_update()
    bvh = BVHTree.FromBMesh(bm, epsilon=1e-5)

    n_verts = len(bm.verts)
    ao = np.ones(n_verts, dtype=np.float32)

    n_rays = 18
    local_dirs = []
    golden = math.pi * (3.0 - math.sqrt(5.0))
    for k in range(n_rays):
        z = (k + 0.5) / n_rays
        r = math.sqrt(max(0.0, 1.0 - z * z))
        phi = k * golden
        local_dirs.append(Vector((r * math.cos(phi), r * math.sin(phi), z)))

    coords = np.empty((n_verts, 3), dtype=np.float32)
    norms = np.empty((n_verts, 3), dtype=np.float32)
    for i, v in enumerate(bm.verts):
        co = v.co
        n = v.normal
        if n.length_squared < 1e-10:
            n = Vector((0.0, 1.0, 0.0))
        coords[i] = (co.x, co.y, co.z)
        norms[i] = (n.x, n.y, n.z)

        up = Vector((0.0, 1.0, 0.0)) if abs(n.y) < 0.9 else Vector((1.0, 0.0, 0.0))
        t1 = n.cross(up).normalized()
        t2 = n.cross(t1).normalized()
        origin = co + n * (max_ao_dist * 0.0045)
        occ = 0.0
        for ld in local_dirs:
            d = t1 * ld.x + t2 * ld.y + n * ld.z
            hit_loc, _hn, _hi, hit_dist = bvh.ray_cast(origin, d, max_ao_dist)
            if hit_loc is not None:
                occ += 1.0 - (hit_dist / max_ao_dist) ** 0.75
        ao[i] = max(0.08, 1.0 - (occ / n_rays) * 0.92)

    # Vectorized 1-ring mean curvature
    curv = np.zeros(n_verts, dtype=np.float32)
    deg = np.zeros(n_verts, dtype=np.float32)
    if bm.edges:
        e_idx = np.array([(e.verts[0].index, e.verts[1].index) for e in bm.edges], dtype=np.int32)
        i0, i1 = e_idx[:, 0], e_idx[:, 1]
        diff = coords[i1] - coords[i0]
        elen = np.maximum(np.linalg.norm(diff, axis=1), 1e-6)
        unit = diff / elen[:, None]
        c0 = -np.sum(norms[i0] * unit, axis=1)
        c1 = np.sum(norms[i1] * unit, axis=1)
        np.add.at(curv, i0, c0)
        np.add.at(curv, i1, c1)
        np.add.at(deg, i0, 1.0)
        np.add.at(deg, i1, 1.0)
        mask = deg > 0
        curv[mask] = np.clip((curv[mask] / deg[mask]) * 2.5, -1.0, 1.0)

    return ao, curv


ShaderFn = Callable[
    [np.ndarray, np.ndarray, np.ndarray, np.ndarray, np.ndarray],
    tuple[np.ndarray, np.ndarray, np.ndarray],
]


def bake_skin_atlas(
    bm: bmesh.types.BMesh,
    mat_layer,
    uv_layer,
    vert_ao: np.ndarray,
    vert_curv: np.ndarray,
    tex_size: int,
    shader_fn: ShaderFn,
) -> np.ndarray:
    w = h = tex_size
    pos_buf = np.zeros((h, w, 3), dtype=np.float32)
    norm_buf = np.zeros((h, w, 3), dtype=np.float32)
    ao_buf = np.ones((h, w), dtype=np.float32)
    curv_buf = np.zeros((h, w), dtype=np.float32)
    mat_buf = np.zeros((h, w), dtype=np.int32)
    valid = np.zeros((h, w), dtype=bool)

    v_co = np.array([(v.co.x, v.co.y, v.co.z) for v in bm.verts], dtype=np.float32)
    v_no = np.array([(v.normal.x, v.normal.y, v.normal.z) for v in bm.verts], dtype=np.float32)

    bm.faces.ensure_lookup_table()
    for f in bm.faces:
        if len(f.loops) != 3:
            continue
        l0, l1, l2 = f.loops[0], f.loops[1], f.loops[2]
        uv0, uv1, uv2 = l0[uv_layer].uv, l1[uv_layer].uv, l2[uv_layer].uv
        x0, y0 = uv0.x * w - 0.5, uv0.y * h - 0.5
        x1, y1 = uv1.x * w - 0.5, uv1.y * h - 0.5
        x2, y2 = uv2.x * w - 0.5, uv2.y * h - 0.5

        i0, i1, i2 = l0.vert.index, l1.vert.index, l2.vert.index
        p0, p1, p2 = v_co[i0], v_co[i1], v_co[i2]
        n0, n1, n2 = v_no[i0], v_no[i1], v_no[i2]
        f_mat = f[mat_layer]

        # Guarantee sub-texel micro-islands always seed their centroid + 3 UV corners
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
                ao_buf[py_i, px_i] = b0 * vert_ao[i0] + b1 * vert_ao[i1] + b2 * vert_ao[i2]
                curv_buf[py_i, px_i] = b0 * vert_curv[i0] + b1 * vert_curv[i1] + b2 * vert_curv[i2]
                mat_buf[py_i, px_i] = f_mat
                valid[py_i, px_i] = True

        ix0 = max(0, int(math.floor(min(x0, x1, x2))) - 1)
        ix1 = min(w - 1, int(math.ceil(max(x0, x1, x2))) + 1)
        iy0 = max(0, int(math.floor(min(y0, y1, y2))) - 1)
        iy1 = min(h - 1, int(math.ceil(max(y0, y1, y2))) + 1)
        if ix0 > ix1 or iy0 > iy1:
            continue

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

        sub_valid = valid[iy0 : iy1 + 1, ix0 : ix1 + 1]
        strict_inside = (w0 >= 0.0) & (w1 >= 0.0) & (w2 >= 0.0)
        write_mask = strict_inside | (inside & ~sub_valid)
        if not np.any(write_mask):
            continue

        cw0 = np.clip(w0, 0.0, 1.0)
        cw1 = np.clip(w1, 0.0, 1.0)
        cw2 = np.clip(w2, 0.0, 1.0)
        csum = np.maximum(1e-6, cw0 + cw1 + cw2)
        cw0 /= csum
        cw1 /= csum
        cw2 /= csum

        p_interp = cw0[:, :, None] * p0 + cw1[:, :, None] * p1 + cw2[:, :, None] * p2
        n_interp = cw0[:, :, None] * n0 + cw1[:, :, None] * n1 + cw2[:, :, None] * n2
        ao_interp = cw0 * vert_ao[i0] + cw1 * vert_ao[i1] + cw2 * vert_ao[i2]
        cv_interp = cw0 * vert_curv[i0] + cw1 * vert_curv[i1] + cw2 * vert_curv[i2]

        pos_buf[iy0 : iy1 + 1, ix0 : ix1 + 1][write_mask] = p_interp[write_mask]
        norm_buf[iy0 : iy1 + 1, ix0 : ix1 + 1][write_mask] = n_interp[write_mask]
        ao_buf[iy0 : iy1 + 1, ix0 : ix1 + 1][write_mask] = ao_interp[write_mask]
        curv_buf[iy0 : iy1 + 1, ix0 : ix1 + 1][write_mask] = cv_interp[write_mask]
        mat_buf[iy0 : iy1 + 1, ix0 : ix1 + 1][write_mask] = f_mat
        sub_valid[write_mask] = True

    rgb, height, glow = shader_fn(pos_buf, norm_buf, ao_buf, curv_buf, mat_buf)

    # Dilate valid UV island borders across empty gutter texels for seam-free 4x4 B-spline taps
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
        rgb[~valid] = np.array([0.08, 0.08, 0.08], dtype=np.float32)
        height[~valid] = 0.5

    srgb = np.clip(np.power(np.clip(rgb, 0.0, 1.0), 1.0 / 2.2) * 255.0 + 0.5, 0.0, 255.0).astype(np.uint32)
    h7 = np.clip(height * 127.0 + 0.5, 0.0, 127.0).astype(np.uint32)
    packed = (
        srgb[:, :, 0]
        | (srgb[:, :, 1] << np.uint32(8))
        | (srgb[:, :, 2] << np.uint32(16))
        | (h7 << np.uint32(24))
        | (glow.astype(np.uint32) << np.uint32(31))
    )
    return packed.ravel()


def finalize_bmesh_to_object(bm: bmesh.types.BMesh, name: str) -> bpy.types.Object:
    bmesh.ops.triangulate(bm, faces=bm.faces[:])
    me = bpy.data.meshes.new(name + "Mesh")
    bm.to_mesh(me)
    bm.free()
    me.update()
    obj = bpy.data.objects.new(name, me)
    bpy.context.collection.objects.link(obj)
    return obj


def export_smdl_object(
    obj: bpy.types.Object,
    out_path: pathlib.Path,
    tex_size: int,
    shader_fn: ShaderFn,
    max_ao_dist: float = 0.55,
) -> bytes:
    unwrap_object(obj)

    bm = bmesh.new()
    bm.from_mesh(obj.data)
    bmesh.ops.triangulate(bm, faces=bm.faces[:])
    bm.verts.ensure_lookup_table()
    bm.faces.ensure_lookup_table()
    bm.normal_update()

    mat_layer = bm.faces.layers.int.get("mat_id")
    uv_layer = bm.loops.layers.uv.active
    if mat_layer is None or uv_layer is None:
        raise RuntimeError(f"Missing mat_id or active UV layer on {obj.name}")

    vert_ao, vert_curv = compute_ao_and_curvature(bm, max_ao_dist=max_ao_dist)
    texels = bake_skin_atlas(bm, mat_layer, uv_layer, vert_ao, vert_curv, tex_size=tex_size, shader_fn=shader_fn)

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
    return tex_arr.tobytes()


def bake_shirt_mask(
    bm: bmesh.types.BMesh,
    mat_layer,
    uv_layer,
    tex_size: int,
    shirt_mat_ids: set[int],
) -> np.ndarray:
    h = w = tex_size
    mask_buf = np.zeros((h, w), dtype=np.float32)
    valid = np.zeros((h, w), dtype=bool)
    for f in bm.faces:
        if len(f.loops) != 3:
            continue
        val = 1.0 if int(f[mat_layer]) in shirt_mat_ids else 0.0
        l0, l1, l2 = f.loops[0], f.loops[1], f.loops[2]
        uv0, uv1, uv2 = l0[uv_layer].uv, l1[uv_layer].uv, l2[uv_layer].uv
        x0, y0 = uv0.x * w, uv0.y * h
        x1, y1 = uv1.x * w, uv1.y * h
        x2, y2 = uv2.x * w, uv2.y * h
        for sx, sy in ((x0, y0), (x1, y1), (x2, y2), ((x0 + x1 + x2) / 3.0, (y0 + y1 + y2) / 3.0)):
            ix = max(0, min(w - 1, int(sx)))
            iy = max(0, min(h - 1, int(sy)))
            if not valid[iy, ix]:
                mask_buf[iy, ix] = val
                valid[iy, ix] = True
        ix0 = max(0, int(math.floor(min(x0, x1, x2))) - 1)
        ix1 = min(w - 1, int(math.ceil(max(x0, x1, x2))) + 1)
        iy0 = max(0, int(math.floor(min(y0, y1, y2))) - 1)
        iy1 = min(h - 1, int(math.ceil(max(y0, y1, y2))) + 1)
        if ix0 > ix1 or iy0 > iy1:
            continue
        denom = (y1 - y2) * (x0 - x2) + (x2 - x1) * (y0 - y2)
        if abs(denom) < 1e-8:
            continue
        inv_d = 1.0 / denom
        gx = np.arange(ix0, ix1 + 1, dtype=np.float32) + 0.5
        gy = np.arange(iy0, iy1 + 1, dtype=np.float32) + 0.5
        px, py = np.meshgrid(gx, gy)
        w0 = ((y1 - y2) * (px - x2) + (x2 - x1) * (py - y2)) * inv_d
        w1 = ((y2 - y0) * (px - x2) + (x0 - x2) * (py - y2)) * inv_d
        w2 = 1.0 - w0 - w1
        inside = (w0 >= -0.02) & (w1 >= -0.02) & (w2 >= -0.02)
        if not np.any(inside):
            continue
        sub_v = valid[iy0 : iy1 + 1, ix0 : ix1 + 1]
        strict = (w0 >= 0.0) & (w1 >= 0.0) & (w2 >= 0.0)
        wm = strict | (inside & (~sub_v))
        mask_buf[iy0 : iy1 + 1, ix0 : ix1 + 1][wm] = val
        sub_v[wm] = True

    for _ in range(12):
        empty = ~valid
        if not np.any(empty):
            break
        acc = np.zeros_like(mask_buf)
        cnt = np.zeros_like(mask_buf)
        for dy in (-1, 0, 1):
            for dx in (-1, 0, 1):
                if dx == 0 and dy == 0:
                    continue
                sv = np.roll(np.roll(valid, dy, axis=0), dx, axis=1)
                sm = np.roll(np.roll(mask_buf, dy, axis=0), dx, axis=1)
                m = empty & sv
                acc[m] += sm[m]
                cnt[m] += 1.0
        fill = empty & (cnt > 0.0)
        mask_buf[fill] = acc[fill] / cnt[fill]
        valid[fill] = True
    return np.clip(np.round(mask_buf * 255.0), 0.0, 255.0).astype(np.uint8).ravel()


def export_smd2_animated(
    obj: bpy.types.Object,
    out_path: pathlib.Path,
    tex_size: int,
    shader_fn: ShaderFn,
    frame_count: int = 1,
    deform_fn: Callable[[int, np.ndarray, np.ndarray], tuple[np.ndarray, np.ndarray]] | None = None,
    coord_fn: Callable[[np.ndarray, np.ndarray], tuple[np.ndarray, np.ndarray]] | None = None,
    shirt_mat_ids: set[int] | None = None,
    max_ao_dist: float = 0.55,
    pre_unwrapped: bool = False,
) -> None:
    if not pre_unwrapped:
        unwrap_object(obj)

    bm = bmesh.new()
    bm.from_mesh(obj.data)
    bmesh.ops.triangulate(bm, faces=bm.faces[:])
    bm.verts.ensure_lookup_table()
    bm.faces.ensure_lookup_table()
    bm.normal_update()

    mat_layer = bm.faces.layers.int.get("mat_id")
    uv_layer = bm.loops.layers.uv.active
    if mat_layer is None or uv_layer is None:
        raise RuntimeError(f"Missing mat_id or active UV layer on {obj.name}")

    vert_ao, vert_curv = compute_ao_and_curvature(bm, max_ao_dist=max_ao_dist)
    texels = bake_skin_atlas(bm, mat_layer, uv_layer, vert_ao, vert_curv, tex_size=tex_size, shader_fn=shader_fn)
    shirt_mask = (
        bake_shirt_mask(bm, mat_layer, uv_layer, tex_size=tex_size, shirt_mat_ids=shirt_mat_ids)
        if shirt_mat_ids
        else None
    )

    vert_map: dict[tuple[int, int, int], int] = {}
    base_vert_idx: list[int] = []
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
                base_vert_idx.append(l.vert.index)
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

    rest_pos = np.array(positions, dtype=np.float32)
    rest_nrm = np.array(normals, dtype=np.float32)
    rest_nrm /= np.maximum(np.linalg.norm(rest_nrm, axis=1, keepdims=True), 1e-8)

    v_count = len(positions)
    i_count = len(indices)
    idx_arr = np.array(indices, dtype="<u2" if v_count <= 65535 else "<u4")
    tri_idx = idx_arr.reshape(-1, 3)

    all_pos: list[np.ndarray] = []
    all_nrm: list[np.ndarray] = []

    # Group split UV vertices by (canonical base vertex + quantized rest normal) so smooth surfaces stay seamless
    # across UV borders while intentional hard creases (> ~15 deg split normals) stay crisp on deformed frames.
    smooth_group_map: dict[tuple[int, int, int, int], int] = {}
    split_to_canon_list: list[int] = []
    for vi in range(v_count):
        rn = rest_nrm[vi]
        gkey = (base_vert_idx[vi], int(round(float(rn[0]) * 32.0)), int(round(float(rn[1]) * 32.0)), int(round(float(rn[2]) * 32.0)))
        gid = smooth_group_map.get(gkey)
        if gid is None:
            gid = len(smooth_group_map)
            smooth_group_map[gkey] = gid
        split_to_canon_list.append(gid)
    canon_count = len(smooth_group_map)
    split_to_canon = np.array(split_to_canon_list, dtype=np.int32)
    canon_tris = split_to_canon[tri_idx]

    for f_idx in range(frame_count):
        if deform_fn is not None:
            f_pos, f_nrm = deform_fn(f_idx, rest_pos, rest_nrm)
            f_pos = np.asarray(f_pos, dtype=np.float32)
            if f_nrm is None:
                # Fast smooth area-weighted vertex normal recomputation across canonical vertices
                c_pos = np.zeros((canon_count, 3), dtype=np.float32)
                c_pos[split_to_canon] = f_pos
                v0 = c_pos[canon_tris[:, 0]]
                v1 = c_pos[canon_tris[:, 1]]
                v2 = c_pos[canon_tris[:, 2]]
                fn = np.cross(v1 - v0, v2 - v0)
                c_nrm = np.zeros((canon_count, 3), dtype=np.float32)
                np.add.at(c_nrm, canon_tris[:, 0], fn)
                np.add.at(c_nrm, canon_tris[:, 1], fn)
                np.add.at(c_nrm, canon_tris[:, 2], fn)
                c_len = np.linalg.norm(c_nrm, axis=1, keepdims=True)
                c_nrm = np.where(c_len > 1e-8, c_nrm / np.maximum(c_len, 1e-8), np.array([[0.0, 1.0, 0.0]], dtype=np.float32))
                f_nrm = c_nrm[split_to_canon]
            else:
                f_nrm = np.asarray(f_nrm, dtype=np.float32)
                n_len = np.linalg.norm(f_nrm, axis=1, keepdims=True)
                f_nrm = np.where(n_len > 1e-8, f_nrm / np.maximum(n_len, 1e-8), rest_nrm)
        else:
            f_pos = rest_pos.copy()
            f_nrm = rest_nrm.copy()

        if coord_fn is not None:
            f_pos, f_nrm = coord_fn(f_pos, f_nrm)
            n_len = np.linalg.norm(f_nrm, axis=1, keepdims=True)
            f_nrm = np.where(n_len > 1e-8, f_nrm / np.maximum(n_len, 1e-8), np.array([[0.0, 1.0, 0.0]], dtype=np.float32))

        all_pos.append(f_pos.astype(np.float32, copy=False))
        all_nrm.append(f_nrm.astype(np.float32, copy=False))

    min_pt = np.min(np.stack([p.min(axis=0) for p in all_pos], axis=0), axis=0)
    max_pt = np.max(np.stack([p.max(axis=0) for p in all_pos], axis=0), axis=0)
    ext_pt = np.maximum(max_pt - min_pt, 1e-6)

    q_uv = np.array(uvs, dtype="<u2")
    tex_arr = texels.astype("<u4")

    frames_chunks: list[bytes] = []
    prev_q = np.zeros((v_count, 6), dtype=np.uint16)
    for f_idx in range(frame_count):
        qp = np.clip(np.round((all_pos[f_idx] - min_pt[None, :]) / ext_pt[None, :] * 65535.0), 0.0, 65535.0).astype(np.uint16)
        qn_i16 = np.clip(np.round(all_nrm[f_idx] * 32767.0), -32767.0, 32767.0).astype(np.int16)
        qn_u16 = qn_i16.view(np.uint16)
        cur_q = np.concatenate([qp, qn_u16], axis=1)
        delta_q = (cur_q - prev_q).astype("<u2")
        frames_chunks.append(delta_q.tobytes())
        prev_q = cur_q

    flags = 1 if shirt_mask is not None else 0
    raw_parts = [q_uv.tobytes(), idx_arr.tobytes(), tex_arr.tobytes()]
    if shirt_mask is not None:
        raw_parts.append(shirt_mask.tobytes())
    raw_parts.extend(frames_chunks)
    raw_payload = b"".join(raw_parts)

    compressed = lz4_compress_block(raw_payload)
    use_compressed = len(compressed) < len(raw_payload)
    body = compressed if use_compressed else raw_payload
    comp_size = len(compressed) if use_compressed else 0

    header = struct.pack(
        "<4sIIIIIIffffffI",
        b"SMD2",
        flags,
        v_count,
        i_count,
        frame_count,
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
        f"Wrote SMD2 {out_path.name}: {v_count} verts, {i_count // 3} tris, {frame_count} frames, "
        f"{tex_size}x{tex_size} skin, {len(raw_payload) // 1024} KB -> {out_path.stat().st_size // 1024} KB "
        f"(bounds X[{min_pt[0]:.2f},{max_pt[0]:.2f}] Y[{min_pt[1]:.2f},{max_pt[1]:.2f}] Z[{min_pt[2]:.2f},{max_pt[2]:.2f}])"
    )
