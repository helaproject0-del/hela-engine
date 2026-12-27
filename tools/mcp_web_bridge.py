#!/usr/bin/env python3
"""
HELA Engine - Web MCP + OAuth 2.1 Bridge
Exposes HELA Engine's MCP server (live HelaEngine.exe on 127.0.0.1:47821 or headless HelaMCP.exe)
over HTTPS with full OAuth 2.1 (Authorization Code + PKCE + Client Secret, Client Credentials,
Refresh Token, RFC 9728/8414 metadata, and Dynamic Client Registration).

Supports:
  - Permanent static HTTPS URL via ngrok Free Static Domain (--tunnel ngrok)
  - Temporary HTTPS URL fallback via Cloudflare Quick Tunnel (--tunnel cloudflared)
  - Auto-reconnect watchdog + silent Windows Startup autostart (--install-autostart)
"""

from __future__ import annotations

import argparse
import base64
import hashlib
import html
import json
import os
import re
import secrets
import shutil
import subprocess
import sys
import threading
import time
import urllib.error
import urllib.parse
import urllib.request
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from typing import Any

ENGINE_ROOT = Path(__file__).resolve().parent.parent
SAVES_DIR = ENGINE_ROOT / "saves"
STATE_FILE = SAVES_DIR / "mcp_web_bridge.json"
LOG_FILE = SAVES_DIR / "mcp_web_bridge.log"
CLOUDFLARED_EXE = ENGINE_ROOT / "tools" / "ota_server" / "cloudflared.exe"
HELA_MCP_EXE = ENGINE_ROOT / "HelaMCP.exe"

DEFAULT_BRIDGE_PORT = 47822
DEFAULT_HELA_MCP_PORT = 47821
TOKEN_TTL_SECONDS = 86400  # 24 hours
CODE_TTL_SECONDS = 300     # 5 minutes

WIN_NO_WINDOW = getattr(subprocess, "CREATE_NO_WINDOW", 0) if os.name == "nt" else 0


def _b64url_sha256(verifier: str) -> str:
    digest = hashlib.sha256(verifier.encode("ascii")).digest()
    return base64.urlsafe_b64encode(digest).rstrip(b"=").decode("ascii")


def _normalize_domain(domain: str) -> str:
    d = domain.strip()
    d = re.sub(r"^https?://", "", d, flags=re.IGNORECASE)
    d = d.split("/")[0].strip()
    return d


def _find_ngrok_exe() -> Path | None:
    which = shutil.which("ngrok")
    if which:
        return Path(which)
    candidates = [
        ENGINE_ROOT / "tools" / "ota_server" / "ngrok.exe",
        Path(os.environ.get("LOCALAPPDATA", "")) / "Microsoft" / "WinGet" / "Links" / "ngrok.exe",
        Path(os.environ.get("ProgramFiles", "")) / "ngrok" / "ngrok.exe",
    ]
    for c in candidates:
        if c.exists() and c.is_file():
            return c
    winget_pkgs = Path(os.environ.get("LOCALAPPDATA", "")) / "Microsoft" / "WinGet" / "Packages"
    if winget_pkgs.exists():
        for match in winget_pkgs.glob("Ngrok.Ngrok*/ngrok.exe"):
            if match.is_file():
                return match
    return None


def _load_or_init_state() -> dict[str, Any]:
    SAVES_DIR.mkdir(parents=True, exist_ok=True)
    state: dict[str, Any] = {}
    if STATE_FILE.exists():
        try:
            state = json.loads(STATE_FILE.read_text(encoding="utf-8"))
        except Exception:
            state = {}

    changed = False
    if not state.get("client_id"):
        state["client_id"] = "hela_mcp_" + secrets.token_hex(8)
        changed = True
    if not state.get("client_secret"):
        state["client_secret"] = "hela_sec_" + secrets.token_urlsafe(24)
        changed = True
    if not state.get("approval_pin"):
        state["approval_pin"] = "".join(secrets.choice("0123456789") for _ in range(6))
        changed = True
    if "dynamic_clients" not in state or not isinstance(state["dynamic_clients"], dict):
        state["dynamic_clients"] = {}
        changed = True
    if "tokens" not in state or not isinstance(state["tokens"], dict):
        state["tokens"] = {}
        changed = True
    if "refresh_tokens" not in state or not isinstance(state["refresh_tokens"], dict):
        state["refresh_tokens"] = {}
        changed = True

    if changed:
        _save_state(state)
    return state


def _save_state(state: dict[str, Any]) -> None:
    SAVES_DIR.mkdir(parents=True, exist_ok=True)
    tmp = STATE_FILE.with_suffix(".tmp")
    tmp.write_text(json.dumps(state, indent=2), encoding="utf-8")
    tmp.replace(STATE_FILE)


