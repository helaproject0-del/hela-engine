#!/usr/bin/env python3
"""Generate photorealistic TLOU alpha decals, packed RGB ORM textures, and .hela_mat PBR material library."""

from __future__ import annotations

import math
from pathlib import Path
import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

REPO_ROOT = Path(__file__).resolve().parents[1]
ASSETS_DIR = REPO_ROOT / "assets"
POLY_TEX_DIR = ASSETS_DIR / "textures" / "polyhaven"
DECAL_DIR = ASSETS_DIR / "textures" / "tlou_showcase" / "decals"
ORM_DIR = ASSETS_DIR / "textures" / "tlou_showcase" / "orm"
MAT_DIR = ASSETS_DIR / "materials" / "tlou_showcase"


def value_noise_2d(h: int, w: int, grid_y: int, grid_x: int, seed: int) -> np.ndarray:
    rng = np.random.default_rng(seed)
    grid = rng.random((grid_y + 1, grid_x + 1), dtype=np.float32)
    ys = np.linspace(0, grid_y, h, endpoint=False, dtype=np.float32)
    xs = np.linspace(0, grid_x, w, endpoint=False, dtype=np.float32)
    y0 = np.floor(ys).astype(np.int32)
    x0 = np.floor(xs).astype(np.int32)
    fy = ys - y0
    fx = xs - x0
    fy = fy * fy * (3.0 - 2.0 * fy)
    fx = fx * fx * (3.0 - 2.0 * fx)
    c00 = grid[y0[:, None], x0[None, :]]
    c10 = grid[y0[:, None], x0[None, :] + 1]
    c01 = grid[y0[:, None] + 1, x0[None, :]]
    c11 = grid[y0[:, None] + 1, x0[None, :] + 1]
    top = c00 * (1.0 - fx[None, :]) + c10 * fx[None, :]
    bot = c01 * (1.0 - fx[None, :]) + c11 * fx[None, :]
    return top * (1.0 - fy[:, None]) + bot * fy[:, None]


def fbm_2d(h: int, w: int, octaves: int = 5, base_freq: int = 4, seed: int = 101) -> np.ndarray:
    total = np.zeros((h, w), dtype=np.float32)
    amp = 0.5
    norm = 0.0
    freq = base_freq
    for i in range(octaves):
        total += amp * value_noise_2d(h, w, freq, freq, seed + i * 37)
        norm += amp
        amp *= 0.5
        freq *= 2
    return total / max(norm, 1e-6)


def load_rgb_resized(path: Path, size: int = 1024) -> np.ndarray:
    with Image.open(path) as im:
        im = im.convert("RGB").resize((size, size), Image.Resampling.LANCZOS)
        return np.asarray(im, dtype=np.float32) / 255.0


