"""Build the 56-frame animated combat models for breached incubator mutants A-07, A-08 and A-09 (`SMD2` `.mdl` & `specimen_a09.smdl`)."""

from __future__ import annotations

import argparse
import math
import pathlib
import sys

import bmesh
import bpy
import numpy as np
from mathutils import Euler, Vector

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import smdl_baker as sb
import specimens as sp


def _rot_mat(rx: float, ry: float, rz: float) -> np.ndarray:
    m = Euler((rx, ry, rz), "XYZ").to_matrix()
    return np.array(m, dtype=np.float32)


def _segment_weight(pts: np.ndarray, a: np.ndarray, b: np.ndarray, radius: float) -> np.ndarray:
    ab = b - a
    denom = max(float(np.dot(ab, ab)), 1e-8)
    t = np.clip(np.sum((pts - a[None, :]) * ab[None, :], axis=1) / denom, 0.0, 1.0)
    proj = a[None, :] + t[:, None] * ab[None, :]
    dist2 = np.sum((pts - proj) ** 2, axis=1)
    return np.exp(-dist2 / max(radius * radius, 1e-6)).astype(np.float32)


class ArticulatedRig:
    """Fast smooth hierarchical bone skinning in NumPy (transforms both positions and normals seamlessly)."""

    def __init__(self, rest_pos: np.ndarray) -> None:
        self.bones: list[dict] = []
        self.index_by_name: dict[str, int] = {}
        self.rest_pos = rest_pos
        self.weights: np.ndarray | None = None

    def add_bone(
        self,
        name: str,
        parent: str | None,
        pivot: tuple[float, float, float],
        tip: tuple[float, float, float],
        radius: float,
        gain: float = 1.0,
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
        })

    def finalize_weights(self) -> None:
        raw = []
        for b in self.bones:
            w = _segment_weight(self.rest_pos, b["pivot"], b["tip"], b["radius"]) * b["gain"]
            raw.append(w)
        w_mat = np.stack(raw, axis=1)
        w_mat = w_mat ** 1.65
        w_sum = np.maximum(np.sum(w_mat, axis=1, keepdims=True), 1e-8)
        self.weights = (w_mat / w_sum).astype(np.float32)

    def evaluate(
        self,
        pos: np.ndarray,
        nrm: np.ndarray,
        rotations: dict[str, tuple[float, float, float]],
        translations: dict[str, tuple[float, float, float]] | None = None,
        ground_clamp: bool = True,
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
            m = world_m[p_idx] @ loc if p_idx >= 0 else loc
            world_m[idx] = m
            world_r[idx] = m[:3, :3]

        out_pos = np.zeros_like(pos, dtype=np.float32)
        out_nrm = np.zeros_like(nrm, dtype=np.float32)
        for idx in range(b_count):
            w = self.weights[:, idx : idx + 1]
            m = world_m[idx]
            r = world_r[idx]
            tp = (pos @ r.T) + m[:3, 3][None, :]
            tn = nrm @ r.T
            out_pos += w * tp
            out_nrm += w * tn

        if ground_clamp:
            min_y = float(out_pos[:, 1].min())
            if min_y < -0.015 or min_y > 0.025:
                out_pos[:, 1] -= min_y

        n_len = np.linalg.norm(out_nrm, axis=1, keepdims=True)
        out_nrm = np.where(n_len > 1e-8, out_nrm / np.maximum(n_len, 1e-8), nrm)
        return out_pos, out_nrm


def to_engine_coords(pos: np.ndarray, nrm: np.ndarray) -> tuple[np.ndarray, np.ndarray]:
    """Rotate (+X viewer-right, +Y up, +Z forward) -> (+X forward, +Y up, +Z right), det = +1."""
    ep = np.stack([pos[:, 2], pos[:, 1], -pos[:, 0]], axis=1)
    en = np.stack([nrm[:, 2], nrm[:, 1], -nrm[:, 0]], axis=1)
    return ep, en


# ---------------------------------------------------------------------------
# Combat Rest-Pose Sculpt for Mature Brute Mutant A-07 (feet on Y = 0, ~1.80m tall)
# ---------------------------------------------------------------------------
def build_a07_combat_mesh() -> bpy.types.Object:
    sb.reset_scene()
    mb, mb_obj = sb.new_metaball("A07CombatMeta", resolution=0.014)

    # 1. Compact Deformed Brachycephalic Mutant Skull (centered at Y = 1.56, Z = 0.18, zero rear dome!)
    sb.add_meta_ellipsoid(mb, (0.015, 1.56, 0.17), (0.128, 0.136, 0.148), rot_euler=(0.18, 0.0, -0.08), stiffness=2.0)
    sb.add_meta_ellipsoid(mb, (0.058, 1.62, 0.13), (0.094, 0.088, 0.098), stiffness=2.05)
    sb.add_meta_capsule(mb, (-0.085, 1.57, 0.28), (0.098, 1.58, 0.28), 0.040, stiffness=2.15)
    sb.add_meta_capsule(mb, (-0.048, 1.48, 0.23), (0.048, 1.48, 0.32), 0.070, stiffness=2.1)
    for s in (-1.0, 1.0):
        # Split cleft lower mandible halves & heavy jaw muscles
        sb.add_meta_capsule(mb, (s * 0.070, 1.44, 0.17), (s * 0.048, 1.35, 0.31), 0.046, stiffness=2.1)
        sb.add_meta_capsule(mb, (s * 0.096, 1.51, 0.18), (s * 0.082, 1.40, 0.25), 0.043, stiffness=2.1)
        sb.add_meta_ellipsoid(mb, (s * 0.056, 1.545, 0.295), (0.028, 0.024, 0.032), stiffness=2.3, negative=True)
    sb.add_meta_ellipsoid(mb, (0.090, 1.595, 0.265), (0.022, 0.020, 0.026), stiffness=2.3, negative=True)
    sb.add_meta_ellipsoid(mb, (0.0, 1.415, 0.315), (0.060, 0.048, 0.088), stiffness=2.45, negative=True)
    sb.add_meta_ellipsoid(mb, (0.0, 1.345, 0.325), (0.020, 0.044, 0.046), stiffness=2.4, negative=True)

    # 2. Hunched Trapezius Hump, Asymmetric Hypertrophied Right Shoulder & Barrel Torso
    sb.add_meta_capsule(mb, (0.0, 1.24, 0.01), (0.0, 1.48, 0.13), 0.098, stiffness=2.0)
    sb.add_meta_ellipsoid(mb, (0.068, 1.33, -0.07), (0.190, 0.168, 0.158), rot_euler=(0.25, 0.0, -0.18), stiffness=2.0)
    sb.add_meta_ellipsoid(mb, (-0.046, 1.28, -0.05), (0.145, 0.138, 0.138), stiffness=2.0)

    sb.add_meta_ellipsoid(mb, (0.015, 1.11, 0.05), (0.210, 0.220, 0.158), rot_euler=(0.16, 0.0, 0.0), stiffness=2.0)
    for s in (-1.0, 1.0):
        pec_scale = 1.16 if s > 0 else 0.94
        sb.add_meta_ellipsoid(mb, (s * 0.098, 1.16, 0.14), (0.096 * pec_scale, 0.080 * pec_scale, 0.074), stiffness=2.05)
    for i in range(5):
        ry = 1.15 - i * 0.052
        rw = 0.218 - i * 0.012
        for s in (-1.0, 1.0):
            sb.add_meta_curve(
                mb,
                [
                    (s * 0.04, ry + 0.01, -0.08),
                    (s * rw, ry, 0.04),
                    (s * (rw * 0.72), ry - 0.02, 0.16 - i * 0.006),
                ],
                0.022, 0.016, segs=4, stiffness=2.1,
            )

    sb.add_meta_capsule(mb, (0.0, 1.00, 0.01), (0.0, 0.65, -0.02), 0.120, stiffness=2.0)
    sb.add_meta_ellipsoid(mb, (0.0, 0.85, 0.16), (0.076, 0.095, 0.052), stiffness=2.1, negative=True)
    sb.add_meta_ellipsoid(mb, (0.0, 0.65, -0.03), (0.158, 0.114, 0.124), stiffness=2.0)
    for s in (-1.0, 1.0):
        sb.add_meta_capsule(mb, (s * 0.092, 0.71, 0.00), (s * 0.158, 0.63, 0.05), 0.046, stiffness=2.1)
    sb.add_meta_capsule(mb, (0.0, 0.87, 0.08), (-0.04, 0.83, 0.17), 0.046, stiffness=2.1)

    # 3. Asymmetric Mutated Bruiser Arms & 4-Fingered Clawed Hands
    hand_tips: list[tuple[float, Vector, Vector]] = []
    for s in (-1.0, 1.0):
        bulk = 1.22 if s > 0 else 0.96
        sh = (s * (0.265 if s > 0 else 0.238), 1.22 + (0.03 if s > 0 else 0.0), 0.01)
        el = (s * (0.43 if s > 0 else 0.39), 0.94, -0.07)
        wr = (s * 0.32, 0.79, 0.31)
        palm = (s * 0.275, 0.74, 0.38)

        sb.add_meta_capsule(mb, (s * 0.11, 1.24, 0.04), sh, 0.074 * bulk, stiffness=2.0)
        sb.add_meta_ellipsoid(mb, sh, (0.100 * bulk, 0.096 * bulk, 0.090 * bulk), stiffness=2.0)
        sb.add_meta_capsule(mb, sh, el, 0.070 * bulk, stiffness=2.0)
        sb.add_meta_capsule(mb, el, wr, 0.059 * bulk, stiffness=2.0)
        sb.add_meta_capsule(mb, wr, palm, 0.049 * bulk, stiffness=2.0)
        sb.add_meta_ellipsoid(mb, palm, (0.058 * bulk, 0.056, 0.042), stiffness=2.1)

        p_vec = Vector(palm)
        for idx, spread in enumerate((-0.044, -0.014, 0.014, 0.044)):
            knuckle = p_vec + Vector((spread * 0.88, -0.030, 0.032))
            pip = knuckle + Vector((spread * 0.42 - s * 0.020, -0.080 - 0.012 * (idx in (1, 2)), 0.072))
            dip = pip + Vector((-s * 0.038 + spread * 0.14, -0.068, 0.034))
            sb.add_meta_capsule(mb, tuple(p_vec), tuple(knuckle), 0.019 * bulk, stiffness=2.1)
            sb.add_meta_capsule(mb, tuple(knuckle), tuple(pip), 0.016 * bulk, stiffness=2.1)
            sb.add_meta_capsule(mb, tuple(pip), tuple(dip), 0.0135, stiffness=2.1)
            hand_tips.append((s, pip, dip))

        th_k = p_vec + Vector((-s * 0.046, 0.010, 0.020))
        th_d = th_k + Vector((-s * 0.054, -0.048, 0.054))
        sb.add_meta_capsule(mb, tuple(p_vec), tuple(th_k), 0.019 * bulk, stiffness=2.1)
        sb.add_meta_capsule(mb, tuple(th_k), tuple(th_d), 0.0145, stiffness=2.1)
        hand_tips.append((s, th_k, th_d))

    # 4. Heavy Muscular Grounded Mutant Legs (feet planted cleanly on Y = 0.04)
    foot_tips: list[tuple[Vector, Vector]] = []
    for s in (-1.0, 1.0):
        hip = (s * 0.145, 0.64, -0.02)
        knee = (s * 0.235, 0.37, 0.19)
        ank = (s * 0.190, 0.16, -0.09)
        foot = (s * 0.200, 0.045, 0.08)

        sb.add_meta_capsule(mb, (0.0, 0.65, -0.03), hip, 0.080, stiffness=2.0)
        sb.add_meta_capsule(mb, hip, knee, 0.088, stiffness=2.0)
        sb.add_meta_capsule(mb, knee, ank, 0.066, stiffness=2.0)
        sb.add_meta_capsule(mb, ank, foot, 0.050, stiffness=2.0)
        sb.add_meta_ellipsoid(mb, foot, (0.056, 0.040, 0.070), stiffness=2.1)

        f_vec = Vector(foot)
        for spread in (-0.038, 0.0, 0.038):
            tk = f_vec + Vector((spread, -0.010, 0.048))
            td = tk + Vector((spread * 0.35, -0.020, 0.068))
            sb.add_meta_capsule(mb, tuple(f_vec), tuple(tk), 0.019, stiffness=2.1)
            sb.add_meta_capsule(mb, tuple(tk), tuple(td), 0.015, stiffness=2.1)
            foot_tips.append((tk, td))

    def sculpt_a07(coords: np.ndarray, _norms: np.ndarray) -> np.ndarray:
        x, y, z = coords[:, 0], coords[:, 1], coords[:, 2]
        yy = y - 0.88
        muscle_bundles = 0.0036 * np.sin(yy * 34.0 + x * 26.0 - z * 16.0)
        veins = 0.0035 * (sp.ridged3_np(x * 9.0, yy * 9.0, z * 9.0, octaves=3) - 0.32)
        warts = 0.0028 * np.clip(sp.fbm3_np(x * 22.0, yy * 22.0, z * 22.0, octaves=3) - 0.52, 0.0, 1.0)
        return (muscle_bundles + veins + warts).astype(np.float32)

    core_obj = sp.build_core_mesh_from_metaball(mb, mb_obj, voxel_size=0.012, target_faces=2450, sculpt_fn=sculpt_a07)

    bm = bmesh.new()
    bm.from_mesh(core_obj.data)
    mat_layer = bm.faces.layers.int.new("mat_id")
    for f in bm.faces:
        f[mat_layer] = sp.MAT_BODY

    # 3 Asymmetric Glowing Mutated Eyes
    for ex, ey, ez, er in (
        (-0.054, 1.545, 0.288, 0.017),
        (0.056, 1.542, 0.290, 0.019),
        (0.088, 1.594, 0.260, 0.013),
    ):
        sp.sweep_biomech_tube(
            bm, mat_layer,
            [(ex, ey, ez - 0.012), (ex, ey, ez + 0.015)],
            er, er * 0.72, sp.MAT_BIO_GLOW, steps=3, sides=6,
        )

    # Bioluminescent dorsal mutagen pustules on the hunched back
    for bx, by, bz, br in (
        (0.10, 1.38, -0.13, 0.032),
        (0.16, 1.31, -0.09, 0.028),
        (0.03, 1.27, -0.16, 0.026),
        (-0.08, 1.32, -0.12, 0.024),
    ):
        sp.sweep_biomech_tube(
            bm, mat_layer,
            [(bx * 0.85, by - 0.015, bz + 0.02), (bx, by + 0.012, bz - 0.018)],
            br, br * 0.65, sp.MAT_BIO_GLOW, steps=3, sides=7,
        )

    # Erupted jagged bone osteoderm spikes on right shoulder & right forearm ulna
    for sp_pts, r0 in (
        ([(0.23, 1.27, 0.01), (0.32, 1.37, -0.03), (0.38, 1.45, -0.08)], 0.029),
        ([(0.29, 1.21, 0.06), (0.39, 1.28, 0.04), (0.45, 1.33, 0.00)], 0.025),
        ([(0.18, 1.33, -0.05), (0.25, 1.44, -0.12), (0.29, 1.52, -0.18)], 0.023),
        ([(0.42, 0.94, -0.07), (0.50, 0.90, -0.15), (0.55, 0.85, -0.22)], 0.023),
    ):
        sp.sweep_biomech_tube(
            bm, mat_layer, sp_pts, r0, 0.003, sp.MAT_EXO_CHITIN, steps=5, sides=6, flatten=0.48, ridge_sharpness=0.55,
        )

    # Jagged calcified dorsal spinal ridge plates
    for k in range(8):
        vy = 1.38 - k * 0.092
        vz = -0.08 - 0.035 * math.sin(k * 0.35)
        vx = 0.015 * math.sin(k * 1.1)
        sp.sweep_biomech_tube(
            bm, mat_layer,
            [(vx, vy, vz + 0.025), (vx + 0.008 * ((k % 2) * 2 - 1), vy + 0.036, vz - 0.075)],
            0.023, 0.003, sp.MAT_EXO_CHITIN, steps=3, sides=5, flatten=0.40,
        )

    # Surgical Steel Restraint Collar + torn catheter stumps
    collar_pts = [
        (0.118 * math.sin(a), 1.40 - 0.025 * math.cos(a), 0.09 + 0.118 * math.cos(a))
        for a in [math.pi * (-0.85 + 1.70 * i / 10.0) for i in range(11)]
    ]
    sp.sweep_biomech_tube(bm, mat_layer, collar_pts, 0.025, 0.025, sp.MAT_CONDUIT, steps=10, sides=6, corrugation_amp=0.10, corrugation_freq=8.0)

    for s in (-1.0, 1.0):
        sp.sweep_biomech_tube(
            bm, mat_layer,
            [(s * 0.108, 1.39, 0.05), (s * 0.22, 1.47, -0.14), (s * 0.26, 1.41, -0.26)],
            0.024, 0.018, sp.MAT_CONDUIT, steps=5, sides=6, corrugation_amp=0.12, corrugation_freq=7.0,
        )
    sp.sweep_biomech_tube(
        bm, mat_layer,
        [(0.0, 0.87, 0.06), (-0.05, 0.81, 0.17), (-0.10, 0.69, 0.20)],
        0.034, 0.020, sp.MAT_UMBILICAL, steps=5, sides=6, corrugation_amp=0.10, corrugation_freq=6.0,
    )

    # Jagged irregular fangs along upper maxilla & split lower mandibles
    for s in (-1.0, 1.0):
        for k in range(4):
            u = k / 3.0
            tx = s * (0.016 + u * 0.050)
            tz = 0.325 - (u ** 1.4) * 0.070
            flen = 0.046 - u * 0.012
            sp.sweep_biomech_tube(
                bm, mat_layer,
                [(tx, 1.455, tz), (tx * 0.94, 1.455 - flen, tz + 0.004)],
                0.0085 - u * 0.0018, 0.0012, sp.MAT_CHROME_TIP, steps=3, sides=5,
            )
            ltz = 0.315 - (u ** 1.4) * 0.065
            lflen = 0.044 if k == 1 else 0.032
            sp.sweep_biomech_tube(
                bm, mat_layer,
                [(s * (0.022 + u * 0.042), 1.365, ltz), (s * (0.024 + u * 0.040), 1.365 + lflen, ltz + 0.006)],
                0.0080 - u * 0.0015, 0.0012, sp.MAT_CHROME_TIP, steps=3, sides=5,
            )

    # Bone talons on hands & feet
    for s, pip, dip in hand_tips:
        tang = (dip - pip).normalized()
        claw_tip = dip + tang * 0.060 + Vector((-s * 0.026, -0.034, -0.004))
        sp.sweep_biomech_tube(
            bm, mat_layer,
            [tuple(dip - tang * 0.010), tuple((dip + claw_tip) * 0.5 + Vector((0, 0.006, 0.006))), tuple(claw_tip)],
            0.0125, 0.0015, sp.MAT_CHROME_TIP, steps=4, sides=5, flatten=0.65,
        )
    for tk, td in foot_tips:
        tang = (td - tk).normalized()
        c_tip = td + tang * 0.050 + Vector((0.0, -0.014, 0.006))
        sp.sweep_biomech_tube(
            bm, mat_layer,
            [tuple(td - tang * 0.010), tuple(c_tip)],
            0.013, 0.0016, sp.MAT_CHROME_TIP, steps=3, sides=5, flatten=0.65,
        )

    bmesh.ops.triangulate(bm, faces=bm.faces[:])
    bm.to_mesh(core_obj.data)
    bm.free()
    core_obj.data.update()

    me = core_obj.data
    coords = np.empty(len(me.vertices) * 3, dtype=np.float32)
    me.vertices.foreach_get("co", coords)
    coords = coords.reshape((-1, 3))
    coords[:, 1] -= float(coords[:, 1].min())
    me.vertices.foreach_set("co", coords.ravel())
    me.update()
    return core_obj


def make_a07_shader():
    def shader(pos: np.ndarray, norm: np.ndarray, ao: np.ndarray, curv: np.ndarray, mat: np.ndarray):
        px, py_raw, pz = pos[:, :, 0], pos[:, :, 1], pos[:, :, 2]
        py = py_raw - 0.88
        h, w = ao.shape

        fbm_med = sp.fbm3_np(px * 7.5, py * 7.5, pz * 7.5, octaves=4)
        fbm_fine = sp.fbm3_np(px * 32.0, py * 32.0, pz * 32.0, octaves=3)
        capillaries = np.clip((sp.ridged3_np(px * 13.0, py * 13.0, pz * 13.0, octaves=3) - 0.38) * 3.0, 0.0, 1.0) ** 1.8
        muscle_fibers = 0.5 + 0.5 * np.sin(py * 42.0 + px * 24.0 - pz * 16.0 + fbm_med * 2.6)

        rgb = np.zeros((h, w, 3), dtype=np.float32)
        height = np.full((h, w), 0.5, dtype=np.float32)
        glow = np.zeros((h, w), dtype=np.uint32)

        c_deep = np.array([0.075, 0.082, 0.068], dtype=np.float32)
        c_muscle = np.array([0.27, 0.056, 0.058], dtype=np.float32)
        c_hide = np.array([0.24, 0.28, 0.20], dtype=np.float32)
        c_scar = np.array([0.49, 0.50, 0.41], dtype=np.float32)

        musc_w = np.clip((0.56 - ao) * 1.7 + 0.52 * capillaries * sp.smoothstep_np(0.28, -0.25, curv), 0.0, 0.88)
        base_body = c_deep[None, None, :] * (1.0 - musc_w[:, :, None]) + c_muscle[None, None, :] * musc_w[:, :, None]
        hide_w = np.clip(0.38 + 0.30 * muscle_fibers + 0.26 * fbm_med, 0.0, 1.0) * sp.smoothstep_np(0.14, 0.76, ao)
        base_body = base_body * (1.0 - hide_w[:, :, None]) + c_hide[None, None, :] * hide_w[:, :, None]
        scar_w = np.clip(sp.smoothstep_np(0.06, 0.54, curv) * (0.62 + 0.38 * fbm_med) * sp.smoothstep_np(0.25, 0.86, ao), 0.0, 0.90)
        body_col = base_body * (1.0 - scar_w[:, :, None]) + c_scar[None, None, :] * scar_w[:, :, None]
        body_h = 0.44 + 0.22 * muscle_fibers + 0.20 * capillaries + 0.14 * fbm_fine

        m = mat == sp.MAT_BODY
        rgb[m] = body_col[m]
        height[m] = body_h[m]

        m = mat == sp.MAT_EXO_CHITIN
        exo_lo = np.array([0.19, 0.17, 0.13], dtype=np.float32)
        exo_hi = np.array([0.65, 0.60, 0.48], dtype=np.float32)
        t_exo = np.clip(0.30 + 0.30 * fbm_med + 0.52 * sp.smoothstep_np(-0.05, 0.55, curv), 0.0, 1.0)
        rgb[m] = (exo_lo[None, None, :] * (1.0 - t_exo[:, :, None]) + exo_hi[None, None, :] * t_exo[:, :, None])[m]
        height[m] = (0.50 + 0.30 * t_exo + 0.12 * fbm_fine)[m]

        m = mat == sp.MAT_CONDUIT
        rings = 0.5 + 0.5 * np.sin((px * 18.0 + py * 46.0 + pz * 28.0) * 2.4)
        cond_lo = np.array([0.055, 0.062, 0.068], dtype=np.float32)
        cond_hi = np.array([0.30, 0.33, 0.35], dtype=np.float32)
        t_cond = np.clip(0.24 + 0.46 * rings + 0.34 * sp.smoothstep_np(0.0, 0.5, curv), 0.0, 1.0)
        rgb[m] = (cond_lo[None, None, :] * (1.0 - t_cond[:, :, None]) + cond_hi[None, None, :] * t_cond[:, :, None])[m]
        height[m] = (0.34 + 0.48 * rings + 0.08 * fbm_fine)[m]

        m = mat == sp.MAT_CHROME_TIP
        tip_lo = np.array([0.24, 0.21, 0.17], dtype=np.float32)
        tip_hi = np.array([0.78, 0.74, 0.64], dtype=np.float32)
        t_tip = np.clip(0.45 + 0.25 * fbm_fine + 0.38 * sp.smoothstep_np(0.0, 0.55, curv), 0.0, 1.0)
        rgb[m] = (tip_lo[None, None, :] * (1.0 - t_tip[:, :, None]) + tip_hi[None, None, :] * t_tip[:, :, None])[m]
        height[m] = (0.60 + 0.24 * fbm_fine)[m]

        m = mat == sp.MAT_UMBILICAL
        umb_lo = np.array([0.095, 0.022, 0.028], dtype=np.float32)
        umb_hi = np.array([0.33, 0.075, 0.090], dtype=np.float32)
        t_umb = np.clip(0.28 + 0.48 * capillaries + 0.28 * sp.smoothstep_np(0.0, 0.5, curv), 0.0, 1.0)
        rgb[m] = (umb_lo[None, None, :] * (1.0 - t_umb[:, :, None]) + umb_hi[None, None, :] * t_umb[:, :, None])[m]
        height[m] = (0.42 + 0.38 * capillaries + 0.10 * fbm_fine)[m]

        cavity_shade = np.clip(0.26 + 0.74 * ao, 0.14, 1.0) * np.clip(1.0 + 0.18 * curv, 0.76, 1.15)
        rgb *= cavity_shade[:, :, None]

        m = mat == sp.MAT_BIO_GLOW
        rgb[m] = np.array([0.32, 0.96, 0.34], dtype=np.float32)
        height[m] = 0.84
        glow[m] = np.uint32(1)
        return rgb, height, glow

    return shader


def build_a07_rig(rest_pos: np.ndarray) -> ArticulatedRig:
    rig = ArticulatedRig(rest_pos)
    rig.add_bone("pelvis", None, (0.0, 0.65, -0.03), (0.0, 0.84, 0.0), 0.24, gain=1.1)
    rig.add_bone("chest", "pelvis", (0.0, 0.88, 0.01), (0.0, 1.32, 0.03), 0.28, gain=1.2)
    rig.add_bone("head", "chest", (0.0, 1.36, 0.08), (0.0, 1.66, 0.18), 0.22, gain=1.40)
    rig.add_bone("jaw", "head", (0.0, 1.42, 0.18), (0.0, 1.34, 0.33), 0.085, gain=2.1)

    for tag, s in (("L", 1.0), ("R", -1.0)):
        rig.add_bone(f"arm_{tag}", "chest", (s * 0.25, 1.23, 0.01), (s * 0.41, 0.94, -0.07), 0.17, gain=1.35)
        rig.add_bone(f"forearm_{tag}", f"arm_{tag}", (s * 0.41, 0.94, -0.07), (s * 0.25, 0.60, 0.44), 0.17, gain=1.55)
        rig.add_bone(f"thigh_{tag}", "pelvis", (s * 0.145, 0.64, -0.02), (s * 0.235, 0.37, 0.19), 0.17, gain=1.45)
        rig.add_bone(f"shin_{tag}", f"thigh_{tag}", (s * 0.235, 0.37, 0.19), (s * 0.20, 0.04, 0.08), 0.17, gain=1.55)

    rig.finalize_weights()
    return rig


def animate_biped_mutant(rig: ArticulatedRig, mature: bool):
    amp = 1.0 if mature else 1.18

    def deform(frame: int, rest_pos: np.ndarray, rest_nrm: np.ndarray) -> tuple[np.ndarray, np.ndarray]:
        rot: dict[str, tuple[float, float, float]] = {}
        trn: dict[str, tuple[float, float, float]] = {}
        clamp_ground = True

        # Clip 0: Stand (0..7, 8 frames, heavy mutated breathing & twitching head/jaw)
        if frame < 8:
            ph = (frame / 8.0) * math.tau
            breath = math.sin(ph)
            sway = math.sin(ph + 0.7)
            trn["pelvis"] = (0.0, -0.024 * (1.0 - breath), 0.0)
            rot["pelvis"] = (0.04 * breath, 0.06 * sway, 0.02 * sway)
            rot["chest"] = (0.10 + 0.06 * breath, 0.09 * sway, -0.05 + 0.03 * math.cos(ph))
            rot["head"] = (-0.06 * breath, 0.18 * math.sin(ph), 0.07 * sway)
            rot["jaw"] = (0.10 + 0.08 * max(0.0, breath), 0.0, 0.0)
            rot["arm_L"] = (0.10 * breath, 0.08, -0.06 * breath)
            rot["arm_R"] = (-0.08 * breath, -0.08, 0.06 * breath)
            rot["forearm_L"] = (-0.18 - 0.10 * breath, 0.0, 0.0)
            rot["forearm_R"] = (-0.18 + 0.08 * breath, 0.0, 0.0)

        # Clip 1: Walk (8..17, 10 frames, lumbering asymmetric mutant stalk)
        elif frame < 18:
            ph = ((frame - 8) / 10.0) * math.tau
            s = math.sin(ph)
            c = math.cos(ph)
            trn["pelvis"] = (0.035 * s, 0.035 * abs(c), 0.0)
            rot["pelvis"] = (0.08, -0.14 * s, 0.07 * s)
            rot["chest"] = (0.18 + 0.05 * c, 0.17 * s, -0.06 * s - 0.04)
            rot["head"] = (-0.12, -0.10 * s, 0.05 * c)
            rot["jaw"] = (0.12 + 0.06 * abs(s), 0.0, 0.0)
            rot["thigh_L"] = (-0.44 * s * amp, 0.0, 0.0)
            rot["shin_L"] = (max(0.0, 0.50 * c) * amp, 0.0, 0.0)
            rot["thigh_R"] = (0.44 * s * amp, 0.0, 0.0)
            rot["shin_R"] = (max(0.0, -0.50 * c) * amp, 0.0, 0.0)
            rot["arm_L"] = (0.34 * s, 0.0, 0.0)
            rot["forearm_L"] = (-0.24, 0.0, 0.0)
            rot["arm_R"] = (-0.34 * s, 0.0, 0.0)
            rot["forearm_R"] = (-0.24, 0.0, 0.0)

        # Clip 2: Run (18..25, 8 frames, ferocious hunched mutant charge)
        elif frame < 26:
            ph = ((frame - 18) / 8.0) * math.tau
            s = math.sin(ph)
            c = math.cos(ph)
            trn["pelvis"] = (0.0, 0.06 * abs(s), 0.04 * c)
            rot["pelvis"] = (0.26 + 0.06 * c, -0.18 * s, 0.07 * s)
            rot["chest"] = (0.32 + 0.08 * c, 0.22 * s, -0.06 * s)
            rot["head"] = (-0.32 - 0.05 * c, -0.10 * s, 0.0)
            rot["jaw"] = (0.24 + 0.10 * abs(c), 0.0, 0.0)
            rot["thigh_L"] = (-0.72 * s * amp, 0.0, 0.0)
            rot["shin_L"] = (0.58 * max(0.0, c) * amp, 0.0, 0.0)
            rot["thigh_R"] = (0.72 * s * amp, 0.0, 0.0)
            rot["shin_R"] = (0.58 * max(0.0, -c) * amp, 0.0, 0.0)
            rot["arm_L"] = (0.54 * s - 0.18, 0.10, -0.12)
            rot["forearm_L"] = (-0.36, 0.0, 0.0)
            rot["arm_R"] = (-0.54 * s - 0.18, -0.10, 0.12)
            rot["forearm_R"] = (-0.36, 0.0, 0.0)

        # Clip 3: Attack (26..35, 10 frames, strike release at step 4 = frame 30: roaring jaw bite + double claw maul)
        elif frame < 36:
            k = frame - 26
            if k <= 2:
                u = k / 2.0
                trn["pelvis"] = (0.0, -0.05 * u, -0.10 * u)
                rot["pelvis"] = (-0.18 * u, 0.0, 0.0)
                rot["chest"] = (-0.26 * u, 0.0, 0.0)
                rot["head"] = (-0.18 * u, 0.0, 0.0)
                rot["jaw"] = (0.48 * u, 0.0, 0.0)
                rot["arm_L"] = (-0.88 * u, 0.36 * u, -0.46 * u)
                rot["arm_R"] = (-0.88 * u, -0.36 * u, 0.46 * u)
                rot["forearm_L"] = (-0.46 * u, 0.0, 0.0)
                rot["forearm_R"] = (-0.46 * u, 0.0, 0.0)
            elif k <= 5:
                u = (k - 2) / 3.0
                punch = math.sin(u * math.pi * 0.65)
                trn["pelvis"] = (0.0, 0.04 * punch, 0.26 * punch)
                rot["pelvis"] = (0.34 * punch, 0.0, 0.0)
                rot["chest"] = (0.40 * punch, 0.0, 0.0)
                rot["head"] = (-0.28 * punch, 0.0, 0.0)
                rot["jaw"] = (0.55 * (1.0 - 0.75 * u), 0.0, 0.0)
                rot["arm_L"] = (0.70 * punch - 0.20, -0.44 * punch, 0.30 * punch)
                rot["arm_R"] = (0.70 * punch - 0.20, 0.44 * punch, -0.30 * punch)
                rot["forearm_L"] = (-0.15, -0.32 * punch, 0.0)
                rot["forearm_R"] = (-0.15, 0.32 * punch, 0.0)
                rot["thigh_L"] = (-0.38 * punch, 0.0, 0.0)
                rot["thigh_R"] = (0.28 * punch, 0.0, 0.0)
            else:
                u = 1.0 - (k - 5) / 4.0
                trn["pelvis"] = (0.0, 0.0, 0.18 * u)
                rot["pelvis"] = (0.22 * u, 0.0, 0.0)
                rot["chest"] = (0.24 * u, 0.0, 0.0)
                rot["head"] = (-0.18 * u, 0.0, 0.0)
                rot["jaw"] = (0.16 * u, 0.0, 0.0)
                rot["arm_L"] = (0.30 * u, -0.18 * u, 0.0)
                rot["arm_R"] = (0.30 * u, 0.18 * u, 0.0)

        # Clip 4: Pain (36..40, 5 frames, violent stagger/recoil)
        elif frame < 41:
            u = math.sin(((frame - 36 + 1) / 5.0) * math.pi)
            trn["pelvis"] = (0.0, -0.04 * u, -0.14 * u)
            rot["pelvis"] = (-0.28 * u, 0.18 * u, 0.08 * u)
            rot["chest"] = (-0.36 * u, -0.22 * u, 0.12 * u)
            rot["head"] = (-0.40 * u, 0.25 * u, -0.15 * u)
            rot["jaw"] = (0.42 * u, 0.0, 0.0)
            rot["arm_L"] = (-0.65 * u, 0.45 * u, -0.55 * u)
            rot["arm_R"] = (-0.50 * u, -0.45 * u, 0.55 * u)

        # Clip 5: Death (41..49, 9 frames, heavy mutant collapse onto Y = 0)
        elif frame < 50:
            k = frame - 41
            if k <= 2:
                u = (k + 1) / 3.0
                rot["pelvis"] = (-0.25 * u, 0.12 * u, 0.10 * u)
                rot["chest"] = (-0.42 * u, -0.15 * u, 0.14 * u)
                rot["head"] = (-0.48 * u, 0.22 * u, 0.0)
                rot["jaw"] = (0.45 * u, 0.0, 0.0)
                rot["arm_L"] = (-0.85 * u, 0.40 * u, -0.60 * u)
                rot["arm_R"] = (-0.75 * u, -0.40 * u, 0.60 * u)
            else:
                u = (k - 2) / 6.0
                u_s = u * u * (3.0 - 2.0 * u)
                rot["pelvis"] = (0.32 * u_s, 0.22 * u_s, 1.42 * u_s)
                rot["chest"] = (0.44 * u_s, 0.0, 0.14 * u_s)
                rot["head"] = (0.36 * u_s, -0.25 * u_s, 0.0)
                rot["jaw"] = (0.30 * u_s, 0.0, 0.0)
                rot["arm_L"] = (0.48 * u_s, -0.45 * u_s, 0.35 * u_s)
                rot["forearm_L"] = (-0.58 * u_s, 0.0, 0.0)
                rot["arm_R"] = (0.56 * u_s, 0.45 * u_s, -0.35 * u_s)
                rot["forearm_R"] = (-0.64 * u_s, 0.0, 0.0)
                rot["thigh_L"] = (-0.82 * u_s, 0.0, 0.20 * u_s)
                rot["shin_L"] = (0.92 * u_s, 0.0, 0.0)
                rot["thigh_R"] = (-0.68 * u_s, 0.0, -0.15 * u_s)
                rot["shin_R"] = (0.86 * u_s, 0.0, 0.0)

        # Clip 6: Capsule Breach Leap (50..55, 6 frames: fetal stasis -> glass-shattering pounce -> landing)
        else:
            k = frame - 50
            if k == 0:
                clamp_ground = False
                trn["pelvis"] = (0.0, 0.18, 0.0)
                rot["pelvis"] = (0.38, 0.0, 0.0)
                rot["chest"] = (0.45, 0.0, 0.0)
                rot["head"] = (0.42, 0.0, 0.0)
                rot["arm_L"] = (0.55, -0.35, 0.25)
                rot["forearm_L"] = (-0.75, 0.0, 0.0)
                rot["arm_R"] = (0.55, 0.35, -0.25)
                rot["forearm_R"] = (-0.75, 0.0, 0.0)
                rot["thigh_L"] = (-0.95, 0.0, 0.0)
                rot["shin_L"] = (1.10, 0.0, 0.0)
                rot["thigh_R"] = (-0.95, 0.0, 0.0)
                rot["shin_R"] = (1.10, 0.0, 0.0)
            elif k <= 3:
                clamp_ground = False
                u = k / 3.0
                trn["pelvis"] = (0.0, 0.15 * (1.0 - 0.5 * u), 0.12 * u)
                rot["pelvis"] = (0.52 * u, 0.0, 0.0)
                rot["chest"] = (0.36, 0.0, 0.0)
                rot["head"] = (-0.42 * u, 0.0, 0.0)
                rot["jaw"] = (0.48 * u, 0.0, 0.0)
                rot["arm_L"] = (-0.95 * u, 0.22 * u, -0.32 * u)
                rot["forearm_L"] = (-0.18, 0.0, 0.0)
                rot["arm_R"] = (-0.95 * u, -0.22 * u, 0.32 * u)
                rot["forearm_R"] = (-0.18, 0.0, 0.0)
                rot["thigh_L"] = (0.58 * u, 0.0, 0.0)
                rot["shin_L"] = (-0.35 * u, 0.0, 0.0)
                rot["thigh_R"] = (0.52 * u, 0.0, 0.0)
                rot["shin_R"] = (-0.30 * u, 0.0, 0.0)
            else:
                u = 1.0 - (k - 4) * 0.55
                trn["pelvis"] = (0.0, -0.10 * u, 0.05 * u)
                rot["pelvis"] = (0.28 * u, 0.0, 0.0)
                rot["chest"] = (0.34 * u, 0.0, 0.0)
                rot["head"] = (-0.34 * u, 0.0, 0.0)
                rot["arm_L"] = (0.35 * u, 0.18 * u, -0.22 * u)
                rot["arm_R"] = (0.35 * u, -0.18 * u, 0.22 * u)
                rot["thigh_L"] = (-0.45 * u, 0.0, 0.0)
                rot["shin_L"] = (0.52 * u, 0.0, 0.0)
                rot["thigh_R"] = (-0.38 * u, 0.0, 0.0)
                rot["shin_R"] = (0.45 * u, 0.0, 0.0)

        return rig.evaluate(rest_pos, rest_nrm, rot, trn, ground_clamp=clamp_ground)

    return deform


# ---------------------------------------------------------------------------
# Combat Rest-Pose Sculpt for Juvenile Feral Ghoul Mutant A-08 (feet on Y = 0, ~1.04m tall)
# ---------------------------------------------------------------------------
def build_a08_combat_mesh() -> bpy.types.Object:
    sb.reset_scene()
    mb, mb_obj = sb.new_metaball("A08CombatMeta", resolution=0.011)

    # 1. Bulbous Asymmetric Feral Mutant Cranium (centered at Y = 0.86, Z = 0.16, 4 eyes, pointed ear pinnae)
    sb.add_meta_ellipsoid(mb, (0.0, 0.86, 0.16), (0.116, 0.124, 0.128), rot_euler=(0.20, 0.0, 0.0), stiffness=2.0)
    sb.add_meta_ellipsoid(mb, (-0.042, 0.93, 0.12), (0.080, 0.076, 0.082), stiffness=2.05)
    sb.add_meta_ellipsoid(mb, (0.046, 0.91, 0.13), (0.074, 0.072, 0.078), stiffness=2.05)

    sb.add_meta_capsule(mb, (-0.032, 0.79, 0.22), (0.032, 0.76, 0.31), 0.055, stiffness=2.1)
    sb.add_meta_capsule(mb, (-0.026, 0.72, 0.19), (0.026, 0.68, 0.28), 0.043, stiffness=2.1)
    for s in (-1.0, 1.0):
        sb.add_meta_capsule(mb, (s * 0.105, 0.87, 0.14), (s * 0.185, 0.95, 0.02), 0.024, stiffness=2.15)
        sb.add_meta_ellipsoid(mb, (s * 0.048, 0.83, 0.275), (0.022, 0.020, 0.025), stiffness=2.3, negative=True)
        sb.add_meta_ellipsoid(mb, (s * 0.084, 0.855, 0.245), (0.018, 0.017, 0.022), stiffness=2.3, negative=True)
    sb.add_meta_ellipsoid(mb, (0.0, 0.725, 0.305), (0.044, 0.030, 0.060), stiffness=2.4, negative=True)

    # 2. Hunched Feral Spine, Protruding Scapulae & Mutagen Belly Sac (NO serpentine tail!)
    sb.add_meta_curve(
        mb,
        [(0.0, 0.78, 0.09), (0.0, 0.62, -0.04), (0.0, 0.45, -0.06), (0.0, 0.32, -0.04)],
        0.078, 0.066, segs=8, stiffness=2.0,
    )
    sb.add_meta_ellipsoid(mb, (0.0, 0.47, 0.05), (0.116, 0.136, 0.110), stiffness=2.0)
    for s in (-1.0, 1.0):
        sb.add_meta_ellipsoid(mb, (s * 0.085, 0.64, -0.08), (0.040, 0.072, 0.046), rot_euler=(0.2, 0.0, -s * 0.3), stiffness=2.1)
    for i in range(5):
        ry = 0.65 - i * 0.044
        rw = 0.134 - i * 0.006
        for s in (-1.0, 1.0):
            sb.add_meta_curve(
                mb,
                [
                    (s * 0.02, ry + 0.012, -0.08),
                    (s * rw, ry - 0.004, 0.02),
                    (s * (rw * 0.75), ry - 0.020, 0.13),
                ],
                0.014, 0.010, segs=4, stiffness=2.15,
            )
    sb.add_meta_ellipsoid(mb, (-0.02, 0.42, 0.12), (0.048, 0.050, 0.042), stiffness=2.1)

    # 3. Long Wiry Clawed Ghoul Forelimbs
    a08_claws: list[tuple[Vector, Vector]] = []
    for s in (-1.0, 1.0):
        sh = (s * 0.145, 0.64, 0.00)
        el = (s * 0.245, 0.45, -0.04)
        wr = (s * 0.160, 0.41, 0.22)
        palm = (s * 0.125, 0.39, 0.27)
        sb.add_meta_capsule(mb, (s * 0.06, 0.65, -0.02), sh, 0.046, stiffness=2.0)
        sb.add_meta_capsule(mb, sh, el, 0.040, stiffness=2.0)
        sb.add_meta_capsule(mb, el, wr, 0.034, stiffness=2.0)
        sb.add_meta_capsule(mb, wr, palm, 0.030, stiffness=2.0)
        p_vec = Vector(palm)
        for spread in (-0.024, -0.008, 0.008, 0.024):
            fk = p_vec + Vector((spread * 0.75, -0.010, 0.026))
            fd = fk + Vector((-s * 0.028, -0.022, 0.036))
            sb.add_meta_capsule(mb, tuple(p_vec), tuple(fk), 0.0115, stiffness=2.1)
            sb.add_meta_capsule(mb, tuple(fk), tuple(fd), 0.009, stiffness=2.1)
            a08_claws.append((fk, fd))

    # 4. Agile Crouched Hind-Limbs planted on Y = 0.03
    for s in (-1.0, 1.0):
        hip = (s * 0.100, 0.32, -0.03)
        knee = (s * 0.190, 0.22, 0.14)
        ank = (s * 0.150, 0.10, -0.08)
        foot = (s * 0.160, 0.032, 0.06)
        sb.add_meta_capsule(mb, (0.0, 0.33, -0.04), hip, 0.054, stiffness=2.0)
        sb.add_meta_capsule(mb, hip, knee, 0.052, stiffness=2.0)
        sb.add_meta_capsule(mb, knee, ank, 0.040, stiffness=2.0)
        sb.add_meta_capsule(mb, ank, foot, 0.033, stiffness=2.0)
        f_vec = Vector(foot)
        for spread in (-0.022, 0.0, 0.022):
            tk = f_vec + Vector((spread, -0.008, 0.032))
            td = tk + Vector((spread * 0.25, -0.014, 0.042))
            sb.add_meta_capsule(mb, tuple(f_vec), tuple(tk), 0.012, stiffness=2.1)
            sb.add_meta_capsule(mb, tuple(tk), tuple(td), 0.0095, stiffness=2.1)
            a08_claws.append((tk, td))

    def sculpt_a08(coords: np.ndarray, _norms: np.ndarray) -> np.ndarray:
        x, y, z = coords[:, 0], coords[:, 1], coords[:, 2]
        yy = y - 0.54
        vessels = 0.0030 * (sp.ridged3_np(x * 11.0, yy * 11.0, z * 11.0, octaves=3) - 0.30)
        folds = 0.0024 * np.sin((yy * 1.2 + z * 0.5) * 48.0)
        return (vessels + folds).astype(np.float32)

    core_obj = sp.build_core_mesh_from_metaball(mb, mb_obj, voxel_size=0.0095, target_faces=2250, sculpt_fn=sculpt_a08)

    bm = bmesh.new()
    bm.from_mesh(core_obj.data)
    mat_layer = bm.faces.layers.int.new("mat_id")
    for f in bm.faces:
        f[mat_layer] = sp.MAT_BODY

    # 4 Glowing Amber Mutated Eyes
    for s in (-1.0, 1.0):
        sp.sweep_biomech_tube(
            bm, mat_layer,
            [(s * 0.046, 0.830, 0.264), (s * 0.048, 0.832, 0.286)],
            0.012, 0.009, sp.MAT_BIO_GLOW, steps=3, sides=6,
        )
        sp.sweep_biomech_tube(
            bm, mat_layer,
            [(s * 0.080, 0.855, 0.235), (s * 0.084, 0.857, 0.255)],
            0.009, 0.007, sp.MAT_BIO_GLOW, steps=3, sides=6,
        )
        sp.sweep_biomech_tube(
            bm, mat_layer,
            [(s * 0.058, 0.94, 0.08), (s * 0.13, 1.03, -0.06)],
            0.015, 0.011, sp.MAT_CONDUIT, steps=4, sides=6, corrugation_amp=0.11, corrugation_freq=7.0,
        )

    for k in range(8):
        vy = 0.74 - k * 0.052
        vz = -0.06 - 0.035 * math.sin(k * 0.32)
        sp.sweep_biomech_tube(
            bm, mat_layer,
            [(0.0, vy, vz + 0.015), (0.0, vy + 0.022, vz - 0.055)],
            0.015, 0.0022, sp.MAT_EXO_CHITIN, steps=3, sides=5, flatten=0.38,
        )

    for fk, fd in a08_claws:
        tang = (fd - fk).normalized()
        sp.sweep_biomech_tube(
            bm, mat_layer,
            [tuple(fd - tang * 0.006), tuple(fd + tang * 0.032 + Vector((0, -0.010, 0.0)))],
            0.008, 0.001, sp.MAT_CHROME_TIP, steps=3, sides=5,
        )
    for s in (-1.0, 1.0):
        for k in range(3):
            tx = s * (0.011 + k * 0.015)
            tz = 0.298 - k * 0.020
            sp.sweep_biomech_tube(bm, mat_layer, [(tx, 0.75, tz), (tx * 0.94, 0.716, tz + 0.004)], 0.0055, 0.0009, sp.MAT_CHROME_TIP, steps=3, sides=5)

    sp.sweep_biomech_tube(
        bm, mat_layer,
        [(-0.02, 0.42, 0.12), (-0.07, 0.35, 0.19), (-0.11, 0.25, 0.18)],
        0.022, 0.013, sp.MAT_UMBILICAL, steps=5, sides=6, corrugation_amp=0.09, corrugation_freq=6.0,
    )

    bmesh.ops.triangulate(bm, faces=bm.faces[:])
    bm.to_mesh(core_obj.data)
    bm.free()
    core_obj.data.update()

    me = core_obj.data
    coords = np.empty(len(me.vertices) * 3, dtype=np.float32)
    me.vertices.foreach_get("co", coords)
    coords = coords.reshape((-1, 3))
    coords[:, 1] -= float(coords[:, 1].min())
    me.vertices.foreach_set("co", coords.ravel())
    me.update()
    return core_obj


def make_a08_shader():
    def shader(pos: np.ndarray, norm: np.ndarray, ao: np.ndarray, curv: np.ndarray, mat: np.ndarray):
        px, py_raw, pz = pos[:, :, 0], pos[:, :, 1], pos[:, :, 2]
        py = py_raw - 0.54
        h, w = ao.shape

        fbm_med = sp.fbm3_np(px * 7.5, py * 7.5, pz * 7.5, octaves=4)
        fbm_fine = sp.fbm3_np(px * 32.0, py * 32.0, pz * 32.0, octaves=3)
        capillaries = np.clip((sp.ridged3_np(px * 13.0, py * 13.0, pz * 13.0, octaves=3) - 0.38) * 3.0, 0.0, 1.0) ** 1.8
        muscle_fibers = 0.5 + 0.5 * np.sin(py * 42.0 + px * 24.0 - pz * 16.0 + fbm_med * 2.6)

        rgb = np.zeros((h, w, 3), dtype=np.float32)
        height = np.full((h, w), 0.5, dtype=np.float32)
        glow = np.zeros((h, w), dtype=np.uint32)

        sac_w = sp.smoothstep_np(0.08, -0.06, py) * sp.smoothstep_np(-0.32, -0.16, py) * sp.smoothstep_np(-0.04, 0.08, pz)

        c_flesh_deep = np.array([0.14, 0.052, 0.095], dtype=np.float32)
        c_flesh_mid = np.array([0.38, 0.29, 0.35], dtype=np.float32)
        c_bone_pale = np.array([0.60, 0.53, 0.49], dtype=np.float32)
        c_vein = np.array([0.21, 0.024, 0.070], dtype=np.float32)

        t_mid = np.clip(0.40 + 0.35 * fbm_med + 0.20 * muscle_fibers, 0.0, 1.0) * sp.smoothstep_np(0.12, 0.72, ao)
        base_body = c_flesh_deep[None, None, :] * (1.0 - t_mid[:, :, None]) + c_flesh_mid[None, None, :] * t_mid[:, :, None]
        bone_w = np.clip(sp.smoothstep_np(0.06, 0.50, curv) * sp.smoothstep_np(0.25, 0.85, ao), 0.0, 0.86)
        base_body = base_body * (1.0 - bone_w[:, :, None]) + c_bone_pale[None, None, :] * bone_w[:, :, None]
        vein_strength = capillaries * (0.48 + 0.42 * sac_w) * (1.0 - 0.35 * bone_w)
        body_col = base_body * (1.0 - vein_strength[:, :, None]) + c_vein[None, None, :] * vein_strength[:, :, None]
        body_h = 0.45 + 0.20 * muscle_fibers + 0.23 * vein_strength + 0.12 * fbm_fine

        m = mat == sp.MAT_BODY
        rgb[m] = body_col[m]
        height[m] = body_h[m]

        m = mat == sp.MAT_EXO_CHITIN
        exo_lo = np.array([0.22, 0.16, 0.18], dtype=np.float32)
        exo_hi = np.array([0.62, 0.56, 0.50], dtype=np.float32)
        t_exo = np.clip(0.30 + 0.30 * fbm_med + 0.52 * sp.smoothstep_np(-0.05, 0.55, curv), 0.0, 1.0)
        rgb[m] = (exo_lo[None, None, :] * (1.0 - t_exo[:, :, None]) + exo_hi[None, None, :] * t_exo[:, :, None])[m]
        height[m] = (0.50 + 0.30 * t_exo + 0.12 * fbm_fine)[m]

        m = mat == sp.MAT_CONDUIT
        rings = 0.5 + 0.5 * np.sin((px * 18.0 + py * 46.0 + pz * 28.0) * 2.4)
        cond_lo = np.array([0.055, 0.062, 0.068], dtype=np.float32)
        cond_hi = np.array([0.30, 0.33, 0.35], dtype=np.float32)
        t_cond = np.clip(0.24 + 0.46 * rings + 0.34 * sp.smoothstep_np(0.0, 0.5, curv), 0.0, 1.0)
        rgb[m] = (cond_lo[None, None, :] * (1.0 - t_cond[:, :, None]) + cond_hi[None, None, :] * t_cond[:, :, None])[m]
        height[m] = (0.34 + 0.48 * rings + 0.08 * fbm_fine)[m]

        m = mat == sp.MAT_CHROME_TIP
        tip_lo = np.array([0.24, 0.21, 0.17], dtype=np.float32)
        tip_hi = np.array([0.78, 0.74, 0.64], dtype=np.float32)
        t_tip = np.clip(0.45 + 0.25 * fbm_fine + 0.38 * sp.smoothstep_np(0.0, 0.55, curv), 0.0, 1.0)
        rgb[m] = (tip_lo[None, None, :] * (1.0 - t_tip[:, :, None]) + tip_hi[None, None, :] * t_tip[:, :, None])[m]
        height[m] = (0.60 + 0.24 * fbm_fine)[m]

        m = mat == sp.MAT_UMBILICAL
        umb_lo = np.array([0.095, 0.022, 0.028], dtype=np.float32)
        umb_hi = np.array([0.33, 0.075, 0.090], dtype=np.float32)
        t_umb = np.clip(0.28 + 0.48 * capillaries + 0.28 * sp.smoothstep_np(0.0, 0.5, curv), 0.0, 1.0)
        rgb[m] = (umb_lo[None, None, :] * (1.0 - t_umb[:, :, None]) + umb_hi[None, None, :] * t_umb[:, :, None])[m]
        height[m] = (0.42 + 0.38 * capillaries + 0.10 * fbm_fine)[m]

        cavity_shade = np.clip(0.26 + 0.74 * ao, 0.14, 1.0) * np.clip(1.0 + 0.18 * curv, 0.76, 1.15)
        rgb *= cavity_shade[:, :, None]

        m = mat == sp.MAT_BIO_GLOW
        rgb[m] = np.array([0.98, 0.42, 0.12], dtype=np.float32)
        height[m] = 0.84
        glow[m] = np.uint32(1)
        return rgb, height, glow

    return shader


def build_a08_rig(rest_pos: np.ndarray) -> ArticulatedRig:
    rig = ArticulatedRig(rest_pos)
    rig.add_bone("pelvis", None, (0.0, 0.32, -0.04), (0.0, 0.46, 0.02), 0.17, gain=1.1)
    rig.add_bone("chest", "pelvis", (0.0, 0.46, 0.02), (0.0, 0.72, 0.05), 0.19, gain=1.2)
    rig.add_bone("head", "chest", (0.0, 0.74, 0.08), (0.0, 0.98, 0.16), 0.20, gain=1.35)
    rig.add_bone("jaw", "head", (0.0, 0.74, 0.20), (0.0, 0.67, 0.30), 0.065, gain=2.0)

    for tag, s in (("L", 1.0), ("R", -1.0)):
        rig.add_bone(f"arm_{tag}", "chest", (s * 0.145, 0.64, 0.00), (s * 0.245, 0.45, -0.04), 0.12, gain=1.35)
        rig.add_bone(f"forearm_{tag}", f"arm_{tag}", (s * 0.245, 0.45, -0.04), (s * 0.12, 0.36, 0.32), 0.12, gain=1.55)
        rig.add_bone(f"thigh_{tag}", "pelvis", (s * 0.100, 0.32, -0.03), (s * 0.190, 0.22, 0.14), 0.12, gain=1.45)
        rig.add_bone(f"shin_{tag}", f"thigh_{tag}", (s * 0.190, 0.22, 0.14), (s * 0.16, 0.02, 0.08), 0.13, gain=1.55)

    rig.finalize_weights()
    return rig


# ---------------------------------------------------------------------------
# Combat Rest-Pose Sculpt for Quadruped Chimera Hound Mutant A-09
# (all 4 clawed paws on Y = 0, heavy tusked beast skull, wall/ceiling climber, ~0.82m tall)
# ---------------------------------------------------------------------------
def build_a09_combat_mesh() -> bpy.types.Object:
    sb.reset_scene()
    mb, mb_obj = sb.new_metaball("A09CombatMeta", resolution=0.0105)

    # 1. Broad Blunt Mastiff-Reptilian Mutant Beast Skull (NO elongated rear banana dome!)
    sb.add_meta_ellipsoid(mb, (0.0, 0.54, 0.35), (0.126, 0.112, 0.138), rot_euler=(0.12, 0.0, 0.0), stiffness=2.0)
    # Heavy blunt muscular snout & wide zygomatic cheek arches
    sb.add_meta_capsule(mb, (-0.038, 0.51, 0.42), (0.038, 0.49, 0.55), 0.072, stiffness=2.1)
    # Hinged lower jaw with wide muscular mandible rami
    sb.add_meta_capsule(mb, (0.0, 0.43, 0.34), (0.0, 0.38, 0.53), 0.056, stiffness=2.1)
    for s in (-1.0, 1.0):
        sb.add_meta_ellipsoid(mb, (s * 0.105, 0.53, 0.35), (0.048, 0.044, 0.068), stiffness=2.1)
        sb.add_meta_capsule(mb, (s * 0.076, 0.47, 0.34), (s * 0.054, 0.39, 0.48), 0.034, stiffness=2.15)
        # Dual forward-facing hunter eye sockets per side
        sb.add_meta_ellipsoid(mb, (s * 0.064, 0.555, 0.465), (0.024, 0.020, 0.026), stiffness=2.3, negative=True)
        sb.add_meta_ellipsoid(mb, (s * 0.102, 0.575, 0.415), (0.019, 0.017, 0.022), stiffness=2.3, negative=True)
    # Roaring maw cavity
    sb.add_meta_ellipsoid(mb, (0.0, 0.44, 0.52), (0.058, 0.042, 0.090), stiffness=2.45, negative=True)

    # 2. Thick Bull-Mutant Neck, Muscular Barrel Ribcage, Tucked Waist, Haunches & Docked Sacral Stump
    sb.add_meta_curve(
        mb,
        [(0.0, 0.54, 0.30), (0.0, 0.55, 0.14), (0.0, 0.51, -0.06), (0.0, 0.48, -0.25), (0.0, 0.49, -0.39)],
        0.094, 0.074, segs=10, stiffness=2.0,
    )
    # Swollen muscular shoulder hump
    sb.add_meta_ellipsoid(mb, (0.0, 0.58, 0.10), (0.155, 0.125, 0.155), stiffness=2.0)
    sb.add_meta_ellipsoid(mb, (0.0, 0.47, 0.06), (0.162, 0.156, 0.205), rot_euler=(0.10, 0.0, 0.0), stiffness=2.0)
    for i in range(6):
        rz = 0.20 - i * 0.056
        rw = 0.178 - i * 0.009
        by = 0.33 + i * 0.010
        for s in (-1.0, 1.0):
            sb.add_meta_curve(
                mb,
                [
                    (s * 0.03, 0.59 - i * 0.008, rz - 0.02),
                    (s * rw, 0.47, rz),
                    (s * (rw * 0.74), by + 0.02, rz + 0.02),
                ],
                0.020 - i * 0.0008, 0.014, segs=4, stiffness=2.1,
            )

    sb.add_meta_ellipsoid(mb, (0.0, 0.35, -0.23), (0.085, 0.072, 0.110), stiffness=2.1, negative=True)
    sb.add_meta_ellipsoid(mb, (0.0, 0.49, -0.37), (0.132, 0.106, 0.125), stiffness=2.0)
    # Short muscular docked mutant tail-stump (NO long scorpion whip-tail!)
    sb.add_meta_curve(
        mb,
        [(0.0, 0.49, -0.41), (0.0, 0.51, -0.54), (0.0, 0.55, -0.64)],
        0.058, 0.024, segs=6, stiffness=2.05,
    )

    # 3. Four Powerful Splayed Wall-Climbing Quadruped Limbs planted on Y = 0.0
    fore_claws: list[tuple[float, Vector, Vector]] = []
    hind_claws: list[tuple[float, Vector, Vector]] = []

    for s in (-1.0, 1.0):
        scap = (s * 0.145, 0.58, 0.13)
        sh = (s * 0.195, 0.47, 0.17)
        el = (s * 0.280, 0.29, 0.03)
        wr = (s * 0.245, 0.12, 0.26)
        paw = (s * 0.240, 0.038, 0.33)

        sb.add_meta_capsule(mb, (s * 0.06, 0.56, 0.12), scap, 0.062, stiffness=2.0)
        sb.add_meta_capsule(mb, scap, sh, 0.072, stiffness=2.0)
        sb.add_meta_capsule(mb, sh, el, 0.064, stiffness=2.0)
        sb.add_meta_capsule(mb, el, wr, 0.050, stiffness=2.0)
        sb.add_meta_capsule(mb, wr, paw, 0.042, stiffness=2.0)
        sb.add_meta_ellipsoid(mb, paw, (0.054, 0.034, 0.062), stiffness=2.1)

        p_vec = Vector(paw)
        for spread in (-0.038, -0.013, 0.013, 0.038):
            fk = p_vec + Vector((spread * 1.05, -0.008, 0.044))
            fd = fk + Vector((spread * 0.45, -0.018, 0.056))
            sb.add_meta_capsule(mb, tuple(p_vec), tuple(fk), 0.016, stiffness=2.1)
            sb.add_meta_capsule(mb, tuple(fk), tuple(fd), 0.0125, stiffness=2.1)
            fore_claws.append((s, fk, fd))

        hip = (s * 0.135, 0.48, -0.37)
        knee = (s * 0.265, 0.31, -0.15)
        hock = (s * 0.245, 0.22, -0.50)
        hpaw = (s * 0.250, 0.038, -0.33)

        sb.add_meta_capsule(mb, (0.0, 0.49, -0.37), hip, 0.070, stiffness=2.0)
        sb.add_meta_capsule(mb, hip, knee, 0.076, stiffness=2.0)
        sb.add_meta_capsule(mb, knee, hock, 0.054, stiffness=2.0)
        sb.add_meta_capsule(mb, hock, hpaw, 0.042, stiffness=2.0)
        sb.add_meta_ellipsoid(mb, hpaw, (0.052, 0.034, 0.064), stiffness=2.1)

        h_vec = Vector(hpaw)
        for spread in (-0.034, 0.0, 0.034):
            tk = h_vec + Vector((spread, -0.008, 0.044))
            td = tk + Vector((spread * 0.35, -0.018, 0.058))
            sb.add_meta_capsule(mb, tuple(h_vec), tuple(tk), 0.016, stiffness=2.1)
            sb.add_meta_capsule(mb, tuple(tk), tuple(td), 0.013, stiffness=2.1)
            hind_claws.append((s, tk, td))

    def sculpt_a09(coords: np.ndarray, _norms: np.ndarray) -> np.ndarray:
        x, y, z = coords[:, 0], coords[:, 1], coords[:, 2]
        muscle_striations = 0.0035 * np.sin(z * 42.0 + np.abs(x) * 24.0 - y * 18.0)
        sinews = 0.0032 * (sp.ridged3_np(x * 10.0, y * 10.0, z * 10.0, octaves=3) - 0.32)
        return (muscle_striations + sinews).astype(np.float32)

    core_obj = sp.build_core_mesh_from_metaball(mb, mb_obj, voxel_size=0.010, target_faces=2500, sculpt_fn=sculpt_a09)

    bm = bmesh.new()
    bm.from_mesh(core_obj.data)
    mat_layer = bm.faces.layers.int.new("mat_id")
    for f in bm.faces:
        f[mat_layer] = sp.MAT_BODY

    # 4 Glowing Toxic Lime-Amber Predator Eyes + Brow Horn-Spurs + Scapular Osteoderm Crests
    for s in (-1.0, 1.0):
        sp.sweep_biomech_tube(
            bm, mat_layer,
            [(s * 0.062, 0.555, 0.452), (s * 0.064, 0.556, 0.476)],
            0.014, 0.010, sp.MAT_BIO_GLOW, steps=3, sides=6,
        )
        sp.sweep_biomech_tube(
            bm, mat_layer,
            [(s * 0.098, 0.575, 0.404), (s * 0.102, 0.576, 0.425)],
            0.011, 0.008, sp.MAT_BIO_GLOW, steps=3, sides=6,
        )
        # Supraorbital brow horns & flared scapular bone blades
        sp.sweep_biomech_tube(
            bm, mat_layer,
            [(s * 0.075, 0.60, 0.40), (s * 0.135, 0.68, 0.28), (s * 0.165, 0.73, 0.16)],
            0.022, 0.003, sp.MAT_EXO_CHITIN, steps=6, sides=6, flatten=0.52, ridge_sharpness=0.55,
        )
        sp.sweep_biomech_tube(
            bm, mat_layer,
            [(s * 0.125, 0.60, 0.16), (s * 0.185, 0.70, 0.04), (s * 0.205, 0.75, -0.08)],
            0.026, 0.0035, sp.MAT_EXO_CHITIN, steps=6, sides=6, flatten=0.45, ridge_sharpness=0.60,
        )
        # Torn surgical neck restraint port
        sp.sweep_biomech_tube(
            bm, mat_layer,
            [(s * 0.095, 0.57, 0.22), (s * 0.155, 0.61, 0.16)],
            0.018, 0.015, sp.MAT_CONDUIT, steps=4, sides=6, corrugation_amp=0.12, corrugation_freq=6.0,
        )

    # Bioluminescent dorsal mutagen pustules + jagged spinal bone plates
    for k in range(8):
        vz = 0.16 - k * 0.088
        vy = 0.61 - 0.012 * k
        sp.sweep_biomech_tube(
            bm, mat_layer,
            [(0.0, vy - 0.01, vz + 0.015), (0.0, vy + 0.056 - k * 0.003, vz - 0.055)],
            0.019, 0.0028, sp.MAT_EXO_CHITIN, steps=3, sides=5, flatten=0.36,
        )
        if k in (1, 3, 5):
            for s in (-1.0, 1.0):
                sp.sweep_biomech_tube(
                    bm, mat_layer,
                    [(s * 0.055, vy - 0.025, vz), (s * 0.075, vy - 0.005, vz - 0.015)],
                    0.018, 0.012, sp.MAT_BIO_GLOW, steps=3, sides=6,
                )

    # Heavy Outward-Jutting Lower Tusks & Interlocking Predator Fangs (NO inner piston!)
    for s in (-1.0, 1.0):
        # Prominent curved lower mutant boar/hound tusk
        sp.sweep_biomech_tube(
            bm, mat_layer,
            [(s * 0.044, 0.40, 0.50), (s * 0.064, 0.45, 0.535), (s * 0.058, 0.505, 0.545)],
            0.011, 0.0016, sp.MAT_CHROME_TIP, steps=5, sides=6,
        )
        for k in range(4):
            u = k / 3.0
            tx = s * (0.014 + u * 0.042)
            tz = 0.555 - (u ** 1.4) * 0.080
            flen = 0.044 - u * 0.011
            sp.sweep_biomech_tube(
                bm, mat_layer,
                [(tx, 0.48, tz), (tx * 0.94, 0.48 - flen, tz - 0.003)],
                0.0080 - u * 0.0016, 0.0012, sp.MAT_CHROME_TIP, steps=3, sides=5,
            )

    # Hooked wall-climbing bone talons on all 4 paws
    for _s, fk, fd in fore_claws:
        tang = (fd - fk).normalized()
        c_tip = fd + tang * 0.048 + Vector((0.0, -0.016, 0.006))
        sp.sweep_biomech_tube(
            bm, mat_layer,
            [tuple(fd - tang * 0.008), tuple((fd + c_tip) * 0.5 + Vector((0.0, 0.005, 0.004))), tuple(c_tip)],
            0.011, 0.0014, sp.MAT_CHROME_TIP, steps=4, sides=5, flatten=0.62,
        )
    for _s, tk, td in hind_claws:
        tang = (td - tk).normalized()
        c_tip = td + tang * 0.046 + Vector((0.0, -0.014, 0.006))
        sp.sweep_biomech_tube(
            bm, mat_layer,
            [tuple(td - tang * 0.008), tuple(c_tip)],
            0.0115, 0.0015, sp.MAT_CHROME_TIP, steps=3, sides=5, flatten=0.62,
        )

    bmesh.ops.triangulate(bm, faces=bm.faces[:])
    bm.to_mesh(core_obj.data)
    bm.free()
    core_obj.data.update()

    me = core_obj.data
    coords = np.empty(len(me.vertices) * 3, dtype=np.float32)
    me.vertices.foreach_get("co", coords)
    coords = coords.reshape((-1, 3))
    coords[:, 1] -= float(coords[:, 1].min())
    me.vertices.foreach_set("co", coords.ravel())
    me.update()
    return core_obj


def make_a09_shader():
    """Flayed muscle & charcoal-olive mutant hound hide, exposed russet-crimson muscle bundles & calcified bone spurs."""
    def shader(pos: np.ndarray, norm: np.ndarray, ao: np.ndarray, curv: np.ndarray, mat: np.ndarray):
        px, py, pz = pos[:, :, 0], pos[:, :, 1], pos[:, :, 2]
        h, w = ao.shape

        fbm_med = sp.fbm3_np(px * 8.0, py * 8.0, pz * 8.0, octaves=4)
        fbm_fine = sp.fbm3_np(px * 34.0, py * 34.0, pz * 34.0, octaves=3)
        capillaries = np.clip((sp.ridged3_np(px * 13.5, py * 13.5, pz * 13.5, octaves=3) - 0.36) * 3.0, 0.0, 1.0) ** 1.7
        muscle_bands = 0.5 + 0.5 * np.sin(pz * 46.0 + np.abs(px) * 24.0 - py * 18.0 + fbm_med * 2.5)

        rgb = np.zeros((h, w, 3), dtype=np.float32)
        height = np.full((h, w), 0.5, dtype=np.float32)
        glow = np.zeros((h, w), dtype=np.uint32)

        c_deep = np.array([0.055, 0.048, 0.042], dtype=np.float32)
        c_muscle = np.array([0.33, 0.068, 0.046], dtype=np.float32)
        c_hide = np.array([0.19, 0.18, 0.15], dtype=np.float32)
        c_bone = np.array([0.48, 0.43, 0.34], dtype=np.float32)

        # Exposed raw flayed muscle bundles across flanks & limbs
        flayed_w = np.clip((0.60 - ao) * 1.5 + 0.55 * capillaries + 0.25 * (1.0 - fbm_med), 0.0, 0.90)
        base_body = c_deep[None, None, :] * (1.0 - flayed_w[:, :, None]) + c_muscle[None, None, :] * flayed_w[:, :, None]
        hide_w = np.clip(0.32 + 0.36 * muscle_bands + 0.26 * fbm_med, 0.0, 1.0) * sp.smoothstep_np(0.20, 0.80, ao)
        base_body = base_body * (1.0 - hide_w[:, :, None]) + c_hide[None, None, :] * hide_w[:, :, None]
        bone_w = np.clip(sp.smoothstep_np(0.12, 0.56, curv) * (0.60 + 0.40 * fbm_med) * sp.smoothstep_np(0.30, 0.88, ao), 0.0, 0.86)
        body_col = base_body * (1.0 - bone_w[:, :, None]) + c_bone[None, None, :] * bone_w[:, :, None]
        body_h = 0.44 + 0.24 * muscle_bands + 0.20 * capillaries + 0.12 * fbm_fine

        m = mat == sp.MAT_BODY
        rgb[m] = body_col[m]
        height[m] = body_h[m]

        m = mat == sp.MAT_EXO_CHITIN
        exo_lo = np.array([0.18, 0.15, 0.12], dtype=np.float32)
        exo_hi = np.array([0.64, 0.58, 0.46], dtype=np.float32)
        t_exo = np.clip(0.30 + 0.30 * fbm_med + 0.52 * sp.smoothstep_np(-0.05, 0.55, curv), 0.0, 1.0)
        rgb[m] = (exo_lo[None, None, :] * (1.0 - t_exo[:, :, None]) + exo_hi[None, None, :] * t_exo[:, :, None])[m]
        height[m] = (0.50 + 0.30 * t_exo + 0.12 * fbm_fine)[m]

        m = mat == sp.MAT_CONDUIT
        rings = 0.5 + 0.5 * np.sin((px * 20.0 + py * 36.0 + pz * 36.0) * 2.4)
        cond_lo = np.array([0.055, 0.060, 0.065], dtype=np.float32)
        cond_hi = np.array([0.29, 0.31, 0.32], dtype=np.float32)
        t_cond = np.clip(0.24 + 0.46 * rings + 0.34 * sp.smoothstep_np(0.0, 0.5, curv), 0.0, 1.0)
        rgb[m] = (cond_lo[None, None, :] * (1.0 - t_cond[:, :, None]) + cond_hi[None, None, :] * t_cond[:, :, None])[m]
        height[m] = (0.34 + 0.48 * rings + 0.08 * fbm_fine)[m]

        m = mat == sp.MAT_CHROME_TIP
        tip_lo = np.array([0.24, 0.21, 0.17], dtype=np.float32)
        tip_hi = np.array([0.80, 0.76, 0.66], dtype=np.float32)
        t_tip = np.clip(0.45 + 0.25 * fbm_fine + 0.38 * sp.smoothstep_np(0.0, 0.55, curv), 0.0, 1.0)
        rgb[m] = (tip_lo[None, None, :] * (1.0 - t_tip[:, :, None]) + tip_hi[None, None, :] * t_tip[:, :, None])[m]
        height[m] = (0.60 + 0.24 * fbm_fine)[m]

        m = mat == sp.MAT_UMBILICAL
        umb_lo = np.array([0.095, 0.022, 0.028], dtype=np.float32)
        umb_hi = np.array([0.33, 0.075, 0.090], dtype=np.float32)
        t_umb = np.clip(0.28 + 0.48 * capillaries + 0.28 * sp.smoothstep_np(0.0, 0.5, curv), 0.0, 1.0)
        rgb[m] = (umb_lo[None, None, :] * (1.0 - t_umb[:, :, None]) + umb_hi[None, None, :] * t_umb[:, :, None])[m]
        height[m] = (0.42 + 0.38 * capillaries + 0.10 * fbm_fine)[m]

        cavity_shade = np.clip(0.26 + 0.74 * ao, 0.14, 1.0) * np.clip(1.0 + 0.18 * curv, 0.76, 1.15)
        rgb *= cavity_shade[:, :, None]

        m = mat == sp.MAT_BIO_GLOW
        rgb[m] = np.array([0.74, 0.96, 0.16], dtype=np.float32)
        height[m] = 0.84
        glow[m] = np.uint32(1)
        return rgb, height, glow

    return shader


def build_a09_rig(rest_pos: np.ndarray) -> ArticulatedRig:
    rig = ArticulatedRig(rest_pos)
    rig.add_bone("pelvis", None, (0.0, 0.49, -0.36), (0.0, 0.49, -0.10), 0.17, gain=1.15)
    rig.add_bone("chest", "pelvis", (0.0, 0.49, -0.08), (0.0, 0.52, 0.24), 0.19, gain=1.25)
    rig.add_bone("head", "chest", (0.0, 0.53, 0.25), (0.0, 0.56, 0.52), 0.20, gain=1.40)
    rig.add_bone("jaw", "head", (0.0, 0.45, 0.34), (0.0, 0.38, 0.54), 0.075, gain=2.1)

    for tag, s in (("L", 1.0), ("R", -1.0)):
        rig.add_bone(f"fore_up_{tag}", "chest", (s * 0.195, 0.47, 0.17), (s * 0.280, 0.29, 0.03), 0.13, gain=1.45)
        rig.add_bone(f"fore_lo_{tag}", f"fore_up_{tag}", (s * 0.280, 0.29, 0.03), (s * 0.240, 0.02, 0.36), 0.14, gain=1.60)
        rig.add_bone(f"hind_up_{tag}", "pelvis", (s * 0.135, 0.48, -0.37), (s * 0.265, 0.31, -0.15), 0.13, gain=1.45)
        rig.add_bone(f"hind_lo_{tag}", f"hind_up_{tag}", (s * 0.265, 0.31, -0.15), (s * 0.250, 0.02, -0.36), 0.14, gain=1.60)

    rig.add_bone("tail_0", "pelvis", (0.0, 0.49, -0.41), (0.0, 0.55, -0.65), 0.11, gain=1.5)
    rig.finalize_weights()
    return rig


def animate_a09(rig: ArticulatedRig):
    """56-frame quadruped Chimera Hound animation: Stand(8), Walk(10), Run(8), Attack(10), Pain(5), Death(9), Leap(6)."""
    def deform(frame: int, rest_pos: np.ndarray, rest_nrm: np.ndarray) -> tuple[np.ndarray, np.ndarray]:
        rot: dict[str, tuple[float, float, float]] = {}
        trn: dict[str, tuple[float, float, float]] = {}
        clamp_ground = True

        # Clip 0: Stand (0..7, 8 frames, panting quadruped crouch & predatory head scan)
        if frame < 8:
            ph = (frame / 8.0) * math.tau
            breath = math.sin(ph)
            sway = math.sin(ph + 0.8)
            trn["pelvis"] = (0.0, -0.018 * (1.0 - breath), 0.0)
            rot["pelvis"] = (0.03 * breath, 0.05 * sway, 0.0)
            rot["chest"] = (0.04 * breath, 0.07 * sway, 0.02 * math.cos(ph))
            rot["head"] = (-0.05 * breath, 0.15 * math.sin(ph), 0.04 * sway)
            rot["jaw"] = (0.12 + 0.08 * max(0.0, breath), 0.0, 0.0)
            rot["fore_up_L"] = (0.04 * breath, 0.0, 0.0)
            rot["fore_up_R"] = (-0.04 * breath, 0.0, 0.0)
            rot["tail_0"] = (0.08 * breath, 0.18 * math.sin(ph), 0.0)

        # Clip 1: Walk (8..17, 10 frames, diagonal-gait hound prowl)
        elif frame < 18:
            ph = ((frame - 8) / 10.0) * math.tau
            s = math.sin(ph)
            c = math.cos(ph)
            trn["pelvis"] = (0.025 * s, 0.018 * abs(c), 0.0)
            rot["pelvis"] = (0.03 * c, -0.13 * s, 0.04 * s)
            rot["chest"] = (-0.03 * c, 0.15 * s, -0.04 * s)
            rot["head"] = (0.02 * c, -0.10 * s, 0.02 * c)
            rot["jaw"] = (0.14 + 0.06 * abs(s), 0.0, 0.0)
            rot["fore_up_L"] = (-0.42 * s, 0.0, 0.0)
            rot["fore_lo_L"] = (0.36 * max(0.0, c), 0.0, 0.0)
            rot["hind_up_R"] = (-0.44 * s, 0.0, 0.0)
            rot["hind_lo_R"] = (-0.34 * max(0.0, c), 0.0, 0.0)
            rot["fore_up_R"] = (0.42 * s, 0.0, 0.0)
            rot["fore_lo_R"] = (0.36 * max(0.0, -c), 0.0, 0.0)
            rot["hind_up_L"] = (0.44 * s, 0.0, 0.0)
            rot["hind_lo_L"] = (-0.34 * max(0.0, -c), 0.0, 0.0)
            rot["tail_0"] = (-0.06, 0.22 * s, 0.0)

        # Clip 2: Run (18..25, 8 frames, high-speed surface-hugging gallop for floor, walls & ceilings)
        elif frame < 26:
            ph = ((frame - 18) / 8.0) * math.tau
            s = math.sin(ph)
            c = math.cos(ph)
            trn["pelvis"] = (0.02 * c, 0.022 * abs(s), 0.03 * s)
            rot["pelvis"] = (0.14 * s, -0.14 * c, 0.05 * c)
            rot["chest"] = (-0.18 * s, 0.16 * c, -0.05 * c)
            rot["head"] = (0.06 * s - 0.06, -0.10 * c, 0.0)
            rot["jaw"] = (0.24 + 0.10 * abs(s), 0.0, 0.0)

            for tag, p_off in (("L", 0.0), ("R", 2.35)):
                fa = ph + p_off
                ha = ph + p_off + math.pi
                rot[f"fore_up_{tag}"] = (-0.64 * math.sin(fa), 0.0, 0.0)
                rot[f"fore_lo_{tag}"] = (0.48 * max(0.0, math.cos(fa)), 0.0, 0.0)
                rot[f"hind_up_{tag}"] = (-0.66 * math.sin(ha), 0.0, 0.0)
                rot[f"hind_lo_{tag}"] = (-0.44 * max(0.0, math.cos(ha)), 0.0, 0.0)

            rot["tail_0"] = (-0.18 + 0.12 * s, 0.20 * c, 0.0)

        # Clip 3: Attack (26..35, 10 frames: rearing quadruped pounce + gaping tusk bite + dual foreclaw rake)
        elif frame < 36:
            k = frame - 26
            if k <= 2:
                u = k / 2.0
                trn["pelvis"] = (0.0, -0.03 * u, -0.08 * u)
                rot["pelvis"] = (-0.28 * u, 0.0, 0.0)
                rot["chest"] = (-0.34 * u, 0.0, 0.0)
                rot["head"] = (-0.18 * u, 0.0, 0.0)
                rot["jaw"] = (0.52 * u, 0.0, 0.0)
                rot["fore_up_L"] = (-0.82 * u, 0.25 * u, -0.32 * u)
                rot["fore_up_R"] = (-0.82 * u, -0.25 * u, 0.32 * u)
                rot["fore_lo_L"] = (-0.35 * u, 0.0, 0.0)
                rot["fore_lo_R"] = (-0.35 * u, 0.0, 0.0)
            elif k <= 5:
                u = (k - 2) / 3.0
                punch = math.sin(u * math.pi * 0.65)
                trn["pelvis"] = (0.0, 0.03 * punch, 0.22 * punch)
                rot["pelvis"] = (0.16 * punch, 0.0, 0.0)
                rot["chest"] = (0.22 * punch, 0.0, 0.0)
                rot["head"] = (0.14 * punch, 0.0, 0.0)
                rot["jaw"] = (0.56 * (1.0 - 0.80 * u), 0.0, 0.0)
                rot["fore_up_L"] = (-0.55 * punch, -0.32 * punch, 0.24 * punch)
                rot["fore_up_R"] = (-0.55 * punch, 0.32 * punch, -0.24 * punch)
                rot["fore_lo_L"] = (-0.22 * punch, -0.24 * punch, 0.0)
                rot["fore_lo_R"] = (-0.22 * punch, 0.24 * punch, 0.0)
                rot["hind_up_L"] = (0.38 * punch, 0.0, 0.0)
                rot["hind_up_R"] = (0.32 * punch, 0.0, 0.0)
            else:
                u = 1.0 - (k - 5) / 4.0
                trn["pelvis"] = (0.0, 0.0, 0.14 * u)
                rot["chest"] = (0.12 * u, 0.0, 0.0)
                rot["jaw"] = (0.16 * u, 0.0, 0.0)
                rot["fore_up_L"] = (-0.22 * u, 0.0, 0.0)
                rot["fore_up_R"] = (-0.22 * u, 0.0, 0.0)

        # Clip 4: Pain (36..40, 5 frames)
        elif frame < 41:
            u = math.sin(((frame - 36 + 1) / 5.0) * math.pi)
            trn["pelvis"] = (0.0, -0.06 * u, -0.10 * u)
            rot["pelvis"] = (-0.16 * u, 0.20 * u, 0.12 * u)
            rot["chest"] = (0.22 * u, -0.24 * u, 0.14 * u)
            rot["head"] = (-0.34 * u, 0.28 * u, -0.18 * u)
            rot["jaw"] = (0.44 * u, 0.0, 0.0)
            rot["fore_up_L"] = (0.38 * u, 0.0, -0.28 * u)
            rot["fore_up_R"] = (0.28 * u, 0.0, 0.28 * u)

        # Clip 5: Death (41..49, 9 frames, sprawled quadruped collapse flat onto Y = 0)
        elif frame < 50:
            k = frame - 41
            if k <= 2:
                u = (k + 1) / 3.0
                rot["pelvis"] = (-0.18 * u, 0.16 * u, 0.18 * u)
                rot["chest"] = (-0.24 * u, -0.18 * u, 0.16 * u)
                rot["head"] = (-0.30 * u, 0.22 * u, 0.0)
                rot["jaw"] = (0.42 * u, 0.0, 0.0)
                rot["fore_up_L"] = (-0.42 * u, 0.20 * u, -0.45 * u)
                rot["fore_up_R"] = (-0.36 * u, -0.20 * u, 0.45 * u)
            else:
                u = (k - 2) / 6.0
                u_s = u * u * (3.0 - 2.0 * u)
                rot["pelvis"] = (-0.06 * u_s, 0.12 * u_s, 0.12 * u_s)
                rot["chest"] = (-0.08 * u_s, -0.14 * u_s, 0.14 * u_s)
                rot["head"] = (-0.38 * u_s, -0.18 * u_s, 0.92 * u_s)
                rot["jaw"] = (0.28 * u_s, 0.0, 0.0)
                rot["fore_up_L"] = (-0.18 * u_s, 0.16 * u_s, 1.08 * u_s)
                rot["fore_lo_L"] = (0.28 * u_s, 0.0, 0.08 * u_s)
                rot["fore_up_R"] = (-0.16 * u_s, -0.16 * u_s, -1.18 * u_s)
                rot["fore_lo_R"] = (0.32 * u_s, 0.0, -0.08 * u_s)
                rot["hind_up_L"] = (0.18 * u_s, -0.14 * u_s, 1.08 * u_s)
                rot["hind_lo_L"] = (-0.28 * u_s, 0.0, 0.08 * u_s)
                rot["hind_up_R"] = (0.16 * u_s, 0.14 * u_s, -1.18 * u_s)
                rot["hind_lo_R"] = (-0.30 * u_s, 0.0, -0.08 * u_s)
                rot["tail_0"] = (-0.06 * u_s, 0.34 * u_s, 0.85 * u_s)

        # Clip 6: Capsule Breach Leap (50..55, 6 frames)
        else:
            k = frame - 50
            if k == 0:
                clamp_ground = False
                trn["pelvis"] = (0.0, 0.16, 0.0)
                rot["pelvis"] = (0.45, 0.0, 0.0)
                rot["chest"] = (0.48, 0.0, 0.0)
                rot["head"] = (0.40, 0.0, 0.0)
                rot["fore_up_L"] = (0.55, 0.0, 0.22)
                rot["fore_lo_L"] = (0.68, 0.0, 0.0)
                rot["fore_up_R"] = (0.55, 0.0, -0.22)
                rot["fore_lo_R"] = (0.68, 0.0, 0.0)
                rot["hind_up_L"] = (-0.65, 0.0, 0.0)
                rot["hind_lo_L"] = (-0.72, 0.0, 0.0)
                rot["hind_up_R"] = (-0.65, 0.0, 0.0)
                rot["hind_lo_R"] = (-0.72, 0.0, 0.0)
            elif k <= 3:
                clamp_ground = False
                u = k / 3.0
                trn["pelvis"] = (0.0, 0.12 * (1.0 - 0.5 * u), 0.10 * u)
                rot["pelvis"] = (-0.16 * u, 0.0, 0.0)
                rot["chest"] = (-0.12 * u, 0.0, 0.0)
                rot["head"] = (-0.14 * u, 0.0, 0.0)
                rot["jaw"] = (0.46 * u, 0.0, 0.0)
                rot["fore_up_L"] = (-0.78 * u, 0.18 * u, -0.26 * u)
                rot["fore_up_R"] = (-0.78 * u, -0.18 * u, 0.26 * u)
                rot["hind_up_L"] = (0.58 * u, 0.0, -0.16 * u)
                rot["hind_up_R"] = (0.58 * u, 0.0, 0.16 * u)
            else:
                u = 1.0 - (k - 4) * 0.55
                trn["pelvis"] = (0.0, -0.07 * u, 0.04 * u)
                rot["chest"] = (0.14 * u, 0.0, 0.0)
                rot["fore_up_L"] = (-0.24 * u, 0.0, -0.18 * u)
                rot["fore_up_R"] = (-0.24 * u, 0.0, 0.18 * u)
                rot["hind_up_L"] = (-0.28 * u, 0.0, 0.0)
                rot["hind_up_R"] = (-0.28 * u, 0.0, 0.0)

        return rig.evaluate(rest_pos, rest_nrm, rot, trn, ground_clamp=clamp_ground)

    return deform


def build_a09_pod_mesh() -> bpy.types.Object:
    """Coiled suspended quadruped Chimera Hound A-09 floating inside incubator capsules (`specimen_a09.smdl`)."""
    obj = build_a09_combat_mesh()
    me = obj.data
    n_v = len(me.vertices)
    coords = np.empty(n_v * 3, dtype=np.float32)
    norms = np.empty(n_v * 3, dtype=np.float32)
    me.vertices.foreach_get("co", coords)
    me.vertices.foreach_get("normal", norms)
    coords = coords.reshape((-1, 3))
    norms = norms.reshape((-1, 3))

    rig = build_a09_rig(coords)
    rot = {
        "pelvis": (-1.10, 0.0, 0.0),
        "chest": (0.32, 0.0, 0.0),
        "head": (0.58, 0.0, 0.0),
        "jaw": (0.14, 0.0, 0.0),
        "fore_up_L": (0.48, -0.18, 0.22),
        "fore_lo_L": (0.62, 0.0, 0.0),
        "fore_up_R": (0.48, 0.18, -0.22),
        "fore_lo_R": (0.62, 0.0, 0.0),
        "hind_up_L": (-0.68, 0.0, 0.14),
        "hind_lo_L": (-0.64, 0.0, 0.0),
        "hind_up_R": (-0.68, 0.0, -0.14),
        "hind_lo_R": (-0.64, 0.0, 0.0),
        "tail_0": (0.35, 0.20, 0.0),
    }
    p_pos, _ = rig.evaluate(coords, norms, rot, ground_clamp=False)
    center = 0.5 * (p_pos.min(axis=0) + p_pos.max(axis=0))
    p_pos[:, 0] -= center[0]
    p_pos[:, 1] -= center[1] - 0.06
    p_pos[:, 2] -= center[2] - 0.04
    me.vertices.foreach_set("co", p_pos.ravel())
    me.update()

    bm = bmesh.new()
    bm.from_mesh(me)
    mat_layer = bm.faces.layers.int.get("mat_id") or bm.faces.layers.int.new("mat_id")
    for s in (-1.0, 1.0):
        sp.sweep_biomech_tube(
            bm, mat_layer,
            [
                (s * 0.10, 0.30, -0.04),
                (s * 0.21, 0.58, -0.17),
                (s * 0.23, 0.90, -0.18),
                (s * 0.17, 1.22, -0.14),
            ],
            0.022, 0.028, sp.MAT_CONDUIT, steps=18, sides=8, corrugation_amp=0.14, corrugation_freq=16.0,
        )
    sp.sweep_biomech_tube(
        bm, mat_layer,
        [
            (0.0, -0.04, 0.08),
            (-0.08, -0.18, 0.20),
            (-0.23, -0.48, 0.16),
            (-0.26, -0.92, -0.04),
            (-0.18, -1.32, -0.11),
        ],
        0.032, 0.026, sp.MAT_UMBILICAL, steps=22, sides=8, corrugation_amp=0.11, corrugation_freq=15.0,
    )
    bmesh.ops.triangulate(bm, faces=bm.faces[:])
    bm.to_mesh(me)
    bm.free()
    me.update()
    return obj


def export_a09_specimen(out_dir: pathlib.Path) -> None:
    obj = build_a09_combat_mesh()
    sb.unwrap_object(obj)

    rig_holder: list[ArticulatedRig] = []
    anim_fn_holder = []

    def deform_wrapper(frame_idx: int, rest_pos: np.ndarray, rest_nrm: np.ndarray):
        if not rig_holder:
            rig = build_a09_rig(rest_pos)
            rig_holder.append(rig)
            anim_fn_holder.append(animate_a09(rig))
        return anim_fn_holder[0](frame_idx, rest_pos, rest_nrm)

    sb.export_smd2_animated(
        obj,
        out_dir / "specimen_a09_combat.mdl",
        tex_size=512,
        shader_fn=make_a09_shader(),
        frame_count=56,
        deform_fn=deform_wrapper,
        coord_fn=to_engine_coords,
        max_ao_dist=0.42,
        pre_unwrapped=True,
    )

    pod_obj = build_a09_pod_mesh()
    sb.export_smdl_object(
        pod_obj,
        out_dir / "specimen_a09.smdl",
        tex_size=512,
        shader_fn=make_a09_shader(),
        max_ao_dist=0.45,
    )


def export_combat_specimen(out_dir: pathlib.Path, mature: bool) -> None:
    obj = build_a07_combat_mesh() if mature else build_a08_combat_mesh()
    sb.unwrap_object(obj)

    rig_holder: list[ArticulatedRig] = []
    anim_fn_holder = []

    def deform_wrapper(frame_idx: int, rest_pos: np.ndarray, rest_nrm: np.ndarray):
        if not rig_holder:
            rig = build_a07_rig(rest_pos) if mature else build_a08_rig(rest_pos)
            rig_holder.append(rig)
            anim_fn_holder.append(animate_biped_mutant(rig, mature=mature))
        return anim_fn_holder[0](frame_idx, rest_pos, rest_nrm)

    name = "specimen_a07_combat.mdl" if mature else "specimen_a08_combat.mdl"
    shader = make_a07_shader() if mature else make_a08_shader()
    sb.export_smd2_animated(
        obj,
        out_dir / name,
        tex_size=512,
        shader_fn=shader,
        frame_count=56,
        deform_fn=deform_wrapper,
        coord_fn=to_engine_coords,
        max_ao_dist=0.45,
        pre_unwrapped=True,
    )


def main() -> None:
    argv = sys.argv[sys.argv.index("--") + 1 :] if "--" in sys.argv else []
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=pathlib.Path)
    parser.add_argument("--only-a09", action="store_true", help="Only build specimen_a09_combat.mdl and specimen_a09.smdl")
    args = parser.parse_args(argv)
    if not args.only_a09:
        export_combat_specimen(args.output, mature=True)
        export_combat_specimen(args.output, mature=False)
    export_a09_specimen(args.output)


if __name__ == "__main__":
    main()
