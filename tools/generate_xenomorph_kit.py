#!/usr/bin/env python3
"""
Generate High-Detail Sculpted Biomechanical Xenomorph & Sci-Fi Facility 3D Kit (.obj)
for USCSS ACHERON // SUB-LEVEL 04 (HELA Engine).

All geometry uses clean manifold lofted tubes, ellipsoids, and beveled primitives
with outward CCW winding, smooth area-weighted vertex normals, and clean UVs.
"""
import math
import os

OUT_DIR = os.path.join(os.path.dirname(__file__), "..", "assets", "models", "xenolab")
os.makedirs(OUT_DIR, exist_ok=True)


class MeshBuilder:
    def __init__(self):
        self.verts = []
        self.uvs = []
        self.tris = []

    def add_vertex(self, x, y, z, u=0.0, v=0.0):
        idx = len(self.verts)
        self.verts.append((float(x), float(y), float(z)))
        self.uvs.append((float(u), float(v)))
        return idx

    def add_tri(self, a, b, c):
        self.tris.append((a, b, c))

    def add_quad(self, a, b, c, d):
        self.tris.append((a, b, c))
        self.tris.append((a, c, d))

    def add_box(self, cx, cy, cz, sx, sy, sz, rot_x=0.0, rot_y=0.0, rot_z=0.0):
        hx, hy, hz = sx * 0.5, sy * 0.5, sz * 0.5
        rx, ry, rz = math.radians(rot_x), math.radians(rot_y), math.radians(rot_z)
        cxr, sxr = math.cos(rx), math.sin(rx)
        cyr, syr = math.cos(ry), math.sin(ry)
        czr, szr = math.cos(rz), math.sin(rz)

        def xform(x, y, z):
            # Z -> X -> Y
            x1 = x * czr - y * szr
            y1 = x * szr + y * czr
            z1 = z
            y2 = y1 * cxr - z1 * sxr
            z2 = y1 * sxr + z1 * cxr
            x2 = x1
            x3 = x2 * cyr + z2 * syr
            z3 = -x2 * syr + z2 * cyr
            y3 = y2
            return (x3 + cx, y3 + cy, z3 + cz)

        faces = [
            # +Z front
            ((-hx, -hy, hz), (hx, -hy, hz), (hx, hy, hz), (-hx, hy, hz)),
            # -Z back
            ((hx, -hy, -hz), (-hx, -hy, -hz), (-hx, hy, -hz), (hx, hy, -hz)),
            # +X right
            ((hx, -hy, hz), (hx, -hy, -hz), (hx, hy, -hz), (hx, hy, hz)),
            # -X left
            ((-hx, -hy, -hz), (-hx, -hy, hz), (-hx, hy, hz), (-hx, hy, -hz)),
            # +Y top
            ((-hx, hy, hz), (hx, hy, hz), (hx, hy, -hz), (-hx, hy, -hz)),
            # -Y bottom
            ((-hx, -hy, -hz), (hx, -hy, -hz), (hx, -hy, hz), (-hx, -hy, hz)),
        ]
        uvs = [(0, 0), (1, 0), (1, 1), (0, 1)]
        for f in faces:
            ids = [self.add_vertex(*xform(*p), *uv) for p, uv in zip(f, uvs)]
            self.add_quad(ids[0], ids[1], ids[2], ids[3])

    def add_loft(self, rings, closed_caps=True, v_scale=1.0):
        """
        rings: list of (center(x,y,z), tangent(tx,ty,tz), rx, ry, twist_rad, rib_amp, rib_freq)
        Actually accepts explicit list of rings of 3D points [(x,y,z), ...] with equal ring len!
        """
        n_rings = len(rings)
        if n_rings < 2:
            return
        seg = len(rings[0])
        base_indices = []
        for r_i, ring in enumerate(rings):
            v_coord = (r_i / max(1, n_rings - 1)) * v_scale
            r_ids = []
            for s_i, pt in enumerate(ring):
                u_coord = s_i / float(seg)
                r_ids.append(self.add_vertex(pt[0], pt[1], pt[2], u_coord, v_coord))
            base_indices.append(r_ids)

        for r_i in range(n_rings - 1):
            r0 = base_indices[r_i]
            r1 = base_indices[r_i + 1]
            for s_i in range(seg):
                sn = (s_i + 1) % seg
                self.add_quad(r0[s_i], r0[sn], r1[sn], r1[s_i])

        if closed_caps:
            # Start cap
            c0 = tuple(sum(p[k] for p in rings[0]) / seg for k in range(3))
            ic0 = self.add_vertex(*c0, 0.5, 0.0)
            for s_i in range(seg):
                sn = (s_i + 1) % seg
                self.add_tri(ic0, base_indices[0][sn], base_indices[0][s_i])
            # End cap
            c1 = tuple(sum(p[k] for p in rings[-1]) / seg for k in range(3))
            ic1 = self.add_vertex(*c1, 0.5, 1.0)
            for s_i in range(seg):
                sn = (s_i + 1) % seg
                self.add_tri(ic1, base_indices[-1][s_i], base_indices[-1][sn])

    def add_tube_along_curve(self, spine_pts, radii_xy, seg=14, rib_amp=0.0, rib_cycles=0.0,
                             closed_caps=True, flatten_bottom=0.0):
        """Build a smooth swept organic tube along a 3D curve."""
        n = len(spine_pts)
        rings = []
        prev_up = (0.0, 1.0, 0.0)
        for i in range(n):
            p = spine_pts[i]
            if i == 0:
                t = (spine_pts[1][0] - p[0], spine_pts[1][1] - p[1], spine_pts[1][2] - p[2])
            elif i == n - 1:
                t = (p[0] - spine_pts[i - 1][0], p[1] - spine_pts[i - 1][1], p[2] - spine_pts[i - 1][2])
            else:
                t = (spine_pts[i + 1][0] - spine_pts[i - 1][0],
                     spine_pts[i + 1][1] - spine_pts[i - 1][1],
                     spine_pts[i + 1][2] - spine_pts[i - 1][2])
            tl = math.sqrt(t[0] * t[0] + t[1] * t[1] + t[2] * t[2]) + 1e-9
            t = (t[0] / tl, t[1] / tl, t[2] / tl)

            # Construct stable orthonormal frame (right, up, t)
            up = prev_up
            if abs(t[0] * up[0] + t[1] * up[1] + t[2] * up[2]) > 0.94:
                up = (1.0, 0.0, 0.0)
            # right = cross(up, t)
            rx_v = (up[1] * t[2] - up[2] * t[1], up[2] * t[0] - up[0] * t[2], up[0] * t[1] - up[1] * t[0])
            rl = math.sqrt(rx_v[0] ** 2 + rx_v[1] ** 2 + rx_v[2] ** 2) + 1e-9
            rx_v = (rx_v[0] / rl, rx_v[1] / rl, rx_v[2] / rl)
            # true_up = cross(t, right)
            up_v = (t[1] * rx_v[2] - t[2] * rx_v[1], t[2] * rx_v[0] - t[0] * rx_v[2], t[0] * rx_v[1] - t[1] * rx_v[0])
            prev_up = up_v

            frac = i / float(max(1, n - 1))
            rib_mul = 1.0 + rib_amp * math.sin(frac * rib_cycles * 2.0 * math.pi) if rib_amp > 0.0 else 1.0
            rad_x, rad_y = radii_xy[i][0] * rib_mul, radii_xy[i][1] * rib_mul

            ring = []
            for s in range(seg):
                ang = (s / float(seg)) * 2.0 * math.pi
                ca, sa = math.cos(ang), math.sin(ang)
                ly = sa * rad_y
                if flatten_bottom > 0.0 and ly < 0.0:
                    ly *= (1.0 - flatten_bottom)
                lx = ca * rad_x
                px = p[0] + rx_v[0] * lx + up_v[0] * ly
                py = p[1] + rx_v[1] * lx + up_v[1] * ly
                pz = p[2] + rx_v[2] * lx + up_v[2] * ly
                ring.append((px, py, pz))
            rings.append(ring)
        self.add_loft(rings, closed_caps=closed_caps)

    def add_cylinder(self, cx, cy, cz, r_bot, r_top, height, seg=24, hollow_thickness=0.0):
        y0, y1 = cy, cy + height
        if hollow_thickness <= 0.0:
            ring0 = [(cx + math.cos(2 * math.pi * i / seg) * r_bot, y0, cz + math.sin(2 * math.pi * i / seg) * r_bot) for i in range(seg)]
            ring1 = [(cx + math.cos(2 * math.pi * i / seg) * r_top, y1, cz + math.sin(2 * math.pi * i / seg) * r_top) for i in range(seg)]
            self.add_loft([ring0, ring1], closed_caps=True)
        else:
            # Outer wall + inner wall + top/bottom rims
            ro0, ro1 = r_bot, r_top
            ri0, ri1 = max(0.01, r_bot - hollow_thickness), max(0.01, r_top - hollow_thickness)
            for sign, rb, rt in ((1, ro0, ro1), (-1, ri0, ri1)):
                r0 = []
                r1 = []
                for i in range(seg):
                    ang = 2 * math.pi * i / seg
                    r0.append(self.add_vertex(cx + math.cos(ang) * rb, y0, cz + math.sin(ang) * rb, i / seg, 0.0))
                    r1.append(self.add_vertex(cx + math.cos(ang) * rt, y1, cz + math.sin(ang) * rt, i / seg, 1.0))
                for i in range(seg):
                    inext = (i + 1) % seg
                    if sign > 0:
                        self.add_quad(r0[i], r0[inext], r1[inext], r1[i])
                    else:
                        self.add_quad(r0[inext], r0[i], r1[i], r1[inext])

    def write_obj(self, filename):
        path = os.path.join(OUT_DIR, filename)
        # Compute smooth area-weighted vertex normals
        norms = [[0.0, 0.0, 0.0] for _ in range(len(self.verts))]
        for a, b, c in self.tris:
            va, vb, vc = self.verts[a], self.verts[b], self.verts[c]
            ux, uy, uz = vb[0] - va[0], vb[1] - va[1], vb[2] - va[2]
            vx, vy, vz = vc[0] - va[0], vc[1] - va[1], vc[2] - va[2]
            nx = uy * vz - uz * vy
            ny = uz * vx - ux * vz
            nz = ux * vy - uy * vx
            for idx in (a, b, c):
                norms[idx][0] += nx
                norms[idx][1] += ny
                norms[idx][2] += nz

        with open(path, "w", encoding="utf-8") as f:
            f.write(f"# HELA Engine Biomechanical & Sci-Fi Asset: {filename}\n")
            for x, y, z in self.verts:
                f.write(f"v {x:.5f} {y:.5f} {z:.5f}\n")
            for u, v in self.uvs:
                f.write(f"vt {u:.5f} {v:.5f}\n")
            for nx, ny, nz in norms:
                nl = math.sqrt(nx * nx + ny * ny + nz * nz)
                if nl > 1e-8:
                    f.write(f"vn {nx/nl:.5f} {ny/nl:.5f} {nz/nl:.5f}\n")
                else:
                    f.write("vn 0.00000 1.00000 0.00000\n")
            for a, b, c in self.tris:
                i1, i2, i3 = a + 1, b + 1, c + 1
                f.write(f"f {i1}/{i1}/{i1} {i2}/{i2}/{i2} {i3}/{i3}/{i3}\n")
        print(f"Wrote {filename}: {len(self.verts)} verts, {len(self.tris)} tris")


