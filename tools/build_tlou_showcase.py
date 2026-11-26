#!/usr/bin/env python3
"""Deterministic generator for the HELA Engine TLOU-inspired visual capability showcase (Pass 2 Polished):
  - assets/scenes/tlou_showcase.hela
  - assets/scenes/tlou_showcase.hela.paint
  - assets/scenes/tlou_showcase.hela.foliage
  - assets/scenes/tlou_showcase_viewpoints.json
"""

from __future__ import annotations

import json
import math
import random
import struct
from pathlib import Path
from typing import Any

import numpy as np

REPO_ROOT = Path(__file__).resolve().parents[1]
SCENES_DIR = REPO_ROOT / "assets" / "scenes"
BOUNDS_PATH = REPO_ROOT / "tools" / "model_bounds.json"

SCENE_PATH = SCENES_DIR / "tlou_showcase.hela"
PAINT_PATH = SCENES_DIR / "tlou_showcase.hela.paint"
FOLIAGE_PATH = SCENES_DIR / "tlou_showcase.hela.foliage"
VIEWPOINTS_PATH = SCENES_DIR / "tlou_showcase_viewpoints.json"

TERRAIN_RES = 192
TERRAIN_SIZE = 180.0
TERRAIN_HEIGHTSCALE = 24.0
WATER_Y = -0.04


def smoothstep(edge0: float, edge1: float, x: float) -> float:
    t = max(0.0, min(1.0, (x - edge0) / max(edge1 - edge0, 1e-6)))
    return t * t * (3.0 - 2.0 * t)


def hash2d(ix: int, iz: int, seed: int = 42) -> float:
    n = (ix * 374761393 + iz * 668265263 + seed * 1442695041) & 0xFFFFFFFF
    n = ((n ^ (n >> 13)) * 1274126177) & 0xFFFFFFFF
    return ((n ^ (n >> 16)) & 0xFFFFFF) / float(0x1000000)


def vnoise(x: float, z: float, seed: int = 42) -> float:
    ix = math.floor(x)
    iz = math.floor(z)
    fx = x - ix
    fz = z - iz
    fx = fx * fx * (3.0 - 2.0 * fx)
    fz = fz * fz * (3.0 - 2.0 * fz)
    c00 = hash2d(ix, iz, seed)
    c10 = hash2d(ix + 1, iz, seed)
    c01 = hash2d(ix, iz + 1, seed)
    c11 = hash2d(ix + 1, iz + 1, seed)
    return (c00 * (1.0 - fx) + c10 * fx) * (1.0 - fz) + (c01 * (1.0 - fx) + c11 * fx) * fz


def fbm(x: float, z: float, octaves: int = 4, seed: int = 42) -> float:
    total = 0.0
    amp = 0.5
    freq = 1.0
    norm = 0.0
    for i in range(octaves):
        total += amp * vnoise(x * freq, z * freq, seed + i * 19)
        norm += amp
        amp *= 0.5
        freq *= 2.0
    return total / norm


class TerrainBuilder:
    def __init__(self, res: int = TERRAIN_RES, size: float = TERRAIN_SIZE) -> None:
        self.res = res
        self.size = size
        self.heights = np.zeros((res, res), dtype=np.float32)
        self.weights = np.zeros((res, res, 4), dtype=np.float32)
        self.coverage = np.zeros((res, res), dtype=np.float32)
        self._build()

    def _build(self) -> None:
        half = self.size * 0.5
        for iz in range(self.res):
            wz = -half + (iz / (self.res - 1)) * self.size
            for ix in range(self.res):
                wx = -half + (ix / (self.res - 1)) * self.size

                n_macro = fbm(wx * 0.025 + 4.1, wz * 0.025 - 2.3, octaves=4, seed=71)
                n_med = fbm(wx * 0.075 - 1.7, wz * 0.075 + 6.4, octaves=3, seed=113)
                n_micro = fbm(wx * 0.22 + 9.2, wz * 0.22 + 3.1, octaves=2, seed=197)

                # Main north-south avenue corridor
                dx_road = max(0.0, abs(wx) - 8.2)
                dz_road = max(0.0, wz - 32.0, -36.0 - wz)
                d_avenue = math.hypot(dx_road, dz_road)

                # East checkpoint flat pad
                dx_cp = max(0.0, 7.0 - wx, wx - 18.5)
                dz_cp = max(0.0, -9.0 - wz, wz - 7.0)
                d_cp = math.hypot(dx_cp, dz_cp)

                # West urban ruin shelf
                dx_wr = max(0.0, -17.5 - wx, wx - (-7.5))
                dz_wr = max(0.0, -19.0 - wz, wz - 16.0)
                d_wr = math.hypot(dx_wr, dz_wr)

                # East ruin extension
                dx_er = max(0.0, 7.5 - wx, wx - 18.0)
                dz_er = max(0.0, 8.0 - wz, wz - 24.0)
                d_er = math.hypot(dx_er, dz_er)

                # North overgrown courtyard
                dx_cy = max(0.0, abs(wx) - 12.5)
                dz_cy = max(0.0, -34.0 - wz, wz - (-17.0))
                d_cy = math.hypot(dx_cy, dz_cy)

                d_urban = min(d_avenue, d_cp, d_wr, d_er, d_cy)

                # Surrounding forested ridge hills framing the entire 360° horizon
                hill_t = smoothstep(2.0, 32.0, d_urban)
                outer_rim = smoothstep(38.0, 86.0, math.hypot(wx, wz))
                hill_h = (hill_t * (3.2 + 9.5 * n_macro + 2.2 * n_med)
                          + outer_rim * (5.5 + 7.5 * n_macro))

                # Urban ground height: sidewalk at +0.24, asphalt road at +0.06, flooded depression at -0.26..-0.14
                curb_t = smoothstep(4.8, 6.2, abs(wx))
                urban_base = 0.06 + 0.18 * curb_t + (n_micro - 0.5) * 0.05

                # Flooded rainwater basin along central avenue: x in [-5.6, +5.6], z in [-15.5, +12.5]
                flood_x = 1.0 - smoothstep(3.8, 5.8, abs(wx))
                flood_z = smoothstep(-16.5, -12.0, wz) * (1.0 - smoothstep(9.5, 13.8, wz))
                flood_mask = flood_x * flood_z
                puddle_depth = 0.28 + 0.10 * (n_med - 0.5)
                urban_base -= flood_mask * puddle_depth

                # Flatten checkpoint interior pad cleanly at y = 0.24
                cp_flat = 1.0 - smoothstep(0.0, 2.5, d_cp)
                urban_base = urban_base * (1.0 - cp_flat) + 0.24 * cp_flat

                # Gently elevate north overgrown courtyard terrace (+0.32..+1.1m)
                cy_t = (1.0 - smoothstep(0.0, 4.5, d_cy)) * smoothstep(-16.0, -21.0, wz)
                cy_h = 0.30 + 0.55 * n_med + 0.35 * smoothstep(-22.0, -34.0, wz)
                urban_base = urban_base * (1.0 - cy_t) + cy_h * cy_t

                h = urban_base * (1.0 - hill_t * 0.85) + hill_h

                # Smooth dry asphalt launch approach around player spawn (0.2, 18.2) & camera 01 (0.5, 22.0)
                d_spawn = math.hypot(wx - 0.3, wz - 19.5)
                if d_spawn < 5.5:
                    sp_t = 1.0 - smoothstep(2.0, 5.5, d_spawn)
                    h = h * (1.0 - sp_t) + 0.08 * sp_t

                self.heights[iz, ix] = float(h)

                # --- 4-Layer Terrain Splatmap Weights ---
                # L0: worn_asphalt (dominant along entire roadway from z=-16 to z=+30!)
                # L1: brown_mud_leaves_01 (muddy road edges, flood fringes, organic decay)
                # L2: overgrown_concrete_pavers (sidewalks, checkpoint surrounds, ruined courtyard)
                # L3: forest_ground_04 (forested hills & rocky embankments)
                road_w = (1.0 - smoothstep(4.4, 5.6, abs(wx))) * smoothstep(-18.5, -14.5, wz) * (1.0 - smoothstep(28.0, 35.0, wz))
                paver_w = max(
                    (smoothstep(4.5, 5.6, abs(wx)) * (1.0 - smoothstep(8.2, 10.8, abs(wx))))
                    * smoothstep(-18.0, -14.0, wz) * (1.0 - smoothstep(26.0, 32.0, wz)),
                    cp_flat * 0.92,
                    cy_t * 0.82,
                )
                mud_edge = (
                    smoothstep(3.4, 5.1, abs(wx)) * (1.0 - smoothstep(6.2, 9.5, abs(wx))) * (0.35 + 0.55 * n_med)
                    + flood_mask * 0.22 * n_micro
                    + cy_t * 0.45 * n_med
                )
                forest_w = smoothstep(0.65, 3.6, h) + smoothstep(2.0, 13.0, d_urban) * 1.6

                w0 = max(0.0, road_w * 1.45 * (1.0 - 0.25 * mud_edge))
                w1 = max(0.0, mud_edge + 0.16 * (1.0 - road_w) * n_med)
                w2 = max(0.0, paver_w * (0.78 + 0.22 * (1.0 - n_med)))
                w3 = max(0.0, forest_w)

                s = w0 + w1 + w2 + w3
                if s < 1e-5:
                    w3 = 1.0
                    s = 1.0
                self.weights[iz, ix, 0] = w0 / s
                self.weights[iz, ix, 1] = w1 / s
                self.weights[iz, ix, 2] = w2 / s
                self.weights[iz, ix, 3] = w3 / s
                self.coverage[iz, ix] = 1.0

    def get_height_at(self, world_x: float, world_z: float) -> float:
        half = self.size * 0.5
        if world_x < -half or world_x > half or world_z < -half or world_z > half:
            return -0.45
        norm_x = (world_x + half) / self.size * (self.res - 1)
        norm_z = (world_z + half) / self.size * (self.res - 1)
        ix = max(0, min(self.res - 2, math.floor(norm_x)))
        iz = max(0, min(self.res - 2, math.floor(norm_z)))
        fx = norm_x - ix
        fz = norm_z - iz
        h00 = float(self.heights[iz, ix])
        h10 = float(self.heights[iz, ix + 1])
        h01 = float(self.heights[iz + 1, ix])
        h11 = float(self.heights[iz + 1, ix + 1])
        h0 = h00 + fx * (h10 - h00)
        h1 = h01 + fx * (h11 - h01)
        return h0 + fz * (h1 - h0)

    def save_paint(self, path: Path) -> None:
        header = struct.pack("<8sIff", b"HELAPAIN", self.res, self.size, self.size)
        w_bytes = self.weights.astype("<f4").tobytes(order="C")
        c_bytes = self.coverage.astype("<f4").tobytes(order="C")
        path.write_bytes(header + w_bytes + c_bytes)


