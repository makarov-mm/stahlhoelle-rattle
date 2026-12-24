"""Generate Bay 02 (Autopsy B-14) and Bay 03 (Observer) `.smdl` models in Blender 5.3+."""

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

# Material IDs for Autopsy Remains (B-14)
AM_SUIT = 0       # Weathered dark slate-olive tactical combat uniform
AM_DARK_GEAR = 1  # Contoured charcoal flak-vest plates, tactical belt, combat boots & straps
AM_METAL = 2      # Surgical stainless-steel rib retractor, scalpel, buckles & dog-tags
AM_PALE_SKIN = 3  # Pallid bloodless rigor-mortis human skin (face, neck, bare forearm & hands)
AM_HAIR = 4       # Matted dark cropped hair, eyebrows & stubble
AM_VISOR = 5      # Cracked discarded dark combat visor & sunken dark eye irises
AM_FLESH = 6      # Raw striated subdermal muscle flaps, burst thoracic cavity & spilled viscera
AM_BLOOD = 7      # Coagulated dark arterial blood pool & wet visceral sheen
AM_BONE = 8       # Curved flat anatomical human ribs, fractured sternum & teeth
AM_GLOW = 9       # Dim amber biotelemetry sensor LED on torn chest harness


def _add_subsurf_quad_grid(
    bm_out: bmesh.types.BMesh,
    mat_layer,
    grid_pts: list[list[tuple[float, float, float]]],
    outer_mat: int,
    inner_mat: int,
    thickness: float = 0.012,
    subdiv_levels: int = 2,
) -> None:
    """Build a true Catmull-Clark Subdivision-Surface + Solidify polygonal shell and merge into `bm_out`."""
    tmp_me = bpy.data.meshes.new("_SubsurfPatchMe")
    tmp_obj = bpy.data.objects.new("_SubsurfPatchObj", tmp_me)
    bpy.context.collection.objects.link(tmp_obj)

    bm_p = bmesh.new()
    rows = len(grid_pts)
    cols = len(grid_pts[0])
    v_grid = [[bm_p.verts.new(pt) for pt in row] for row in grid_pts]
    for r in range(rows - 1):
        for c in range(cols - 1):
            f = bm_p.faces.new((v_grid[r][c], v_grid[r + 1][c], v_grid[r + 1][c + 1], v_grid[r][c + 1]))
            f.smooth = True
    bm_p.to_mesh(tmp_me)
    bm_p.free()
    tmp_me.update()

    bpy.context.view_layer.objects.active = tmp_obj
    sub = tmp_obj.modifiers.new("Sub", "SUBSURF")
    sub.levels = subdiv_levels
    sub.render_levels = subdiv_levels
    bpy.ops.object.modifier_apply(modifier=sub.name)

    if thickness > 1e-5:
        sol = tmp_obj.modifiers.new("Sol", "SOLIDIFY")
        sol.thickness = thickness
        sol.offset = 0.0
        sol.material_offset = 1
        sol.material_offset_rim = 1
        bpy.ops.object.modifier_apply(modifier=sol.name)

    bm_res = bmesh.new()
    bm_res.from_mesh(tmp_obj.data)
    v_map = {}
    for v in bm_res.verts:
        v_map[v.index] = bm_out.verts.new(v.co)
    for f in bm_res.faces:
        nf = bm_out.faces.new(tuple(v_map[v.index] for v in f.verts))
        nf[mat_layer] = inner_mat if f.material_index > 0 else outer_mat
        nf.smooth = True
    bm_res.free()

    bpy.data.objects.remove(tmp_obj, do_unlink=True)
    bpy.data.meshes.remove(tmp_me)


def _add_polygonal_combat_boot(
    bm_out: bmesh.types.BMesh,
    mat_layer,
    ankle_pos: tuple[float, float, float],
    splay_rad: float,
    mat_upper: int = AM_DARK_GEAR,
    mat_sole: int = AM_METAL,
) -> None:
    """Build a contoured Catmull-Clark subdivided polygonal tactical combat boot lying on slab y = 1.208."""
    ax, ay, az = ankle_pos
    cs, ss = math.cos(splay_rad), math.sin(splay_rad)
    # Profiles along +X (leg -> heel/sole): (dx, foot_up_shift, width_half, back_heel, front_toe)
    profiles = [
        (-0.13, 0.00, 0.064, 0.064, 0.066),  # upper boot cuff wrapping lower trouser leg
        (-0.04, 0.00, 0.058, 0.062, 0.068),  # narrow ankle flex zone
        (0.03, 0.020, 0.062, 0.068, 0.105),  # heel resting on slab + rising laced instep
        (0.08, 0.065, 0.065, 0.085, 0.145),  # mid-foot arch + tongue
        (0.115, 0.085, 0.064, 0.082, 0.152), # ball & rounded tactical toe-box pointing up/splayed
        (0.138, 0.082, 0.058, 0.076, 0.146), # lugged rubber/steel outsole face (+X)
    ]
    tmp_me = bpy.data.meshes.new("_BootMe")
    tmp_obj = bpy.data.objects.new("_BootObj", tmp_me)
    bpy.context.collection.objects.link(tmp_obj)
    bm_b = bmesh.new()

    sides = 12
    rings = []
    for dx, up_s, wh, hb, tf in profiles:
        rv = []
        for j in range(sides):
            ang = (j / sides) * math.tau
            ca, sa = math.cos(ang), math.sin(ang)
            r_up = tf if sa >= 0.0 else hb
            # Local foot cross-section: `lx` across width, `ly` toward toe (+Y when splay=0)
            lx = ca * wh
            ly = up_s + sa * r_up
            # Rotate `(lx, ly)` in YZ plane around leg axis `+X` by `splay_rad`!
            wy = max(1.208, ay + ly * cs - lx * ss)
            wz = az + ly * ss + lx * cs
            rv.append(bm_b.verts.new((ax + dx, wy, wz)))
        rings.append(rv)

    for i in range(len(rings) - 1):
        r0, r1 = rings[i], rings[i + 1]
        for j in range(sides):
            jn = (j + 1) % sides
            bm_b.faces.new((r0[j], r1[j], r1[jn], r0[jn])).smooth = True
    c0 = bm_b.verts.new((ax - 0.135, ay, az))
    sole_y = max(1.212, ay + 0.082 * cs)
    sole_z = az + 0.082 * ss
    c1 = bm_b.verts.new((ax + 0.142, sole_y, sole_z))
    for j in range(sides):
        jn = (j + 1) % sides
        bm_b.faces.new((c0, rings[0][jn], rings[0][j])).smooth = True
        bm_b.faces.new((c1, rings[-1][j], rings[-1][jn])).smooth = True

    bm_b.to_mesh(tmp_me)
    bm_b.free()
    tmp_me.update()

    bpy.context.view_layer.objects.active = tmp_obj
    sub = tmp_obj.modifiers.new("Sub", "SUBSURF")
    sub.levels = 1
    bpy.ops.object.modifier_apply(modifier=sub.name)

    bm_res = bmesh.new()
    bm_res.from_mesh(tmp_obj.data)
    v_map = {v.index: bm_out.verts.new((v.co.x, max(1.208, v.co.y), v.co.z)) for v in bm_res.verts}
    for f in bm_res.faces:
        cent = f.calc_center_median()
        nf = bm_out.faces.new(tuple(v_map[v.index] for v in f.verts))
        nf[mat_layer] = mat_sole if (cent.x > ax + 0.118) else mat_upper
        nf.smooth = True
    bm_res.free()
    bpy.data.objects.remove(tmp_obj, do_unlink=True)
    bpy.data.meshes.remove(tmp_me)