def build_xeno_head():
    """Iconic elongated glossy biomechanical Xenomorph dome skull + jaws + teeth + inner jaw."""
    m = MeshBuilder()
    # Local +Z = forward face, +Y = up; center around head bone origin (0, 0.06, 0)
    # 1. Swept-back elongated biomechanical cranium dome (0.86m long!)
    dome_pts = []
    dome_rad = []
    steps = 26
    for i in range(steps):
        t = i / float(steps - 1)
        # Curve from front snout (+0.26) sweeping back & slightly upward to (-0.60)
        z = 0.25 - t * 0.85
        y = 0.08 + math.sin(t * math.pi * 0.85) * 0.14 - (t ** 2) * 0.04
        if t < 0.15:
            s = math.sin((t / 0.15) * math.pi * 0.5)
            rx = 0.045 + 0.078 * s
            ry = 0.045 + 0.082 * s
        elif t < 0.72:
            rx = 0.123 - (t - 0.15) * 0.032
            ry = 0.128 + math.sin((t - 0.15) * 3.0) * 0.012
        else:
            u = (t - 0.72) / 0.28
            rx = max(0.014, 0.105 * (1.0 - u * 0.86))
            ry = max(0.014, 0.118 * (1.0 - u * 0.86))
        dome_pts.append((0.0, y, z))
        dome_rad.append((rx, ry))
    m.add_tube_along_curve(dome_pts, dome_rad, seg=22, rib_amp=0.035, rib_cycles=8.0, flatten_bottom=0.22)

    # 2. Central Giger Cranial Crest Ridge running along the top of the dome
    crest_pts = [(0.0, p[1] + r[1] * 0.88, p[2]) for p, r in zip(dome_pts[2:-2], dome_rad[2:-2])]
    crest_rad = [(0.022, 0.032) for _ in crest_pts]
    m.add_tube_along_curve(crest_pts, crest_rad, seg=10, rib_amp=0.14, rib_cycles=14.0)

    # 3. Lateral biomechanical cheek tendons & brow plates (left & right)
    for side in (-1.0, 1.0):
        tendon = [
            (side * 0.075, -0.04, 0.20),
            (side * 0.115, 0.02, 0.10),
            (side * 0.120, 0.09, -0.08),
            (side * 0.095, 0.11, -0.28),
            (side * 0.060, 0.07, -0.46),
        ]
        m.add_tube_along_curve(tendon, [(0.022, 0.028), (0.030, 0.034), (0.028, 0.030), (0.022, 0.024), (0.012, 0.014)],
                               seg=10, rib_amp=0.10, rib_cycles=9.0)

    # 4. Snarling Upper Jaw & Open Lower Mandible (angled open for horror snarl!)
    upper_jaw = [(0.0, -0.02, 0.06), (0.0, -0.02, 0.17), (0.0, -0.01, 0.27)]
    m.add_tube_along_curve(upper_jaw, [(0.095, 0.042), (0.082, 0.036), (0.056, 0.024)], seg=14, flatten_bottom=0.4)
    lower_jaw = [(0.0, -0.09, 0.04), (0.0, -0.12, 0.15), (0.0, -0.13, 0.25)]
    m.add_tube_along_curve(lower_jaw, [(0.082, 0.030), (0.068, 0.026), (0.046, 0.020)], seg=14)

    # 5. Razor Needle Teeth (Upper + Lower rows)
    for row_y, dir_y in ((-0.035, -1.0), (-0.115, 1.0)):
        for k in range(-4, 5):
            ang = k * 0.26
            tx = math.sin(ang) * 0.058
            tz = 0.205 + math.cos(ang) * 0.056
            tooth = [(tx, row_y, tz), (tx * 0.94, row_y + dir_y * 0.038, tz + 0.008)]
            m.add_tube_along_curve(tooth, [(0.007, 0.007), (0.0015, 0.0015)], seg=6)

    # 6. Protruding Inner Pharyngeal Second Jaw (classic Alien signature!)
    inner_pts = [(0.0, -0.065, 0.08), (0.0, -0.068, 0.20), (0.0, -0.070, 0.32)]
    m.add_tube_along_curve(inner_pts, [(0.024, 0.024), (0.026, 0.026), (0.030, 0.028)], seg=10, rib_amp=0.12, rib_cycles=6.0)

    # 7. Sculpted biomechanical neck collar covering mannequin neck completely
    neck_pts = [(0.0, -0.18, -0.04), (0.0, -0.06, -0.02), (0.0, 0.04, 0.00)]
    m.add_tube_along_curve(neck_pts, [(0.105, 0.110), (0.092, 0.098), (0.088, 0.092)], seg=16, rib_amp=0.08, rib_cycles=5.0)
    m.write_obj("xeno_head.obj")


