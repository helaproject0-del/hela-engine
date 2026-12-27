# HELA Engine — Release Readiness, Controls & License Audit

## 1. Test / Playtest Readiness Summary

| Area | Status | Notes |
|---|---|---|
| **Renderer Backend** | **Vulkan 1.3 (Default when available)** | Default launch tries Vulkan 1.3 and falls back to OpenGL 3.3 Core (`Renderer3D`, `--opengl`) when Vulkan initialization fails. Keep DirectX 12 (`--dx12`) opt-in experimental until feature parity is complete. |
| **Automated Test Suite** | **69/69 CTest suites passing** | Verified on the Windows MinGW-w64 Release build (2026-12-27); includes `HelaSceneAssetLifecycle` reload purge coverage. |
| **Cutscene & Sequencer v2** | **Ready** | Supports `.hela_seq` v1 & v2 (`FOV`, handheld shake, fade in/out, configurable letterbox, easing curves, `LookAtTarget`, entity transform/anim actor tracks, timed SFX/music/dialogue/objective/subtitle/Lua cues, seamless `MidGameCutscene` return & skip). |
| **Survival & Stealth Gameplay** | **Ready** | 3D ray-AABB line-of-sight occlusion, concrete cover detection (`Q`), Listen Mode (`X`), `NavGrid` A* obstacle steering for Echo & Infected, bullet hitscan (`SurvivalSystem::CheckBulletHit`), backpack crafting (`B`), Nail Bomb proximity/fuse shrapnel, Behemoth spore throw, stealth takedown & counter-shiv. |
| **Interaction & Story Triggers** | **Ready** | `Door` collider toggle on open, climbable `Ladder`, readable `StoryNote` modal, `TriggerAction::ExecuteScript`, `Checkpoint`, `PlayCutscene`, `StartDialogue`, and standalone `LoadLevel`. |
| **Save / Load v2 & Checkpoints** | **Ready** | Dedicated checkpoint file (`saves/<scene>_checkpoint.dat`), `Scene` custom flags, objectives, `g_Blackboard`, quests, dialogue history, full `SurvivalSystem` inventory/pickups/Echo/infected state, and camera/Physics/Motorica teleport sync. |
| **Standalone Distribution** | **Ready** | Launch via `game.manifest` (`docs/PACKAGING_A_GAME.md`, `tools/package_game.py`). |

---

## 2. Survival, Story & Sequencer Controls Reference

| Key | Action |
|---|---|
| `WASD` / `Mouse` | Move & Look |
| `C` | Toggle Crouch (reduces footstep acoustic noise & lowers silhouette) |
| `Q` | Snap / Exit Low Concrete Cover |
| `X` (Hold) | Listen Mode (echolocation outline through walls) |
| `L` | Toggle Tactical Flashlight |
| `RMB` + `LMB` | Aim & Fire Weapon (uses scavenged cylinder/shell ammo in Survival Mode) |
| `E` | Interact (Open/Close Door, Climb Ladder, Read Story Note, Stealth Takedown / Counter-Shiv) |
| `F` | Quick Counter-Shiv during Runner/Stalker grapple |
| `V` | Melee Strike (2x4 Plank / Upgraded Spiked Plank) |
| `Left Alt` | Evasive Dodge Roll |
| `G` / `Shift+G` | Aim & Throw Molotov or Brick/Bottle (`G`), or Nail Bomb (`Shift+G`) |
| `H` | Use Crafted Health Kit |
| `B` -> `1..5` | Open Real-Time Survival Backpack & Craft (`1` Medkit, `2` Shiv, `3` Molotov, `4` Nail Bomb, `5` Upgraded Plank) |
| `R` (when dead) | Reload Last Checkpoint (`slot 0`) |
| `F8` | Toggle Cutscene Timeline Editor |
| `Shift+F8` | Toggle Project Preferences |
| `Space` / `ESC` | Skip active Skippable Cutscene (or close open Story Note) |

---

## 3. Third-Party License & Commercial Distribution Checklist

1. **Preserve In-Repo Notice Files**: Always bundle [NOTICE.md](../NOTICE.md), [assets/fonts/OFL.txt](../assets/fonts/OFL.txt), [assets/fonts/FONT-AWESOME-LICENSE.txt](../assets/fonts/FONT-AWESOME-LICENSE.txt), and [assets/animations/quaternius/LICENSE.txt](../assets/animations/quaternius/LICENSE.txt).
2. **Audit Non-CC0 / Unprovenanced Folders Before Commercial Release**:
   - `assets/motion/motorica.emp` — no in-repo provenance/license document; obtain redistribution permission or replace before commercial release.
   - `assets/models/player/ue5_manny/manny.emm` and `assets/models/ue4_mannequin/` — Unreal Engine sample content; Epic Games terms apply.
   - Poly Haven / AmbientCG textures and Quaternius animation packs are CC0 1.0.
3. **Never Ship Secrets**: Ensure `assets/config/gemini_api_key*` stays excluded (handled by `.gitignore` and `tools/package_game.py`).
