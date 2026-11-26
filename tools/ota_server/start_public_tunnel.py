"""
HELA Engine - Public Internet HTTPS Tunnel Launcher
Exposes the local HELA OTA & 3D Web Portal Server (http://127.0.0.1:8080) to the public Internet
using Cloudflare Quick Tunnel (cloudflared) and saves the live public HTTPS URL to saves/public_tunnel_url.txt.
"""

import os
import re
import sys
import time
import subprocess
import urllib.request
from pathlib import Path

SERVER_DIR = Path(__file__).resolve().parent
ENGINE_ROOT = SERVER_DIR.parent.parent
SAVES_DIR = ENGINE_ROOT / "saves"
TUNNEL_URL_FILE = SAVES_DIR / "public_tunnel_url.txt"
CLOUDFLARED_EXE = SERVER_DIR / "cloudflared.exe"
CLOUDFLARED_DOWNLOAD_URL = "https://github.com/cloudflare/cloudflared/releases/latest/download/cloudflared-windows-amd64.exe"


def ensure_cloudflared():
    if CLOUDFLARED_EXE.exists() and CLOUDFLARED_EXE.stat().st_size > 5_000_000:
        return True
    print("[HELA-TUNNEL] Downloading Cloudflare Quick Tunnel engine (cloudflared.exe)...")
    sys.stdout.flush()
    try:
        req = urllib.request.Request(CLOUDFLARED_DOWNLOAD_URL, headers={"User-Agent": "HelaStudioHub/1.0"})
        with urllib.request.urlopen(req, timeout=60) as resp, open(CLOUDFLARED_EXE, "wb") as out:
            while True:
                chunk = resp.read(512 * 1024)
                if not chunk:
                    break
                out.write(chunk)
        print("[HELA-TUNNEL] cloudflared.exe ready.")
        sys.stdout.flush()
        return True
    except Exception as e:
        print(f"[HELA-TUNNEL] Failed to download cloudflared.exe: {e}")
        sys.stdout.flush()
        return False


def run_tunnel(port=8080):
    SAVES_DIR.mkdir(parents=True, exist_ok=True)
    if ensure_cloudflared():
        cmd = [str(CLOUDFLARED_EXE), "tunnel", "--url", f"http://127.0.0.1:{port}", "--no-autoupdate"]
        print(f"[HELA-TUNNEL] Launching Public Internet HTTPS Tunnel for http://127.0.0.1:{port} ...")
        sys.stdout.flush()
        proc = subprocess.Popen(
            cmd,
            stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT,
            text=True,
            encoding="utf-8",
            errors="replace"
        )
        url_pattern = re.compile(r"(https://[a-zA-Z0-9\-]+\.trycloudflare\.com)")
        for line in proc.stdout:
            m = url_pattern.search(line)
            if m:
                pub_url = m.group(1)
                TUNNEL_URL_FILE.write_text(pub_url, encoding="utf-8")
                print("=" * 72)
                print(f"  [PUBLIC INTERNET LIVE] {pub_url}")
                print(f"  [OTA MANIFEST URL]     {pub_url}/api/manifest")
                print("=" * 72)
                sys.stdout.flush()
        proc.wait()


if __name__ == "__main__":
    p = int(sys.argv[1]) if len(sys.argv) > 1 else 8080
    run_tunnel(p)