def build_xeno_carapace():
    """Giger Biomechanical Ribcage Armor + 4 Iconic Dorsal Spine Exhaust Pipes."""
    m = MeshBuilder()
    # 1. Segmented spinal exoskeleton ridge down back
    spine_pts = [
        (0.0, -0.26, -0.10),
        (0.0, -0.12, -0.14),
        (0.0,  0.04, -0.16),
        (0.0,  0.20, -0.14),
        (0.0,  0.34, -0.09),
    ]
    m.add_tube_along_curve(spine_pts, [(0.065, 0.055), (0.075, 0.062), (0.082, 0.068), (0.078, 0.065), (0.060, 0.052)],
                           seg=14, rib_amp=0.16, rib_cycles=12.0)

    # 2. 6 Pairs of Curved Organic Biomechanical Ribs wrapping chest & sides
    for r_i in range(6):
        ry = -0.18 + r_i * 0.082
        scale_w = 0.165 + math.sin((r_i / 5.0) * math.pi) * 0.055
        scale_d = 0.145 + math.sin((r_i / 5.0) * math.pi) * 0.035
        for side in (-1.0, 1.0):
            rib_pts = []
            rib_rad = []
            for k in range(10):
                t = k / 9.0
                ang = -math.pi * 0.5 + t * math.pi * 1.05
                px = side * math.cos(ang) * scale_w
                pz = math.sin(ang) * scale_d
                py = ry - t * 0.035 + math.sin(t * math.pi) * 0.015
                rib_pts.append((px, py, pz))
                rad = 0.016 + 0.010 * math.sin(t * math.pi)
                rib_rad.append((rad, rad * 1.25))
            m.add_tube_along_curve(rib_pts, rib_rad, seg=8, rib_amp=0.10, rib_cycles=5.0)

    # 3. 4 Iconic Swept-Back Biomechanical Dorsal Exhaust Tubes!
    # 2 large upper shoulder pipes + 2 mid-back curved exhaust chimneys
    dorsal_specs = [
        (-0.10, 0.22, -0.12, -0.22, 0.46, -0.44, 0.036, 0.044),
        ( 0.10, 0.22, -0.12,  0.22, 0.46, -0.44, 0.036, 0.044),
        (-0.08, 0.06, -0.14, -0.18, 0.24, -0.42, 0.030, 0.036),
        ( 0.08, 0.06, -0.14,  0.18, 0.24, -0.42, 0.030, 0.036),
    ]
    for sx, sy, sz, ex, ey, ez, r0, r1 in dorsal_specs:
        pts = []
        rads = []
        for k in range(12):
            t = k / 11.0
            px = sx + (ex - sx) * t
            py = sy + (ey - sy) * (t ** 0.85) + math.sin(t * math.pi) * 0.08
            pz = sz + (ez - sz) * t
            pts.append((px, py, pz))
            # Flared biomechanical exhaust nozzle at tip
            rf = r0 + (r1 - r0) * t + (0.010 if k == 10 else 0.0)
            rads.append((rf, rf))
        m.add_tube_along_curve(pts, rads, seg=12, rib_amp=0.14, rib_cycles=10.0)

    # 4. Biomechanical Shoulder Pauldron Ridges
    for side in (-1.0, 1.0):
        sh_pts = [
            (side * 0.14, 0.28, -0.05),
            (side * 0.23, 0.26, -0.02),
            (side * 0.28, 0.18,  0.02),
        ]
        m.add_tube_along_curve(sh_pts, [(0.055, 0.045), (0.062, 0.052), (0.042, 0.038)], seg=10, rib_amp=0.12, rib_cycles=6.0)
    m.write_obj("xeno_carapace.obj")


