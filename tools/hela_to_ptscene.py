#!/usr/bin/env python3
"""HELA .hela scene -> HelaPathTracer .ptscene exporter (Milestone 1).

Reads the engine's text scene format, loads primitives and CustomModel meshes
(OBJ, glTF 2.0, GLB), bakes world-space transforms, samples the average colour
of glTF textures (geometry/UV texture sampling is not implemented in the path
tracer yet), and writes a .ptscene that HelaPathTracer can render directly.

Usage:
    python tools/hela_to_ptscene.py assets/scenes/blank_playground.hela
    python tools/hela_to_ptscene.py scene.hela --out foo.ptscene --width 1280
    python tools/hela_to_ptscene.py scene.hela --camera 4 2 6  0 1 0  50

Only the Python standard library is required. Pillow is optional: when it is
available, glTF base-colour textures are reduced to an average colour.
"""
from __future__ import annotations

import argparse
import base64
import json
import math
import struct
import sys
import urllib.parse
from pathlib import Path

try:
    from PIL import Image
except Exception:  # Pillow is optional
    Image = None

PI = math.pi


# ---------------------------------------------------------------------------
# Small vector / matrix helpers (row-major 4x4 stored as flat list of 16).
# ---------------------------------------------------------------------------
def identity():
    return [1.0, 0.0, 0.0, 0.0,
            0.0, 1.0, 0.0, 0.0,
            0.0, 0.0, 1.0, 0.0,
            0.0, 0.0, 0.0, 1.0]


def mat_mul(a, b):
    out = [0.0] * 16
    for r in range(4):
        for c in range(4):
            s = 0.0
            for k in range(4):
                s += a[r * 4 + k] * b[k * 4 + c]
            out[r * 4 + c] = s
    return out


def mat_translate(x, y, z):
    m = identity()
    m[3], m[7], m[11] = x, y, z
    return m


def mat_scale(x, y, z):
    m = identity()
    m[0], m[5], m[10] = x, y, z
    return m


def mat_rotate_x(deg):
    t = math.radians(deg)
    c, s = math.cos(t), math.sin(t)
    return [1, 0, 0, 0,
            0, c, -s, 0,
            0, s, c, 0,
            0, 0, 0, 1]


def mat_rotate_y(deg):
    t = math.radians(deg)
    c, s = math.cos(t), math.sin(t)
    return [c, 0, s, 0,
            0, 1, 0, 0,
            -s, 0, c, 0,
            0, 0, 0, 1]


def mat_rotate_z(deg):
    t = math.radians(deg)
    c, s = math.cos(t), math.sin(t)
    return [c, -s, 0, 0,
            s, c, 0, 0,
            0, 0, 1, 0,
            0, 0, 0, 1]


def euler_matrix(x_deg, y_deg, z_deg):
    # HELA/glTF-style entity rotation; Y is the common gameplay yaw.
    return mat_mul(mat_rotate_z(z_deg), mat_mul(mat_rotate_y(y_deg), mat_rotate_x(x_deg)))


def quat_to_matrix(q):
    x, y, z, w = q
    n = x * x + y * y + z * z + w * w
    if n < 1e-12:
        return identity()
    s = 2.0 / n
    xx, yy, zz = x * x * s, y * y * s, z * z * s
    xy, xz, yz = x * y * s, x * z * s, y * z * s
    wx, wy, wz = w * x * s, w * y * s, w * z * s
    return [1 - (yy + zz), xy - wz, xz + wy, 0,
            xy + wz, 1 - (xx + zz), yz - wx, 0,
            xz - wy, yz + wx, 1 - (xx + yy), 0,
            0, 0, 0, 1]


def col_major_to_row_major(m):
    return [m[c * 4 + r] for r in range(4) for c in range(4)]


def transform_point(m, p):
    x, y, z = p
    return (m[0] * x + m[1] * y + m[2] * z + m[3],
            m[4] * x + m[5] * y + m[6] * z + m[7],
            m[8] * x + m[9] * y + m[10] * z + m[11])


def transform_dir(m, p):
    x, y, z = p
    return (m[0] * x + m[1] * y + m[2] * z,
            m[4] * x + m[5] * y + m[6] * z,
            m[8] * x + m[9] * y + m[10] * z)


def normalize(v):
    l = math.sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2])
    if l < 1e-12:
        return (0.0, 0.0, 0.0)
    return (v[0] / l, v[1] / l, v[2] / l)


def normal_matrix(m):
    """Inverse-transpose of the upper 3x3, returned as a 4x4 row-major."""
    a, b, c = m[0], m[1], m[2]
    d, e, f = m[4], m[5], m[6]
    g, h, i = m[8], m[9], m[10]
    det = a * (e * i - f * h) - b * (d * i - f * g) + c * (d * h - e * g)
    if abs(det) < 1e-20:
        return identity()
    inv = [1.0 / det]
    inv_det = 1.0 / det
    # cofactor matrix / det == inverse; transpose afterwards.
    cof = [e * i - f * h, -(b * i - c * h), b * f - c * e,
           -(d * i - f * g), a * i - c * g, -(a * f - c * d),
           d * h - e * g, -(a * h - b * g), a * e - b * d]
    inv = [cof[0] * inv_det, cof[1] * inv_det, cof[2] * inv_det,
           cof[3] * inv_det, cof[4] * inv_det, cof[5] * inv_det,
           cof[6] * inv_det, cof[7] * inv_det, cof[8] * inv_det]
    # transpose inverse -> rows become columns
    return [inv[0], inv[3], inv[6], 0,
            inv[1], inv[4], inv[7], 0,
            inv[2], inv[5], inv[8], 0,
            0, 0, 0, 1]


