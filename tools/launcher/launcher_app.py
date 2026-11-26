"""
HELA Studio Hub - Next-Gen Official Engine Launcher & OTA Updater
Copyright (c) 2026 HELA Engine Project.
"""

import os
import sys
from pathlib import Path
import webview

# Ensure launcher directory is in sys.path
CURRENT_DIR = Path(__file__).resolve().parent
sys.path.insert(0, str(CURRENT_DIR))

from launcher_backend import LauncherAPI

def main():
    api = LauncherAPI()
    if getattr(sys, 'frozen', False):
        ui_path = Path(sys._MEIPASS) / "tools" / "launcher" / "launcher_ui.html"
        if not ui_path.exists():
            ui_path = Path(sys.executable).parent / "tools" / "launcher" / "launcher_ui.html"
    else:
        ui_path = CURRENT_DIR / "launcher_ui.html"

    if not ui_path.exists():
        print(f"[ERROR] UI template not found at: {ui_path}")
        sys.exit(1)

    # Initialize pywebview native window using Microsoft Edge Chromium WebView2
    window = webview.create_window(
        title="HELA Studio Hub - Official Engine Launcher & OTA",
        url=str(ui_path),
        js_api=api,
        width=1120,
        height=720,
        min_size=(960, 620),
        background_color="#0a0a0c",
        easy_drag=False,
        text_select=False
    )

    api.set_window(window)

    # Start Edge Chromium WebView2 event loop
    webview.start(gui="edgechromium", debug=False)

if __name__ == "__main__":
    main()