def generate_decals() -> None:
    DECAL_DIR.mkdir(parents=True, exist_ok=True)
    S = 1024
    yy, xx = np.mgrid[0:S, 0:S].astype(np.float32)
    u = xx / (S - 1)
    v = yy / (S - 1)
    du = (u - 0.5) * 2.0
    dv = (v - 0.5) * 2.0
    rad = np.sqrt(du * du + dv * dv)

    # 1. Moss Overgrowth Decal (photogrammetry moss/forest pigment + organic creeping tendrils)
    moss_src = load_rgb_resized(POLY_TEX_DIR / "concrete_moss" / "concrete_moss_diff.jpg", S)
    forest_src = load_rgb_resized(POLY_TEX_DIR / "forest_ground_04" / "forest_ground_04_diff.jpg", S)
    n1 = fbm_2d(S, S, octaves=6, base_freq=5, seed=11)
    n2 = fbm_2d(S, S, octaves=5, base_freq=10, seed=29)
    # Shift toward lush dark damp TLOU moss olive-emerald tones
    moss_rgb = 0.55 * moss_src + 0.45 * forest_src
    moss_rgb[:, :, 0] *= 0.62
    moss_rgb[:, :, 1] *= 0.92
    moss_rgb[:, :, 2] *= 0.48
    moss_rgb *= (0.72 + 0.48 * n2[:, :, None])
    edge_falloff = np.clip(1.0 - (rad / 0.92) ** 2.1, 0.0, 1.0)
    alpha = np.clip((edge_falloff * 1.15 + (n1 - 0.48) * 1.45) * 1.6 - 0.32, 0.0, 1.0)
    alpha *= np.clip((0.96 - rad) * 6.0, 0.0, 1.0)
    rgba = np.dstack([np.clip(moss_rgb * 255, 0, 255), np.clip(alpha * 255, 0, 255)]).astype(np.uint8)
    Image.fromarray(rgba, mode="RGBA").save(DECAL_DIR / "moss_overgrowth_decal.png")

    # 2. Water Stain & Rust Leak Decal (vertical wall streaks running down from top edge)
    rust_src = load_rgb_resized(POLY_TEX_DIR / "rusty_corrugated_iron" / "rusty_corrugated_iron_diff.jpg", S)
    streak_horiz = value_noise_2d(S, S, 4, 34, seed=41) * 0.65 + value_noise_2d(S, S, 8, 72, seed=53) * 0.35
    streak_break = fbm_2d(S, S, octaves=5, base_freq=6, seed=67)
    # Top-heavy drip envelope (v=0 is top, v=1 is bottom)
    drip_len = 0.35 + 0.58 * streak_horiz
    vert_mask = np.clip((drip_len - v) / np.maximum(drip_len, 0.05), 0.0, 1.0) ** 0.75
    top_fade = np.clip(v * 14.0, 0.0, 1.0)
    side_fade = np.clip(1.0 - (np.abs(du) / 0.92) ** 3.0, 0.0, 1.0)
    leak_alpha = np.clip((streak_horiz * 1.15 - 0.28) * vert_mask * top_fade * side_fade * (0.65 + 0.7 * streak_break), 0.0, 1.0)
    # Dark damp concrete water + rust undertones
    leak_rgb = np.zeros((S, S, 3), dtype=np.float32)
    leak_rgb[:, :, 0] = 0.14 + 0.18 * rust_src[:, :, 0]
    leak_rgb[:, :, 1] = 0.13 + 0.12 * rust_src[:, :, 1]
    leak_rgb[:, :, 2] = 0.10 + 0.08 * rust_src[:, :, 2]
    rgba = np.dstack([np.clip(leak_rgb * 255, 0, 255), np.clip(leak_alpha * 235, 0, 255)]).astype(np.uint8)
    Image.fromarray(rgba, mode="RGBA").save(DECAL_DIR / "water_stain_leak_decal.png")

    # 3. Asphalt Crack & Oil Grime Decal
    mud_src = load_rgb_resized(POLY_TEX_DIR / "brown_mud_leaves_01" / "brown_mud_leaves_01_diff.jpg", S)
    grime_n = fbm_2d(S, S, octaves=6, base_freq=5, seed=83)
    # Branching ridge cracks from abs(noise - 0.5)
    ridge1 = 1.0 - np.clip(np.abs(fbm_2d(S, S, octaves=5, base_freq=4, seed=97) - 0.5) * 26.0, 0.0, 1.0)
    ridge2 = 1.0 - np.clip(np.abs(fbm_2d(S, S, octaves=5, base_freq=9, seed=113) - 0.5) * 32.0, 0.0, 1.0)
    crack_mask = np.maximum(ridge1, ridge2 * 0.7) * np.clip(1.0 - rad / 0.90, 0.0, 1.0)
    puddle_grime = np.clip((1.0 - (rad / 0.88) ** 1.8) * (grime_n * 1.4 - 0.25), 0.0, 1.0)
    grime_alpha = np.clip(np.maximum(crack_mask * 0.95, puddle_grime * 0.78), 0.0, 1.0)
    grime_alpha *= np.clip((0.96 - rad) * 8.0, 0.0, 1.0)
    grime_rgb = mud_src * 0.36
    grime_rgb = grime_rgb * (1.0 - crack_mask[:, :, None] * 0.75) + np.array([0.04, 0.04, 0.045])[None, None, :] * (crack_mask[:, :, None] * 0.75)
    rgba = np.dstack([np.clip(grime_rgb * 255, 0, 255), np.clip(grime_alpha * 245, 0, 255)]).astype(np.uint8)
    Image.fromarray(rgba, mode="RGBA").save(DECAL_DIR / "asphalt_crack_grime_decal.png")

    # 4. Fallen Wet Leaves & Humus Debris Scatter Decal
    leaf_n = fbm_2d(S, S, octaves=6, base_freq=7, seed=131)
    leaf_detail = fbm_2d(S, S, octaves=4, base_freq=18, seed=149)
    leaf_alpha = np.clip(((1.0 - (rad / 0.92) ** 2.0) * 1.1 + (leaf_n - 0.45) * 1.6) * (0.55 + 0.65 * leaf_detail) - 0.28, 0.0, 1.0)
    leaf_alpha *= np.clip((0.97 - rad) * 8.0, 0.0, 1.0)
    leaf_rgb = mud_src * np.array([0.92, 0.84, 0.68])[None, None, :]
    rgba = np.dstack([np.clip(leaf_rgb * 255, 0, 255), np.clip(leaf_alpha * 250, 0, 255)]).astype(np.uint8)
    Image.fromarray(rgba, mode="RGBA").save(DECAL_DIR / "fallen_leaves_decal.png")

    # 5. Weathered Quarantine Zone Stencil Warning Decal (TLOU Q.Z. vibe!)
    canvas = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    draw = ImageDraw.Draw(canvas)
    # Weathered hazard chevron bars top & bottom
    stripe_color = (196, 152, 46, 220)
    dark_color = (26, 24, 22, 210)
    draw.rectangle([90, 140, 934, 200], fill=dark_color)
    draw.rectangle([90, 824, 934, 884], fill=dark_color)
    for sx in range(60, 960, 72):
        draw.polygon([(sx, 200), (sx + 36, 200), (sx + 68, 140), (sx + 32, 140)], fill=stripe_color)
        draw.polygon([(sx, 884), (sx + 36, 884), (sx + 68, 824), (sx + 32, 824)], fill=stripe_color)
    # Outer weathered border
    draw.rectangle([90, 220, 934, 804], outline=(210, 198, 172, 205), width=10)
    # Try Windows bold condensed font, fallback safely
    font_big = None
    font_med = None
    font_sm = None
    for fpath in (
        "C:/Windows/Fonts/impact.ttf",
        "C:/Windows/Fonts/arialbd.ttf",
        "C:/Windows/Fonts/consolab.ttf",
    ):
        if Path(fpath).is_file():
            font_big = ImageFont.truetype(fpath, 148)
            font_med = ImageFont.truetype(fpath, 82)
            font_sm = ImageFont.truetype(fpath, 54)
            break
    if font_big is None:
        font_big = ImageFont.load_default()
        font_med = font_big
        font_sm = font_big

    draw.text((512, 345), "Q.Z. SECTOR 04", fill=(215, 204, 176, 228), font=font_big, anchor="mm")
    draw.text((512, 515), "QUARANTINE CHECKPOINT", fill=(198, 154, 48, 225), font=font_med, anchor="mm")
    draw.text((512, 650), "AUTHORIZED PERSONNEL ONLY", fill=(205, 196, 172, 205), font=font_sm, anchor="mm")
    draw.text((512, 730), "CURFEW 19:00 - 06:00", fill=(185, 72, 48, 215), font=font_sm, anchor="mm")

    # Apply realistic chipped paint / weathering wear using FBM noise + slight blur
    canvas = canvas.filter(ImageFilter.GaussianBlur(radius=0.8))
    arr = np.asarray(canvas, dtype=np.float32)
    wear = fbm_2d(S, S, octaves=6, base_freq=8, seed=211)
    drip_wear = value_noise_2d(S, S, 6, 48, seed=223)
    chip_mask = np.clip((wear * 1.45 + drip_wear * 0.35 - 0.42) * 2.2, 0.0, 1.0)
    # Darken & desaturate aged paint slightly
    arr[:, :, :3] *= (0.70 + 0.30 * wear[:, :, None])
    arr[:, :, 3] *= chip_mask * 0.88
    Image.fromarray(np.clip(arr, 0, 255).astype(np.uint8), mode="RGBA").save(DECAL_DIR / "quarantine_stencil_decal.png")
    print(f"Generated 5 photorealistic RGBA decals in {DECAL_DIR}", flush=True)


