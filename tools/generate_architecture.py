import math
import os

def normalize(v):
    l = math.sqrt(v[0]*v[0] + v[1]*v[1] + v[2]*v[2])
    if l < 1e-6:
        return (0.0, 1.0, 0.0)
    return (v[0]/l, v[1]/l, v[2]/l)

def cross(a, b):
    return (
        a[1]*b[2] - a[2]*b[1],
        a[2]*b[0] - a[0]*b[2],
        a[0]*b[1] - a[1]*b[0]
    )

class OBJMesh:
    def __init__(self, name):
        self.name = name
        self.vertices = []
        self.texcoords = []
        self.normals = []
        self.faces = []

    def add_vertex(self, x, y, z):
        self.vertices.append((x, y, z))
        return len(self.vertices)

    def add_uv(self, u, v):
        self.texcoords.append((u, v))
        return len(self.texcoords)

    def add_normal(self, nx, ny, nz):
        self.normals.append(normalize((nx, ny, nz)))
        return len(self.normals)

    def add_quad(self, v1, v2, v3, v4, uv1, uv2, uv3, uv4, n1, n2, n3, n4):
        # Two triangles: (v1, v2, v3) and (v1, v3, v4)
        self.faces.append([(v1, uv1, n1), (v2, uv2, n2), (v3, uv3, n3)])
        self.faces.append([(v1, uv1, n1), (v3, uv3, n3), (v4, uv4, n4)])

    def add_tri(self, v1, v2, v3, uv1, uv2, uv3, n1, n2, n3):
        self.faces.append([(v1, uv1, n1), (v2, uv2, n2), (v3, uv3, n3)])

    def add_box(self, cx, cy, cz, sx, sy, sz, u_tile=1.0, v_tile=1.0):
        hx, hy, hz = sx * 0.5, sy * 0.5, sz * 0.5
        # 6 faces
        faces_data = [
            # +Z front
            ([(cx-hx, cy-hy, cz+hz), (cx+hx, cy-hy, cz+hz), (cx+hx, cy+hy, cz+hz), (cx-hx, cy+hy, cz+hz)], (0, 0, 1)),
            # -Z back
            ([(cx+hx, cy-hy, cz-hz), (cx-hx, cy-hy, cz-hz), (cx-hx, cy+hy, cz-hz), (cx+hx, cy+hy, cz-hz)], (0, 0, -1)),
            # +X right
            ([(cx+hx, cy-hy, cz+hz), (cx+hx, cy-hy, cz-hz), (cx+hx, cy+hy, cz-hz), (cx+hx, cy+hy, cz+hz)], (1, 0, 0)),
            # -X left
            ([(cx-hx, cy-hy, cz-hz), (cx-hx, cy-hy, cz+hz), (cx-hx, cy+hy, cz+hz), (cx-hx, cy+hy, cz-hz)], (-1, 0, 0)),
            # +Y top
            ([(cx-hx, cy+hy, cz+hz), (cx+hx, cy+hy, cz+hz), (cx+hx, cy+hy, cz-hz), (cx-hx, cy+hy, cz-hz)], (0, 1, 0)),
            # -Y bottom
            ([(cx-hx, cy-hy, cz-hz), (cx+hx, cy-hy, cz-hz), (cx+hx, cy-hy, cz+hz), (cx-hx, cy-hy, cz+hz)], (0, -1, 0)),
        ]
        for quad_verts, norm in faces_data:
            n_idx = self.add_normal(*norm)
            uv1 = self.add_uv(0.0, 0.0)
            uv2 = self.add_uv(u_tile, 0.0)
            uv3 = self.add_uv(u_tile, v_tile)
            uv4 = self.add_uv(0.0, v_tile)
            v_indices = [self.add_vertex(*p) for p in quad_verts]
            self.add_quad(v_indices[0], v_indices[1], v_indices[2], v_indices[3],
                          uv1, uv2, uv3, uv4,
                          n_idx, n_idx, n_idx, n_idx)

    def write_file(self, filepath):
        with open(filepath, 'w') as f:
            f.write(f"# HELA Engine Sculpted 3D Asset: {self.name}\n")
            f.write(f"# Vertices: {len(self.vertices)}, Triangles: {len(self.faces)}\n\n")
            for x, y, z in self.vertices:
                f.write(f"v {x:.4f} {y:.4f} {z:.4f}\n")
            for u, v in self.texcoords:
                f.write(f"vt {u:.4f} {v:.4f}\n")
            for nx, ny, nz in self.normals:
                f.write(f"vn {nx:.4f} {ny:.4f} {nz:.4f}\n")
            f.write(f"\no {self.name}\ns 1\n")
            for face in self.faces:
                f.write("f " + " ".join(f"{v}/{vt}/{vn}" for v, vt, vn in face) + "\n")
        print(f"[HELA OK] Generated '{filepath}' ({len(self.faces)} Tris)")

