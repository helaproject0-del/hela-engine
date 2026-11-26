#!/usr/bin/env python3
"""
Generate Photorealistic 1024x1024 Sci-Fi PBR Texture Sets (Albedo + Tangent-Space Normal + ORM)
& Crisp Industrial Storytelling Decals for USCSS ACHERON // SUB-LEVEL 04 (HELA Engine).
"""
import math
import os
import random
import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
OUT_DIR = os.path.join(ROOT, "assets", "textures", "xenolab")
MAT_DIR = os.path.join(ROOT, "assets", "materials")
os.makedirs(OUT_DIR, exist_ok=True)
os.makedirs(MAT_DIR, exist_ok=True)


def height_to_normal(height_01: np.ndarray, strength: float = 3.5) -> Image.Image:
    """Convert a [0..1] float heightfield (H, W) into a seamless tangent-space RGB normal map."""
    h = height_01.astype(np.float32)
    # Periodic Sobel gradients for seamless tiling
    dx = (np.roll(h, -1, axis=1) - np.roll(h, 1, axis=1)) * 0.5
    dy = (np.roll(h, -1, axis=0) - np.roll(h, 1, axis=0)) * 0.5
    nx = -dx * strength
    ny = -dy * strength
    nz = np.ones_like(h, dtype=np.float32)
    inv_len = 1.0 / np.sqrt(nx * nx + ny * ny + nz * nz + 1e-8)
    r = np.clip((nx * inv_len * 0.5 + 0.5) * 255.0, 0, 255).astype(np.uint8)
    g = np.clip((ny * inv_len * 0.5 + 0.5) * 255.0, 0, 255).astype(np.uint8)
    b = np.clip((nz * inv_len * 0.5 + 0.5) * 255.0, 0, 255).astype(np.uint8)
    return Image.fromarray(np.stack([r, g, b], axis=-1), mode="RGB")


def make_orm(ao: np.ndarray, rough: np.ndarray, metal: np.ndarray) -> Image.Image:
    """Pack R=AO, G=Roughness, B=Metallic into a single ORM PNG."""
    shape = ao.shape
    r = np.clip(np.broadcast_to(ao, shape) * 255.0, 0, 255).astype(np.uint8)
    g = np.clip(np.broadcast_to(rough, shape) * 255.0, 0, 255).astype(np.uint8)
    b = np.clip(np.broadcast_to(metal, shape) * 255.0, 0, 255).astype(np.uint8)
    return Image.fromarray(np.stack([r, g, b], axis=-1), mode="RGB")


def tileable_fbm(W: int, seed: int, octaves=(4, 8, 16, 32)) -> np.ndarray:
    """Fast seamless periodic value noise fBM in [0, 1]."""
    rng = np.random.default_rng(seed)
    acc = np.zeros((W, W), dtype=np.float32)
    amp = 0.5
    amp_sum = 0.0
    for freq in octaves:
        grid = rng.random((freq, freq), dtype=np.float32)
        img = Image.fromarray((grid * 255.0).astype(np.uint8), mode="L").resize((W, W), Image.Resampling.BICUBIC)
        acc += (np.asarray(img, dtype=np.float32) / 255.0) * amp
        amp_sum += amp
        amp *= 0.52
    return acc / max(amp_sum, 1e-6)


def load_font(size: int, bold: bool = True):
    candidates = [
        "C:/Windows/Fonts/consolab.ttf" if bold else "C:/Windows/Fonts/consola.ttf",
        "C:/Windows/Fonts/bahnschrift.ttf",
        "C:/Windows/Fonts/arialbd.ttf" if bold else "C:/Windows/Fonts/arial.ttf",
    ]
    for p in candidates:
        if os.path.exists(p):
            try:
                return ImageFont.truetype(p, size)
            except Exception:
                pass
    return ImageFont.load_default()


# =============================================================================
# 1. PANELLED TITANIUM BULKHEAD HULL (CORRIDORS & INDUSTRIAL ROOMS)
# =============================================================================
def make_panel_bulkhead_pbr():
    W = 1024
    fbm = tileable_fbm(W, 101, (4, 10, 24, 64))
    brush = tileable_fbm(W, 102, (8, 32))
    # Horizontal brushed streak grain
    rng = np.random.default_rng(103)
    horiz = rng.normal(0.0, 1.0, (W, 64)).astype(np.float32)
    horiz_img = Image.fromarray(np.clip((horiz * 0.25 + 0.5) * 255, 0, 255).astype(np.uint8), mode="L").resize((W, W), Image.Resampling.BILINEAR)
    hgrain = (np.asarray(horiz_img, dtype=np.float32) / 255.0 - 0.5) * 0.14

    # Panel heightfield (beveled modular spaceship bulkhead panels)
    h_img = Image.new("L", (W, W), 192)
    hd = ImageDraw.Draw(h_img)
    # Recessed horizontal structural seam lines + vertical panel seams
    for y in (0, 256, 512, 768, 1020):
        hd.rectangle([0, max(0, y - 5), W, min(W, y + 5)], fill=55)
        hd.rectangle([0, max(0, y - 11), W, max(0, y - 5)], fill=145)
        hd.rectangle([0, min(W, y + 5), W, min(W, y + 11)], fill=145)
    for x in (0, 512, 1020):
        hd.rectangle([max(0, x - 5), 0, min(W, x + 5), W], fill=52)
        hd.rectangle([max(0, x - 10), 0, max(0, x - 5), W], fill=150)
        hd.rectangle([min(W, x + 5), 0, min(W, x + 10), W], fill=150)
    # Recessed utility service sub-panels & inspection louvers
    for px0, py0, px1, py1 in [(44, 40, 468, 218), (556, 40, 980, 218), (44, 552, 468, 728), (556, 552, 980, 728)]:
        hd.rectangle([px0, py0, px1, py1], outline=88, width=5)
        hd.rectangle([px0 + 6, py0 + 6, px1 - 6, py1 - 6], fill=214)
        # Corner hex bolts
        for bx in (px0 + 18, px1 - 18):
            for by in (py0 + 18, py1 - 18):
                hd.ellipse([bx - 8, by - 8, bx + 8, by + 8], fill=95)
                hd.ellipse([bx - 5, by - 5, bx + 5, by + 5], fill=242)
    # Mid-band horizontal technical conduit channel (y 296..472)
    for px0, px1 in [(36, 476), (548, 988)]:
        hd.rectangle([px0, 298, px1, 472], fill=165, outline=72, width=4)
        for ry in range(320, 460, 24):
            hd.rectangle([px0 + 24, ry, px1 - 24, ry + 8], fill=118)
    # Lower armored kick-plate (y 798..994)
    hd.rectangle([28, 796, W - 28, 996], fill=208, outline=80, width=4)
    for rx in range(64, W - 40, 64):
        hd.ellipse([rx - 5, 814, rx + 5, 824], fill=244)
        hd.ellipse([rx - 5, 976, rx + 5, 986], fill=244)

    h_img = h_img.filter(ImageFilter.GaussianBlur(radius=1.2))
    h_arr = np.asarray(h_img, dtype=np.float32) / 255.0
    h_detail = np.clip(h_arr + (fbm - 0.5) * 0.06 + hgrain * 0.12, 0.0, 1.0)

    # Albedo: cool slate-titanium painted steel with crevice grime & subtle edge wear
    edge = np.clip(np.abs(h_arr - 0.72) * 3.0, 0.0, 1.0)
    crevice = np.clip((0.68 - h_arr) * 2.8, 0.0, 1.0)
    # Vertical subtle oil/condensation drips
    drip_noise = tileable_fbm(W, 108, (6, 20))
    y_grad = np.linspace(0.0, 1.0, W, dtype=np.float32)[:, None]
    grime = np.clip(crevice * 0.65 + (drip_noise ** 2) * 0.30 + (y_grad ** 2.2) * 0.16, 0.0, 1.0)

    base_r = 0.25 + fbm * 0.08 + hgrain * 0.25 - grime * 0.14 + edge * 0.04
    base_g = 0.29 + fbm * 0.08 + hgrain * 0.25 - grime * 0.15 + edge * 0.04
    base_b = 0.33 + fbm * 0.09 + hgrain * 0.25 - grime * 0.15 + edge * 0.05
    # Subtle warm industrial paint accent on mid band (y 280..490)
    band = ((np.arange(W)[:, None] >= 280) & (np.arange(W)[:, None] <= 490)).astype(np.float32)
    base_r = base_r * (1.0 - band * 0.15) + band * 0.04
    base_g = base_g * (1.0 - band * 0.10) + band * 0.03
    base_b = base_b * (1.0 - band * 0.10) + band * 0.02

    rgb = np.stack([np.clip(base_r, 0.03, 0.85), np.clip(base_g, 0.03, 0.85), np.clip(base_b, 0.04, 0.88)], axis=-1)
    Image.fromarray((rgb * 255.0).astype(np.uint8), mode="RGB").save(os.path.join(OUT_DIR, "xl_panel_bulkhead_diff.png"))
    height_to_normal(h_detail, strength=5.0).save(os.path.join(OUT_DIR, "xl_panel_bulkhead_nor.png"))

    ao = np.clip(1.0 - crevice * 0.72, 0.25, 1.0)
    rough = np.clip(0.36 + fbm * 0.22 + grime * 0.22 - edge * 0.14, 0.18, 0.82)
    metal = np.clip(0.55 + edge * 0.25 - grime * 0.35 + (brush - 0.5) * 0.12, 0.15, 0.88)
    make_orm(ao, rough, metal).save(os.path.join(OUT_DIR, "xl_panel_bulkhead_orm.png"))
    print("Wrote xl_panel_bulkhead PBR set")


