#!/usr/bin/env python3
"""Download curated CC0 Poly Haven HDRIs and high-detail TLOU showcase glTF models
(fast parallel 1K PBR glTF + 2K Pure Sky HDRIs), verify every file on disk,
and compute accurate model bounding boxes for grounding."""

from __future__ import annotations

import json
import math
import time
import urllib.parse
import urllib.request
from concurrent.futures import ThreadPoolExecutor, as_completed
from pathlib import Path
from typing import Any

REPO_ROOT = Path(__file__).resolve().parents[1]
ASSETS_DIR = REPO_ROOT / "assets"
HDRI_DIR = ASSETS_DIR / "textures" / "hdri"
TLOU_MODELS_DIR = ASSETS_DIR / "models" / "tlou_showcase"
POLYHAVEN_MODELS_DIR = ASSETS_DIR / "models" / "polyhaven"
MANIFEST_PATH = REPO_ROOT / "tools" / "model_bounds.json"

USER_AGENT = "HELAEngine-TLOUShowcase/1.0 (+https://polyhaven.com)"

HDRI_IDS = [
    ("kloofendal_28d_misty_puresky", "2k"),
    ("belfast_sunset_puresky", "2k"),
    ("industrial_sunset_02_puresky", "2k"),
]

# 1K glTF = crisp 1024x1024 PBR maps (albedo + normal + ARM), fast download & fast GPU upload
MODEL_SPECS: list[tuple[str, str]] = [
    # Hero Urban Ruins & Street Landmarks
    ("covered_car", "1k"),
    ("modular_urban_apartments_facade", "1k"),
    ("modular_factory_facade", "1k"),
    ("modular_electricity_poles", "1k"),
    ("fire_hydrant", "1k"),
    ("water_manhole_cover", "1k"),
    ("modular_street_seating", "1k"),
    ("barrel_stove", "1k"),
    ("old_tyre", "1k"),
    ("trashbag", "1k"),
    ("cardboard_box_01", "1k"),
    ("propane_tank", "1k"),
    ("crowbar_01", "1k"),
    ("WetFloorSign_01", "1k"),
    # Hero Trees, Deadwood & Overgrowth Foliage (game-ready polycounts)
    ("pine_sapling_medium", "1k"),
    ("pine_sapling_small", "1k"),
    ("fir_sapling", "1k"),
    ("fir_sapling_medium", "1k"),
    ("island_tree_01", "1k"),
    ("island_tree_02", "1k"),
    ("dead_tree_trunk", "1k"),
    ("dead_tree_trunk_02", "1k"),
    ("tree_stump_01", "1k"),
    ("bark_debris_01", "1k"),
    ("dry_branches_medium_01", "1k"),
    ("grass_medium_01", "1k"),
    ("moss_01", "1k"),
    ("nettle_plant", "1k"),
    ("weed_plant_02", "1k"),
    ("shrub_03", "1k"),
    ("rock_moss_set_02", "1k"),
    ("root_cluster_01", "1k"),
]

MAX_TOTAL_MODEL_BYTES = 35 * 1024 * 1024  # Skip monstrous raw >35MB photogrammetry scans


def http_get_json(url: str, retries: int = 3) -> Any:
    for attempt in range(retries):
        req = urllib.request.Request(url, headers={"User-Agent": USER_AGENT})
        try:
            with urllib.request.urlopen(req, timeout=25) as resp:
                return json.loads(resp.read().decode("utf-8"))
        except Exception:
            if attempt + 1 == retries:
                raise
            time.sleep(1.0 * (attempt + 1))


def download_file(url: str, dest: Path, expected_size: int | None = None, retries: int = 3) -> bool:
    dest.parent.mkdir(parents=True, exist_ok=True)
    if dest.is_file() and dest.stat().st_size > 0:
        if expected_size is None or dest.stat().st_size == expected_size:
            return True

    tmp = dest.with_suffix(dest.suffix + ".part")
    for attempt in range(retries):
        req = urllib.request.Request(url, headers={"User-Agent": USER_AGENT})
        try:
            with urllib.request.urlopen(req, timeout=45) as resp:
                data = resp.read()
            if not data:
                raise RuntimeError("Empty response")
            tmp.write_bytes(data)
            if dest.exists():
                dest.unlink()
            tmp.rename(dest)
            return True
        except Exception as exc:
            if tmp.exists():
                tmp.unlink(missing_ok=True)
            if attempt + 1 == retries:
                print(f"  [FAIL] {dest.name}: {exc}", flush=True)
                return False
            time.sleep(1.0 * (attempt + 1))
    return False