class SceneBuilder:
    def __init__(self, terrain: TerrainBuilder, bounds: dict[str, Any]) -> None:
        self.terrain = terrain
        self.bounds = bounds
        self.entities: list[dict[str, Any]] = []
        self._next_id = 1

    def _alloc_id(self) -> int:
        eid = self._next_id
        self._next_id += 1
        return eid

    def add_raw(self, ent: dict[str, Any]) -> int:
        ent["id"] = self._alloc_id()
        self.entities.append(ent)
        return ent["id"]

    def add_player(self, x: float, z: float, yaw_deg: float = 0.0) -> int:
        y = self.terrain.get_height_at(x, z) + 0.06
        return self.add_raw({
            "tag": "ThirdPersonPlayer",
            "is_player": 1,
            "pos": (x, y, z),
            "rot": (0.0, yaw_deg, 0.0),
            "scale": (1.0, 1.0, 1.0),
        })

    def add_post_process(self) -> int:
        return self.add_raw({
            "tag": "TLOU_CinematicPostProcess",
            "pos": (0.0, 0.0, 0.0),
            "rot": (0.0, 0.0, 0.0),
            "scale": (1.0, 1.0, 1.0),
            "pp": {
                "enabled": 1,
                "unbound": 1,
                "extents": (80.0, 40.0, 80.0),
                "priority": 10.0,
                "exposure": 1.06,
                "contrast": 1.11,
                "saturation": 0.90,
                "bloom": (1, 0.24, 1.22),
                "vignette": (1, 0.22),
                "chrom_ab": (0, 0.002),
                "grain": (1, 0.022),
            },
        })

    def add_box(
        self,
        tag: str,
        pos: tuple[float, float, float],
        scale: tuple[float, float, float],
        mat_rel: str,
        rot: tuple[float, float, float] = (0.0, 0.0, 0.0),
        *,
        triplanar_scale: float = 0.36,
        collider: bool = True,
        walkable: bool = True,
        roughness: float = 0.80,
        metallic: float = 0.0,
        base_color: tuple[float, float, float] = (1.0, 1.0, 1.0),
    ) -> int:
        return self.add_raw({
            "tag": tag,
            "pos": pos,
            "rot": rot,
            "scale": scale,
            "mesh": {
                "shape": 1,  # Cube
                "mat_asset": mat_rel,
                "triplanar": 1,
                "triplanar_scale": triplanar_scale,
                "metallic": metallic,
                "roughness": roughness,
                "ao": 1.0,
                "base_color": base_color,
                "uv_scale": (1.0, 1.0),
            },
            "collider": {
                "enabled": 1 if collider else 0,
                "size": scale,
                "walkable": 1 if walkable else 0,
            } if collider else None,
        })

    def add_model(
        self,
        tag: str,
        model_key: str,
        x: float,
        z: float,
        *,
        y_override: float | None = None,
        rot: tuple[float, float, float] = (0.0, 0.0, 0.0),
        scale: float | tuple[float, float, float] = 1.0,
        sink: float = 0.02,
        collider: bool = False,
        roughness: float = 0.72,
        metallic: float = 0.0,
        base_color: tuple[float, float, float] = (1.0, 1.0, 1.0),
        emissive: float = 0.0,
    ) -> int:
        info = self.bounds["models"][model_key]
        sx, sy, sz = (scale, scale, scale) if isinstance(scale, (int, float)) else scale
        min_y = float(info["min"][1])
        if y_override is not None:
            y = y_override
        else:
            ground_y = self.terrain.get_height_at(x, z)
            offset = -min_y * sy if abs(min_y) < 0.4 else 0.0
            y = ground_y + offset - sink

        b_size = info["size"]
        ent: dict[str, Any] = {
            "tag": tag,
            "pos": (x, y, z),
            "rot": rot,
            "scale": (sx, sy, sz),
            "mesh": {
                "shape": 4,  # CustomModel
                "model_path": info["path"],
                "triplanar": 0,
                "triplanar_scale": 1.0,
                "metallic": metallic,
                "roughness": roughness,
                "ao": 1.0,
                "base_color": base_color,
                "uv_scale": (1.0, 1.0),
                "emissive": emissive,
            },
        }
        if collider:
            ent["collider"] = {
                "enabled": 1,
                "size": (max(0.2, b_size[0] * sx), max(0.2, b_size[1] * sy), max(0.2, b_size[2] * sz)),
                "walkable": 0,
            }
        return self.add_raw(ent)

    def add_light(
        self,
        tag: str,
        pos: tuple[float, float, float],
        color: tuple[float, float, float],
        intensity: float,
        radius: float,
        *,
        flickers: bool = False,
        is_spot: bool = False,
        rot: tuple[float, float, float] = (0.0, 0.0, 0.0),
        inner_cone: float = 22.0,
        outer_cone: float = 42.0,
        cast_shadows: bool = True,
    ) -> int:
        return self.add_raw({
            "tag": tag,
            "pos": pos,
            "rot": rot,
            "scale": (1.0, 1.0, 1.0),
            "light": {
                "color": color,
                "intensity": intensity,
                "radius": radius,
                "flickers": 1 if flickers else 0,
                "spot": 1 if is_spot else 0,
                "inner": inner_cone,
                "outer": outer_cone,
                "shadows": 1 if cast_shadows else 0,
            },
        })

    def add_decal(
        self,
        tag: str,
        tex_rel: str,
        pos: tuple[float, float, float],
        size: tuple[float, float, float],
        *,
        rot: tuple[float, float, float] = (0.0, 0.0, 0.0),
        color: tuple[float, float, float] = (1.0, 1.0, 1.0),
        opacity: float = 0.78,
        project_forward: bool = False,
        angle_fade: float = 0.35,
    ) -> int:
        return self.add_raw({
            "tag": tag,
            "pos": pos,
            "rot": rot,
            "scale": (1.0, 1.0, 1.0),
            "decal": {
                "tex": tex_rel,
                "color": color,
                "opacity": opacity,
                "emissive": 0.0,
                "size": size,
                "forward": 1 if project_forward else 0,
                "angle_fade": angle_fade,
            },
        })

    def add_particles(
        self,
        tag: str,
        pos: tuple[float, float, float],
        pe_type: int,
        rate: float,
        tint: tuple[float, float, float],
        size: float,
        lifetime: float,
        speed: float,
        radius: float,
    ) -> int:
        return self.add_raw({
            "tag": tag,
            "pos": pos,
            "rot": (0.0, 0.0, 0.0),
            "scale": (1.0, 1.0, 1.0),
            "particles": {
                "type": pe_type,
                "rate": rate,
                "tint": tint,
                "size": size,
                "lifetime": lifetime,
                "speed": speed,
                "radius": radius,
            },
        })

    def write_hela(self, path: Path) -> None:
        lines: list[str] = [
            "# HELA Engine Scene File v2.0",
            "# TLOU-Inspired Visual Capability Showcase — Q.Z. Sector 04 Reclaimed Avenue (Polished)",
            "SCENE_VERSION 2",
            "SCENE_TITLE TLOU Showcase - Q.Z. Sector 04",
            "CHARACTER_PROFILE assets/characters/default_mannequin.hela_char",
            "WEAPONS_ENABLED 0",
            "FIRST_PERSON 1",
            "DEFAULT_SHOWCASE_CONTROLS 1",
            "GAMEPLAY_MODE 0",
            "TIME_OF_DAY 16.3000",
            "FOG_DENSITY 0.2600",
            "SUN_INTENSITY 1.5200",
            "HDRI_PATH assets/textures/hdri/belfast_sunset_puresky_2k.hdr",
            "HDRI_INTENSITY 1.0600",
            "HDRI_ROTATION 0.3500",
            "HAS_TERRAIN 1",
            f"TERRAIN_RES {self.terrain.res}",
            f"TERRAIN_SIZE {self.terrain.size:.4f}",
            f"TERRAIN_HEIGHTSCALE {TERRAIN_HEIGHTSCALE:.4f}",
            "TERRAIN_DEVGRID 0",
            "TERRAIN_L0 assets/textures/polyhaven/worn_asphalt/worn_asphalt_diff.jpg assets/textures/polyhaven/worn_asphalt/worn_asphalt_nor.jpg 18.0000 0.3600 0.5600 0.5700 0.5800",
            "TERRAIN_L1 assets/textures/polyhaven/brown_mud_leaves_01/brown_mud_leaves_01_diff.jpg assets/textures/polyhaven/brown_mud_leaves_01/brown_mud_leaves_01_nor.jpg 16.0000 0.7800 0.7000 0.6600 0.5800",
            "TERRAIN_L2 assets/textures/polyhaven/overgrown_concrete_pavers/overgrown_concrete_pavers_diff.jpg assets/textures/polyhaven/overgrown_concrete_pavers/overgrown_concrete_pavers_nor.jpg 16.0000 0.7200 0.7400 0.7600 0.7000",
            "TERRAIN_L3 assets/textures/polyhaven/forest_ground_04/forest_ground_04_diff.jpg assets/textures/polyhaven/forest_ground_04/forest_ground_04_nor.jpg 14.0000 0.8800 0.5600 0.6200 0.4800",
            # Dark rainwater street puddle tint (length < 0.22 activates calm mirror-reflective street puddle mode!)
            f"TERRAIN_WATER 1 0.0000 {WATER_Y:.4f} -1.5000 13.5000 31.0000 0.0400 0.0620 0.0580 0.0140 0.0240 0.0260",
        ]

        flat_h = self.terrain.heights.reshape(-1)
        h_str = " ".join(f"{float(v):.2f}" for v in flat_h)
        lines.append(f"TERRAIN_HEIGHTS {flat_h.size} {h_str}")
        lines.append(f"NUM_ENTITIES {len(self.entities)}")
        lines.append("")

        for ent in self.entities:
            px, py, pz = ent["pos"]
            rx, ry, rz = ent["rot"]
            sx, sy, sz = ent["scale"]
            lines.append("ENTITY_START")
            lines.append(f"  ENTITY_ID {ent['id']}")
            lines.append(f"  TAG {ent['tag']}")
            lines.append("  ACTIVE 1")
            lines.append(f"  IS_PLAYER {ent.get('is_player', 0)}")
            lines.append("  HEALTH 100.0000 100.0000")
            lines.append(f"  TRANSFORM_POS {px:.4f} {py:.4f} {pz:.4f}")
            lines.append(f"  TRANSFORM_ROT {rx:.4f} {ry:.4f} {rz:.4f}")
            lines.append(f"  TRANSFORM_SCALE {sx:.4f} {sy:.4f} {sz:.4f}")

            m = ent.get("mesh")
            if m:
                lines.append("  HAS_MESH 1")
                lines.append(f"  MESH_SHAPE {m['shape']}")
                lines.append("  MESH_MAT 0")
                if m.get("mat_asset"):
                    lines.append(f"  MESH_MAT_ASSET {m['mat_asset']}")
                lines.append(f"  MESH_EMISSIVE {m.get('emissive', 0.0):.4f}")
                lines.append(f"  MESH_TRIPLANAR {m.get('triplanar', 0)}")
                lines.append(f"  MESH_TRIPLANAR_SCALE {m.get('triplanar_scale', 1.0):.4f}")
                if m.get("model_path"):
                    lines.append(f"  MESH_MODEL_PATH {m['model_path']}")
                else:
                    lines.append("  MESH_MODEL_PATH none")
                lines.append(f"  MESH_METALLIC {m.get('metallic', 0.0):.4f}")
                lines.append(f"  MESH_ROUGHNESS {m.get('roughness', 0.75):.4f}")
                lines.append(f"  MESH_AO {m.get('ao', 1.0):.4f}")
                bc = m.get("base_color", (1.0, 1.0, 1.0))
                lines.append(f"  MESH_BASE_COLOR {bc[0]:.4f} {bc[1]:.4f} {bc[2]:.4f}")
                uv = m.get("uv_scale", (1.0, 1.0))
                lines.append(f"  MESH_UV_SCALE {uv[0]:.4f} {uv[1]:.4f}")
                lines.append("  MESH_SSS_STRENGTH 0.0000")
            else:
                lines.append("  HAS_MESH 0")

            lines.append("  HAS_SKELETAL_MESH 0")

            lt = ent.get("light")
            if lt:
                lc = lt["color"]
                lines.append("  HAS_LIGHT 1")
                lines.append(f"  LIGHT_COLOR {lc[0]:.4f} {lc[1]:.4f} {lc[2]:.4f}")
                lines.append(f"  LIGHT_INTENSITY {lt['intensity']:.4f}")
                lines.append(f"  LIGHT_RADIUS {lt['radius']:.4f}")
                lines.append(f"  LIGHT_FLICKERS {lt['flickers']}")
                lines.append(f"  LIGHT_SPOT {lt['spot']}")
                lines.append(f"  LIGHT_INNER_CONE {lt['inner']:.4f}")
                lines.append(f"  LIGHT_OUTER_CONE {lt['outer']:.4f}")
                lines.append(f"  LIGHT_CAST_SHADOWS {lt['shadows']}")
            else:
                lines.append("  HAS_LIGHT 0")

            lines.append("  HAS_INTERACTIVE 0")

            col = ent.get("collider")
            if col:
                cs = col["size"]
                lines.append("  HAS_COLLIDER 1")
                lines.append(f"  COLLIDER_ENABLED {col['enabled']}")
                lines.append("  COLLIDER_TYPE 0")
                lines.append("  COLLIDER_CENTER 0.0000 0.0000 0.0000")
                lines.append(f"  COLLIDER_SIZE {cs[0]:.4f} {cs[1]:.4f} {cs[2]:.4f}")
                lines.append("  COLLIDER_RADIUS 0.5000")
                lines.append(f"  COLLIDER_WALKABLE {col['walkable']}")
                lines.append("  COLLIDER_TRIGGER 0")
            else:
                lines.append("  HAS_COLLIDER 0")

            lines.append("  HAS_RIGIDBODY 0")
            lines.append("  HAS_TRIGGER 0")
            lines.append("  HAS_SCRIPT 0")
            lines.append("  HAS_VISUAL_FLOW 0")
            lines.append("  HAS_TERRAIN_COMP 0")
            lines.append("  HAS_AUDIO_SOURCE 0")
            lines.append("  HAS_CAMERA 0")
            lines.append("  HAS_UI_CANVAS 0")
            lines.append("  HAS_AI_CONTROLLER 0")

            pp = ent.get("pp")
            if pp:
                ex = pp["extents"]
                bl = pp["bloom"]
                vg = pp["vignette"]
                ca = pp["chrom_ab"]
                gr = pp["grain"]
                lines.append("  HAS_POST_PROCESS_VOLUME 1")
                lines.append(f"  PP_ENABLED {pp['enabled']}")
                lines.append(f"  PP_UNBOUND {pp['unbound']}")
                lines.append(f"  PP_EXTENTS {ex[0]:.4f} {ex[1]:.4f} {ex[2]:.4f}")
                lines.append(f"  PP_PRIORITY {pp['priority']:.4f}")
                lines.append(f"  PP_EXPOSURE {pp['exposure']:.4f}")
                lines.append(f"  PP_CONTRAST {pp['contrast']:.4f}")
                lines.append(f"  PP_SATURATION {pp['saturation']:.4f}")
                lines.append(f"  PP_BLOOM {bl[0]} {bl[1]:.4f} {bl[2]:.4f}")
                lines.append(f"  PP_VIGNETTE {vg[0]} {vg[1]:.4f}")
                lines.append(f"  PP_CHROM_AB {ca[0]} {ca[1]:.4f}")
                lines.append(f"  PP_GRAIN {gr[0]} {gr[1]:.4f}")
            else:
                lines.append("  HAS_POST_PROCESS_VOLUME 0")

            pe = ent.get("particles")
            if pe:
                pt = pe["tint"]
                lines.append("  HAS_PARTICLE_EMITTER 1")
                lines.append("  PE_ENABLED 1")
                lines.append(f"  PE_TYPE {pe['type']}")
                lines.append(f"  PE_RATE {pe['rate']:.4f}")
                lines.append(f"  PE_TINT {pt[0]:.4f} {pt[1]:.4f} {pt[2]:.4f}")
                lines.append(f"  PE_SIZE {pe['size']:.4f}")
                lines.append(f"  PE_LIFETIME {pe['lifetime']:.4f}")
                lines.append(f"  PE_SPEED {pe['speed']:.4f}")
                lines.append(f"  PE_RADIUS {pe['radius']:.4f}")
            else:
                lines.append("  HAS_PARTICLE_EMITTER 0")

            lines.append("  HAS_GAUSSIAN_SPLAT 0")
            lines.append("  HAS_SURFEL_MODEL 0")

            dec = ent.get("decal")
            if dec:
                dc = dec["color"]
                ds = dec["size"]
                lines.append("  HAS_DECAL 1")
                lines.append(f"  DEC_TEXTURE {dec['tex']}")
                lines.append(f"  DEC_COLOR {dc[0]:.4f} {dc[1]:.4f} {dc[2]:.4f}")
                lines.append(f"  DEC_OPACITY {dec['opacity']:.4f}")
                lines.append(f"  DEC_EMISSIVE {dec['emissive']:.4f}")
                lines.append(f"  DEC_SIZE {ds[0]:.4f} {ds[1]:.4f} {ds[2]:.4f}")
                lines.append(f"  DEC_PROJECT_FORWARD {dec['forward']}")
                lines.append(f"  DEC_ANGLE_FADE {dec['angle_fade']:.4f}")
            else:
                lines.append("  HAS_DECAL 0")

            lines.append("ENTITY_END")
            lines.append("")

        path.write_text("\n".join(lines), encoding="utf-8")