# ---------------------------------------------------------------------------
# .hela parsing
# ---------------------------------------------------------------------------
_HEADER_KEYS = {
    "TIME_OF_DAY", "SUN_INTENSITY", "SUN_AZIMUTH", "HDRI_PATH", "HDRI_INTENSITY",
    "HDRI_ROTATION", "FOG_DENSITY", "FOG_COLOR", "NUM_ENTITIES",
}
_ENTITY_KEYS = {
    "ENTITY_ID", "TAG", "ACTIVE", "IS_PLAYER", "TRANSFORM_POS", "TRANSFORM_ROT",
    "TRANSFORM_SCALE", "HAS_MESH", "MESH_SHAPE", "MESH_MODEL_PATH", "MESH_METALLIC",
    "MESH_ROUGHNESS", "MESH_EMISSIVE", "MESH_BASE_COLOR", "MESH_MAT_ASSET",
    "HAS_LIGHT", "LIGHT_COLOR", "LIGHT_INTENSITY", "LIGHT_RADIUS", "LIGHT_SPOT",
    "LIGHT_INNER_CONE", "LIGHT_OUTER_CONE", "LIGHT_FLICKERS", "HAS_CAMERA",
}


def parse_hela(path: Path):
    header = {}
    entities = []
    cur = None
    with path.open("r", encoding="utf-8", errors="replace") as f:
        for raw in f:
            line = raw.strip()
            if not line or line.startswith("#"):
                continue
            if line == "ENTITY_START":
                cur = {}
                continue
            if line == "ENTITY_END":
                if cur is not None:
                    entities.append(cur)
                cur = None
                continue
            parts = line.split(None, 1)
            key = parts[0]
            val = parts[1] if len(parts) > 1 else ""
            if cur is not None:
                if key in _ENTITY_KEYS:
                    cur[key] = val
            elif key in _HEADER_KEYS:
                header[key] = val
    return header, entities


def floats(s, n, default):
    if not s:
        return tuple(default)
    try:
        vals = [float(x) for x in s.split()]
        if len(vals) < n:
            return tuple(default)
        return tuple(vals[:n])
    except ValueError:
        return tuple(default)


def one_float(d, key, default):
    try:
        return float(d.get(key, default))
    except (TypeError, ValueError):
        return default


def entity_matrix(ent):
    pos = floats(ent.get("TRANSFORM_POS"), 3, (0, 0, 0))
    rot = floats(ent.get("TRANSFORM_ROT"), 3, (0, 0, 0))
    scl = floats(ent.get("TRANSFORM_SCALE"), 3, (1, 1, 1))
    return mat_mul(mat_translate(*pos), mat_mul(euler_matrix(*rot), mat_scale(*scl)))


# ---------------------------------------------------------------------------
# glTF 2.0 / GLB loader (minimal, static, no Draco).
# ---------------------------------------------------------------------------
_COMPONENT = {
    5120: ("b", 1), 5121: ("B", 1), 5122: ("h", 2),
    5123: ("H", 2), 5125: ("I", 4), 5126: ("f", 4),
}
_TYPE_COUNT = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}


def load_gltf_file(path: Path):
    data = path.read_bytes()
    if data[:4] == b"glTF":
        magic, version, length = struct.unpack_from("<III", data, 0)
        off = 12
        doc = None
        bin_chunk = None
        while off + 8 <= min(length, len(data)):
            clen, ctype = struct.unpack_from("<II", data, off)
            body = data[off + 8: off + 8 + clen]
            if ctype == 0x4E4F534A:
                doc = json.loads(body.decode("utf-8"))
            elif ctype == 0x004E4942:
                bin_chunk = body
            off += 8 + clen
        if doc is None:
            raise ValueError("GLB without JSON chunk")
        return doc, bin_chunk
    return json.loads(data.decode("utf-8")), None