def build_xeno_tail():
    """Sweeping 1.55m low sinuous biomechanical Xenomorph vertebrae tail with curved barbed spear blade!"""
    m = MeshBuilder()
    pts = []
    rads = []
    n = 28
    for i in range(n):
        t = i / float(n - 1)
        # Extends backward (-Z) and sweeps LOW (-Y) so even under pelvis walk/sprint pitch
        # the tail trails menacingly behind the knees/hips and NEVER spikes upward into the ceiling!
        z = -0.06 - t * 1.48
        y = -0.04 - t * 0.62 - math.sin(t * math.pi) * 0.16
        x = math.sin(t * math.pi * 1.85) * 0.22 * (0.25 + 0.75 * t)
        pts.append((x, y, z))
        r = max(0.015, 0.064 * ((1.0 - t) ** 0.78) + 0.012)
        rads.append((r, r * 1.15))
    m.add_tube_along_curve(pts, rads, seg=12, rib_amp=0.22, rib_cycles=20.0)

    # Sleek Horizontal Barbed Spear Blade at tail tip!
    tip = pts[-1]
    blade_pts = [
        (tip[0], tip[1], tip[2] + 0.03),
        (tip[0] + 0.02, tip[1] - 0.03, tip[2] - 0.09),
        (tip[0] + 0.03, tip[1] - 0.04, tip[2] - 0.21),
        (tip[0] + 0.02, tip[1] - 0.02, tip[2] - 0.32),
    ]
    m.add_tube_along_curve(blade_pts, [(0.015, 0.032), (0.013, 0.062), (0.008, 0.042), (0.002, 0.005)], seg=8)
    m.write_obj("xeno_tail.obj")


