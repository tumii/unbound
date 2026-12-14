# PLAN-RUNWAY-perf: performance headroom, the series

Status: runway (not implementable; no coder reads this as a task)
Backlog source: `docs/reports/2026-12-10-performance-audit.md` (the audit, items 1-24, plan candidates A-H); `docs/backlog/MAJOR3-render-mesh-lod.md` via `docs/plans/PLAN-mesh-lod.md` (draft); `PLAN-RUNWAY-playtest-automation.md` piece PA-7 (perf baselines).
Owner: planner + developer.

This file hands the performance work from one planner session to the next and tells the orchestrator when to ask for the next piece.
A piece becomes its own `PLAN-<slug>.md` in the template's shape; this file shrinks as pieces land.

## Goal of the series

The game runs fine today. The series buys headroom for what breaks first as players, rounds and structures grow:
- the sim tick on the server and, multiplied by prediction replay, on every client;
- the host's per-tick extras;
- client render cost per agent and per structure, on the developer's discrete GPU and on the integrated GPU, the low-end target.

Rule of the series: measure first, then cut, and re-measure after each cut. Bit-identical cuts go before cuts that move the kernel hash.

## Measured so far

- **Sim, firefight bench** (probe `projectile-profile-1`, BASE `4028e3c`, perf over `tools/bench/scenarios/skatepark_firefight.sh`):
  - `sim.projectiles` 1.54 ms of 1.66 ms `sim.step_world`;
  - inside it, `sweptStructureContacts` 89 % and `capsuleArcOverlap` → `arcSectionNearest` 78 % (`atan2` 32 %);
  - swept agent tests ≤ 0.3 %, ground crossing 11 %, line marches 0 %.

  So the audit's plan A (exact time of impact) is not the first lever; one primitive's per-sample cost is.
