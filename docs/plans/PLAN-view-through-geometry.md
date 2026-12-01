# PLAN-view-through-geometry: near geometry cut off on NVIDIA, and walls that still show through

Status: draft
Pair: not decided
Backlog source: docs/backlog/playtest-findings-11-11.md ("clipping with near terrain and looking through walls, see screenshots/11-11/ (nvidia, windows); looking through walls is the same on amd/linux; the artifacts in the vulcano are confirmed fixed, however"). It continues docs/backlog/MAJOR5-invstigate-render-artifacts.md.
Concept sources: none.
Owner of the plan: planner + developer.

A draft for the next planner session; nothing here is for a coder. The measured half of the finding is planned in `PLAN-first-person-eye-clear` (ready): the first-person eye can sit inside the map volume where a roof comes down or a layer forms a steep face. What is left needs the developer or the NVIDIA machine.

## Status 2026-11-14

- B's A/B on the NVIDIA machine is on hold until the Windows tester is available again.
- The 11-13 findings add `screenshots/screenshot_20261113_230200.png`: a structure (flag stand) seen in first person at a distance shows a broken ring where it meets the ground, "more on nvidia, but also on amd". That is far geometry, not the near-plane cutoff, so B is not NVIDIA-only. The precision branch (the 30 000 : 1 ratio, reversed Z) moves up next to the depth-clip toggle in the A/B.
- The precision branch is planned in `PLAN-depth-precision` (ready: reversed Z, compare GREATER, clear 0). B's A/B then only weighs depth clip vs clamp and the near plane.
- Third-person view through walls (`screenshot_20261113_230113.png`, rabbit_hole, AMD and NVIDIA) is a camera placement matter, not depth: planned in `PLAN-third-person-camera-boom` (ready). Part A below concerns first person only.

## Status 2026-11-28

- The 11-25 findings (`docs/backlog/playtest-findings-11-25.md`) report "camera clipping not resolved on nvidia (screenshots incoming)". That is B, still open after the reversed-Z and eye-clear plans landed. No 11-25 NVIDIA screenshot has been named yet; B waits for them.

## What is left

A. **Walls that still show through after `PLAN-first-person-eye-clear`.** The playtest shots `screenshots/11-11/screenshot_20261111_230253.png` and `_230358.png` (medium suit, speed 0, 50 : 50 in warmup, so the `ftdm` preset or a map voted from it) were not located. If P-REN-74 (c) says that wall still shows through, this part needs the map and the spot.

B. **Near geometry cut off, NVIDIA on Windows only.** Depending on the view angle a slab close to the camera is drawn cut off, in first and third person, mostly looking down on a slight slope on top of a map; on `skatepark` the pipes flicker into view while skiing down them. Not reproduced on AMD/Linux.

## Measured and read (code at `a52f466`)

Probes `generated/probe/playtest-1111-1/` (`== A1 eye ==`, `== A2 press ==`) and `generated/probe/eye-solid-1/`, both with passed sanity lines; their tables are in `PLAN-first-person-eye-clear`. In short:

- The eye never leaves the hit capsule (least margin 14.8 mm, light suit), and a box structure holds the capsule at exactly its radius: the eye was never inside a structure in the sweep (4 maps, 3 suits, about 10 400 walks).
- The eye was inside the map volume only on `rabbit_hole`, at roofs coming down and steep layer faces; the body's axis at eye height was always free.
- A near rectangle at the current near plane (100 mm) would leave the capsule by up to 142 mm (light, horizontal FOV 120 at 16:9), 45 mm (medium) and 14 mm (heavy); at FOV 90 only the light's does (80 mm).

Code facts for B:

- No pipeline sets `SDL_GPURasterizerState::enable_depth_clip`; every pipeline description is zero-initialised (e.g. `render/terrain_renderer.cpp` about line 211). In the vendored SDL 3.4.14 that is depth clamp (`SDL_gpu_vulkan.c:6482`, `depthClampEnable = !enable_depth_clip`; the device requests the `depthClamp` feature by default, line 12700). The renderer creates its device for SPIR-V only (`render/gpu_context.cpp:21`), so Windows runs Vulkan too. With depth clamp nothing is clipped at the near plane and every fragment nearer than it gets depth 0, so among such fragments the first one drawn wins.
- Near plane 100 mm, far plane 3 km for every gameplay camera (`render/view_tuning.hpp:32`, `render/view_cameras.cpp`); `D32_FLOAT`, compare LESS, clear 1.0 (`render/gpu_context.hpp:27`, `gpu_context.cpp:232`).
- Terrain layers above 0 draw with a constant depth bias (`render/terrain_renderer.hpp:73`: -4 for ground layers, +4 with the upper side culled for ceilings); region walls and structure walls cull their back side; structure fills cull nothing.
- CPU culling (`render/view_cull.hpp`) touches entity meshes and agents only, never terrain or structures. No shader discards near fragments.

## What that rules out, and what remains

- B is not CPU culling and not a first-person camera matter (it shows in third person too).
- The driver-dependent depth state is: depth clamp on every pipeline, a 30 000 : 1 far-to-near ratio, constant biases on a float depth buffer. Which of them the NVIDIA driver treats differently cannot be told from here.
- For A, a box wall on flat ground is ruled out; draw order among fragments at depth 0 (within 100 mm of the eye) is not.

## Next steps

B needs an A/B on the NVIDIA machine. Proposed instrument, a small plan once the developer agrees to carry debug keys in a test build: two live-apply `graphics` keys, `depth_clip` (off = today's clamp, on = `enable_depth_clip` on every scene pipeline) and `near_plane_mm` (default 100), and a list of spots (the `cave` border under the ceiling, a slight slope on top of `cave`, the `skatepark` pipes) walked with each setting.
Decision rule: the cutoff gone with `depth_clip = on` names depth clamp; the fix is then depth clip on for good, the near plane sized so its rectangle stays inside the capsule for every suit (the table above: the light suit at FOV 120 has 14.8 mm of slack, which no near plane fits, so the first-person camera must then also stay a near rectangle's reach inside the capsule; `firstPersonCameraPositionMm` is the place). The cutoff unchanged names the bias or precision; the next toggle is the layer bias.
If the near plane shrinks, the far-to-near ratio grows; a reversed-Z projection (near 1, far 0, compare GREATER) would pay for it and is a plan of its own (`render/camera3d`, `render/view_cull`, every pipeline's compare op, the layer bias sign).

A needs P-REN-74 (c)'s answer, and for a wall that still shows through: map, spot, suit, view pitch.

## Open questions

- B: may the test build carry the two debug keys for one NVIDIA session, removed again afterwards?
- A: after `PLAN-first-person-eye-clear`, does the wall of the 23:02 shots still show through, and where is it?
