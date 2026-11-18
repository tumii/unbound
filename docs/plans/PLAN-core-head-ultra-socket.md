# PLAN-core-head-ultra-socket: the recessed eye socket returns at the ultra level

Status: draft
Requires: `PLAN-core-head-mesh-quality` merged (it removes the socket and adds `render::MeshQuality`).
Pair: art-ultra
Backlog source: docs/backlog/improve-visual-fidelity.md "two levels of triangle counts (high and ultra)"; the developer's note on the CORE head pictures: no ring or rim at `high`, restore the recess at `ultra`.
Concept sources: `docs/background/core.md` "Helmet. Two orb-like visor domes ...".
Owner of the plan: planner + developer.

This is a draft: it records what is decided and what a planner still has to settle before a coder can start. It is not implementable as it stands.

## Goal

At `MeshQuality::k_ultra` the CORE head shows a real recess round each dome, as it did before the head was simplified: the dome sits in a socket with a narrow dark gap and a bevelled rim. At `k_high` the head stays the smooth shell with emerging domes.

## Decided

- The recess is geometry, not a painted or added ring: the developer compared a thick and a thin ring on the smooth head (`generated/sv/core-head-proto/shaded16/100.png`, `thin16/100.png`) with the old socket (`generated/sv/fidelity-sheet/core_medium/head_shaded/100.png`) and found the rings worse close up.
- Only `k_ultra` gets it. `k_high` must stay at its triangle count.
- The old shape is the reference. Its definition, as it stood before `PLAN-core-head-mesh-quality` (recover the exact code with `git log -S socketedOutsideMm -- src/unbound/render/helmet_style_mesh.cpp`):
  - `S(q) = gap + R - min over the two domes of |q - c|`, `gap` 3 mm (`k_core_socket_gap_mm`);
  - the shell's solid is the smooth maximum of the unsocketed head `B` and `S`, rim width 8.25 mm (`k_core_socket_rim_mm`): `-smin(-B, -S, rim)`;
  - vertices where `S > B` (the socket wall behind the rim) are `k_undersuit`, which reads as the dark line round each eye;
  - meshed by `buildSurfaceNets` at a uniform 3 mm cell, closed on every suit as verified by test (60,828 / 82,908 / 112,436 triangles).
- With the socket back, the domes return to the size they had with it (`k_core_dome_radius_share` 0.48, `k_core_dome_proud_share` 0.5) at `k_ultra`, or the socket is sized to the enlarged domes: see open question 3.

## Open questions

1. **How to mesh it.** The socket's gap and rim need about 3 mm cells; the rest of the head needs 11 mm at `k_ultra`. Three routes, to be chosen by a probe that counts triangles and checks closure on all three suits:
   - (a) the uniform 3 mm cell, as before: simplest, 61k to 112k triangles per head, and only players who choose `ultra` pay;
   - (b) an adaptive mesher (fine cells in a band along the two rim curves, coarse cells elsewhere, crack-free): estimated 8k to 10k triangles, a new general component other parts could use;
   - (c) the smooth shell with the two socket regions cut out along the rim curve and replaced by separately built socket patches, stitched vertex to vertex.
   The developer has not chosen. Recommendation to test first: (a), because it is already proven closed and costs nothing at `high`; move to (b) only if the developer wants `ultra` cheaper.
2. **What `ultra` means for cost.** If (a): is a head of 61k to 112k triangles acceptable at `ultra` when the rest of the suit is about 70k to 100k?
3. **Dome size at `ultra`.** `PLAN-core-head-mesh-quality` enlarges the domes so the eyes look as wide without a socket. With the socket back, either the domes shrink again at `ultra` (the eye is the same width at both levels, the dome differs) or the socket is built round the enlarged dome (the eye is wider at `ultra`). To decide with pictures of both.
4. **`helmetStyleOutsideMm`.** It becomes the unsocketed solid in the earlier plan. Does it take a quality (socketed at `k_ultra`), or does it stay unsocketed with the socket a mesh-only detail? Check its callers at planning time.
5. **ISSUE 26-11-02-16** (surface nets open the CORE head on ambiguous cells at the socket rim) is closed by the earlier plan because the rim goes away. Route (a) brings the rim back: the closure test per suit must return with it, and the issue may need reopening.

## Sketch of the remaining sections (to be written when the questions are settled)

- Design: `twinDomeMeshes(suit, quality)` branches on `quality`; the `k_ultra` branch builds the socketed shell by the chosen route; the `k_high` branch is untouched.
- Public API: no new function expected for route (a); route (b) adds a mesher header whose contract (closed, every vertex within its local cell of the zero set, cell from a caller-given field) the tester needs in full.
- Acceptance: at `k_high` the head mesh is identical to before this plan; at `k_ultra` it is closed on every suit and shows the recess in the fidelity sheet's head shots.
- Test contract: the socket relations the old tests held (closure, the `k_undersuit` wall, mirror symmetry, clearance), restated for `k_ultra` only.
- Playtest: a CORE head of each suit at `ultra` beside one at `high`, close up.
- It needs the `mesh_quality` config key (its own follow-up plan) to be visible in the game; without it only `mesh_stats --quality ultra` and a scene viewer flag can show it.