def build_autopsy_remains() -> bpy.types.Object:
    """True polygonal Subdivision-Surface + sculpted anatomical eviscerated soldier on slab B-14 (y = 1.206)."""
    reset_scene()
    mb, mb_obj = new_metaball("AutopsyBody", resolution=0.011)

    # 1. Sculpted Anatomical Human Head & Neck tilted back & turned slightly toward viewer (+Z) at x ~ -0.90
    # Cranium, brow ridge, cheekbones, jaw, chin & taut neck muscles (NO white ball helmet!)
    add_meta_ellipsoid(mb, (-0.93, 1.335, -0.04), (0.118, 0.102, 0.094), rot_euler=(0.32, 0.14, 0.22), stiffness=2.0)
    add_meta_ellipsoid(mb, (-0.84, 1.355, 0.005), (0.088, 0.082, 0.078), rot_euler=(0.35, 0.12, 0.15), stiffness=2.05)
    # Brow ridge, nose bridge, cheekbones & parted rigor-mortis chin
    add_meta_capsule(mb, (-0.885, 1.425, -0.025), (-0.875, 1.415, 0.055), 0.022, stiffness=2.2)
    add_meta_capsule(mb, (-0.875, 1.425, 0.018), (-0.828, 1.432, 0.036), 0.016, stiffness=2.25)  # nose bridge
    add_meta_capsule(mb, (-0.845, 1.385, 0.062), (-0.815, 1.365, 0.045), 0.024, stiffness=2.15)  # right cheekbone
    add_meta_capsule(mb, (-0.795, 1.355, 0.028), (-0.775, 1.362, 0.042), 0.026, stiffness=2.15)  # jaw / chin
    # Negative orbital eye sockets & parted agonized mouth hollow!
    add_meta_ellipsoid(mb, (-0.865, 1.422, -0.004), (0.020, 0.018, 0.020), stiffness=2.4, negative=True)
    add_meta_ellipsoid(mb, (-0.858, 1.412, 0.048), (0.020, 0.018, 0.020), stiffness=2.4, negative=True)
    add_meta_ellipsoid(mb, (-0.805, 1.392, 0.044), (0.024, 0.022, 0.024), stiffness=2.5, negative=True)
    # Muscular neck & sternocleidomastoid tendons connecting head to shoulders
    add_meta_capsule(mb, (-0.81, 1.325, -0.02), (-0.65, 1.335, -0.04), 0.066, stiffness=2.0)
    add_meta_capsule(mb, (-0.79, 1.345, 0.025), (-0.64, 1.355, 0.04), 0.026, stiffness=2.15)

    # 2. Continuous Human Torso, Shoulders & Pelvis with Deep Excavated Thoracic-Abdominal Cavity!
    add_meta_capsule(mb, (-0.64, 1.34, -0.04), (0.18, 1.32, -0.03), 0.148, stiffness=2.0)
    add_meta_ellipsoid(mb, (-0.42, 1.35, -0.04), (0.28, 0.145, 0.215), stiffness=2.0)  # ribcage mass
    add_meta_ellipsoid(mb, (-0.12, 1.33, -0.035), (0.20, 0.132, 0.185), stiffness=2.0)  # waist / flanks
    add_meta_ellipsoid(mb, (0.18, 1.325, -0.03), (0.165, 0.128, 0.195), stiffness=2.0)  # pelvis
    for s in (-1.0, 1.0):
        add_meta_ellipsoid(mb, (-0.56, 1.345, -0.04 + s * 0.215), (0.095, 0.088, 0.092), stiffness=2.0)
    # Deep negative carves excavating the entire burst sternum & upper abdomen down to the spine!
    add_meta_ellipsoid(mb, (-0.36, 1.46, -0.035), (0.25, 0.125, 0.145), stiffness=2.45, negative=True)
    add_meta_ellipsoid(mb, (-0.16, 1.44, -0.025), (0.17, 0.110, 0.125), stiffness=2.40, negative=True)

    # 3. BOTH Continuous Intact Human Arms & Hands (NO detached red-capped sausage pieces!)
    # Viewer-side (right) arm: bent across the front of the slab, bare forearm & open curled hand near front edge
    add_meta_curve(
        mb,
        [(-0.55, 1.34, 0.18), (-0.38, 1.285, 0.34), (-0.16, 1.255, 0.43), (0.04, 1.242, 0.48)],
        0.070, 0.044, segs=12,
    )
    add_meta_ellipsoid(mb, (0.09, 1.236, 0.49), (0.048, 0.024, 0.038), rot_euler=(0.15, -0.18, 0.0), stiffness=2.1)
    # Rear (left) arm: draped naturally along the rear slab
    add_meta_curve(
        mb,
        [(-0.56, 1.34, -0.24), (-0.35, 1.285, -0.36), (-0.10, 1.255, -0.40), (0.12, 1.242, -0.39)],
        0.070, 0.044, segs=12,
    )
    add_meta_ellipsoid(mb, (0.17, 1.236, -0.385), (0.046, 0.024, 0.036), stiffness=2.1)

    # 4. BOTH Continuous Intact Human Legs in Wrinkled Tactical Trousers (asymmetric rigor-mortis sprawl!)
    # Rear (left) leg extended straight-outward (`z ~ -0.19`)
    add_meta_curve(
        mb,
        [(0.20, 1.32, -0.14), (0.58, 1.295, -0.19), (0.98, 1.275, -0.21)],
        0.096, 0.062, segs=14,
    )
    # Viewer-side (right) leg bent slightly at the knee & turned outward (`knee y = 1.365, z = +0.18`)
    add_meta_curve(
        mb,
        [(0.20, 1.32, 0.08), (0.58, 1.362, 0.19), (0.98, 1.275, 0.24)],
        0.098, 0.062, segs=14,
    )

    def sculpt_corpse(coords: np.ndarray, _norms: np.ndarray) -> np.ndarray:
        x, y, z = coords[:, 0], coords[:, 1], coords[:, 2]
        # Cloth tension folds on trousers & sleeves (`x > -0.68`) vs fine skin/muscle detail on head & bare hand
        is_cloth = smoothstep_np(-0.72, -0.58, x) * (1.0 - smoothstep_np(-0.24, -0.06, x) * smoothstep_np(0.32, 0.42, z))
        cloth_folds = (
            0.0048 * np.sin(x * 34.0 + np.sin(z * 17.0) * 2.4)
            + 0.0032 * np.cos(x * 58.0 - z * 24.0)
        ) * is_cloth
        fine_anat = 0.0022 * (fbm3_np(x * 16.0, y * 16.0, z * 16.0, 3) - 0.5)
        return (cloth_folds + fine_anat).astype(np.float32)

    body_obj = remesh_metaball(mb, mb_obj, voxel_size=0.0095, target_faces=11000, sculpt_fn=sculpt_corpse)

    bm = bmesh.new()
    bm.from_mesh(body_obj.data)
    mat_layer = bm.faces.layers.int.new("mat_id")
    for f in bm.faces:
        c = f.calc_center_median()
        n = f.normal
        if c.x < -0.71:
            # Head & neck: cropped dark hair on back/crown of skull; recessed eye hollows; natural human skin on face
            if c.x < -0.89 and (c.y < 1.39 or c.z < -0.045):
                f[mat_layer] = AM_HAIR
            elif -0.878 < c.x < -0.842 and c.y > 1.402 and (-0.020 < c.z < 0.004 or 0.034 < c.z < 0.058) and n.y < 0.55:
                f[mat_layer] = AM_VISOR
            elif -0.816 < c.x < -0.794 and 1.375 < c.y < 1.398 and 0.032 < c.z < 0.056 and n.x > 0.2:
                f[mat_layer] = AM_BLOOD  # deep dark parted mouth interior only (no red lipstick ring!)
            else:
                f[mat_layer] = AM_PALE_SKIN
        elif -0.59 < c.x < 0.04 and (c.y > 1.355 or c.z > 0.04) and abs(c.z + 0.01) < 0.165 and c.y > 1.31:
            # Deep excavated thoracic-abdominal cavity interior tilted toward viewer (+Z)
            f[mat_layer] = AM_FLESH
        elif c.x > -0.22 and c.z > 0.36:
            f[mat_layer] = AM_PALE_SKIN
        elif c.x > 0.04 and c.z < -0.34:
            f[mat_layer] = AM_PALE_SKIN
        else:
            f[mat_layer] = AM_SUIT

    # 5. Articulated 5-Fingered Human Hands (curled rigor-mortis fingers on both hands!)
    for f_idx, spread in enumerate((-0.026, -0.009, 0.009, 0.026)):
        curl = 0.014 + 0.005 * (f_idx in (1, 2))
        fz = 0.475 + spread * 0.9
        fx0 = 0.125 + abs(spread) * 0.15
        sweep_tube(
            bm, mat_layer,
            [(fx0, 1.236, fz), (fx0 + 0.042, 1.232 + curl, fz + 0.012), (fx0 + 0.068, 1.215, fz + 0.006)],
            0.0095, 0.0062, AM_PALE_SKIN, steps=7, sides=7,
        )
    sweep_tube(
        bm, mat_layer,
        [(0.095, 1.238, 0.455), (0.132, 1.226, 0.432), (0.154, 1.216, 0.425)],
        0.0105, 0.0068, AM_PALE_SKIN, steps=6, sides=7,
    )
    for f_idx, spread in enumerate((-0.024, -0.008, 0.008, 0.024)):
        fz = -0.385 + spread
        sweep_tube(
            bm, mat_layer,
            [(0.205, 1.234, fz), (0.248, 1.228, fz - 0.008), (0.268, 1.214, fz - 0.012)],
            0.0092, 0.0060, AM_PALE_SKIN, steps=6, sides=7,
        )

    # 6. Polygonal Catmull-Clark Subdivided (`SUBSURF`) Split Flak-Vest & Peeled-Back Skin/Muscle Flaps!
    # Rear (-Z) flap curls UP behind the cavity (`y ~ 1.50`), while Viewer-side (+Z) flap peels OUT & DOWN (`y ~ 1.25..1.34`)
    # so the entire gaping eviscerated ribcage & organs are wide open toward the observation window!
    rear_vest = []
    front_vest = []
    for r, xv in enumerate((-0.59, -0.44, -0.29, -0.14)):
        wf = 0.03 * math.sin(r * 1.1)
        rear_vest.append([
            (xv, 1.27, -0.25),
            (xv, 1.38, -0.24 - wf),
            (xv, 1.46, -0.21 - wf),
            (xv, 1.50, -0.25 - wf),
        ])
        front_vest.append([
            (xv, 1.33, 0.14),
            (xv, 1.31, 0.21 + wf),
            (xv, 1.26, 0.27 + wf),
            (xv, 1.225, 0.33 + wf),
        ])
    _add_subsurf_quad_grid(bm, mat_layer, rear_vest, AM_DARK_GEAR, AM_FLESH, thickness=0.015, subdiv_levels=2)
    _add_subsurf_quad_grid(bm, mat_layer, front_vest, AM_FLESH, AM_DARK_GEAR, thickness=0.015, subdiv_levels=2)

    rear_flap = []
    front_flap = []
    for r, xv in enumerate((-0.55, -0.43, -0.31, -0.19, -0.07)):
        jag = 0.018 * (1 if r % 2 == 0 else -1)
        curl = 0.035 * math.sin((r / 4.0) * math.pi)
        rear_flap.append([
            (xv, 1.38, -0.14),
            (xv, 1.46, -0.16 - curl * 0.5),
            (xv + jag * 0.5, 1.52 + curl * 0.3, -0.20 - curl),
            (xv + jag, 1.49, -0.25 - curl),
        ])
        # Front peeled-open flesh flap draped outward over the right chest rim, raw red inner muscle facing UP/+Z!
        front_flap.append([
            (xv, 1.355, 0.095),
            (xv, 1.368, 0.155 + curl * 0.4),
            (xv + jag * 0.5, 1.335, 0.215 + curl * 0.8),
            (xv + jag, 1.285, 0.265 + curl),
        ])
    _add_subsurf_quad_grid(bm, mat_layer, rear_flap, AM_PALE_SKIN, AM_FLESH, thickness=0.013, subdiv_levels=2)
    _add_subsurf_quad_grid(bm, mat_layer, front_flap, AM_FLESH, AM_PALE_SKIN, thickness=0.013, subdiv_levels=2)

    # 7. 7 Pairs of Thick Curved, Flat, Anatomically Tapered & Fractured Human Ribs Tilted Toward Viewer (+Z)!
    for i in range(7):
        u = i / 6.0
        rx = -0.54 + i * 0.070
        rib_arch = 1.0 - 0.22 * (u ** 1.5)
        splay = 0.030 * math.sin(i * 2.3)
        # Rear (-Z) ribs curve high up and forward over the open red cavity (`y` up to `1.57`)
        sweep_tube(
            bm, mat_layer,
            [
                (rx - 0.015, 1.32, -0.08),
                (rx, 1.40, -0.19 * rib_arch),
                (rx + 0.015, 1.50, -0.16 * rib_arch),
                (rx + 0.026 + splay, 1.565 + 0.022 * (i % 2), -0.085 - 0.03 * (i % 3)),
            ],
            0.025, 0.0085, AM_BONE, steps=14, sides=8, flatten=0.38,
        )
        # Viewer-side (+Z) fractured ribs arch outward toward the observation glass (`z = +0.16..+0.24, y = 1.45..1.52`)!
        sweep_tube(
            bm, mat_layer,
            [
                (rx - 0.012, 1.31, 0.01),
                (rx, 1.36, 0.13 * rib_arch),
                (rx + 0.014, 1.43, 0.18 * rib_arch),
                (rx + 0.024 - splay, 1.485 + 0.025 * ((i + 1) % 2), 0.145 + 0.035 * (i % 3)),
            ],
            0.025, 0.0085, AM_BONE, steps=14, sides=8, flatten=0.38,
        )

    # Exposed thoracic spine vertebrae deep at the bottom of the excavated chest (`y ~ 1.335`)
    for k in range(7):
        vx = -0.51 + k * 0.065
        add_ellipsoid_mesh(bm, mat_layer, (vx, 1.345, -0.035), (0.024, 0.020, 0.028), AM_BONE, segments=10, rings=6)

    # 8. Glistening Internal Thoracic Organs & Coiled Spilled Viscera over the Right Flank!
    organs = [
        ((-0.44, 1.395, -0.085), (0.095, 0.048, 0.058), (0.1, 0.2, 0.0)),   # collapsed left lung lobe
        ((-0.43, 1.390, 0.025), (0.090, 0.045, 0.055), (-0.1, -0.15, 0.0)), # collapsed right lung lobe
        ((-0.26, 1.405, -0.045), (0.085, 0.052, 0.075), (0.0, 0.3, 0.1)),   # ruptured diaphragm / liver mass
    ]
    for center, rad, rot in organs:
        add_ellipsoid_mesh(bm, mat_layer, center, rad, AM_FLESH, rot_euler=rot, segments=16, rings=10)

    # Coiled glistening intestinal loops spilling from the lower burst cavity onto the front-right slab (`z = +0.04..+0.31`)
    intestine_coils = [
        [(-0.18, 1.42, -0.01), (-0.12, 1.44, 0.09), (-0.06, 1.38, 0.19), (-0.14, 1.28, 0.26), (-0.05, 1.235, 0.32)],
        [(-0.08, 1.41, -0.04), (-0.02, 1.43, 0.07), (0.03, 1.35, 0.17), (-0.03, 1.255, 0.24), (-0.13, 1.230, 0.29)],
        [(-0.22, 1.40, 0.03), (-0.19, 1.34, 0.15), (-0.25, 1.255, 0.23), (-0.17, 1.228, 0.33)],
    ]
    for coil in intestine_coils:
        sweep_tube(
            bm, mat_layer, coil, 0.026, 0.021, AM_FLESH,
            steps=20, sides=10, corrugation_amp=0.14, corrugation_freq=14.0,
        )

    # 9. Contoured Polygonal `SUBSURF` Combat Boots, Tactical Belt & Discarded Cracked Combat Helmet
    _add_polygonal_combat_boot(bm, mat_layer, (1.02, 1.275, -0.21), splay_rad=-0.28)
    _add_polygonal_combat_boot(bm, mat_layer, (1.01, 1.275, 0.245), splay_rad=0.62)

    # Contoured tactical belt & angled magazine pouches around waist (`x ~ 0.12`)
    add_lathe(
        bm, mat_layer, (0.09, 1.325, -0.03), (1.0, 0.0, 0.0),
        [(0.0, 0.165), (0.012, 0.184), (0.075, 0.184), (0.088, 0.165)],
        AM_DARK_GEAR, sides=24,
    )
    add_box_beveled(bm, mat_layer, (0.13, 1.455, 0.09), (0.075, 0.048, 0.095), AM_DARK_GEAR, rot_euler=(0.45, 0.0, 0.0), bevel=0.012)
    add_box_beveled(bm, mat_layer, (0.13, 1.365, 0.175), (0.095, 0.085, 0.058), AM_DARK_GEAR, rot_euler=(0.18, 0.08, 0.0), bevel=0.014)
    add_ellipsoid_mesh(bm, mat_layer, (-0.52, 1.455, 0.195), (0.014, 0.010, 0.014), AM_GLOW, segments=10, rings=6)

    # Discarded cracked dark tactical helmet shell lying upside-down/tilted in back-left corner of slab (`x = -1.16, z = -0.32`)
    helm_grid = []
    for r in range(5):
        phi = (r / 4.0) * 1.35
        row = []
        for c in range(7):
            th = (c / 6.0 - 0.5) * 2.5
            rad = 0.115
            hx = -1.14 + rad * math.sin(phi) * math.cos(th)
            hy = 1.22 + 0.095 * (1.0 - math.cos(phi)) + 0.02 * math.sin(th)
            hz = -0.31 + rad * math.sin(phi) * math.sin(th)
            row.append((hx, max(1.210, hy), hz))
        helm_grid.append(row)
    _add_subsurf_quad_grid(bm, mat_layer, helm_grid, AM_DARK_GEAR, AM_VISOR, thickness=0.012, subdiv_levels=2)

    # 10. Stainless-Steel Surgical Instruments on the Front Slab (Finochietto Rib-Retractor & Bloody Scalpel)
    # Rib-spreader rack & twin curved blades lying at `x = -0.66, z = +0.36, y = 1.218`
    sweep_tube(bm, mat_layer, [(-0.75, 1.218, 0.33), (-0.55, 1.218, 0.38)], 0.008, 0.008, AM_METAL, steps=6, sides=8, flatten=0.45)
    for off in (-0.06, 0.06):
        bx = -0.65 + off
        bz = 0.355 + off * 0.25
        sweep_tube(bm, mat_layer, [(bx, 1.218, bz), (bx + 0.01, 1.220, bz - 0.13), (bx + 0.015, 1.242, bz - 0.145)], 0.007, 0.005, AM_METAL, steps=8, sides=8, flatten=0.45)
    # Surgical scalpel lying near spilled viscera (`x = -0.34, z = +0.46`)
    sweep_tube(bm, mat_layer, [(-0.42, 1.215, 0.48), (-0.31, 1.215, 0.45)], 0.0055, 0.0045, AM_METAL, steps=6, sides=8, flatten=0.4)
    sweep_tube(bm, mat_layer, [(-0.31, 1.215, 0.45), (-0.265, 1.214, 0.438)], 0.0050, 0.0012, AM_METAL, steps=5, sides=6, flatten=0.25)

    # 11. Irregular Coagulated Arterial Blood Pool & Runoff Streams across the Slab (`y = 1.208..1.214`)
    blood_pools = [
        ((-0.26, 1.209, 0.12), (0.64, 0.008, 0.36), (0.0, 0.11, 0.0)),
        ((-0.08, 1.209, 0.31), (0.36, 0.008, 0.24), (0.0, -0.18, 0.0)),
        ((-0.44, 1.209, -0.12), (0.38, 0.007, 0.25), (0.0, 0.09, 0.0)),
        ((0.46, 1.208, 0.18), (0.28, 0.007, 0.18), (0.0, 0.22, 0.0)),
        ((-0.82, 1.208, 0.04), (0.19, 0.006, 0.15), (0.0, -0.12, 0.0)),
    ]
    for center, rad, rot in blood_pools:
        add_ellipsoid_mesh(bm, mat_layer, center, rad, AM_BLOOD, rot_euler=rot, segments=24, rings=8)
    # Runoff rivulets feeding the 5 slab-edge blood drips at x in {-0.33, -0.26, 0.79, 0.835, 0.94}
    for dx in (-0.33, -0.26, 0.79, 0.835, 0.94):
        sweep_tube(
            bm, mat_layer,
            [(dx * 0.75, 1.209, 0.24), (dx * 0.92, 1.209, 0.50), (dx, 1.209, 0.72)],
            0.036, 0.016, AM_BLOOD, steps=8, sides=8, flatten=0.18,
        )

    return finalize_bmesh_to_object(bm, "autopsy_remains")