class Gltf:
    def __init__(self, base_dir: Path, doc, glb_bin=None):
        self.base = base_dir
        self.doc = doc
        self.glb_bin = glb_bin
        self._buffers = {}
        self._texture_cache = {}
        self.warnings = 0

    def _load_uri(self, uri: str):
        if uri.startswith("data:"):
            comma = uri.find(",")
            return base64.b64decode(uri[comma + 1:])
        p = (self.base / urllib.parse.unquote(uri)).resolve()
        return p.read_bytes()

    def buffer(self, idx):
        if idx in self._buffers:
            return self._buffers[idx]
        b = self.doc["buffers"][idx]
        uri = b.get("uri")
        if uri is None:
            data = self.glb_bin or b""
        else:
            data = self._load_uri(uri)
        self._buffers[idx] = data
        return data

    def accessor(self, idx):
        acc = self.doc["accessors"][idx]
        if "bufferView" not in acc:
            return []
        bv = self.doc["bufferViews"][acc["bufferView"]]
        buf = self.buffer(bv["buffer"])
        fmt, size = _COMPONENT[acc["componentType"]]
        ncomp = _TYPE_COUNT[acc["type"]]
        count = acc["count"]
        stride = bv.get("byteStride") or (size * ncomp)
        base = bv.get("byteOffset", 0) + acc.get("byteOffset", 0)
        if count == 0:
            return []
        unpack = struct.Struct("<" + fmt * ncomp).unpack_from
        out = []
        for i in range(count):
            out.append(unpack(buf, base + i * stride))
        return out

    # -- textures ---------------------------------------------------------
    def _image_bytes(self, image_idx):
        img = self.doc["images"][image_idx]
        if "bufferView" in img:
            bv = self.doc["bufferViews"][img["bufferView"]]
            buf = self.buffer(bv["buffer"])
            start = bv.get("byteOffset", 0)
            return buf[start:start + bv["byteLength"]]
        uri = img.get("uri")
        if not uri:
            return None
        return self._load_uri(uri)

    def texture_average(self, tex_index, srgb=False):
        """Returns average (r,g,b) in 0..1. srgb=True converts to linear."""
        key = (tex_index, srgb)
        if key in self._texture_cache:
            return self._texture_cache[key]
        result = (1.0, 1.0, 1.0)
        if Image is None:
            self.warnings += 1
            return result
        try:
            tex = self.doc["textures"][tex_index]
            src = tex.get("source")
            if src is None:
                ext = tex.get("extensions", {})
                for v in ext.values():
                    if isinstance(v, dict) and "source" in v:
                        src = v["source"]
                        break
            if src is None:
                return result
            raw = self._image_bytes(src)
            im = Image.open(__import__("io").BytesIO(raw)).convert("RGB")
            im.thumbnail((32, 32))
            px = list(im.getdata())
            if not px:
                return result
            inv = 1.0 / (255.0 * len(px))
            r = sum(p[0] for p in px) * inv
            g = sum(p[1] for p in px) * inv
            b = sum(p[2] for p in px) * inv
            if srgb:
                def lin(c):
                    return c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4
                r, g, b = lin(r), lin(g), lin(b)
            result = (r, g, b)
        except Exception:
            self.warnings += 1
        self._texture_cache[key] = result
        return result