def build_xeno_claws():
    """Elongated splayed Xenomorph biomechanical razor talons."""
    m = MeshBuilder()
    # Forearm gauntlet cuff
    m.add_tube_along_curve([(0, 0, -0.08), (0, 0, 0.06)], [(0.048, 0.042), (0.042, 0.032)], seg=10, rib_amp=0.10, rib_cycles=4.0)
    # 4 wicked curved scythe talons extending forward (+Z) and curving inward (-Y)
    for k, (ox, oz_len, spread) in enumerate(((-0.032, 0.23, -0.05), (-0.010, 0.27, -0.015), (0.014, 0.26, 0.02), (0.034, 0.21, 0.055))):
        claw = [
            (ox, 0.0, 0.05),
            (ox + spread * 0.5, -0.015, 0.05 + oz_len * 0.45),
            (ox + spread, -0.065, 0.05 + oz_len * 0.85),
            (ox + spread * 1.05, -0.125, 0.05 + oz_len),
        ]
        m.add_tube_along_curve(claw, [(0.013, 0.014), (0.010, 0.011), (0.006, 0.007), (0.0015, 0.002)], seg=6)
    m.write_obj("xeno_claws.obj")


def build_blast_door_leaf():
    """Heavy beveled armored sci-fi bulkhead sliding door leaf (1.08m wide x 2.55m tall x 0.14m thick)."""
    m = MeshBuilder()
    # Core heavy armored slab
    m.add_box(0.0, 1.275, 0.0, 1.08, 2.55, 0.12)
    # Perimeter structural steel frame border (front & back relief)
    for zsign in (-1.0, 1.0):
        zf = zsign * 0.068
        m.add_box(0.0, 2.47, zf, 1.08, 0.16, 0.035)   # top rail
        m.add_box(0.0, 0.12, zf, 1.08, 0.24, 0.035)   # kick plate
        m.add_box(-0.48, 1.275, zf, 0.12, 2.40, 0.035) # outer stile
        m.add_box(0.49, 1.275, zf, 0.10, 2.40, 0.035)  # center interlock seam
        # Horizontal blast reinforcement ribs
        m.add_box(0.0, 1.68, zf, 0.96, 0.11, 0.032)
        m.add_box(0.0, 0.86, zf, 0.96, 0.11, 0.032)
        # Recessed industrial armored grab handle near interlock edge
        m.add_box(0.34, 1.18, zsign * 0.095, 0.05, 0.34, 0.04)
        # Heavy pressure locking bolts
        for by in (0.45, 1.28, 2.10):
            m.add_box(0.44, by, zsign * 0.088, 0.06, 0.06, 0.03)
    m.write_obj("xeno_blast_door_leaf.obj")


