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

## Order

| Piece | What | Plan | State | Depends on |
|---|---|---|---|---|
| P1 | Arc overlap pre-test (bit-identical) | `PLAN-arc-overlap-early-out.md` | ready | none |
| P2a | scene_viewer `--bench-frames`, `UNBOUND_GPU_SYNC` and the `render.gpu_wait` scope | `PLAN-scene-bench-frames.md` | ready | none; disjoint from P1 |
| P2b | PA-7b: `--render dgpu\|igpu` for the playtest runway's `tools/bench/perf_gate.py` (PA-7a, `PLAN-pa7a-perf-gate.md`, owns the CPU gate), baselines `dev-igpu` and `dev-dgpu`; the `profile.sh` perf fix | `PLAN-perf-gate.md` | ready; its profile.sh step any time, the rest after PA-7a and P2a merge; first baselines by the orchestrator | PA-7a, P2a |
| P3 | Listen-host explosion look-ahead drops small non-exploding rounds from its copy (audit item 4): 4.4-4.8 ms down to 0.33-0.36 ms per tick in the firefight (probe `lookahead-filter-1`) | `PLAN-lookahead-explosive-rounds.md` | ready (Pair: low) | none |
| P4 | Re-profile the firefight bench with P1 applied; pick the next sim cut (exact time of impact for structures, audit plan A; the bend pre-test; ground crossing, item 6) | probe, then a plan | after P1 merges | P1 |
| P7 | Render scaling with structures (audit plan H). Measured (`drydock-passes-1`): the outline surfaces and the structure main draw are about half of the frame each, per pixel, over stacked rock boxes. Planner's recommended order: (a) the main structure draw reuses the outline pass's depth (equal test, no depth write), so its heavy shader runs once per pixel; (b) a smaller outline target (R32F depth with the position rebuilt from it, RG16F octahedral normal: 8 B per pixel instead of 28); (c) cull per chunk only after (a) and (b), since the top view sees everything anyway. Content route: the rock-box rule of ISSUE 26-11-22-04 | probe of (a) as a quick hack, then the plan (art-critic checks the outline look) | next render piece; waits for the developer's choice of route | P2 for before/after |
| P5 | Mesh LOD (`PLAN-mesh-lod.md` pieces 2-3): good practice per `render-bench-1` (16 heavies hold the iGPU budget); a far level would save most of the 4.8 ms that 16 heavies at 40 m cost | `PLAN-mesh-lod.md` pieces | after P7, on the developer's word | P2 |
| P6 | Client pose pipeline (audit plan D): one pose per visible suit per frame, hand-follow catch-up cap; shares one per-agent level choice with P5; `render.agents` is 1.3 ms for 16 heavies | plan | after P7 | P2 |
| P8 | Cheaper client prediction (audit plan C) | plan, developer decisions | after P4 (its base cost shrinks with every sim cut) | P4 |
| P9 | Netcode scaling and server hardening (audit plans E, F) | plans | `PLAN-stress-host-profile.md` is parked on structural assertion 15; needs the developer's word on the seam | developer |

## Decisions taken

- Developer, 12-12: the order is "profile first, then the sim plan it picks; the iGPU benchmark before render LOD work; the listen-host look-ahead and small fixes in parallel".
- Planner, 12-12 (from probe data): the arc pre-test comes before exact time of impact, because it is bit-identical and removes most of the measured cost.
- Planner, 12-12: audit item 20 (stopping the step-up bisections once the midpoint equals a bracket) is dropped. It is exact, but the 30-step loops never reach double precision and the 60-step loop stops at about step 53, so it saves almost nothing. An early stop at a tolerance would save time but moves the kernel hash; it goes with P4's choices if the re-profile shows it.
- Planner, 12-12: GPU selection through Mesa's device-select layer (`MESA_VK_DEVICE_SELECT=<vendor:device>` plus `MESA_VK_DEVICE_SELECT_FORCE_DEFAULT_DEVICE=1`); PCI ids on this machine: RX 7700 XT `1002:747e`, Radeon 610M `1002:164e`. The gate runs outside the sandbox (`/dev/dri` is hidden inside).
- Planner, 12-12: one perf gate script, `tools/bench/perf_gate.py` from PA-7a. Its probes showed bench p99 is noise at any affordable run count, so CPU and render judge means only. The render half (P2b = PA-7b) extends it with a 20 % / 200 µs threshold (3 × the largest single-run spread of `render-bench-1`).
- Planner, 12-12: the sound look-ahead's equivalence (P3) is argued from the code, because two probes could not stage more than 4 explosions in a bench run. The only paths a bullet has to an explosion are a shoot-down and a mine kill; both are accepted as unled blasts.

## For the orchestrator

- Ping the planner session `planner-12-12-perf` when:
  - P1 merges (then the planner runs P4's re-profile probe);
  - P2b merges and its first baselines are committed (then P7 gets planned from its probe);
  - any piece runs into trouble.
- After P1 merges, also run `tools/bench/scenarios/skatepark_firefight.sh` on `main` before and after, as P1's acceptance criterion says.
- After P2a merges, run its one GPU smoke command (acceptance criteria). After P2b merges, record the baselines as its Sequencing step 5 says, with nothing else building.
- P1, P2a and PA-7a touch disjoint files and can be coded in parallel. P2b extends PA-7a's `perf_gate.py`, so it starts after PA-7a and P2a have merged. P3 touches `src/unbound/session/session_sounds.{cpp,hpp}` only and runs in parallel with all of them.

## Open for the developer (morning)

- P7 route: renderer first (depth reuse, then a smaller outline target; helps every map with many structures), or `ta_drydock`'s content first (fewer rock boxes, ISSUE 26-11-22-04; helps that map only, without touching the outline look)? The planner recommends the renderer first, with a quick probe of the depth reuse before the plan.
- Render order: the planner recommends P7 (structures, `ta_drydock` misses the iGPU budget at 15-28 ms) before P5 (mesh LOD, which holds the budget at 16 heavies) and P6.
- ISSUE 26-12-11-74 (what render time 16 mesh suits must meet on the iGPU): the numbers are in hand, 10.1 ms at 1080p and 7.7 ms at 720p for 16 CORE heavies facing. The bound is the developer's call; the gate can hold it as a baseline.
- P8: how much remote motion the cheaper prediction may freeze (audit plan C decisions).
- P9: the seam for host profile scopes (`PLAN-stress-host-profile.md`, parked).