# -----------------------------------------------------------------------------
# 1. GREEK FLUTED DORIC/IONIC COLUMN
# -----------------------------------------------------------------------------
def build_greek_column(filepath):
    mesh = OBJMesh("GreekPillar")

    # Base Plinths
    mesh.add_box(0, 0.125, 0, 1.4, 0.25, 1.4, 1.0, 0.5)
    mesh.add_box(0, 0.325, 0, 1.2, 0.15, 1.2, 1.0, 0.5)

    # Torus and Scotia rings
    rings = [
        (0.40, 0.56, 32), # Torus bottom
        (0.48, 0.58, 32), # Torus apex
        (0.56, 0.54, 32), # Torus top
        (0.62, 0.48, 32), # Scotia recess
        (0.70, 0.50, 32), # Shaft base fillet
    ]
    # Build ring strip
    for i in range(len(rings) - 1):
        y0, r0, segs = rings[i]
        y1, r1, _    = rings[i+1]
        for s in range(segs):
            th0 = 2.0 * math.pi * s / segs
            th1 = 2.0 * math.pi * (s + 1) / segs
            p00 = (r0 * math.cos(th0), y0, r0 * math.sin(th0))
            p10 = (r0 * math.cos(th1), y0, r0 * math.sin(th1))
            p11 = (r1 * math.cos(th1), y1, r1 * math.sin(th1))
            p01 = (r1 * math.cos(th0), y1, r1 * math.sin(th0))

            n0 = (math.cos(th0), (r0 - r1)/(y1 - y0), math.sin(th0))
            n1 = (math.cos(th1), (r0 - r1)/(y1 - y0), math.sin(th1))

            v1 = mesh.add_vertex(*p00)
            v2 = mesh.add_vertex(*p10)
            v3 = mesh.add_vertex(*p11)
            v4 = mesh.add_vertex(*p01)

            uv1 = mesh.add_uv(s / segs, y0)
            uv2 = mesh.add_uv((s + 1) / segs, y0)
            uv3 = mesh.add_uv((s + 1) / segs, y1)
            uv4 = mesh.add_uv(s / segs, y1)

            n_a = mesh.add_normal(*n0)
            n_b = mesh.add_normal(*n1)
            mesh.add_quad(v1, v2, v3, v4, uv1, uv2, uv3, uv4, n_a, n_b, n_b, n_a)

    # Shaft with 24 Flutes and Classical Entasis (y = 0.70 to 5.20)
    flutes = 24
    height_steps = 14
    flute_sub = 2 # 2 facets per flute = 48 facets around perimeter

    shaft_y_start = 0.70
    shaft_y_end   = 5.20

    def get_shaft_radius(y, th):
        t = (y - shaft_y_start) / (shaft_y_end - shaft_y_start)
        # Classical Entasis curve
        base_r = 0.48 * (1.0 - 0.16 * t * t)
        # Flute depression
        flute_depth = 0.038 * math.cos(flutes * th)
        return max(base_r - flute_depth, 0.2)

    total_radial_steps = flutes * flute_sub
    for h in range(height_steps):
        t0 = h / height_steps
        t1 = (h + 1) / height_steps
        y0 = shaft_y_start + t0 * (shaft_y_end - shaft_y_start)
        y1 = shaft_y_start + t1 * (shaft_y_end - shaft_y_start)

        for s in range(total_radial_steps):
            th0 = 2.0 * math.pi * s / total_radial_steps
            th1 = 2.0 * math.pi * (s + 1) / total_radial_steps

            r00 = get_shaft_radius(y0, th0)
            r10 = get_shaft_radius(y0, th1)
            r11 = get_shaft_radius(y1, th1)
            r01 = get_shaft_radius(y1, th0)

            p00 = (r00 * math.cos(th0), y0, r00 * math.sin(th0))
            p10 = (r10 * math.cos(th1), y0, r10 * math.sin(th1))
            p11 = (r11 * math.cos(th1), y1, r11 * math.sin(th1))
            p01 = (r01 * math.cos(th0), y1, r01 * math.sin(th0))

            # Fluted normal with surface tangent derivative
            norm00 = (math.cos(th0) + 0.12 * math.sin(flutes * th0) * -math.sin(th0),
                      0.04,
                      math.sin(th0) + 0.12 * math.sin(flutes * th0) * math.cos(th0))
            norm10 = (math.cos(th1) + 0.12 * math.sin(flutes * th1) * -math.sin(th1),
                      0.04,
                      math.sin(th1) + 0.12 * math.sin(flutes * th1) * math.cos(th1))

            v1 = mesh.add_vertex(*p00)
            v2 = mesh.add_vertex(*p10)
            v3 = mesh.add_vertex(*p11)
            v4 = mesh.add_vertex(*p01)

            uv1 = mesh.add_uv(s / total_radial_steps * 4.0, t0 * 6.0)
            uv2 = mesh.add_uv((s + 1) / total_radial_steps * 4.0, t0 * 6.0)
            uv3 = mesh.add_uv((s + 1) / total_radial_steps * 4.0, t1 * 6.0)
            uv4 = mesh.add_uv(s / total_radial_steps * 4.0, t1 * 6.0)

            n_a = mesh.add_normal(*norm00)
            n_b = mesh.add_normal(*norm10)
            mesh.add_quad(v1, v2, v3, v4, uv1, uv2, uv3, uv4, n_a, n_b, n_b, n_a)

    # Capital (Echinus flare + Abacus block + Cornice top)
    # 1. Echinus flare
    segs = 32
    y_ec_bot = 5.20
    y_ec_top = 5.48
    r_ec_bot = 0.40
    r_ec_top = 0.62
    for s in range(segs):
        th0 = 2.0 * math.pi * s / segs
        th1 = 2.0 * math.pi * (s + 1) / segs
        p00 = (r_ec_bot * math.cos(th0), y_ec_bot, r_ec_bot * math.sin(th0))
        p10 = (r_ec_bot * math.cos(th1), y_ec_bot, r_ec_bot * math.sin(th1))
        p11 = (r_ec_top * math.cos(th1), y_ec_top, r_ec_top * math.sin(th1))
        p01 = (r_ec_top * math.cos(th0), y_ec_top, r_ec_top * math.sin(th0))

        v1 = mesh.add_vertex(*p00)
        v2 = mesh.add_vertex(*p10)
        v3 = mesh.add_vertex(*p11)
        v4 = mesh.add_vertex(*p01)

        uv1 = mesh.add_uv(s / segs, 0.0)
        uv2 = mesh.add_uv((s + 1) / segs, 0.0)
        uv3 = mesh.add_uv((s + 1) / segs, 1.0)
        uv4 = mesh.add_uv(s / segs, 1.0)

        n_a = mesh.add_normal(math.cos(th0), 0.7, math.sin(th0))
        n_b = mesh.add_normal(math.cos(th1), 0.7, math.sin(th1))
        mesh.add_quad(v1, v2, v3, v4, uv1, uv2, uv3, uv4, n_a, n_b, n_b, n_a)

    # 2. Abacus block (Square capital)
    mesh.add_box(0, 5.62, 0, 1.30, 0.28, 1.30, 1.0, 0.4)
    # 3. Capital Cornice slab
    mesh.add_box(0, 5.86, 0, 1.45, 0.20, 1.45, 1.0, 0.3)

    mesh.write_file(filepath)