MAT_ASPHALT = "assets/materials/tlou_showcase/wet_asphalt.hela_mat"
MAT_MOSS_CONC = "assets/materials/tlou_showcase/mossy_concrete.hela_mat"
MAT_CRACK_CONC = "assets/materials/tlou_showcase/cracked_concrete.hela_mat"
MAT_DMG_FLOOR = "assets/materials/tlou_showcase/damaged_concrete_floor.hela_mat"
MAT_MOSS_BRICK = "assets/materials/tlou_showcase/mossy_brick.hela_mat"
MAT_BROKEN_BRICK = "assets/materials/tlou_showcase/broken_brick.hela_mat"
MAT_RUST_IRON = "assets/materials/tlou_showcase/rusty_corrugated.hela_mat"
MAT_PLASTER = "assets/materials/tlou_showcase/weathered_plaster.hela_mat"
MAT_PAVERS = "assets/materials/tlou_showcase/overgrown_pavers.hela_mat"
MAT_WOOD = "assets/materials/tlou_showcase/weathered_wood.hela_mat"

DEC_MOSS = "assets/textures/tlou_showcase/decals/moss_overgrowth_decal.png"
DEC_LEAK = "assets/textures/tlou_showcase/decals/water_stain_leak_decal.png"
DEC_CRACK = "assets/textures/tlou_showcase/decals/asphalt_crack_grime_decal.png"
DEC_LEAVES = "assets/textures/tlou_showcase/decals/fallen_leaves_decal.png"
DEC_STENCIL = "assets/textures/tlou_showcase/decals/quarantine_stencil_decal.png"

# Gritty muted damp-olive moss tint (never neon green!)
MOSS_TINT = (0.46, 0.50, 0.38)