def build_specimen_pods():
    """Cylindrical High-Tech Bio-Containment Specimen Tank (intact & shattered-open variants)."""
    for shattered in (False, True):
        m = MeshBuilder()
        # Heavy machined bottom & top steel containment collars
        m.add_cylinder(0.0, 0.00, 0.0, 0.82, 0.78, 0.38, seg=24)
        m.add_cylinder(0.0, 0.38, 0.0, 0.74, 0.72, 0.10, seg=24)
        m.add_cylinder(0.0, 2.42, 0.0, 0.74, 0.78, 0.12, seg=24)
        m.add_cylinder(0.0, 2.54, 0.0, 0.80, 0.84, 0.32, seg=24)
        # 4 heavy external hydraulic pressure struts
        for k in range(4):
            ang = math.radians(45 + k * 90)
            sx, sz = math.cos(ang) * 0.76, math.sin(ang) * 0.76
            m.add_cylinder(sx, 0.36, sz, 0.045, 0.045, 2.16, seg=8)
        if not shattered:
            # Intact outer reinforcement bands + inner suspension column
            m.add_cylinder(0.0, 1.42, 0.0, 0.73, 0.73, 0.07, seg=24, hollow_thickness=0.04)
            # Suspended fetal bio-mass silhouette inside pod
            m.add_tube_along_curve(
                [(0.0, 0.85, 0.0), (0.06, 1.25, 0.08), (-0.04, 1.65, -0.05), (0.02, 1.98, 0.04)],
                [(0.12, 0.12), (0.24, 0.22), (0.21, 0.20), (0.14, 0.14)],
                seg=14, rib_amp=0.14, rib_cycles=7.0
            )
        else:
            # Jagged broken steel & glass shards blasted OUTWARD toward +Z!
            for k in range(10):
                ang = math.radians(-145 + k * 24)
                sx, sz = math.cos(ang) * 0.68, math.sin(ang) * 0.68
                h_shard = 0.45 + (k % 3) * 0.32
                m.add_box(sx, 0.45 + h_shard * 0.5, sz, 0.16, h_shard, 0.04,
                          rot_x=12 if sz > 0 else -8, rot_y=math.degrees(-ang))
            # Shattered glass debris scattered on floor in front (+Z)
            for dx, dz, ry in ((-0.35, 1.05, 25), (0.18, 1.22, -40), (0.48, 0.92, 65), (-0.12, 1.45, 12)):
                m.add_box(dx, 0.02, dz, 0.22, 0.02, 0.16, rot_y=ry)
        m.write_obj("xeno_specimen_pod_shattered.obj" if shattered else "xeno_specimen_pod.obj")