# -----------------------------------------------------------------------------
# 2. BROKEN RUINED COLUMN
# -----------------------------------------------------------------------------
def build_broken_column(filepath):
    mesh = OBJMesh("BrokenPillar")
    # Base
    mesh.add_box(0, 0.125, 0, 1.4, 0.25, 1.4, 1.0, 0.5)
    mesh.add_box(0, 0.325, 0, 1.2, 0.15, 1.2, 1.0, 0.5)

    flutes = 20
    height_steps = 8
    shaft_y_start = 0.45
    shaft_y_end   = 2.80

    total_radial_steps = flutes * 2
    for h in range(height_steps):
        t0 = h / height_steps
        t1 = (h + 1) / height_steps
        y0 = shaft_y_start + t0 * (shaft_y_end - shaft_y_start)
        y1 = shaft_y_start + t1 * (shaft_y_end - shaft_y_start)

        for s in range(total_radial_steps):
            th0 = 2.0 * math.pi * s / total_radial_steps
            th1 = 2.0 * math.pi * (s + 1) / total_radial_steps

            # Fractured jagged break at top (higher on one side, lower on other)
            fracture_offset0 = math.sin(th0 * 1.5) * 0.45 + (math.sin(th0 * 7.0) * 0.08)
            fracture_offset1 = math.sin(th1 * 1.5) * 0.45 + (math.sin(th1 * 7.0) * 0.08)

            y_top0 = min(y1, shaft_y_end - 0.4 + fracture_offset0)
            y_top1 = min(y1, shaft_y_end - 0.4 + fracture_offset1)

            if y0 >= y_top0 and y0 >= y_top1:
                continue

            r = 0.48 - 0.04 * math.cos(flutes * th0)
            r_next = 0.48 - 0.04 * math.cos(flutes * th1)

            p00 = (r * math.cos(th0), y0, r * math.sin(th0))
            p10 = (r_next * math.cos(th1), y0, r_next * math.sin(th1))
            p11 = (r_next * math.cos(th1), y_top1, r_next * math.sin(th1))
            p01 = (r * math.cos(th0), y_top0, r * math.sin(th0))

            v1 = mesh.add_vertex(*p00)
            v2 = mesh.add_vertex(*p10)
            v3 = mesh.add_vertex(*p11)
            v4 = mesh.add_vertex(*p01)

            uv1 = mesh.add_uv(s / total_radial_steps * 3.0, y0 * 0.8)
            uv2 = mesh.add_uv((s + 1) / total_radial_steps * 3.0, y0 * 0.8)
            uv3 = mesh.add_uv((s + 1) / total_radial_steps * 3.0, y_top1 * 0.8)
            uv4 = mesh.add_uv(s / total_radial_steps * 3.0, y_top0 * 0.8)

            n_a = mesh.add_normal(math.cos(th0), 0.05, math.sin(th0))
            n_b = mesh.add_normal(math.cos(th1), 0.05, math.sin(th1))
            mesh.add_quad(v1, v2, v3, v4, uv1, uv2, uv3, uv4, n_a, n_b, n_b, n_a)

    # Shattered top cap
    top_center = (0.0, 2.7, 0.0)
    v_center = mesh.add_vertex(*top_center)
    uv_c = mesh.add_uv(0.5, 0.5)
    n_up = mesh.add_normal(0.4, 0.9, 0.2)
    for s in range(total_radial_steps):
        th0 = 2.0 * math.pi * s / total_radial_steps
        th1 = 2.0 * math.pi * (s + 1) / total_radial_steps
        frac0 = math.sin(th0 * 1.5) * 0.45 + (math.sin(th0 * 7.0) * 0.08)
        frac1 = math.sin(th1 * 1.5) * 0.45 + (math.sin(th1 * 7.0) * 0.08)
        y_top0 = shaft_y_end - 0.4 + frac0
        y_top1 = shaft_y_end - 0.4 + frac1
        r0 = 0.48 - 0.04 * math.cos(flutes * th0)
        r1 = 0.48 - 0.04 * math.cos(flutes * th1)
        p0 = (r0 * math.cos(th0), y_top0, r0 * math.sin(th0))
        p1 = (r1 * math.cos(th1), y_top1, r1 * math.sin(th1))
        va = mesh.add_vertex(*p0)
        vb = mesh.add_vertex(*p1)
        uva = mesh.add_uv(0.5 + 0.5 * math.cos(th0), 0.5 + 0.5 * math.sin(th0))
        uvb = mesh.add_uv(0.5 + 0.5 * math.cos(th1), 0.5 + 0.5 * math.sin(th1))
        mesh.add_tri(v_center, va, vb, uv_c, uva, uvb, n_up, n_up, n_up)

    # 2 Fallen broken drum fragments on the ground
    mesh.add_box(0.95, 0.35, 0.45, 0.75, 0.65, 0.85, 1.0, 1.0)
    mesh.add_box(-0.85, 0.22, 0.75, 0.65, 0.45, 0.65, 1.0, 1.0)

    mesh.write_file(filepath)