def build_ruined_urban_buildings(sb: SceneBuilder) -> None:
    """Multi-story weathered brick & concrete urban ruin facades with organic rooftop decay & overgrowth."""
    base_y = 0.15

    # --- Building W1: 3-Story Overgrown Brick Apartment Ruin (x = -14.5..-7.8, z = +1.5..+15.5) ---
    sb.add_box("W1_SidewalkCurb", (-6.8, 0.14, 8.5), (2.2, 0.30, 15.0), MAT_PAVERS, triplanar_scale=0.42)
    sb.add_box("W1_InnerBacking", (-11.2, 4.6, 8.5), (5.8, 9.0, 13.0), MAT_PLASTER, triplanar_scale=0.35, base_color=(0.35, 0.36, 0.34))
    for idx, zc in enumerate((2.2, 5.4, 8.6, 11.8, 14.8)):
        h = 9.4 if idx in (1, 2, 3) else (7.6 if idx == 0 else 8.4)
        sb.add_box(f"W1_FacadePier_{idx}", (-8.1, base_y + h * 0.5, zc), (0.85, h, 1.35), MAT_MOSS_BRICK, triplanar_scale=0.42)
    for fl_idx, y_fl in enumerate((0.85, 3.65, 6.75)):
        len_z = 13.8 if fl_idx < 2 else 10.6
        cz = 8.5 if fl_idx < 2 else 8.8
        sb.add_box(f"W1_Spandrel_{fl_idx}", (-8.1, y_fl, cz), (0.78, 1.15, len_z), MAT_BROKEN_BRICK if fl_idx == 2 else MAT_MOSS_BRICK, triplanar_scale=0.42)
        sb.add_box(f"W1_ConcreteLedge_{fl_idx}", (-7.68, y_fl + 0.58, cz), (0.36, 0.22, len_z + 0.3), MAT_CRACK_CONC, triplanar_scale=0.45)
    sb.add_box("W1_ParapetA", (-8.1, 9.65, 6.6), (0.75, 1.2, 4.8), MAT_BROKEN_BRICK, triplanar_scale=0.44)
    sb.add_box("W1_ParapetB", (-8.1, 8.95, 11.8), (0.75, 1.1, 3.4), MAT_MOSS_CONC, triplanar_scale=0.44)
    sb.add_box("W1_SideWallSouth", (-11.2, 4.4, 15.1), (6.6, 8.6, 0.8), MAT_MOSS_BRICK, triplanar_scale=0.42)
    sb.add_box("W1_SideWallNorth", (-11.2, 3.9, 1.9), (6.6, 7.6, 0.8), MAT_BROKEN_BRICK, triplanar_scale=0.42)
    # Rooftop mechanical shed, slanted corrugated cover & rooftop overgrowth (breaks boxy silhouette in overview!)
    sb.add_box("W1_RoofShed", (-11.6, 9.9, 11.2), (3.4, 1.9, 4.2), MAT_RUST_IRON, triplanar_scale=0.45, metallic=0.58, roughness=0.68)
    sb.add_box("W1_RoofSlant", (-10.2, 9.35, 5.8), (4.2, 0.22, 4.8), MAT_RUST_IRON, rot=(6.0, 0.0, -10.0), triplanar_scale=0.48, metallic=0.60)
    sb.add_model("W1_RoofSapling", "fir_sapling", -9.4, 8.2, y_override=9.05, rot=(0.0, 40.0, 0.0), scale=2.1)
    sb.add_model("W1_RoofShrub1", "shrub_02", -12.2, 6.2, y_override=9.05, rot=(0.0, 120.0, 0.0), scale=1.15)
    sb.add_model("W1_RoofShrub2", "shrub_03", -8.8, 13.0, y_override=9.05, rot=(0.0, 20.0, 0.0), scale=2.4)
    sb.add_model("W1_RoofFern1", "fern_02", -9.5, 4.2, y_override=9.05, rot=(0.0, 88.0, 0.0), scale=1.6)
    # Storefront corrugated awning & boarded windows
    sb.add_box("W1_CorrugatedAwning", (-6.95, 3.35, 8.6), (2.2, 0.14, 10.2), MAT_RUST_IRON, rot=(0.0, 0.0, -14.0), triplanar_scale=0.50, metallic=0.6, roughness=0.65)
    for idx, zp in enumerate((4.0, 7.2, 10.4, 13.4)):
        sb.add_box(f"W1_AwningPost_{idx}", (-5.95, 1.68, zp), (0.14, 3.1, 0.14), MAT_RUST_IRON, metallic=0.65, roughness=0.60)
    for idx, (zw, yr, rx) in enumerate(((3.8, 1.8, 4.0), (3.8, 2.35, -3.0), (7.0, 2.0, 6.0), (10.2, 1.9, -5.0), (13.3, 2.2, 2.0))):
        sb.add_box(f"W1_WindowBoard_{idx}", (-7.85, yr, zw), (0.10, 0.24, 2.15), MAT_WOOD, rot=(rx, 0.0, 0.0), triplanar_scale=0.55)
    sb.add_model("W1_SecurityCam", "security_camera_01", -7.55, 14.2, y_override=3.65, rot=(12.0, 58.0, 0.0), scale=1.35)
    sb.add_decal("W1_LeakDecal_1", DEC_LEAK, (-7.65, 5.2, 5.4), (3.2, 3.8, 0.8), rot=(0.0, 90.0, 0.0), opacity=0.78, project_forward=True)
    sb.add_decal("W1_LeakDecal_2", DEC_LEAK, (-7.65, 4.8, 11.8), (3.4, 4.2, 0.8), rot=(0.0, 90.0, 0.0), opacity=0.74, project_forward=True)
    sb.add_decal("W1_MossWall_1", DEC_MOSS, (-7.65, 1.35, 8.6), (3.2, 2.0, 0.7), rot=(0.0, 90.0, 0.0), color=MOSS_TINT, opacity=0.66, project_forward=True)
    sb.add_decal("W1_MossWall_2", DEC_MOSS, (-7.65, 6.9, 6.8), (3.0, 2.0, 0.7), rot=(0.0, 90.0, 0.0), color=MOSS_TINT, opacity=0.62, project_forward=True)

    # --- Building W2: Tall Cracked Concrete Industrial Warehouse Ruin (x = -15.5..-8.2, z = -14.5..-1.5) ---
    sb.add_box("W2_SidewalkCurb", (-6.9, 0.14, -8.0), (2.2, 0.30, 14.0), MAT_PAVERS, triplanar_scale=0.42)
    sb.add_box("W2_InnerCore", (-12.0, 4.1, -8.0), (5.6, 8.2, 11.4), MAT_CRACK_CONC, base_color=(0.38, 0.39, 0.37))
    for idx, zc in enumerate((-2.4, -5.2, -8.0, -10.8, -13.6)):
        h = 10.6 if idx in (1, 2) else (8.8 if idx in (0, 3) else 7.2)
        sb.add_box(f"W2_ConcreteColumn_{idx}", (-8.35, base_y + h * 0.5, zc), (1.05, h, 1.15), MAT_MOSS_CONC, triplanar_scale=0.38)
    sb.add_box("W2_LowerWall", (-8.5, 1.15, -8.0), (0.85, 2.1, 12.6), MAT_MOSS_CONC, triplanar_scale=0.38)
    sb.add_box("W2_MidBeam", (-8.35, 5.2, -8.0), (1.1, 0.95, 12.8), MAT_CRACK_CONC, triplanar_scale=0.38)
    sb.add_box("W2_UpperParapet", (-8.4, 8.8, -6.6), (0.95, 1.6, 7.6), MAT_MOSS_CONC, triplanar_scale=0.38)
    sb.add_box("W2_SouthWall", (-11.6, 4.4, -2.0), (6.6, 8.6, 0.8), MAT_CRACK_CONC, triplanar_scale=0.38)
    # Rooftop decay & trees sprouting on W2 roof
    sb.add_box("W2_RoofVent", (-12.2, 8.75, -7.2), (2.8, 1.3, 3.6), MAT_RUST_IRON, triplanar_scale=0.45, metallic=0.60)
    sb.add_model("W2_RoofSapling", "pine_sapling_small", -10.5, -5.0, y_override=8.18, rot=(0.0, 15.0, 0.0), scale=2.2)
    sb.add_model("W2_RoofShrub", "shrub_02", -12.6, -10.2, y_override=8.18, rot=(0.0, 72.0, 0.0), scale=1.2)
    sb.add_decal("W2_LeakDecal_1", DEC_LEAK, (-7.8, 4.5, -5.2), (3.4, 4.2, 0.9), rot=(0.0, 90.0, 0.0), opacity=0.80, project_forward=True)
    sb.add_decal("W2_LeakDecal_2", DEC_LEAK, (-7.8, 3.8, -10.8), (3.4, 3.8, 0.9), rot=(0.0, 90.0, 0.0), opacity=0.76, project_forward=True)
    sb.add_decal("W2_MossWall", DEC_MOSS, (-7.8, 1.4, -8.0), (4.0, 2.2, 0.8), rot=(0.0, 90.0, 0.0), color=MOSS_TINT, opacity=0.68, project_forward=True)

    # --- Building E2: East Collapsed 2-Story Brick Corner Framing South-Right Vista (x = +8.2..+16.5, z = +10.0..+23.5) ---
    sb.add_box("E2_SidewalkCurb", (6.8, 0.14, 16.5), (2.2, 0.30, 15.0), MAT_PAVERS, triplanar_scale=0.42)
    sb.add_box("E2_InnerCore", (12.2, 3.4, 17.0), (5.8, 6.8, 11.2), MAT_PLASTER, base_color=(0.36, 0.36, 0.34))
    for idx, zc in enumerate((11.2, 14.4, 17.6, 20.8, 23.0)):
        h = 7.4 if idx in (1, 2) else (5.8 if idx in (0, 3) else 4.2)
        sb.add_box(f"E2_BrickPier_{idx}", (8.3, base_y + h * 0.5, zc), (0.85, h, 1.3), MAT_MOSS_BRICK if idx % 2 == 0 else MAT_BROKEN_BRICK, triplanar_scale=0.42)
    sb.add_box("E2_LowerSpandrel", (8.3, 0.85, 17.0), (0.78, 1.2, 12.6), MAT_MOSS_BRICK, triplanar_scale=0.42)
    sb.add_box("E2_MidSpandrel", (8.3, 3.8, 16.5), (0.82, 1.0, 11.4), MAT_BROKEN_BRICK, triplanar_scale=0.42)
    sb.add_box("E2_ConcreteCornice", (7.88, 4.35, 16.5), (0.36, 0.22, 11.8), MAT_CRACK_CONC, triplanar_scale=0.45)
    sb.add_box("E2_NorthWall", (11.8, 3.2, 10.8), (6.6, 6.2, 0.8), MAT_BROKEN_BRICK, triplanar_scale=0.42)
    # E2 roof corrugated shed + overgrowth
    sb.add_box("E2_RoofSlant", (12.0, 7.05, 18.2), (4.6, 0.20, 5.4), MAT_RUST_IRON, rot=(-5.0, 0.0, 10.0), triplanar_scale=0.48, metallic=0.60)
    sb.add_model("E2_RoofSapling", "fir_sapling", 10.5, 14.5, y_override=6.80, rot=(0.0, 110.0, 0.0), scale=2.0)
    sb.add_model("E2_RoofShrub", "shrub_02", 13.0, 20.5, y_override=6.80, rot=(0.0, 45.0, 0.0), scale=1.1)
    sb.add_decal("E2_LeakDecal", DEC_LEAK, (7.82, 3.6, 14.4), (3.4, 3.6, 0.8), rot=(0.0, -90.0, 0.0), opacity=0.76, project_forward=True)
    sb.add_decal("E2_MossDecal", DEC_MOSS, (7.82, 1.2, 17.6), (3.6, 2.0, 0.8), rot=(0.0, -90.0, 0.0), color=MOSS_TINT, opacity=0.66, project_forward=True)

    # Alleyway Q.Z. Iron Gate between Checkpoint (z=+6.0) and Building E2 (z=+10.4)
    sb.add_model("Alley_IronGate", "large_iron_gate", 8.1, 8.2, rot=(0.0, 90.0, 0.0), scale=1.18, collider=True)
    sb.add_box("Alley_GateWallTop", (8.1, 3.85, 8.2), (0.45, 0.65, 4.4), MAT_CRACK_CONC, triplanar_scale=0.42)


def build_collapsed_overpass(sb: SceneBuilder) -> None:
    """Iconic TLOU broken elevated highway overpass with exposed rusted steel girders jutting from the snapped deck."""
    z_ov = -15.5
    for side, px in (("West", -6.9), ("East", 6.9)):
        gy = sb.terrain.get_height_at(px, z_ov)
        sb.add_box(f"Overpass_PierBase_{side}", (px, gy + 0.55, z_ov), (2.2, 1.4, 3.4), MAT_MOSS_CONC, triplanar_scale=0.35)
        sb.add_box(f"Overpass_PierShaft_{side}", (px, gy + 3.1, z_ov), (1.55, 5.2, 2.6), MAT_CRACK_CONC, triplanar_scale=0.35)
        sb.add_box(f"Overpass_PierCap_{side}", (px, gy + 5.55, z_ov), (3.2, 0.85, 3.6), MAT_CRACK_CONC, triplanar_scale=0.35)
        sb.add_decal(f"Overpass_PierLeak_{side}", DEC_LEAK, (px + (0.85 if px < 0 else -0.85), gy + 3.4, z_ov), (2.8, 3.6, 0.9), rot=(0.0, 90.0 if px < 0 else -90.0, 0.0), opacity=0.80, project_forward=True)
        sb.add_decal(f"Overpass_PierMoss_{side}", DEC_MOSS, (px + (0.85 if px < 0 else -0.85), gy + 1.0, z_ov), (2.4, 1.8, 0.8), rot=(0.0, 90.0 if px < 0 else -90.0, 0.0), color=MOSS_TINT, opacity=0.68, project_forward=True)

    # Intact East elevated span
    sb.add_box("Overpass_DeckEast", (8.8, 6.25, z_ov), (15.0, 0.85, 5.6), MAT_CRACK_CONC, rot=(0.0, 0.0, -2.5), triplanar_scale=0.30)
    sb.add_box("Overpass_ParapetEastS", (8.8, 7.05, z_ov + 2.55), (15.0, 0.95, 0.45), MAT_MOSS_CONC, rot=(0.0, 0.0, -2.5), triplanar_scale=0.38)
    sb.add_box("Overpass_ParapetEastN", (8.8, 7.05, z_ov - 2.55), (15.0, 0.95, 0.45), MAT_MOSS_CONC, rot=(0.0, 0.0, -2.5), triplanar_scale=0.38)

    # Fractured tilting West elevated span
    sb.add_box("Overpass_DeckWest", (-8.4, 5.75, z_ov + 0.3), (14.6, 0.82, 5.4), MAT_MOSS_CONC, rot=(4.0, 2.0, 7.5), triplanar_scale=0.30)
    sb.add_box("Overpass_ParapetWestS", (-8.4, 6.55, z_ov + 2.75), (14.4, 0.90, 0.44), MAT_CRACK_CONC, rot=(4.0, 2.0, 7.5), triplanar_scale=0.38)

    # Exposed jagged rusted steel I-beams & rebar jutting out of BOTH snapped overpass ends!
    girders = [
        ("Overpass_GirderW1", (-0.6, 6.62, z_ov + 1.6), (3.4, 0.16, 0.18), (0.0, 5.0, -14.0)),
        ("Overpass_GirderW2", (-0.8, 6.55, z_ov + 0.1), (2.9, 0.14, 0.16), (0.0, -3.0, -8.0)),
        ("Overpass_GirderW3", (-0.5, 6.48, z_ov - 1.3), (3.8, 0.16, 0.18), (0.0, 8.0, -22.0)),
        ("Overpass_GirderE1", (0.8, 6.38, z_ov + 1.4), (2.8, 0.16, 0.18), (0.0, -6.0, 12.0)),
        ("Overpass_GirderE2", (1.0, 6.45, z_ov - 0.2), (3.2, 0.14, 0.16), (0.0, 4.0, 18.0)),
        ("Overpass_GirderE3", (0.7, 6.30, z_ov - 1.6), (2.5, 0.16, 0.18), (0.0, -8.0, 8.0)),
    ]
    for tag, pos, sz, rot in girders:
        sb.add_box(tag, pos, sz, MAT_RUST_IRON, rot=rot, triplanar_scale=0.60, metallic=0.72, roughness=0.58)

    # Fallen broken concrete slab chunk slumped diagonally on West abutment + rubble
    sb.add_box("Overpass_CollapsedSlab", (-4.8, 1.55, z_ov + 3.2), (3.4, 0.55, 4.6), MAT_CRACK_CONC, rot=(28.0, 14.0, -16.0), triplanar_scale=0.38)
    sb.add_box("Overpass_DebrisBlock1", (-3.1, 0.35, z_ov + 4.9), (1.3, 0.65, 1.1), MAT_MOSS_CONC, rot=(12.0, 32.0, 8.0), triplanar_scale=0.45)
    sb.add_box("Overpass_DebrisBlock2", (4.6, 0.40, z_ov + 2.6), (1.4, 0.72, 1.2), MAT_CRACK_CONC, rot=(-8.0, 24.0, 14.0), triplanar_scale=0.45)

    # Lush vegetation & saplings spilling off the collapsed overpass deck!
    sb.add_model("Overpass_TopShrub1", "shrub_03", -2.6, z_ov + 2.1, y_override=6.50, rot=(0.0, 35.0, 0.0), scale=2.4)
    sb.add_model("Overpass_TopShrub2", "shrub_03", 4.5, z_ov + 2.2, y_override=6.78, rot=(0.0, 140.0, 0.0), scale=2.6)
    sb.add_model("Overpass_TopBush3", "shrub_02", -7.5, z_ov + 0.5, y_override=6.25, rot=(0.0, 75.0, 0.0), scale=1.2)
    sb.add_model("Overpass_TopFern1", "fern_02", 1.8, z_ov + 2.0, y_override=6.62, rot=(0.0, 22.0, 0.0), scale=1.65)
    sb.add_model("Overpass_TopSapling1", "pine_sapling_small", -5.2, z_ov + 0.4, y_override=6.42, rot=(0.0, 50.0, 0.0), scale=1.95)
    sb.add_model("Overpass_TopSapling2", "fir_sapling", 6.2, z_ov - 0.5, y_override=6.75, rot=(0.0, 115.0, 0.0), scale=2.05)