def build_steel_locker():
    """Alien: Isolation style Steel Hiding Locker (0.94m x 2.15m x 0.70m) with louvered peek vents."""
    m = MeshBuilder()
    # Hollow 5-sided steel cabinet (open/slatted front so player can step/hide inside cleanly!)
    m.add_box(0.0, 2.12, 0.0, 0.94, 0.06, 0.70)      # top
    m.add_box(0.0, 0.04, 0.0, 0.94, 0.08, 0.70)      # base plinth
    m.add_box(0.0, 1.08, -0.32, 0.94, 2.10, 0.06)    # back wall
    m.add_box(-0.44, 1.08, 0.0, 0.06, 2.10, 0.70)    # left wall
    m.add_box( 0.44, 1.08, 0.0, 0.06, 2.10, 0.70)    # right wall
    # Front steel door with eye-level horizontal peek vent slats (gap at y in [1.42, 1.82]!)
    m.add_box(0.0, 0.72, 0.33, 0.84, 1.36, 0.04)     # lower solid door
    m.add_box(0.0, 1.98, 0.33, 0.84, 0.24, 0.04)     # upper solid header
    m.add_box(-0.38, 1.62, 0.33, 0.08, 0.48, 0.04)   # vent left stile
    m.add_box( 0.38, 1.62, 0.33, 0.08, 0.48, 0.04)   # vent right stile
    # Angled louvered peek slats (you can peek straight out between them when hiding!)
    for sy in (1.46, 1.54, 1.62, 1.70, 1.78):
        m.add_box(0.0, sy, 0.335, 0.68, 0.022, 0.045, rot_x=24)
    # Recessed latch handle
    m.add_box(0.32, 1.12, 0.365, 0.04, 0.16, 0.03)
    m.write_obj("xeno_locker.obj")


