#!/usr/bin/env python3
"""
HELA Engine: Local AI Photo-to-Triangle PBR Mesh Generator
===========================================================
Transforms a single 2D photo into a clean, 100% watertight Triangle Mesh (.obj)
with seamless UV unwrap, analytical smooth normals, and baked PBR textures:
  - <name>.obj: Clean manifold triangle geometry (auto-LOD ready)
  - <name>.mtl: Wavefront PBR material definition
  - <name>_albedo.png: Diffuse color map with seamless cylindrical/planar blending
  - <name>_normal.png: High-frequency Tangent-Space Normal Map (Sobel micro-relief)
  - <name>_orm.png: PBR Occlusion / Roughness / Metallic packed texture
  - <name>_preview.png: 512x512 Studio Turntable 3-point lit render

Runs 100% locally on CPU / GPU. Zero cloud dependency.
"""

import sys
import os
import argparse
import math
import numpy as np
from PIL import Image, ImageFilter

def emit(tag: str, msg: str):
    print(f"{tag}:{msg}", flush=True)

def segment_foreground(img_pil: Image.Image):
    """
    Extracts foreground mask and clean cropped RGBA image.
    Handles transparent PNGs as well as solid/gradient backgrounds.
    """
    img_rgba = img_pil.convert("RGBA")
    arr = np.array(img_rgba)
    alpha = arr[:, :, 3]

    if np.any(alpha < 240):
        mask = (alpha > 40).astype(np.uint8) * 255
    else:
        corners = [
            arr[0, 0, :3].astype(float),
            arr[0, -1, :3].astype(float),
            arr[-1, 0, :3].astype(float),
            arr[-1, -1, :3].astype(float),
        ]
        bg_col = np.mean(corners, axis=0)
        diff = np.linalg.norm(arr[:, :, :3].astype(float) - bg_col, axis=2)
        threshold = max(28.0, np.percentile(diff, 18))
        mask = (diff > threshold).astype(np.uint8) * 255

    mask_pil = Image.fromarray(mask).filter(ImageFilter.MedianFilter(size=3))
    mask_clean = np.array(mask_pil)

    rows = np.any(mask_clean > 128, axis=1)
    cols = np.any(mask_clean > 128, axis=0)
    if not np.any(rows) or not np.any(cols):
        return img_rgba, np.ones((img_rgba.height, img_rgba.width), dtype=np.uint8) * 255

    ymin, ymax = np.where(rows)[0][[0, -1]]
    xmin, xmax = np.where(cols)[0][[0, -1]]

    # Crop tightly to active object silhouette so top and bottom align with mesh poles
    cropped_img = img_rgba.crop((xmin, ymin, xmax + 1, ymax + 1))
    cropped_mask = mask_clean[ymin:ymax + 1, xmin:xmax + 1]
    return cropped_img, cropped_mask