def build_sheltered_checkpoint(sb: SceneBuilder) -> None:
    """Zone B: Sheltered Ruined Q.Z. Concrete Checkpoint Interior (x = 7.6..17.6, z = -8.0..+6.0)."""
    floor_top = 0.34
    ceil_y = 4.28

    sb.add_box("CP_FloorSlab", (12.6, 0.19, -1.0), (10.6, 0.30, 14.6), MAT_DMG_FLOOR, triplanar_scale=0.38)
    sb.add_box("CP_EntryStep", (7.1, 0.16, 2.0), (1.4, 0.24, 4.4), MAT_CRACK_CONC, triplanar_scale=0.42)

    # West street-facing concrete wall with Doorway & Shattered Window
    sb.add_box("CP_WallWest_South", (7.75, 2.25, 4.8), (0.55, 3.9, 2.8), MAT_MOSS_CONC, triplanar_scale=0.38)
    sb.add_box("CP_WallWest_DoorLintel", (7.75, 3.68, 1.9), (0.55, 1.05, 3.1), MAT_CRACK_CONC, triplanar_scale=0.38)
    sb.add_box("CP_WallWest_MidPier", (7.75, 2.25, -0.7), (0.55, 3.9, 2.2), MAT_MOSS_CONC, triplanar_scale=0.38)
    sb.add_box("CP_WallWest_WinSill", (7.75, 0.76, -3.7), (0.58, 0.86, 3.9), MAT_MOSS_CONC, triplanar_scale=0.40)
    sb.add_box("CP_WallWest_WinLintel", (7.75, 3.75, -3.7), (0.55, 0.90, 3.9), MAT_CRACK_CONC, triplanar_scale=0.40)
    sb.add_box("CP_WallWest_North", (7.75, 2.25, -6.9), (0.55, 3.9, 2.6), MAT_MOSS_CONC, triplanar_scale=0.38)
    sb.add_box("CP_WinPlank_1", (7.52, 1.48, -3.7), (0.08, 0.22, 3.8), MAT_WOOD, rot=(5.0, 0.0, 0.0), triplanar_scale=0.55)
    sb.add_box("CP_WinPlank_2", (7.52, 2.95, -3.5), (0.08, 0.20, 3.4), MAT_WOOD, rot=(-8.0, 0.0, 0.0), triplanar_scale=0.55)

    # Corrugated iron lean-to canopy (South post pushed to z=6.0 so Q.Z. SECTOR 04 stencil is 100% unobstructed!)
    sb.add_box("CP_EntryCanopy", (6.15, 3.42, 2.45), (2.9, 0.14, 7.3), MAT_RUST_IRON, rot=(0.0, 0.0, 12.0), triplanar_scale=0.48, metallic=0.62, roughness=0.64)
    sb.add_box("CP_CanopyPostS", (4.95, 1.72, 6.0), (0.14, 3.1, 0.14), MAT_RUST_IRON, metallic=0.65, roughness=0.60)
    sb.add_box("CP_CanopyPostN", (4.95, 1.72, -1.0), (0.14, 3.1, 0.14), MAT_RUST_IRON, metallic=0.65, roughness=0.60)

    # Back, South & North walls + interior structural beams & columns
    sb.add_box("CP_WallEast", (17.45, 2.25, -1.0), (0.55, 3.9, 14.4), MAT_PLASTER, triplanar_scale=0.36)
    sb.add_box("CP_WallSouth", (12.6, 2.25, 6.05), (10.1, 3.9, 0.55), MAT_PLASTER, triplanar_scale=0.36)
    sb.add_box("CP_WallNorth_W", (9.1, 2.25, -8.05), (3.1, 3.9, 0.55), MAT_MOSS_CONC, triplanar_scale=0.38)
    sb.add_box("CP_WallNorth_E", (15.4, 2.25, -8.05), (4.4, 3.9, 0.55), MAT_MOSS_CONC, triplanar_scale=0.38)
    sb.add_box("CP_WallNorth_Lintel", (11.9, 3.68, -8.05), (2.9, 1.05, 0.55), MAT_CRACK_CONC, triplanar_scale=0.38)

    for idx, pz in enumerate((-4.6, -0.8, 3.0)):
        sb.add_box(f"CP_CeilBeam_{idx}", (12.6, ceil_y - 0.35, pz), (9.6, 0.36, 0.38), MAT_CRACK_CONC, triplanar_scale=0.45)
    sb.add_box("CP_InnerPillar_1", (12.2, 2.25, 0.8), (0.52, 3.85, 0.52), MAT_CRACK_CONC, triplanar_scale=0.42)
    sb.add_box("CP_InnerPillar_2", (12.2, 2.25, -5.2), (0.52, 3.85, 0.52), MAT_CRACK_CONC, triplanar_scale=0.42)

    # Solid Roof Slab + Narrow Skylight Breach + Rooftop Shrubs/Sapling
    sb.add_box("CP_RoofSouth", (12.6, ceil_y, 2.5), (10.6, 0.42, 7.6), MAT_MOSS_CONC, triplanar_scale=0.35)
    sb.add_box("CP_RoofNorthW", (9.8, ceil_y, -4.8), (4.8, 0.42, 7.0), MAT_MOSS_CONC, triplanar_scale=0.35)
    sb.add_box("CP_RoofNorthE", (15.5, ceil_y, -4.8), (4.6, 0.42, 7.0), MAT_CRACK_CONC, triplanar_scale=0.35)
    sb.add_box("CP_RoofParapetW", (7.6, ceil_y + 0.55, -1.0), (0.45, 0.85, 14.6), MAT_CRACK_CONC, triplanar_scale=0.40)
    sb.add_box("CP_RoofParapetS", (12.6, ceil_y + 0.55, 6.1), (10.4, 0.85, 0.45), MAT_MOSS_CONC, triplanar_scale=0.40)
    sb.add_box("CP_RoofACBox", (15.0, ceil_y + 0.72, 3.6), (2.2, 1.1, 2.6), MAT_RUST_IRON, triplanar_scale=0.48, metallic=0.62)
    sb.add_model("CP_RoofShrub1", "shrub_03", 8.0, 3.8, y_override=ceil_y + 0.20, rot=(0.0, 25.0, 0.0), scale=2.1)
    sb.add_model("CP_RoofFern1", "fern_02", 8.2, -5.8, y_override=ceil_y + 0.18, rot=(0.0, 75.0, 0.0), scale=1.55)
    sb.add_model("CP_RoofBush2", "shrub_02", 15.6, 1.2, y_override=ceil_y + 0.20, rot=(0.0, 140.0, 0.0), scale=1.05)

    # Conformal Wall & Floor Decals (muted natural tones, thin projection boxes!)
    sb.add_decal("CP_QZ_Stencil", DEC_STENCIL, (7.45, 2.05, 4.78), (2.25, 2.05, 0.65), rot=(0.0, -90.0, 0.0), opacity=0.92, project_forward=True)
    sb.add_decal("CP_ExtLeak_1", DEC_LEAK, (7.45, 3.1, -0.7), (2.2, 2.8, 0.65), rot=(0.0, -90.0, 0.0), opacity=0.80, project_forward=True)
    sb.add_decal("CP_ExtLeak_2", DEC_LEAK, (7.45, 3.2, -6.9), (2.4, 2.8, 0.65), rot=(0.0, -90.0, 0.0), opacity=0.78, project_forward=True)
    sb.add_decal("CP_ExtMoss_1", DEC_MOSS, (7.45, 0.85, -3.7), (3.0, 1.1, 0.55), rot=(0.0, -90.0, 0.0), color=MOSS_TINT, opacity=0.58, project_forward=True)
    sb.add_decal("CP_IntLeaves_1", DEC_LEAVES, (9.8, floor_top, 1.8), (3.4, 0.30, 3.2), rot=(0.0, 28.0, 0.0), opacity=0.72)
    sb.add_decal("CP_IntLeaves_2", DEC_LEAVES, (10.6, floor_top, -1.1), (3.2, 0.30, 3.2), rot=(0.0, 62.0, 0.0), color=(0.55, 0.52, 0.48), opacity=0.52)
    sb.add_decal("CP_IntMoss_1", DEC_MOSS, (8.6, floor_top, -3.6), (2.4, 0.30, 2.6), rot=(0.0, 48.0, 0.0), color=MOSS_TINT, opacity=0.54)
    sb.add_decal("CP_IntWallLeak", DEC_LEAK, (17.12, 2.6, -2.5), (3.6, 3.2, 0.65), rot=(0.0, -90.0, 0.0), opacity=0.72, project_forward=True)

    # 1. Glowing Burn Barrel Stove + Fire Embers + Smoke + Warm Flickering Firelight (no cubemap near-plane square clip!)
    sb.add_model("CP_BarrelStove", "barrel_stove", 10.6, -1.1, y_override=floor_top, rot=(0.0, 24.0, 0.0), scale=1.18, collider=True)
    sb.add_light("CP_StoveFireLight", (10.6, floor_top + 1.48, -1.1), (1.0, 0.54, 0.20), 4.6, 12.5, flickers=True, cast_shadows=False)
    sb.add_particles("CP_StoveEmbers", (10.6, floor_top + 0.96, -1.1), 1, 16.0, (1.0, 0.55, 0.16), 0.08, 1.5, 0.75, 0.22)
    sb.add_particles("CP_StoveSmoke", (10.6, floor_top + 1.05, -1.1), 4, 7.0, (0.52, 0.50, 0.48), 0.34, 2.4, 0.55, 0.24)

    # 2. Hero Survivor Workbench Table & Cluttered Survival Gear
    tbl_x, tbl_z = 14.3, -3.8
    tbl_top = floor_top + 0.96
    sb.add_model("CP_WorkbenchTable", "painted_wooden_table", tbl_x, tbl_z, y_override=floor_top, rot=(0.0, 4.0, 0.0), scale=1.0, collider=True)
    sb.add_model("CP_WorkbenchChair", "painted_wooden_chair_01", 13.7, -2.55, y_override=floor_top, rot=(0.0, 162.0, 0.0), scale=1.0)
    sb.add_model("CP_OilLamp", "vintage_oil_lamp", tbl_x - 0.65, tbl_z + 0.15, y_override=tbl_top, rot=(0.0, 15.0, 0.0), scale=0.85, emissive=0.45)
    sb.add_light("CP_OilLampLight", (tbl_x - 0.65, tbl_top + 0.52, tbl_z + 0.15), (1.0, 0.72, 0.36), 3.6, 9.0, flickers=True, cast_shadows=True)
    sb.add_model("CP_RadioTransceiver", "vintage_radio_transceiver", tbl_x + 0.35, tbl_z - 0.15, y_override=tbl_top, rot=(0.0, -24.0, 0.0), scale=1.05)
    sb.add_model("CP_MedicalBox", "medical_box", tbl_x - 0.10, tbl_z + 0.25, y_override=tbl_top, rot=(0.0, 18.0, 0.0), scale=1.0)
    sb.add_model("CP_AmmoBox", "ammo_box", tbl_x + 0.85, tbl_z + 0.22, y_override=tbl_top, rot=(0.0, -40.0, 0.0), scale=1.15)
    sb.add_model("CP_Crowbar", "crowbar_01", tbl_x - 0.18, tbl_z - 0.26, y_override=tbl_top + 0.04, rot=(90.0, 32.0, 0.0), scale=1.15)
    sb.add_model("CP_Binder", "binder_notebook", tbl_x + 0.32, tbl_z + 0.32, y_override=tbl_top, rot=(0.0, 12.0, 0.0), scale=0.95)
    sb.add_model("CP_SignalFlashlight", "signal_flashlight", tbl_x - 0.88, tbl_z - 0.18, y_override=tbl_top, rot=(0.0, 48.0, 0.0), scale=1.2)

    # 3. Overhead Hanging Lights
    sb.add_model("CP_CagedLight_1", "caged_hanging_light", 11.4, 2.2, y_override=ceil_y - 0.22, rot=(0.0, 15.0, 0.0), scale=1.0, emissive=0.65)
    sb.add_light("CP_CagedPoolLight_1", (11.4, ceil_y - 1.05, 2.2), (1.0, 0.78, 0.48), 3.6, 10.5, cast_shadows=False)
    sb.add_model("CP_HangingLamp_2", "hanging_industrial_lamp", 14.3, -3.5, y_override=ceil_y - 0.22, rot=(0.0, 0.0, 0.0), scale=1.0, emissive=0.55)
    sb.add_light("CP_HangingPoolLight_2", (14.3, ceil_y - 1.60, -3.5), (1.0, 0.80, 0.54), 3.2, 9.5, cast_shadows=False)

    # 4. Stocked Industrial Steel Shelves (loaded with survivor supplies so shelves look genuinely lived-in!)
    sb.add_model("CP_SteelShelf_1", "steel_frame_shelves_01", 16.55, 0.6, y_override=floor_top, rot=(0.0, -90.0, 0.0), scale=0.105, collider=True)
    sb.add_model("CP_SteelShelf_2", "steel_frame_shelves_01", 16.55, 2.2, y_override=floor_top, rot=(0.0, -90.0, 0.0), scale=0.105, collider=True)
    # Shelf levels for steel_frame_shelves_01 @ scale 0.105: ~0.46, 0.90, 1.34, 1.78 above floor_top
    shelf_items = [
        ("Shelf1_BoxA", "cardboard_box_01", 16.52, 0.35, floor_top + 0.48, 12.0, 0.85),
        ("Shelf1_AmmoA", "ammo_box", 16.50, 0.82, floor_top + 0.48, -25.0, 1.15),
        ("Shelf1_MedA", "medical_box", 16.52, 0.42, floor_top + 0.93, 8.0, 0.95),
        ("Shelf1_JerryA", "metal_jerrycan_green", 16.52, 0.88, floor_top + 0.93, -72.0, 0.82),
        ("Shelf1_CrateA", "wooden_crate_01", 16.52, 0.58, floor_top + 1.38, 4.0, 0.82),
        ("Shelf2_Propane", "propane_tank", 16.52, 1.95, floor_top + 0.48, 22.0, 0.78),
        ("Shelf2_BoxB", "cardboard_box_01", 16.52, 2.42, floor_top + 0.48, -14.0, 0.85),
        ("Shelf2_AmmoB", "ammo_box", 16.52, 2.02, floor_top + 0.93, 30.0, 1.15),
        ("Shelf2_Flash", "vintage_flashlight", 16.50, 2.38, floor_top + 0.93, -40.0, 1.25),
        ("Shelf2_BoxC", "cardboard_box_01", 16.52, 2.15, floor_top + 1.38, 18.0, 0.85),
    ]
    for tag, key, sx, sz, sy, yaw, sc in shelf_items:
        sb.add_model(tag, key, sx, sz, y_override=sy, rot=(0.0, yaw, 0.0), scale=sc)

    sb.add_model("CP_VintageCabinet", "vintage_cabinet_01", 16.65, -2.4, y_override=floor_top, rot=(0.0, -90.0, 0.0), scale=1.0, collider=True)
    sb.add_model("CP_StorageCart", "industrial_storage_cart", 14.6, 3.8, y_override=floor_top, rot=(0.0, -28.0, 0.0), scale=1.0, collider=True)
    sb.add_model("CP_MilCrate_1", "wooden_military_crate", 11.6, 4.9, y_override=floor_top, rot=(0.0, 12.0, 0.0), scale=1.1, collider=True)
    sb.add_model("CP_MilCrate_2", "wooden_military_crate", 11.7, 4.9, y_override=floor_top + 0.51, rot=(0.0, -8.0, 0.0), scale=1.0)
    sb.add_model("CP_WoodCrate_1", "wooden_crate_01", 13.4, 5.0, y_override=floor_top, rot=(0.0, -16.0, 0.0), scale=1.15)
    sb.add_model("CP_Cardboard_1", "cardboard_box_01", 13.4, 5.0, y_override=floor_top + 0.40, rot=(0.0, 22.0, 0.0), scale=1.1)
    sb.add_model("CP_Cardboard_2", "cardboard_box_01", 15.8, -6.2, y_override=floor_top, rot=(0.0, -35.0, 0.0), scale=1.2)
    sb.add_model("CP_Barrel_Int", "Barrel_01", 16.2, -6.9, y_override=floor_top, rot=(0.0, 42.0, 0.0), scale=1.05, collider=True)
    sb.add_model("CP_Propane_1", "propane_tank", 15.4, -7.1, y_override=floor_top, rot=(0.0, 18.0, 0.0), scale=1.15)
    sb.add_model("CP_Propane_2", "propane_tank", 10.1, -6.8, y_override=floor_top, rot=(0.0, -52.0, 0.0), scale=1.1)
    sb.add_model("CP_Jerrycan_Int", "metal_jerrycan_green", 11.4, -1.9, y_override=floor_top, rot=(0.0, 64.0, 0.0), scale=1.1)
    sb.add_model("CP_FireExtinguisher", "korean_fire_extinguisher_01", 8.45, 4.8, y_override=floor_top, rot=(0.0, 82.0, 0.0), scale=1.1)
    sb.add_model("CP_Bench_Int", "painted_wooden_bench", 9.6, 5.15, y_override=floor_top, rot=(0.0, 180.0, 0.0), scale=1.05)
    sb.add_model("CP_WetFloorSign", "WetFloorSign_01", 8.9, 0.3, y_override=floor_top, rot=(0.0, -42.0, 0.0), scale=1.15)
    sb.add_model("CP_WallClock", "vintage_telephone_wall_clock", 17.12, 2.45, y_override=2.45, rot=(0.0, -90.0, 0.0), scale=1.15)

    # 5. Sunbeam Dust Motes & Floating Spores inside the Checkpoint Window Shaft!
    sb.add_particles("CP_SunbeamDust_1", (10.2, 2.0, -3.6), 3, 22.0, (0.98, 0.88, 0.68), 0.055, 3.8, 0.14, 2.4)
    sb.add_particles("CP_SunbeamDust_2", (12.8, 2.2, -1.4), 3, 18.0, (0.94, 0.86, 0.72), 0.050, 4.2, 0.12, 2.8)