# -----------------------------------------------------------------------------
# 3. MONUMENTAL ROMAN ARCHWAY
# -----------------------------------------------------------------------------
def build_roman_archway(filepath):
    mesh = OBJMesh("RomanArchway")

    # Left & Right Monumental Pylons
    # Left Pillar Base & Shaft (x: -3.8 to -2.0, z: -1.0 to +1.0)
    mesh.add_box(-2.9, 0.25, 0.0, 1.8, 0.5, 2.2, 1.0, 0.4) # Base plinth
    mesh.add_box(-2.9, 2.50, 0.0, 1.5, 4.0, 1.8, 1.0, 2.5) # Shaft
    mesh.add_box(-2.9, 4.65, 0.0, 1.7, 0.3, 2.0, 1.0, 0.3) # Impost capital

    # Right Pillar Base & Shaft (x: +2.0 to +3.8)
    mesh.add_box(2.9, 0.25, 0.0, 1.8, 0.5, 2.2, 1.0, 0.4)
    mesh.add_box(2.9, 2.50, 0.0, 1.5, 4.0, 1.8, 1.0, 2.5)
    mesh.add_box(2.9, 4.65, 0.0, 1.7, 0.3, 2.0, 1.0, 0.3)

    # Semicircular Barrel Vault Arch (Arch span: -2.15 to +2.15 -> R_inner = 2.15, R_outer = 2.9)
    # Impost height = 4.5
    r_in  = 2.15
    r_out = 2.90
    depth = 1.8
    hz = depth * 0.5
    arch_segs = 18

    for s in range(arch_segs):
        ang0 = math.pi * s / arch_segs
        ang1 = math.pi * (s + 1) / arch_segs

        # Inner vault surface (facing inward towards center of arch)
        x_in0 = r_in * math.cos(ang0)
        y_in0 = 4.5 + r_in * math.sin(ang0)
        x_in1 = r_in * math.cos(ang1)
        y_in1 = 4.5 + r_in * math.sin(ang1)

        # Outer voussoir ring
        x_out0 = r_out * math.cos(ang0)
        y_out0 = 4.5 + r_out * math.sin(ang0)
        x_out1 = r_out * math.cos(ang1)
        y_out1 = 4.5 + r_out * math.sin(ang1)

        # 1. Front Arch Face (+Z)
        v1 = mesh.add_vertex(x_in0, y_in0, hz)
        v2 = mesh.add_vertex(x_out0, y_out0, hz)
        v3 = mesh.add_vertex(x_out1, y_out1, hz)
        v4 = mesh.add_vertex(x_in1, y_in1, hz)
        uv1 = mesh.add_uv(s / arch_segs, 0.0)
        uv2 = mesh.add_uv(s / arch_segs, 1.0)
        uv3 = mesh.add_uv((s + 1) / arch_segs, 1.0)
        uv4 = mesh.add_uv((s + 1) / arch_segs, 0.0)
        n_front = mesh.add_normal(0, 0, 1)
        mesh.add_quad(v1, v2, v3, v4, uv1, uv2, uv3, uv4, n_front, n_front, n_front, n_front)

        # 2. Back Arch Face (-Z)
        b1 = mesh.add_vertex(x_out0, y_out0, -hz)
        b2 = mesh.add_vertex(x_in0, y_in0, -hz)
        b3 = mesh.add_vertex(x_in1, y_in1, -hz)
        b4 = mesh.add_vertex(x_out1, y_out1, -hz)
        n_back = mesh.add_normal(0, 0, -1)
        mesh.add_quad(b1, b2, b3, b4, uv1, uv2, uv3, uv4, n_back, n_back, n_back, n_back)

        # 3. Inner Barrel Vault (Facing downward/inward)
        in1 = mesh.add_vertex(x_in0, y_in0, -hz)
        in2 = mesh.add_vertex(x_in0, y_in0, hz)
        in3 = mesh.add_vertex(x_in1, y_in1, hz)
        in4 = mesh.add_vertex(x_in1, y_in1, -hz)
        norm_in0 = (-math.cos(ang0), -math.sin(ang0), 0)
        norm_in1 = (-math.cos(ang1), -math.sin(ang1), 0)
        na = mesh.add_normal(*norm_in0)
        nb = mesh.add_normal(*norm_in1)
        uv_in1 = mesh.add_uv(0.0, s / arch_segs * 4.0)
        uv_in2 = mesh.add_uv(1.0, s / arch_segs * 4.0)
        uv_in3 = mesh.add_uv(1.0, (s + 1) / arch_segs * 4.0)
        uv_in4 = mesh.add_uv(0.0, (s + 1) / arch_segs * 4.0)
        mesh.add_quad(in1, in2, in3, in4, uv_in1, uv_in2, uv_in3, uv_in4, na, na, nb, nb)

    # Projecting Keystone (Center Lock Stone at top of arch)
    mesh.add_box(0.0, 7.0, 0.0, 0.85, 1.25, 2.2, 1.0, 1.0)

    # Attic Entablature & Heavy Classical Cornice Roof
    mesh.add_box(0.0, 7.60, 0.0, 7.8, 0.5, 2.1, 3.0, 0.5) # Frieze
    mesh.add_box(0.0, 8.00, 0.0, 8.4, 0.35, 2.4, 3.5, 0.4) # Overhanging Dentil Cornice
    mesh.add_box(0.0, 8.35, 0.0, 8.0, 0.35, 2.1, 3.0, 0.3) # Parapet Pedestal

    mesh.write_file(filepath)