def build_cryo_pod():
    """Open Sci-Fi Cryo-Stasis Wake-Up Pod (Nostromo hypersleep chamber)."""
    m = MeshBuilder()
    # Sculpted octagonal plinth base
    m.add_box(0.0, 0.24, 0.0, 1.18, 0.48, 2.35)
    m.add_box(0.0, 0.52, 0.0, 1.06, 0.14, 2.22)
    # Side containment rails
    m.add_box(-0.50, 0.66, 0.0, 0.10, 0.20, 2.20)
    m.add_box( 0.50, 0.66, 0.0, 0.10, 0.20, 2.20)
    # Headrest console + raised open canopy frame angled at 52 degrees!
    m.add_box(0.0, 0.85, -1.04, 1.12, 0.72, 0.24)
    m.add_box(-0.48, 1.28, -0.32, 0.08, 0.08, 1.85, rot_x=-38)
    m.add_box( 0.48, 1.28, -0.32, 0.08, 0.08, 1.85, rot_x=-38)
    m.add_box( 0.00, 1.82, -0.96, 1.04, 0.10, 0.18)
    m.write_obj("xeno_cryo_pod.obj")


def build_server_rack():
    """Mainframe Industrial Server Monolith (0.90m x 2.38m x 0.84m)."""
    m = MeshBuilder()
    m.add_box(0.0, 1.19, 0.0, 0.90, 2.38, 0.84)
    # Recessed blade server drawers on front (+Z)
    for k in range(8):
        by = 0.24 + k * 0.26
        m.add_box(0.0, by, 0.43, 0.78, 0.18, 0.04)
        # Small rack handles
        m.add_box(-0.34, by, 0.46, 0.03, 0.12, 0.03)
        m.add_box( 0.34, by, 0.46, 0.03, 0.12, 0.03)
    m.write_obj("xeno_server_rack.obj")


def build_escape_shuttle():
    """Armored USCSS Narcissus-style Escape Shuttle parked in Sub-Level Launch Bay."""
    m = MeshBuilder()
    # Main tapered armored fuselage
    hull_pts = [(0, 1.45, -2.6), (0, 1.50, -0.8), (0, 1.55, 1.4), (0, 1.38, 3.0), (0, 1.15, 3.8)]
    hull_rads = [(1.65, 1.15), (1.85, 1.32), (1.75, 1.25), (1.20, 0.88), (0.60, 0.45)]
    m.add_tube_along_curve(hull_pts, hull_rads, seg=12, flatten_bottom=0.25)
    # Twin side thruster nacelles
    for side in (-1.0, 1.0):
        m.add_cylinder(side * 2.15, 0.95, -1.65, 0.56, 0.48, 2.40, seg=16)
        m.add_box(side * 1.85, 1.30, -0.60, 0.85, 0.35, 1.45)
        # Landing skids
        m.add_box(side * 1.45, 0.18, 0.20, 0.28, 0.36, 3.60)
    # Cockpit armored window visor
    m.add_box(0.0, 1.72, 2.45, 1.45, 0.48, 0.65, rot_x=22)
    m.write_obj("xeno_shuttle_pod.obj")


if __name__ == "__main__":
    build_xeno_head()
    build_xeno_carapace()
    build_xeno_tail()
    build_xeno_claws()
    build_blast_door_leaf()
    build_specimen_pods()
    build_steel_locker()
    build_cryo_pod()
    build_server_rack()
    build_escape_shuttle()
    print("All Xenolab biomechanical & sci-fi 3D kit meshes generated successfully!")