def build_flooded_avenue_props(sb: SceneBuilder) -> None:
    """Zone A: Flooded Quarantine Avenue — sunlit abandoned covered car, barriers, street lamps, clutter & decals."""
    # 1. HERO ABANDONED COVERED CAR positioned in golden afternoon sunlight over the flooded road basin!
    sb.add_model("Hero_CoveredCar", "covered_car", 0.55, 3.6, rot=(0.0, -24.0, 0.0), scale=1.12, sink=0.05, collider=True)

    # 2. Staggered Quarantine Concrete Road Barriers (100% flush seated on road/sidewalk, ZERO floating!)
    barriers = [
        ("RoadBarrier_1", "concrete_road_barrier", -3.8, 12.6, 12.0, 1.15),
        ("RoadBarrier_2", "concrete_road_barrier_02", -1.9, 13.1, -8.0, 1.10),
        ("RoadBarrier_3", "concrete_road_barrier", 2.9, 12.4, -22.0, 1.15),
        # Sunlit East Close-Up Hero PBR & Foliage Cluster (at x=5.1, z=10.6 -> catches direct golden raking light!)
        ("RoadBarrier_Closeup", "concrete_road_barrier_02", 5.05, 10.65, -52.0, 1.12),
        ("RoadBarrier_5", "concrete_road_barrier", -4.3, 7.6, 82.0, 1.12),
        ("RoadBarrier_6", "concrete_road_barrier", 3.5, -5.2, -32.0, 1.15),
        ("RoadBarrier_7", "concrete_road_barrier_02", -3.8, -8.8, 22.0, 1.12),
        ("RoadBarrier_8", "concrete_road_barrier", 1.8, -11.5, 8.0, 1.10),
    ]
    for tag, key, bx, bz, yaw, sc in barriers:
        sb.add_model(tag, key, bx, bz, rot=(0.0, yaw, 0.0), scale=sc, sink=0.05, collider=True)

    # 3. Street Lamps flanking the flooded boulevard
    lamps = [
        ("StreetLamp_W1", -5.9, 16.5, (0.0, 90.0, 0.0), 1.25),
        ("StreetLamp_W2", -6.0, 1.8, (5.0, 90.0, -4.0), 1.25),
        ("StreetLamp_W3", -6.0, -10.8, (0.0, 90.0, 0.0), 1.25),
        ("StreetLamp_E1", 5.9, 15.0, (0.0, -90.0, 0.0), 1.25),
        ("StreetLamp_E2", 5.8, -8.5, (-3.0, -90.0, 4.0), 1.25),
    ]
    for tag, lx, lz, rot, sc in lamps:
        sb.add_model(tag, "street_lamp_01", lx, lz, rot=rot, scale=sc, sink=0.04, collider=True)
    sb.add_light("CP_PorchEmergencyLight", (6.1, 3.05, 1.9), (0.98, 0.74, 0.42), 2.8, 9.5, flickers=True, cast_shadows=False)

    # 4. Quarantine Checkpoint Exterior Equipment & Street Clutter
    sb.add_model("QZ_Generator", "portable_generator", 5.65, 5.2, rot=(0.0, -68.0, 0.0), scale=1.22, collider=True)
    sb.add_model("QZ_ExtBarrel_1", "Barrel_01", 6.2, -5.2, rot=(0.0, 18.0, 0.0), scale=1.08, collider=True)
    sb.add_model("QZ_ExtBarrel_2", "Barrel_01", 5.55, -5.85, rot=(86.0, 42.0, 12.0), scale=1.05, sink=-0.28)
    sb.add_model("QZ_ExtBarrel_3", "Barrel_01", -5.2, 13.4, rot=(0.0, 12.0, 0.0), scale=1.08, collider=True)
    sb.add_model("QZ_ExtJerrycan", "metal_jerrycan_green", 5.9, 4.2, rot=(0.0, -30.0, 0.0), scale=1.12)
    sb.add_model("QZ_ExtPropane", "propane_tank", -5.6, 12.4, rot=(0.0, 44.0, 0.0), scale=1.18)
    sb.add_model("QZ_ExtCrate_1", "wooden_military_crate", 5.95, 12.2, rot=(0.0, -18.0, 0.0), scale=1.12, collider=True)
    sb.add_model("QZ_ExtCrate_2", "wooden_crate_01", 6.2, 13.4, rot=(0.0, -28.0, 0.0), scale=1.15)
    sb.add_model("QZ_ExtCart", "industrial_storage_cart", -5.7, -2.8, rot=(0.0, 74.0, 0.0), scale=1.05, collider=True)
    sb.add_model("QZ_StreetBench_W", "painted_wooden_bench", -6.3, 10.6, rot=(0.0, 88.0, 0.0), scale=1.15)
    sb.add_model("QZ_StreetBench_E", "painted_wooden_bench", 6.2, 18.2, rot=(0.0, -92.0, 0.0), scale=1.15)

    # Discarded weathered tires (kept cleanly away from moss decals so rubber stays authentic black!)
    for idx, (tx, tz, rot_xyz) in enumerate((
        (4.35, 11.45, (90.0, 18.0, 0.0)),   # Foreground of sunlit closeup cluster!
        (4.58, 11.20, (70.0, -38.0, 12.0)), # Leaning against closeup barrier!
        (-4.5, 14.0, (90.0, 22.0, 0.0)),
        (-2.8, -6.2, (90.0, 50.0, 0.0)),
        (4.8, -12.6, (90.0, 10.0, 0.0)),
    )):
        gy = sb.terrain.get_height_at(tx, tz)
        sb.add_model(f"Street_Tyre_{idx}", "old_tyre", tx, tz, y_override=gy + (0.09 if rot_xyz[0] > 80 else 0.27), rot=rot_xyz, scale=1.16)

    for idx, (bx, bz, yaw, sc) in enumerate((
        (-5.4, 14.2, 22.0, 1.15),
        (-5.8, 14.6, 110.0, 1.05),
        (5.6, 14.0, -40.0, 1.12),
        (6.0, 14.3, 65.0, 1.0),
        (-5.9, 4.4, 15.0, 1.18),
        (5.2, -3.6, 85.0, 1.08),
    )):
        sb.add_model(f"Street_Trashbag_{idx}", "trashbag", bx, bz, rot=(0.0, yaw, 0.0), scale=sc, sink=0.03)

    sb.add_model("Street_Cardboard_1", "cardboard_box_01", -6.1, 13.7, rot=(0.0, 32.0, 0.0), scale=1.2)
    sb.add_model("Street_Cardboard_2", "cardboard_box_01", 6.2, 13.2, rot=(0.0, -18.0, 0.0), scale=1.15)
    # Flush-seated cast-iron manhole covers on asphalt!
    sb.add_model("Street_Manhole_1", "water_manhole_cover", 0.9, 15.8, rot=(0.0, 18.0, 0.0), scale=1.25, sink=0.055)
    sb.add_model("Street_Manhole_2", "water_manhole_cover", -0.6, -1.8, rot=(0.0, 62.0, 0.0), scale=1.25, sink=0.055)

    # 5. Thin Conformal Ground Decals (0.34m vertical projection so they NEVER bleed onto props!)
    ground_decals = [
        ("RoadDecal_Crack1", DEC_CRACK, (0.2, 18.2), (5.5, 0.34, 5.5), 14.0, (1.0, 1.0, 1.0), 0.78),
        ("RoadDecal_Crack2", DEC_CRACK, (-2.2, 14.6), (4.8, 0.34, 4.8), 72.0, (1.0, 1.0, 1.0), 0.76),
        ("RoadDecal_Crack3", DEC_CRACK, (2.4, 10.2), (5.0, 0.34, 5.0), 38.0, (1.0, 1.0, 1.0), 0.72),
        ("RoadDecal_Crack4", DEC_CRACK, (-0.5, -13.2), (5.4, 0.34, 5.4), 108.0, (1.0, 1.0, 1.0), 0.78),
        ("RoadDecal_Moss1", DEC_MOSS, (-5.4, 15.5), (3.8, 0.30, 3.8), 85.0, MOSS_TINT, 0.62),
        ("RoadDecal_Moss2", DEC_MOSS, (5.5, 6.2), (3.4, 0.30, 3.4), 142.0, MOSS_TINT, 0.60),
        ("RoadDecal_Moss3", DEC_MOSS, (5.4, -2.2), (3.8, 0.30, 3.8), 55.0, MOSS_TINT, 0.62),
        ("RoadDecal_Moss4", DEC_MOSS, (-5.5, -7.4), (4.0, 0.30, 4.0), 115.0, MOSS_TINT, 0.64),
        ("RoadDecal_Leaves1", DEC_LEAVES, (3.2, 17.5), (5.2, 0.34, 5.2), 32.0, (0.95, 0.90, 0.82), 0.80),
        ("RoadDecal_Leaves2", DEC_LEAVES, (-3.6, 11.4), (4.6, 0.34, 4.6), 94.0, (0.95, 0.90, 0.82), 0.78),
        ("RoadDecal_Leaves3", DEC_LEAVES, (4.8, 2.2), (4.2, 0.34, 4.2), 160.0, (0.95, 0.90, 0.82), 0.75),
        ("RoadDecal_Leaves4", DEC_LEAVES, (-4.2, -12.0), (5.0, 0.34, 5.0), 48.0, (0.95, 0.90, 0.82), 0.78),
        ("RoadDecal_Leaves5", DEC_LEAVES, (0.8, 20.6), (4.8, 0.34, 4.8), 12.0, (0.95, 0.90, 0.82), 0.76),
    ]
    for tag, tex, (dx, dz), sz, yaw, col, op in ground_decals:
        dy = sb.terrain.get_height_at(dx, dz)
        sb.add_decal(tag, tex, (dx, dy, dz), sz, rot=(0.0, yaw, 0.0), color=col, opacity=op, project_forward=False)

    # 6. SUNLIT HERO CLOSE-UP PBR + FOLIAGE MICRO-CLUSTER (at x=4.6..6.3, z=9.8..11.8 for 05_closeup_pbr_foliage!)
    sb.add_model("Closeup_Boulder", "boulder_01", 6.15, 9.85, rot=(0.0, -48.0, 0.0), scale=0.82, sink=0.16)
    sb.add_model("Closeup_Jerrycan", "metal_jerrycan_green", 5.55, 11.45, rot=(0.0, -35.0, 0.0), scale=1.12, sink=0.02)
    sb.add_model("Closeup_Fern1", "fern_02", 4.95, 9.95, rot=(0.0, 28.0, 0.0), scale=1.55, sink=0.02)
    sb.add_model("Closeup_Fern2", "fern_02", 5.85, 10.95, rot=(0.0, 145.0, 0.0), scale=1.65, sink=0.02)
    sb.add_model("Closeup_FernFront1", "fern_02", 4.15, 11.75, rot=(0.0, 62.0, 0.0), scale=1.35, sink=0.02)
    sb.add_model("Closeup_FernFront2", "fern_02", 5.15, 11.75, rot=(0.0, -28.0, 0.0), scale=1.45, sink=0.02)
    sb.add_model("Closeup_Shrub1", "shrub_03", 5.85, 10.35, rot=(0.0, 72.0, 0.0), scale=2.45, sink=0.02)
    sb.add_model("Closeup_ShrubFront", "shrub_03", 4.65, 11.65, rot=(0.0, 128.0, 0.0), scale=2.15, sink=0.02)
    sb.add_model("Closeup_Sapling", "fir_sapling", 6.35, 9.45, rot=(0.0, 32.0, 0.0), scale=1.75, sink=0.03)
    sb.add_model("Closeup_Weed1", "weed_plant_02", 4.45, 10.55, rot=(0.0, 18.0, 0.0), scale=2.6, sink=0.01)
    sb.add_model("Closeup_Weed2", "weed_plant_02", 4.85, 11.35, rot=(0.0, 112.0, 0.0), scale=2.5, sink=0.01)
    sb.add_model("Closeup_Moss1", "moss_01", 4.65, 10.85, rot=(0.0, 45.0, 0.0), scale=4.8, sink=0.01)
    sb.add_model("Closeup_Bark", "bark_debris_01", 4.55, 10.10, rot=(0.0, 66.0, 0.0), scale=1.25, sink=0.02)
    # Photorealistic 3D ferns framing the Checkpoint entrance step (replaces low-poly foliage cards!)
    sb.add_model("CP_StepFern1", "fern_02", 6.55, 3.65, rot=(0.0, 42.0, 0.0), scale=1.25, sink=0.02)
    sb.add_model("CP_StepFern2", "fern_02", 6.55, 0.25, rot=(0.0, 130.0, 0.0), scale=1.35, sink=0.02)
    sb.add_model("CP_StepShrub", "shrub_03", 6.65, -0.55, rot=(0.0, 84.0, 0.0), scale=2.0, sink=0.02)
    sb.add_model("CP_WinFern", "fern_02", 6.75, -2.6, rot=(0.0, 18.0, 0.0), scale=1.50, sink=0.02)


