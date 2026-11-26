#!/usr/bin/env python3
"""
Download curated CC0 Photorealistic PBR glTF models for Meedumgala Halt:
- Kerosene Lanterns & Industrial Lamps
- Wooden Desks & Chairs for Station Master office
- Weathered Rusty Barrels for Generator Shed
- Massive Cliff Rocks for Tunnel No. 18 Portal
- Iron Gate & Tool props
"""

import json
import os
import urllib.request
from concurrent.futures import ThreadPoolExecutor

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
DEST_DIR = os.path.join(ROOT, "assets", "models", "meedumgala")
os.makedirs(DEST_DIR, exist_ok=True)

HEADERS = {"User-Agent": "HelaEngine-MeedumgalaBuilder/1.0 (+https://polyhaven.com)"}

MODELS = [
    # Lighting & Electrical
    "Lantern_01",
    "industrial_wall_lamp",
    "hanging_industrial_lamp",
    "industrial_pipe_lamp",
    # Station Office Furniture
    "WoodenTable_01",
    "WoodenChair_01",
    # Generator & Industrial Props
    "Barrel_01",
    "barrel_03",
    "ammo_box",
    "adjustable_wrench",
    # Tunnel & Mountain Cliffs
    "coastal_cliff_01",
    "large_iron_gate",
]

def fetch_json(url):
    req = urllib.request.Request(url, headers=HEADERS)
    with urllib.request.urlopen(req, timeout=20) as resp:
        return json.loads(resp.read().decode("utf-8"))

def download_file(url, target_path):
    if os.path.exists(target_path) and os.path.getsize(target_path) > 100:
        return True
    os.makedirs(os.path.dirname(target_path), exist_ok=True)
    req = urllib.request.Request(url, headers=HEADERS)
    try:
        with urllib.request.urlopen(req, timeout=30) as resp, open(target_path, "wb") as f:
            f.write(resp.read())
        return True
    except Exception as e:
        print(f"Error downloading {url}: {e}")
        return False

def download_model(model_id, res="1k"):
    meta_url = f"https://api.polyhaven.com/files/{model_id}"
    try:
        meta = fetch_json(meta_url)
    except Exception as e:
        print(f"Failed to fetch metadata for {model_id}: {e}")
        return False

    gltf_res = meta.get("gltf", {}).get(res, {})
    if not gltf_res:
        res_keys = list(meta.get("gltf", {}).keys())
        if not res_keys:
            print(f"No gltf for {model_id}")
            return False
        res = res_keys[0]
        gltf_res = meta["gltf"][res]

    gltf_info = gltf_res.get("gltf", {})
    gltf_url = gltf_info.get("url")
    if not gltf_url:
        print(f"No gltf URL for {model_id}")
        return False

    model_dir = os.path.join(DEST_DIR, model_id)
    os.makedirs(model_dir, exist_ok=True)

    # 1. Download main .gltf
    main_gltf = os.path.join(model_dir, f"{model_id}.gltf")
    download_file(gltf_url, main_gltf)

    # 2. Download .bin and textures inside included files
    included = gltf_info.get("include", {})
    for rel_path, inc_meta in included.items():
        inc_url = inc_meta.get("url")
        if inc_url:
            dest_inc = os.path.join(model_dir, rel_path)
            download_file(inc_url, dest_inc)

    print(f"Downloaded photorealistic model: {model_id} ({res})")
    return True

def main():
    print(f"Downloading {len(MODELS)} hyper-realistic photogrammetry assets for Meedumgala...")
    with ThreadPoolExecutor(max_workers=4) as executor:
        results = list(executor.map(download_model, MODELS))
    print(f"Completed! {sum(1 for r in results if r)}/{len(MODELS)} downloaded successfully.")

if __name__ == "__main__":
    main()