- **Arc pre-test** (probe `arc-early-out-1`, BASE `4028e3c`): exact pre-test, `sim.projectiles` −65 %, `sim.step_world` −64 %, 0 mismatches in 9.98 M calls.
- **`tools/profile.sh perf` fails on this machine** (`perf_event_paranoid` 2). `perf record -e cycles:u --user-callchains` works. libm has no symbols, so `atan2`/`hypot` show as addresses.
- **GPU** (probe `render-bench-1`, BASE `4028e3c`): scene_viewer bench frames with synchronous GPU frames, 1920x1080, frame mean, median of 3:

  | scene | iGPU (610M) | dGPU (7700 XT) |
  |---|---|---|
  | empty flat | 4.09 ms | 0.59 ms |
  | 16 CORE heavies facing, about 10 m | 10.09 ms | 3.86 ms |
  | same, behind the camera | 4.20 ms | 0.66 ms |
  | same, body suits | 6.68 ms | 2.18 ms |
  | same at about 40 m | 8.93 ms | 3.33 ms |
  | 16 DEEP heavies facing | 10.60 ms | 3.94 ms |
  | 16 CORE heavies, 1280x720 | 7.69 ms | 3.57 ms |
  | `ta_drydock`, third person at spawn | 15.2 ms | 1.09 ms |
  | `ta_drydock`, top view | **27.7 ms** | 1.31 ms |

  What follows from it:
  - `render.agents` (CPU posing and draw building) is about 1.3 ms for 16 heavies on either GPU.
  - Off-screen agents cost nothing (P-PERF-10's claim holds).
  - Mesh LOD is good practice only for 16 agents, because the iGPU holds 16.7 ms facing them. Still, 16 heavies at 40 m cost 4.8 ms of iGPU time over the empty scene, almost as much as at 10 m, so a far level pays once matches grow.
  - Structures on `ta_drydock` miss the iGPU budget: audit plan H is the most urgent render work.
- **CPU after P1** (probe `reprofile-1`, BASE `bb9664d`, perf `cycles:u` at 3999 Hz, firefight 12,890 sim-thread samples; sanity passed after a warm rerun).
  - Firefight sim thread, inside `simFrame`:
    - structure sweeps 49 % (`bodyContact` with arc 18 %, box 12 %);
    - projectile ground crossing 28 % (`sweepBoundaries` 16 %);
    - agent line marches 15 % (`laserRayAgent`, `clearanceAlong`, `isSolidSampleAt`);
    - agent step 6 %.
  - `sim.step_world` per scenario: firefight 0.58 ms warm (0.81 cold), baseline 0.19, laser 0.13, debris 0.05, knowledge 0.04.
  - Laser scenario: line marches are 63 % of its sim thread (0.13 ms).
  - Client overlays worker (`buildWorldOverlayParts`, its own thread): 0.52 ms per frame in the firefight, 0.37 ms in the laser scenario. Of that, `predictTrajectory` for the tracked agents' tubes is 71 %, already behind `AgentPathCache` (refresh every 5 ticks), and the beam geometry 26 %. It is off the main thread and holds no budget, so it is a note, not a piece.
- **`ta_drydock` split by pass** (probe `drydock-passes-1`, BASE `8cd8f1a`, iGPU, 1920x1080; sanity passed, r1/r2 spread ≤ 6.6 %, load average about 1.9 during the runs). Frame means with one pass skipped:

  | pass skipped | top view: frame, saving | third person: frame, saving |
  |---|---|---|
  | none | 27.28 ms | 15.66 ms |
  | structure outline surfaces (`renderOutlineSurfaces`) | 12.94 ms, −52.6 % | 9.11 ms, −41.8 % |
  | structure main draw (`StructureRenderer::render`) | 14.69 ms, −46.1 % | 9.84 ms, −37.2 % |
  | both | 5.18 ms, −81.0 % | |
  | terrain | −3.5 % | −0.5 % |
  | bloom | −4.2 % | |
  | bounds grid and entities | +0.4 % | |
  | everything | 1.07 ms | 1.09 ms |

  What follows from it:
  - The work is per pixel. The top view at 1280x720 costs 0.368 of 1080p for 0.444 of the pixels.
  - All of `ta_drydock`'s structures are one draw of 297,368 triangles, drawn without front-to-back order. Its 24,310 solids are mostly voxelized rock boxes (ISSUE 26-11-22-04), so many surfaces stack under each pixel, and both structure passes pay for every layer.
  - The outline pass writes 28 B per pixel (RGBA32F position, RGBA16F normal, depth). The structure fragment shader's `outlineMask` reads up to 18 texels of those targets per fragment, besides its lighting.
  - ISSUE 26-11-22-04's open question "GPU frame time is unmeasured (P-MAP-78)" now has numbers: 27.3 ms top view and 15.7 ms third person on the iGPU, 1.3 and 1.1 ms on the dGPU.
- **Empty flat frame by pass** (probe `base-frame-1`, `probes/base-frame-1/`, BASE 1066543, iGPU, 1920x1080, `empty` scene). Each pass was switched off by itself, 3 round-robin runs per variant, medians. Sanity: base 4094 µs against the baseline's 4054-4087 µs. The load was about 2.2-2.6.

  | Left out | frame | Saving |
  |---|---|---|
  | none | 4094 µs | |
  | bloom (`BloomRenderer::renderBloom`) | 2284 µs | 1810 µs |
  | the whole scene draw (sky, terrain, structures, entities, bounds grid) | 2388 µs | 1706 µs |
  | terrain (`m_terrain` render) | 3185 µs | 909 µs |
  | bounds grid | 3368 µs | 726 µs |
  | skybox, stars, structures, entities, entity prepare, outlines, ImGui | | under 6 µs each (noise) |
  | everything (clear, composite, submit, CPU) | 563 µs | 3531 µs |

  What follows from it:
  - The floor is 0.56 ms, so the base frame is pass work, almost all of it per pixel: 720p costs 2029 µs, 0.50 of 1080p.
  - Bloom alone is 1.8 ms. A flat terrain is 0.9 ms. The bounds grid, which on the flat map is the field's edge grid, is 0.7 ms.
  - The savings overlap, because the bounds grid and the terrain share the scene pass, so they are not additive.
  - P10's cuts in order: bloom, then the terrain's fragment cost, then the bounds grid.
- **Bloom by part** (probe `bloom-cost-1`, `probes/bloom-cost-1/`, BASE bf0460f, iGPU, the `empty` scene, `render.gpu_wait` medians of 3). Sanity: base 3926 µs; `--glow-percent 0` saves 1781 µs (`base-frame-1`: 1810).

  | Variant | Saving |
  |---|---|
  | bloom off | 1781 µs |
  | first level at quarter resolution | 690 µs |
  | one level only (the first downsample, no upsamples) | 619 µs |
  | no upsample into the first level | 272 µs |
  | 3 levels instead of 6 | 47 µs |

  The stand-ins that changed shaders were unmeasured, not zero, because the probe edited `.frag` files only. SPIR-V is the source here, and a `.frag` change takes effect only through `tools/shaders/recompile.sh` (`tools/shaders/shader.bzl`).

  What follows from it:
  - The first downsample costs about 1.1 ms whether it writes half or quarter resolution, so its cost is reading the 16.6 MB RGBA16F scene target, not the output.
  - The small levels and the pass count are cheap.
  - So the lever is the bytes of the scene target.
- **Scene format** (probe `bloom-cost-2`, `probes/bloom-cost-2/`, BASE bf0460f, iGPU, `render.gpu_wait` medians of 3). Sanity: base `empty` 3932 µs, base `core16_moving_body` 6614 µs (baseline 6613), the late round within 1 %.

  | Variant | `empty` saving | `core16_moving_body` saving |
  |---|---|---|
  | quarter-resolution chain | 696 µs | 755 µs |
  | R11G11B10 scene and levels | 668 µs | 658 µs |
  | both | 1270 µs | 1288 µs (6614 to 5326) |

  The two savings add up.
- **Format rejected** (probe `bloom-cost-3`, `probes/bloom-cost-3/`, BASE bf0460f). Both changes plus 5 levels saved 1273 µs on `empty`, 1287 µs on `core16_moving_body` and 1257 µs on `core16_moving`. But R11G11B10 failed the banding rule fixed before the run:
  - on `ubdev_rolling_hills`, the distinct blue values per sky column fell to 31 % of base (threshold 60 %), and every vertical blue step became 4 codes;
  - `arx_novena_ta`'s upper sky looked faintly banded.

  The scene target stays RGBA16F.
- **Judging scene by pass** (probe `pass-split-1`, `probes/pass-split-1/`, BASE 7634e70, after the bloom plan; iGPU; `core16_moving_body`; `render.gpu_wait` medians of 3, each pass left out alone).
  - Sanity passed: base 5820 µs against the baseline's 5861; the bloom token saved 1114 µs and `--glow-percent 0` saved 1120 µs.

  | Pass left out | Saving |
  |---|---|
  | the whole scene draw | 3642 µs |
  | entity (all suits and effects) | 1641 µs |
  | terrain (flat map) | 1156 µs |
  | bloom | 1114 µs |
  | opaque entity draws | 1048 µs |
  | bounds grid | 647 µs |
  | translucent entity draws (shields) | 438 µs |
  | local lights | 335 µs |
  | ghost shells | 93 µs |

  - Floor with everything off: 930 µs.
  - The whole frame at 1280x720: 3525 µs.
  - The structure outline, rim outlines and tubes draw nothing in this scene and cost nothing.
  - The bounds grid's screenshot is pixel-identical to base, yet the grid costs 647 µs: it draws nothing visible here.
  - Readings:
    - 720p alone does not reach 2.78 ms.
    - Removing terrain and the bounds grid entirely would leave about 4.0 ms.
    - The 2.78 ms medium target at 1080p on this iGPU needs cuts in the suits' own shading as well. The bloom plan ships the quarter-resolution chain alone (`bloom-cost-2`: 755 µs on `core16_moving_body`). A sky dither that would rescue the format is a backlog idea for the developer.
- **Moving fight** (the developer's judging scene; baselines bf0460f, 1920x1080, means over 300 synchronous frames). The CPU share is `frame` minus `render.gpu_wait`:

  | Scene | GPU | frame | `render.gpu_wait` | CPU share | `render.agents` (CPU) | Target |
  |---|---|---|---|---|---|---|
  | `core16_moving` (mesh) | iGPU | 12.46 ms | 9.91 ms | 2.55 ms | 1.96 ms | 6.94 ms |
  | `core16_moving_body` (body) | iGPU | 8.58 ms | 6.61 ms | 1.97 ms | 1.45 ms | 2.78 ms |
  | `core16_body` (static) | iGPU | 6.73 ms | 5.44 ms | 1.30 ms | 0.92 ms | |
  | `core16_moving` (mesh) | dGPU | 4.65 ms | 2.10 ms | 2.55 ms | 1.90 ms | |
  | `core16_moving_body` (body) | dGPU | 3.08 ms | 1.10 ms | 1.97 ms | 1.39 ms | |

  What follows from it:
  - Motion and effects add about 1.2 ms of GPU time and 0.7 ms of CPU time over the static body scene.
  - The CPU share (2.0-2.6 ms) is the same on both GPUs, and three quarters of it is `render.agents`: posing and building the 16 suits (P6, audit plan D).
  - A bench frame waits for its GPU work (`UNBOUND_GPU_SYNC`), so its time is CPU plus GPU. The game does not wait, so its frame costs about the larger of the two. Under that reading, the iGPU numbers are about 9.9 ms (mesh) and 6.6 ms (body). Both are still well over target, but the gap belongs to the GPU, with the CPU share second. The developer chose the GPU-alone reading (see "Developer decisions, 12-13").

- **`render.agents` by callee** (probe `agent-pose-profile-1`, `probes/agent-pose-profile-1/`, BASE e7e05a3; perf `cycles:u` over a `--config=profile` scene_viewer on the 7700 XT; sanity passed).
  - Per-frame cost in `core16_moving_body`, where `render.agents` is 1285 µs and `render.body_motion` only 112 µs:

    | Callee | Cost | What it spends it on |
    |---|---|---|
    | `addCarrierArms` | about 630 µs | tube arms 52 %; re-solved `torsoSkeletonPose` 24 % and `humanArmPoses` 22 %; `weaponBoxPoses` and `largeGripperPose` 21 % each; sidearm harness 14 % |
    | `addThrusters` (perf shows it under `dashFlashActive`) | about 330 µs | 94 % `drawnThrusterPodPoses`, mostly `thrusterSlideMm` under `thrusterFiring` |
    | `addWeaponBoxes` | about 170 µs | `weaponBoxPoses` 81 % |
    | `addSuitBody` | about 110 µs | |

  - Pose solves are 64 % of the agent loop (mesh scene: 48 %), draw building 29 %, allocation under 1 %.
  - So the hand follower's catch-up (the audit's lead) is not the cost.
- **Thruster slide cache** (probe `agent-pose-profile-2`, BASE e7e05a3).
  - Bit-identical over 900k random poses.
  - `render.agents` 1308 → 1132 µs (`core16_moving_body`) and 1817 → 1628 µs (`core16_moving`), 7700 XT, medians of 3.

## Order

| Piece | What | Plan | State | Depends on |
|---|---|---|---|---|
| P2c | Moving render bench: scene_viewer `--bench-from <ms>` times one frame per simulated tick; the render gate gains `core16_moving` (mesh, the 6.94 ms target) and `core16_moving_body` (body, the 2.78 ms target), the developer's judging scene | (merged, 1066543; 11-scene baselines bf0460f) | done; numbers under "Measured so far", "Moving fight". The scene comes from probes `moving-scene-1..5` (BASE 1913ceb), V16. The merged disc stagger is 180 ms instead of the probed 175 ms, because 175 broke the 10 ms action grid, so the merged scene itself was not re-probed (a guard test is a follow-up) | P2b |
| P10 | Base frame on the iGPU: the empty flat map costs 4.09 ms against the 2.78 ms medium target. Measured (`base-frame-1`): bloom 1.81 ms, terrain 0.91 ms, bounds grid 0.73 ms, floor 0.56 ms | plan(s) per pass, bloom first; Pair: high (developer), the art critic checks the glow look | bloom merged (d72fd65: quarter-resolution chain, 5 levels; R11G11B10 rejected for sky banding). Re-recorded dev-igpu `render.gpu_wait`: `empty` 3235 µs, `core16_moving_body` 5861 µs. Branch frame means: `core16_moving` 11.45 ms, `core16_moving_body` 7.91 ms. Planner miss: Design 4 left out `bloom_downsample.frag`'s 2:1 comment, which cost one comment-only round. Bounds grid: `PLAN-bounds-grid-reach.md` (ready). Terrain: see "Open for the developer" | none |
| P1 | Arc overlap pre-test | (merged, e0946d7) | done: firefight `sim.projectiles` 1555 → 492 µs, `sim.step_world` −68 %. One behaviour change: a capsule on a pipe's axis line short of the band, a false hit through `arcSectionNearest`'s fallback, is now a miss (probably ISSUE 26-12-11-63). Follow-up ISSUE 26-12-13-01: the arc overlap's hit and penetration rule is missing from its Doxygen | none |
| P2a | scene_viewer `--bench-frames`, `UNBOUND_GPU_SYNC` and the `render.gpu_wait` scope | (merged, faa232d) | done; follow-ups ISSUE 26-12-13-02 (third-person bench view at yaw 0) and 26-12-13-03 (an empty free-camera bench exits 0; P2b's gate refuses such runs) | none |
| P2b | PA-7b: `--render dgpu\|igpu` for `tools/bench/perf_gate.py`, baselines `dev-igpu` and `dev-dgpu`; the `profile.sh` perf fix | (merged, 36fb7f1; baselines 7fe9cc8) | done: `check dev --render igpu` passes on 9 scenes; P-PERF-09..11 retired, P-PERF-12 cut to its visual criteria; `docs/ORCHESTRATION.md` has the GPU run rule | PA-7a, P2a |
| P3 | Listen-host explosion look-ahead drops small non-exploding rounds from its copy (audit item 4): 4.4-4.8 ms down to 0.33-0.36 ms per tick in the firefight (probe `lookahead-filter-1`) | (merged, 497e35d) | done; the gain was measured before P1 (the look-ahead steps the same world, so it shrank with P1 too) | none |
| P4 | Re-profile the firefight bench with P1 applied; pick the next sim cut (exact time of impact for structures, audit plan A; the bend pre-test; ground crossing, item 6) | probe `reprofile-1` (BASE `bb9664d`), see "Measured so far". Verdict: the sim is no longer a bottleneck. Firefight `sim.step_world` is about 0.58 ms (warm), 6 % of the 10 ms tick. By the probe's fixed rule the next sim target is structure sweeps (40-49 % of the sim thread, about 0.27 ms per tick), then ground crossing (26-28 %). Exact time of impact (audit plan A) moves the kernel hash, so it is not planned without the developer's word | measured; parked pending the developer | P1 |
| P7 | Render scaling with structures (audit plan H). Measured (`drydock-passes-1`): the outline surfaces and the structure main draw are about half of the frame each, per pixel, over stacked rock boxes. Planner's recommended order: (a) the main structure draw reuses the outline pass's depth (equal test, no depth write), so its heavy shader runs once per pixel; (b) a smaller outline target (R32F depth with the position rebuilt from it, RG16F octahedral normal: 8 B per pixel instead of 28); (c) cull per chunk only after (a) and (b), since the top view sees everything anyway. Content route: the rock-box rule of ISSUE 26-11-22-04 | probe of (a) as a quick hack, then the plan (art-critic checks the outline look) | waits for `ta_drydock`'s content fix (maps lane), then re-measure; planned only if a map still misses the targets | P2 for before/after |
| P5 | Mesh LOD (`PLAN-mesh-lod.md` pieces 2-3): good practice per `render-bench-1` (16 heavies hold the iGPU budget); a far level would save most of the 4.8 ms that 16 heavies at 40 m cost | `PLAN-mesh-lod.md` pieces | not required under the revised targets (the 7700 holds high detail at 2.03 ms of GPU time); good practice, parked | P2c |
| P6a | `thrusterFiring` computes each orb's slid centre once per direction (exact; −176 µs of `render.agents` in `core16_moving_body`) | `PLAN-thruster-firing-slides.md` | ready, Pair low | none |
| P6b | `SuitPoseFrame`: torso, arms and weapon boxes solved once per drawn suit, used by `addSuitBody`, `addWeaponBoxes` and `addCarrierArms` (side-arm harness, melee rail, large gripper). Counts from `agent-pose-profile-3`: 25 torso, 7 arm and 2 weapon-box solves per suit and frame. Expected about −260 µs of `render.agents`, bit-identical. The hand-follow cap is dropped: the follower already bounds its sub-steps, and `render.body_motion` is 112 µs | `PLAN-suit-pose-frame.md` | ready, Pair normal; parallel with P6a | none |
| P6c | The re-solves inside `weaponBoxPoses` (`idleWeaponPose` 129 µs, `meleeSlotBox` 100 µs, `tubeSwitchPoses`); needs overloads in `weapon_motion.hpp` (148 dependents) and `tube_switch.hpp` (207) as a step of their own | plan after P6b; re-measure | next | P6b |
| P6d | `addTubeArms` draw building (22 µs per suit, posing under 4) | plan after re-measure | later | P6b |
| P8 | Cheaper client prediction (audit plan C) | plan, developer decisions | parked by the developer: profile a joined client first | P4 |
| P9 | Netcode scaling and server hardening (audit plans E, F) | plans | decided: narrow assertion 15 for server packages on the condition that production has no overhead (see decisions); `PLAN-stress-host-profile.md` to be revised | none |

## Decisions taken

- Developer, 12-12: the order is "profile first, then the sim plan it picks; the iGPU benchmark before render LOD work; the listen-host look-ahead and small fixes in parallel".
- Planner, 12-12 (from probe data): the arc pre-test comes before exact time of impact, because it is bit-identical and removes most of the measured cost.
- Planner, 12-12: audit item 20 (stopping the step-up bisections once the midpoint equals a bracket) is dropped. It is exact, but the 30-step loops never reach double precision and the 60-step loop stops at about step 53, so it saves almost nothing. An early stop at a tolerance would save time but moves the kernel hash; it goes with P4's choices if the re-profile shows it.
- Planner, 12-12: GPU selection through Mesa's device-select layer (`MESA_VK_DEVICE_SELECT=<vendor:device>` plus `MESA_VK_DEVICE_SELECT_FORCE_DEFAULT_DEVICE=1`); PCI ids on this machine: RX 7700 XT `1002:747e`, Radeon 610M `1002:164e`. The gate runs outside the sandbox (`/dev/dri` is hidden inside).
- Planner, 12-12: one perf gate script, `tools/bench/perf_gate.py` from PA-7a. Its probes showed bench p99 is noise at any affordable run count, so CPU and render judge means only. The render half (P2b = PA-7b) extends it with a 20 % / 200 µs threshold (3 × the largest single-run spread of `render-bench-1`).
- Planner, 12-12: the sound look-ahead's equivalence (P3) is argued from the code, because two probes could not stage more than 4 explosions in a bench run. The only paths a bullet has to an explosion are a shoot-down and a mine kill; both are accepted as unled blasts.

## For the orchestrator

- Lane state: P1, P2a, P2b and P3 merged; render baselines committed. P2c merged (1066543), and the 11-scene baselines are committed (bf0460f). P4 measured and parked. P10 is measured (`base-frame-1`, `bloom-cost-1`, `bloom-cost-2`); its first plan (bloom) merged as d72fd65. On the judging scene, `core16_moving_body`, GPU time is 5.86 ms against 2.78 ms. The per-pass split of that scene is measured (`pass-split-1`). The developer then revised the targets (see "Developer decisions, 12-13"), and the suits meet all three on the flat map. The planner's proposed order (awaits the developer, see "Open for the developer") replaces the terrain-first rule.
- Ping the planner session `planner-12-12-perf` when:
  - P1 merges (then the planner runs P4's re-profile probe);
  - a plan of this lane merges (then the next piece gets planned);
  - any piece runs into trouble.
- After P1 merges, also run `tools/bench/scenarios/skatepark_firefight.sh` on `main` before and after, as P1's acceptance criterion says.
- After P2a merges, run its one GPU smoke command (acceptance criteria). After P2b merges, record the baselines as its Sequencing step 6 says, with nothing else building.
- P1, P2a and PA-7a touch disjoint files and can be coded in parallel. P2b extends PA-7a's `perf_gate.py`, so it starts after PA-7a and P2a have merged. P3 touches `src/unbound/session/session_sounds.{cpp,hpp}` only and runs in parallel with all of them.

## Developer decisions, 12-13

- **Frame targets, revised** (developer, 12-13, late: "we were too ambitious"; they replace the first pair below and settle ISSUE 26-12-11-74), all at 1920x1080:
  - iGPU (Radeon 610M), medium detail (`DetailLevel::k_medium`: body suits, glow and local lights on): 144 fps, 6.94 ms;
  - RX 7700 XT, medium detail: 360 fps, 2.78 ms;
  - RX 7700 XT, high detail (mesh suits): 144 fps, 6.94 ms;
  - iGPU high detail: no target.
  - Judged as before: the moving scene's `render.gpu_wait` mean under the target, and its CPU share (`frame_us` minus `render.gpu_wait`) under the same budget separately.
  - Against the baselines of 7634e70 (means, p99 in brackets):

    | Target | Scene | GPU | `render.gpu_wait` | CPU share | Budget |
    |---|---|---|---|---|---|
    | iGPU medium | `core16_moving_body` | iGPU | 5.86 ms (6.56) | 1.95 ms | 6.94 ms |
    | 7700 medium | `core16_moving_body` | dGPU | 1.04 ms (1.07) | 1.91 ms | 2.78 ms |
    | 7700 high | `core16_moving` | dGPU | 2.03 ms (2.07) | 2.51 ms | 6.94 ms |

  - So the suits meet all three on the flat map. What remains:
    - the iGPU's GPU margin is 1.08 ms on the mean and 0.39 ms on p99;
    - on the 7700 at medium, the CPU share is the binding side, 0.87 ms under budget (`render.agents` is most of it, P6);
    - maps: `ta_drydock` costs 13.9 ms (`drydock_third`) and 25.8 ms (`drydock_top`) of iGPU time, so the maps lane's content fix and P7 decide the iGPU target, not the suits.
- **First frame targets** (replaced by the revised ones above), on the iGPU at 1920x1080:
  - medium detail holds 360 fps, 2.78 ms per frame;
  - high detail (mesh suits) holds 144 fps, 6.94 ms.
  - 1280x720 has no target of its own; it only has to be faster.
  - The judging scene is 16 heavies about 10 m away on the flat map, but moving: suits run, ski and fire, and bullets, explosions and shields are in play. The static bench scenes do not meet that, so P2c (below) comes first.
  - Against today's static numbers: high detail 10.09 ms (3.2 ms over); medium (body) 6.68 ms (3.9 ms over); the empty flat frame alone 4.09 ms, already over the medium target.
  - Against the moving fight (P2c, bf0460f): high detail 12.46 ms (5.5 ms over), medium 8.58 ms (5.8 ms over), both as bench frames (CPU plus GPU).
- **What judges the targets** (developer, 12-13): the GPU alone. A target is met when the moving scene's `render.gpu_wait` mean on the iGPU is under it:
  - `core16_moving` under 6.94 ms;
  - `core16_moving_body` under 2.78 ms.

  The CPU share (`frame_us` minus `render.gpu_wait`) is held under the same budget separately. Today the GPU is at 9.91 ms (mesh) and 6.61 ms (body), and the CPU share is 2.55 and 1.97 ms.
- **Pair for the P10 render plans** (developer, 12-13): `high` (coder_high at medium effort, reviewer_high at high), not `art-ultra`. The art critic still judges the look where a plan changes it.
  - Consequences:
    - mesh LOD (P5) is required, no longer good practice;
    - the base frame (sky, terrain, bloom; P10) is a new piece.
- **`ta_drydock`:** its rock boxes ("boxes as hills") will be fixed as content, by the maps lane or the developer's backlog, not in this series. P7's renderer work is re-measured after that fix lands.
- **Order:** the developer accepts the planner's order. What matters is that every piece lands. Order: P2c, P10, then the `ta_drydock` content fix (maps lane), P7 if still needed, P5, P6.
- **Sim cuts (P4 follow-ups):** none planned; parked. Candidates:
  - exact time of impact for structure sweeps (about 0.27 ms per firefight tick, moves the kernel hash);
  - the projectile ground crossing;
  - the agent line marches.
- **P8:** parked. First profile a joined client in a firefight; plan only if its snapshot replay misses the frame budget.
- **P9:** narrow structural assertion 15 so that `//src/unbound/server/...` may link `//unbound/profile`, on one condition: production has no overhead from it.
  - There is no separate production build config; shipped binaries are the `-O2` build.
  - Today an idle `profile::Scope` costs an out-of-line call, a thread-local read and a null check on open and on close.
  - So the revised `PLAN-stress-host-profile.md` must either compile the server's scopes out of shipped builds (a Bazel build setting), or show by a probe that a server tick with them is not measurably slower than without. The planner prefers the probe first, then the build setting only if the probe shows a cost.

## Open for the developer

- **Order under the revised targets** (planner's proposal):
  1. the `ta_drydock` content fix (maps lane, runs in parallel), then P7 only if a map still misses 6.94 ms of iGPU time;
  2. P10's bounds grid (647 µs of iGPU time that draws nothing visible in the judging scene), for p99 margin on the iGPU: planned as `PLAN-bounds-grid-reach.md` (ready, Pair low; an exact skip when no wall lies within the fade's reach of the focus);
  3. P6 (pose pipeline), for CPU margin on the 7700 at medium;
  4. P10's terrain cut, P5 (mesh LOD) and the 1080p medium cuts in suit shading: parked, not needed for any target.

- **Follow-up for the backlog.** Add a test that steps the moving scene's arguments and asserts that its 16 heavies stay alive and in view, with rounds and explosions present. Without it, a physics change can thin the judging scene silently. The merged 180 ms disc stagger was not re-probed.
