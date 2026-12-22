# PLAN-RUNWAY-perf: performance headroom, the series

Status: runway (not implementable; no coder reads this as a task)
Backlog source: `docs/reports/2026-12-10-performance-audit.md` (the audit, items 1-24, plan candidates A-H); `docs/plans/PLAN-mesh-lod.md` (draft); `PLAN-RUNWAY-playtest-automation.md` piece PA-7 (perf baselines).
Owner: planner + developer.

A piece becomes its own `PLAN-<slug>.md` in the template's shape.

The exact sweep for structure, round and rope collisions, the tight grid boxes and the lean `stepWorld` are planned in `docs/plans/PLAN-RUNWAY-physics-exact.md` on `feature/physics-exact` (`git show feature/physics-exact:docs/plans/PLAN-RUNWAY-physics-exact.md`), not here.

## Goal of the series

Headroom for what breaks first as players, rounds and structures grow: the sim tick (server, and client prediction replay), the host's per-tick extras, and client render cost per agent and per structure on the discrete GPU and on the integrated GPU, the low-end target.
Rule: measure first, then cut, and re-measure after each cut. Bit-identical cuts go before cuts that move the kernel hash.

## Landed

The arc overlap pre-test (P1), scene_viewer `--bench-frames` with `UNBOUND_GPU_SYNC` and `render.gpu_wait` (P2a), the render half of `tools/bench/perf_gate.py` with baselines `dev-igpu` and `dev-dgpu` (P2b), the moving judging scenes `core16_moving` and `core16_moving_body` (P2c), the listen-host look-ahead filter (P3), the quarter-resolution bloom chain (P10 bloom), the bounds-grid reach skip (P10 bounds grid), the thruster slide cache (P6a) and `SuitPoseFrame` (P6b). Current state in `docs/status/` and the bench docs; the GPU run rule is in `docs/ORCHESTRATION.md`.

## Targets (developer; settle ISSUE 26-12-11-74)

All at 1920x1080, judged by the moving scene's `render.gpu_wait` mean; the CPU share (`frame_us` minus `render.gpu_wait`) is held under the same budget separately.
- iGPU (Radeon 610M), medium detail (`DetailLevel::k_medium`): 6.94 ms (`core16_moving_body`).
- RX 7700 XT, medium: 2.78 ms (`core16_moving_body`).
- RX 7700 XT, high (mesh suits): 6.94 ms (`core16_moving`).
- iGPU high detail: no target. 1280x720 has no target of its own.

Against the baselines of 7634e70 (before P6a/P6b): iGPU medium 5.86 ms GPU (p99 6.56), CPU share 1.95 ms; 7700 medium 1.04 ms GPU, CPU share 1.91 ms (the binding side, mostly `render.agents`); 7700 high 2.03 ms GPU, CPU share 2.51 ms. The suits meet all three on the flat map; maps decide the iGPU target: `ta_drydock` costs 13.9 ms (`drydock_third`) and 25.8 ms (`drydock_top`) of iGPU time.

## Measured facts for open pieces

- **Sim after P1** (probe `reprofile-1`, BASE `bb9664d`): firefight `sim.step_world` about 0.58 ms warm (6 % of the 10 ms tick). Sim thread: structure sweeps 49 % (`bodyContact` arc 18 %, box 12 %), projectile ground crossing 28 % (`sweepBoundaries` 16 %), agent line marches 15 %, agent step 6 %. Laser scenario: line marches 63 % of 0.13 ms. The client overlays worker (0.52 ms per frame, off the main thread) is a note, not a piece.
- **`ta_drydock` by pass** (probe `drydock-passes-1`, BASE `8cd8f1a`, iGPU): skipping the structure outline surfaces saves 52.6 % (top) / 41.8 % (third person), the structure main draw 46.1 % / 37.2 %, both 81 %. The work is per pixel over stacked rock boxes (ISSUE 26-11-22-04): one draw of 297,368 triangles, 24,310 solids, no front-to-back order. The outline pass writes 28 B per pixel (RGBA32F position, RGBA16F normal, depth); `outlineMask` reads up to 18 texels per fragment.
- **Judging scene by pass** (probe `pass-split-1`, BASE 7634e70, iGPU, `core16_moving_body`): entities 1641 µs (opaque 1048, shields 438), terrain (flat) 1156 µs, local lights 335 µs, ghost shells 93 µs; floor 930 µs. Removing terrain and bounds grid entirely leaves about 4.0 ms; 720p alone is 3525 µs.
- **Empty flat frame** (probe `base-frame-1`, BASE 1066543, iGPU): flat terrain 0.91 ms of 4.09 ms; floor 0.56 ms; per-pixel work.
- **Scene target format:** stays RGBA16F. R11G11B10 saved about 0.66 ms but failed the banding rule (probe `bloom-cost-3`: distinct blue values per sky column 31 % of base on `ubdev_rolling_hills`, threshold 60 %). A sky dither that would rescue it is a backlog idea for the developer. `.frag` changes take effect only through `tools/shaders/recompile.sh`.
- **Mesh LOD** (probe `render-bench-1`, BASE `4028e3c`): 16 heavies at 40 m cost 4.8 ms of iGPU time over the empty scene, almost as much as at 10 m; off-screen agents cost nothing.
- **`render.agents` callees** (probe `agent-pose-profile-1`, BASE e7e05a3, before P6a/P6b): in `weaponBoxPoses`, `idleWeaponPose` 129 µs and `meleeSlotBox` 100 µs, plus `tubeSwitchPoses`; `addTubeArms` draw building 22 µs per suit (posing under 4).
- `tools/profile.sh perf` needs `perf_event_paranoid` below 2; `perf record -e cycles:u --user-callchains` works. libm has no symbols.