def shade_autopsy(pos: np.ndarray, _norm: np.ndarray, ao: np.ndarray, curv: np.ndarray, mat: np.ndarray):
    px, py, pz = pos[:, :, 0], pos[:, :, 1], pos[:, :, 2]
    h, w = mat.shape
    rgb = np.zeros((h, w, 3), dtype=np.float32)
    height = np.full((h, w), 0.5, dtype=np.float32)
    glow = np.zeros((h, w), dtype=np.uint32)

    fbm = fbm3_np(px * 8.5, py * 8.5, pz * 8.5, 4)
    fine = fbm3_np(px * 36.0, py * 36.0, pz * 36.0, 3)
    weave = 0.5 + 0.5 * np.sin(px * 110.0) * np.sin(pz * 110.0)

    blood_prox = np.maximum(
        smoothstep_np(0.46, 0.14, np.hypot((px + 0.30) * 0.85, pz - 0.04)),
        smoothstep_np(0.28, 0.06, np.hypot(px + 0.08, pz - 0.28)),
    )

    # Muted dark slate-olive military ripstop uniform (heavily soaked in dark arterial blood near torso!)
    m = mat == AM_SUIT
    c_suit = mix_col(
        np.array([0.052, 0.062, 0.054]),
        np.array([0.145, 0.162, 0.132]),
        0.30 + 0.42 * fbm + 0.28 * smoothstep_np(-0.08, 0.50, curv),
    )
    c_suit = mix_col(c_suit, np.array([0.105, 0.008, 0.010]), blood_prox * (0.62 + 0.38 * fbm))
    rgb[m] = c_suit[m]
    height[m] = (0.44 + 0.22 * weave + 0.18 * fbm)[m]

    # Contoured charcoal flak-vest, boots & discarded tactical helmet
    m = mat == AM_DARK_GEAR
    c_gear = mix_col(
        np.array([0.030, 0.033, 0.038]),
        np.array([0.135, 0.145, 0.158]),
        0.26 + 0.52 * smoothstep_np(0.02, 0.52, curv) + 0.22 * fine,
    )
    c_gear = mix_col(c_gear, np.array([0.115, 0.009, 0.011]), blood_prox * 0.55)
    rgb[m] = c_gear[m]
    height[m] = (0.46 + 0.28 * fine)[m]

    # Stainless surgical instruments & boot tread hardware
    m = mat == AM_METAL
    c_met = mix_col(
        np.array([0.14, 0.155, 0.165]),
        np.array([0.56, 0.59, 0.62]),
        0.38 + 0.44 * smoothstep_np(-0.04, 0.55, curv) + 0.18 * fine,
    )
    c_met = mix_col(c_met, np.array([0.18, 0.012, 0.014]), smoothstep_np(0.55, 0.78, fbm) * 0.45)
    rgb[m] = c_met[m]
    height[m] = (0.54 + 0.22 * fine)[m]

    # Natural desaturated olive-tan/bruised human corpse skin (NOT chalk-white!)
    m = mat == AM_PALE_SKIN
    veins = ridged3_np(px * 22.0, py * 22.0, pz * 22.0, 3)
    c_skin = mix_col(
        np.array([0.165, 0.125, 0.105]),
        np.array([0.36, 0.285, 0.235]),
        0.34 + 0.36 * fbm + 0.30 * smoothstep_np(-0.08, 0.45, curv),
    )
    c_skin = mix_col(c_skin, np.array([0.13, 0.09, 0.12]), smoothstep_np(0.55, 0.88, veins) * 0.35)
    skin_blood = np.maximum(blood_prox * 0.85, smoothstep_np(0.56, 0.80, fbm) * smoothstep_np(-0.70, 0.15, px) * 0.65)
    c_skin = mix_col(c_skin, np.array([0.14, 0.010, 0.012]), skin_blood)
    rgb[m] = c_skin[m]
    height[m] = (0.48 + 0.18 * fine + 0.14 * veins)[m]

    # Matted dark hair
    m = mat == AM_HAIR
    rgb[m] = mix_col(np.array([0.024, 0.020, 0.018]), np.array([0.085, 0.072, 0.062]), fine)[m]
    height[m] = (0.38 + 0.38 * fine)[m]

    # Sunken dark eyes & helmet liner
    m = mat == AM_VISOR
    rgb[m] = mix_col(np.array([0.018, 0.020, 0.024]), np.array([0.09, 0.07, 0.07]), fbm)[m]
    height[m] = (0.50 + 0.10 * fine)[m]

    # Raw striated subdermal muscle, excavated thorax & wet glistening viscera
    m = mat == AM_FLESH
    fibers = ridged3_np(px * 20.0, py * 20.0, pz * 20.0, 3)
    c_flesh = mix_col(np.array([0.095, 0.007, 0.010]), np.array([0.42, 0.065, 0.058]), fibers * (0.65 + 0.35 * fbm))
    rgb[m] = c_flesh[m]
    height[m] = (0.34 + 0.48 * fibers)[m]

    # Pooled dark arterial blood
    m = mat == AM_BLOOD
    rgb[m] = mix_col(np.array([0.065, 0.003, 0.005]), np.array([0.22, 0.012, 0.014]), fbm)[m]
    height[m] = (0.55 + 0.07 * fbm)[m]

    # Curved fractured anatomical ribs: bloody crimson periosteum at the base transitioning to wet ivory bone at snapped tips
    m = mat == AM_BONE
    bone_tip = smoothstep_np(1.41, 1.54, py)
    c_bone = mix_col(
        np.array([0.24, 0.045, 0.038]),
        np.array([0.68, 0.63, 0.52]),
        np.clip(bone_tip * 0.78 + 0.25 * smoothstep_np(0.0, 0.45, curv), 0.0, 1.0),
    )
    rgb[m] = c_bone[m]
    height[m] = (0.54 + 0.24 * fine)[m]

    shade = np.clip(0.28 + 0.72 * ao, 0.16, 1.0) * np.clip(1.0 + 0.16 * curv, 0.78, 1.15)
    rgb *= shade[:, :, None]

    m = mat == AM_GLOW
    rgb[m] = np.array([1.0, 0.48, 0.10], dtype=np.float32)
    height[m] = 0.80
    glow[m] = np.uint32(1)
    return rgb, height, glow


