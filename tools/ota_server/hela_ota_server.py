"""
HELA Engine Official Live OTA Update Server & 3D Web Portal Host
Runs on this PC (default port 8080, accessible on localhost, LAN IP, and Public Internet Tunnel):
- Hosts the Three.js 3D Official Website (docs/index.html)
- Serves Live OTA Manifest at GET /api/manifest
- Streams OTA Engine Package & Launcher Setup at GET /downloads/<filename>
- Implements Unreal-Style GitHub Private Repo Access Request & Admin Approval Gate:
    * POST /api/github/verify          -> Submit GitHub username for source code access (starts as PENDING until approved)
    * GET  /api/github/status          -> Poll approval status for a GitHub username
    * GET  /api/github/admin/requests  -> List all PENDING / APPROVED / REJECTED requests (Owner/Admin)
    * POST /api/github/admin/decide    -> Approve or Reject a developer's GitHub username (Owner/Admin)
- Exposes real-time server telemetry at GET /api/status
"""

import os
import sys
import json
import time
import socket
import hashlib
import urllib.parse
import urllib.request
from datetime import datetime
from pathlib import Path
from http.server import HTTPServer, SimpleHTTPRequestHandler
from socketserver import ThreadingMixIn

ENGINE_ROOT = Path(__file__).resolve().parent.parent.parent
DOCS_DIR = ENGINE_ROOT / "docs"
DIST_DIR = ENGINE_ROOT / "dist"
SAVES_DIR = ENGINE_ROOT / "saves"
REQUESTS_DB_PATH = SAVES_DIR / "github_access_requests.json"
TUNNEL_URL_PATH = SAVES_DIR / "public_tunnel_url.txt"

PRIVATE_REPO_URL = "https://github.com/helaproject0-del/hela-engine.git"
PRIVATE_REPO_WEB = "https://github.com/helaproject0-del/hela-engine"
PRIVATE_REPO_API = "https://api.github.com/repos/helaproject0-del/hela-engine"
ADMIN_PASSKEY = os.environ.get("HELA_ADMIN_KEY", "hela-admin")

SERVER_STATS = {
    "started_at": datetime.now().strftime("%Y-%m-%d %H:%M:%S"),
    "manifest_requests": 0,
    "ota_downloads": 0,
    "linked_github_users": []
}


def get_lan_ip():
    try:
        s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        s.connect(("8.8.8.8", 80))
        ip = s.getsockname()[0]
        s.close()
        return ip
    except Exception:
        return "127.0.0.1"


def get_public_tunnel_url():
    if TUNNEL_URL_PATH.exists():
        try:
            url = TUNNEL_URL_PATH.read_text(encoding="utf-8").strip()
            if url.startswith("http"):
                return url
        except Exception:
            pass
    return ""


def load_access_requests():
    SAVES_DIR.mkdir(parents=True, exist_ok=True)
    if REQUESTS_DB_PATH.exists():
        try:
            return json.loads(REQUESTS_DB_PATH.read_text(encoding="utf-8"))
        except Exception:
            pass
    return {"requests": {}}


def save_access_requests(db):
    SAVES_DIR.mkdir(parents=True, exist_ok=True)
    REQUESTS_DB_PATH.write_text(json.dumps(db, indent=2), encoding="utf-8")


def make_request_id(username: str) -> str:
    h = hashlib.sha256(username.lower().encode("utf-8")).hexdigest()[:6].upper()
    return f"REQ-{h}"


class ThreadedHTTPServer(ThreadingMixIn, HTTPServer):
    daemon_threads = True
    allow_reuse_address = True


