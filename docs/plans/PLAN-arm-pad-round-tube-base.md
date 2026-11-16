# PLAN-arm-pad-round-tube-base: the utility arm grows from a flat pad on CORE and DEEP; CORE's carrier tubes start round

Status: ready
Pair: art-ultra
Requires: `PLAN-round-primitive-levels` merged (both edit `entity_renderer`; the new draw call uses its level pick).
Backlog source: docs/backlog/improve-visual-fidelity-body-modelling.md (lines 6 and 7; runway piece VF-15)
Concept sources: none. Art canon: docs/background/core.md, deep.md.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Draft, quoted: "CORE utility arm starts as blocks: screenshot_20261116_084121.png" and "CORE and DEEP utility arm still sits in a socket, may just emerge from ridge instead (just use a flat round spot where it attaches that may be slightly raised)". The grown and the plated suit should not carry MERC's machined cup, and nothing on CORE should start as a box.

## Scope

- In:
  - CORE and DEEP (`ArmourStyle::k_grown_muscle`, `k_scale_plates`): each arm socket is drawn as a low round pad instead of the cup. MERC (`k_faceted_plates`) keeps the cup.
  - The flattened first pieces of a striped carrier tube (CORE's stow tubes, `AuxArmStyle::k_striped_tube` in the mesh model) are drawn as flattened round pieces instead of boxes.
- Out:
  - The socket solid `armSocketOutsideMm` (`animation/thruster_mount.hpp`) and everything placed against it (the ridge's boss, the pack shell, `armSocketFlameHits`, the stow rule's gap to the root ball): unchanged. Only what is drawn changes.
  - The arm's root, its collar sphere, its curve; the tube rows; DEEP's telescoping tubes (already round); the body and capsule suit models (their tubes stay as they are).
  - Reshaping the ridge's boss under the pad: follow-up if the pad reads as sitting on a second step.

## Current state

Read at `2e15e04`:

- Cup: `render/mount_mesh.hpp` `buildArmSocketMesh(socket, chest_joint, quality)`: a loft of the three circles of `armSocketOutsideMm`'s profile about the vertical through `socket.root` moved `k_socket_sink_mm` (2) forward: circle `k` lies `k_socket_depth_share[k] j` below the root (`{1.1, 0.65, 0.3}`) with radius `k_socket_radius_share[k] j + k_socket_radius_extra_mm[k]` (`{0.6, 0.85, 0.954}`, `{0, 0, 3}`), `j = socket.joint_radius_mm` (`unbound/modelling/suit/thruster_mount.hpp`). Drawn for every style: `suit_mesh.cpp:2844` appends it to the `k_backpack` base for every `armSockets(suit)` entry (`suit_mesh.hpp`: the scale-plates `k_backpack` clause "then `buildArmSocketMesh` of every `armSockets(suit)` entry", the grown-muscle clause "`k_backpack`: base the arm sockets alone").
- `armSockets(suit)`: the utility arm's root with joint radius `segment_radius * k_arm_elbow_joint_radius_scale` (35 x 1.1 = 38.5 mm), and its mirror on a suit with a large carrier. Roots (probe `generated/probe/thruster-roots-2/`): light `(0, -140, 1465)` with the pack top at 1420, medium `(0, -175, 1615)` with 1570, heavy `(230, -150, 1850)`, off the ridge. `pack_ridge.hpp`: on the light and medium the cup's bottom is inside the ridge (its boss); on the heavy every cup bottom is outside the ridge.
- The arm itself: `entity_effects.cpp` `addTentacle` and `addTelescopingArm` draw a collar sphere of `root_radius_mm * k_arm_root_joint_radius_scale` on the curve's first knot, then the tube.
- Carrier tubes: `entity_effects.cpp` `addTubeArms`: for `k_striped_tube` each `TubeDrawSegment` (`tubeDrawSegments(curve, mesh)`, `entity_effects.hpp`: the first `k_tube_flatten_segments` (4) pieces are flattened `half_width : half_depth` from `base_flatten : 1` to round, at the round section's area) is drawn as `addOrientedCylinder` when round and as `addOrientedBox(middle, {half_width, half_depth, length / 2}, axis, across, normal)` when not; a sphere of `half_depth_mm` at each piece's start; the three stripes already follow the ellipse `(half_width cos, half_depth sin)`. `k_tube_rows` sets `base_flatten = 2` (light row read; `unbound/modelling/suit/tube_arms.hpp`).
- `EntityRenderer` (`entity_renderer.hpp`): `addOrientedCylinder(center, axis, radius, half_length, color, glow)`, `addOrientedBox(center, half_extents, forward, right, up, color, glow)` through `orientedBoxMatrices` (model and normal matrix under non-uniform scale). No call draws a cylinder with two radii across.

The reading that the "blocks" of the screenshot are these box pieces comes from the code and the picture's flat dark block at the striped tube's base; it was not confirmed with a shot taken for this plan. Sequencing step 1 confirms it.

## Design

One module (`render`): `mount_mesh`, `suit_mesh`, `entity_renderer`, `entity_effects`. No new dependency edge. Render thread and start-up mesh build only.

**Pad.** New builder beside the cup, same axis (the vertical through the root moved `k_socket_sink_mm` forward), a closed `k_primary` loft of three circles, bottom first:

| Circle | Below the root | Radius |
|---|---|---|
| 0 | `k_socket_depth_share[0] j` (the cup's bottom, so the pad is buried exactly where the cup is) | `k_arm_pad_radius_share j` |
| 1 | `k_arm_pad_top_share j + k_arm_pad_bevel_mm` | `k_arm_pad_radius_share j` |
| 2 | `k_arm_pad_top_share j` | `k_arm_pad_radius_share j - k_arm_pad_bevel_mm` |

Constants in `render/mount_mesh.hpp` (engineering): `k_arm_pad_radius_share = 1.1`, `k_arm_pad_top_share = 0.75`, `k_arm_pad_bevel_mm = 3.0`. With `j = 38.5`: radius 42.4 mm, flat top 28.9 mm below the root, so the arm's root ball (radius `j`) dips 9.6 mm into the pad and the pad's flat ring around it is 16.9 mm wide (the ball's section there has radius `j sqrt(1 - 0.75^2)` = 25.5); on the light the top lies 16 mm above the pack's top face (1465 - 28.9 - 1420). The art coder may move the three constants while these relations hold: `k_socket_depth_share[2] < k_arm_pad_top_share < 1` (the top lies between the cup's rim and the ball's lowest point), the flat ring at least 8 mm wide, bevel at most a quarter of the pad's height.

`buildSuitMeshes` appends the pad instead of the cup when `style.armour != ArmourStyle::k_faceted_plates`.

**Round tube base.** New draw call `EntityRenderer::addOrientedEllipticCylinder`: the unit cylinder of `roundLevel(center, max(half_width, half_depth))` under the basis `(across * half_width, normal * half_depth, axis * half_length)`, model and normal matrix as `addOrientedBox` builds them for a non-uniform scale. `addTubeArms` calls it where it calls `addOrientedBox` today, with the same centre, axes and half sizes. The start spheres and stripes are unchanged.

### Public API sketch

`render/mount_mesh.hpp`:

```cpp
/// \brief The pad under `socket` in the frame of the chest bone (rest joint `chest_joint`): what a
///   grown or plated suit draws in place of the cup. A closed `k_primary` `buildLoft` about the
///   cup's axis (the vertical through `socket.root` moved `k_socket_sink_mm` forward) of three
///   circles, bottom first, `j = socket.joint_radius_mm`, `R = k_arm_pad_radius_share j`: `(d, r)
///   = (k_socket_depth_share[0] j, R)`, `(k_arm_pad_top_share j + k_arm_pad_bevel_mm, R)`,
///   `(k_arm_pad_top_share j, R - k_arm_pad_bevel_mm)`, `d` below the root; `loftSegments(rings,
///   quality)` points each, flat caps. So every vertex lies on that profile (1e-3), the flat top
///   lies above the root ball's lowest point and below the cup's rim circle, and the pad's lowest
///   face is the cup's.
/// \pre `socket.joint_radius_mm > 0`; `quality` a declared enumerator.
[[nodiscard]] EntityMeshData buildArmPadMesh(
    ArmSocket const& socket, FrameOffsetMm chest_joint,
    render::MeshQuality quality = render::MeshQuality::k_high);
```

`render/suit_mesh.hpp` `buildSuitMeshes`: in the scale-plates `k_backpack` clause and the grown-muscle `k_backpack` clause, "`buildArmSocketMesh`" becomes "`buildArmPadMesh`"; the faceted-plates clause keeps (or states explicitly) `buildArmSocketMesh`.

`render/entity_renderer.hpp`:

```cpp
/// \brief A solid cylinder with an elliptical section: centre `center_mm`, unit `axis` along its
///   length, half length `half_length_mm`, half size `half_width_mm` along unit `across` and
///   `half_depth_mm` along unit `normal` (`axis`, `across`, `normal` mutually orthogonal; either
///   handedness). Drawn opaque with the unit cylinder of `roundLevel(center_mm, max(half_width_mm,
///   half_depth_mm))`, normals correct under the two different scales. Nothing is drawn when a
///   half size is not positive or `axis` is not unit (as `addOrientedCylinder`).
void addOrientedEllipticCylinder(Vec3 const& center_mm, Vec3 const& axis, Vec3 const& across,
                                 Vec3 const& normal, double half_width_mm, double half_depth_mm,
                                 double half_length_mm, SDL_FColor const& color, float glow = 0.0f);
```

`render/entity_effects.hpp` `addTubeArms` Doxygen: a piece that is not round is drawn by `addOrientedEllipticCylinder` with the piece's `across`, `normal`, `half_width_mm`, `half_depth_mm` (where the text names the box).

### Blast radius

| Target | Dependents |
|---|---|
| `//src/unbound/render:entity_renderer` | 28 (one added method) |
| `//src/unbound/render:mount_mesh` | not counted for this plan; one added function, no signature change |
| `//src/unbound/render:suit_mesh` | 37 (header comments only) |
| `//src/unbound/render:entity_effects` | 22 (header comment only) |

Expected size: 8 files, one module, about 70 coder turns plus the art rounds.

### Derived data

None in tables, maps or hashes. CORE and DEEP `k_backpack` base vertex counts change (pad for cup). Relations the pad must keep, with today's values: the ridge and pack solids are untouched, so their promises about the cup's solid still hold for the solid; the drawn pad is wider than the cup's rim (42.4 against 39.7 mm on `j = 38.5`) and lower than it.

## Acceptance criteria

For each suit (light, medium, heavy) and each quality:

1. `buildArmPadMesh` meets its Doxygen (profile, closed, tone).
2. `buildSuitMeshes` with `k_scale_plates` and with `k_grown_muscle`: the `k_backpack` base holds one pad per `armSockets(suit)` entry and no cup; with `k_faceted_plates` the base is vertex for vertex what it is today.
3. At rest the pad's flat top lies below the root ball's centre and above its lowest point for every socket (so the collar sphere meets the pad), on every suit.
4. In the mesh model with `AuxArmStyle::k_striped_tube`, `addTubeArms` records no `addOrientedBox` draw; a flattened piece is one elliptic cylinder with the piece's half sizes. With the body and capsule models and with `k_telescoping` the draws are unchanged.
5. Art shots under `generated/sv/` (named in the commit message), before and after, 0.8 m: the arm root from behind and above on `core_light`, `core_heavy`, `deep_medium`, `deep_heavy`; a CORE medium's stow tube base from behind. After: no cup rim on CORE and DEEP, the arm stands on a low round pad; the tube's first pieces are flattened but round-edged.
6. If the before shot shows the blocks of the draft somewhere other than the carrier tube's base, the coder reports where and still delivers the pad; the tube change is then judged by the art critic on its own merit.

Not established by the planner: the look; whether the pad on the heavy (root off the ridge, above the shoulder) is buried in the body as the cup is (the cup's bottom is reused, the body under it was not measured); how the ridge's boss reads under the pad.

## Test contract

`buildArmPadMesh`: classes: each suit's sockets, both qualities, a mirrored socket. Assert: every vertex on the documented profile, closed mesh, tone, lowest face equal to the cup mesh's lowest face height, more points per ring at `k_ultra` or equal.

`buildSuitMeshes`: per armour style the `k_backpack` base's socket part is the pad or the cup as documented (compare against the two builders' outputs appended in `armSockets` order).

`addTubeArms` / `addOrientedEllipticCylinder`: the renderer needs a GPU device; not unit-tested. `tubeDrawSegments` is unchanged and keeps its tests.

Smoke: `buildSuitMeshes` for every faction style, suit and quality builds with a non-empty `k_backpack` base.

Do not test: the three pad constants as literals, vertex counts, colours.

## Playtest steps

**P-REN-92** (scene viewer, `--faction core` and `--faction deep`, each suit, 720p, camera 1 m behind and above the shoulders; then `--faction merc`):
- Correct: on CORE and DEEP the utility arm (and the heavy's large arm) rises from a low flat round pad; no cup. CORE's gun-carrier tubes leave the back as flattened round tubes. MERC still has its cups.
- Wrong: a gap between pad and arm, a pad floating off the heavy's shoulder, box edges on a CORE tube.
- Over-corrected: the pad reads as a second cup (too tall) or as a plate bigger than the ridge.

## Sequencing

1. Art coder: before shots (criterion 6).
2. `mount_mesh.hpp/.cpp`: constants and `buildArmPadMesh`. Builds alone.
3. `suit_mesh.hpp/.cpp`: pad for the two styles.
4. `entity_renderer.hpp/.cpp`: `addOrientedEllipticCylinder`.
5. `entity_effects.hpp/.cpp`: `addTubeArms` uses it.

Parallel: not with `PLAN-deep-round-boot` or `PLAN-deep-straps-mail-ring` (`suit_mesh.cpp`), not with `PLAN-thruster-roots-ridge` (`entity_effects.cpp`); after `PLAN-round-primitive-levels`.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief` and `\pre` where real.
- [x] Every number has a source; the pad's figures were recomputed from `j = 38.5` and the probed roots.
- [x] Current state cited from code read for this plan; the unconfirmed reading of "blocks" is marked and handled by criterion 6.
- [x] Probe numbers cited with path (`thruster-roots-2`, BASE `2e15e04`); the heavy's burial is listed as not established.
- [x] Playtest ID free after P-REN-91; no "with tests" in coder steps.
- [x] No new dependency edge.
- [x] Blast radius filled in; fits the size limit.
- [x] Simulation invariants hold (render only).
- [x] Criteria and test contract cover both "In" lines.
- [x] Open questions empty.
