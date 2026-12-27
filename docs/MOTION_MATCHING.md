# Motorica Motion Matching (Hela Engine)

The UE5 Manny character is driven by a cost-based motion-matching stack, not blend trees. This document
describes the pipeline, the data assets, the tuning knobs and the audit tooling.

## Pipeline

```
WASD input + camera yaw
        |
        v
TrajectoryGenerator (Hela::PredictTrajectory, spring-damper vel/turn response)
        |  future horizons +0.2s / +0.4s / +0.6s (Motorica cfg), history -0.2s / -0.4s
        v
MotionMatcher::update  (search every 100 ms, or on sudden intent change / gait mismatch / non-looping clip end)
        |
        v
Feature vector (27 dim, z-score normalized, weighted):
  foot L/R pos 0.75 | foot L/R vel 0.5 | hip vel 0.5 | traj pos 1.5 | traj dir 1.0
        |
        v
MotionDatabase::search  - AABB block pruning (BlockSize 16), gait gating, ignore-range
        |                  (same clip, +/-0.3 s), hysteresis (0.18 + adaptive +0.22, x2.2 while blending)
        v
startTransition -> Motorica Inertializer (spring-damper, halflife 0.18 s) -> Pose
        |
        +-> FootIKSolver (two-bone, raycast against Jolt physics, anti foot-slide)
        +-> applyJumpAndLandPose (vertical velocity, air blend, landing timer)
        |
        v
MannyRetarget (29 joints -> 89 skinned bones) -> GetMannySkinPalette() -> GPU skinning
```

## Data assets

| Asset | Format | Size | Role |
|---|---|---|---|
| `assets/motion/motorica.emp` | EMP1 binary (Ember Engine MM Dataset v1, 30 fps) | 77 MB | 252 clips, 166,148 frames (~92 min) |
| `assets/models/player/ue5_manny/manny.emm` | EMM1 binary | 15 MB | 276,534 verts, 89 bones, 2 parts |
| `assets/animations/quaternius/` | FBX + GLB (Quaternius UAL1/UAL2 Standard) | ~88 MB | 86 action clips (+ root-motion variants) for `PlayMannyAction()` and skeletal animation sources |
| `assets/animations/mocap_ue5/*.fbx` (optional) | FBX (ufbx at runtime) | not bundled | Extra action clips indexed automatically if the folder is present |

Locomotion clips are organized by folder-like keys (`idle/`, `walking/`, `running/`, `sprinting/`,
`transitions/`) which drives gait classification in `MotionDatabase::build()`.

### Verified database stats (via `tools/mm_audit.py`)

```
joints=29   clips=252   frames=166,148
idle 3 | walk 79 | run 100 | sprint 26 | transition 13 | transition-like 31
verdict: PASS   (no NaN quats, no zero-frame clips, no duplicate names)
EMM consumed=exact (parser reaches EOF exactly)
```

## Tuning knobs (Motorica cfg, MotionMatching.cpp:705-719)

| Knob | Value | Effect |
|---|---|---|
| `searchInterval` | 0.10 s | Match frequency |
| `transitionMargin` | 0.18 | Hysteresis vs the current clip |
| `ignoreRangeSec` | 0.30 s | Skip frames too close to current playback |
| `inertHalflife` | 0.18 s | Transition spring decay |
| `walkRunSplit` | 2.35 m/s | Gait boundary walk/run |
| `runSprintSplit` | 4.85 m/s | Gait boundary run/sprint |
| `idleSpeedThreshold` | 0.22 m/s | Below this, sticks release to Idle_Loop |

Adaptive hysteresis (MotoricaSystem.h:903): steady movement adds +0.22 to the margin, and while the
inertializer is actively blending the margin is multiplied by up to x2.2 - prevents clip chatter.

## Audit tool

```bat
python tools/mm_audit.py
```
Reads both binaries (read-only), verifies magic bytes, joint lists, per-clip stats, gait counts and
structural integrity (NaN/unnormalized quats, zero-frame clips, duplicates), and prints PASS/FAIL.
Use after producing any new `.emp`/`.emm` with the (private) Ember Engine packer.

## Runtime-facing API

`MotionMatchingController` (src/Animation/MotionMatching.cpp / .h)

- `Initialize()` - loads EMP/EMM, builds the database, initializes matcher (see startup log lines
  `[HELA MOTORICA] ...`, or `[HELA ANIM]` fallback lines when the dataset is missing)
- `PlayMannyAction(name [, loop])` / `StopMannyAction(fadeOutTime)` - one-shot action clips
  from the UAL animation stacks (idle, walk/sprint, jump, roll, crouch, dance, spell, sword
  combo, block, reload, throw, hit, death, interactions; plus any optional clips under
  `assets/animations/mocap_ue5/`; resolved case-insensitively)
- `GetMatchCost()` / `GetTrajCost()` / `GetPoseCost()` - live cost telemetry
- `SetDebugDrawTrajectory(true|false)` - release default is **false** (was a dev artifact, fixed)
- `SetFootLockEnabled(bool)` - two-bone IK foot planting toggle (default true)

## Fallback behaviour (fixed)

If `motorica.emp` or `manny.emm` is missing/corrupt, the engine:
1. Prints a loud `[HELA ANIM] WARNING` naming which file is missing / failed,
2. Builds the procedural Ember locomotion library as a fallback (now with a build-time log line),
3. Keeps the game fully playable on procedural animation instead of failing silently.

## Honest limitations

- `.emp` packing/editing tooling is private (Ember Engine); the repo cannot regenerate the dataset.
- Skeleton is baked to the 29-joint Motorica rig; new characters need their own pack + retarget map
  (`MannyRetarget::kMap[]` in MotoricaSystem.h:1278).
- NPCs use plain looped skeletal clips, not the MM stack (no `.emp` dataset for them).
- No motion warping, no upper-body aim offset, no slope-typed foot IK blend weights.