def download_hdri(asset_id: str, res: str) -> tuple[str, bool, str]:
    dest = HDRI_DIR / f"{asset_id}_{res}.hdr"
    if dest.is_file() and dest.stat().st_size > 100000:
        head = dest.read_bytes()[:32]
        if head.startswith(b"#?RADIANCE") or head.startswith(b"#?RGBE"):
            return asset_id, True, str(dest.relative_to(REPO_ROOT)).replace("\\", "/")

    files = http_get_json(f"https://api.polyhaven.com/files/{asset_id}")
    hdri_node = files.get("hdri", {})
    chosen_res = res if res in hdri_node else next(iter(hdri_node.keys()), None)
    if not chosen_res:
        return asset_id, False, "No hdri block in API response"
    hdr_entry = hdri_node[chosen_res].get("hdr")
    if not hdr_entry or "url" not in hdr_entry:
        return asset_id, False, f"No .hdr entry for {chosen_res}"
    dest = HDRI_DIR / f"{asset_id}_{chosen_res}.hdr"
    ok = download_file(hdr_entry["url"], dest, hdr_entry.get("size"))
    if ok:
        head = dest.read_bytes()[:32]
        if not (head.startswith(b"#?RADIANCE") or head.startswith(b"#?RGBE")):
            return asset_id, False, "Invalid RADIANCE header"
        return asset_id, True, str(dest.relative_to(REPO_ROOT)).replace("\\", "/")
    return asset_id, False, "Download failed"


def fetch_model_manifest(asset_id: str, preferred_res: str) -> tuple[str, Path | None, list[tuple[str, Path, int | None]], str]:
    try:
        files = http_get_json(f"https://api.polyhaven.com/files/{asset_id}")
    except Exception as exc:
        return asset_id, None, [], f"API error: {exc}"
    gltf_root = files.get("gltf", {})
    if not gltf_root:
        return asset_id, None, [], "No gltf section"

    res = preferred_res if preferred_res in gltf_root else ("1k" if "1k" in gltf_root else next(iter(gltf_root.keys())))
    entry = gltf_root[res].get("gltf")
    if not entry or "url" not in entry:
        return asset_id, None, [], f"Missing gltf entry at {res}"

    includes = entry.get("include", {}) or {}
    total_sz = int(entry.get("size") or 0) + sum(
        int(v.get("size") or 0) for v in includes.values() if isinstance(v, dict)
    )
    if total_sz > MAX_TOTAL_MODEL_BYTES:
        return asset_id, None, [], f"Skipped oversized raw scan ({total_sz / 1e6:.1f} MB > {MAX_TOTAL_MODEL_BYTES / 1e6:.0f} MB)"

    out_dir = TLOU_MODELS_DIR / asset_id
    out_dir.mkdir(parents=True, exist_ok=True)

    main_url = entry["url"]
    main_filename = Path(urllib.parse.urlparse(main_url).path).name
    main_dest = out_dir / main_filename

    downloads: list[tuple[str, Path, int | None]] = [
        (main_url, main_dest, entry.get("size"))
    ]
    for rel_inc, inc_info in includes.items():
        if not isinstance(inc_info, dict) or "url" not in inc_info:
            continue
        inc_dest = out_dir / Path(rel_inc)
        downloads.append((inc_info["url"], inc_dest, inc_info.get("size")))

    return asset_id, main_dest, downloads, ""


def _mat4_identity() -> list[float]:
    return [
        1.0, 0.0, 0.0, 0.0,
        0.0, 1.0, 0.0, 0.0,
        0.0, 0.0, 1.0, 0.0,
        0.0, 0.0, 0.0, 1.0,
    ]


