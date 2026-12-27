# HELA Engine — AI Co-Director (Gemini API) & Antigravity MCP Setup

HELA Engine includes a unified **36-tool Engine Control Layer** (`EngineToolDispatcher`) that lets **both**:
1. **Built-in AI Co-Director inside HELA Studio** (Google Gemini `v1beta` Function Calling + Vision, or any free local OpenAI-compatible endpoint such as **Ollama** / **LM Studio**), and
2. **External Antigravity (or any MCP client on your PC)** via `HelaMCP.exe` (MCP JSON-RPC 2.0 over `stdio`) + HELA's embedded localhost bridge (`127.0.0.1:47821`)

discuss architecture, inspect the live 3D scene & viewport PNG screenshots, write and syntax-check Lua scripts, generate terrain, scatter foliage, download CC0 PolyHaven models, author quests/dialogues/PBR materials/HUDs, enter Play Mode, and build complete playable games end-to-end.

---

## 1. Connecting Antigravity on Windows (MCP)

> [!IMPORTANT]
> HELA never overwrites your global Antigravity configuration automatically. Use the **"Antigravity MCP Config"** button inside HELA Studio (**AI Co-Director** window) or add the snippet below manually.

Add the `hela-engine` server entry to your Antigravity global MCP configuration file at `%USERPROFILE%\.gemini\config\mcp_config.json` (Antigravity 2.0; legacy IDE builds may also read `%USERPROFILE%\.gemini\antigravity\mcp_config.json`):

```json
{
  "mcpServers": {
    "hela-engine": {
      "command": "D:/hela/HelaMCP.exe",
      "args": ["--workspace", "D:/hela"],
      "env": {
        "HELA_MCP_PORT": "47821"
      }
    }
  }
}
```

### Live Mode vs Headless Fallback
- **When `HelaEngine.exe` is open:** `HelaMCP.exe` detects the embedded loopback HTTP server at `http://127.0.0.1:47821/health` and forwards every tool call onto the HELA Editor main thread (`POST /mcp`). You will watch entities, terrain, lighting, HUD elements, and Lua scripts appear **live in the 3D viewport** in real time.
- **When `HelaEngine.exe` is closed:** `HelaMCP.exe` runs headlessly in `D:/hela` so Antigravity can still create `.hela` scenes, `.lua` scripts, `.hela_quest` files, `.hela_dlg` dialogues, `.hela_mat` PBR materials, and call `launch_hela_editor` at any time to boot the full GUI editor and attach live.
- **Console/stdio isolation:** `HelaMCP.exe` duplicates the raw `stdout` binary pipe exclusively for newline-delimited JSON-RPC 2.0 responses and routes all internal engine logs to `stderr`, preventing log corruption on Windows.
- **Security:** `LiveMcpHttpServer` binds strictly to `127.0.0.1`, validates `Host` and `Origin` headers to block cross-origin browser requests, and `ResolveSafeWorkspacePath` restricts file writes/reads to safe relative workspace paths (blocking traversal `..`, absolute OS paths, and credential files).

### Optional CLI Flags & Environment Variables
- `HELA_MCP_PORT` (default `47821`): Override the localhost bridge port if running multiple instances.
- `--workspace <dir>`: Explicitly set the HELA project root directory.
- `--port <num>`: Override port via CLI flag instead of environment variable.

---

## 2. Built-in Gemini API & Local AI Co-Director (Inside HELA Studio)

Open **AI Co-Director** from:
- Top toolbar: **`AI Co-Director`** button
- Bottom status bar: **`MCP:47821`** live status badge
- Bottom drawer -> **`Gemini AI`** tab -> **`Open AI Co-Director`** button

### Option A: Google Gemini API (Cloud)
1. Get a Gemini API key from Google AI Studio.
2. Either paste the key into the AI Co-Director **Settings** (saved locally at `%LOCALAPPDATA%\HelaEngine\gemini_api_key.txt`, **never** in the repo) or set the `GEMINI_API_KEY` environment variable before starting `HelaEngine.exe`.
3. Choose a model (default `gemini-2.5-flash`; `gemini-2.5-pro` is also selectable) and toggle **Send Viewport PNG (Vision)** if you want the agent to automatically inspect the current 3D viewport on each prompt.

### Option B: Free Unlimited Local AI (Ollama / LM Studio)
1. Install Ollama and pull a tool-calling coding model, for example:
   ```powershell
   ollama pull qwen2.5-coder:7b
   ```
2. In **AI Co-Director**, switch Provider to **Local / OpenAI-Compatible** with endpoint `http://127.0.0.1:11434/v1/chat/completions` and your local model name.

### Discuss Mode vs Build Mode + 1-Click Undo
- **Discuss Mode:** Read-only architecture brainstorming and inspection (`get_scene_overview`, `list_project_assets`, `read_project_file`, `get_lua_api_reference`, `read_logs`, `capture_viewport_screenshot`). Any scene/file mutation tool call is automatically blocked.
- **Build Mode:** Full multi-step agent loop (up to 14 tool steps per turn by default) with real-time tool trace streaming, **1-click Undo Last AI Build** checkpoint, and **Stop** cancellation.

---

## 3. Available Tools (36 Engine Tools + `launch_hela_editor`)

| Category | Tools |
|---|---|
| **Inspection & Editor Launch** | `get_engine_status`, `get_scene_overview`, `list_entities`, `get_entity`, `launch_hela_editor` (MCP CLI) |
| **Scene & Templates** | `create_scene`, `load_scene`, `save_scene`, `save_prefab`, `instantiate_prefab`, `undo`, `redo`, `set_play_mode` |
| **Entities & Placement** | `spawn_entity`, `batch_spawn_entities`, `update_entity`, `delete_entity`, `clone_entity` |
| **World, Terrain & Foliage** | `set_world_settings`, `setup_terrain`, `sculpt_terrain`, `query_terrain_height`, `configure_water`, `scatter_foliage` |
| **Assets & PolyHaven 3D** | `list_project_assets`, `search_polyhaven_assets`, `download_and_spawn_polyhaven_asset` |
| **Lua 5.4 Scripting** | `get_lua_api_reference`, `read_project_file`, `write_lua_script` *(validated with `luaL_loadbuffer` + optional hot-reload)* |
| **Quests, Dialogues, Materials, HUD** | `create_quest` (`.hela_quest`), `create_dialogue` (`.hela_dlg`), `create_material` (`.hela_mat`), `configure_hud` (`UICanvas`) |
| **Vision & Debugging** | `set_camera`, `capture_viewport_screenshot` *(live PNG + base64 Vision)*, `read_logs` |

---

## 4. Example Prompts to Build a Complete Playable Game

Try sending these either to **Antigravity** (with the `hela-engine` MCP server enabled) or directly inside HELA Studio's **AI Co-Director (Build Mode)**:

- *"Use `get_scene_overview` first, then build a complete playable Ancient Temple Relic Quest game: rolling terrain (`setup_terrain`), misty sunset atmosphere (`set_world_settings`), stone ruin pillars & golden relic altar (`batch_spawn_entities` + `create_material`), an Elder NPC with a branching `.hela_dlg` conversation (`create_dialogue`), a `.hela_quest` relic collection objective (`create_quest`), interactive relic pickup Lua script (`write_lua_script`), and a clean HUD quest tracker (`configure_hud`). Save to `assets/scenes/temple_relic_game.hela`, capture a viewport screenshot, inspect it, and report `read_logs`."*
- *"Switch to Discuss Mode and review our current `assets/scripts/player.lua` and `get_scene_overview` for gameplay bottlenecks before making edits."*