def ensure_orm_map(tex_dir_name: str, metallic_const: float = 0.0) -> str:
    """Return relative assets/ path to a 3-channel RGB ORM map (creating one from _rough.jpg if _arm.jpg absent)."""
    src_dir = POLY_TEX_DIR / tex_dir_name
    arm_cand = src_dir / f"{tex_dir_name}_arm.jpg"
    if arm_cand.is_file():
        return str(arm_cand.relative_to(REPO_ROOT)).replace("\\", "/")

    rough_cand = src_dir / f"{tex_dir_name}_rough.jpg"
    ORM_DIR.mkdir(parents=True, exist_ok=True)
    out_orm = ORM_DIR / f"{tex_dir_name}_orm.png"

    with Image.open(rough_cand) as im:
        gray = im.convert("L")
        if max(gray.size) > 2048:
            gray = gray.resize((2048, 2048), Image.Resampling.LANCZOS)
        r_arr = np.asarray(gray, dtype=np.uint8)

    # Derive subtle AO micro-contrast from roughness & pack RGB = (AO, Roughness, Metallic)
    h, w = r_arr.shape
    ao_arr = np.clip(255.0 - (r_arr.astype(np.float32) * 0.18), 185, 255).astype(np.uint8)
    met_arr = np.full((h, w), int(round(metallic_const * 255.0)), dtype=np.uint8)
    orm_rgb = np.dstack([ao_arr, r_arr, met_arr])
    Image.fromarray(orm_rgb, mode="RGB").save(out_orm, optimize=True)
    return str(out_orm.relative_to(REPO_ROOT)).replace("\\", "/")