def _mat4_mul(a: list[float], b: list[float]) -> list[float]:
    out = [0.0] * 16
    for col in range(4):
        for row in range(4):
            out[col * 4 + row] = (
                a[0 * 4 + row] * b[col * 4 + 0]
                + a[1 * 4 + row] * b[col * 4 + 1]
                + a[2 * 4 + row] * b[col * 4 + 2]
                + a[3 * 4 + row] * b[col * 4 + 3]
            )
    return out


def _mat4_from_trs(t: list[float], q: list[float], s: list[float]) -> list[float]:
    x, y, z, w = q
    xx, yy, zz = x * x, y * y, z * z
    xy, xz, yz = x * y, x * z, y * z
    wx, wy, wz = w * x, w * y, w * z
    sx, sy, sz = s
    return [
        (1.0 - 2.0 * (yy + zz)) * sx, (2.0 * (xy + wz)) * sx, (2.0 * (xz - wy)) * sx, 0.0,
        (2.0 * (xy - wz)) * sy, (1.0 - 2.0 * (xx + zz)) * sy, (2.0 * (yz + wx)) * sy, 0.0,
        (2.0 * (xz + wy)) * sz, (2.0 * (yz - wx)) * sz, (1.0 - 2.0 * (xx + yy)) * sz, 0.0,
        t[0], t[1], t[2], 1.0,
    ]


def _transform_pt(m: list[float], p: tuple[float, float, float]) -> tuple[float, float, float]:
    px, py, pz = p
    return (
        m[0] * px + m[4] * py + m[8] * pz + m[12],
        m[1] * px + m[5] * py + m[9] * pz + m[13],
        m[2] * px + m[6] * py + m[10] * pz + m[14],
    )


def compute_gltf_bounds(gltf_path: Path) -> dict[str, Any] | None:
    try:
        data = json.loads(gltf_path.read_text(encoding="utf-8"))
    except Exception:
        return None
    accessors = data.get("accessors", []) or []
    meshes = data.get("meshes", []) or []
    nodes = data.get("nodes", []) or []
    scenes = data.get("scenes", []) or []
    scene_idx = data.get("scene", 0)
    roots = scenes[scene_idx].get("nodes", []) if scene_idx < len(scenes) else list(range(len(nodes)))

    mn = [math.inf, math.inf, math.inf]
    mx = [-math.inf, -math.inf, -math.inf]
    mesh_count = 0

    def visit(node_idx: int, parent_m: list[float]) -> None:
        nonlocal mesh_count
        if node_idx < 0 or node_idx >= len(nodes):
            return
        nd = nodes[node_idx]
        if "matrix" in nd and len(nd["matrix"]) == 16:
            local_m = [float(v) for v in nd["matrix"]]
        else:
            t = [float(v) for v in nd.get("translation", [0.0, 0.0, 0.0])]
            q = [float(v) for v in nd.get("rotation", [0.0, 0.0, 0.0, 1.0])]
            s = [float(v) for v in nd.get("scale", [1.0, 1.0, 1.0])]
            local_m = _mat4_from_trs(t, q, s)
        world_m = _mat4_mul(parent_m, local_m)

        if "mesh" in nd:
            m_idx = nd["mesh"]
            if 0 <= m_idx < len(meshes):
                mesh_count += 1
                for prim in meshes[m_idx].get("primitives", []) or []:
                    pos_acc_idx = (prim.get("attributes") or {}).get("POSITION")
                    if pos_acc_idx is None or pos_acc_idx >= len(accessors):
                        continue
                    acc = accessors[pos_acc_idx]
                    amin = acc.get("min")
                    amax = acc.get("max")
                    if not (amin and amax and len(amin) >= 3 and len(amax) >= 3):
                        continue
                    for ix in (0, 1):
                        for iy in (0, 1):
                            for iz in (0, 1):
                                corner = (
                                    float(amax[0] if ix else amin[0]),
                                    float(amax[1] if iy else amin[1]),
                                    float(amax[2] if iz else amin[2]),
                                )
                                wp = _transform_pt(world_m, corner)
                                for k in range(3):
                                    mn[k] = min(mn[k], wp[k])
                                    mx[k] = max(mx[k], wp[k])

        for ch in nd.get("children", []) or []:
            visit(ch, world_m)

    ident = _mat4_identity()
    for r in roots:
        visit(r, ident)

    if not all(math.isfinite(v) for v in mn + mx):
        return None
    size = [round(mx[k] - mn[k], 4) for k in range(3)]
    return {
        "path": str(gltf_path.relative_to(REPO_ROOT)).replace("\\", "/"),
        "min": [round(v, 4) for v in mn],
        "max": [round(v, 4) for v in mx],
        "size": size,
        "meshes": mesh_count,
    }