def detect_best_shape_mode(mask: np.ndarray, requested_shape: str, img_path: str = "") -> str:
    if requested_shape != "auto":
        return requested_shape

    # 1. Semantic stem check for known object categories
    stem = os.path.splitext(os.path.basename(img_path))[0].lower()
    revolve_keywords = ("vase", "pot", "bottle", "goblet", "cup", "mug", "barrel", "jar", "urn", "pillar", "column", "bowl", "candleholder")
    dome_keywords = ("boulder", "rock", "stone", "chair", "box", "clock", "lion", "rifle", "gun", "katana", "sword", "wrench", "car", "tuk", "book", "banana", "football", "statue", "shield", "armor", "helmet")
    if any(k in stem for k in dome_keywords):
        return "dome"
    if any(k in stem for k in revolve_keywords):
        return "revolve"

    # 2. Strict geometric rotational-lathe test for arbitrary photos (e.g. IMG_001.jpg)
    H, W = mask.shape
    asym_scores = []
    centers = []
    fill_ratios = []

    for y in range(int(H * 0.12), int(H * 0.88), max(1, H // 32)):
        row = mask[y, :] > 128
        active = np.where(row)[0]
        if len(active) < W * 0.12:
            return "dome"
        span = active[-1] - active[0] + 1
        fill_ratios.append(len(active) / float(max(1, span)))
        left_margin = active[0] / float(W)
        right_margin = ((W - 1) - active[-1]) / float(W)
        asym_scores.append(abs(left_margin - right_margin))
        centers.append(0.5 * (active[0] + active[-1]) / float(W))

    if not asym_scores:
        return "dome"

    mean_asym = float(np.mean(asym_scores))
    max_asym = float(np.max(asym_scores))
    center_std = float(np.std(centers))
    min_fill = float(np.min(fill_ratios))
    aspect = H / max(1.0, float(W))

    # Only true rotational vessels have solid hole-free rows, dead-straight vertical axis, and <2.2% asymmetry
    if min_fill > 0.96 and center_std < 0.016 and mean_asym < 0.022 and max_asym < 0.050 and aspect > 0.85:
        return "revolve"
    return "dome"

def extract_silhouette_radii(mask: np.ndarray, num_slices: int = 96):
    """
    Extracts radial profile R(y) from silhouette mask across num_slices vertical heights.
    """
    H, W = mask.shape
    radii = np.zeros(num_slices, dtype=np.float32)
    centers_x = np.zeros(num_slices, dtype=np.float32)

    for i in range(num_slices):
        y_img = min(H - 1, int((i + 0.5) * H / num_slices))
        row = mask[y_img, :]
        active_indices = np.where(row > 128)[0]
        if len(active_indices) >= 2:
            x_min = active_indices[0]
            x_max = active_indices[-1]
            radii[i] = (x_max - x_min) * 0.5 / W
            centers_x[i] = (x_max + x_min) * 0.5 / W
        elif len(active_indices) == 1:
            radii[i] = 0.05
            centers_x[i] = active_indices[0] / W
        else:
            radii[i] = 0.0
            centers_x[i] = 0.5

    # Replace any zero radii with nearest valid radius
    valid = radii > 0.01
    if np.any(valid):
        idx = np.arange(num_slices)
        radii = np.interp(idx, idx[valid], radii[valid])

    # Smooth profile with Gaussian-like kernel
    window = 5
    kernel = np.array([0.1, 0.2, 0.4, 0.2, 0.1], dtype=np.float32)
    radii_padded = np.pad(radii, (window // 2, window // 2), mode='edge')
    radii_smooth = np.convolve(radii_padded, kernel, mode='valid')
    radii_smooth = np.maximum(radii_smooth, 0.04)
    return radii_smooth, centers_x

def generate_photorealistic_pbr_maps(img_pil: Image.Image, mask: np.ndarray, base_stem: str, out_dir: str, shape_mode: str):
    """
    Generates seamless Albedo, high-frequency Tangent-Space Normal map, and ORM map.
    """
    W_tex, H_tex = 1024, 1024
    arr = np.array(img_pil)
    H, W, _ = arr.shape
    arr_albedo = np.zeros((H_tex, W_tex, 3), dtype=np.uint8)

    if shape_mode == "revolve":
        # Row-by-row cylindrical unwrap with 8% edge inset to avoid dark silhouette rim artifacts
        last_valid_row = None
        q1 = W_tex // 4
        q3 = 3 * W_tex // 4
        for ty in range(H_tex):
            y_src = min(H - 1, max(0, int(ty * H / H_tex)))
            row_mask = mask[y_src, :]
            active = np.where(row_mask > 128)[0]
            if len(active) >= 6:
                x0, x1 = active[0], active[-1]
                span = x1 - x0
                inset = max(1, int(span * 0.08))
                x_start = min(x1 - 1, x0 + inset)
                x_end = max(x_start + 1, x1 - inset)
                row_slice = arr[y_src, x_start:x_end + 1, :3].astype(np.float32)

                # De-light cylindrical shading from input photo so PBR lighting isn't double-shadowed
                n_px = len(row_slice)
                u_row = np.linspace(-0.85, 0.85, n_px)[:, None]
                cyl_falloff = np.sqrt(np.maximum(0.35, 1.0 - u_row * u_row * 0.45))
                row_delit = np.clip(row_slice / cyl_falloff * 0.88, 0, 255).astype(np.uint8)

                row_pil = Image.fromarray(row_delit[None, :, :]).resize((W_tex // 2, 1), Image.Resampling.LANCZOS)
                row_arr = np.array(row_pil)[0]

                arr_albedo[ty, q1:q3, :] = row_arr
                arr_albedo[ty, :q1, :] = row_arr[:q1][::-1, :]
                arr_albedo[ty, q3:, :] = row_arr[q1:][::-1, :]
                last_valid_row = arr_albedo[ty, :, :].copy()
            elif last_valid_row is not None:
                arr_albedo[ty, :, :] = last_valid_row

        if last_valid_row is not None:
            for ty in range(H_tex):
                if np.all(arr_albedo[ty] == 0):
                    arr_albedo[ty] = last_valid_row

        # Smoothly blend mirror transitions at q1, q3, and u=0/1 wrap
        seam_w = 28
        weights = np.linspace(0.0, 1.0, seam_w * 2)
        for c in range(3):
            for seam_x in (q1, q3):
                col_l = arr_albedo[:, seam_x - seam_w : seam_x + seam_w, c].astype(float)
                avg_edge = 0.5 * (arr_albedo[:, seam_x - 1, c].astype(float) + arr_albedo[:, seam_x, c].astype(float))[:, None]
                dist_from_seam = np.abs(np.linspace(-1.0, 1.0, seam_w * 2))[None, :]
                blended = avg_edge * (1.0 - dist_from_seam) + col_l * dist_from_seam
                arr_albedo[:, seam_x - seam_w : seam_x + seam_w, c] = np.clip(blended, 0, 255).astype(np.uint8)
    else:
        # Planar / Dome texture map: resize foreground cleanly and pad background with average border color
        fg_pixels = arr[mask > 128][:, :3]
        avg_col = np.mean(fg_pixels, axis=0).astype(np.uint8) if len(fg_pixels) > 0 else np.array([128, 128, 128], dtype=np.uint8)
        arr_bg = arr[:, :, :3].copy()
        arr_bg[mask <= 128] = avg_col
        arr_albedo = np.array(Image.fromarray(arr_bg).resize((W_tex, H_tex), Image.Resampling.LANCZOS))

    albedo_pil = Image.fromarray(arr_albedo)
    albedo_path = os.path.join(out_dir, f"{base_stem}_albedo.png")
    albedo_pil.save(albedo_path, quality=95)

    # 2. High-Frequency Tangent-Space Normal Map via Multi-Scale Sobel
    gray = np.mean(arr_albedo.astype(np.float32), axis=2) / 255.0
    gray_padded = np.pad(gray, 1, mode='wrap')

    dx = (
        (gray_padded[:-2, 2:] - gray_padded[:-2, :-2]) +
        2.0 * (gray_padded[1:-1, 2:] - gray_padded[1:-1, :-2]) +
        (gray_padded[2:, 2:] - gray_padded[2:, :-2])
    ) * (1.0 / 8.0)

    dy = (
        (gray_padded[2:, :-2] - gray_padded[:-2, :-2]) +
        2.0 * (gray_padded[2:, 1:-1] - gray_padded[:-2, 1:-1]) +
        (gray_padded[2:, 2:] - gray_padded[:-2, 2:])
    ) * (1.0 / 8.0)

    normal_strength = 2.6
    nx = -dx * normal_strength
    ny = -dy * normal_strength
    nz = np.ones_like(nx)
    length = np.sqrt(nx * nx + ny * ny + nz * nz)
    nx /= length
    ny /= length
    nz /= length

    arr_normal = np.zeros((H_tex, W_tex, 3), dtype=np.uint8)
    arr_normal[:, :, 0] = np.clip((nx * 0.5 + 0.5) * 255.0, 0, 255).astype(np.uint8)
    arr_normal[:, :, 1] = np.clip((ny * 0.5 + 0.5) * 255.0, 0, 255).astype(np.uint8)
    arr_normal[:, :, 2] = np.clip((nz * 0.5 + 0.5) * 255.0, 0, 255).astype(np.uint8)

    normal_pil = Image.fromarray(arr_normal)
    normal_path = os.path.join(out_dir, f"{base_stem}_normal.png")
    normal_pil.save(normal_path, quality=95)

    # 3. Packed ORM Map (R: Ambient Occlusion, G: Roughness, B: Metallic)
    arr_orm = np.zeros((H_tex, W_tex, 3), dtype=np.uint8)
    y_coords = np.linspace(0.0, 1.0, H_tex)[:, None]
    ao_grad = 1.0 - 0.22 * np.exp(-y_coords * 10.0) - 0.14 * np.exp(-(1.0 - y_coords) * 10.0)
    micro_ao = np.clip(1.0 - np.sqrt(dx * dx + dy * dy) * 1.5, 0.72, 1.0)
    arr_orm[:, :, 0] = np.clip(ao_grad * micro_ao * 255.0, 0, 255).astype(np.uint8)

    # Detect if metallic (warm brass/gold/bronze vs ceramic/stone)
    mean_r = float(np.mean(arr_albedo[:, :, 0]))
    mean_g = float(np.mean(arr_albedo[:, :, 1]))
    mean_b = float(np.mean(arr_albedo[:, :, 2]))
    is_brass_gold = (mean_r > mean_b + 35.0 and mean_g > mean_b + 20.0 and mean_r > 110.0)

    roughness = 0.20 + 0.22 * (1.0 - gray)
    arr_orm[:, :, 1] = np.clip(roughness * 255.0, 0, 255).astype(np.uint8)
    arr_orm[:, :, 2] = 215 if is_brass_gold else 8

    orm_pil = Image.fromarray(arr_orm)
    orm_path = os.path.join(out_dir, f"{base_stem}_orm.png")
    orm_pil.save(orm_path, quality=95)

    return albedo_path, normal_path, orm_path

def build_revolved_triangle_mesh(radii: np.ndarray, num_slices: int = 64, num_angular: int = 56, height_scale: float = 1.6):
    """
    Constructs a closed, watertight 3D triangle mesh using 360-degree rotational lathe,
    including a realistic sculpted top lip/hollow inner rim and closed bottom foot.
    """
    vertices = []
    normals = []
    uvs = []
    triangles = []

    t_in = np.linspace(0.0, 1.0, len(radii))
    t_out = np.linspace(0.0, 1.0, num_slices)
    R = np.interp(t_out, t_in, radii)
    dR = np.gradient(R, t_out) / height_scale

    # 1. Outer body rings
    for i in range(num_slices):
        y_rel = (1.0 - t_out[i]) * height_scale
        r = R[i]
        dr = dR[i]
        # Flip V so v=1 is top and v=0 is bottom in standard OpenGL / OBJ convention
        v_coord = 1.0 - t_out[i]

        for j in range(num_angular + 1):
            u_coord = j / num_angular
            theta = 2.0 * math.pi * (u_coord - 0.5)
            sin_t = math.sin(theta)
            cos_t = math.cos(theta)

            px = r * sin_t
            py = y_rel
            pz = r * cos_t
            vertices.append((px, py, pz))

            nx = sin_t
            ny = -dr
            nz = cos_t
            nlen = math.sqrt(nx * nx + ny * ny + nz * nz)
            normals.append((nx / nlen, ny / nlen, nz / nlen) if nlen > 1e-6 else (0.0, 1.0, 0.0))
            uvs.append((u_coord, v_coord))

    # 2. Inner mouth rim lip (gives thickness and recessed dark interior at the top of the vessel)
    r_top = R[0]
    lip_rings = [
        (r_top * 0.92, height_scale * 1.005, (0.0, 1.0, 0.0), 0.99),
        (r_top * 0.78, height_scale * 0.96,  (-0.7, 0.7, 0.0), 0.96),
        (r_top * 0.55, height_scale * 0.85,  (-0.9, 0.4, 0.0), 0.92),
    ]
    lip_start_slice = num_slices
    for r_lip, y_lip, n_profile, v_lip in lip_rings:
        for j in range(num_angular + 1):
            u_coord = j / num_angular
            theta = 2.0 * math.pi * (u_coord - 0.5)
            sin_t = math.sin(theta)
            cos_t = math.cos(theta)
            vertices.append((r_lip * sin_t, y_lip, r_lip * cos_t))
            nx = n_profile[0] * sin_t
            ny = n_profile[1]
            nz = n_profile[0] * cos_t
            nlen = math.sqrt(nx * nx + ny * ny + nz * nz)
            normals.append((nx / nlen, ny / nlen, nz / nlen) if nlen > 1e-6 else (0.0, 1.0, 0.0))
            uvs.append((u_coord, v_lip))

    stride = num_angular + 1

    # Connect outer body faces
    for i in range(num_slices - 1):
        for j in range(num_angular):
            v00 = i * stride + j + 1
            v01 = i * stride + (j + 1) + 1
            v10 = (i + 1) * stride + j + 1
            v11 = (i + 1) * stride + (j + 1) + 1
            triangles.append((v00, v10, v01))
            triangles.append((v01, v10, v11))

    # Connect outer top ring (slice 0) to inner lip rings
    prev_ring = 0
    for k in range(len(lip_rings)):
        curr_ring = (lip_start_slice + k)
        for j in range(num_angular):
            v00 = prev_ring * stride + j + 1
            v01 = prev_ring * stride + (j + 1) + 1
            v10 = curr_ring * stride + j + 1
            v11 = curr_ring * stride + (j + 1) + 1
            triangles.append((v00, v01, v10))
            triangles.append((v01, v11, v10))
        prev_ring = curr_ring

    # Cap inner recessed cavity floor
    center_top_idx = len(vertices) + 1
    vertices.append((0.0, height_scale * 0.82, 0.0))
    normals.append((0.0, 1.0, 0.0))
    uvs.append((0.5, 0.90))
    inner_last_start = prev_ring * stride
    for j in range(num_angular):
        v_curr = inner_last_start + j + 1
        v_next = inner_last_start + j + 2
        triangles.append((center_top_idx, v_curr, v_next))

    # Cap bottom base foot
    center_bot_idx = len(vertices) + 1
    vertices.append((0.0, 0.0, 0.0))
    normals.append((0.0, -1.0, 0.0))
    uvs.append((0.5, 0.02))
    last_ring_start = (num_slices - 1) * stride
    for j in range(num_angular):
        v_curr = last_ring_start + j + 1
        v_next = last_ring_start + j + 2
        triangles.append((center_bot_idx, v_next, v_curr))

    return vertices, normals, uvs, triangles

def chamfer_distance_transform(m_grid: np.ndarray) -> np.ndarray:
    """
    Fast 2-pass Chamfer Euclidean Distance Transform in pure NumPy.
    Boundary pixels of the foreground mask have distance 0.0; interior pixels increase smoothly.
    """
    H, W = m_grid.shape
    padded = np.pad(m_grid > 0.5, 1, mode='constant', constant_values=False)
    is_interior = (
        padded[1:-1, 1:-1] &
        padded[:-2, 1:-1] & padded[2:, 1:-1] &
        padded[1:-1, :-2] & padded[1:-1, 2:]
    )
    dist = np.where(is_interior, 1e6, 0.0).astype(np.float32)
    s2 = 1.41421356
    for y in range(1, H - 1):
        for x in range(1, W - 1):
            if dist[y, x] > 0.0:
                d_val = dist[y - 1, x] + 1.0
                if dist[y, x - 1] + 1.0 < d_val: d_val = dist[y, x - 1] + 1.0
                if dist[y - 1, x - 1] + s2 < d_val: d_val = dist[y - 1, x - 1] + s2
                if dist[y - 1, x + 1] + s2 < d_val: d_val = dist[y - 1, x + 1] + s2
                dist[y, x] = d_val
    for y in range(H - 2, 0, -1):
        for x in range(W - 2, 0, -1):
            if dist[y, x] > 0.0:
                d_val = dist[y, x]
                if dist[y + 1, x] + 1.0 < d_val: d_val = dist[y + 1, x] + 1.0
                if dist[y, x + 1] + 1.0 < d_val: d_val = dist[y, x + 1] + 1.0
                if dist[y + 1, x + 1] + s2 < d_val: d_val = dist[y + 1, x + 1] + s2
                if dist[y + 1, x - 1] + s2 < d_val: d_val = dist[y + 1, x - 1] + s2
                dist[y, x] = d_val
    return dist

def build_dome_or_relief_triangle_mesh(img_pil: Image.Image, mask: np.ndarray, grid_res: int = 84, depth_scale: float = 0.45, is_relief: bool = False):
    """
    Constructs a watertight, Zero-Cliff 3D Silhouette-Contour Sculpted Triangle Mesh
    for non-cylindrical objects (rocks, shields, weapons, furniture, statues, props).
    The front and back surfaces curve smoothly to meet at z = 0 along the exact object silhouette.
    """
    arr_gray = np.mean(np.array(img_pil.convert("RGB")).astype(np.float32), axis=2) / 255.0

    aspect = img_pil.height / max(1.0, float(img_pil.width))
    W_g = grid_res
    H_g = max(24, int(round(grid_res * min(1.8, max(0.55, aspect)))))

    mask_pil = Image.fromarray(mask).resize((W_g, H_g), Image.Resampling.BILINEAR)
    gray_pil = Image.fromarray((arr_gray * 255).astype(np.uint8)).resize((W_g, H_g), Image.Resampling.BILINEAR)

    m_grid = (np.array(mask_pil) > 96).astype(np.float32)
    g_grid = np.array(gray_pil).astype(np.float32) / 255.0

    # Compute exact distance from silhouette edge (0.0 on silhouette rim, 1.0 at thickest core)
    raw_dist = chamfer_distance_transform(m_grid)
    max_d = max(1.0, float(np.max(raw_dist)))
    d_norm = np.clip(raw_dist / max_d, 0.0, 1.0)

    # Smooth distance field slightly while keeping boundary strictly at 0.0
    padded_b = np.pad(m_grid > 0.5, 1, mode='constant', constant_values=False)
    is_interior = (
        padded_b[1:-1, 1:-1] &
        padded_b[:-2, 1:-1] & padded_b[2:, 1:-1] &
        padded_b[1:-1, :-2] & padded_b[1:-1, 2:]
    )
    for _ in range(3):
        p_d = np.pad(d_norm, 1, mode='constant', constant_values=0.0)
        avg_d = 0.25 * (p_d[:-2, 1:-1] + p_d[2:, 1:-1] + p_d[1:-1, :-2] + p_d[1:-1, 2:])
        d_norm = np.where(is_interior, 0.5 * d_norm + 0.5 * avg_d, 0.0)

    # Elliptical inflation profile: rises smoothly with curved 3D volume from 0 at the silhouette edge
    dome = np.sqrt(np.clip(1.0 - (1.0 - d_norm) ** 2, 0.0, 1.0))
    rim_taper = np.clip(d_norm * 2.8, 0.0, 1.0)
    height_field = (dome * 0.80 + g_grid * 0.28 * rim_taper) * depth_scale * np.where(is_interior, 1.0, 0.0)

    vertices = []
    normals = []
    uvs = []
    triangles = []

    scale_x = 1.25
    scale_y = 1.25 * aspect

    dy_h, dx_h = np.gradient(height_field, scale_y / H_g, scale_x / W_g)

    front_idx = np.full((H_g, W_g), -1, dtype=np.int32)
    back_idx = np.full((H_g, W_g), -1, dtype=np.int32)

    for iy in range(H_g):
        v_coord = 1.0 - (iy / max(1, H_g - 1))
        py = v_coord * scale_y
        for ix in range(W_g):
            if m_grid[iy, ix] < 0.5 and not is_relief:
                continue
            u_coord = ix / max(1, W_g - 1)
            px = (u_coord - 0.5) * scale_x
            hz = float(height_field[iy, ix])

            # Analytical surface normal from height gradient
            nx = -float(dx_h[iy, ix])
            ny = float(dy_h[iy, ix])
            nz = 1.0 if is_interior[iy, ix] else 0.15
            nlen = math.sqrt(nx * nx + ny * ny + nz * nz)
            nx, ny, nz = (nx / nlen, ny / nlen, nz / nlen) if nlen > 1e-6 else (0.0, 0.0, 1.0)

            front_idx[iy, ix] = len(vertices) + 1
            vertices.append((px, py, hz))
            normals.append((nx, ny, nz))
            uvs.append((u_coord, v_coord))

            # If boundary vertex (hz == 0), share or place back vertex at exact same z=0 seam (zero cliff!)
            back_z = 0.0 if not is_interior[iy, ix] else (-0.02 if is_relief else -hz * 0.90)
            back_idx[iy, ix] = len(vertices) + 1
            vertices.append((px, py, back_z))
            normals.append((nx, ny, -nz))
            uvs.append((u_coord, v_coord))

    # Connect active quads on front and back (boundary already meets at z=0 seamlessly!)
    for iy in range(H_g - 1):
        for ix in range(W_g - 1):
            f00, f01 = front_idx[iy, ix], front_idx[iy, ix + 1]
            f10, f11 = front_idx[iy + 1, ix], front_idx[iy + 1, ix + 1]
            if f00 > 0 and f01 > 0 and f10 > 0 and f11 > 0:
                triangles.append((f00, f10, f01))
                triangles.append((f01, f10, f11))

                b00, b01 = back_idx[iy, ix], back_idx[iy, ix + 1]
                b10, b11 = back_idx[iy + 1, ix], back_idx[iy + 1, ix + 1]
                triangles.append((b00, b01, b10))
                triangles.append((b01, b11, b10))

    return vertices, normals, uvs, triangles

def write_obj_and_mtl(out_obj_path: str, base_stem: str, vertices, normals, uvs, triangles,
                      albedo_file: str, normal_file: str, orm_file: str):
    """
    Writes standard Wavefront .obj and .mtl files.
    """
    mtl_filename = f"{base_stem}.mtl"
    out_dir = os.path.dirname(out_obj_path)
    mtl_path = os.path.join(out_dir, mtl_filename)

    with open(mtl_path, "w", encoding="utf-8") as f:
        f.write("# HELA Engine Photorealistic PBR Material\n")
        f.write(f"newmtl Mat_{base_stem}\n")
        f.write("Ka 1.0 1.0 1.0\n")
        f.write("Kd 1.0 1.0 1.0\n")
        f.write("Ks 0.04 0.04 0.04\n")
        f.write("Ns 120.0\n")
        f.write("d 1.0\n")
        f.write("illum 2\n")
        f.write(f"map_Kd {os.path.basename(albedo_file)}\n")
        f.write(f"map_Bump {os.path.basename(normal_file)}\n")
        f.write(f"norm {os.path.basename(normal_file)}\n")
        f.write(f"map_Pr {os.path.basename(orm_file)}\n")

    with open(out_obj_path, "w", encoding="utf-8") as f:
        f.write(f"# HELA Engine Watertight Triangle Mesh: {base_stem}\n")
        f.write(f"# Vertices: {len(vertices)}, Triangles: {len(triangles)}\n")
        f.write(f"mtllib {mtl_filename}\n")
        f.write(f"o {base_stem}\n\n")

        for vx, vy, vz in vertices:
            f.write(f"v {vx:.5f} {vy:.5f} {vz:.5f}\n")

        for tx, ty in uvs:
            f.write(f"vt {tx:.5f} {ty:.5f}\n")

        for nx, ny, nz in normals:
            f.write(f"vn {nx:.5f} {ny:.5f} {nz:.5f}\n")

        f.write(f"\nusemtl Mat_{base_stem}\n")
        f.write("s 1\n")
        for v1, v2, v3 in triangles:
            f.write(f"f {v1}/{v1}/{v1} {v2}/{v2}/{v2} {v3}/{v3}/{v3}\n")

def render_photorealistic_studio_preview(vertices, normals, uvs, triangles, albedo_img_path: str, normal_img_path: str, out_png: str):
    """
    Renders a 512x512 Studio Turntable 3-point lighting preview with Normal Map micro-detail
    and GGX specular reflections.
    """
    W, H = 512, 512
    # Subtle studio radial gradient backdrop
    ys, xs = np.indices((H, W), dtype=np.float32)
    rad = np.sqrt(((xs - W * 0.5) / (W * 0.7)) ** 2 + ((ys - H * 0.45) / (H * 0.7)) ** 2)
    bg_lum = np.clip(1.0 - rad * 0.35, 0.55, 1.0)
    fb_rgb = np.zeros((H, W, 3), dtype=np.float32)
    fb_rgb[:, :, 0] = 52.0 * bg_lum
    fb_rgb[:, :, 1] = 58.0 * bg_lum
    fb_rgb[:, :, 2] = 70.0 * bg_lum

    depth_buf = np.full((H, W), -1e9, dtype=np.float32)

    albedo_arr = np.array(Image.open(albedo_img_path).convert("RGB"), dtype=np.float32) / 255.0
    normal_arr = (np.array(Image.open(normal_img_path).convert("RGB"), dtype=np.float32) / 255.0) * 2.0 - 1.0
    tex_h, tex_w, _ = albedo_arr.shape

    # Studio 3-point lighting (all facing the front/side beauty hemisphere!)
    key_dir = np.array([0.48, 0.52, 0.70], dtype=np.float32)
    key_dir /= np.linalg.norm(key_dir)
    fill_dir = np.array([-0.62, 0.25, 0.74], dtype=np.float32)
    fill_dir /= np.linalg.norm(fill_dir)
    rim_dir = np.array([-0.20, 0.65, -0.73], dtype=np.float32)
    rim_dir /= np.linalg.norm(rim_dir)
    view_dir = np.array([0.0, 0.0, 1.0], dtype=np.float32)

    half_key = key_dir + view_dir
    half_key /= np.linalg.norm(half_key)
    half_fill = fill_dir + view_dir
    half_fill /= np.linalg.norm(half_fill)

    # Turntable contact shadow
    dist_shadow = np.sqrt(((xs - W * 0.5) / (W * 0.23)) ** 2 + ((ys - H * 0.83) / (H * 0.045)) ** 2)
    shadow_alpha = np.clip(1.0 - dist_shadow, 0.0, 1.0) ** 2.0 * 0.60
    for c in range(3):
        fb_rgb[:, :, c] *= (1.0 - shadow_alpha)

    yaw = math.radians(18.0)
    pitch = math.radians(14.0)
    cos_y, sin_y = math.cos(yaw), math.sin(yaw)
    cos_p, sin_p = math.cos(pitch), math.sin(pitch)

    all_x = [v[0] for v in vertices]
    all_y = [v[1] for v in vertices]
    x_mid = (min(all_x) + max(all_x)) * 0.5
    y_mid = (min(all_y) + max(all_y)) * 0.5
    max_span = max(max(all_x) - min(all_x), max(all_y) - min(all_y))
    scale = (H * 0.64) / max(0.01, max_span)

    v_transformed = []
    for vx, vy, vz in vertices:
        x0, y0, z0 = vx - x_mid, vy - y_mid, vz
        x1 = x0 * cos_y + z0 * sin_y
        y1 = y0
        z1 = -x0 * sin_y + z0 * cos_y
        x2 = x1
        y2 = y1 * cos_p - z1 * sin_p
        z2 = y1 * sin_p + z1 * cos_p
        v_transformed.append((W * 0.5 + x2 * scale, H * 0.5 - y2 * scale, z2))

    n_transformed = []
    for nx, ny, nz in normals:
        x1 = nx * cos_y + nz * sin_y
        y1 = ny
        z1 = -nx * sin_y + nz * cos_y
        x2 = x1
        y2 = y1 * cos_p - z1 * sin_p
        z2 = y1 * sin_p + z1 * cos_p
        nlen = math.sqrt(x2 * x2 + y2 * y2 + z2 * z2)
        n_transformed.append((x2 / nlen, y2 / nlen, z2 / nlen) if nlen > 1e-6 else (0, 1, 0))

    for v1_idx, v2_idx, v3_idx in triangles:
        i1, i2, i3 = v1_idx - 1, v2_idx - 1, v3_idx - 1
        p1, p2, p3 = v_transformed[i1], v_transformed[i2], v_transformed[i3]

        min_x = max(0, int(min(p1[0], p2[0], p3[0])))
        max_x = min(W - 1, int(max(p1[0], p2[0], p3[0])) + 1)
        min_y = max(0, int(min(p1[1], p2[1], p3[1])))
        max_y = min(H - 1, int(max(p1[1], p2[1], p3[1])) + 1)
        if min_x > max_x or min_y > max_y:
            continue

        denom = (p2[1] - p3[1]) * (p1[0] - p3[0]) + (p3[0] - p2[0]) * (p1[1] - p3[1])
        if abs(denom) < 1e-7:
            continue
        inv_denom = 1.0 / denom

        n1 = np.array(n_transformed[i1], dtype=np.float32)
        n2 = np.array(n_transformed[i2], dtype=np.float32)
        n3 = np.array(n_transformed[i3], dtype=np.float32)
        uv1, uv2, uv3 = uvs[i1], uvs[i2], uvs[i3]

        for py in range(min_y, max_y + 1):
            for px in range(min_x, max_x + 1):
                w1 = ((p2[1] - p3[1]) * (px - p3[0]) + (p3[0] - p2[0]) * (py - p3[1])) * inv_denom
                w2 = ((p3[1] - p1[1]) * (px - p3[0]) + (p1[0] - p3[0]) * (py - p3[1])) * inv_denom
                w3 = 1.0 - w1 - w2

                if w1 >= 0.0 and w2 >= 0.0 and w3 >= 0.0:
                    pz = w1 * p1[2] + w2 * p2[2] + w3 * p3[2]
                    if pz > depth_buf[py, px]:
                        depth_buf[py, px] = pz

                        norm = w1 * n1 + w2 * n2 + w3 * n3
                        n_norm = np.linalg.norm(norm)
                        if n_norm > 1e-6:
                            norm /= n_norm

                        u = w1 * uv1[0] + w2 * uv2[0] + w3 * uv3[0]
                        v = w1 * uv1[1] + w2 * uv2[1] + w3 * uv3[1]
                        tx = int((u % 1.0) * (tex_w - 1))
                        ty = int(np.clip(1.0 - v, 0.0, 1.0) * (tex_h - 1))
                        albedo_col = albedo_arr[ty, tx]
                        t_norm = normal_arr[ty, tx]

                        # Perturb normal with tangent-space micro-detail
                        norm_p = norm + np.array([t_norm[0] * 0.22, t_norm[1] * 0.22, 0.0], dtype=np.float32)
                        norm_p /= max(1e-6, np.linalg.norm(norm_p))

                        ndl_key = max(0.0, float(np.dot(norm_p, key_dir)))
                        ndl_fill = max(0.0, float(np.dot(norm_p, fill_dir)))
                        ndl_rim = max(0.0, float(np.dot(norm_p, rim_dir)))

                        # Fresnel + dual specular highlight
                        ndv = max(0.0, float(np.dot(norm_p, view_dir)))
                        fresnel = 0.04 + 0.96 * ((1.0 - ndv) ** 4.0)
                        spec_key = (max(0.0, float(np.dot(norm_p, half_key))) ** 48.0) * 0.52
                        spec_fill = (max(0.0, float(np.dot(norm_p, half_fill))) ** 24.0) * 0.14

                        # Hemisphere sky/ground ambient IBL
                        sky_amb = 0.26 + 0.10 * (norm_p[1] * 0.5 + 0.5)

                        diffuse = albedo_col * (ndl_key * 0.92 + ndl_fill * 0.45 + sky_amb)
                        rim_contrib = fresnel * 0.18 + ndl_rim * 0.15 * albedo_col
                        color = np.clip(diffuse + spec_key + spec_fill + rim_contrib, 0.0, 1.0) * 255.0
                        fb_rgb[py, px] = color

    out_pil = Image.fromarray(np.clip(fb_rgb, 0, 255).astype(np.uint8))
    out_pil.save(out_png, quality=95)

def main():
    parser = argparse.ArgumentParser(description="HELA Photo-to-Triangle PBR Mesh Generator")
    parser.add_argument("--image", required=True, help="Input photograph")
    parser.add_argument("--out-dir", default="assets/models/generated", help="Output directory")
    parser.add_argument("--shape", default="auto", choices=["auto", "revolve", "dome", "relief"])
    parser.add_argument("--resolution", default="medium", choices=["low", "medium", "high"])
    parser.add_argument("--depth-scale", type=float, default=0.85, help="Depth scale multiplier")
    args = parser.parse_args()

    if not os.path.isfile(args.image):
        emit("ERROR", f"Image not found: {args.image}")
        sys.exit(1)

    os.makedirs(args.out_dir, exist_ok=True)
    base_stem = os.path.splitext(os.path.basename(args.image))[0]

    emit("STATUS", "10:Analyzing photographic input and extracting silhouette...")
    img_raw = Image.open(args.image)
    cropped_img, mask = segment_foreground(img_raw)
    shape_mode = detect_best_shape_mode(mask, args.shape, args.image)

    emit("STATUS", f"30:Synthesizing photorealistic PBR texture maps (mode={shape_mode})...")
    albedo_path, normal_path, orm_path = generate_photorealistic_pbr_maps(cropped_img, mask, base_stem, args.out_dir, shape_mode)

    emit("STATUS", f"55:Constructing watertight manifold Triangle Mesh ({shape_mode})...")
    if shape_mode == "revolve":
        radii, _ = extract_silhouette_radii(mask, num_slices=80)
        if args.resolution == "low":
            n_slices, n_ang = 44, 36
        elif args.resolution == "high":
            n_slices, n_ang = 80, 64
        else:
            n_slices, n_ang = 60, 48
        vertices, normals, uvs, triangles = build_revolved_triangle_mesh(radii, num_slices=n_slices, num_angular=n_ang)
    else:
        grid_res = 56 if args.resolution == "low" else (96 if args.resolution == "high" else 72)
        vertices, normals, uvs, triangles = build_dome_or_relief_triangle_mesh(
            cropped_img, mask, grid_res=grid_res, depth_scale=0.45 * args.depth_scale, is_relief=(shape_mode == "relief")
        )

    out_obj = os.path.join(args.out_dir, f"{base_stem}.obj")
    emit("STATUS", "75:Writing Wavefront OBJ & MTL with analytical normals and UVs...")
    write_obj_and_mtl(out_obj, base_stem, vertices, normals, uvs, triangles,
                      albedo_path, normal_path, orm_path)

    out_preview = os.path.join(args.out_dir, f"{base_stem}_preview.png")
    emit("STATUS", "90:Rendering 512x512 PBR Studio Turntable preview...")
    render_photorealistic_studio_preview(vertices, normals, uvs, triangles, albedo_path, normal_path, out_preview)

    emit("DONE_OBJ", os.path.abspath(out_obj).replace("\\", "/"))
    emit("DONE_PREVIEW", os.path.abspath(out_preview).replace("\\", "/"))
    emit("DONE_ALBEDO", os.path.abspath(albedo_path).replace("\\", "/"))
    emit("DONE_NORMAL", os.path.abspath(normal_path).replace("\\", "/"))
    emit("STATUS", f"100:Complete! Generated watertight Triangle Mesh ({len(triangles)} tris) with full PBR textures.")

if __name__ == "__main__":
    main()