# ---------------------------------------------------------------------------
# Bay 03 OBSERVER: `observer_housing.smdl` (static socket) & `observer_eye.smdl` (tracking eye)
# ---------------------------------------------------------------------------
OM_IRON = 0
OM_COPPER = 1
OM_DARK_TUBE = 2
OM_SPHINCTER = 3
OM_CHITIN_CLAW = 4
OM_AMBER_GLOW = 5
OM_IVORY_GLOW = 6

EM_SCLERA = 0
EM_VESSEL = 1
EM_LIMBUS = 2
EM_IRIS = 3
EM_PUPIL = 4
EM_SPEC_GLOW = 5


def build_observer_housing() -> bpy.types.Object:
    """Centered at `hub = {0, 2.08f, -0.16f}` in Bay 03 (`bay.at(hub)`)."""
    reset_scene()
    bm = bmesh.new()
    mat_layer = bm.faces.layers.int.new("mat_id")

    # Multi-stepped industrial containment iris bulkhead rings around Z axis
    add_lathe(
        bm, mat_layer, (0.0, 0.0, 0.0), (0.0, 0.0, 1.0),
        [(-0.68, 0.0), (-0.68, 1.77), (-0.51, 1.77), (-0.49, 1.62), (-0.49, 1.15), (-0.62, 0.95)],
        OM_IRON, sides=56,
    )
    add_lathe(
        bm, mat_layer, (0.0, 0.0, 0.0), (0.0, 0.0, 1.0),
        [(-0.52, 1.69), (-0.46, 1.69), (-0.45, 1.58), (-0.51, 1.58)],
        OM_COPPER, sides=56,
    )
    add_lathe(
        bm, mat_layer, (0.0, 0.0, 0.0), (0.0, 0.0, 1.0),
        [(-0.46, 1.575), (-0.425, 1.575), (-0.425, 1.525), (-0.46, 1.525)],
        OM_AMBER_GLOW, sides=56,
    )

    # 4 heavy corrugated biomechanical power/optic trunks snaking out to bay walls
    for s in (-1.0, 1.0):
        for sy in (-1.0, 1.0):
            sweep_tube(
                bm, mat_layer,
                [
                    (s * 1.30, sy * 0.84, -0.52),
                    (s * 1.95, sy * 0.95, 0.08),
                    (s * 2.12, sy * 1.62, 0.02),
                    (s * 2.02, sy * 2.20, -0.22),
                ],
                0.086, 0.105, OM_DARK_TUBE, steps=22, sides=12, corrugation_amp=0.15, corrugation_freq=18.0,
            )
            sweep_tube(
                bm, mat_layer,
                [
                    (s * 1.44, sy * 0.84, -0.58),
                    (s * 2.16, sy * 0.92, 0.02),
                    (s * 2.18, sy * 2.18, -0.30),
                ],
                0.044, 0.048, OM_COPPER, steps=18, sides=10, corrugation_amp=0.10, corrugation_freq=14.0,
            )

    # 32 radial anchor bolts + fleshy biomechanical sphincter tendons + 8 articulated hydraulic bone-claws!
    for i in range(32):
        a = (i / 32.0) * math.tau
        ca, sa = math.cos(a), math.sin(a)
        add_lathe(
            bm, mat_layer, (1.63 * ca, 1.63 * sa, -0.49), (0.0, 0.0, 1.0),
            [(0.0, 0.068), (0.15, 0.064), (0.165, 0.045), (0.165, 0.0)],
            OM_IRON, sides=10,
        )
        if i % 4 == 0:
            add_ellipsoid_mesh(bm, mat_layer, (1.63 * ca, 1.63 * sa, -0.32), (0.032, 0.032, 0.014), OM_IVORY_GLOW, segments=10, rings=6)

        # Twisted crimson/biomech muscular sphincter bundles embracing the eyeball (radius > 1.02 so zero z-fighting with eye!)
        spread = 0.20 + 0.10 * math.sin(i * 5.0)
        a_mid = a + spread
        a_tip = a + 0.08
        sweep_tube(
            bm, mat_layer,
            [
                (1.42 * ca, 1.42 * sa, -0.42),
                (1.26 * math.cos(a_mid), 1.21 * math.sin(a_mid), 0.16),
                (1.06 * math.cos(a_tip), 1.00 * math.sin(a_tip), 0.39),
                (0.95 * math.cos(a_tip), 0.89 * math.sin(a_tip), 0.44),
            ],
            0.115, 0.042, OM_SPHINCTER, steps=14, sides=9, corrugation_amp=0.09, corrugation_freq=7.0,
        )

        # 8 heavy hydraulic pistons & curved calcified bone retaining talons around the eye
        if i % 4 == 2:
            add_lathe(
                bm, mat_layer, (1.46 * ca, 1.46 * sa, -0.45), (0.0, 0.0, 1.0),
                [(0.0, 0.15), (0.56, 0.145), (0.59, 0.11), (0.59, 0.0)],
                OM_IRON, sides=14,
            )
            add_ellipsoid_mesh(bm, mat_layer, (1.46 * ca, 1.46 * sa, 0.155), (0.088, 0.088, 0.024), OM_AMBER_GLOW, segments=12, rings=6)
            sweep_tube(
                bm, mat_layer,
                [
                    (1.45 * ca, 1.45 * sa, 0.10),
                    (1.26 * ca, 1.24 * sa, 0.56),
                    (1.02 * ca, 0.96 * sa, 0.62),
                    (0.86 * ca, 0.81 * sa, 0.54),
                ],
                0.135, 0.026, OM_CHITIN_CLAW, steps=14, sides=10, flatten=0.62, ridge_sharpness=0.55,
            )

    return finalize_bmesh_to_object(bm, "observer_housing")


