# HELA Genesis + Asset Forge — Release Roadmap

## Vision

HELA will not compete by copying Unreal Engine feature-for-feature. The product goal is an AI-native, intent-driven game creation workflow:

> Describe a world. Generate a validated plan. Build it safely. Playtest it. Refine it.

The first public-facing milestone is a polished, playable technology demo built inside HELA Studio:

> **Rainy Abandoned Railway Station** — a small first-person exploration/horror scene with generated/procedural props, lighting, weather, a flashlight, a story note, a sound trigger, and a short train-reveal sequence.

## Non-negotiable product principles

1. **Plan before mutation** — AI must produce a structured plan before changing a scene.
2. **Reversible changes** — every AI build creates an undo checkpoint and a named version.
3. **Tool-mediated execution** — AI uses typed HELA tools; it does not receive unrestricted project write access.
4. **Deterministic validation** — missing assets, invalid transforms, broken scripts, unreachable objectives, and obvious performance problems are checked by HELA.
5. **Free-first asset workflow** — procedural assets and cleared CC0 assets always work without a paid generation API.
6. **Provider independence** — Gemini Cloud, local OpenAI-compatible models, and a deterministic fallback must share the same tool and plan contracts.
7. **Honest capability labels** — experimental features are visibly marked; generated assets retain provenance metadata.
8. **Every milestone remains playable** — no long branch of work may leave the main demo unbuildable.

## Phase 1 — Genesis vertical slice

### Milestone 1: Stable AI configuration

- Centralize provider/model configuration.
- Keep Gemini Cloud as the default high-quality provider.
- Keep Ollama/LM Studio/vLLM through the existing OpenAI-compatible endpoint.
- Add a deterministic local fallback for plan parsing and simple procedural builds.
- Remove duplicated hard-coded model defaults from separate AI systems.

**Acceptance:** switching provider does not change the tool schema or scene mutation contract.

### Milestone 2: Intent and plan contracts

Introduce structured contracts:

- `WorldIntent`
- `GenesisPlan`
- `GenesisOperation`
- `AssetSpec`
- `ValidationIssue`
- `BuildVersion`

The model response must be parseable, schema-checked, and shown to the user before apply.

**Acceptance:** malformed or incomplete model output is rejected without touching the scene.

### Milestone 3: Plan preview and safe apply

Add a Genesis panel to HELA Studio:

- Prompt input
- Generated plan
- Operation list
- Asset source and license badges
- Warnings
- Apply, cancel, partial apply, and undo controls
- Build/version history

Apply flow:

1. Validate the plan.
2. Create a Scene undo checkpoint.
3. Execute typed operations through `EngineToolDispatcher`.
4. Capture tool traces and results.
5. Run post-build validation.
6. Save a named build version.
7. Offer rollback if validation fails.

**Acceptance:** one failed operation does not leave an untracked partial build.

### Milestone 4: Asset Forge

Always-available free path:

- Procedural prop generator for lamps, sleepers, rails, walls, fences, crates, signs, pipes, rocks, and train parts.
- Material variation generator using existing HELA PBR materials.
- Controlled variation seeds for reproducibility.
- Collision and LOD metadata.
- Asset preview and provenance sidecar files.

Cleared external path:

- Search and import Poly Haven CC0 assets through the existing integration.
- Store source URL and license in metadata.
- Never silently treat unprovenanced audio, motion, character, or other third-party content as cleared for redistribution.

Optional path:

- Local image/texture/3D adapters, only when installed and explicitly enabled by the user.

**Acceptance:** the railway demo can be built with no paid API and no unresolved external asset requirement.

### Milestone 5: Validation and playtest

Initial validator checks:

- Missing/unsafe asset paths
- Duplicate IDs and names where relevant
- Invalid transforms and non-finite values
- Player spawn collision or invalid location
- Broken Lua callback names and missing script files
- Quest/objective references with no target
- Dialogue references with no dialogue asset
- Floating props and below-terrain placement where detectable
- Excessive entity/material/texture counts
- Culling/LOD visibility regressions
- No fatal log errors

Initial playtest agent:

- Start the scene.
- Move through the generated route.
- Interact with the story note.
- Trigger the sound event.
- Reach the train reveal.
- Confirm control returns after the sequence.
- Record a screenshot and a machine-readable report.

**Acceptance:** the railway demo produces a green/amber/red report and never claims success when a required objective is unreachable.

## Phase 2 — Public demo hardening

- Fix known NEXUS culling/LOD, frozen FPS, engine-stop, cache-retention, and editor UX issues.
- Add benchmark capture before and after Genesis builds.
- Add clean-machine package testing.
- Add GPU compatibility profiles for AMD, NVIDIA, and Intel where available.
- Add crash-safe build recovery.
- Add explicit offline mode.
- Add Sinhala and English prompt examples.

## Phase 3 — Release candidate

- Freeze the first demo feature set.
- Clear or remove every redistributable asset with unresolved provenance.
- Run complete automated tests and the manual playtest checklist.
- Build a clean portable package.
- Verify no API keys or private files are packaged.
- Sign the executable if distributing to other users.
- Publish user documentation, known limitations, and support/crash instructions.

## Model strategy

The initial release does **not** require training a foundation model from scratch.

- Gemini Flash-class model: fast cloud planning, tool calling, and optional viewport reasoning.
- Higher-reasoning cloud model: optional complex planning and diagnosis.
- Local Qwen-class model: private/offline coding and small builds through the existing OpenAI-compatible endpoint.
- Deterministic fallback: procedural demo generation and schema validation without a model.

HELA's proprietary value is the plan contract, world graph, tool catalog, validator, playtest loop, asset provenance system, and accumulated successful build traces. A HELA-specialized fine-tuned model can be considered only after these contracts and datasets are stable.

## Definition of done for the first public demo

A fresh Windows user can:

1. Open HELA Studio.
2. Enter the railway-station prompt.
3. Review a structured Genesis plan.
4. Apply it without manually writing Lua or placing every prop.
5. See free/procedural asset provenance.
6. Play the scene from start to finish.
7. Trigger the story sequence and return to gameplay.
8. Inspect validation and playtest results.
9. Undo the build and restore the previous scene.
10. Run the packaged demo without a Gemini key.

## Working rule

Each implementation step must leave behind:

- Buildable code
- A focused automated test where practical
- A short changelog entry
- A reproducible demo command
- No secrets in source, assets, or packages