# -----------------------------------------------------------------------------
# 4. CEREMONIAL TEMPLE SANCTUARY ALTAR
# -----------------------------------------------------------------------------
def build_temple_altar(filepath):
    mesh = OBJMesh("TempleAltar")

    # 3-Tier Stepped Octagonal Dais Base
    def add_octagonal_tier(cy, h, r):
        segs = 8
        hy = h * 0.5
        y_bot = cy - hy
        y_top = cy + hy

        # Side faces
        for s in range(segs):
            th0 = 2.0 * math.pi * s / segs + (math.pi / 8.0)
            th1 = 2.0 * math.pi * (s + 1) / segs + (math.pi / 8.0)
            p00 = (r * math.cos(th0), y_bot, r * math.sin(th0))
            p10 = (r * math.cos(th1), y_bot, r * math.sin(th1))
            p11 = (r * math.cos(th1), y_top, r * math.sin(th1))
            p01 = (r * math.cos(th0), y_top, r * math.sin(th0))

            n = (math.cos((th0 + th1) * 0.5), 0, math.sin((th0 + th1) * 0.5))
            n_idx = mesh.add_normal(*n)

            v1 = mesh.add_vertex(*p00)
            v2 = mesh.add_vertex(*p10)
            v3 = mesh.add_vertex(*p11)
            v4 = mesh.add_vertex(*p01)

            uv1 = mesh.add_uv(s / 8.0, 0.0)
            uv2 = mesh.add_uv((s + 1) / 8.0, 0.0)
            uv3 = mesh.add_uv((s + 1) / 8.0, 1.0)
            uv4 = mesh.add_uv(s / 8.0, 1.0)
            mesh.add_quad(v1, v2, v3, v4, uv1, uv2, uv3, uv4, n_idx, n_idx, n_idx, n_idx)

        # Top face
        n_up = mesh.add_normal(0, 1, 0)
        v_c = mesh.add_vertex(0, y_top, 0)
        uv_c = mesh.add_uv(0.5, 0.5)
        for s in range(segs):
            th0 = 2.0 * math.pi * s / segs + (math.pi / 8.0)
            th1 = 2.0 * math.pi * (s + 1) / segs + (math.pi / 8.0)
            p0 = (r * math.cos(th0), y_top, r * math.sin(th0))
            p1 = (r * math.cos(th1), y_top, r * math.sin(th1))
            va = mesh.add_vertex(*p0)
            vb = mesh.add_vertex(*p1)
            uva = mesh.add_uv(0.5 + 0.5 * math.cos(th0), 0.5 + 0.5 * math.sin(th0))
            uvb = mesh.add_uv(0.5 + 0.5 * math.cos(th1), 0.5 + 0.5 * math.sin(th1))
            mesh.add_tri(v_c, va, vb, uv_c, uva, uvb, n_up, n_up, n_up)

    # 3 Tiers
    add_octagonal_tier(0.125, 0.25, 4.2)
    add_octagonal_tier(0.350, 0.20, 3.3)
    add_octagonal_tier(0.525, 0.15, 2.4)

    # Central Carved Pedestal Block
    mesh.add_box(0.0, 0.85, 0.0, 2.4, 0.5, 1.5, 1.5, 0.5) # Pedestal base
    mesh.add_box(0.0, 1.25, 0.0, 2.1, 0.4, 1.2, 1.5, 0.5) # Waist
    mesh.add_box(0.0, 1.55, 0.0, 2.6, 0.25, 1.7, 2.0, 0.4) # Sacrificial Table Slab

    # 4 Corner Acroteria Horns (Sacred Temple Finials)
    mesh.add_box(-1.15, 1.80, -0.70, 0.22, 0.35, 0.22)
    mesh.add_box( 1.15, 1.80, -0.70, 0.22, 0.35, 0.22)
    mesh.add_box(-1.15, 1.80,  0.70, 0.22, 0.35, 0.22)
    mesh.add_box( 1.15, 1.80,  0.70, 0.22, 0.35, 0.22)

    mesh.write_file(filepath)