def build_overgrown_courtyard_and_nature(sb: SceneBuilder) -> None:
    """Zone C: Overgrown Ruined Courtyard behind the overpass & lush 3D nature reclamation."""
    sb.add_box("CY_RuinedWall_W", (-9.2, 1.85, -24.5), (0.75, 3.6, 8.5), MAT_MOSS_BRICK, triplanar_scale=0.42)
    sb.add_box("CY_RuinedWall_Back", (-2.5, 2.25, -31.0), (13.5, 4.4, 0.85), MAT_BROKEN_BRICK, triplanar_scale=0.42)
    sb.add_box("CY_RuinedWall_BackTop", (-4.8, 4.85, -31.0), (6.4, 1.4, 0.82), MAT_MOSS_BRICK, triplanar_scale=0.44)
    sb.add_box("CY_RuinedWall_E", (9.6, 1.65, -25.0), (0.75, 3.2, 9.0), MAT_MOSS_CONC, triplanar_scale=0.40)
    sb.add_box("CY_BrokenPillar_1", (-4.2, 2.1, -22.5), (0.95, 4.1, 0.95), MAT_CRACK_CONC, triplanar_scale=0.42)
    sb.add_box("CY_BrokenPillar_2", (3.8, 1.65, -23.0), (0.95, 3.2, 0.95), MAT_MOSS_CONC, rot=(0.0, 0.0, 8.0), triplanar_scale=0.42)
    sb.add_decal("CY_BackLeak", DEC_LEAK, (-2.5, 2.8, -30.52), (5.5, 3.6, 0.8), rot=(0.0, 0.0, 0.0), opacity=0.78, project_forward=True)
    sb.add_decal("CY_BackMoss", DEC_MOSS, (-2.5, 1.2, -30.52), (5.0, 2.2, 0.8), rot=(0.0, 0.0, 0.0), color=MOSS_TINT, opacity=0.68, project_forward=True)

    # Hero deadwood, stumps, roots, rock faces & boulders
    sb.add_model("CY_DeadTrunk_Hero", "dead_tree_trunk_02", -1.4, -22.8, rot=(4.0, 32.0, -6.0), scale=1.55, sink=0.22)
    sb.add_model("CY_DeadTrunk_2", "dead_tree_trunk", 5.4, -20.5, rot=(0.0, -48.0, 0.0), scale=1.45, sink=0.08)
    sb.add_model("CY_TreeStump_1", "tree_stump_01", -6.2, -21.0, rot=(0.0, 22.0, 0.0), scale=1.35, sink=0.14)
    sb.add_model("CY_TreeStump_2", "tree_stump_01", 7.2, -27.5, rot=(0.0, 145.0, 0.0), scale=1.25, sink=0.14)
    sb.add_model("CY_RootCluster_1", "root_cluster_01", -7.4, -27.2, rot=(0.0, 40.0, 0.0), scale=1.15, sink=0.12)
    sb.add_model("CY_RockFace_N", "rock_face_01", 7.5, -32.0, rot=(0.0, -35.0, 0.0), scale=1.65, sink=0.35)
    sb.add_model("CY_RockFace_W", "rock_face_01", -15.5, -24.0, rot=(0.0, 58.0, 0.0), scale=1.85, sink=0.40)

    # Lush foliage & boulders right outside the Checkpoint North Rear Exit (visible through doorway in 04_sheltered_interior!)
    sb.add_model("CP_RearSapling1", "fir_sapling", 11.4, -11.4, rot=(0.0, 35.0, 0.0), scale=2.6, sink=0.04)
    sb.add_model("CP_RearSapling2", "pine_sapling_small", 13.8, -12.8, rot=(0.0, 122.0, 0.0), scale=2.7, sink=0.04)
    sb.add_model("CP_RearBush1", "shrub_02", 12.6, -10.8, rot=(0.0, 74.0, 0.0), scale=1.25, sink=0.04)
    sb.add_model("CP_RearBoulder", "boulder_01", 10.6, -12.6, rot=(0.0, 40.0, 0.0), scale=1.35, sink=0.22)

    boulders = [
        ("Boulder_CY1", "boulder_01", -3.2, -24.5, 18.0, 1.35),
        ("Boulder_CY2", "boulder_01", 2.8, -25.8, 125.0, 1.50),
        ("Boulder_CY3", "rock_moss_set_01", -6.8, -19.2, 44.0, 1.15),
        ("Boulder_CY4", "rock_moss_set_02", 6.2, -23.5, 92.0, 1.15),
        ("Boulder_OV_W", "boulder_01", -5.8, -12.6, 65.0, 1.25),
        ("Boulder_OV_E", "boulder_01", 6.4, -12.4, 210.0, 1.18),
        ("Boulder_Emb_W1", "rock_moss_set_01", -12.5, 19.5, 32.0, 1.35),
        ("Boulder_Emb_E1", "rock_moss_set_02", 14.5, 25.5, 140.0, 1.35),
        ("Boulder_Emb_SW", "boulder_01", -8.8, 22.0, 88.0, 1.45),
    ]
    for tag, key, bx, bz, yaw, sc in boulders:
        sb.add_model(tag, key, bx, bz, rot=(0.0, yaw, 0.0), scale=sc, sink=0.22)

    rng = random.Random(2026)
    hero_plants: list[tuple[str, float, float, float]] = [
        # West sidewalk & W1/W2 wall bases
        ("fern_02", -6.4, 15.6, 1.45), ("shrub_03", -6.8, 13.8, 2.3), ("fern_02", -6.2, 11.8, 1.45),
        ("shrub_02", -7.2, 5.2, 1.05), ("fern_02", -6.0, 3.1, 1.35), ("shrub_03", -6.4, 0.5, 2.2),
        ("fern_02", -6.3, -2.0, 1.45), ("shrub_03", -6.6, -5.8, 2.3), ("pine_sapling_small", -7.0, -11.5, 1.85),
        ("fir_sapling", -7.4, 17.5, 2.15), ("shrub_02", -8.5, 19.5, 1.25), ("fern_02", -5.8, 18.8, 1.55),
        # East sidewalk, checkpoint flanks & E2 ruin base
        ("fern_02", 6.4, 19.5, 1.45), ("shrub_03", 6.8, 16.5, 2.3), ("fern_02", 6.5, 13.8, 1.4),
        ("shrub_02", 7.1, 9.2, 0.95), ("fern_02", 6.6, 6.2, 1.45), ("shrub_03", 6.4, -4.6, 2.3),
        ("fern_02", 6.3, -7.2, 1.5), ("fir_sapling", 6.8, -10.5, 1.95), ("pine_sapling_small", 7.6, -13.2, 2.05),
        # Asphalt crack weeds & moss poking through road edges & barriers
        ("weed_plant_02", -3.4, 12.2, 2.3), ("weed_plant_02", 2.6, 12.0, 2.1), ("weed_plant_02", -4.1, 6.6, 2.4),
        ("weed_plant_02", 4.1, 8.8, 2.2), ("weed_plant_02", -3.8, -8.1, 2.4), ("weed_plant_02", 3.2, -4.6, 2.2),
        ("moss_01", -3.8, 12.9, 4.5), ("moss_01", 3.1, 12.4, 4.2), ("moss_01", -4.3, 7.2, 4.8),
        ("dry_branches_medium_01", -4.8, 16.2, 1.25), ("dry_branches_medium_01", 5.2, -9.4, 1.35),
        ("bark_debris_01", -1.8, -21.2, 1.4), ("bark_debris_01", 3.6, -21.8, 1.3),
        # Dense North Overgrown Courtyard
        ("fir_sapling", -4.8, -19.5, 2.15), ("pine_sapling_small", 3.5, -19.2, 2.10),
        ("shrub_02", -7.5, -22.5, 1.30), ("shrub_02", 5.8, -24.5, 1.25),
        ("shrub_03", -2.5, -20.5, 2.5), ("shrub_03", 1.6, -24.0, 2.6), ("shrub_03", -5.2, -27.5, 2.5),
        ("fern_02", -0.8, -19.5, 1.65), ("fern_02", 2.4, -20.8, 1.60), ("fern_02", -3.8, -25.8, 1.70),
        ("fern_02", 4.4, -27.0, 1.60), ("fern_02", 0.2, -28.2, 1.75),
        ("fir_sapling", -8.2, -29.0, 2.45), ("pine_sapling_small", 4.8, -29.5, 2.50),
        ("fir_sapling", 0.4, -33.5, 2.75), ("pine_sapling_small", -5.5, -34.0, 2.60),
    ]
    for idx, (mkey, px, pz, sc) in enumerate(hero_plants):
        yaw = rng.uniform(0.0, 360.0)
        sb.add_model(f"HeroPlant_{idx}_{mkey}", mkey, px, pz, rot=(0.0, yaw, 0.0), scale=sc, sink=0.03)