# =============================================================================
# 2. CLEAN CLINICAL LAB / CRYO COMPOSITE PANELS (CRYO BAY & MED-BAY)
# =============================================================================
def make_lab_composite_pbr():
    W = 1024
    fbm = tileable_fbm(W, 201, (4, 12, 28, 64))
    h_img = Image.new("L", (W, W), 205)
    hd = ImageDraw.Draw(h_img)
    # Clean padded Alien: Isolation / NEST modular wall tiles (4 columns x 3 rows)
    for y in (0, 320, 680, 1020):
        hd.rectangle([0, max(0, y - 5), W, min(W, y + 5)], fill=55)
    for x in (0, 256, 512, 768, 1020):
        hd.rectangle([max(0, x - 4), 0, min(W, x + 4), W], fill=62)
    # Subtle recessed bevel frames inside each clinical composite panel
    for rx0 in (0, 256, 512, 768):
        for ry0, ry1 in ((0, 320), (320, 680), (680, 1024)):
            hd.rectangle([rx0 + 18, ry0 + 18, rx0 + 238, ry1 - 18], fill=222, outline=135, width=3)
    # Anodized stainless horizontal rail at mid-height
    hd.rectangle([0, 654, W, 704], fill=238, outline=70, width=3)
    h_img = h_img.filter(ImageFilter.GaussianBlur(radius=1.1))
    h_arr = np.asarray(h_img, dtype=np.float32) / 255.0
    h_detail = np.clip(h_arr + (fbm - 0.5) * 0.03, 0.0, 1.0)

    crevice = np.clip((0.72 - h_arr) * 3.0, 0.0, 1.0)
    y_idx = np.arange(W)[:, None]
    rail = ((y_idx >= 654) & (y_idx <= 704)).astype(np.float32)
    # Subtle pale clinical off-white / cool sage-teal tint
    base_r = 0.62 + (fbm - 0.5) * 0.08 - crevice * 0.34 - rail * 0.22
    base_g = 0.67 + (fbm - 0.5) * 0.08 - crevice * 0.32 - rail * 0.19
    base_b = 0.65 + (fbm - 0.5) * 0.08 - crevice * 0.30 - rail * 0.16
    # Dark clinical baseboard at very bottom (y > 920)
    base_strip = (y_idx >= 920).astype(np.float32)
    base_r = base_r * (1.0 - base_strip * 0.58)
    base_g = base_g * (1.0 - base_strip * 0.54)
    base_b = base_b * (1.0 - base_strip * 0.50)

    rgb = np.stack([np.clip(base_r, 0.04, 0.90), np.clip(base_g, 0.04, 0.92), np.clip(base_b, 0.05, 0.92)], axis=-1)
    Image.fromarray((rgb * 255.0).astype(np.uint8), mode="RGB").save(os.path.join(OUT_DIR, "xl_lab_composite_diff.png"))
    height_to_normal(h_detail, strength=4.2).save(os.path.join(OUT_DIR, "xl_lab_composite_nor.png"))

    ao = np.clip(1.0 - crevice * 0.65, 0.30, 1.0)
    rough = np.clip(0.32 + fbm * 0.18 + crevice * 0.25 - rail * 0.14, 0.16, 0.72)
    metal = np.clip(0.06 + rail * 0.72 + base_strip * 0.35, 0.02, 0.85)
    make_orm(ao, rough, metal).save(os.path.join(OUT_DIR, "xl_lab_composite_orm.png"))
    print("Wrote xl_lab_composite PBR set")


