"""
HELA Engine Official OTA Release Package & Manifest Builder
Packages HelaEngine.exe, tools, manuals, shaders, and core scenes into dist/HelaEngine_OTA_Package.zip,
computes its cryptographic SHA-256 hash, and updates both dist/remote_manifest.json and tools/launcher/remote_manifest.json.
"""

import os
import sys
import json
import zipfile
import hashlib
from datetime import datetime
from pathlib import Path

ENGINE_ROOT = Path(__file__).resolve().parent.parent.parent


def build_ota_package(version="0.5.0-Beta"):
    dist_dir = ENGINE_ROOT / "dist"
    dist_dir.mkdir(parents=True, exist_ok=True)

    pkg_path = dist_dir / "HelaEngine_OTA_Package.zip"
    print(f"[1/3] Building OTA Release Package: {pkg_path} ...")

    include_files = [
        "HelaEngine.exe",
        "HelaMCP.exe",
        "HelaTexCooker.exe",
        "HelaCrashReporter.exe",
        "HELA_ENGINE_SINHALA_USER_MANUAL.pdf",
        "HELA_Engine_Official_User_Manual.pdf",
        "LICENSE",
        "NOTICE.md"
    ]

    include_asset_dirs = [
        "assets/shaders",
        "assets/scenes",
        "assets/characters",
        "assets/scripts",
        "assets/branding"
    ]

    added_count = 0
    with zipfile.ZipFile(pkg_path, "w", compression=zipfile.ZIP_DEFLATED, compresslevel=6) as zf:
        for rel in include_files:
            fp = ENGINE_ROOT / rel
            if fp.exists():
                zf.write(fp, arcname=rel)
                added_count += 1

        for asset_sub in include_asset_dirs:
            adir = ENGINE_ROOT / asset_sub
            if adir.exists():
                for root, _, files in os.walk(adir):
                    for fn in files:
                        if fn.endswith((".tmp", ".bak")):
                            continue
                        full_p = Path(root) / fn
                        rel_p = full_p.relative_to(ENGINE_ROOT).as_posix()
                        zf.write(full_p, arcname=rel_p)
                        added_count += 1

    size_mb = round(pkg_path.stat().st_size / (1024 * 1024), 2)
    print(f"[2/3] Packaged {added_count} files ({size_mb} MB). Computing SHA-256 digest...")

    h = hashlib.sha256()
    with open(pkg_path, "rb") as f:
        for block in iter(lambda: f.read(512 * 1024), b""):
            h.update(block)
    sha256_hex = h.hexdigest().lower()

    manifest = {
        "latest_version": version,
        "release_title": f"HELA Engine v{version} (Official Suite & Minimal HUD)",
        "release_date": datetime.now().strftime("%Y-%m-%d"),
        "channel": "Stable",
        "package_size_mb": size_mb,
        "changelog": [
            "Added procedural vector icon minimal survival HUD with segmented radial health ring",
            "Cleaned all third-party branding into 100% original HELA Engine identity",
            "Added Epic-style 1-click Engine Download & Installation directly from HELA Studio Hub",
            "Integrated native standalone game packager (Builds/<GameName>)"
        ],
        "download_url": "http://127.0.0.1:8080/downloads/HelaEngine_OTA_Package.zip",
        "github_repo_url": "https://github.com/helaproject0-del/hela-engine.git",
        "local_package": "dist/HelaEngine_OTA_Package.zip",
        "sha256": sha256_hex,
        "is_delta": False
    }

    dist_manifest = dist_dir / "remote_manifest.json"
    launcher_manifest = ENGINE_ROOT / "tools" / "launcher" / "remote_manifest.json"

    for mp in (dist_manifest, launcher_manifest):
        with open(mp, "w", encoding="utf-8") as mf:
            json.dump(manifest, mf, indent=2)

    print(f"[3/3] Manifest updated! Version: v{version} | Size: {size_mb} MB | SHA-256: {sha256_hex}")


if __name__ == "__main__":
    ver = sys.argv[1] if len(sys.argv) > 1 else "0.5.0-Beta"
    build_ota_package(ver)