# ---------------------------------------------------------------------------
# Exporter
# ---------------------------------------------------------------------------
class Exporter:
    def __init__(self, out, assets_root: Path):
        self.out = out
        self.assets_root = assets_root
        self.materials = {}
        self.material_lines = []
        self.material_count = 0
        self.triangles = 0
        self.models_loaded = 0
        self.models_skipped = []
        self.warnings = 0
        self.bounds_min = [1e30, 1e30, 1e30]
        self.bounds_max = [-1e30, -1e30, -1e30]
        self.focus_min = [1e30, 1e30, 1e30]
        self.focus_max = [-1e30, -1e30, -1e30]
        self._gltf_cache = {}

    # -- bounds -----------------------------------------------------------
    def _bounds_add(self, p, focus=False):
        for i in range(3):
            if p[i] < self.bounds_min[i]:
                self.bounds_min[i] = p[i]
            if p[i] > self.bounds_max[i]:
                self.bounds_max[i] = p[i]
            if focus:
                if p[i] < self.focus_min[i]:
                    self.focus_min[i] = p[i]
                if p[i] > self.focus_max[i]:
                    self.focus_max[i] = p[i]

    # -- materials --------------------------------------------------------
    def material(self, color, roughness, metallic, emission=(0.0, 0.0, 0.0), label=""):
        key = (round(color[0], 3), round(color[1], 3), round(color[2], 3),
               round(roughness, 3), round(metallic, 3),
               round(emission[0], 3), round(emission[1], 3), round(emission[2], 3))
        if key in self.materials:
            return self.materials[key]
        idx = self.material_count
        self.material_count += 1
        self.materials[key] = idx
        line = f"material {color[0]:.4f} {color[1]:.4f} {color[2]:.4f} " \
               f"{roughness:.4f} {metallic:.4f} " \
               f"{emission[0]:.4f} {emission[1]:.4f} {emission[2]:.4f}"
        if label:
            line += f"   # {label}"
        self.material_lines.append(line)
        return idx

    # -- triangles --------------------------------------------------------
    def tri(self, a, b, c, na, nb, nc, mat, focus=False):
        self._bounds_add(a, focus)
        self._bounds_add(b, focus)
        self._bounds_add(c, focus)
        self.out.write(
            f"tri {a[0]:.5f} {a[1]:.5f} {a[2]:.5f} "
            f"{b[0]:.5f} {b[1]:.5f} {b[2]:.5f} "
            f"{c[0]:.5f} {c[1]:.5f} {c[2]:.5f} "
            f"{na[0]:.5f} {na[1]:.5f} {na[2]:.5f} "
            f"{nb[0]:.5f} {nb[1]:.5f} {nb[2]:.5f} "
            f"{nc[0]:.5f} {nc[1]:.5f} {nc[2]:.5f} {mat}\n")
        self.triangles += 1

    def flat_tri(self, a, b, c, mat, focus=False):
        n = normalize(cross(sub(b, a), sub(c, a)))
        if n == (0.0, 0.0, 0.0):
            return
        self.tri(a, b, c, n, n, n, mat, focus)

    def quad(self, a, b, c, d, mat, focus=False):
        self.flat_tri(a, b, c, mat, focus)
        self.flat_tri(a, c, d, mat, focus)

    def emit_box(self, world, mat, focus=False):
        p = [(-0.5, -0.5, -0.5), (0.5, -0.5, -0.5), (0.5, 0.5, -0.5), (-0.5, 0.5, -0.5),
             (-0.5, -0.5, 0.5), (0.5, -0.5, 0.5), (0.5, 0.5, 0.5), (-0.5, 0.5, 0.5)]
        w = [transform_point(world, v) for v in p]
        faces = [(0, 1, 2, 3), (4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5),
                 (2, 3, 7, 6), (3, 0, 4, 7)]
        for a, b, c, d in faces:
            self.quad(w[a], w[b], w[c], w[d], mat, focus)

    def emit_sphere(self, world, mat, focus=False, seg=32, rings=16):
        nmat = normal_matrix(world)
        verts = [[None] * (seg + 1) for _ in range(rings + 1)]
        norms = [[None] * (seg + 1) for _ in range(rings + 1)]
        for r in range(rings + 1):
            phi = PI * r / rings
            for s in range(seg + 1):
                theta = 2.0 * PI * s / seg
                lx = 0.5 * math.sin(phi) * math.cos(theta)
                ly = 0.5 * math.cos(phi)
                lz = 0.5 * math.sin(phi) * math.sin(theta)
                verts[r][s] = transform_point(world, (lx, ly, lz))
                n = normalize(transform_dir(nmat, (math.sin(phi) * math.cos(theta),
                                                   math.cos(phi),
                                                   math.sin(phi) * math.sin(theta))))
                norms[r][s] = n
        for r in range(rings):
            for s in range(seg):
                a, b = verts[r][s], verts[r + 1][s]
                c, d = verts[r + 1][s + 1], verts[r][s + 1]
                na, nb, nc, nd = norms[r][s], norms[r + 1][s], norms[r + 1][s + 1], norms[r][s + 1]
                self.tri(a, b, c, na, nb, nc, mat, focus)
                self.tri(a, c, d, na, nc, nd, mat, focus)

    def emit_cylinder(self, world, mat, focus=False, seg=32, caps=True):
        nmat = normal_matrix(world)
        angles = [2.0 * PI * i / seg for i in range(seg + 1)]
        ring = [(0.5 * math.cos(a), 0.5 * math.sin(a)) for a in angles]
        top = [transform_point(world, (x, 0.5, y)) for x, y in ring]
        bot = [transform_point(world, (x, -0.5, y)) for x, y in ring]
        ntop = [normalize(transform_dir(nmat, (x, 0.0, y))) for x, y in ring]
        for i in range(seg):
            self.tri(bot[i], bot[i + 1], top[i + 1], ntop[i], ntop[i + 1], ntop[i + 1], mat, focus)
            self.tri(bot[i], top[i + 1], top[i], ntop[i], ntop[i + 1], ntop[i], mat, focus)
        if caps:
            tcenter = transform_point(world, (0, 0.5, 0))
            bcenter = transform_point(world, (0, -0.5, 0))
            ntop_cap = normalize(transform_dir(nmat, (0, 1, 0)))
            nbot_cap = normalize(transform_dir(nmat, (0, -1, 0)))
            for i in range(seg):
                self.tri(tcenter, top[i], top[i + 1], ntop_cap, ntop_cap, ntop_cap, mat, focus)
                self.tri(bcenter, bot[i + 1], bot[i], nbot_cap, nbot_cap, nbot_cap, mat, focus)

    # -- OBJ --------------------------------------------------------------
    def emit_obj(self, world, path: Path, mat, focus=False):
        verts, norms = [], []
        faces = []
        try:
            with path.open("r", encoding="utf-8", errors="replace") as f:
                for line in f:
                    if line.startswith("v "):
                        parts = line.split()
                        verts.append((float(parts[1]), float(parts[2]), float(parts[3])))
                    elif line.startswith("vn "):
                        parts = line.split()
                        norms.append((float(parts[1]), float(parts[2]), float(parts[3])))
                    elif line.startswith("f "):
                        parts = line.split()[1:]
                        face = []
                        for p in parts:
                            toks = p.split("/")
                            vi = int(toks[0])
                            vi = vi - 1 if vi > 0 else len(verts) + vi
                            ni = None
                            if len(toks) > 2 and toks[2]:
                                ni = int(toks[2])
                                ni = ni - 1 if ni > 0 else len(norms) + ni
                            face.append((vi, ni))
                        if len(face) >= 3:
                            faces.append(face)
        except Exception as e:
            self.models_skipped.append((str(path), f"OBJ read error: {e}"))
            return
        nmat = normal_matrix(world)
        wv = [transform_point(world, v) for v in verts]
        wn = [normalize(transform_dir(nmat, n)) for n in norms]
        for face in faces:
            for k in range(1, len(face) - 1):
                ia, ib, ic = face[0], face[k], face[k + 1]
                a, b, c = wv[ia[0]], wv[ib[0]], wv[ic[0]]
                if ia[1] is not None and ib[1] is not None and ic[1] is not None:
                    self.tri(a, b, c, wn[ia[1]], wn[ib[1]], wn[ic[1]], mat, focus)
                else:
                    self.flat_tri(a, b, c, mat, focus)
        self.models_loaded += 1

    # -- glTF -------------------------------------------------------------
    def emit_gltf(self, world, path: Path, focus=False):
        try:
            key = str(path.resolve())
            if key not in self._gltf_cache:
                doc, glb_bin = load_gltf_file(path)
                self._gltf_cache[key] = Gltf(path.parent, doc, glb_bin)
            g = self._gltf_cache[key]
            doc = g.doc
            nodes = doc.get("nodes", [])
            scenes = doc.get("scenes", [])
            if scenes:
                scene_idx = doc.get("scene", 0)
                roots = scenes[scene_idx].get("nodes", [])
            else:
                children = set()
                for nd in nodes:
                    children.update(nd.get("children", []))
                roots = [i for i in range(len(nodes)) if i not in children]

            def node_world(nd, parent):
                local = identity()
                if "matrix" in nd:
                    local = col_major_to_row_major(nd["matrix"])
                else:
                    t = nd.get("translation", [0, 0, 0])
                    r = nd.get("rotation", [0, 0, 0, 1])
                    s = nd.get("scale", [1, 1, 1])
                    local = mat_mul(mat_translate(*t), mat_mul(quat_to_matrix(r), mat_scale(*s)))
                return mat_mul(parent, local)

            def emit_node(nd_idx, parent_world):
                nd = nodes[nd_idx]
                nw = node_world(nd, parent_world)
                if "mesh" in nd:
                    self.emit_gltf_mesh(g, nd["mesh"], nw, focus)
                for ch in nd.get("children", []):
                    emit_node(ch, nw)

            emit_node_world = mat_mul(world, identity())
            for root_idx in roots:
                emit_node(root_idx, emit_node_world)
            self.models_loaded += 1
        except Exception as e:
            self.models_skipped.append((str(path), f"glTF error: {e}"))

    def emit_gltf_mesh(self, g: Gltf, mesh_idx, world, focus=False):
        mesh = g.doc["meshes"][mesh_idx]
        nmat = normal_matrix(world)
        for prim in mesh.get("primitives", []):
            attrs = prim.get("attributes", {})
            if "POSITION" not in attrs:
                # Draco/compressed primitive - no plain accessor.
                if prim.get("mode", 4) == 4:
                    self.models_skipped.append(("gltf", f"primitive without POSITION in mesh {mesh_idx}"))
                continue
            if prim.get("mode", 4) != 4:
                continue  # only triangle lists
            positions = g.accessor(attrs["POSITION"])
            normals = g.accessor(attrs["NORMAL"]) if "NORMAL" in attrs else None
            if "indices" in prim:
                indices = [i[0] for i in g.accessor(prim["indices"])]
            else:
                indices = list(range(len(positions)))
            mat_idx = self.gltf_material(g, prim.get("material", -1))
            wp = [transform_point(world, p) for p in positions]
            if normals is not None:
                wn = [normalize(transform_dir(nmat, n)) for n in normals]
            else:
                wn = None
            for k in range(0, len(indices) - 2, 3):
                i0, i1, i2 = indices[k], indices[k + 1], indices[k + 2]
                if i0 >= len(wp) or i1 >= len(wp) or i2 >= len(wp):
                    continue
                a, b, c = wp[i0], wp[i1], wp[i2]
                if wn is not None and i0 < len(wn) and i1 < len(wn) and i2 < len(wn):
                    self.tri(a, b, c, wn[i0], wn[i1], wn[i2], mat_idx, focus)
                else:
                    self.flat_tri(a, b, c, mat_idx, focus)

    def gltf_material(self, g: Gltf, mat_idx):
        if mat_idx < 0 or mat_idx >= len(g.doc.get("materials", [])):
            return self.material((0.8, 0.8, 0.8), 0.7, 0.0, label="gltf-default")
        m = g.doc["materials"][mat_idx]
        pbr = m.get("pbrMetallicRoughness", {})
        color = list(pbr.get("baseColorFactor", [1, 1, 1, 1])[:3])
        if "baseColorTexture" in pbr:
            avg = g.texture_average(pbr["baseColorTexture"]["index"], srgb=True)
            color = [color[i] * avg[i] for i in range(3)]
        rough = float(pbr.get("roughnessFactor", 1.0))
        metal = float(pbr.get("metallicFactor", 1.0))
        if "metallicRoughnessTexture" in pbr:
            mr = g.texture_average(pbr["metallicRoughnessTexture"]["index"], srgb=False)
            rough *= mr[1]
            metal *= mr[2]
        em = list(m.get("emissiveFactor", [0, 0, 0]))
        strength = float(m.get("extensions", {}).get("KHR_materials_emissive_strength", {}).get("emissiveStrength", 1.0))
        em = [e * strength for e in em]
        label = m.get("name", f"material_{mat_idx}")
        return self.material(tuple(color), max(rough, 0.02), min(max(metal, 0.0), 1.0), emission=tuple(em), label=label)

    # -- HELA material assets ---------------------------------------------
    def hela_material(self, ent, assets_root: Path):
        color = floats(ent.get("MESH_BASE_COLOR"), 3, (0.8, 0.8, 0.8))
        metal = one_float(ent, "MESH_METALLIC", 0.0)
        rough = one_float(ent, "MESH_ROUGHNESS", 0.7)
        emission = (0.0, 0.0, 0.0)
        emissive_color = (0.0, 0.0, 0.0)
        emissive_scalar = one_float(ent, "MESH_EMISSIVE", 0.0)
        mat_asset = ent.get("MESH_MAT_ASSET", "none")
        if mat_asset and mat_asset.lower() != "none":
            p = (assets_root / mat_asset).resolve() if not Path(mat_asset).is_absolute() else Path(mat_asset)
            if p.exists():
                try:
                    for line in p.read_text(encoding="utf-8", errors="replace").splitlines():
                        line = line.strip()
                        if not line.startswith(("BASE_COLOR", "METALLIC", "ROUGHNESS",
                                                "EMISSIVE ", "EMISSIVE_COLOR", "NAME")):
                            continue
                        parts = line.split()
                        k = parts[0]
                        if k == "BASE_COLOR":
                            color = tuple(float(x) for x in parts[1:4])
                        elif k == "METALLIC":
                            metal = float(parts[1])
                        elif k == "ROUGHNESS":
                            rough = float(parts[1])
                        elif k == "EMISSIVE":
                            emissive_scalar = float(parts[1])
                        elif k == "EMISSIVE_COLOR":
                            emissive_color = tuple(float(x) for x in parts[1:4])
                except Exception:
                    self.warnings += 1
        if emissive_scalar > 0.0:
            base = emissive_color if emissive_color != (0.0, 0.0, 0.0) else tuple(color)
            emission = tuple(e * emissive_scalar for e in base)
        return self.material(color, max(rough, 0.02), min(max(metal, 0.0), 1.0),
                             emission=emission, label=ent.get("TAG", "hela"))

    # -- entities ---------------------------------------------------------
    def entity(self, ent, assets_root: Path):
        if ent.get("ACTIVE", "1") == "0":
            return
        if ent.get("HAS_MESH", "0") != "1":
            return
        shape = ent.get("MESH_SHAPE", "0")
        if shape == "0":
            return
        world = entity_matrix(ent)
        scl = floats(ent.get("TRANSFORM_SCALE"), 3, (1, 1, 1))
        # Huge entities (ground planes, skydomes) are excluded from auto-framing
        # bounds but still rendered.
        focus = shape == "4" or max(abs(s) for s in scl) <= 40.0
        mat = self.hela_material(ent, assets_root)
        if shape == "1":
            self.emit_box(world, mat, focus)
        elif shape == "2":
            self.emit_cylinder(world, mat, focus)
        elif shape == "3":
            self.emit_sphere(world, mat, focus)
        elif shape == "4":
            mp = ent.get("MESH_MODEL_PATH", "none")
            if not mp or mp.lower() == "none":
                return
            path = Path(mp)
            if not path.is_absolute():
                path = (assets_root / mp).resolve()
            if path.exists():
                ext = path.suffix.lower()
                if ext == ".obj":
                    self.emit_obj(world, path, mat, focus)
                elif ext in (".gltf", ".glb"):
                    self.emit_gltf(world, path, focus)
                else:
                    self.models_skipped.append((str(path), f"unsupported model format {ext}"))
            else:
                self.models_skipped.append((str(path), "file not found"))

    def emit_light(self, ent):
        if ent.get("HAS_LIGHT", "0") != "1":
            return None
        if ent.get("LIGHT_SPOT", "0") == "1":
            pass  # treated as a point light (spot cone ignored for now)
        pos = floats(ent.get("TRANSFORM_POS"), 3, (0, 0, 0))
        color = floats(ent.get("LIGHT_COLOR"), 3, (1, 1, 1))
        intensity = one_float(ent, "LIGHT_INTENSITY", 1.0)
        return pos, color, intensity