def write_materials() -> None:
    MAT_DIR.mkdir(parents=True, exist_ok=True)

    # (filename, display_name, tex_dir, base_color, metallic, roughness, uv_scale, triplanar, tri_scale)
    specs = [
        ("wet_asphalt.hela_mat", "TLOU Wet Asphalt", "asphalt_04", (0.58, 0.59, 0.61), 0.0, 0.36, (1.0, 1.0), 1, 0.28),
        ("worn_asphalt.hela_mat", "TLOU Worn Asphalt", "worn_asphalt", (0.64, 0.64, 0.63), 0.0, 0.58, (1.0, 1.0), 1, 0.32),
        ("mossy_concrete.hela_mat", "TLOU Mossy Concrete", "concrete_moss", (0.74, 0.76, 0.70), 0.0, 0.84, (1.0, 1.0), 1, 0.38),
        ("cracked_concrete.hela_mat", "TLOU Cracked Concrete", "cracked_concrete", (0.68, 0.67, 0.64), 0.0, 0.82, (1.0, 1.0), 1, 0.36),
        ("damaged_concrete_floor.hela_mat", "TLOU Damaged Concrete Floor", "concrete_floor_damaged_01", (0.66, 0.65, 0.61), 0.0, 0.72, (1.0, 1.0), 1, 0.35),
        ("mossy_brick.hela_mat", "TLOU Mossy Brick", "mossy_brick", (0.76, 0.72, 0.66), 0.0, 0.86, (1.0, 1.0), 1, 0.44),
        ("broken_brick.hela_mat", "TLOU Broken Brick", "broken_brick_wall", (0.75, 0.68, 0.62), 0.0, 0.88, (1.0, 1.0), 1, 0.42),
        ("rusty_corrugated.hela_mat", "TLOU Rusty Corrugated Iron", "rusty_corrugated_iron", (0.76, 0.71, 0.66), 0.68, 0.64, (1.0, 1.0), 1, 0.48),
        ("weathered_plaster.hela_mat", "TLOU Weathered Mossy Plaster", "worn_mossy_plasterwall", (0.72, 0.73, 0.68), 0.0, 0.85, (1.0, 1.0), 1, 0.36),
        ("overgrown_pavers.hela_mat", "TLOU Overgrown Sidewalk Pavers", "overgrown_concrete_pavers", (0.74, 0.75, 0.69), 0.0, 0.76, (1.0, 1.0), 1, 0.42),
        ("weathered_wood.hela_mat", "TLOU Weathered Planks", "dark_wooden_planks", (0.68, 0.64, 0.58), 0.0, 0.82, (1.0, 1.0), 1, 0.45),
    ]

    for fname, name, tdir, bc, met, rough, uv, tri, tscale in specs:
        albedo = f"assets/textures/polyhaven/{tdir}/{tdir}_diff.jpg"
        normal = f"assets/textures/polyhaven/{tdir}/{tdir}_nor.jpg"
        orm = ensure_orm_map(tdir, metallic_const=met)
        # Verify files exist
        assert (REPO_ROOT / albedo).is_file(), f"Missing {albedo}"
        assert (REPO_ROOT / normal).is_file(), f"Missing {normal}"
        assert (REPO_ROOT / orm).is_file(), f"Missing {orm}"

        text = (
            f"# HELA Engine Material Asset v1.0\n"
            f"NAME {name}\n"
            f"BASE_COLOR {bc[0]:.6f} {bc[1]:.6f} {bc[2]:.6f}\n"
            f"METALLIC {met:.6f}\n"
            f"ROUGHNESS {rough:.6f}\n"
            f"AO 1.000000\n"
            f"EMISSIVE 0.000000\n"
            f"EMISSIVE_COLOR 1.000000 1.000000 1.000000\n"
            f"UV_SCALE {uv[0]:.6f} {uv[1]:.6f}\n"
            f"UV_OFFSET 0.000000 0.000000\n"
            f"TRIPLANAR {tri}\n"
            f"TRIPLANAR_SCALE {tscale:.6f}\n"
            f"DOUBLE_SIDED 0\n"
            f"SSS_STRENGTH 0.000000\n"
            f"ALBEDO_MAP {albedo}\n"
            f"NORMAL_MAP {normal}\n"
            f"ORM_MAP {orm}\n"
        )
        (MAT_DIR / fname).write_text(text, encoding="utf-8")

    print(f"Generated {len(specs)} validated .hela_mat PBR materials in {MAT_DIR}", flush=True)


if __name__ == "__main__":
    generate_decals()
    write_materials()