class HelaMcpBackend:
    """Routes MCP JSON-RPC calls to live HelaEngine.exe (HTTP) or persistent HelaMCP.exe (stdio)."""

    def __init__(
        self,
        workspace: Path,
        hela_port: int = DEFAULT_HELA_MCP_PORT,
        auto_launch_editor: bool = True,
    ) -> None:
        self.workspace = workspace
        self.hela_port = hela_port
        self.auto_launch_editor = auto_launch_editor
        self._stdio_lock = threading.Lock()
        self._launch_lock = threading.Lock()
        self._last_launch_attempt = 0.0
        self._proc: subprocess.Popen[bytes] | None = None

    def is_live_editor_up(self) -> bool:
        try:
            req = urllib.request.Request(
                f"http://127.0.0.1:{self.hela_port}/health",
                headers={"Host": f"127.0.0.1:{self.hela_port}"},
                method="GET",
            )
            with urllib.request.urlopen(req, timeout=0.6) as resp:
                return resp.status == 200
        except Exception:
            return False

    def _find_hela_engine_exe(self) -> Path | None:
        candidates = [
            self.workspace / "HelaEngine.exe",
            ENGINE_ROOT / "HelaEngine.exe",
            self.workspace / "build" / "HelaEngine.exe",
            ENGINE_ROOT / "build" / "HelaEngine.exe",
        ]
        for c in candidates:
            if c.exists() and c.is_file():
                return c
        return None

    def ensure_live_editor_running(self, timeout_sec: float = 15.0) -> bool:
        if self.is_live_editor_up():
            return True
        with self._launch_lock:
            if self.is_live_editor_up():
                return True
            now = time.time()
            if now - self._last_launch_attempt < 20.0:
                return self.is_live_editor_up()
            self._last_launch_attempt = now

            exe = self._find_hela_engine_exe()
            if not exe:
                print("[HELA-WEB-MCP] HelaEngine.exe not found; falling back to headless mode.", flush=True)
                return False

            env = os.environ.copy()
            env["HELA_MCP_PORT"] = str(self.hela_port)
            kwargs: dict[str, Any] = {
                "cwd": str(self.workspace),
                "env": env,
            }
            if os.name == "nt":
                si = subprocess.STARTUPINFO()
                si.dwFlags |= subprocess.STARTF_USESHOWWINDOW
                si.wShowWindow = 1  # SW_SHOWNORMAL: visible even when launched from pythonw.exe
                kwargs["startupinfo"] = si
                kwargs["creationflags"] = (
                    getattr(subprocess, "DETACHED_PROCESS", 0)
                    | getattr(subprocess, "CREATE_NEW_PROCESS_GROUP", 0)
                )

            print(f"[HELA-WEB-MCP] Auto-launching visible HelaEngine.exe: {exe}", flush=True)
            subprocess.Popen([str(exe)], **kwargs)

            deadline = time.time() + timeout_sec
            while time.time() < deadline:
                if self.is_live_editor_up():
                    print(f"[HELA-WEB-MCP] Live HelaEngine.exe connected on port {self.hela_port}.", flush=True)
                    return True
                time.sleep(0.25)
            print("[HELA-WEB-MCP] HelaEngine.exe launched, waiting timed out; using fallback for this call.", flush=True)
            return False

    @staticmethod
    def _needs_live_engine(parsed: Any) -> bool:
        items = parsed if isinstance(parsed, list) else [parsed]
        for item in items:
            if isinstance(item, dict) and item.get("method") in ("tools/call", "resources/read"):
                return True
        return False

    def _ensure_stdio_proc(self) -> subprocess.Popen[bytes]:
        if self._proc is not None and self._proc.poll() is None:
            return self._proc
        if not HELA_MCP_EXE.exists():
            raise FileNotFoundError(f"HelaMCP.exe not found at {HELA_MCP_EXE}")
        env = os.environ.copy()
        env["HELA_MCP_PORT"] = str(self.hela_port)
        self._proc = subprocess.Popen(
            [str(HELA_MCP_EXE), "--workspace", str(self.workspace), "--port", str(self.hela_port)],
            stdin=subprocess.PIPE,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            cwd=str(self.workspace),
            env=env,
            creationflags=WIN_NO_WINDOW,
        )

        def _drain_err(pipe: Any) -> None:
            try:
                for _ in iter(pipe.readline, b""):
                    pass
            except Exception:
                pass

        if self._proc.stderr is not None:
            threading.Thread(target=_drain_err, args=(self._proc.stderr,), daemon=True).start()
        return self._proc

    def forward_jsonrpc(self, raw_body: str) -> tuple[int, str]:
        """Returns (http_status, json_body_or_empty)."""
        parsed = json.loads(raw_body)
        if self.auto_launch_editor and not self.is_live_editor_up() and self._needs_live_engine(parsed):
            self.ensure_live_editor_running()

        if self.is_live_editor_up():
            try:
                req = urllib.request.Request(
                    f"http://127.0.0.1:{self.hela_port}/mcp",
                    data=raw_body.encode("utf-8"),
                    headers={
                        "Content-Type": "application/json",
                        "Accept": "application/json",
                        "Host": f"127.0.0.1:{self.hela_port}",
                        "Origin": f"http://127.0.0.1:{self.hela_port}",
                    },
                    method="POST",
                )
                with urllib.request.urlopen(req, timeout=120) as resp:
                    body = resp.read().decode("utf-8", errors="replace")
                    return resp.status, body
            except urllib.error.HTTPError as he:
                return he.code, he.read().decode("utf-8", errors="replace")
            except Exception:
                pass

        compact = json.dumps(parsed, separators=(",", ":"))
        is_notification = (
            isinstance(parsed, dict)
            and ("id" not in parsed or parsed.get("id") is None or str(parsed.get("method", "")).startswith("notifications/"))
        )
        with self._stdio_lock:
            proc = self._ensure_stdio_proc()
            assert proc.stdin is not None and proc.stdout is not None
            proc.stdin.write((compact + "\n").encode("utf-8"))
            proc.stdin.flush()
            if is_notification:
                return 202, ""
            line = proc.stdout.readline().decode("utf-8", errors="replace").strip()
            if not line:
                raise RuntimeError("HelaMCP.exe closed stdout unexpectedly")
            return 200, line

    def shutdown(self) -> None:
        with self._stdio_lock:
            if self._proc is not None and self._proc.poll() is None:
                self._proc.terminate()
                try:
                    self._proc.wait(timeout=3)
                except Exception:
                    self._proc.kill()
            self._proc = None