def cross(a, b):
    return (a[1] * b[2] - a[2] * b[1],
            a[2] * b[0] - a[0] * b[2],
            a[0] * b[1] - a[1] * b[0])


def sub(a, b):
    return (a[0] - b[0], a[1] - b[1], a[2] - b[2])


def sun_atmosphere(header):
    tod = float(header.get("TIME_OF_DAY", "17.2"))
    sun_mult = float(header.get("SUN_INTENSITY", "1.0"))
    az_deg = float(header.get("SUN_AZIMUTH", "0.0"))
    ang = ((tod - 6.0) / 24.0) * 2.0 * PI
    x, y, z = math.cos(ang), math.sin(ang), 0.35
    length = math.sqrt(x * x + y * y + z * z)
    d = (x / length, y / length, z / length)
    az = math.radians(az_deg)
    c, s = math.cos(az), math.sin(az)
    d = (d[0] * c - d[2] * s, d[1], d[0] * s + d[2] * c)
    if d[1] >= 0.05:
        elev = min(max(d[1], 0.05), 1.0)
        warm = (1.0 - elev) ** 1.75
        color = (1.0, 0.94 - warm * 0.36, 0.85 - warm * 0.56)
        intensity = (2.15 + elev * 1.40) * sun_mult
        zenith = (0.08 * (1 - warm * 0.45) + 0.18 * warm * 0.45,
                  0.25 * (1 - warm * 0.45) + 0.12 * warm * 0.45,
                  0.62 * (1 - warm * 0.45) + 0.28 * warm * 0.45)
        horizon = (0.45 * (1 - warm * 0.65) + 0.95 * warm * 0.65,
                   0.68 * (1 - warm * 0.65) + 0.48 * warm * 0.65,
                   0.92 * (1 - warm * 0.65) + 0.22 * warm * 0.65)
    elif d[1] > -0.15:
        d = normalize((d[0], 0.14, d[2]))
        color = (0.98, 0.48, 0.24)
        intensity = 1.25 * sun_mult
        zenith = (0.06, 0.09, 0.24)
        horizon = (0.68, 0.34, 0.24)
    else:
        d = normalize((-0.35, 0.58, -0.45))
        color = (0.55, 0.68, 0.96)
        intensity = 0.72 * sun_mult
        zenith = (0.015, 0.025, 0.07)
        horizon = (0.06, 0.10, 0.20)
    return d, color, intensity, zenith, horizon