class HelaOTARequestHandler(SimpleHTTPRequestHandler):
    def log_message(self, fmt, *args):
        sys.stdout.write(f"[HELA-OTA-SERVER] {self.address_string()} - {fmt % args}\n")
        sys.stdout.flush()

    def _is_local_admin(self, passkey=""):
        client_ip = self.client_address[0]
        if passkey and passkey.strip() == ADMIN_PASSKEY:
            return True
        return client_ip in ("127.0.0.1", "::1", get_lan_ip())

    def _send_json(self, data, status=200):
        raw = json.dumps(data, indent=2).encode("utf-8")
        self.send_response(status)
        self.send_header("Content-Type", "application/json; charset=utf-8")
        self.send_header("Content-Length", str(len(raw)))
        self.send_header("Access-Control-Allow-Origin", "*")
        self.send_header("Access-Control-Allow-Methods", "GET, POST, OPTIONS")
        self.send_header("Access-Control-Allow-Headers", "Content-Type, Authorization, X-Hela-Admin-Key")
        self.end_headers()
        self.wfile.write(raw)

    def do_OPTIONS(self):
        self.send_response(204)
        self.send_header("Access-Control-Allow-Origin", "*")
        self.send_header("Access-Control-Allow-Methods", "GET, POST, OPTIONS")
        self.send_header("Access-Control-Allow-Headers", "Content-Type, Authorization, X-Hela-Admin-Key")
        self.end_headers()

    def _format_user_access_response(self, entry):
        status = entry.get("status", "PENDING")
        username = entry.get("username", "")
        token = entry.get("token_hint", "")
        req_id = entry.get("request_id", make_request_id(username))
        is_approved = (status == "APPROVED")

        if is_approved:
            clone_cmd = f"git clone {PRIVATE_REPO_URL}"
            return {
                "success": True,
                "username": username,
                "request_id": req_id,
                "status": "APPROVED",
                "approved": True,
                "requested_at": entry.get("requested_at", ""),
                "decided_at": entry.get("decided_at", ""),
                "repo_url": PRIVATE_REPO_URL,
                "repo_web": PRIVATE_REPO_WEB,
                "clone_command": clone_cmd,
                "message": f"✓ APPROVED BY REPO OWNER — GitHub account @{username} is authorized to view and clone {PRIVATE_REPO_URL}!"
            }
        elif status == "REJECTED":
            return {
                "success": True,
                "username": username,
                "request_id": req_id,
                "status": "REJECTED",
                "approved": False,
                "requested_at": entry.get("requested_at", ""),
                "decided_at": entry.get("decided_at", ""),
                "repo_url": "🔒 [ACCESS DECLINED BY REPOSITORY OWNER]",
                "repo_web": "",
                "clone_command": "🔒 Source access declined by administrator.",
                "message": f"✕ Access request ({req_id}) for @{username} was declined by the repository administrator."
            }
        else:
            return {
                "success": True,
                "username": username,
                "request_id": req_id,
                "status": "PENDING",
                "approved": False,
                "requested_at": entry.get("requested_at", ""),
                "repo_url": "🔒 [LOCKED — AWAITING ADMIN APPROVAL]",
                "repo_web": "",
                "clone_command": "🔒 Locked until repository owner (helaproject0-del) approves your GitHub account.",
                "message": f"⏳ Request {req_id} Submitted! @{username} is waiting for Admin Approval from repository owner (helaproject0-del). Source code links will automatically unlock once approved."
            }

    def do_GET(self):
        parsed = urllib.parse.urlparse(self.path)
        path = parsed.path
        qs = urllib.parse.parse_qs(parsed.query)

        host_hdr = self.headers.get("Host", f"127.0.0.1:{self.server.server_port}")
        proto = self.headers.get("X-Forwarded-Proto", "http")
        base_url = f"{proto}://{host_hdr}"
        pub_url = get_public_tunnel_url()

        # 1. Live OTA Manifest Endpoint
        if path == "/api/manifest":
            SERVER_STATS["manifest_requests"] += 1
            manifest_file = DIST_DIR / "remote_manifest.json"
            if manifest_file.exists():
                try:
                    data = json.loads(manifest_file.read_text(encoding="utf-8"))
                except Exception:
                    data = {}
            else:
                data = {}

            effective_base = pub_url if (pub_url and "127.0.0.1" not in host_hdr) else base_url
            data["latest_version"] = data.get("latest_version", "0.5.0-Beta")
            data["release_title"] = data.get("release_title", "HELA Engine v0.5.0-Beta (Live PC OTA Server)")
            data["download_url"] = f"{effective_base}/downloads/HelaEngine_OTA_Package.zip"
            data["launcher_setup_url"] = f"{effective_base}/downloads/HelaLauncher_Setup_v0.5.0_Beta.exe"
            data["github_repo_url"] = PRIVATE_REPO_URL
            data["ota_server_host"] = effective_base
            data["public_internet_url"] = pub_url
            return self._send_json(data)

        # 2. Live Server Telemetry & Status Endpoint
        if path == "/api/status":
            pkg_file = DIST_DIR / "HelaEngine_OTA_Package.zip"
            setup_file = DIST_DIR / "HelaLauncher_Setup_v0.5.0_Beta.exe"
            manifest_file = DIST_DIR / "remote_manifest.json"
            sha = ""
            if manifest_file.exists():
                try:
                    sha = json.loads(manifest_file.read_text(encoding="utf-8")).get("sha256", "")
                except Exception:
                    pass
            db = load_access_requests()
            reqs = list(db.get("requests", {}).values())
            pending_count = sum(1 for r in reqs if r.get("status") == "PENDING")
            approved_count = sum(1 for r in reqs if r.get("status") == "APPROVED")

            return self._send_json({
                "status": "ONLINE",
                "server_name": "HELA Studio Live OTA & Source Distribution Server",
                "host_url": base_url,
                "lan_url": f"http://{get_lan_ip()}:{self.server.server_port}",
                "public_internet_url": pub_url,
                "engine_version": "0.5.0-Beta",
                "private_repo_masked": "github.com/helaproject0-del/hela-engine.git (Approval Required)",
                "ota_package_ready": pkg_file.exists(),
                "ota_package_size_mb": round(pkg_file.stat().st_size / (1024 * 1024), 2) if pkg_file.exists() else 0,
                "launcher_setup_ready": setup_file.exists(),
                "launcher_setup_size_mb": round(setup_file.stat().st_size / (1024 * 1024), 2) if setup_file.exists() else 0,
                "sha256": sha,
                "github_requests_pending": pending_count,
                "github_requests_approved": approved_count,
                "is_local_owner": self._is_local_admin(),
                "stats": SERVER_STATS
            })

        # 2b. Check GitHub Approval Status for a Username
        if path == "/api/github/status":
            username = (qs.get("username", [""])[0]).strip()
            if not username:
                return self._send_json({"success": False, "error": "Missing username parameter"}, 400)
            db = load_access_requests()
            key = username.lower()
            entry = db.get("requests", {}).get(key)
            if not entry:
                return self._send_json({
                    "success": True,
                    "username": username,
                    "status": "NOT_REQUESTED",
                    "approved": False,
                    "message": f"No access request found for @{username}. Submit an access request first."
                })
            return self._send_json(self._format_user_access_response(entry))

        # 2c. Admin Endpoint: List All Access Requests
        if path == "/api/github/admin/requests":
            passkey = (qs.get("key", [""])[0]).strip() or self.headers.get("X-Hela-Admin-Key", "")
            if not self._is_local_admin(passkey):
                return self._send_json({"success": False, "error": "Admin Passkey required for remote access."}, 403)
            db = load_access_requests()
            items = list(db.get("requests", {}).values())
            items.sort(key=lambda x: x.get("requested_at", ""), reverse=True)
            return self._send_json({
                "success": True,
                "total": len(items),
                "requests": items
            })

        # 3. Direct Binary Downloads (/downloads/...)
        if path.startswith("/downloads/"):
            fname = path.replace("/downloads/", "").strip("/")
            target = DIST_DIR / fname
            if not target.exists():
                target = ENGINE_ROOT / fname
            if target.exists() and target.is_file():
                SERVER_STATS["ota_downloads"] += 1
                fsize = target.stat().st_size
                self.send_response(200)
                self.send_header("Content-Type", "application/octet-stream")
                self.send_header("Content-Disposition", f'attachment; filename="{target.name}"')
                self.send_header("Content-Length", str(fsize))
                self.send_header("Access-Control-Allow-Origin", "*")
                self.end_headers()
                with open(target, "rb") as f:
                    while True:
                        chunk = f.read(256 * 1024)
                        if not chunk:
                            break
                        self.wfile.write(chunk)
                return
            return self._send_json({"error": f"File {fname} not found on server"}, 404)

        # 4. PDF Manuals from ENGINE_ROOT
        if path.endswith(".pdf"):
            pdf_name = path.strip("/")
            pdf_file = ENGINE_ROOT / pdf_name
            if pdf_file.exists():
                data = pdf_file.read_bytes()
                self.send_response(200)
                self.send_header("Content-Type", "application/pdf")
                self.send_header("Content-Length", str(len(data)))
                self.end_headers()
                self.wfile.write(data)
                return

        # 5. Serve Website from docs/
        if path == "/" or path == "/index.html":
            index_file = DOCS_DIR / "index.html"
            if index_file.exists():
                content = index_file.read_bytes()
                self.send_response(200)
                self.send_header("Content-Type", "text/html; charset=utf-8")
                self.send_header("Content-Length", str(len(content)))
                self.end_headers()
                self.wfile.write(content)
                return

        return super().do_GET()

    def do_POST(self):
        path = self.path.split("?")[0]
        length = int(self.headers.get("Content-Length", 0))
        body_raw = self.rfile.read(length).decode("utf-8") if length > 0 else "{}"
        try:
            payload = json.loads(body_raw)
        except Exception:
            payload = {}

        # 1. Submit or Check GitHub Source Code Access Request (Wait for Admin Approval!)
        if path in ("/api/github/verify", "/api/github/request"):
            username = payload.get("username", "").strip().lstrip("@")
            email = payload.get("email", "").strip()
            reason = payload.get("reason", "HELA Engine C++20 Developer Access").strip()

            if not username:
                return self._send_json({"success": False, "error": "Please enter your GitHub username."}, 400)

            db = load_access_requests()
            requests_map = db.setdefault("requests", {})
            key = username.lower()

            if key not in requests_map:
                # Create a new PENDING request — source code remains LOCKED until owner approves!
                req_id = make_request_id(username)
                requests_map[key] = {
                    "request_id": req_id,
                    "username": username,
                    "email": email,
                    "reason": reason,
                    "status": "PENDING",
                    "requested_at": datetime.now().strftime("%Y-%m-%d %H:%M:%S"),
                    "decided_at": "",
                    "client_ip": self.client_address[0]
                }
                save_access_requests(db)
            else:
                # If previously rejected and user re-applies, allow resetting to PENDING if force_reapply is true
                if payload.get("reapply") and requests_map[key].get("status") == "REJECTED":
                    requests_map[key]["status"] = "PENDING"
                    requests_map[key]["requested_at"] = datetime.now().strftime("%Y-%m-%d %H:%M:%S")
                    save_access_requests(db)

            entry = requests_map[key]
            if username not in SERVER_STATS["linked_github_users"]:
                SERVER_STATS["linked_github_users"].append(username)

            return self._send_json(self._format_user_access_response(entry))

        # 2. Admin Approval / Rejection Endpoint
        if path == "/api/github/admin/decide":
            passkey = payload.get("admin_key", "").strip() or self.headers.get("X-Hela-Admin-Key", "")
            if not self._is_local_admin(passkey):
                return self._send_json({"success": False, "error": "Invalid Admin Passkey. Only repository owner can approve requests."}, 403)

            username = payload.get("username", "").strip().lstrip("@")
            decision = payload.get("decision", "APPROVED").strip().upper()
            if decision not in ("APPROVED", "REJECTED", "PENDING"):
                return self._send_json({"success": False, "error": "Decision must be APPROVED, REJECTED, or PENDING"}, 400)

            db = load_access_requests()
            requests_map = db.setdefault("requests", {})
            key = username.lower()

            if key not in requests_map:
                requests_map[key] = {
                    "request_id": make_request_id(username),
                    "username": username,
                    "email": "",
                    "reason": "Direct Owner Entry",
                    "status": decision,
                    "requested_at": datetime.now().strftime("%Y-%m-%d %H:%M:%S"),
                    "decided_at": datetime.now().strftime("%Y-%m-%d %H:%M:%S"),
                    "client_ip": self.client_address[0]
                }
            else:
                requests_map[key]["status"] = decision
                requests_map[key]["decided_at"] = datetime.now().strftime("%Y-%m-%d %H:%M:%S")

            save_access_requests(db)
            return self._send_json({
                "success": True,
                "username": username,
                "status": decision,
                "entry": requests_map[key],
                "message": f"Updated @{username} access status to {decision}."
            })

        return self._send_json({"error": "Unknown API endpoint"}, 404)


def run_server(port=8080):
    os.chdir(str(DOCS_DIR))
    lan_ip = get_lan_ip()
    pub_url = get_public_tunnel_url()
    server = ThreadedHTTPServer(("0.0.0.0", port), HelaOTARequestHandler)
    print("=" * 68)
    print("  HELA ENGINE - LIVE OTA UPDATE & 3D WEB PORTAL SERVER")
    print("=" * 68)
    print(f"  Local 3D Website : http://127.0.0.1:{port}/")
    print(f"  LAN 3D Website   : http://{lan_ip}:{port}/")
    if pub_url:
        print(f"  Public Internet  : {pub_url}/")
    print(f"  Live OTA Manifest: http://127.0.0.1:{port}/api/manifest")
    print(f"  GitHub Approval  : Admin Gate Active (PENDING -> APPROVED)")
    print("=" * 68)
    sys.stdout.flush()
    server.serve_forever()


if __name__ == "__main__":
    p = int(sys.argv[1]) if len(sys.argv[1:]) >= 1 else 8080
    run_server(p)