def main() -> int:
    print("=== [1/3] Verifying 2K Pure Sky HDRIs ===", flush=True)
    HDRI_DIR.mkdir(parents=True, exist_ok=True)
    hdri_results: dict[str, str] = {}
    for asset_id, res in HDRI_IDS:
        aid, ok, info = download_hdri(asset_id, res)
        print(f"  [{'OK' if ok else 'ERR'}] HDRI {aid}: {info}", flush=True)
        if ok:
            hdri_results[aid] = info

    # Clean partial remnants from any interrupted 2k run so 1k gltf names stay clean
    if TLOU_MODELS_DIR.is_dir():
        for part in TLOU_MODELS_DIR.rglob("*.part"):
            part.unlink(missing_ok=True)
        for old2k in TLOU_MODELS_DIR.rglob("*_2k.*"):
            old2k.unlink(missing_ok=True)

    print("\n=== [2/3] Fetching Manifests & Downloading 1K TLOU Models (10 workers) ===", flush=True)
    TLOU_MODELS_DIR.mkdir(parents=True, exist_ok=True)

    all_tasks: list[tuple[str, str, Path, int | None]] = []
    model_main: dict[str, Path] = {}
    with ThreadPoolExecutor(max_workers=8) as pool:
        futs = [pool.submit(fetch_model_manifest, aid, res) for aid, res in MODEL_SPECS]
        for fut in as_completed(futs):
            aid, main_dest, dl_list, err = fut.result()
            if err or main_dest is None:
                print(f"  [ERR] Manifest {aid}: {err}", flush=True)
                continue
            model_main[aid] = main_dest
            for url, dest, sz in dl_list:
                all_tasks.append((aid, url, dest, sz))

    total_files = len(all_tasks)
    print(f"Queued {total_files} files across {len(model_main)} models...", flush=True)
    done_files = 0
    failed_by_model: dict[str, int] = {}
    with ThreadPoolExecutor(max_workers=10) as pool:
        fut_map = {
            pool.submit(download_file, url, dest, sz): (aid, dest.name)
            for aid, url, dest, sz in all_tasks
        }
        for fut in as_completed(fut_map):
            aid, fname = fut_map[fut]
            ok = fut.result()
            done_files += 1
            if not ok:
                failed_by_model[aid] = failed_by_model.get(aid, 0) + 1
            if done_files % 15 == 0 or done_files == total_files:
                print(f"  Progress: {done_files}/{total_files} files downloaded...", flush=True)

    ok_models = sum(1 for aid in model_main if aid not in failed_by_model)
    print(f"\nCompleted {ok_models}/{len(MODEL_SPECS)} TLOU models (failed: {failed_by_model}).", flush=True)

    print("\n=== [3/3] Computing glTF Bounding Boxes for Grounding Manifest ===", flush=True)
    bounds_map: dict[str, Any] = {"hdris": hdri_results, "models": {}}
    for root_dir in (TLOU_MODELS_DIR, POLYHAVEN_MODELS_DIR):
        if not root_dir.is_dir():
            continue
        for gltf_file in sorted(root_dir.rglob("*.gltf")):
            info = compute_gltf_bounds(gltf_file)
            if info:
                key = gltf_file.parent.name
                if key not in bounds_map["models"] or "tlou_showcase" in info["path"]:
                    bounds_map["models"][key] = info

    MANIFEST_PATH.parent.mkdir(parents=True, exist_ok=True)
    MANIFEST_PATH.write_text(json.dumps(bounds_map, indent=2), encoding="utf-8")
    print(f"Wrote bounds for {len(bounds_map['models'])} glTF models to {MANIFEST_PATH}", flush=True)
    return 0 if ok_models >= 20 and len(hdri_results) >= 2 else 1


if __name__ == "__main__":
    raise SystemExit(main())