def player_camera(entities):
    for e in entities:
        if e.get("IS_PLAYER", "0") != "1":
            continue
        pos = floats(e.get("TRANSFORM_POS"), 3, (0, 0, 0))
        rot = floats(e.get("TRANSFORM_ROT"), 3, (0, 0, 0))
        yaw, pitch = math.radians(rot[0]), math.radians(rot[1])
        eye = (pos[0], pos[1] + 1.65, pos[2])
        fwd = (math.sin(yaw) * math.cos(pitch), math.sin(pitch), math.cos(yaw) * math.cos(pitch))
        target = (eye[0] + fwd[0] * 5.0, eye[1] + fwd[1] * 5.0, eye[2] + fwd[2] * 5.0)
        return eye, target
    return None


def focus_bounds(ex: Exporter):
    if ex.focus_min[0] < ex.focus_max[0] and ex.focus_max[0] - ex.focus_min[0] < 1e5:
        # Focus on models, but ignore absurdly large model bounds caused by a 1m
        # object scaled 1000x or a world-space sky dome.
        ext = [ex.focus_max[i] - ex.focus_min[i] for i in range(3)]
        if max(ext) < 500.0:
            return list(ex.focus_min), list(ex.focus_max)
    return list(ex.bounds_min), list(ex.bounds_max)


