# PLAN-backside-anvil: the heavy's ridge top carries both arm sockets

Status: ready
Pair: normal (recommended: the outline is fixed by probe and quoted as code; the result is judged by the art critic after review as usual. `art-ultra` if the developer wants the anvil's look tuned beyond the measured outline)
Backlog source: docs/backlog/final-backside-redesign.md (series step 4 of 9): "all thruster, utility and aux arm roots shall be embedded into the back ridge, nothing shall float. (...) the utility arm root shall sit also on the ridge."; the heavy sketch (an anvil top on the ridge carrying both arm roots, "u").
Concept sources: `guidance/unbound - armors - public summary.csv` row "general,build into armor, no big backpack jetpack; main parts in legs and left/right back of the upper body, smaller thrusters distributed elsewhere". No deviation or under-playtest file touches the ridge or the sockets.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

On the heavy, the utility arm and the large carrier arm root at ±230 mm on the shoulders. Their sockets' pads hang in the air over the sloping yoke (ISSUE 26-11-16-12), and the spine ridge ends in a rounded crown 130 mm below them. The ridge's top widens into an anvil, a rounded bar across the upper back from the stow plane forward into the body, which reaches up under both pads. Both arms then grow out of the ridge as the backlog asks, and the heavy's shoulder roots get the corners they will sit on (`PLAN-backside-shoulder-waist-roots`, next).

## Decided with the developer

- The heavy's ridge top widens into an anvil that reaches both arm roots, so both sockets sit on the ridge. This closes the floating half of ISSUE 26-11-16-12.
- Its own plan, inside `render/pack_ridge` (CORE's chest skin and DEEP's ridge mesh both read `spineRidgeOutsideMm`). MERC's pack body already reaches the heavy's sockets (`animation/pack_shell.hpp` bosses) and is untouched.
- The anvil plan comes before `PLAN-backside-shoulder-waist-roots` (developer, merc-fall planning session). The shoulder roots stay where they are here. The heavy's shoulder trunks start inside the anvil until the next plan roots them on its corners, so this plan relaxes their ridge clause.
- The outline is the probe's (anvil-3 variant B3, rule anvil-4):
  - half width past the pad's rim by two shell walls;
  - top one shell wall above the cup bottom;
  - front one shell wall past the pad's front rim;
  - rear on the stow plane, bottom on the ridge's top `T`, edges rounded by two shell walls;
  - carved by the firable columns and by the helmet's sweep (as the neck fillets are);
  - united with the crown.

## Scope

- In:
  1. The anvil term in `spineRidgeOutsideMm` for a suit with a socket off the ridge's top (the heavy), cached in the spine model.
  2. `spineRidgeBounds` covers it.
  3. The Doxygen of `spineRidgeOutsideMm`, `spineRidgeBounds`, `buildSpineRidgeMesh`, `spineRidgeRearSeat`.
  4. The trunk clause of `thrusterRoots` for a trunk rooted inside the ridge.
  5. The new edge `render:pack_ridge -> render:neck_form`.
- Out (follow-ups):
  - Moving the heavy's shoulder roots onto the anvil's corners, and the shoulder trunk drawn through the pad (the remaining half of ISSUE 26-11-16-12): `PLAN-backside-shoulder-waist-roots`.
  - The light's and medium's boss.
  - MERC.
  - The arm paths against the anvil (not measured; playtest).
  - The pad mesh itself (`buildArmPadMesh` unchanged).

## Current state

Cited from the code at ca263cc and probes anvil-1..4.

- `src/unbound/render/pack_ridge.cpp`:
  - The private `SpineModel` holds `floor_up`, `top_up` (`T = L.backpack_top`), `top_half_width` (`W_t`), `back_at_top`, `back_at_floor`, `rear` (`P = L.backpack_rear`), `fall_height`, `pedestal_half_width` and `rays`. `buildSpineModel` sets the pedestal from every `armSockets` entry with `|root.right| < W_t`; others are skipped (the heavy's).
  - `spineRidgeOutsideMm` = `max(smin_{2t}(sectionOutsideMm, footOutsideMm), B - u, min(P - f, F + 2t - u))`. On a suit without a socket on the ridge the section closes in a crown from `c = T - W_t` to `T`.
  - `spineRidgeBounds` x is `±(W_t + 2t)`.
- `src/unbound/render/pack_ridge.hpp` consequences the anvil changes:
  - `spineRidgeOutsideMm`: "every point with `|r| >= W_t + t` is outside"; "a suit without a socket on the ridge (the heavy) has every socket's cup bottom outside it"; the crown "closes by `T`".
  - `buildSpineRidgeMesh`: "`|right| <= W_t + k_pack_shell_mm`".
  - `spineRidgeRearSeat`: nullopt "above its top, which on a suit without a socket on the ridge means the crown, closing just below `T`".
  - Tests on these in `pack_ridge_test.cc`:
    - `EveryPointAWallPastTheTopHalfWidthIsOutside`
    - `TheCupBottomIsInsideWithASocketOnTheRidgeAndEveryOneOutsideWithout`
    - `TheCrownNarrowsToNothingAtTheTopWhereASocketedRidgeEndsInAPlane`
    - `TheWholeSectionEndsUnderTheBossOrAtTheCrownWhichStillClosesWhenInset`
    - `TheMeshStaysWithinAWallOfTheTopHalfWidthAndOffTheRearPlaneBelowTheTop`
    - `TheSeatIsNulloptPastTheFlankBelowTheBottomAndAboveTheTop`
    - `TheBoundsAreMirrorSymmetricAndNoPointOutsideThemIsInside`
- Heavy (anvil-1):
  - `T` 1720, `P` -213, `W_t` 101.5; crown top 1719 at `f = -150`.
  - Sockets `armSockets(heavy)` at `(±230, -150, 1850)`, joint radius `j` 38.5.
  - Cup bottom `(±230, -148, 1807.65)`; the cup's bottom circle has radius `0.6 j` = 23.1.
  - Pad (`render/mount_mesh.hpp`, `buildArmPadMesh`): cone from that circle up to radius `k_arm_pad_radius_share j` = 42.35 at `k_arm_pad_top_share j + k_arm_pad_bevel_mm` below the root.
  - The drawn yoke top under the pad falls from 1813 at `f = -150` to 1780 at `f = -180` (x 230), so the pad's rear half hangs up to about 30 mm over it.
  - Medium stows reach `up <= 1715`, `forward <= -218`.
  - Shoulder orbs `(±360, -270, 1905)`; today's shoulder root `(±245, -127, 1806)`.
  - Helmet: head centre `(0, 10, 2020)`, reach 180.
- `src/unbound/render/neck_form.hpp`: `helmetSweepOutsideMm(suit, r, f, u)` (the helmet over the look rig's whole pitch range), `k_neck_fillet_gap_mm` 8, `k_neck_fillet_cut_round_mm` 10. `render:neck_form` depends on `modelling`, `common`, `kinematics` only, so `pack_ridge -> neck_form` adds no cycle.
- `src/unbound/render/thruster_root.hpp`, trunk clause: "on every trunk but a main's no sample's centre lies inside the spine ridge (`spineRidgeOutsideMm`), and on a main's every sample from index 3 on lies outside it".
- Issues:
  - ISSUE 26-11-16-12: the floating socket closes here. The orchestrator rewrites the issue to the shoulder trunk drawn through the pad; the `\todo` links on `buildArmPadMesh` and in `thruster_root.hpp` stay.

## Design

All in `src/unbound/render/`. New dependency edge `render:pack_ridge -> render:neck_form` (BUILD dep `":neck_form"` on `pack_ridge`, a line in `scripts/dependency_rules.txt`; no cycle, `render` module only). No sim, wire, map or thread change. The light's and medium's ridges are bit-identical (no socket off their tops; probe anvil-4: same values, same mesh vertex counts 4604 / 6304 / 5888).

### The anvil (`pack_ridge.cpp`, quoted from probe anvil-4's scratch rule)

1. `SpineModel` gets `std::optional<std::array<double, 3>> anvil` (half width `X`, top `U`, front `G`, mm). In `buildSpineModel`, every socket with `|root.right| >= W_t` (`j` its joint radius, `t = k_pack_shell_mm`) contributes the following; the model keeps the component-wise maximum over such sockets:
   - `X = |root.right| + k_arm_pad_radius_share j + 2t`;
   - `U = root.up - k_socket_depth_share[0] j + t`;
   - `G = root.forward + k_socket_sink_mm + k_arm_pad_radius_share j + t`.

   The loop's pedestal branch is unchanged for sockets on the ridge.
2. Private `roundedBoxMm(p, lo, hi, ρ)`: the exact signed distance to the box with its edges rounded by `ρ`, i.e.
   - `q_i = |p_i - c_i| - (h_i - ρ)` (box centre `c`, half size `h`);
   - value `|max(q, 0)| + min(max_i q_i, 0) - ρ`.
3. Private `anvilOutsideMm(model, suit, r, f, u)`:
   1. `v = roundedBoxMm((|r|, f, u), (-X, P, T), (X, G, U), 2t)`.
   2. If `v >= 2 k_pack_cell_mm + 20`, return `v`.
   3. Else `v = smax_{2t}(v, exhaustCarveMm(rays, (|r|, f, u)) + k_pack_cell_mm)`.
   4. Return `smax_{k_neck_fillet_cut_round_mm}(v, k_neck_fillet_gap_mm - helmetSweepOutsideMm(suit, r, f, u))`.
4. `spineRidgeOutsideMm`: `plain` = today's value; return `plain` without an anvil, else `smin_{2t}(plain, anvilOutsideMm(...))`. The anvil uses `P` whatever `rear_inset_mm` is: DEEP's inset holds only down from the chevrons' top, below `c`, and the anvil sits at and above `T`.
5. `spineRidgeBounds`: with an anvil:
   - `low[0] = min(low[0], -(X + 2t))`, `high[0] = max(high[0], X + 2t)`;
   - `high[1] = max(high[1], G + t)`;
   - `high[2] = max(high[2], U + 2t)`.

The heavy's numbers: `X` 288.35, `U` 1815.65, `G` -97.65.

### Measured (probes anvil-2/-3/-4)

| Probe | BASE |
|---|---|
| anvil-2, anvil-3 | 7cd4809 (anvil-3 cumulative on anvil-2) |
| anvil-4 | ca263cc, the rule applied in `pack_ridge.cpp` on a scratch tree |

The paths are `generated/probe/anvil-<n>/`.

Sanity:
- anvil-3 reproduced anvil-2 exactly.
- anvil-4's public `spineRidgeOutsideMm` gives -7.95 at `(±230, -148, 1807.7)`, against anvil-3's -8.00 at the exact cup height 1807.65 (the 0.05 mm input offset).
- The light and medium values and meshes are unchanged against HEAD.

Results (heavy):

| check | value | limit |
|---|---|---|
| cup bottoms, value | -8.0 | inside |
| cup's bottom circle, largest value | -8.0 | inside |
| air under the pad's cone, down to ridge or drawn torso | at most 3.0 mm (0.5 mm steps) | today up to 28.5 at the rim |
| new solid to every stow solid | ≥ 14.14 mm | 4 |
| new solid to every orb surface | ≥ 100.8 mm | 3 |
| new solid's helmet sweep | ≥ 16.1 mm | `k_neck_fillet_gap_mm` = 8 |
| heavy shoulder trunk root (idle and every allowed jet) | inside by 9.65 mm | |
| heavy shoulder trunk after exit (sample 1) | ≥ +1.89 | outside |

anvil-2's narrower outlines (rim exactly, rim + t, rim + 2t with the front unmoved) left 28.5 / 8.5 / 8.5 mm under the pad's outer or front rim.

Mesh (anvil-4):

| suit, inset | vertices | build time |
|---|---|---|
| heavy, 0 (CORE) | 15604 (today 8286) | 3.1 s (1.1) |
| heavy, 31 (DEEP) | 14904 (7542) | 3.0 s (1.0) |

The limit is `k_suit_mesh_vertex_max` 32000. In anvil-4's scratch run only `thruster_root_test` reported failures, on the heavy shoulder trunk clause. That run's result for `pack_ridge_test` is not trustworthy (the clauses below must fail with an anvil), so the clauses to change are derived from the header, listed under Current state.

### Public API sketch

`src/unbound/render/pack_ridge.hpp` (changed Doxygen only; no signature changes):

```cpp
/// \brief Signed value of the spine ridge of `suit` at body-frame point `(r, f, u)` (mm) ...
/// \detail ... (section, foot and clips as today) ... On a suit with an arm socket off the
///   ridge's top (`|root.right| >= W_t`, the heavy) the anvil is united by `smin_{2t}`: the box
///   `|r| <= X`, `P <= f <= G`, `T <= u <= U` with its edges rounded by `2t`, `X = max |root.right|
///   + k_arm_pad_radius_share j + 2t`, `U = max (root.up - k_socket_depth_share[0] j) + t`, `G =
///   max (root.forward + k_socket_sink_mm + k_arm_pad_radius_share j) + t` over those sockets (`j`
///   the joint radius, render/mount_mesh.hpp's pad radius share), carved by every firable column
///   plus one `k_pack_cell_mm` and by the helmet's sweep: `smax_{k_neck_fillet_cut_round_mm}(·,
///   k_neck_fillet_gap_mm - helmetSweepOutsideMm(suit, r, f, u))` (render/neck_form.hpp). The
///   anvil's rear is `L.backpack_rear` at every inset. Consequences, changed or new:
///   - every point with `|r| >= W_t + t` and `u <= T - 2t` is outside; on a suit without an anvil
///     at every height (as before); with one, every point with `|r| >= X + t` or `u >= U + t`
///     is outside;
///   - every socket's cup bottom `root + (0, k_socket_sink_mm, -k_socket_depth_share[0] j)` and
///     every point of the cup's bottom circle (radius `k_socket_radius_share[0] j +
///     k_socket_radius_extra_mm[0]` about it) is inside, on every suit (the boss or the anvil);
///   - under every point of an off-ridge socket's pad cone (`buildArmPadMesh`'s profile from the
///     bottom circle to the top band's lower circle) the ridge or the drawn torso
///     (`suitBody(suit)`'s yoke, chest, neck and shoulder joints) starts within `k_pack_shell_mm /
///     2` straight below (as found: at most 3 mm);
///   - every inside point at or above `T` has `helmetSweepOutsideMm >= k_neck_fillet_gap_mm`;
///   - the crown clauses hold below `T - 2t` (above it the anvil's bottom blends in);
///   - the rest as before (mirror, bottom, rear plane below `T - 3t`, carved columns, foot,
///     core-back and seat clauses).
[[nodiscard]] double spineRidgeOutsideMm(suit::SuitType suit, double r, double f, double u,
                                         double rear_inset_mm = 0.0);

/// \brief (spineRidgeBounds) ... with an anvil also `|right| <= X + 2t`, `forward <= G + t`,
///   `up <= U + 2t` are covered; still no inside point outside it, mirror symmetric.

/// \brief (buildSpineRidgeMesh, changed clause) within the envelope tolerance every vertex has
///   `|right| <= W_t + k_pack_shell_mm` below `T - 2 k_pack_shell_mm`, and `|right| <= X +
///   k_pack_shell_mm` everywhere on a suit with an anvil; every other clause as before (vertex
///   maximum, stow gap, firable columns, rear plane below `T - 3t`).

/// \brief (spineRidgeRearSeat, changed clause) nullopt above the ridge's top: the crown's, closing
///   just below `T`, on a suit with neither a socket on the ridge nor an anvil; the anvil's top
///   `U` on a suit with one, where between `T` and `U` and within `|r| <= X - 2t` the line meets
///   the anvil's rear face on `L.backpack_rear` (within one shell wall).
```

`src/unbound/render/thruster_root.hpp`, `thrusterRoots` trunk clause. The sentence "on every trunk but a main's no sample's centre lies inside the spine ridge (`spineRidgeOutsideMm`), and on a main's every sample from index 3 on lies outside it (its root lies inside);" becomes:

```cpp
///   - on a trunk whose root lies outside the spine ridge (`spineRidgeOutsideMm`) no sample's
///     centre lies inside it; on one whose root lies inside it (every main; the heavy's
///     shoulders, rooted in the anvil until their roots move) every sample from index 3 on lies
///     outside it;
```

### Blast radius

| changed header | target | rdeps |
|---|---|---|
| `pack_ridge.hpp` (Doxygen) | `//src/unbound/render:pack_ridge` (gains `:neck_form`) | 47 |
| `thruster_root.hpp` (Doxygen) | `//src/unbound/render:thruster_root` | 25 |

`neck_form` (53 rdeps) is not edited. Size:
- source files: `pack_ridge.hpp`, `pack_ridge.cpp`, `src/unbound/render/BUILD.bazel`, `scripts/dependency_rules.txt`, `thruster_root.hpp`;
- tests (the tester's): `pack_ridge_test.cc`, `thruster_root_test.cc`;
- five files, one module, about 40–60 coder turns.

### Derived data

- The CORE heavy chest skin and the DEEP heavy spine ridge mesh grow at start-up: about 3 s instead of 1 s for the ridge mesh. The CORE skin's build time with the anvil is not measured.
- Nothing on disk; no hold table, map, kernel hash or snapshot.
- Margins:
  - cups inside by 8.0;
  - pad gap 3.0 (bound 4);
  - stows 14.14 (need 4);
  - orbs ≥ 100.8;
  - helmet sweep 16.1 (need 8);
  - heavy shoulder trunk exits by sample 1 (need ≤ 2), +1.89 after;
  - mesh 15604 / 14904 vertices (limit 32000).

## Acceptance criteria

1. `pack_ridge.cpp` holds the anvil exactly as Design "The anvil" (model field, `roundedBoxMm`, `anvilOutsideMm`, the union, the bounds). The light's and medium's `spineRidgeOutsideMm` and meshes are unchanged (the existing tests pass for them unchanged).
2. `pack_ridge.hpp`'s Doxygen carries the sketch's changed and new consequences. The stale "the heavy has every socket's cup bottom outside it" is gone.
3. `thrusterRoots`' trunk clause reads as the sketch.
4. `BUILD.bazel` gives `pack_ridge` the dep `:neck_form`; `scripts/dependency_rules.txt` has `render:pack_ridge -> render:neck_form`; `scripts/dependency-graph.sh --check` passes.
5. `pack_ridge_test` and `thruster_root_test` assert every changed and new clause on every suit.
6. `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

`spineRidgeOutsideMm`, every suit (inset 0 and each legal inset):
- Mirror, determinism, bottom, rear plane below `T - 3t`, carved columns, foot, core-back and seat clauses: as today.
- `|r| >= W_t + t` outside for `u <= T - 2t`; on the light and medium at every height.
- With an anvil (heavy): `|r| >= X + t` outside, and `u >= U + t` outside. Read `X`, `U` through the documented formula from `armSockets` and the constants, not as literals.
- Every cup bottom and 36 points of each cup's bottom circle inside, on every suit.
- Pad gap: for every off-ridge socket, points of the pad cone (at least 16 heights × 36 angles from the bottom circle to the top band's lower circle) walked straight down in 0.5 mm steps reach a point inside the ridge or the named torso parts within `k_pack_shell_mm / 2`.
- Helmet: on a grid over the anvil's box, every inside point with `u >= T` has `helmetSweepOutsideMm >= k_neck_fillet_gap_mm`.
- Crown tests restricted to `u <= T - 2t` on a suit with an anvil. On the heavy, points just above `T` near the mirror plane are now inside (the anvil). The old "nothing at `T + 0.5`" is gone for the heavy and stays for the light and medium where it applied.

`spineRidgeBounds`: no inside point outside it (grid with the anvil's extent); mirror symmetric.

`buildSpineRidgeMesh`, every suit and legal inset:
- Closed, outward, unit normals, at most `k_suit_mesh_vertex_max`.
- `|right|` bounds as changed.
- Stow gap and firable columns as before.
- On the heavy, some vertex has `|right| > W_t + t` and `up > T`: the anvil is drawn.

`spineRidgeRearSeat`: on the heavy, a line at `r = 0` and `u = (T + U) / 2` hits within one shell wall of `L.backpack_rear`; above `U + t` nullopt.

`thrusterRoots`:
- The ridge clause as rewritten: per trunk, root inside the ridge → samples from index 3 on outside; root outside → every sample outside. Over the idle axis and every allowed jet.
- Must not test the anvil's numbers as literals, the mesh vertex counts, or build times.

Smoke: build the heavy's CORE and DEEP suit meshes (`buildSuitMeshes`, both faction styles). The `k_backpack` slot holds a vertex at `|right| > 250` above `T`. Both arm sockets' cup bottoms lie inside `spineRidgeOutsideMm`.

## Playtest steps

P-REN-126 `./play`, team CORE then DEEP, heavy suit, full loadout, third person at 1280x720 and 1920x1080: from behind at 3 m, from the exact side at 3 m, from above-behind at 2 m. Then look up and down through the whole pitch range, draw each weapon, and switch through every gun so both arms move.
- Correct:
  - the ridge widens at the top into a bar across the upper back that both arm pads sit on;
  - no pad hangs in the air;
  - the bar stays clear of the helmet at every look pitch;
  - no stowed gun touches it;
  - no arm passes through it while drawing or switching.
- Known and accepted until the next plan: the shoulder trunks start inside the bar and pass by the pads.
- Wrong:
  - a pad floating over the yoke;
  - the helmet cutting into the bar;
  - an arm or gun passing through it;
  - a gap between bar and back.
- Over-corrected: the bar reads as a backpack or a yoke on top of the shoulders, or it stands above the shoulder line.

## Sequencing

1. `BUILD.bazel` (`pack_ridge` gains `:neck_form`) and `scripts/dependency_rules.txt` (the edge). Builds.
2. `pack_ridge.cpp`: the model field, `roundedBoxMm`, `anvilOutsideMm`, the union, the bounds. `pack_ridge.hpp`: the Doxygen. Builds. `pack_ridge_test`'s old heavy clauses and `thruster_root_test`'s shoulder clause fail until the tester's round.
3. `thruster_root.hpp`: the clause. Builds.
4. Look at the heavy in `./play` (CORE and DEEP), the arms included; hand off.

No coder step touches tests or merges. This plan must run after `PLAN-backside-merc-fall` (both edit `pack_ridge.cpp`), not in parallel. `PLAN-backside-shoulder-waist-roots` follows it.

On landing, the orchestrator:
- rewrites ISSUE 26-11-16-12 to the shoulder trunk drawn through the pad;
- adds P-REN-126;
- updates `docs/status/presentation.md`'s ridge sentence (the heavy's anvil carrying both sockets).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric premises carry probe results (anvil-2..4, BASE 7cd4809 / ca263cc, sanity passed); derived data listed.
- [x] Playtest ID P-REN-126 is free (after merc-fall's P-REN-125); issue IDs exist; no scene shot times; no "with tests" in coder steps.
- [x] The new edge `pack_ridge -> neck_form` is named, allowed within `render`, cycle-free.
- [x] Blast radius filled in; one module; five files.
- [x] Simulation invariants untouched (render only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