def shade_observer_housing(pos: np.ndarray, _norm: np.ndarray, ao: np.ndarray, curv: np.ndarray, mat: np.ndarray):
    px, py, pz = pos[:, :, 0], pos[:, :, 1], pos[:, :, 2]
    h, w = mat.shape
    rgb = np.zeros((h, w, 3), dtype=np.float32)
    height = np.full((h, w), 0.5, dtype=np.float32)
    glow = np.zeros((h, w), dtype=np.uint32)

    fbm = fbm3_np(px * 4.5, py * 4.5, pz * 4.5, 4)
    fine = fbm3_np(px * 22.0, py * 22.0, pz * 22.0, 3)
    sinew = ridged3_np(px * 7.5, py * 7.5, pz * 7.5, 3)

    m = mat == OM_IRON
    rgb[m] = mix_col(np.array([0.07, 0.088, 0.092]), np.array([0.28, 0.32, 0.33]), 0.32 + 0.45 * smoothstep_np(0.0, 0.55, curv) + 0.23 * fbm)[m]
    height[m] = (0.48 + 0.26 * fine)[m]

    m = mat == OM_COPPER
    rgb[m] = mix_col(np.array([0.20, 0.07, 0.024]), np.array([0.56, 0.23, 0.08]), 0.35 + 0.45 * smoothstep_np(0.0, 0.5, curv) + 0.2 * fbm)[m]
    height[m] = (0.52 + 0.24 * fine)[m]

    m = mat == OM_DARK_TUBE
    rings = 0.5 + 0.5 * np.sin((px * 12.0 + py * 16.0 + pz * 14.0) * 2.2)
    rgb[m] = mix_col(np.array([0.032, 0.038, 0.042]), np.array([0.19, 0.21, 0.22]), 0.25 + 0.5 * rings + 0.25 * smoothstep_np(0.0, 0.5, curv))[m]
    height[m] = (0.34 + 0.46 * rings)[m]

    m = mat == OM_SPHINCTER
    rgb[m] = mix_col(np.array([0.15, 0.022, 0.028]), np.array([0.48, 0.13, 0.12]), 0.25 + 0.55 * sinew + 0.25 * smoothstep_np(0.0, 0.5, curv))[m]
    height[m] = (0.38 + 0.46 * sinew + 0.10 * fine)[m]

    m = mat == OM_CHITIN_CLAW
    rgb[m] = mix_col(np.array([0.18, 0.16, 0.13]), np.array([0.62, 0.58, 0.48]), 0.38 + 0.48 * smoothstep_np(-0.05, 0.55, curv) + 0.14 * fbm)[m]
    height[m] = (0.54 + 0.24 * fine)[m]

    shade = np.clip(0.26 + 0.74 * ao, 0.15, 1.0) * np.clip(1.0 + 0.18 * curv, 0.76, 1.16)
    rgb *= shade[:, :, None]

    m = mat == OM_AMBER_GLOW
    rgb[m] = np.array([0.98, 0.42, 0.08], dtype=np.float32)
    height[m] = 0.80
    glow[m] = np.uint32(1)

    m = mat == OM_IVORY_GLOW
    rgb[m] = np.array([0.96, 0.92, 0.78], dtype=np.float32)
    height[m] = 0.80
    glow[m] = np.uint32(1)
    return rgb, height, glow