def make_camera(ex: Exporter, header, entities, mode, explicit=None, fov=50.0):
    if explicit:
        return explicit
    if mode == "player":
        pc = player_camera(entities)
        if pc:
            (eye, target) = pc
            return (*eye, *target, fov)
    mn, mx = focus_bounds(ex)
    if mn[0] > mx[0] or mx[0] - mn[0] > 1e9:
        center = (0.0, 1.0, 0.0)
        radius = 5.0
    else:
        center = tuple((mn[i] + mx[i]) * 0.5 for i in range(3))
        radius = math.sqrt(sum(((mx[i] - mn[i]) * 0.5) ** 2 for i in range(3)))
        radius = max(radius, 1.0)
    direction = normalize((0.85, 0.42, 1.15))
    half_fov = math.radians(fov) * 0.5
    dist = radius / max(math.tan(half_fov), 1e-4) * 1.05
    target = center
    eye = (center[0] + direction[0] * dist, center[1] + direction[1] * dist,
           center[2] + direction[2] * dist)
    # Stay above the ground if possible.
    eye = (eye[0], max(eye[1], 0.35), eye[2])
    return (*eye, *target, fov)


def main(argv=None):
    ap = argparse.ArgumentParser(description="Convert a HELA .hela scene to a path-tracer .ptscene")
    ap.add_argument("scene", help="input .hela file")
    ap.add_argument("--out", help="output .ptscene (default assets/pathtracer/<scene>.ptscene)")
    ap.add_argument("--assets-root", default=None,
                    help="root for relative asset paths (default: auto-detect repo root)")
    ap.add_argument("--width", type=int, default=960)
    ap.add_argument("--height", type=int, default=540)
    ap.add_argument("--samples", type=int, default=64)
    ap.add_argument("--bounces", type=int, default=5)
    ap.add_argument("--exposure", type=float, default=1.0)
    ap.add_argument("--camera", nargs=7, type=float, metavar=("PX", "PY", "PZ", "TX", "TY", "TZ", "FOV"),
                    help="explicit camera (overrides --camera-mode)")
    ap.add_argument("--camera-mode", choices=["auto", "player"], default="auto")
    ap.add_argument("--player-camera", action="store_true", help="alias for --camera-mode player")
    ap.add_argument("--volume", type=float, default=1.0, help="scale point-light intensity")
    args = ap.parse_args(argv)

    scene_path = Path(args.scene).resolve()
    if not scene_path.exists():
        print(f"Scene not found: {scene_path}", file=sys.stderr)
        return 1
    if args.assets_root:
        assets_root = Path(args.assets_root).resolve()
    else:
        # tools/ lives under the repo root; assets paths in .hela are repo-relative.
        assets_root = scene_path.parent
        while assets_root.parent != assets_root and not (assets_root / "assets").is_dir():
            assets_root = assets_root.parent
        if (assets_root / "assets").is_dir():
            # Scene asset paths are repo-relative (e.g. "assets/models/x.obj").
            pass
        else:
            assets_root = Path.cwd()
    if args.player_camera:
        args.camera_mode = "player"

    out_path = Path(args.out) if args.out else (
        Path.cwd() / "assets" / "pathtracer" / (scene_path.stem + ".ptscene"))
    out_path.parent.mkdir(parents=True, exist_ok=True)

    header, entities = parse_hela(scene_path)
    sun_dir, sun_color, sun_intensity, zenith, horizon = sun_atmosphere(header)
    print(f"Scene: {scene_path}")
    print(f"  entities: {len(entities)}, time_of_day: {header.get('TIME_OF_DAY', '?')}, "
          f"sun: {header.get('SUN_INTENSITY', '?')}")

    with out_path.open("w", encoding="utf-8") as out:
        out.write(f"# Converted from {scene_path.name} by tools/hela_to_ptscene.py\n")
        out.write(f"width {args.width}\nheight {args.height}\n")
        out.write(f"samples {args.samples}\nbounces {args.bounces}\n")
        out.write(f"exposure {args.exposure}\n")
        out.write("sun {:.5f} {:.5f} {:.5f} {:.5f} {:.5f} {:.5f} {:.5f}\n".format(
            sun_dir[0], sun_dir[1], sun_dir[2], sun_color[0], sun_color[1], sun_color[2], sun_intensity))
        out.write("skyTop {:.5f} {:.5f} {:.5f}\n".format(*zenith))
        out.write("skyHorizon {:.5f} {:.5f} {:.5f}\n".format(*horizon))

        # Material lines are emitted on demand before the triangles that use them;
        # because we stream, queued material lines must precede all geometry. So we
        # first build geometry to a temporary in-memory buffer, then write materials.
        tmp_path = out_path.with_suffix(out_path.suffix + ".geom.tmp")
        with tmp_path.open("w", encoding="utf-8") as geom:
            real_out = out
            out = geom
            ex = Exporter(geom, assets_root)
            for ent in entities:
                ex.entity(ent, assets_root)
            out = real_out

        for line in ex.material_lines:
            out.write(line + "\n")

        lights = []
        for ent in entities:
            l = ex.emit_light(ent)
            if l:
                lights.append(l)
                out.write("point {:.5f} {:.5f} {:.5f} {:.5f} {:.5f} {:.5f} {:.6f}\n".format(
                    l[0][0], l[0][1], l[0][2], l[1][0], l[1][1], l[1][2],
                    l[2] * args.volume))

        with tmp_path.open("r", encoding="utf-8") as geom:
            for chunk in iter(lambda: geom.read(1 << 20), ""):
                out.write(chunk)
        tmp_path.unlink(missing_ok=True)

        cam = make_camera(ex, header, entities, args.camera_mode, args.camera)
        out.write("camera {:.5f} {:.5f} {:.5f} {:.5f} {:.5f} {:.5f} {:.2f}\n".format(*cam))

    print(f"  geometry: {ex.triangles:,} triangles, {ex.material_count} materials")
    print(f"  models: {ex.models_loaded} loaded, {len(ex.models_skipped)} skipped")
    for path, why in ex.models_skipped[:12]:
        print(f"    skip {path}: {why}")
    if len(ex.models_skipped) > 12:
        print(f"    ... and {len(ex.models_skipped) - 12} more")
    print(f"  lights: {len(lights)} point, sun intensity {sun_intensity:.2f}")
    print(f"  camera: {cam[0]:.2f} {cam[1]:.2f} {cam[2]:.2f} -> "
          f"{cam[3]:.2f} {cam[4]:.2f} {cam[5]:.2f} (fov {cam[6]:.1f})")
    print(f"Wrote {out_path}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
