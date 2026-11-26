import urllib.request
import json
import time
import shutil
import os
import ctypes
from ctypes import wintypes


def mcp(tool, args=None):
    if args is None:
        args = {}
    payload = json.dumps({
        "jsonrpc": "2.0",
        "id": 1,
        "method": "tools/call",
        "params": {"name": tool, "arguments": args},
    }).encode()
    req = urllib.request.Request(
        "http://127.0.0.1:47821/mcp",
        data=payload,
        headers={"Content-Type": "application/json"},
    )
    return json.loads(urllib.request.urlopen(req, timeout=45).read().decode())


def focus_hela_window():
    import subprocess
    user32 = ctypes.windll.user32
    # Get PID of HelaEngine.exe
    out = subprocess.check_output(
        ["powershell", "-NoProfile", "-Command",
         "(Get-Process HelaEngine -ErrorAction SilentlyContinue | Select-Object -First 1).Id"],
        text=True
    ).strip()
    target_pid = int(out) if out.isdigit() else 0
    found_hwnd = []

    @ctypes.WINFUNCTYPE(wintypes.BOOL, wintypes.HWND, wintypes.LPARAM)
    def enum_cb(hwnd, lparam):
        if user32.IsWindowVisible(hwnd):
            pid = wintypes.DWORD()
            user32.GetWindowThreadProcessId(hwnd, ctypes.byref(pid))
            buf = ctypes.create_unicode_buffer(256)
            user32.GetWindowTextW(hwnd, buf, 256)
            if (target_pid and pid.value == target_pid) or ("Hela" in buf.value or "HELA" in buf.value or "BLACKWOOD" in buf.value):
                found_hwnd.append((hwnd, buf.value))
        return True

    user32.EnumWindows(enum_cb, 0)
    if found_hwnd:
        hwnd, title = found_hwnd[0]
        print(f"Found HelaEngine window: hwnd={hwnd} title='{title}' pid={target_pid}")
        user32.ShowWindow(hwnd, 9)  # SW_RESTORE
        user32.SetForegroundWindow(hwnd)
        time.sleep(0.30)
        return hwnd
    return None


def send_vk(vk_code, hold=0.09):
    user32 = ctypes.windll.user32
    KEYEVENTF_KEYUP = 0x0002
    scan = user32.MapVirtualKeyW(vk_code, 0)
    user32.keybd_event(vk_code, scan, 0, 0)
    time.sleep(hold)
    user32.keybd_event(vk_code, scan, KEYEVENTF_KEYUP, 0)
    time.sleep(0.15)


def capture_to(name, include_ui=False):
    r = mcp("capture_viewport_screenshot", {"include_ui": include_ui})
    t = r["result"]["content"][0]["text"]
    meta = json.loads(t.split("\n", 1)[1])
    src = os.path.join(r"D:\hela", meta["path"])
    for folder in (r"D:\hela\assets\screenshots", r"D:\hela\artifacts\bw_verify"):
        os.makedirs(folder, exist_ok=True)
        shutil.copyfile(src, os.path.join(folder, name + ".png"))
    print(f"CAPTURED: {name}.png ({meta['width']}x{meta['height']}, ui={include_ui})")


# 1. Wait for live MCP HTTP server to finish initializing
ready = False
for _ in range(90):
    try:
        urllib.request.urlopen("http://127.0.0.1:47821/health", timeout=2).read()
        ready = True
        break
    except Exception:
        time.sleep(1.0)
if not ready:
    raise RuntimeError("Live MCP server did not respond on 127.0.0.1:47821")

# 2. Ensure runtime_initialized is true and Blackwood scene entities are loaded
for _ in range(90):
    try:
        st = mcp("get_engine_status")
        txt = st["result"]["content"][0]["text"]
        if '"runtime_initialized": true' in txt:
            jtxt = txt[txt.index("{"):]
            data = json.loads(jtxt)
            if data.get("entity_count", 0) >= 200:
                print("ENGINE STATUS:\n", json.dumps(data, indent=2))
                break
    except Exception:
        pass
    time.sleep(1.0)

# 3. Capture 7 Edit Mode architectural & hero shots across every room + exterior + Granny close-up
shots = [
    ("bw_01_foyer",     [0.0, 1.65, 6.8],   -90.0, -4.0),
    ("bw_02_bedroom",   [-4.4, 1.65, 6.3], -168.0, -7.0),
    ("bw_03_living",    [4.0, 1.65, 5.2],    16.0, -7.0),
    ("bw_04_dining",    [4.1, 1.68, -0.3],  -36.0, -9.0),
    ("bw_05_cellar",    [-5.0, 1.68, 1.2], -114.0, -7.0),
    ("bw_06_granny",    [5.1, 1.35, -4.2],  -68.0, -4.0),
    ("bw_07_porch_car", [-3.8, 2.25, 20.8], -74.0,  2.0),
]

for nm, pos, yaw, pitch in shots:
    mcp("set_camera", {"position": pos, "yaw": yaw, "pitch": pitch})
    time.sleep(0.35)
    capture_to(nm, include_ui=False)

# 4. Enter Play Mode -> Atmospheric RE7/P.T. Title Screen (with full ImGui UI!)
res = mcp("set_play_mode", {"mode": "play"})
print("ENTER PLAY:", res["result"]["content"][0]["text"])
time.sleep(1.6)
capture_to("bw_08_play_title", include_ui=True)

# 5. Focus window & press ENTER to trigger Phase 1 Wake-Up Intro Cutscene (2.39:1 Letterbox)
hwnd = focus_hela_window()
print("FOCUSED HWND:", hwnd)
if hwnd:
    send_vk(0x0D)  # VK_RETURN
    time.sleep(1.8)
    capture_to("bw_09_play_intro", include_ui=True)

    # Wait for 4.6s Wake-Up Intro Cutscene to hand off to Phase 2 Active Gameplay HUD!
    time.sleep(3.8)
    capture_to("bw_10_play_hud", include_ui=True)

    # Press [TAB] to open Survival Inventory & Case File Checklist!
    send_vk(0x09)  # VK_TAB
    time.sleep(0.45)
    capture_to("bw_11_play_inventory", include_ui=True)

    # Close [TAB] before returning cleanly to Edit Mode
    send_vk(0x09)
    time.sleep(0.25)

# 6. Check renderer stats & recent logs for any Lua or engine errors!
st2 = mcp("get_engine_status")
print("--- PLAY STATUS ---")
print(st2["result"]["content"][0]["text"])

logs = mcp("read_logs", {"lines": 80})
print("--- RECENT LOGS ---")
print(logs["result"]["content"][0]["text"])

# 7. Return cleanly to Edit Mode and verify clean Edit camera!
res_edit = mcp("set_play_mode", {"mode": "edit"})
print("EXIT PLAY:", res_edit["result"]["content"][0]["text"])
time.sleep(0.4)
mcp("set_camera", {"position": [0.0, 1.75, 6.8], "yaw": -90.0, "pitch": -4.0})
print("Verification complete and returned cleanly to Edit Mode.")