def generate_foliage_sidecar(terrain: TerrainBuilder, path: Path) -> int:
    """Generate ~3,600 moody Pacific Northwest evergreen conifer trees & saplings blanketing the
    360-degree surrounding forested hills — keeping foreground urban streets 100% free of low-poly
    procedural grass cards (urban streets use high-detail 3D photogrammetry plants instead!)."""
    rng = random.Random(4049)
    instances: list[tuple[float, float, float, float, float, int, float, float, float]] = []

    # 1. Midground North Overgrown Courtyard pine saplings (behind the overpass, z < -19)
    for _ in range(900):
        x = rng.uniform(-28.0, 28.0)
        z = rng.uniform(-44.0, -19.5)
        y = terrain.get_height_at(x, z)
        if y < 0.20:
            continue
        # Leave central ruined courtyard plaza sightline open around the fallen dead tree
        if abs(x) < 6.0 and -28.0 <= z <= -19.5:
            continue
        roll = rng.random()
        if roll < 0.55:
            ftype = 4  # Pine Sapling
            sc = rng.uniform(0.85, 1.45)
        else:
            ftype = 5  # Tall Forest Pine
            sc = rng.uniform(0.95, 1.55)
        col = (rng.uniform(0.08, 0.14), rng.uniform(0.16, 0.25), rng.uniform(0.08, 0.13))
        instances.append((x, y - 0.06, z, sc, rng.uniform(0.0, 6.283), ftype, col[0], col[1], col[2]))
        if len(instances) >= 240:
            break

    # 2. Towering Pacific Northwest Evergreen Pine Forest Blanketing ALL Surrounding Mountain Ridges!
    for _ in range(9000):
        x = rng.uniform(-85.0, 85.0)
        z = rng.uniform(-85.0, 85.0)
        # Keep the entire urban avenue, ruins & checkpoint zone strictly clear (no low-poly cards in city!)
        if -18.5 <= x <= 19.5 and -20.5 <= z <= 27.5:
            continue
        # Keep elevated overview camera at (-1.8, 26.5, 29.0) & player south entry clear!
        if math.hypot(x - (-1.8), z - 29.0) < 12.5:
            continue
        if abs(x) < 9.5 and z > 20.0:
            continue
        y = terrain.get_height_at(x, z)
        if y < 0.35:
            continue
        roll = rng.random()
        if roll < 0.84:
            ftype = 5  # Tall Forest Pine (crisp realistic conifer silhouette!)
            sc = rng.uniform(1.15, 2.35)
            col = (rng.uniform(0.07, 0.13), rng.uniform(0.14, 0.24), rng.uniform(0.07, 0.12))
        else:
            ftype = 4  # Pine Sapling understory
            sc = rng.uniform(0.95, 1.65)
            col = (rng.uniform(0.09, 0.15), rng.uniform(0.18, 0.27), rng.uniform(0.08, 0.13))
        instances.append((x, y - 0.12, z, sc, rng.uniform(0.0, 6.283), ftype, col[0], col[1], col[2]))
        if len(instances) >= 3600:
            break

    lines = [f"HELA_FOLIAGE_V1 {len(instances)}"]
    for inst in instances:
        lines.append(
            f"{inst[0]:.3f} {inst[1]:.3f} {inst[2]:.3f} {inst[3]:.3f} {inst[4]:.3f} {inst[5]} "
            f"{inst[6]:.3f} {inst[7]:.3f} {inst[8]:.3f}"
        )
    path.write_text("\n".join(lines) + "\n", encoding="utf-8")
    return len(instances)


def write_viewpoints(path: Path) -> None:
    data = {
        "scene": "assets/scenes/tlou_showcase.hela",
        "description": "Curated 6-angle TLOU visual capability showcase camera poses (Polished Pass 3)",
        "viewpoints": [
            {
                "id": "01_wide_establishing",
                "category": "wide_establishing",
                "description": "Wide establishing vista down the flooded Q.Z. Sector 04 avenue toward abandoned car, brick ruins, checkpoint, collapsed overpass with exposed steel girders & evergreen pine ridges.",
                "position": [0.4, 2.35, 21.8],
                "look_at": [0.2, 2.1, -6.0],
            },
            {
                "id": "02_flooded_reflections",
                "category": "flooded_reflections",
                "description": "Low water-skimming angle across the glossy dark rainwater pool showcasing HDRI sky reflections, abandoned covered car, collapsed overpass & moody pine forest.",
                "position": [-2.2, 0.92, 11.2],
                "look_at": [1.4, 1.45, -3.5],
            },
            {
                "id": "03_light_shadow_transition",
                "category": "light_shadow_transition",
                "description": "Exterior-to-interior Q.Z. Checkpoint threshold framing the unobstructed weathered Q.Z. SECTOR 04 wall stencil, corrugated awning, 3D ferns & warm firelit interior.",
                "position": [3.2, 1.85, 4.6],
                "look_at": [10.2, 1.65, 1.0],
            },
            {
                "id": "04_sheltered_interior",
                "category": "sheltered_interior",
                "description": "Inside the sheltered concrete Q.Z. Checkpoint showing LightProbeVolume darkening, skylight & window sunbeams, glowing burn barrel, stocked shelves & cluttered survivor workbench.",
                "position": [9.4, 1.90, 3.6],
                "look_at": [13.8, 1.35, -3.4],
            },
            {
                "id": "05_closeup_pbr_foliage",
                "category": "closeup_pbr_foliage",
                "description": "Sun-kissed close-up of weathered concrete road barrier, black tyres, mossy boulder, military crate, jerrycan, ornate iron gate & lush 3D ferns/shrubs/weeds.",
                "position": [3.0, 1.12, 13.0],
                "look_at": [5.25, 0.65, 10.65],
            },
            {
                "id": "06_elevated_overview",
                "category": "elevated_overview",
                "description": "High aerial crane shot revealing the complete multi-zone reclaimed avenue, glossy flooded basin, collapsed overpass, checkpoint & dense 360-degree Pacific Northwest pine forest.",
                "position": [-1.8, 26.5, 29.0],
                "look_at": [1.2, 1.5, -8.0],
            },
        ],
    }
    path.write_text(json.dumps(data, indent=2) + "\n", encoding="utf-8")


def main() -> int:
    bounds = json.loads(BOUNDS_PATH.read_text(encoding="utf-8"))
    terrain = TerrainBuilder()
    sb = SceneBuilder(terrain, bounds)

    # Spawn cleanly on the dry wet-asphalt south avenue entry (2.7m behind Camera 01 so vista stays pure!)
    sb.add_player(-0.3, 24.5, yaw_deg=0.0)
    sb.add_post_process()

    build_ruined_urban_buildings(sb)
    build_collapsed_overpass(sb)
    build_sheltered_checkpoint(sb)
    build_flooded_avenue_props(sb)
    build_overgrown_courtyard_and_nature(sb)

    SCENES_DIR.mkdir(parents=True, exist_ok=True)
    sb.write_hela(SCENE_PATH)
    terrain.save_paint(PAINT_PATH)
    fol_count = generate_foliage_sidecar(terrain, FOLIAGE_PATH)
    write_viewpoints(VIEWPOINTS_PATH)

    print(f"Built {SCENE_PATH} with {len(sb.entities)} entities!", flush=True)
    print(f"Built {PAINT_PATH} ({PAINT_PATH.stat().st_size} bytes)!", flush=True)
    print(f"Built {FOLIAGE_PATH} ({fol_count} foliage instances)!", flush=True)
    print(f"Built {VIEWPOINTS_PATH} (6 curated camera viewpoints)!", flush=True)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
