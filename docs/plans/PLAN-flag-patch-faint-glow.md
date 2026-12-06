# PLAN-flag-patch-faint-glow: a carried flag keeps its colour up close

Status: replan (back to the planner: the art critic measured the implemented design against its own acceptance and it cannot pass; branch worktree-agent-a38c771a40196dcab holds the k_faint change, not merged)
Pair: art-ultra
Backlog source: docs/reports/2026-12-06-debt-critic.md cluster A2 (second of two plans; the first is `PLAN-clean-capture-frames.md`). Developer decision (this session): the patch glows at `GlowLevel::k_faint`.
Concept sources: none; `docs/background/suit.md` asks for emissive only as a small glow.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

In the advent video 2 captures a flag carrier seen close up shows a pure white rectangle of about 390x390 px at 1080p with a yellow fringe (ISSUE 26-12-06-04).
The rectangle is the flag's 1 m patch, drawn with the `k_bright` glow (emissive peak 2.0) in the team's effect colour: Deep's yellow clips to white in every channel and blooms.
After this plan the patch glows at `k_faint` and keeps its team hue at every camera distance.

## Scope

- In: the patch's glow level in the 3D flag draw; the matching sentence of the flag draw's comment.
- Out: the flag meshes (`flag_mesh.cpp`, `buildDeepFlag` is not the cause), the marks' glow (`flagMarkGlow`), the CAPTURE marker, the name plate over the flag (`PLAN-clean-capture-frames.md` gives captures a clean picture).

## Current state

- `src/unbound/render/renderer3d_impl.cpp:~1845-1890` (the flags loop of the world draw): the faction mesh via `addRigidMesh(..., flagMarkGlow(faction), ...)`, then the patch: `addOrientedBox(patch_center, {k_flag_patch_half_thickness_mm, k_flag_patch_mm / 2, k_flag_patch_mm / 2}, ..., opaqueSdlColor(team.effect), render::glowForAlpha(render::GlowLevel::k_bright, 1.0F))`. The comment above says "The patch glows (k_bright) in its team's effect colour in every phase."
- `k_flag_patch_mm = 1000 mm` (`unbound/game/flag.hpp:52`).
- `render/glow_tuning.hpp`: `k_bloom_threshold = 1.0`, `k_glow_peak_faint = 1.25` ("a small halo"), `k_bright` one full unit over the threshold.
- Evidence: `generated/advent/02/cap_katabatic_ta/frame_000084.png` shows a white square split by the pole, with a yellow fringe, under the "CAPTURE" tag, while the feed reads "bot_light grabbed [DEEP FLAG]". `flag_mesh.cpp` carries `// ISSUE 26-12-06-04 ... (locus unconfirmed)` above `buildDeepFlag`.

## Design

- One change: `GlowLevel::k_bright` -> `GlowLevel::k_faint` for the patch; the comment reads "The patch glows faintly (k_faint) in its team's effect colour in every phase."
- Move the issue link: remove it from `flag_mesh.cpp` (wrong locus).
- No API change, no new constant.

### Public API sketch

None (one argument inside `renderer3d_impl.cpp`).

### Blast radius

`renderer3d_impl.cpp` (source of `//src/unbound/render:backend_3d`) and `flag_mesh.cpp`: no header. 2 files, module render, about 20 coder turns including shots.

### Derived data

None.

## Acceptance criteria

- The patch is drawn with `GlowLevel::k_faint` (diff).
- Model shots (`--model-shot`, each faction's team, flag in hand, camera 2 m and 6 m, 1920x1080 and 1280x720): the patch's centre pixel is not white (its largest and smallest channel differ by at least a quarter of the largest), and its hue is the team effect colour's; the coder names the shot files in the commit message.
- The same Deep flag at 30 m still reads as a lit patch (art critic).
- `flag_mesh.cpp` has no ISSUE 26-12-06-04 link; the issue file is deleted.

## Test contract

No unit-testable change (a draw argument). The tester adds nothing; the art critic judges the shots.

## Playtest steps

`P-REN-145`: `./play --replay generated/advent/02/katabatic_ta.ubreplay`, third person on the carrier after the grab. Correct: a yellow patch with a faint halo, the pole visible through its middle. Wrong: white. Over-corrected: a flat, unlit-looking square at distance.

## Sequencing

1. Glow level and comment; remove the misplaced link; delete the issue file.

Shares `renderer3d_impl.cpp` with `PLAN-clean-capture-frames.md` and `PLAN-smooth-slow-motion-rounds.md` (other functions).

## Open questions

- Replan finding (art critic, scene-viewer shots `generated/sv/flag-patch/r2_*`, scripts beside them): at `k_faint` the Deep patch reads (255,255,219) at 2 m, (255,255,203-209) at 6 m, (255,255,177) at 30 m: spread 0.13-0.20 up close (acceptance 0.25) and hue 60 deg at every distance, against the team effect `#F2C14E` (42 deg; the T-bar marks in the same frames read (255,208,103)). Cause: the shader adds emissive hue x peak on top of the lit colour, and every `GlowLevel` peak is above the bloom threshold, so a colour with a strong second channel clips red and green to 1 before bloom; the patch then blooms onto itself (blue +25..40 levels up close). No GlowLevel passes on this colour; the precedents that keep their hue stay below the threshold (the flag marks, tentacle stripes, buckler rim) or draw a dark shade under `k_faint` (eye orbs). Core teal is predicted to clip to pure cyan (not shot: `--flags` seeds team-2 flags only); player colour overrides with a strong second channel clip the same way. The halo is stronger than "faint" (grass 8 px out rises from (79,100,48) to (148,155,70) at 2 m). A bright-map shot (katabatic_t2) is missing; the critic's next batch is in its report summary in the run log.

## Ready checklist (planner)

- [x] No API; numbers from `glow_tuning.hpp`.
- [x] Locus cited from code and a captured frame.
- [x] P-REN-145 free; issue exists.
- [x] Fits the size limit; simulation untouched; open questions empty.