## Pieces left

| Piece | What | State |
|---|---|---|
| P6c | The re-solves inside `weaponBoxPoses` (`idleWeaponPose`, `meleeSlotBox`, `tubeSwitchPoses`); needs overloads in `weapon_motion.hpp` (148 dependents) and `tube_switch.hpp` (207) as a step of their own. ISSUE 26-09-27-00 (b) | next: re-measure after P6b, then plan |
| P6d | `addTubeArms` draw building | later, after a re-measure |
| P7 | Render scaling with structures (audit plan H). Recommended order: (a) the main structure draw reuses the outline pass's depth (equal test, no write); (b) a smaller outline target (R32F depth with rebuilt position, RG16F octahedral normal: 8 B per pixel); (c) cull per chunk only after (a) and (b). Probe (a) as a quick hack first; the art critic checks the outline look | waits for `ta_drydock`'s content fix (maps lane, ISSUE 26-11-22-04), then re-measure; planned only if a map still misses 6.94 ms of iGPU time |
| P10 terrain | The flat terrain's fragment cost | parked, not needed for any target |
| P5 | Mesh LOD (`PLAN-mesh-lod.md` pieces 2-3) | parked, not needed for any target |
| P4 | The projectile ground crossing, the agent line marches | parked; not planned without the developer's word |
| P8 | Cheaper client prediction (audit plan C) | parked: first profile a joined client in a firefight; plan only if its snapshot replay misses the frame budget |
| P9 | Netcode scaling and server hardening (audit plans E, F); `PLAN-stress-host-profile.md` (draft, parked) to be revised | see decision below |

## Decisions that still bind

- Order (developer accepts the planner's): the `ta_drydock` content fix, P7 if still needed, P6; the rest parked. Every piece that is planned lands.
- Pair for the render plans: `high`; the art critic judges the look where a plan changes it.
- `ta_drydock`'s rock boxes are fixed as content (maps lane or the developer's backlog), not in this series.
- P9: assertion 15 may be narrowed so `//src/unbound/server/...` links `//unbound/profile`, only if production has no overhead. Shipped binaries are the `-O2` build; an idle `profile::Scope` costs an out-of-line call, a thread-local read and a null check per open and close. The revised plan probes first that a server tick with the scopes is not measurably slower, and adds a build setting compiling them out only if it is.
- GPU selection through Mesa's device-select layer (`MESA_VK_DEVICE_SELECT=<vendor:device>` plus `MESA_VK_DEVICE_SELECT_FORCE_DEFAULT_DEVICE=1`); RX 7700 XT `1002:747e`, Radeon 610M `1002:164e`. GPU runs go outside the sandbox (`/dev/dri` is hidden inside).
- `perf_gate.py` judges means only (bench p99 is noise at any affordable run count); render threshold 20 % / 200 µs.
- Audit item 20 (step-up bisection early stop) is dropped: exact variants save almost nothing; a tolerance stop moves the kernel hash.

## Open issues

26-12-11-63 (pipe-axis hover; P1 turned a false hit on a pipe's axis line into a miss), 26-12-13-01 (arc overlap contract missing from its Doxygen), 26-12-13-02 (third-person bench view at yaw 0), 26-12-13-03 (an empty free-camera bench exits 0), 26-11-22-04 (`ta_drydock` box count), 26-09-27-00 (pose and beam recompute cost), 26-12-11-74 (settled by the targets above).

## Open for the developer

- Follow-up for the backlog: a test that steps the moving scene's arguments and asserts its 16 heavies stay alive and in view with rounds and explosions present; without it a physics change can thin the judging scene silently. The merged 180 ms disc stagger was not re-probed.

## For the orchestrator

Run nothing from this file as a task. Wake the planner when a plan of this lane merges, when the `ta_drydock` content fix lands (P7 re-measure), or when a piece runs into trouble.