# =============================================================================
# 3. ANODIZED GUNMETAL TITANIUM RIB / STRUCTURAL STEEL (ZERO DIAMOND PLATE!)
# =============================================================================
def make_titanium_rib_pbr():
    W = 512
    fbm = tileable_fbm(W, 301, (4, 12, 32))
    h_img = Image.new("L", (W, W), 185)
    hd = ImageDraw.Draw(h_img)
    for y in (0, 256, 510):
        hd.rectangle([0, max(0, y - 4), W, min(W, y + 4)], fill=64)
    for x in (0, 256, 510):
        hd.rectangle([max(0, x - 3), 0, min(W, x + 3), W], fill=70)
    for rx in range(32, W, 64):
        for ry in (22, 234, 278, 490):
            hd.ellipse([rx - 5, ry - 5, rx + 5, ry + 5], fill=236)
    h_img = h_img.filter(ImageFilter.GaussianBlur(radius=0.9))
    h_arr = np.asarray(h_img, dtype=np.float32) / 255.0
    h_detail = np.clip(h_arr + (fbm - 0.5) * 0.06, 0.0, 1.0)
    crevice = np.clip((0.68 - h_arr) * 3.0, 0.0, 1.0)

    r = np.clip(0.18 + fbm * 0.07 - crevice * 0.10, 0.04, 0.6)
    g = np.clip(0.21 + fbm * 0.07 - crevice * 0.10, 0.05, 0.6)
    b = np.clip(0.25 + fbm * 0.08 - crevice * 0.10, 0.06, 0.65)
    Image.fromarray((np.stack([r, g, b], axis=-1) * 255).astype(np.uint8), mode="RGB").save(os.path.join(OUT_DIR, "xl_titanium_rib_diff.png"))
    height_to_normal(h_detail, strength=4.0).save(os.path.join(OUT_DIR, "xl_titanium_rib_nor.png"))
    ao = np.clip(1.0 - crevice * 0.68, 0.28, 1.0)
    rough = np.clip(0.28 + fbm * 0.20 + crevice * 0.25, 0.16, 0.72)
    metal = np.clip(0.76 - crevice * 0.30, 0.35, 0.90)
    make_orm(ao, rough, metal).save(os.path.join(OUT_DIR, "xl_titanium_rib_orm.png"))
    print("Wrote xl_titanium_rib PBR set")