def build_observer_eye() -> bpy.types.Object:
    """Animated tracking biomechanical eyeball centered at `(0,0,0)` = `hub` (`scenery::watch`)."""
    reset_scene()
    bm = bmesh.new()
    mat_layer = bm.faces.layers.int.new("mat_id")

    # High-resolution sculpted oblate sclera (`1.00 x 0.91 x 0.85 m`) with concave iris bowl at +Z
    u_segs, v_segs = 64, 40
    rings = []
    for iv in range(v_segs + 1):
        theta = (iv / v_segs) * math.pi  # 0 at +Z front pole -> pi at -Z rear pole!
        st, ct = math.sin(theta), math.cos(theta)
        ring = []
        for iu in range(u_segs):
            phi = (iu / u_segs) * math.tau
            cp, sp = math.cos(phi), math.sin(phi)
            x = 0.99 * st * cp
            y = 0.91 * st * sp
            z = 0.85 * ct
            r_xy = math.hypot(x, y)
            # Carve realistic anatomical iris dish & slightly bulging corneal dome / vertical slit pupil
            if ct > 0.0 and r_xy < 0.62:
                u_iris = r_xy / 0.62
                # Raised limbus rim around r_xy ~ 0.58..0.62, recessed iris fibers inside, slit pupil at center
                dish = -0.055 * (1.0 - u_iris * u_iris)
                cornea_rim = 0.022 * math.exp(-(((u_iris - 0.94) / 0.06) ** 2))
                z += dish + cornea_rim
            ring.append(bm.verts.new((x, y, z)))
        rings.append(ring)

    for iv in range(v_segs):
        r0, r1 = rings[iv], rings[iv + 1]
        for iu in range(u_segs):
            iun = (iu + 1) % u_segs
            try:
                f = bm.faces.new((r0[iu], r1[iu], r1[iun], r0[iun]))
                c = f.calc_center_median()
                r_xy = math.hypot(c.x, c.y)
                # Vertical cat/reptilian abyssal slit pupil: (x / 0.145)^2 + (y / 0.47)^2 < 1
                slit = (c.x / 0.148) ** 2 + (c.y / 0.475) ** 2
                if c.z > 0.45 and slit < 1.0:
                    f[mat_layer] = EM_PUPIL
                elif c.z > 0.45 and r_xy < 0.555:
                    f[mat_layer] = EM_IRIS
                elif c.z > 0.40 and r_xy < 0.635:
                    f[mat_layer] = EM_LIMBUS
                else:
                    f[mat_layer] = EM_SCLERA
                f.smooth = True
            except ValueError:
                pass

    # 26 raised branching 3D episcleral blood vessels crawling forward over the sclera toward the limbus!
    for i in range(26):
        a0 = (i / 26.0) * math.tau + 0.07 * math.sin(i * 3.1)
        wig = 0.14 * math.sin(i * 2.7 + 0.5)
        pts = []
        for step in range(8):
            t = step / 7.0
            theta = 1.42 - t * 0.74  # from equator toward iris limbus
            ang = a0 + wig * math.sin(t * math.pi * 1.5)
            st, ct = math.sin(theta), math.cos(theta)
            pts.append((0.995 * st * math.cos(ang), 0.915 * st * math.sin(ang), 0.855 * ct))
        sweep_tube(bm, mat_layer, pts, 0.028, 0.005, EM_VESSEL, steps=14, sides=7)
        # Fine forked capillary branch
        if i % 2 == 0:
            b_pts = []
            for step in range(5):
                t = 0.45 + 0.52 * (step / 4.0)
                theta = 1.42 - t * 0.74
                ang = a0 + wig * math.sin(t * math.pi * 1.5) + 0.11 * ((step / 4.0) ** 1.2)
                st, ct = math.sin(theta), math.cos(theta)
                b_pts.append((0.995 * st * math.cos(ang), 0.915 * st * math.sin(ang), 0.855 * ct))
            sweep_tube(bm, mat_layer, b_pts, 0.014, 0.003, EM_VESSEL, steps=8, sides=6)

    # Biomechanical brass/copper optical calibrator lugs spaced around the cyber-limbus ring
    for i in range(12):
        ang = (i / 12.0) * math.tau
        ca, sa = math.cos(ang), math.sin(ang)
        sweep_tube(
            bm, mat_layer,
            [(0.64 * ca, 0.61 * sa, 0.61), (0.58 * ca, 0.55 * sa, 0.69)],
            0.026, 0.016, EM_LIMBUS, steps=5, sides=8,
        )

    # Crisp wet corneal catchlights (subtle self-luminous specular glints as in original Bay 03)
    add_ellipsoid_mesh(bm, mat_layer, (-0.095, 0.195, 0.835), (0.042, 0.042, 0.014), EM_SPEC_GLOW, segments=12, rings=8)
    add_ellipsoid_mesh(bm, mat_layer, (-0.165, 0.118, 0.822), (0.020, 0.020, 0.010), EM_SPEC_GLOW, segments=10, rings=6)

    return finalize_bmesh_to_object(bm, "observer_eye")


def shade_observer_eye(pos: np.ndarray, _norm: np.ndarray, ao: np.ndarray, curv: np.ndarray, mat: np.ndarray):
    px, py, pz = pos[:, :, 0], pos[:, :, 1], pos[:, :, 2]
    h, w = mat.shape
    rgb = np.zeros((h, w, 3), dtype=np.float32)
    height = np.full((h, w), 0.5, dtype=np.float32)
    glow = np.zeros((h, w), dtype=np.uint32)

    fbm = fbm3_np(px * 6.0, py * 6.0, pz * 6.0, 4)
    fine = fbm3_np(px * 28.0, py * 28.0, pz * 28.0, 3)
    capillaries = np.clip((ridged3_np(px * 13.0, py * 13.0, pz * 13.0, 3) - 0.36) * 2.8, 0.0, 1.0) ** 1.7

    # Sclera: yellowed/bruised wet organic sclera reddening toward the equator & limbus
    m = mat == EM_SCLERA
    r_xy = np.hypot(px, py)
    red_edge = smoothstep_np(0.56, 0.92, r_xy) * 0.55 + 0.55 * capillaries
    c_scl = mix_col(np.array([0.64, 0.60, 0.50]), np.array([0.34, 0.055, 0.045]), np.clip(red_edge, 0.0, 0.92))
    rgb[m] = c_scl[m]
    height[m] = (0.52 + 0.24 * capillaries + 0.08 * fine)[m]

    m = mat == EM_VESSEL
    rgb[m] = mix_col(np.array([0.18, 0.008, 0.012]), np.array([0.46, 0.042, 0.038]), 0.35 + 0.5 * smoothstep_np(0.0, 0.5, curv))[m]
    height[m] = (0.68 + 0.20 * fine)[m]

    m = mat == EM_LIMBUS
    rgb[m] = mix_col(np.array([0.045, 0.052, 0.055]), np.array([0.48, 0.20, 0.07]), 0.35 + 0.55 * smoothstep_np(0.0, 0.5, curv))[m]
    height[m] = (0.54 + 0.26 * fine)[m]

    # Intricate radial muscular iris crypts & fiery bioluminescent inner collarette!
    m = mat == EM_IRIS
    ang = np.arctan2(py, px)
    u_rad = np.clip(r_xy / 0.56, 0.0, 1.0)
    fibers = 0.5 + 0.5 * np.sin(ang * 76.0 + 3.5 * np.sin(u_rad * 9.0 + fbm * 4.0))
    crypts = 0.5 + 0.5 * np.cos(ang * 28.0 - fbm * 5.0)
    iris_tex = np.clip(0.55 * fibers + 0.45 * crypts, 0.0, 1.0)
    c_iris = mix_col(np.array([0.24, 0.025, 0.010]), np.array([0.96, 0.38, 0.06]), iris_tex * (1.0 - 0.35 * u_rad))
    # Bright golden-amber collarette ring around the vertical slit pupil!
    slit_d = np.sqrt((px / 0.16) ** 2 + (py / 0.49) ** 2)
    collarette = smoothstep_np(1.45, 1.02, slit_d)
    c_iris = mix_col(c_iris, np.array([1.0, 0.62, 0.12]), collarette * 0.75)
    rgb[m] = c_iris[m]
    height[m] = (0.36 + 0.48 * fibers + 0.12 * crypts)[m]

    m = mat == EM_PUPIL
    rgb[m] = np.array([0.012, 0.014, 0.018], dtype=np.float32)
    height[m] = 0.25

    shade = np.clip(0.32 + 0.68 * ao, 0.18, 1.0)
    rgb *= shade[:, :, None]

    # Re-boost luminous inner iris ring & corneal catchlights
    inner_glow = (mat == EM_IRIS) & (collarette > 0.42)
    glow[inner_glow] = np.uint32(1)

    m = mat == EM_SPEC_GLOW
    rgb[m] = np.array([0.98, 0.96, 0.88], dtype=np.float32)
    height[m] = 0.85
    glow[m] = np.uint32(1)
    return rgb, height, glow