# -----------------------------------------------------------------------------
# 5. CLASSICAL STATUE PLINTH
# -----------------------------------------------------------------------------
def build_statue_pedestal(filepath):
    mesh = OBJMesh("StatuePedestal")
    mesh.add_box(0, 0.20, 0, 1.6, 0.40, 1.6, 1.0, 0.5) # Step 1
    mesh.add_box(0, 0.48, 0, 1.35, 0.16, 1.35, 1.0, 0.3) # Step 2
    mesh.add_box(0, 1.20, 0, 1.10, 1.30, 1.10, 1.0, 1.5) # Dado die
    mesh.add_box(0, 1.95, 0, 1.30, 0.20, 1.30, 1.0, 0.3) # Capital cornice
    mesh.add_box(0, 2.10, 0, 1.45, 0.12, 1.45, 1.0, 0.2) # Top slab
    mesh.write_file(filepath)

# -----------------------------------------------------------------------------
# 6. RUINED ANCIENT MASONRY WALL
# -----------------------------------------------------------------------------
def build_ruined_wall(filepath):
    mesh = OBJMesh("RuinedWall")
    # Base footing
    mesh.add_box(0, 0.2, 0, 8.2, 0.4, 1.2, 4.0, 0.5)
    # Staggered broken wall segments with jagged fractured crest
    mesh.add_box(-2.8, 1.8, 0, 2.6, 2.8, 0.9, 1.5, 2.0) # High left section (3.2m)
    mesh.add_box( 0.0, 1.2, 0, 3.0, 1.6, 0.88, 1.5, 1.2) # Medium center section (2.0m)
    mesh.add_box( 2.6, 0.75, 0, 2.4, 0.7, 0.86, 1.5, 0.6) # Crumbled low right section (1.1m)

    # Fallen masonry blocks scattered in front
    mesh.add_box(-0.8, 0.25, 1.2, 0.65, 0.45, 0.55, 0.5, 0.5)
    mesh.add_box( 1.4, 0.18, 1.4, 0.55, 0.35, 0.70, 0.5, 0.5)
    mesh.add_box( 2.4, 0.15, 1.1, 0.45, 0.30, 0.45, 0.5, 0.5)

    mesh.write_file(filepath)

if __name__ == "__main__":
    out_dir = os.path.join(os.path.dirname(__file__), "..", "assets", "models")
    os.makedirs(out_dir, exist_ok=True)

    build_greek_column(os.path.join(out_dir, "greek_pillar.obj"))
    build_broken_column(os.path.join(out_dir, "broken_pillar.obj"))
    build_roman_archway(os.path.join(out_dir, "roman_archway.obj"))
    build_temple_altar(os.path.join(out_dir, "temple_altar.obj"))
    build_statue_pedestal(os.path.join(out_dir, "statue_pedestal.obj"))
    build_ruined_wall(os.path.join(out_dir, "ruined_wall.obj"))
    print("[HELA OK] All 6 Sculpted Architectural 3D Assets Generated Successfully!")