# =============================================================================
# 4. WEATHERED INDUSTRIAL DIAGONAL HAZARD STRIPES
# =============================================================================
def make_hazard_stripes_pbr():
    W = 512
    fbm = tileable_fbm(W, 401, (6, 16, 40))
    yy, xx = np.mgrid[0:W, 0:W]
    diag = ((xx + yy) // 48) % 2  # seamless 45-deg diagonal bands (512 % 96 != 0 -> use 64 so 512/128 = 4 exact!)
    diag = ((xx + yy) // 64) % 2
    chip = (fbm > 0.73).astype(np.float32) * 0.75

    # Amber-yellow vs matte charcoal stripes with chipped bare-steel scratches
    yr = diag * 0.84 + (1 - diag) * 0.09
    yg = diag * 0.62 + (1 - diag) * 0.095
    yb = diag * 0.10 + (1 - diag) * 0.105
    r = np.clip(yr * (1.0 - chip) + 0.32 * chip + (fbm - 0.5) * 0.08, 0.04, 0.94)
    g = np.clip(yg * (1.0 - chip) + 0.34 * chip + (fbm - 0.5) * 0.08, 0.04, 0.88)
    b = np.clip(yb * (1.0 - chip) + 0.37 * chip + (fbm - 0.5) * 0.08, 0.04, 0.65)
    Image.fromarray((np.stack([r, g, b], axis=-1) * 255).astype(np.uint8), mode="RGB").save(os.path.join(OUT_DIR, "xl_hazard_stripes_diff.png"))

    h_detail = np.clip(0.65 - chip * 0.25 + (fbm - 0.5) * 0.08, 0.0, 1.0)
    height_to_normal(h_detail, strength=3.0).save(os.path.join(OUT_DIR, "xl_hazard_stripes_nor.png"))
    ao = np.clip(1.0 - chip * 0.25, 0.6, 1.0)
    rough = np.clip(0.46 - chip * 0.22 + fbm * 0.14, 0.18, 0.78)
    metal = np.clip(0.14 + chip * 0.68, 0.08, 0.88)
    make_orm(ao, rough, metal).save(os.path.join(OUT_DIR, "xl_hazard_stripes_orm.png"))
    print("Wrote xl_hazard_stripes PBR set")


# =============================================================================
# 5. INDUSTRIAL SLOTTED DECK FLOOR WITH DAMP REFLECTIVE PUDDLES
# =============================================================================
def make_deck_floor_pbr():
    W = 1024
    fbm = tileable_fbm(W, 501, (4, 8, 20, 48))
    puddle_map = tileable_fbm(W, 502, (3, 6, 12))
    wet = np.clip((puddle_map - 0.54) * 5.2, 0.0, 1.0)  # smooth reflective wet puddles!

    h_img = Image.new("L", (W, W), 190)
    hd = ImageDraw.Draw(h_img)
    # 2x2 modular bolted industrial deck tiles
    for k in (0, 512, 1020):
        hd.rectangle([0, max(0, k - 5), W, min(W, k + 5)], fill=48)
        hd.rectangle([max(0, k - 5), 0, min(W, k + 5), W], fill=48)
    # Recessed traction drainage slots inside each tile (clean architectural pattern, low aliasing!)
    for tx in (0, 512):
        for ty in (0, 512):
            hd.rectangle([tx + 24, ty + 24, tx + 488, ty + 488], outline=96, width=4)
            for sx in range(tx + 54, tx + 460, 48):
                for sy in (ty + 60, ty + 205, ty + 350):
                    hd.rectangle([sx, sy, sx + 22, sy + 96], fill=72)
            for bx in (tx + 38, tx + 474):
                for by in (ty + 38, ty + 474):
                    hd.ellipse([bx - 8, by - 8, bx + 8, by + 8], fill=236)
    h_img = h_img.filter(ImageFilter.GaussianBlur(radius=1.1))
    h_arr = np.asarray(h_img, dtype=np.float32) / 255.0
    # Puddles flatten micro-height slightly for mirror-like specular sheen
    h_detail = np.clip(h_arr * (1.0 - wet * 0.45) + 0.72 * wet * 0.45 + (fbm - 0.5) * 0.04, 0.0, 1.0)
    crevice = np.clip((0.68 - h_arr) * 2.8, 0.0, 1.0)

    r = np.clip(0.24 + fbm * 0.08 - crevice * 0.14 - wet * 0.06, 0.03, 0.75)
    g = np.clip(0.27 + fbm * 0.08 - crevice * 0.14 - wet * 0.04, 0.03, 0.78)
    b = np.clip(0.30 + fbm * 0.09 - crevice * 0.13 - wet * 0.02, 0.04, 0.80)
    Image.fromarray((np.stack([r, g, b], axis=-1) * 255).astype(np.uint8), mode="RGB").save(os.path.join(OUT_DIR, "xl_deck_floor_diff.png"))
    height_to_normal(h_detail, strength=4.2).save(os.path.join(OUT_DIR, "xl_deck_floor_nor.png"))

    ao = np.clip(1.0 - crevice * 0.72, 0.22, 1.0)
    rough = np.clip((0.42 + fbm * 0.18 + crevice * 0.18) * (1.0 - wet * 0.80) + 0.06 * wet, 0.05, 0.82)
    metal = np.clip(0.62 - crevice * 0.28 - wet * 0.20, 0.20, 0.85)
    make_orm(ao, rough, metal).save(os.path.join(OUT_DIR, "xl_deck_floor_orm.png"))
    print("Wrote xl_deck_floor PBR set")


# =============================================================================
# 6. AEROSPACE CERAMIC SHUTTLE HULL (USCSS NARCISSUS ESCAPE SHUTTLE!)
# =============================================================================
def make_shuttle_hull_pbr():
    W = 1024
    fbm = tileable_fbm(W, 601, (4, 10, 28, 64))
    h_img = Image.new("L", (W, W), 205)
    hd = ImageDraw.Draw(h_img)
    # NASA / Nostromo ceramic thermal tiles + accent carbon panels
    for y in range(0, W, 128):
        hd.rectangle([0, max(0, y - 3), W, min(W, y + 3)], fill=82)
    for x in range(0, W, 256):
        hd.rectangle([max(0, x - 3), 0, min(W, x + 3), W], fill=82)
    for x in range(128, W, 256):
        for y in range(0, W, 256):
            hd.rectangle([x - 2, y, x + 2, y + 128], fill=95)
    h_img = h_img.filter(ImageFilter.GaussianBlur(radius=0.9))
    h_arr = np.asarray(h_img, dtype=np.float32) / 255.0
    crevice = np.clip((0.72 - h_arr) * 3.0, 0.0, 1.0)

    y_idx = np.arange(W)[:, None]
    stripe = ((y_idx >= 460) & (y_idx <= 520)).astype(np.float32)
    scorch = np.clip((fbm - 0.52) * 1.4, 0.0, 1.0) * 0.22
    # Crisp aerospace off-white ceramic with bold orange-amber rescue trim stripe!
    r = np.clip(0.76 - scorch - crevice * 0.35 + stripe * 0.16, 0.08, 0.94)
    g = np.clip(0.78 - scorch - crevice * 0.35 - stripe * 0.34, 0.08, 0.94)
    b = np.clip(0.80 - scorch - crevice * 0.34 - stripe * 0.62, 0.08, 0.95)
    Image.fromarray((np.stack([r, g, b], axis=-1) * 255).astype(np.uint8), mode="RGB").save(os.path.join(OUT_DIR, "xl_shuttle_hull_diff.png"))
    height_to_normal(np.clip(h_arr + (fbm - 0.5) * 0.03, 0, 1), strength=3.6).save(os.path.join(OUT_DIR, "xl_shuttle_hull_nor.png"))
    ao = np.clip(1.0 - crevice * 0.62, 0.35, 1.0)
    rough = np.clip(0.32 + fbm * 0.18 + scorch * 0.45, 0.18, 0.78)
    metal = np.clip(0.22 - stripe * 0.12 + crevice * 0.20, 0.06, 0.55)
    make_orm(ao, rough, metal).save(os.path.join(OUT_DIR, "xl_shuttle_hull_orm.png"))
    print("Wrote xl_shuttle_hull PBR set")


# =============================================================================
# 7. XENOMORPH CHITIN + MATCHING BLAST DOOR NORMAL/ORM + HIVE RESIN + WEAPONS
# =============================================================================
def make_xenomorph_chitin_pbr():
    W = 1024
    yy, xx = np.mgrid[0:W, 0:W].astype(np.float32)
    rib = np.sin(yy * 0.115) * 0.5 + 0.5
    rib2 = np.sin(yy * 0.032 + 1.2) * 0.5 + 0.5
    vein = np.sin(xx * 0.085 + np.sin(yy * 0.025) * 3.5) * 0.5 + 0.5
    fbm = tileable_fbm(W, 701, (6, 18, 48))

    h = np.clip(0.35 + rib * 0.28 + rib2 * 0.16 + (vein ** 3) * 0.22 + (fbm - 0.5) * 0.08, 0.0, 1.0)
    val = (12.0 + rib * 18.0 + rib2 * 10.0 + (vein ** 3) * 20.0 + (fbm - 0.5) * 8.0) / 255.0
    r = np.clip(val * 0.85, 0.02, 0.32)
    g = np.clip(val * 0.96, 0.02, 0.36)
    b = np.clip(val * 1.18, 0.03, 0.42)
    Image.fromarray((np.stack([r, g, b], axis=-1) * 255).astype(np.uint8), mode="RGB").save(os.path.join(OUT_DIR, "xenomorph_chitin.png"))
    height_to_normal(h, strength=5.5).save(os.path.join(OUT_DIR, "xenomorph_chitin_nor.png"))
    ao = np.clip(0.55 + h * 0.45, 0.35, 1.0)
    rough = np.clip(0.08 + (1.0 - h) * 0.14 + fbm * 0.06, 0.06, 0.28)
    metal = np.clip(0.24 + (vein ** 2) * 0.14, 0.15, 0.42)
    make_orm(ao, rough, metal).save(os.path.join(OUT_DIR, "xenomorph_chitin_orm.png"))
    print("Wrote xenomorph_chitin PBR set")


def make_blast_door_pbr():
    W = 1024
    img = Image.new("RGB", (W, W), (48, 54, 60))
    draw = ImageDraw.Draw(img)
    h_img = Image.new("L", (W, W), 186)
    hd = ImageDraw.Draw(h_img)
    rng = random.Random(77)

    # Brushed steel grain & vertical oil stains
    for _ in range(2200):
        x = rng.randint(0, W - 1); y = rng.randint(0, W - 1); l = rng.randint(30, 170)
        c = rng.randint(36, 68)
        draw.line([(x, y), (x + l, y)], fill=(c, c + 3, c + 7), width=rng.randint(1, 2))
    for _ in range(280):
        x = rng.randint(0, W - 1); y = rng.randint(0, W - 1); h = rng.randint(40, 220)
        draw.line([(x, y), (x, min(W - 1, y + h))], fill=(28, 26, 24), width=rng.randint(1, 3))

    # Heavy beveled recessed panels & mechanical lock bars
    draw.rectangle([38, 38, W - 38, W - 38], outline=(24, 27, 30), width=10)
    hd.rectangle([38, 38, W - 38, W - 38], outline=60, width=10)
    for py in (315, 685):
        draw.line([(40, py), (W - 40, py)], fill=(18, 20, 24), width=12)
        hd.line([(40, py), (W - 40, py)], fill=48, width=12)
    for rx in range(72, W - 50, 72):
        for ry in (62, 342, 708, W - 62):
            draw.ellipse([rx - 7, ry - 7, rx + 7, ry + 7], fill=(84, 90, 96), outline=(18, 20, 22), width=2)
            hd.ellipse([rx - 7, ry - 7, rx + 7, ry + 7], fill=244)

    # Bold yellow/black diagonal hazard chevron band
    y0, y1 = 735, 868
    draw.rectangle([44, y0, W - 44, y1], fill=(182, 138, 22))
    stripe_w = 52
    for sx in range(-200, W + 200, stripe_w * 2):
        poly = [(sx, y1), (sx + stripe_w, y1), (sx + stripe_w + (y1 - y0), y0), (sx + (y1 - y0), y0)]
        draw.polygon(poly, fill=(20, 22, 22))
    for _ in range(220):
        x = rng.randint(44, W - 44); y = rng.randint(y0, y1)
        draw.line([(x, y), (x + rng.randint(-24, 24), y + rng.randint(-10, 10))], fill=(52, 56, 60), width=2)

    font = load_font(50, True)
    font_sm = load_font(28, False)
    draw.text((88, 392), "BULKHEAD 04-A", fill=(206, 214, 218), font=font)
    draw.text((88, 462), "QUARANTINE AIRLOCK // BIO-HAZARD", fill=(205, 68, 48), font=font_sm)

    img = img.filter(ImageFilter.GaussianBlur(radius=0.35))
    img.save(os.path.join(OUT_DIR, "xeno_blast_door.png"))

    h_img = h_img.filter(ImageFilter.GaussianBlur(radius=1.1))
    h_arr = np.asarray(h_img, dtype=np.float32) / 255.0
    fbm = tileable_fbm(W, 777, (8, 24, 64))
    height_to_normal(np.clip(h_arr + (fbm - 0.5) * 0.04, 0, 1), strength=4.5).save(os.path.join(OUT_DIR, "xeno_blast_door_nor.png"))
    crevice = np.clip((0.68 - h_arr) * 3.0, 0.0, 1.0)
    ao = np.clip(1.0 - crevice * 0.68, 0.28, 1.0)
    rough = np.clip(0.32 + fbm * 0.20 + crevice * 0.22, 0.18, 0.78)
    metal = np.clip(0.68 - crevice * 0.30, 0.25, 0.88)
    make_orm(ao, rough, metal).save(os.path.join(OUT_DIR, "xeno_blast_door_orm.png"))
    print("Wrote xeno_blast_door PBR set")


def make_hive_resin_pbr():
    W = 512
    yy, xx = np.mgrid[0:W, 0:W].astype(np.float32)
    fbm = tileable_fbm(W, 808, (4, 10, 24, 56))
    tendril = np.sin(xx * 0.055 + fbm * 6.0) * 0.5 + 0.5
    web = np.sin(yy * 0.075 - fbm * 5.0) * 0.5 + 0.5
    h = np.clip(0.25 + (tendril * web) * 0.55 + fbm * 0.25, 0.0, 1.0)
    r = np.clip(0.05 + h * 0.10, 0.02, 0.22)
    g = np.clip(0.06 + h * 0.11, 0.02, 0.24)
    b = np.clip(0.07 + h * 0.13, 0.03, 0.28)
    Image.fromarray((np.stack([r, g, b], axis=-1) * 255).astype(np.uint8), mode="RGB").save(os.path.join(OUT_DIR, "xl_hive_resin_diff.png"))
    height_to_normal(h, strength=6.5).save(os.path.join(OUT_DIR, "xl_hive_resin_nor.png"))
    make_orm(np.clip(0.45 + h * 0.55, 0.3, 1.0), np.clip(0.10 + (1.0 - h) * 0.18, 0.08, 0.34), np.clip(0.18 + h * 0.15, 0.1, 0.4)).save(os.path.join(OUT_DIR, "xl_hive_resin_orm.png"))
    print("Wrote xl_hive_resin PBR set")


def make_weapon_tactical_pbr():
    W = 512
    fbm = tileable_fbm(W, 909, (6, 18, 48))
    yy, xx = np.mgrid[0:W, 0:W].astype(np.float32)
    # Carbon weave + machined gunmetal micro-pattern
    weave = (np.sin(xx * 0.55) * np.sin(yy * 0.55)) * 0.5 + 0.5
    h = np.clip(0.50 + weave * 0.14 + (fbm - 0.5) * 0.16, 0.0, 1.0)
    r = np.clip(0.15 + fbm * 0.09 + weave * 0.03, 0.06, 0.40)
    g = np.clip(0.17 + fbm * 0.09 + weave * 0.03, 0.07, 0.42)
    b = np.clip(0.19 + fbm * 0.10 + weave * 0.04, 0.08, 0.46)
    Image.fromarray((np.stack([r, g, b], axis=-1) * 255).astype(np.uint8), mode="RGB").save(os.path.join(OUT_DIR, "xl_weapon_tactical_diff.png"))
    height_to_normal(h, strength=2.6).save(os.path.join(OUT_DIR, "xl_weapon_tactical_nor.png"))
    make_orm(np.clip(0.80 + weave * 0.20, 0.65, 1.0), np.clip(0.24 + fbm * 0.18, 0.14, 0.52), np.clip(0.74 - fbm * 0.16, 0.45, 0.90)).save(os.path.join(OUT_DIR, "xl_weapon_tactical_orm.png"))
    print("Wrote xl_weapon_tactical PBR set")


# =============================================================================
# 8. DEEP-SPACE LV-426 / CALPAMOS OBSERVATION WINDOW VIEWPORT (EMISSIVE!)
# =============================================================================
def make_space_viewport():
    W, H = 1024, 512
    yy, xx = np.mgrid[0:H, 0:W].astype(np.float32)
    u = xx / W
    v = yy / H
    # Deep cosmic navy-indigo nebula backdrop
    neb = tileable_fbm(512, 1111, (3, 7, 16))
    neb_img = np.asarray(Image.fromarray((neb * 255).astype(np.uint8)).resize((W, H), Image.Resampling.BILINEAR), dtype=np.float32) / 255.0
    r = 0.015 + neb_img * 0.045
    g = 0.025 + neb_img * 0.075
    b = 0.055 + neb_img * 0.135

    # Ringed Gas Giant Planet (LV-426 / Calpamos style!)
    px, py, rad = 0.62 * W, 0.52 * H, 155.0
    dx = (xx - px) / rad
    dy = (yy - py) / rad
    dist = np.sqrt(dx * dx + dy * dy)
    in_planet = dist < 1.0
    # Lit crescent from upper-left sun
    nz = np.sqrt(np.clip(1.0 - dist * dist, 0.0, 1.0))
    ndotl = np.clip(-dx * 0.72 - dy * 0.42 + nz * 0.55, 0.0, 1.0)
    bands = 0.78 + 0.22 * np.sin(dy * 16.0 + neb_img * 2.6)
    limb = np.clip((1.0 - nz) ** 2.4 * ndotl, 0.0, 1.0)

    pr = np.clip((0.18 + 0.55 * ndotl) * bands + limb * 0.25, 0.0, 1.0)
    pg = np.clip((0.30 + 0.62 * ndotl) * bands + limb * 0.55, 0.0, 1.0)
    pb = np.clip((0.44 + 0.68 * ndotl) * bands + limb * 0.90, 0.0, 1.0)
    r = np.where(in_planet, pr, r)
    g = np.where(in_planet, pg, g)
    b = np.where(in_planet, pb, b)

    # Atmospheric rim halo outside planet
    halo = np.exp(-np.clip(dist - 0.98, 0.0, 10.0) * 10.0) * np.clip(-dx * 0.6 - dy * 0.3 + 0.5, 0.0, 1.0) * (1.0 - in_planet.astype(np.float32))
    r = np.clip(r + halo * 0.18, 0, 1)
    g = np.clip(g + halo * 0.52, 0, 1)
    b = np.clip(b + halo * 0.85, 0, 1)

    # Tilted planetary rings
    ang = math.radians(-18.0)
    rx = (xx - px) * math.cos(ang) - (yy - py) * math.sin(ang)
    ry = (xx - px) * math.sin(ang) + (yy - py) * math.cos(ang)
    ring_d = np.sqrt((rx / 310.0) ** 2 + (ry / 52.0) ** 2)
    ring_mask = ((ring_d > 0.64) & (ring_d < 1.05)) & (~in_planet | (ry > 0))
    ring_pat = (0.45 + 0.35 * np.sin(ring_d * 85.0)) * np.exp(-abs(ring_d - 0.84) * 5.0)
    ring_a = np.where(ring_mask, np.clip(ring_pat, 0, 0.72), 0.0)
    r = np.clip(r * (1.0 - ring_a) + 0.72 * ring_a, 0, 1)
    g = np.clip(g * (1.0 - ring_a) + 0.80 * ring_a, 0, 1)
    b = np.clip(b * (1.0 - ring_a) + 0.86 * ring_a, 0, 1)

    img = Image.fromarray((np.stack([r, g, b], axis=-1) * 255).astype(np.uint8), mode="RGB")
    draw = ImageDraw.Draw(img)
    rng = random.Random(2137)
    for _ in range(420):
        sx, sy = rng.randint(4, W - 5), rng.randint(4, H - 5)
        if (sx - px) ** 2 + (sy - py) ** 2 < (rad * 1.02) ** 2:
            continue
        br = rng.randint(135, 255)
        sz = 1 if rng.random() < 0.85 else 2
        draw.ellipse([sx - sz, sy - sz, sx + sz, sy + sz], fill=(br, br, min(255, br + 18)))

    # Armored observation window frame mullions
    draw.rectangle([0, 0, W - 1, H - 1], outline=(16, 20, 24), width=26)
    for mx in (W // 3, (2 * W) // 3):
        draw.rectangle([mx - 12, 0, mx + 12, H], fill=(18, 22, 26))
    draw.rectangle([0, H - 38, W, H], fill=(16, 20, 24))
    img.save(os.path.join(OUT_DIR, "xl_space_viewport.png"))
    print("Wrote xl_space_viewport.png")


# =============================================================================
# 9. CRT CONSOLE, SERVER LEDS, HORROR DECALS & CRISP SECTOR SIGNAGE
# =============================================================================
def make_crt_console():
    W = 512
    img = Image.new("RGB", (W, W), (5, 16, 11))
    draw = ImageDraw.Draw(img)
    for y in range(0, W, 4):
        draw.line([(0, y), (W, y)], fill=(10, 32, 20), width=1)
    draw.rectangle([16, 16, W - 16, W - 16], outline=(46, 210, 112), width=3)
    draw.rectangle([26, 26, W - 26, 84], fill=(18, 76, 44))
    f_lg = load_font(26, True)
    f_sm = load_font(18, False)
    draw.text((38, 42), "MU-TH-UR 6000 // ALERT", fill=(150, 255, 178), font=f_lg)
    lines = [
        "DECK 04 : CONTAINMENT FAILURE",
        "SPECIMEN: X-09 [UNCONTAINED]",
        "POD #02 : HULL BREACHED (ACID)",
        "--------------------------------",
        "ARMORY  : 8 WEAPONS UNLOCKED",
        "MAIN REACTOR: AUXILIARY ONLY",
        "AIRLOCK SEAL: 3 LOCKS ENGAGED",
        "  [1] SECURITY KEYCARD",
        "  [2] COOLANT OVERRIDE MODULE",
        "  [3] SUB-LEVEL FUSION POWER",
        "--------------------------------",
        "WARNING: MOTION IN DECK VENTS",
    ]
    for i, ln in enumerate(lines):
        col = (250, 92, 68) if ("BREACH" in ln or "WARNING" in ln or "FAILURE" in ln) else (92, 242, 144)
        draw.text((36, 108 + i * 30), ln, fill=col, font=f_sm)
    img.save(os.path.join(OUT_DIR, "xeno_crt_console.png"))
    print("Wrote xeno_crt_console.png")


def make_server_leds():
    W = 512
    img = Image.new("RGB", (W, W), (20, 24, 28))
    draw = ImageDraw.Draw(img)
    rng = random.Random(303)
    for row in range(12):
        y0 = 18 + row * 40
        draw.rectangle([18, y0, W - 18, y0 + 30], fill=(28, 33, 39), outline=(10, 12, 14), width=2)
        for vx in range(34, 260, 14):
            draw.line([(vx, y0 + 7), (vx, y0 + 23)], fill=(10, 12, 14), width=4)
        for lx in range(288, W - 38, 24):
            r = rng.random()
            if r < 0.44:
                col = (44, 242, 128)
            elif r < 0.72:
                col = (248, 168, 42)
            elif r < 0.86:
                col = (240, 56, 44)
            else:
                col = (16, 20, 22)
            draw.rectangle([lx, y0 + 11, lx + 10, y0 + 19], fill=col)
    img.save(os.path.join(OUT_DIR, "xeno_server_leds.png"))
    print("Wrote xeno_server_leds.png")


def make_acid_burn_decal():
    W = 512
    yy, xx = np.mgrid[0:W, 0:W].astype(np.float32)
    dx = (xx - W * 0.5) / (W * 0.45)
    dy = (yy - W * 0.5) / (W * 0.45)
    ang = np.arctan2(dy, dx)
    dist = np.sqrt(dx * dx + dy * dy)
    d = dist + 0.14 * np.sin(ang * 5.0) + 0.08 * np.cos(ang * 9.0 + 1.3)

    r = np.zeros((W, W), dtype=np.float32)
    g = np.zeros((W, W), dtype=np.float32)
    b = np.zeros((W, W), dtype=np.float32)
    a = np.zeros((W, W), dtype=np.float32)

    m1 = d < 0.42
    glow = np.clip(1.0 - d / 0.42, 0.0, 1.0)
    r = np.where(m1, 20 + 68 * glow, r)
    g = np.where(m1, 58 + 192 * glow, g)
    b = np.where(m1, 14 + 32 * glow, b)
    a = np.where(m1, 245, a)

    m2 = (d >= 0.42) & (d < 0.68)
    t2 = np.clip((d - 0.42) / 0.26, 0.0, 1.0)
    r = np.where(m2, 145 * (1 - t2) + 32 * t2, r)
    g = np.where(m2, 250 * (1 - t2) + 74 * t2, g)
    b = np.where(m2, 28 * (1 - t2) + 14 * t2, b)
    a = np.where(m2, 240 - 45 * t2, a)

    m3 = (d >= 0.68) & (d < 0.95)
    t3 = np.clip((d - 0.68) / 0.27, 0.0, 1.0)
    r = np.where(m3, 18, r); g = np.where(m3, 22, g); b = np.where(m3, 16, b)
    a = np.where(m3, np.clip((1.0 - t3) * 205, 0, 255), a)

    img = Image.fromarray(np.stack([r, g, b, a], axis=-1).astype(np.uint8), mode="RGBA")
    draw = ImageDraw.Draw(img)
    rng = random.Random(909)
    for _ in range(36):
        ra = rng.uniform(0, math.tau); rr = rng.uniform(W * 0.24, W * 0.44)
        sx, sy = W * 0.5 + math.cos(ra) * rr, W * 0.5 + math.sin(ra) * rr
        sr = rng.uniform(4, 13)
        draw.ellipse([sx - sr, sy - sr, sx + sr, sy + sr], fill=(138, 248, 42, 225))
    img = img.filter(ImageFilter.GaussianBlur(radius=1.0))
    img.save(os.path.join(OUT_DIR, "decal_acid_burn.png"))


def make_biohazard_floor_decal():
    W = 512
    img = Image.new("RGBA", (W, W), (0, 0, 0, 0))
    draw = ImageDraw.Draw(img)
    col = (218, 166, 26, 200)
    draw.rectangle([26, 26, W - 26, W - 26], outline=col, width=10)
    cx, cy = W // 2, 215
    for k in range(3):
        ang = math.radians(-90 + k * 120)
        rx = cx + int(math.cos(ang) * 52)
        ry = cy + int(math.sin(ang) * 52)
        draw.ellipse([rx - 56, ry - 56, rx + 56, ry + 56], outline=col, width=16)
    draw.ellipse([cx - 24, cy - 24, cx + 24, cy + 24], fill=(0, 0, 0, 0), outline=col, width=8)
    draw.text((88, 378), "BIO-QUARANTINE", fill=col, font=load_font(44, True))
    rng = random.Random(55)
    for _ in range(420):
        x, y = rng.randint(0, W - 1), rng.randint(0, W - 1)
        r = rng.randint(2, 9)
        draw.ellipse([x - r, y - r, x + r, y + r], fill=(0, 0, 0, 0))
    img.save(os.path.join(OUT_DIR, "decal_biohazard_floor.png"))


def make_claw_metal_decal():
    """Realistic torn steel claw gouges (dark metallic tears + subtle specular burrs, no bright white stripes!)."""
    W = 512
    img = Image.new("RGBA", (W, W), (0, 0, 0, 0))
    draw = ImageDraw.Draw(img)
    rng = random.Random(88)
    for k in range(4):
        ox = 110 + k * 86
        pts = [(ox - 42, 58 + k * 18), (ox - 4, 180), (ox + 16, 305), (ox + 48, 452 - k * 18)]
        # Dark bruised metal tear surround
        draw.line(pts, fill=(38, 42, 46, 175), width=22)
        # Subtle torn brushed steel burr on one edge
        pts_edge = [(p[0] + 4, p[1]) for p in pts]
        draw.line(pts_edge, fill=(92, 98, 106, 155), width=6)
        # Deep pitch-black core gash
        draw.line(pts, fill=(8, 10, 12, 245), width=10)
        # Micro metal splatter scratches
        for _ in range(10):
            p = rng.choice(pts[1:3])
            draw.line([(p[0] + rng.randint(-12, 12), p[1] + rng.randint(-40, 40)),
                       (p[0] + rng.randint(-18, 18), p[1] + rng.randint(-15, 55))],
                      fill=(70, 76, 82, 120), width=2)
    img = img.filter(ImageFilter.GaussianBlur(radius=0.7))
    img.save(os.path.join(OUT_DIR, "decal_claw_metal.png"))


def make_warning_breach_decal():
    W = 512
    img = Image.new("RGBA", (W, W), (0, 0, 0, 0))
    draw = ImageDraw.Draw(img)
    f1 = load_font(54, True)
    f2 = load_font(42, True)
    draw.text((38, 128), "IT'S IN THE VENTS", fill=(150, 18, 16, 228), font=f1)
    draw.text((112, 236), "DO NOT RUN", fill=(172, 20, 18, 236), font=f2)
    rng = random.Random(666)
    for _ in range(32):
        x = rng.randint(48, 460); y = rng.randint(172, 292)
        draw.line([(x, y), (x, y + rng.randint(25, 118))], fill=(116, 10, 10, 190), width=rng.randint(2, 5))
    img = img.filter(ImageFilter.GaussianBlur(radius=0.7))
    img.save(os.path.join(OUT_DIR, "decal_warning_breach.png"))


def make_sector_signs():
    """Crisp Weyland-Acheron industrial directional wall signage decals."""
    signs = [
        ("decal_sign_cryo.png",      "DECK 01 // CRYO-STASIS BAY",       "EMERGENCY REVIVAL & ARMORY LOCKER",   (64, 210, 240)),
        ("decal_sign_lab.png",       "BIO-CONTAINMENT // LAB 04",        "LEVEL-4 BIOHAZARD - AUTHORIZED ONLY", (82, 240, 138)),
        ("decal_sign_medbay.png",    "MEDICAL SURGERY & MORGUE",         "TRAUMA BAY // AUTOPSY UNIT X-09",     (72, 235, 198)),
        ("decal_sign_security.png",  "SECURITY CONTROL // ARMORY",       "LEVEL-4 KEYCARD TERMINAL",            (242, 178, 48)),
        ("decal_sign_mainframe.png", "DECK 02 // MU-TH-UR MAINFRAME",    "COOLANT OVERRIDE CORE VAULT",         (245, 142, 46)),
        ("decal_sign_shuttle.png",   "SUB-LEVEL // SHUTTLE LAUNCH BAY",  "USCSS NARCISSUS EVACUATION AIRLOCK",  (242, 72, 56)),
    ]
    f_title = load_font(40, True)
    f_sub = load_font(22, False)
    for fname, title, sub, accent in signs:
        W, H = 768, 256
        img = Image.new("RGBA", (W, H), (14, 18, 20, 232))
        d = ImageDraw.Draw(img)
        d.rectangle([6, 6, W - 7, H - 7], outline=(accent[0], accent[1], accent[2], 210), width=5)
        d.rectangle([16, 16, 34, H - 16], fill=(accent[0], accent[1], accent[2], 235))
        d.rectangle([48, 20, W - 22, 62], fill=(accent[0] // 5, accent[1] // 5, accent[2] // 5, 220))
        d.text((62, 28), "WEYLAND-ACHERON CORPS // USCSS ACHERON", fill=(accent[0], accent[1], accent[2], 230), font=f_sub)
        d.text((54, 86), title, fill=(232, 242, 238, 248), font=f_title)
        d.line([(54, 148), (W - 36, 148)], fill=(accent[0], accent[1], accent[2], 140), width=2)
        d.text((54, 168), sub, fill=(182, 202, 196, 225), font=f_sub)
        # Subtle industrial weathering scratches
        rng = random.Random(hash(fname) & 0xFFFF)
        for _ in range(180):
            x, y = rng.randint(0, W - 1), rng.randint(0, H - 1)
            d.line([(x, y), (x + rng.randint(-14, 14), y + rng.randint(-6, 6))], fill=(18, 22, 24, 120), width=1)
        img.save(os.path.join(OUT_DIR, fname))
    print("Wrote 6 sector signage decals")


# =============================================================================
# 10. WRITE ALL UPGRADED .hela_mat MATERIAL ASSETS WITH REAL NORMAL + ORM MAPS!
# =============================================================================
def write_mat(name, albedo, normal, orm, base_color=(1, 1, 1), metallic=0.5, roughness=0.4,
              ao=1.0, emissive=0.0, uv=(1, 1), triplanar=1, clear_coat=0.0, cc_rough=0.12):
    txt = f"""# HELA Material Asset v2.0
NAME {name}
ALBEDO_MAP {albedo}
NORMAL_MAP {normal}
ORM_MAP {orm}
BASE_COLOR {base_color[0]:.3f} {base_color[1]:.3f} {base_color[2]:.3f}
METALLIC {metallic:.3f}
ROUGHNESS {roughness:.3f}
AO {ao:.3f}
EMISSIVE {emissive:.3f}
UV_SCALE {uv[0]:.3f} {uv[1]:.3f}
TRIPLANAR {triplanar}
CLEAR_COAT {clear_coat:.3f}
CLEAR_COAT_ROUGHNESS {cc_rough:.3f}
"""
    with open(os.path.join(MAT_DIR, f"{name}.hela_mat"), "w", encoding="utf-8", newline="\n") as f:
        f.write(txt)


def write_all_materials():
    t = "assets/textures/xenolab"
    write_mat("xl_bulkhead_steel", f"{t}/xl_panel_bulkhead_diff.png", f"{t}/xl_panel_bulkhead_nor.png", f"{t}/xl_panel_bulkhead_orm.png",
              base_color=(0.94, 0.97, 1.00), metallic=0.62, roughness=0.40, uv=(0.35, 0.35), triplanar=1)
    write_mat("xl_bulkhead_rib", f"{t}/xl_titanium_rib_diff.png", f"{t}/xl_titanium_rib_nor.png", f"{t}/xl_titanium_rib_orm.png",
              base_color=(0.88, 0.92, 0.96), metallic=0.72, roughness=0.34, uv=(0.65, 0.65), triplanar=1)
    write_mat("xl_lab_wall", f"{t}/xl_lab_composite_diff.png", f"{t}/xl_lab_composite_nor.png", f"{t}/xl_lab_composite_orm.png",
              base_color=(0.96, 0.99, 0.98), metallic=0.12, roughness=0.36, uv=(0.32, 0.32), triplanar=1)
    write_mat("xl_deck_grate", f"{t}/xl_deck_floor_diff.png", f"{t}/xl_deck_floor_nor.png", f"{t}/xl_deck_floor_orm.png",
              base_color=(0.92, 0.96, 1.00), metallic=0.58, roughness=0.32, uv=(0.45, 0.45), triplanar=1, clear_coat=0.32)
    write_mat("xl_hazard_yellow", f"{t}/xl_hazard_stripes_diff.png", f"{t}/xl_hazard_stripes_nor.png", f"{t}/xl_hazard_stripes_orm.png",
              base_color=(1.00, 0.98, 0.92), metallic=0.22, roughness=0.42, uv=(0.85, 0.85), triplanar=1)
    write_mat("xl_blast_door", f"{t}/xeno_blast_door.png", f"{t}/xeno_blast_door_nor.png", f"{t}/xeno_blast_door_orm.png",
              base_color=(1.00, 1.00, 1.00), metallic=0.64, roughness=0.36, uv=(1.0, 1.0), triplanar=0)
    write_mat("xl_xeno_chitin", f"{t}/xenomorph_chitin.png", f"{t}/xenomorph_chitin_nor.png", f"{t}/xenomorph_chitin_orm.png",
              base_color=(0.96, 1.00, 1.00), metallic=0.26, roughness=0.12, uv=(1.0, 1.0), triplanar=0, clear_coat=1.0, cc_rough=0.06)
    write_mat("xl_shuttle_hull", f"{t}/xl_shuttle_hull_diff.png", f"{t}/xl_shuttle_hull_nor.png", f"{t}/xl_shuttle_hull_orm.png",
              base_color=(1.00, 1.00, 1.00), metallic=0.28, roughness=0.30, uv=(1.2, 1.2), triplanar=0, clear_coat=0.35)
    write_mat("xl_hive_resin", f"{t}/xl_hive_resin_diff.png", f"{t}/xl_hive_resin_nor.png", f"{t}/xl_hive_resin_orm.png",
              base_color=(0.92, 0.98, 0.96), metallic=0.20, roughness=0.14, uv=(1.0, 1.0), triplanar=0, clear_coat=0.95, cc_rough=0.08)
    write_mat("xl_weapon_tactical", f"{t}/xl_weapon_tactical_diff.png", f"{t}/xl_weapon_tactical_nor.png", f"{t}/xl_weapon_tactical_orm.png",
              base_color=(0.92, 0.95, 0.98), metallic=0.78, roughness=0.26, uv=(1.0, 1.0), triplanar=0, clear_coat=0.18)
    write_mat("xl_space_viewport", f"{t}/xl_space_viewport.png", "none", "none",
              base_color=(1.0, 1.0, 1.0), metallic=0.05, roughness=0.10, emissive=1.85, uv=(1.0, 1.0), triplanar=0)
    write_mat("xl_emissive_fixture", "none", "none", "none",
              base_color=(0.92, 0.98, 1.00), metallic=0.0, roughness=0.15, emissive=3.20, uv=(1.0, 1.0), triplanar=0)
    write_mat("xl_corrugated_hull", "assets/textures/polyhaven/corrugated_iron_02/corrugated_iron_02_diff.jpg",
              "assets/textures/polyhaven/corrugated_iron_02/corrugated_iron_02_nor.jpg", "none",
              base_color=(0.64, 0.70, 0.76), metallic=0.38, roughness=0.42, uv=(0.55, 0.55), triplanar=1)
    write_mat("xl_wet_coolant_floor", "assets/textures/polyhaven/concrete_floor_worn_001/concrete_floor_worn_001_diff.jpg",
              "assets/textures/polyhaven/concrete_floor_worn_001/concrete_floor_worn_001_nor.jpg", "none",
              base_color=(0.56, 0.64, 0.70), metallic=0.22, roughness=0.11, uv=(0.50, 0.50), triplanar=1, clear_coat=0.92, cc_rough=0.06)
    write_mat("xl_crt_screen", f"{t}/xeno_crt_console.png", "none", "none",
              base_color=(1.0, 1.0, 1.0), metallic=0.05, roughness=0.18, emissive=1.75, uv=(1.0, 1.0), triplanar=0)
    write_mat("xl_server_rack", f"{t}/xeno_server_leds.png", "none", "none",
              base_color=(0.95, 0.95, 0.95), metallic=0.36, roughness=0.30, emissive=0.68, uv=(1.0, 1.0), triplanar=0)
    print("Wrote all 16 upgraded xl_*.hela_mat materials!")


if __name__ == "__main__":
    make_panel_bulkhead_pbr()
    make_lab_composite_pbr()
    make_titanium_rib_pbr()
    make_hazard_stripes_pbr()
    make_deck_floor_pbr()
    make_shuttle_hull_pbr()
    make_xenomorph_chitin_pbr()
    make_blast_door_pbr()
    make_hive_resin_pbr()
    make_weapon_tactical_pbr()
    make_space_viewport()
    make_crt_console()
    make_server_leds()
    make_acid_burn_decal()
    make_biohazard_floor_decal()
    make_claw_metal_decal()
    make_warning_breach_decal()
    make_sector_signs()
    write_all_materials()
    print("All photorealistic Xenolab PBR textures, decals & materials generated!")