# ---------------------------------------------------------------------------
# Monumental Level Sculptures (`temple_guardian.smdl`, `inferno_skull.smdl`)
# ---------------------------------------------------------------------------
SM_SANDSTONE = 0  # Carved weathered temple sandstone
SM_GOLD = 1       # Beaten pharaonic gold headdress, collar & bracelets
SM_LAPIS = 2      # Dark basalt / lapis-lazuli inlay stripes on Nemes headdress
SM_BONE = 3       # Charred ancient ossuary cranium bone & teeth
SM_JADE_GLOW = 4  # Emissive jade guardian eyes


def build_temple_guardian() -> bpy.types.Object:
    """Monumental seated jackal-pharaoh stone colossus (Y = 1.00..4.95 m atop the 1.0 m sandstone plinth)."""
    reset_scene()
    mb, mb_obj = new_metaball("GuardianMeta", resolution=0.036)

    # Carved stone body seated on throne above Y = 1.00 m, facing +Z
    # Pelvis, broad pharaonic chest, muscular shoulders, thighs, shins, stone feet, forearms & hands on knees
    add_meta_ellipsoid(mb, (0.0, 1.88, -0.36), (0.56, 0.34, 0.44), stiffness=2.0)
    add_meta_capsule(mb, (0.0, 1.95, -0.38), (0.0, 3.22, -0.34), 0.44, stiffness=2.0)
    add_meta_ellipsoid(mb, (0.0, 3.05, -0.30), (0.68, 0.46, 0.38), stiffness=2.0)
    add_meta_capsule(mb, (0.0, 3.32, -0.32), (0.0, 3.74, -0.26), 0.24, stiffness=2.0)

    for s in (-1.0, 1.0):
        # Deltoids, upper arms, forearms resting along thighs, and clenched hands on knees
        add_meta_ellipsoid(mb, (s * 0.72, 3.18, -0.30), (0.24, 0.25, 0.24), stiffness=2.0)
        add_meta_capsule(mb, (s * 0.72, 3.14, -0.30), (s * 0.68, 2.26, -0.16), 0.19, stiffness=2.0)
        add_meta_capsule(mb, (s * 0.68, 2.26, -0.16), (s * 0.48, 2.14, 0.46), 0.16, stiffness=2.0)
        add_meta_ellipsoid(mb, (s * 0.46, 2.13, 0.56), (0.14, 0.11, 0.18), stiffness=2.1)
        # Seated thighs, knees, vertical shins & stone feet on Y = 1.02
        add_meta_capsule(mb, (s * 0.40, 1.92, -0.28), (s * 0.44, 1.96, 0.56), 0.25, stiffness=2.0)
        add_meta_capsule(mb, (s * 0.44, 1.94, 0.58), (s * 0.44, 1.14, 0.56), 0.20, stiffness=2.0)
        add_meta_ellipsoid(mb, (s * 0.44, 1.10, 0.74), (0.19, 0.11, 0.32), stiffness=2.1)

    stone_obj = remesh_metaball(
        mb, mb_obj, voxel_size=0.035, target_faces=2600,
        sculpt_fn=lambda c, _n: (0.008 * (ridged3_np(c[:, 0] * 3.5, c[:, 1] * 3.5, c[:, 2] * 3.5) - 0.35)).astype(np.float32),
    )

    # Sculpted gilded Anubis / Jackal-Pharaoh head + tall alert ears (separate MetaBall so gold material is crisp!)
    mb_h, mb_h_obj = new_metaball("GuardianHeadMeta", resolution=0.024)
    add_meta_ellipsoid(mb_h, (0.0, 3.92, -0.18), (0.31, 0.32, 0.36), stiffness=2.0)
    add_meta_capsule(mb_h, (0.0, 3.84, -0.02), (0.0, 3.74, 0.46), 0.155, stiffness=2.05)
    add_meta_capsule(mb_h, (0.0, 3.68, -0.02), (0.0, 3.62, 0.38), 0.115, stiffness=2.1)
    for s in (-1.0, 1.0):
        # Recessed orbital sockets & tall jackal ears
        add_meta_ellipsoid(mb_h, (s * 0.18, 3.95, 0.08), (0.075, 0.055, 0.09), stiffness=2.2, negative=True)
        add_meta_curve(
            mb_h,
            [(s * 0.17, 4.14, -0.22), (s * 0.24, 4.58, -0.28), (s * 0.22, 4.96, -0.26)],
            0.105, 0.024, segs=8, stiffness=2.05,
        )
    head_obj = remesh_metaball(mb_h, mb_h_obj, voxel_size=0.024, target_faces=1400)

    bm = bmesh.new()
    bm.from_mesh(stone_obj.data)
    ml = bm.faces.layers.int.new("mat_id")
    for f in bm.faces:
        f[ml] = SM_SANDSTONE

    # Append gilded jackal head
    bm_h = bmesh.new()
    bm_h.from_mesh(head_obj.data)
    vmap = {v.index: bm.verts.new(v.co) for v in bm_h.verts}
    for f in bm_h.faces:
        nf = bm.faces.new(tuple(vmap[v.index] for v in f.verts))
        nf[ml] = SM_GOLD
        nf.smooth = True
    bm_h.free()
    bpy.data.objects.remove(stone_obj, do_unlink=True)
    bpy.data.objects.remove(head_obj, do_unlink=True)

    # Carved sandstone throne block & high dorsal stele pillar behind the guardian
    add_box_beveled(bm, ml, (0.0, 1.52, -0.46), (1.56, 1.04, 1.18), SM_SANDSTONE, bevel=0.045, segments=2)
    add_box_beveled(bm, ml, (0.0, 2.75, -0.88), (1.42, 3.50, 0.34), SM_SANDSTONE, bevel=0.045, segments=2)

    # Catmull-Clark SUBSURF Pharaonic Nemes Headdress hood & shoulder lappets + Usekh gold collar
    nemes_grid = [
        [(-0.34, 3.05, 0.02), (-0.54, 3.48, -0.10), (-0.42, 4.18, -0.06), (0.0, 4.34, -0.08), (0.42, 4.18, -0.06), (0.54, 3.48, -0.10), (0.34, 3.05, 0.02)],
        [(-0.42, 3.02, -0.16), (-0.64, 3.56, -0.32), (-0.52, 4.22, -0.34), (0.0, 4.38, -0.36), (0.52, 4.22, -0.34), (0.64, 3.56, -0.32), (0.42, 3.02, -0.16)],
        [(-0.36, 3.10, -0.44), (-0.52, 3.58, -0.58), (-0.44, 4.12, -0.62), (0.0, 4.26, -0.66), (0.44, 4.12, -0.62), (0.52, 3.58, -0.58), (0.36, 3.10, -0.44)],
    ]
    _add_subsurf_quad_grid(bm, ml, nemes_grid, SM_GOLD, SM_LAPIS, thickness=0.045, subdiv_levels=2)

    # Broad ceremonial gold Usekh collar, royal beard & arm cuffs
    sweep_tube(
        bm, ml,
        [(-0.56, 3.36, -0.18), (-0.36, 3.18, 0.08), (0.0, 3.12, 0.14), (0.36, 3.18, 0.08), (0.56, 3.36, -0.18)],
        0.095, 0.095, SM_GOLD, steps=14, sides=10, flatten=0.42,
    )
    sweep_tube(bm, ml, [(0.0, 3.62, 0.28), (0.0, 3.30, 0.34)], 0.048, 0.032, SM_GOLD, steps=6, sides=8)
    for s in (-1.0, 1.0):
        sweep_tube(bm, ml, [(s * 0.53, 2.18, 0.26), (s * 0.50, 2.16, 0.40)], 0.175, 0.168, SM_GOLD, steps=4, sides=14)
        add_ellipsoid_mesh(bm, ml, (s * 0.17, 3.95, 0.09), (0.056, 0.032, 0.062), SM_JADE_GLOW, rot_euler=(0.0, s * 0.32, 0.0), segments=14, rings=10)

    return finalize_bmesh_to_object(bm, "temple_guardian")