class BridgeContext:
    def __init__(self, backend: HelaMcpBackend, bridge_port: int) -> None:
        self.lock = threading.Lock()
        self.state = _load_or_init_state()
        self.backend = backend
        self.bridge_port = bridge_port
        self.tunnel_url: str = ""
        self.auth_codes: dict[str, dict[str, Any]] = {}
        self.csrf_tokens: dict[str, float] = {}
        self.sessions: set[str] = set()

    def set_tunnel_url(self, url: str) -> None:
        with self.lock:
            self.tunnel_url = url.rstrip("/")
            self.state["public_tunnel_url"] = self.tunnel_url
            self.state["mcp_server_url"] = f"{self.tunnel_url}/mcp"
            _save_state(self.state)

    def get_client(self, client_id: str) -> dict[str, Any] | None:
        with self.lock:
            if client_id == self.state["client_id"]:
                return {
                    "client_id": self.state["client_id"],
                    "client_secret": self.state["client_secret"],
                    "redirect_uris": None,
                }
            dyn = self.state["dynamic_clients"].get(client_id)
            return dict(dyn) if isinstance(dyn, dict) else None

    def register_dynamic_client(self, metadata: dict[str, Any]) -> dict[str, Any]:
        cid = "hela_dyn_" + secrets.token_hex(8)
        csec = "hela_dsec_" + secrets.token_urlsafe(24)
        redirect_uris = metadata.get("redirect_uris")
        if not isinstance(redirect_uris, list):
            redirect_uris = []
        rec = {
            "client_id": cid,
            "client_secret": csec,
            "client_name": str(metadata.get("client_name", "Web MCP Client")),
            "redirect_uris": redirect_uris,
            "grant_types": metadata.get("grant_types", ["authorization_code", "refresh_token", "client_credentials"]),
            "response_types": metadata.get("response_types", ["code"]),
            "token_endpoint_auth_method": metadata.get("token_endpoint_auth_method", "client_secret_post"),
            "client_id_issued_at": int(time.time()),
            "client_secret_expires_at": 0,
        }
        with self.lock:
            self.state["dynamic_clients"][cid] = rec
            _save_state(self.state)
        return rec

    def create_csrf_token(self) -> str:
        tok = secrets.token_urlsafe(24)
        now = time.time()
        with self.lock:
            self.csrf_tokens = {k: v for k, v in self.csrf_tokens.items() if v > now}
            self.csrf_tokens[tok] = now + 600
        return tok

    def consume_csrf_token(self, tok: str) -> bool:
        now = time.time()
        with self.lock:
            exp = self.csrf_tokens.pop(tok, 0.0)
            return exp > now

    def check_pin(self, pin: str) -> bool:
        with self.lock:
            expected_pin = str(self.state.get("approval_pin", ""))
            expected_sec = str(self.state.get("client_secret", ""))
        return secrets.compare_digest(pin.strip(), expected_pin) or secrets.compare_digest(pin.strip(), expected_sec)

    def create_auth_code(self, data: dict[str, Any]) -> str:
        code = "hcode_" + secrets.token_urlsafe(24)
        data["expires_at"] = time.time() + CODE_TTL_SECONDS
        with self.lock:
            now = time.time()
            self.auth_codes = {k: v for k, v in self.auth_codes.items() if v.get("expires_at", 0) > now}
            self.auth_codes[code] = data
        return code

    def pop_auth_code(self, code: str) -> dict[str, Any] | None:
        with self.lock:
            rec = self.auth_codes.pop(code, None)
        if not rec or rec.get("expires_at", 0) < time.time():
            return None
        return rec

    def issue_tokens(self, client_id: str, scope: str = "hela:mcp", include_refresh: bool = True) -> dict[str, Any]:
        access_tok = "hela_at_" + secrets.token_urlsafe(32)
        now = time.time()
        resp: dict[str, Any] = {
            "access_token": access_tok,
            "token_type": "Bearer",
            "expires_in": TOKEN_TTL_SECONDS,
            "scope": scope or "hela:mcp",
        }
        with self.lock:
            self.state["tokens"] = {
                k: v for k, v in self.state["tokens"].items() if v.get("expires_at", 0) > now
            }
            self.state["tokens"][access_tok] = {
                "client_id": client_id,
                "scope": resp["scope"],
                "expires_at": now + TOKEN_TTL_SECONDS,
            }
            if include_refresh:
                refresh_tok = "hela_rt_" + secrets.token_urlsafe(32)
                self.state["refresh_tokens"][refresh_tok] = {
                    "client_id": client_id,
                    "scope": resp["scope"],
                    "expires_at": now + (30 * 86400),
                }
                resp["refresh_token"] = refresh_tok
            _save_state(self.state)
        return resp

    def validate_bearer(self, auth_header: str) -> dict[str, Any] | None:
        if not auth_header.lower().startswith("bearer "):
            return None
        token = auth_header[7:].strip()
        if not token:
            return None
        now = time.time()
        with self.lock:
            rec = self.state["tokens"].get(token)
            if not rec or rec.get("expires_at", 0) <= now:
                return None
            return dict(rec)

    def consume_refresh_token(self, refresh_tok: str, client_id: str) -> dict[str, Any] | None:
        now = time.time()
        with self.lock:
            rec = self.state["refresh_tokens"].get(refresh_tok)
            if not rec or rec.get("expires_at", 0) <= now:
                return None
            if rec.get("client_id") != client_id:
                return None
            self.state["refresh_tokens"].pop(refresh_tok, None)
            _save_state(self.state)
            return dict(rec)


def _render_authorize_html(
    *,
    client_id: str,
    redirect_uri: str,
    state: str,
    scope: str,
    code_challenge: str,
    code_challenge_method: str,
    resource: str,
    csrf_token: str,
    error_msg: str = "",
) -> str:
    err_html = f'<div class="err">{html.escape(error_msg)}</div>' if error_msg else ""
    return f"""<!doctype html>
<html lang="en">
<head>
  <meta charset="utf-8" />
  <meta name="viewport" content="width=device-width, initial-scale=1" />
  <title>Authorize HELA Engine MCP</title>
  <style>
    body {{
      margin: 0; font-family: system-ui, -apple-system, Segoe UI, Roboto, sans-serif;
      background: #0d1117; color: #e6edf3; display: grid; place-items: center; min-height: 100vh;
    }}
    .card {{
      width: min(460px, 92vw); background: #161b22; border: 1px solid #30363d;
      border-radius: 14px; padding: 28px; box-shadow: 0 20px 50px rgba(0,0,0,.5);
    }}
    h1 {{ margin: 0 0 8px; font-size: 20px; color: #58a6ff; }}
    p {{ margin: 0 0 18px; color: #8b949e; font-size: 14px; line-height: 1.5; }}
    .meta {{
      background: #0d1117; border: 1px solid #21262d; border-radius: 8px;
      padding: 12px; font-size: 12px; margin-bottom: 18px; word-break: break-all;
    }}
    .meta div {{ margin-bottom: 6px; }}
    .meta span {{ color: #8b949e; }}
    label {{ display: block; font-size: 13px; margin-bottom: 6px; font-weight: 600; }}
    input[type=password] {{
      width: 100%; box-sizing: border-box; padding: 10px 12px; border-radius: 8px;
      border: 1px solid #30363d; background: #0d1117; color: #e6edf3; font-size: 15px;
      margin-bottom: 16px;
    }}
    .actions {{ display: flex; gap: 10px; }}
    button {{
      flex: 1; padding: 11px 14px; border-radius: 8px; border: 0; font-weight: 600;
      cursor: pointer; font-size: 14px;
    }}
    .approve {{ background: #238636; color: #fff; }}
    .approve:hover {{ background: #2ea043; }}
    .deny {{ background: #21262d; color: #c9d1d9; }}
    .err {{
      background: rgba(248,81,73,.15); border: 1px solid #f85149; color: #ff7b72;
      padding: 10px 12px; border-radius: 8px; font-size: 13px; margin-bottom: 14px;
    }}
  </style>
</head>
<body>
  <div class="card">
    <h1>HELA Engine MCP Access</h1>
    <p>A web MCP client is requesting permission to control your local HELA 3D Engine workspace.</p>
    {err_html}
    <div class="meta">
      <div><span>Client ID:</span> {html.escape(client_id)}</div>
      <div><span>Redirect URI:</span> {html.escape(redirect_uri)}</div>
      <div><span>Scope:</span> {html.escape(scope or 'hela:mcp')}</div>
    </div>
    <form method="POST" action="/oauth/authorize">
      <input type="hidden" name="csrf_token" value="{html.escape(csrf_token)}" />
      <input type="hidden" name="client_id" value="{html.escape(client_id)}" />
      <input type="hidden" name="redirect_uri" value="{html.escape(redirect_uri)}" />
      <input type="hidden" name="state" value="{html.escape(state)}" />
      <input type="hidden" name="scope" value="{html.escape(scope)}" />
      <input type="hidden" name="code_challenge" value="{html.escape(code_challenge)}" />
      <input type="hidden" name="code_challenge_method" value="{html.escape(code_challenge_method)}" />
      <input type="hidden" name="resource" value="{html.escape(resource)}" />
      <label for="pin">Approval PIN (or Client Secret)</label>
      <input id="pin" name="pin" type="password" placeholder="Enter 6-digit Approval PIN" required autofocus />
      <div class="actions">
        <button type="submit" name="decision" value="deny" class="deny" formnovalidate>Deny</button>
        <button type="submit" name="decision" value="approve" class="approve">Approve &amp; Connect</button>
      </div>
    </form>
  </div>
</body>
</html>"""


