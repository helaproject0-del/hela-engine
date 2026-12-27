#!/usr/bin/env python3
"""Tiny CLI client for HELA Engine's live MCP bridge (127.0.0.1:47821).

Usage:
    python tools/hela_mcp.py health
    python tools/hela_mcp.py tools
    python tools/hela_mcp.py status
    python tools/hela_mcp.py call <tool_name> '<json args>'
    python tools/hela_mcp.py shot [out.png]

Exit code is 1 when the bridge is unreachable or the tool returns an error.
"""

import json
import sys
import urllib.error
import urllib.request

URL = "http://127.0.0.1:47821"


def post(payload, timeout=120):
    data = json.dumps(payload).encode("utf-8")
    req = urllib.request.Request(
        URL + "/mcp",
        data=data,
        headers={
            "Content-Type": "application/json",
            "Origin": URL,
            "Accept": "application/json",
        },
        method="POST",
    )
    with urllib.request.urlopen(req, timeout=timeout) as r:
        body = r.read().decode("utf-8", errors="replace")
    return json.loads(body) if body.strip() else {}


def health():
    try:
        with urllib.request.urlopen(URL + "/health", timeout=5) as r:
            return json.loads(r.read().decode("utf-8"))
    except Exception as exc:  # noqa: BLE001
        return {"ok": False, "error": str(exc)}


def rpc(method, params=None, rid=1):
    return post({"jsonrpc": "2.0", "id": rid, "method": method, "params": params or {}})


def call_tool(name, args):
    resp = rpc("tools/call", {"name": name, "arguments": args})
    res = resp.get("result", resp)
    # Unwrap MCP content blocks when present.
    content = res.get("content") if isinstance(res, dict) else None
    if content:
        texts = [c.get("text", "") for c in content if c.get("type") == "text"]
        payload = "\n".join(t for t in texts if t)
        try:
            return json.loads(payload)
        except Exception:  # noqa: BLE001
            return payload
    return res


def main(argv):
    if len(argv) < 2:
        print(__doc__)
        return 1
    cmd = argv[1]

    if cmd == "health":
        h = health()
        print(json.dumps(h, indent=2))
        return 0 if h.get("ok") else 1

    if cmd == "tools":
        resp = rpc("tools/list")
        tools = resp.get("result", {}).get("tools", [])
        for t in tools:
            print(t.get("name"))
        print(f"\n{len(tools)} tools")
        return 0

    if cmd == "status":
        print(json.dumps(call_tool("get_engine_status", {}), indent=2)[:4000])
        return 0

    if cmd == "call":
        if len(argv) < 3:
            print("need a tool name")
            return 1
        args = json.loads(argv[3]) if len(argv) > 3 else {}
        out = call_tool(argv[2], args)
        print(json.dumps(out, indent=2)[:4000] if not isinstance(out, str) else out[:4000])
        return 0

    if cmd == "shot":
        path = argv[2] if len(argv) > 2 else "artifacts/mcp_captures/night_mail.png"
        out = call_tool("capture_viewport_screenshot", {"save_path": path, "include_ui": False})
        print(json.dumps(out, indent=2)[:1200] if not isinstance(out, str) else out[:1200])
        return 0

    print(f"unknown command: {cmd}")
    return 1


if __name__ == "__main__":
    try:
        sys.exit(main(sys.argv))
    except urllib.error.URLError as exc:
        print(f"bridge unreachable: {exc}")
        sys.exit(1)