def build_inferno_skull() -> bpy.types.Object:
    """Anatomically sculpted weathered ossuary cranium (`inferno_skull.smdl`, ~0.32 m centred at origin facing +Z)."""
    reset_scene()
    mb, mb_obj = new_metaball("InfernoSkullMeta", resolution=0.0085)

    # Cranial vault, frontal brow ridge, zygomatic arches & maxilla
    add_meta_ellipsoid(mb, (0.0, 0.035, -0.025), (0.132, 0.128, 0.155), stiffness=2.0)
    add_meta_capsule(mb, (-0.075, 0.035, 0.105), (0.075, 0.035, 0.105), 0.036, stiffness=2.1)
    add_meta_ellipsoid(mb, (0.0, -0.055, 0.075), (0.088, 0.078, 0.082), stiffness=2.05)
    for s in (-1.0, 1.0):
        add_meta_capsule(mb, (s * 0.095, -0.015, 0.085), (s * 0.118, -0.010, -0.015), 0.026, stiffness=2.1)
        # Deep dark orbital eye sockets & temporal fossae
        add_meta_ellipsoid(mb, (s * 0.054, 0.006, 0.128), (0.038, 0.034, 0.048), stiffness=2.35, negative=True)
        add_meta_ellipsoid(mb, (s * 0.128, 0.015, 0.020), (0.026, 0.042, 0.055), stiffness=2.1, negative=True)
    # Piriform nasal cavity & hollow underside foramen/palate
    add_meta_ellipsoid(mb, (0.0, -0.032, 0.145), (0.022, 0.034, 0.042), stiffness=2.4, negative=True)
    add_meta_ellipsoid(mb, (0.0, -0.125, 0.010), (0.072, 0.048, 0.092), stiffness=2.2, negative=True)

    skull_obj = remesh_metaball(
        mb, mb_obj, voxel_size=0.008, target_faces=1400,
        sculpt_fn=lambda c, _n: (0.0028 * (ridged3_np(c[:, 0] * 26.0, c[:, 1] * 26.0, c[:, 2] * 26.0) - 0.36)).astype(np.float32),
    )

    bm = bmesh.new()
    bm.from_mesh(skull_obj.data)
    ml = bm.faces.layers.int.new("mat_id")
    for f in bm.faces:
        f[ml] = SM_BONE
    bpy.data.objects.remove(skull_obj, do_unlink=True)

    # Upper maxillary tooth row
    for k in range(-3, 4):
        ang = k * 0.24
        tx = math.sin(ang) * 0.056
        tz = 0.078 + math.cos(ang) * 0.058
        sweep_tube(bm, ml, [(tx, -0.105, tz), (tx * 0.96, -0.138, tz - 0.004)], 0.009, 0.005, SM_BONE, steps=3, sides=6)

    return finalize_bmesh_to_object(bm, "inferno_skull")


def shade_level_sculptures(pos: np.ndarray, _norm: np.ndarray, ao: np.ndarray, curv: np.ndarray, mat: np.ndarray):
    px, py, pz = pos[:, :, 0], pos[:, :, 1], pos[:, :, 2]
    h, w = mat.shape
    rgb = np.zeros((h, w, 3), dtype=np.float32)
    height = np.full((h, w), 0.5, dtype=np.float32)
    glow = np.zeros((h, w), dtype=np.uint32)

    fbm = fbm3_np(px * 4.5, py * 4.5, pz * 4.5, 4)
    fine = fbm3_np(px * 24.0, py * 24.0, pz * 24.0, 3)
    edge = smoothstep_np(0.04, 0.52, curv)

    # 0: Carved Temple Sandstone with sedimentary strata & worn pale ridges
    m = mat == SM_SANDSTONE
    strata = 0.5 + 0.5 * np.sin(py * 18.0 + fbm * 3.2)
    c_sand = mix_col(
        np.array([0.34, 0.25, 0.15]),
        np.array([0.74, 0.60, 0.42]),
        np.clip(0.28 + 0.30 * strata + 0.22 * fbm + 0.38 * edge, 0.0, 1.0),
    )
    rgb[m] = c_sand[m]
    height[m] = (0.44 + 0.24 * strata + 0.22 * fine)[m]

    # 1: Beaten Pharaonic Gold with Nemes stripes
    m = mat == SM_GOLD
    nemes_band = 0.5 + 0.5 * np.sin(py * 42.0)
    c_gold = mix_col(
        np.array([0.34, 0.21, 0.045]),
        np.array([0.92, 0.72, 0.24]),
        np.clip(0.35 + 0.25 * nemes_band + 0.48 * edge, 0.0, 1.0),
    )
    rgb[m] = c_gold[m]
    height[m] = (0.52 + 0.26 * nemes_band + 0.14 * fine)[m]

    # 2: Dark Lapis / Basalt inner Nemes trim
    m = mat == SM_LAPIS
    c_lap = mix_col(np.array([0.05, 0.08, 0.16]), np.array([0.18, 0.26, 0.44]), 0.30 + 0.50 * edge + 0.20 * fbm)
    rgb[m] = c_lap[m]
    height[m] = (0.48 + 0.20 * fine)[m]

    # 3: Charred Ancient Ossuary Bone
    m = mat == SM_BONE
    soot = smoothstep_np(0.52, 0.18, ao) * (0.5 + 0.5 * fbm)
    c_bone = mix_col(
        np.array([0.28, 0.23, 0.18]),
        np.array([0.76, 0.70, 0.58]),
        np.clip(0.35 + 0.35 * fine + 0.42 * edge, 0.0, 1.0),
    )
    c_bone = mix_col(c_bone, np.array([0.06, 0.05, 0.045]), soot * 0.72)
    rgb[m] = c_bone[m]
    height[m] = (0.46 + 0.32 * fine + 0.16 * edge)[m]

    shade = np.clip(0.24 + 0.76 * ao, 0.12, 1.0) * np.clip(1.0 + 0.16 * curv, 0.78, 1.15)
    rgb *= shade[:, :, None]

    m = mat == SM_JADE_GLOW
    rgb[m] = np.array([0.22, 0.96, 0.74], dtype=np.float32)
    height[m] = 0.84
    glow[m] = np.uint32(1)

    return rgb, height, glow


def main() -> None:
    argv = sys.argv[sys.argv.index("--") + 1 :] if "--" in sys.argv else []
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", type=pathlib.Path, required=True)
    parser.add_argument("--only-sculptures", action="store_true", help="Only build temple_guardian and inferno_skull")
    args = parser.parse_args(argv)

    if not args.only_sculptures:
        rem = build_autopsy_remains()
        export_smdl_object(rem, args.output / "autopsy_remains.smdl", tex_size=512, shader_fn=shade_autopsy, max_ao_dist=0.45)

        obs_h = build_observer_housing()
        export_smdl_object(obs_h, args.output / "observer_housing.smdl", tex_size=384, shader_fn=shade_observer_housing, max_ao_dist=0.85)

        obs_e = build_observer_eye()
        export_smdl_object(obs_e, args.output / "observer_eye.smdl", tex_size=512, shader_fn=shade_observer_eye, max_ao_dist=0.55)

    guard = build_temple_guardian()
    export_smdl_object(guard, args.output / "temple_guardian.smdl", tex_size=512, shader_fn=shade_level_sculptures, max_ao_dist=1.15)

    sk = build_inferno_skull()
    export_smdl_object(sk, args.output / "inferno_skull.smdl", tex_size=256, shader_fn=shade_level_sculptures, max_ao_dist=0.22)


if __name__ == "__main__":
    main()