class HelaWebMcpHandler(BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"
    ctx: BridgeContext

    def log_message(self, format: str, *args: Any) -> None:
        if sys.stderr is not None:
            sys.stderr.write(f"[HELA-WEB-MCP] {self.address_string()} - {format % args}\n")
            sys.stderr.flush()

    def _base_url(self) -> str:
        host = self.headers.get("X-Forwarded-Host") or self.headers.get("Host") or f"127.0.0.1:{self.ctx.bridge_port}"
        proto = self.headers.get("X-Forwarded-Proto")
        if not proto:
            proto = (
                "https"
                if (
                    "trycloudflare.com" in host
                    or "ngrok" in host
                    or not host.startswith(("127.0.0.1", "localhost"))
                )
                else "http"
            )
        return f"{proto}://{host}"

    def _send_cors_headers(self) -> None:
        origin = self.headers.get("Origin")
        self.send_header("Access-Control-Allow-Origin", origin if origin else "*")
        self.send_header("Access-Control-Allow-Methods", "GET, POST, DELETE, OPTIONS")
        self.send_header(
            "Access-Control-Allow-Headers",
            "Content-Type, Authorization, Mcp-Session-Id, MCP-Protocol-Version, Accept",
        )
        self.send_header("Access-Control-Expose-Headers", "Mcp-Session-Id, WWW-Authenticate")

    def _send_json(self, code: int, payload: Any, extra_headers: dict[str, str] | None = None) -> None:
        raw = payload if isinstance(payload, str) else json.dumps(payload)
        data = raw.encode("utf-8")
        self.send_response(code)
        self._send_cors_headers()
        self.send_header("Content-Type", "application/json; charset=utf-8")
        self.send_header("Cache-Control", "no-store")
        self.send_header("Content-Length", str(len(data)))
        if extra_headers:
            for k, v in extra_headers.items():
                self.send_header(k, v)
        self.end_headers()
        if data:
            self.wfile.write(data)

    def _send_html(self, code: int, body: str) -> None:
        data = body.encode("utf-8")
        self.send_response(code)
        self._send_cors_headers()
        self.send_header("Content-Type", "text/html; charset=utf-8")
        self.send_header("Cache-Control", "no-store")
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    def _send_empty(self, code: int, extra_headers: dict[str, str] | None = None) -> None:
        self.send_response(code)
        self._send_cors_headers()
        self.send_header("Content-Length", "0")
        if extra_headers:
            for k, v in extra_headers.items():
                self.send_header(k, v)
        self.end_headers()

    def _read_body(self) -> bytes:
        length = int(self.headers.get("Content-Length", "0") or "0")
        if length <= 0 or length > 16 * 1024 * 1024:
            return b""
        return self.rfile.read(length)

    def _require_bearer(self) -> dict[str, Any] | None:
        auth = self.headers.get("Authorization", "")
        tok = self.ctx.validate_bearer(auth)
        if tok is not None:
            return tok
        base = self._base_url()
        www_auth = (
            f'Bearer realm="hela-mcp", '
            f'resource_metadata="{base}/.well-known/oauth-protected-resource"'
        )
        self._send_json(
            401,
            {"error": "unauthorized", "error_description": "Valid Bearer token required."},
            extra_headers={"WWW-Authenticate": www_auth},
        )
        return None

    def do_OPTIONS(self) -> None:
        self._send_empty(204)

    def do_GET(self) -> None:
        parsed = urllib.parse.urlparse(self.path)
        path = parsed.path
        qs = urllib.parse.parse_qs(parsed.query, keep_blank_values=True)
        base = self._base_url()

        if path == "/health":
            self._send_json(
                200,
                {
                    "ok": True,
                    "bridge": "hela-web-mcp",
                    "live_editor": self.ctx.backend.is_live_editor_up(),
                    "public_url": self.ctx.tunnel_url or base,
                },
            )
            return

        if path in ("/.well-known/oauth-protected-resource", "/.well-known/oauth-protected-resource/mcp"):
            self._send_json(
                200,
                {
                    "resource": f"{base}/mcp",
                    "authorization_servers": [base],
                    "bearer_methods_supported": ["header"],
                    "scopes_supported": ["hela:mcp"],
                },
            )
            return

        if path in ("/.well-known/oauth-authorization-server", "/.well-known/openid-configuration"):
            self._send_json(
                200,
                {
                    "issuer": base,
                    "authorization_endpoint": f"{base}/oauth/authorize",
                    "token_endpoint": f"{base}/oauth/token",
                    "registration_endpoint": f"{base}/oauth/register",
                    "response_types_supported": ["code"],
                    "grant_types_supported": ["authorization_code", "client_credentials", "refresh_token"],
                    "token_endpoint_auth_methods_supported": ["client_secret_post", "client_secret_basic", "none"],
                    "code_challenge_methods_supported": ["S256", "plain"],
                    "scopes_supported": ["hela:mcp"],
                },
            )
            return

        if path == "/oauth/authorize":
            client_id = qs.get("client_id", [""])[0]
            redirect_uri = qs.get("redirect_uri", [""])[0]
            response_type = qs.get("response_type", ["code"])[0]
            state = qs.get("state", [""])[0]
            scope = qs.get("scope", ["hela:mcp"])[0]
            code_challenge = qs.get("code_challenge", [""])[0]
            code_challenge_method = qs.get("code_challenge_method", ["S256"])[0]
            resource = qs.get("resource", [""])[0]

            if response_type != "code":
                self._send_json(400, {"error": "unsupported_response_type"})
                return
            client = self.ctx.get_client(client_id)
            if not client:
                self._send_html(400, f"<h3>Invalid client_id: {html.escape(client_id)}</h3>")
                return
            if not redirect_uri:
                self._send_html(400, "<h3>Missing redirect_uri</h3>")
                return
            allowed_uris = client.get("redirect_uris")
            if allowed_uris and redirect_uri not in allowed_uris:
                self._send_html(400, "<h3>Unregistered redirect_uri</h3>")
                return

            csrf = self.ctx.create_csrf_token()
            self._send_html(
                200,
                _render_authorize_html(
                    client_id=client_id,
                    redirect_uri=redirect_uri,
                    state=state,
                    scope=scope,
                    code_challenge=code_challenge,
                    code_challenge_method=code_challenge_method,
                    resource=resource,
                    csrf_token=csrf,
                ),
            )
            return

        if path in ("/mcp", "/"):
            if self._require_bearer() is None:
                return
            accept = self.headers.get("Accept", "")
            if "text/event-stream" in accept:
                self.send_response(200)
                self._send_cors_headers()
                self.send_header("Content-Type", "text/event-stream")
                self.send_header("Cache-Control", "no-cache")
                self.send_header("Connection", "keep-alive")
                self.end_headers()
                try:
                    self.wfile.write(b": hela-mcp-sse-connected\n\n")
                    self.wfile.flush()
                    for _ in range(60):
                        time.sleep(15)
                        self.wfile.write(b": ping\n\n")
                        self.wfile.flush()
                except Exception:
                    pass
                return
            self._send_json(
                200,
                {
                    "server": "hela-engine-mcp",
                    "transport": "streamable-http",
                    "endpoint": f"{base}/mcp",
                    "live_editor": self.ctx.backend.is_live_editor_up(),
                },
            )
            return

        self._send_json(404, {"error": "not_found"})

    def do_DELETE(self) -> None:
        parsed = urllib.parse.urlparse(self.path)
        if parsed.path in ("/mcp", "/"):
            if self._require_bearer() is None:
                return
            sid = self.headers.get("Mcp-Session-Id", "")
            if sid:
                with self.ctx.lock:
                    self.ctx.sessions.discard(sid)
            self._send_empty(200)
            return
        self._send_json(404, {"error": "not_found"})

    def do_POST(self) -> None:
        parsed = urllib.parse.urlparse(self.path)
        path = parsed.path
        raw_bytes = self._read_body()
        raw_text = raw_bytes.decode("utf-8", errors="replace")

        if path == "/oauth/register":
            try:
                meta = json.loads(raw_text) if raw_text.strip() else {}
            except Exception:
                self._send_json(400, {"error": "invalid_client_metadata"})
                return
            rec = self.ctx.register_dynamic_client(meta)
            self._send_json(201, rec)
            return

        if path == "/oauth/authorize":
            form = urllib.parse.parse_qs(raw_text, keep_blank_values=True)
            csrf = form.get("csrf_token", [""])[0]
            client_id = form.get("client_id", [""])[0]
            redirect_uri = form.get("redirect_uri", [""])[0]
            state = form.get("state", [""])[0]
            scope = form.get("scope", ["hela:mcp"])[0]
            code_challenge = form.get("code_challenge", [""])[0]
            code_challenge_method = form.get("code_challenge_method", ["S256"])[0]
            resource = form.get("resource", [""])[0]
            decision = form.get("decision", ["deny"])[0]
            pin = form.get("pin", [""])[0]

            if not self.ctx.consume_csrf_token(csrf):
                self._send_html(400, "<h3>Authorization session expired. Please retry from your MCP client.</h3>")
                return

            sep = "&" if "?" in redirect_uri else "?"
            if decision != "approve":
                q = urllib.parse.urlencode({"error": "access_denied", **({"state": state} if state else {})})
                self.send_response(302)
                self.send_header("Location", f"{redirect_uri}{sep}{q}")
                self.end_headers()
                return

            if not self.ctx.check_pin(pin):
                new_csrf = self.ctx.create_csrf_token()
                self._send_html(
                    403,
                    _render_authorize_html(
                        client_id=client_id,
                        redirect_uri=redirect_uri,
                        state=state,
                        scope=scope,
                        code_challenge=code_challenge,
                        code_challenge_method=code_challenge_method,
                        resource=resource,
                        csrf_token=new_csrf,
                        error_msg="Invalid Approval PIN or Client Secret.",
                    ),
                )
                return

            code = self.ctx.create_auth_code(
                {
                    "client_id": client_id,
                    "redirect_uri": redirect_uri,
                    "scope": scope or "hela:mcp",
                    "code_challenge": code_challenge,
                    "code_challenge_method": code_challenge_method or "S256",
                    "resource": resource,
                }
            )
            params = {"code": code}
            if state:
                params["state"] = state
            self.send_response(302)
            self.send_header("Location", f"{redirect_uri}{sep}{urllib.parse.urlencode(params)}")
            self.end_headers()
            return

        if path == "/oauth/token":
            self._handle_token_endpoint(raw_text)
            return

        if path in ("/mcp", "/"):
            if self._require_bearer() is None:
                return
            if not raw_text.strip():
                self._send_json(400, {"jsonrpc": "2.0", "id": None, "error": {"code": -32700, "message": "Empty body"}})
                return

            try:
                req_obj = json.loads(raw_text)
            except Exception as exc:
                self._send_json(400, {"jsonrpc": "2.0", "id": None, "error": {"code": -32700, "message": f"Parse error: {exc}"}})
                return

            sid = self.headers.get("Mcp-Session-Id", "")
            is_init = isinstance(req_obj, dict) and req_obj.get("method") == "initialize"
            if is_init and not sid:
                sid = "hela_sess_" + secrets.token_hex(12)
                with self.ctx.lock:
                    self.ctx.sessions.add(sid)

            try:
                status, resp_body = self.ctx.backend.forward_jsonrpc(raw_text)
            except Exception as exc:
                self._send_json(
                    502,
                    {"jsonrpc": "2.0", "id": req_obj.get("id") if isinstance(req_obj, dict) else None,
                     "error": {"code": -32000, "message": f"Backend error: {exc}"}},
                )
                return

            extra_hdrs = {"Mcp-Session-Id": sid} if sid else None
            if status == 202 or not resp_body.strip():
                self._send_empty(202, extra_headers=extra_hdrs)
                return
            self._send_json(status, resp_body, extra_headers=extra_hdrs)
            return

        self._send_json(404, {"error": "not_found"})

    def _handle_token_endpoint(self, raw_text: str) -> None:
        ct = self.headers.get("Content-Type", "").lower()
        params: dict[str, str] = {}
        if "application/json" in ct:
            try:
                j = json.loads(raw_text) if raw_text.strip() else {}
                if isinstance(j, dict):
                    params = {str(k): str(v) for k, v in j.items()}
            except Exception:
                self._send_json(400, {"error": "invalid_request"})
                return
        else:
            qs = urllib.parse.parse_qs(raw_text, keep_blank_values=True)
            params = {k: v[0] for k, v in qs.items()}

        client_id = params.get("client_id", "")
        client_secret = params.get("client_secret", "")
        auth_hdr = self.headers.get("Authorization", "")
        if auth_hdr.lower().startswith("basic "):
            try:
                decoded = base64.b64decode(auth_hdr[6:].strip()).decode("utf-8")
                if ":" in decoded:
                    bid, bsec = decoded.split(":", 1)
                    client_id = urllib.parse.unquote_plus(bid)
                    client_secret = urllib.parse.unquote_plus(bsec)
            except Exception:
                self._send_json(401, {"error": "invalid_client"})
                return

        client = self.ctx.get_client(client_id)
        if not client:
            self._send_json(401, {"error": "invalid_client", "error_description": "Unknown client_id."})
            return

        grant_type = params.get("grant_type", "")

        if grant_type == "client_credentials":
            if not client_secret or not secrets.compare_digest(client_secret, client["client_secret"]):
                self._send_json(401, {"error": "invalid_client", "error_description": "Invalid client_secret."})
                return
            tok = self.ctx.issue_tokens(client_id, scope=params.get("scope", "hela:mcp"), include_refresh=False)
            self._send_json(200, tok)
            return

        if grant_type == "authorization_code":
            code = params.get("code", "")
            redirect_uri = params.get("redirect_uri", "")
            code_verifier = params.get("code_verifier", "")

            rec = self.ctx.pop_auth_code(code)
            if not rec or rec.get("client_id") != client_id:
                self._send_json(400, {"error": "invalid_grant", "error_description": "Invalid or expired code."})
                return
            if rec.get("redirect_uri") and redirect_uri != rec.get("redirect_uri"):
                self._send_json(400, {"error": "invalid_grant", "error_description": "redirect_uri mismatch."})
                return

            challenge = rec.get("code_challenge", "")
            if challenge:
                if not code_verifier:
                    self._send_json(400, {"error": "invalid_grant", "error_description": "Missing code_verifier."})
                    return
                method = rec.get("code_challenge_method", "S256")
                computed = _b64url_sha256(code_verifier) if method == "S256" else code_verifier
                if not secrets.compare_digest(computed, challenge):
                    self._send_json(400, {"error": "invalid_grant", "error_description": "PKCE verification failed."})
                    return
            if client_secret:
                if not secrets.compare_digest(client_secret, client["client_secret"]):
                    self._send_json(401, {"error": "invalid_client", "error_description": "Invalid client_secret."})
                    return
            elif not challenge:
                self._send_json(401, {"error": "invalid_client", "error_description": "client_secret or PKCE required."})
                return

            tok = self.ctx.issue_tokens(client_id, scope=rec.get("scope", "hela:mcp"), include_refresh=True)
            self._send_json(200, tok)
            return

        if grant_type == "refresh_token":
            if client_secret and not secrets.compare_digest(client_secret, client["client_secret"]):
                self._send_json(401, {"error": "invalid_client"})
                return
            rt = params.get("refresh_token", "")
            rec = self.ctx.consume_refresh_token(rt, client_id)
            if not rec:
                self._send_json(400, {"error": "invalid_grant", "error_description": "Invalid refresh_token."})
                return
            tok = self.ctx.issue_tokens(client_id, scope=rec.get("scope", "hela:mcp"), include_refresh=True)
            self._send_json(200, tok)
            return

        self._send_json(400, {"error": "unsupported_grant_type"})


class TunnelSupervisor:
    """Runs and auto-restarts ngrok (permanent static domain) or cloudflared (quick tunnel)."""

    def __init__(
        self,
        ctx: BridgeContext,
        port: int,
        mode: str,
        ngrok_domain: str = "",
        ngrok_authtoken: str = "",
    ) -> None:
        self.ctx = ctx
        self.port = port
        self.mode = mode
        self.ngrok_domain = _normalize_domain(ngrok_domain)
        self.ngrok_authtoken = ngrok_authtoken.strip()
        self.stop_event = threading.Event()
        self._proc_lock = threading.Lock()
        self._proc: subprocess.Popen[str] | None = None
        self._thread: threading.Thread | None = None

    def start(self) -> None:
        self._thread = threading.Thread(target=self._run_loop, daemon=True)
        self._thread.start()

    def stop(self) -> None:
        self.stop_event.set()
        with self._proc_lock:
            if self._proc is not None and self._proc.poll() is None:
                self._proc.terminate()
                try:
                    self._proc.wait(timeout=3)
                except Exception:
                    self._proc.kill()

    def _print_banner(self, public_url: str, permanent: bool) -> None:
        kind = "PERMANENT STATIC URL" if permanent else "TEMPORARY QUICK TUNNEL"
        print("=" * 72, flush=True)
        print(f"  [{kind}]", flush=True)
        print(f"  MCP Server URL     : {public_url}/mcp", flush=True)
        print(f"  OAuth Client ID    : {self.ctx.state['client_id']}", flush=True)
        print(f"  OAuth Client Secret: {self.ctx.state['client_secret']}", flush=True)
        print(f"  Approval PIN       : {self.ctx.state['approval_pin']}", flush=True)
        print("=" * 72, flush=True)

    def _run_loop(self) -> None:
        while not self.stop_event.is_set():
            if self.mode == "ngrok":
                self._run_ngrok_once()
            else:
                self._run_cloudflared_once()
            if not self.stop_event.is_set():
                print("[HELA-WEB-MCP] Tunnel disconnected; reconnecting in 3s...", flush=True)
                self.stop_event.wait(3.0)

    def _run_ngrok_once(self) -> None:
        ngrok_exe = _find_ngrok_exe()
        if not ngrok_exe:
            print("[HELA-WEB-MCP] ERROR: ngrok.exe not found. Run Setup_HELA_Permanent_Web_MCP.bat or install Ngrok.Ngrok.", flush=True)
            self.stop_event.wait(15.0)
            return

        if not self.ngrok_domain:
            print("[HELA-WEB-MCP] ERROR: ngrok static domain not configured.", flush=True)
            self.stop_event.wait(15.0)
            return

        cmd = [
            str(ngrok_exe),
            "http",
            f"--url=https://{self.ngrok_domain}",
            "--log=stdout",
            "--log-format=logfmt",
            f"http://127.0.0.1:{self.port}",
        ]
        if self.ngrok_authtoken:
            cmd.insert(2, f"--authtoken={self.ngrok_authtoken}")

        proc = subprocess.Popen(
            cmd,
            stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT,
            text=True,
            encoding="utf-8",
            errors="replace",
            creationflags=WIN_NO_WINDOW,
        )
        with self._proc_lock:
            self._proc = proc

        static_url = f"https://{self.ngrok_domain}"
        announced = False
        assert proc.stdout is not None
        for line in proc.stdout:
            if "started tunnel" in line or f"url={static_url}" in line:
                if not announced:
                    announced = True
                    self.ctx.set_tunnel_url(static_url)
                    self._print_banner(static_url, permanent=True)
            elif "err=" in line or "lvl=eror" in line or "ERR_NGROK" in line:
                print(f"[HELA-NGROK] {line.strip()}", flush=True)
        proc.wait()

    def _run_cloudflared_once(self) -> None:
        if not CLOUDFLARED_EXE.exists():
            print(f"[HELA-WEB-MCP] WARNING: cloudflared.exe not found at {CLOUDFLARED_EXE}", flush=True)
            self.stop_event.wait(15.0)
            return
        cmd = [str(CLOUDFLARED_EXE), "tunnel", "--url", f"http://127.0.0.1:{self.port}", "--no-autoupdate"]
        proc = subprocess.Popen(
            cmd,
            stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT,
            text=True,
            encoding="utf-8",
            errors="replace",
            creationflags=WIN_NO_WINDOW,
        )
        with self._proc_lock:
            self._proc = proc

        url_re = re.compile(r"(https://[a-zA-Z0-9\-]+\.trycloudflare\.com)")
        assert proc.stdout is not None
        for line in proc.stdout:
            m = url_re.search(line)
            if m:
                pub = m.group(1)
                self.ctx.set_tunnel_url(pub)
                self._print_banner(pub, permanent=False)
        proc.wait()


def _startup_vbs_path() -> Path:
    appdata = os.environ.get("APPDATA", "")
    return Path(appdata) / "Microsoft" / "Windows" / "Start Menu" / "Programs" / "Startup" / "HELA_Web_MCP_Bridge.vbs"


def install_windows_autostart(port: int, hela_port: int) -> Path:
    vbs_path = _startup_vbs_path()
    vbs_path.parent.mkdir(parents=True, exist_ok=True)
    py_exe = Path(sys.executable)
    pyw = py_exe.with_name("pythonw.exe")
    runner = str(pyw if pyw.exists() else py_exe)
    script = str(Path(__file__).resolve())
    vbs_content = (
        'Set WshShell = CreateObject("WScript.Shell")\n'
        f'WshShell.CurrentDirectory = "{ENGINE_ROOT}"\n'
        f'WshShell.Run """{runner}"" ""{script}"" --port {port} --hela-port {hela_port}", 0, False\n'
    )
    vbs_path.write_text(vbs_content, encoding="utf-8")
    return vbs_path


def uninstall_windows_autostart() -> bool:
    vbs_path = _startup_vbs_path()
    if vbs_path.exists():
        vbs_path.unlink()
        return True
    return False


def run_interactive_ngrok_setup(port: int, hela_port: int) -> int:
    state = _load_or_init_state()
    ngrok_exe = _find_ngrok_exe()
    if not ngrok_exe:
        print("ERROR: ngrok.exe was not found on this PC.")
        print("Install it with: winget install --id Ngrok.Ngrok")
        return 1

    print("=" * 72)
    print("  HELA Engine - Permanent Web MCP Setup (ngrok Free Static Domain)")
    print("=" * 72)
    print("1. Open https://dashboard.ngrok.com/get-started/your-authtoken and copy your Authtoken.")
    print("2. Open https://dashboard.ngrok.com/domains -> click 'New Domain' (free) and copy your domain")
    print("   (example: crisp-teal-eagle.ngrok-free.app).")
    print()

    existing_tok = state.get("ngrok_authtoken", "")
    tok_prompt = "Enter ngrok Authtoken" + (" [press Enter to keep existing]" if existing_tok else "") + ": "
    tok = input(tok_prompt).strip() or existing_tok
    if not tok:
        print("Aborted: Authtoken is required.")
        return 1

    existing_dom = state.get("ngrok_domain", "")
    dom_prompt = "Enter ngrok Static Domain" + (f" [{existing_dom}]" if existing_dom else "") + ": "
    dom = _normalize_domain(input(dom_prompt) or existing_dom)
    if not dom:
        print("Aborted: Static Domain is required.")
        return 1

    # Save authtoken to ngrok's default config as well
    subprocess.run([str(ngrok_exe), "config", "add-authtoken", tok], check=False, creationflags=WIN_NO_WINDOW)

    state["ngrok_authtoken"] = tok
    state["ngrok_domain"] = dom
    state["public_tunnel_url"] = f"https://{dom}"
    state["mcp_server_url"] = f"https://{dom}/mcp"
    _save_state(state)

    ans = input("Enable Windows Startup auto-start (silent background on login)? [Y/n]: ").strip().lower()
    if ans in ("", "y", "yes"):
        vbs = install_windows_autostart(port, hela_port)
        print(f"Autostart installed: {vbs}")

    print()
    print("=" * 72)
    print("  PERMANENT CREDENTIALS READY")
    print(f"  MCP Server URL     : https://{dom}/mcp")
    print(f"  OAuth Client ID    : {state['client_id']}")
    print(f"  OAuth Client Secret: {state['client_secret']}")
    print(f"  Approval PIN       : {state['approval_pin']}")
    print("=" * 72)
    return 0


def _ensure_streams_for_pythonw() -> None:
    if sys.stdout is None or sys.stderr is None:
        SAVES_DIR.mkdir(parents=True, exist_ok=True)
        log_fh = open(LOG_FILE, "a", encoding="utf-8", buffering=1)
        if sys.stdout is None:
            sys.stdout = log_fh
        if sys.stderr is None:
            sys.stderr = log_fh


def main() -> int:
    _ensure_streams_for_pythonw()

    parser = argparse.ArgumentParser(description="HELA Engine Web MCP + OAuth 2.1 Bridge")
    parser.add_argument("--port", type=int, default=int(os.environ.get("HELA_MCP_WEB_PORT", DEFAULT_BRIDGE_PORT)))
    parser.add_argument("--hela-port", type=int, default=int(os.environ.get("HELA_MCP_PORT", DEFAULT_HELA_MCP_PORT)))
    parser.add_argument("--workspace", type=Path, default=ENGINE_ROOT)
    parser.add_argument("--tunnel", choices=["auto", "ngrok", "cloudflared", "none"], default="auto")
    parser.add_argument("--ngrok-domain", default=os.environ.get("HELA_NGROK_DOMAIN", ""))
    parser.add_argument("--ngrok-authtoken", default=os.environ.get("HELA_NGROK_AUTHTOKEN", ""))
    parser.add_argument("--setup-ngrok", action="store_true", help="Interactive setup for permanent ngrok domain")
    parser.add_argument("--install-autostart", action="store_true", help="Install silent Windows Startup autostart")
    parser.add_argument("--uninstall-autostart", action="store_true", help="Remove Windows Startup autostart")
    parser.add_argument("--no-tunnel", action="store_true", help="Run local OAuth bridge without any public tunnel")
    parser.add_argument("--no-auto-launch", action="store_true", help="Do not auto-launch HelaEngine.exe GUI on tool calls")
    parser.add_argument("--rotate-credentials", action="store_true", help="Generate fresh Client ID, Secret, and PIN")
    args = parser.parse_args()

    if args.uninstall_autostart:
        removed = uninstall_windows_autostart()
        print("Autostart removed." if removed else "Autostart entry was not present.")
        return 0

    if args.setup_ngrok:
        return run_interactive_ngrok_setup(args.port, args.hela_port)

    if args.install_autostart:
        vbs = install_windows_autostart(args.port, args.hela_port)
        print(f"Autostart installed: {vbs}")
        return 0

    if args.rotate_credentials and STATE_FILE.exists():
        STATE_FILE.unlink()

    auto_launch = not args.no_auto_launch and os.environ.get("HELA_MCP_AUTO_LAUNCH", "1") != "0"
    backend = HelaMcpBackend(args.workspace.resolve(), hela_port=args.hela_port, auto_launch_editor=auto_launch)
    ctx = BridgeContext(backend=backend, bridge_port=args.port)

    ngrok_domain = _normalize_domain(args.ngrok_domain or str(ctx.state.get("ngrok_domain", "")))
    ngrok_token = (args.ngrok_authtoken or str(ctx.state.get("ngrok_authtoken", ""))).strip()
    if args.ngrok_domain and ngrok_domain != ctx.state.get("ngrok_domain"):
        ctx.state["ngrok_domain"] = ngrok_domain
        _save_state(ctx.state)
    if args.ngrok_authtoken and ngrok_token != ctx.state.get("ngrok_authtoken"):
        ctx.state["ngrok_authtoken"] = ngrok_token
        _save_state(ctx.state)

    tunnel_mode = "none" if args.no_tunnel else args.tunnel
    if tunnel_mode == "auto":
        tunnel_mode = "ngrok" if ngrok_domain else "cloudflared"

    class BoundHandler(HelaWebMcpHandler):
        pass

    BoundHandler.ctx = ctx

    server = ThreadingHTTPServer(("127.0.0.1", args.port), BoundHandler)
    print(f"[HELA-WEB-MCP] Local OAuth+MCP Bridge listening on http://127.0.0.1:{args.port} (tunnel={tunnel_mode})", flush=True)
    print(f"[HELA-WEB-MCP] OAuth Client ID    : {ctx.state['client_id']}", flush=True)
    print(f"[HELA-WEB-MCP] OAuth Client Secret: {ctx.state['client_secret']}", flush=True)
    print(f"[HELA-WEB-MCP] Approval PIN       : {ctx.state['approval_pin']}", flush=True)

    supervisor: TunnelSupervisor | None = None
    if tunnel_mode != "none":
        supervisor = TunnelSupervisor(
            ctx=ctx,
            port=args.port,
            mode=tunnel_mode,
            ngrok_domain=ngrok_domain,
            ngrok_authtoken=ngrok_token,
        )
        supervisor.start()

    try:
        server.serve_forever()
    except KeyboardInterrupt:
        print("\n[HELA-WEB-MCP] Shutting down...", flush=True)
    finally:
        if supervisor is not None:
            supervisor.stop()
        server.shutdown()
        server.server_close()
        backend.shutdown()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
