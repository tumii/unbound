# PLAN-armor-5-pack: shoulder orbs on gusseted pack wings, waist orbs and bare mains in carved housings, no stalk left on the pack

Status: in-progress (resumes after the chest armour merges, on branch worktree-agent-aaffc883db321d2cb; see "Developer decision")
Pair: high (a contract change in the pack shell: a new target above the firing rule, the drawn shell moved there and carved by the firable exhaust set, wings with stow and cavity carves; many existing pack tests move; the arm ready-path issues sit next to it)
Backlog source:
- docs/backlog/consolidate-armor-chapter.md: D7, which the developer settled during planning: the pack's look and the shoulder-orb mounting are in this series, while the bracket and ready-path collisions 26-10-20-03/04/05 stay open and are measured, not promised. Also §2's pack-shell notes.
- The developer's goals: "thrusters/pack/arms are embedded into the mesh armor, nothing seems like a floating addon, i.e., the pack part of it"; "thrusters are never blocked by the mesh, rather, the mesh has cutouts that exactly match the desired firing vectors"; "thruster positions are considered fixed".
- Settled in planning: "Pack wings": the pack's top corners grow into wings that reach out to each shoulder orb and cradle it in a housing carved by its exhaust, replacing the tube brackets. Stow gaps are kept by construction; arm ready paths are measured.
Concept sources:
- `guidance/unbound - armors - public summary.csv` row `,thrusters,general,"build into armor, no big backpack jetpack; main parts in legs and left/right back of the upper body, smaller thrusters distributed elsewhere"`.
- `docs/art/deep-core-armor-design-language.md` §1 "Backpack: Deeply integrated ridge along the upper spine. It is not a separate rectangular pack." and "Secondary thrusters: ... shoulder-level pods that belong to the backpack."
- `guidance/deviation-thruster-orb-pairs.md` (pairs; unchanged).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

Every orb on the chest bone becomes part of the armour.
- **Shoulder orbs:** today they sit on thin L-brackets that read as antennae (26-10-10-03 (c)). Each bracket becomes a wing: its tubes, a web filling the bracket's corner, and a cup around the orb's inner side, all carved by every exhaust the orb can fire and by the stowed guns' gap.
- **Heavy waist orbs, and any main without a cowl:** each gets the generic housing of PLAN-armor-3 instead of a stalk.
- **The drawn pack shell** is carved by the same firable exhaust set, so no armour on the back ever stands in a flame at rest.

Orb positions do not change.

## Scope

- In:
  - New target `animation:pack_wings` (`pack_wings.hpp/.cpp`):
    - `packWingsOutsideMm` (the wings' solid) and `packShellOutsideMm` (the drawn shell, moved here from `pack_shell.hpp` with a new carve);
    - `packChestHousings` (which chest orbs get a generic housing).
  - `pack_shell.hpp`:
    - `PackBracket` gains its web triangle;
    - `packHasCowl(suit, pod)`;
    - `packShellBounds` covers the webs and cups;
    - `packBracketsOutsideMm` and `packShellOutsideMm` leave this header.
  - `render/mount_mesh`: `buildPackShellMesh` meshes the moved `packShellOutsideMm`.
  - `buildSuitMeshes`' `k_backpack` base: the pack shell, then a `buildThrusterHousingMesh` for every chest orb `packChestHousings` names, then the arm sockets. No stalk tube is drawn anywhere on the suit.
- Out:
  - Moving any orb or arm root; the arm ready paths and their issues 26-10-20-03/04/05 (measured in the report, not fixed).
  - The pack body `packBodyOutsideMm` and its role as a flame obstacle: unchanged, as are the firing rule and the clearance table.
  - The breastplate that ties the front to the pack (PLAN-armor-6).
  - Utility arm and large arm meshes.
  - The pack's shading streaks and colour (26-10-20-07 items other than the C-lip).

## Current state

- `src/unbound/animation/pack_shell.hpp` (read its header comment for notation):
  - `packSpinePart`;
  - `PackBracket {pod, orb, elbow, knee, foot, radius_mm}` and `packBrackets` (one per shoulder orb: a level arm inward from the orb, a drop and a post down into the spine's top corner; the heavy's drop passes outboard of and under the arm root);
  - `packBodyOutsideMm` (spine, cowls over the chest mains, socket bosses; carved along allowed jets and open cells; a flame obstacle of the clearance table);
  - `packBracketsOutsideMm` (tubes, carved by the chest orbs' allowed-jet flames, `ρf = outlet + 1 mm`);
  - `packShellOutsideMm` (`max(smin_t(B, K), flame cuts)`; its clause: no point within `k_stow_gap - 1 mm` of a stow solid is inside, true by layout);
  - `packShellBounds`.
  - The cowl of a main exists only when its up interval is at least `t` (`packBodyOutsideMm` `\detail`).
- `src/unbound/animation/BUILD.bazel`: `pack_shell -> {thruster_clearance, thruster_exhaust, thruster_mount}`; `thruster_firing -> {pack_shell, thruster_clearance, thruster_exhaust}`; `thruster_layout_check -> {arm_layout, thruster_firing, ...}`.
- `src/unbound/animation/thruster_layout_check.hpp`: `weaponBoxOutsideMm(box, p)` (exact signed distance to a stow box).
- `src/unbound/animation/arm_layout.hpp`: `armLayoutStows(suit)` (every stowable gun's box and trigger box at rest).
- After PLAN-armor-3:
  - `animation/thruster_housing.hpp` (leaf): `ExhaustRay`, `exhaustCarveMm`, `ThrusterHousing`, `thrusterHousing` (a cup on the forbidden side plus a bridge to `thrusterStalks(suit)[pod].to`; `bridge_radius_mm == 0` gives the cup alone), `thrusterHousingOutsideMm`;
  - `suitExhaustRays` in `thruster_firing.hpp` (the firable rest set: allowed jets plus open cells with their table bit set; it clears the body and the pack body);
  - `buildThrusterHousingMesh` in `render/mount_mesh.hpp`.
- `src/unbound/render/suit_mesh.hpp`, `buildSuitMeshes`' `k_backpack` clause: base `buildPackShellMesh(suit, chest_joint)`, then, for every chest orb pair that is not `k_shoulder`, the stalk tubes, then `buildArmSocketMesh` per socket.
- Tests that pin the moved or changed functions:
  - `src/unbound/animation/pack_shell_test.cc` (`packShellOutsideMm`, brackets, stow gap);
  - `pack_shell_smoke_test.cc`;
  - `tests/render_sim/pack_shell_contract_test.cc`, `pack_shell_measure_test.cc`;
  - `src/unbound/render/mount_mesh_test.cc`.
- Issues:
  - `docs/issues/low-26-10-10-03-thruster-relocation-look.md` (c): shoulder orbs read as antennae. Closed by this plan.
  - `docs/issues/low-26-10-20-07-pack-shell-look.md`: cowls lost the C-lip, shading streaks, dark on dark. Not closed.
  - `docs/issues/low-26-10-20-06-pack-shell-sub-cell-features.md`: stays.
  - 26-10-20-03/04/05: stay, re-measured.
- PLAYTEST P-REN-21 / 22 / 23 (pack shell shape, pack and flames, pack and weapon switch).

## Design

### Notation

As `pack_shell.hpp`'s header, plus:
- `t = k_pack_shell_mm`, `g = k_pack_orb_gap_mm`;
- `rays = suitExhaustRays(suit)` (PLAN-armor-3);
- `S` = every solid of every entry of `armLayoutStows(suit)`;
- `stow(p) = min over S of weaponBoxOutsideMm(s, p)` (`+infinity` without stows).

### Wing of one bracket

For bracket `b` (unchanged path), with `r_s = b.radius_mm`:
- `web_b` = the triangle `(orb, elbow, knee)` when `knee != elbow` (the heavy: the web hangs outboard of the arm root), else `(orb, elbow, foot)` (light, medium). It is stored in `PackBracket::web`.
- `Tubes_b` = the bracket's tubes folded with `smin_{r_s / 2}` exactly as today.
- `Web_b(p) = dist(p, web_b) - k_wing_web_half_mm`, where `dist` is the exact distance to the filled triangle.
- `Cup_b(p) = thrusterHousingOutsideMm(h, {}, p)` for `h = thrusterHousing(suit, b.pod)` with `bridge_radius_mm = 0` (the cup on the orb's forbidden side, cavity included, no rays).
- `W_b = smin_{r_s / 2}(smin_{r_s / 2}(Tubes_b, Web_b), Cup_b)`.

`k_wing_web_half_mm = 8` (engineering: a 16 mm web, thinner than the 40 mm tubes so the wing reads as a gusseted bracket, and wider than two and a half of the pack mesh's 6 mm cells so surface nets resolve it without holes).

### The wings and the drawn shell (`pack_wings.hpp`)

- `W = min_b W_b` (`+infinity` without brackets).
- `Cav(p) = max over k_shoulder orbs i of (R_i + g - |p - c_i|)`.
- `Carve(p) = max(exhaustCarveMm(rays, p), (k_stow_gap - 1 mm) - stow(p), Cav(p))`.
- `packWingsOutsideMm(suit, p) = max(W(p), Carve(p))`.
- `packShellOutsideMm(suit, p) = max(smin_t(packBodyOutsideMm(suit, p), W(p)), Carve(p))`.

This replaces the old flame cut, the chest orbs' allowed-jet cylinders. The firable set contains those jets with a wider radius (`outlet + margin + 1 mm` against `outlet + 1 mm`), so every old cut is kept.

Consequences (the contract):
- (i) every point inside some firable rest column is outside the drawn shell, so no flame the firing rule can fire at rest enters it;
- (ii) every point within `k_stow_gap - 1 mm` of a stow solid is outside (now by construction);
- (iii) every point within `R_i + g` of a shoulder orb's centre is outside;
- (iv) `packShellOutsideMm <= packBodyOutsideMm` wherever `Carve <= packBodyOutsideMm`; the carve does not reach the obstacle body beyond 1 mm, since every non-jet firable ray already clears it by `outlet + margin`.

### Chest housings

`packChestHousings(suit)`: in `suitThrusters` order, every orb with `thrusterBone == k_chest` whose role is `k_waist`, or a chest main with `!packHasCowl(suit, pod)`.
Shipped: the heavy's two waist orbs, plus any cowl-less main the code finds; the test lists them by rule, not by literal.

Each is drawn with `buildThrusterHousingMesh(suit, pod, chest_joint)` (cup plus bridge to the body axis at the orb's height, carved by `rays`). A waist housing's bridge runs into the abdomen; clipping it when the torso bends is accepted.

### `pack_shell.hpp` changes

- `PackBracket` gains `std::array<std::array<double, 3>, 3> web`.
- `packHasCowl(suit, pod)`: true iff `pod` is a chest main whose cowl up interval `[c.u + 2t, min(c.u + R + g + t, stow_floor_up)]` is at least `t` long.
- `packShellBounds` also covers:
  - every web triangle grown by `k_wing_web_half_mm + r_s / 4`;
  - every shoulder orb's cup ball `R + g + t` grown by `r_s / 4`;
  - then `t / 4` all round, mirror-symmetric as today.
- `packBracketsOutsideMm` is deleted (its role is `packWingsOutsideMm`'s).
- `packShellOutsideMm` moves to `pack_wings.hpp` with the definition above.

### Dependencies

`animation:pack_wings` deps: `:pack_shell`, `:thruster_housing`, `:thruster_firing`, `:thruster_layout_check` (for `weaponBoxOutsideMm`), `:arm_layout`, `:thruster_mount`, `//unbound/modelling:suit`, `//unbound/common:*` as used.
Nothing below it depends on it, so no cycle: `thruster_layout_check` depends on `thruster_firing`, `arm_layout` on neither.
`render:mount_mesh` adds `//src/unbound/animation:pack_wings`. `render:mount_mesh -> animation` is already allowed; no new rule line.

### `buildSuitMeshes` `k_backpack`

Base:
- `buildPackShellMesh(suit, chest_joint)`;
- then `buildThrusterHousingMesh(suit, pod, chest_joint)` for every `pod` of `packChestHousings(suit)` in order (right twin first, as the stalks were);
- then `buildArmSocketMesh` per socket.

No stalk tube anywhere on the suit (with PLAN-armor-3 the foot stalks are gone). `thrusterStalks` stays: the housings' anchors read it.

### Public API sketch

```cpp
// src/unbound/animation/pack_shell.hpp

/// \brief ... (existing) `web`: the triangle `(orb, elbow, knee)` when `knee != elbow`, else
///   `(orb, elbow, foot)`; the wing's gusset (animation/pack_wings.hpp).
struct PackBracket {
    std::size_t pod = 0;
    std::array<double, 3> orb{};
    std::array<double, 3> elbow{};
    std::array<double, 3> knee{};
    std::array<double, 3> foot{};
    double radius_mm = 0.0;
    std::array<std::array<double, 3>, 3> web{};
};
// packBrackets' \detail gains: "`web` as `PackBracket`'s brief; mirror pairs give mirrored webs."

/// \brief Whether chest main `pod` of `suitThrusters(suit)` has a cowl in `packBodyOutsideMm`:
///   true iff its role is `k_main_lower`, `k_main_upper`, `k_main_lower_outer` or `k_main_rear`
///   and its cowl's up interval `[c.u + 2t, min(c.u + R + g + t, suitGeometry(suit).stow_floor_up)]`
///   is at least `t = k_pack_shell_mm` long (`g = k_pack_orb_gap_mm`). False for every other role.
///   Pure.
/// \pre `suit` valid; `pod < suitThrusters(suit).size()`.
[[nodiscard]] bool packHasCowl(suit::SuitType suit, std::size_t pod);

// packShellBounds' brief: "... every bracket's tubes with their radius, every web triangle grown by
//   `k_wing_web_half_mm`, every shoulder orb's cup ball of radius `R + k_pack_orb_gap_mm +
//   k_pack_shell_mm`, each grown by `radius_mm / 4` ...; no point outside it is inside
//   `packShellOutsideMm`, `packBodyOutsideMm` or `packWingsOutsideMm`."
// packBracketsOutsideMm and packShellOutsideMm: removed from this header.

// src/unbound/animation/pack_wings.hpp
// The pack's shoulder wings and the drawn pack shell of a suit at rest, body frame (right,
// forward, up), mm: each shoulder orb's bracket tubes, the web filling its corner and a cup round
// the orb, joined to the pack body and carved by every firable rest exhaust, by the stowed guns'
// gap and by the orbs' cavities. Never flame obstacles. Pure; presentation only.

/// \brief The half thickness (mm) of a wing's web (engineering).
inline constexpr double k_wing_web_half_mm = 8.0;

/// \brief Signed value (mm, negative inside; a bound) of the shoulder wings of `suit` at `(r, f,
///   u)`.
/// \pre `suit` valid.
/// \detail `max(W, Carve)` with `W`, `Carve` as this plan's Design (tubes, web and cup per
///   bracket, `smin_{r_s / 2}`; the carve the maximum of `exhaustCarveMm(suitExhaustRays(suit),
///   p)`, `(k_stow_gap - 1 mm) - min_s weaponBoxOutsideMm(s, p)` over every solid of
///   `armLayoutStows(suit)`, and `R_i + k_pack_orb_gap_mm - |p - c_i|` over the shoulder orbs).
///   Evaluated at `(|r|, f, u)`, so mirror-symmetric. Consequences:
///   - (i) outside inside every firable column;
///   - (ii) outside within `k_stow_gap - 1 mm` of every stow solid;
///   - (iii) outside within `R + g` of a shoulder orb;
///   - every bracket's elbow, knee and foot is inside unless (i)-(iii) cut it;
///   - every point of a web triangle farther than `k_stow_gap` from every stow, outside every
///     column and every cavity, is inside.
///   `+infinity` without brackets. Pure, deterministic.
[[nodiscard]] double packWingsOutsideMm(suit::SuitType suit, double r, double f, double u);

/// \brief The drawn pack shell of `suit` at `(r, f, u)`: the pack body and the wings joined with a
///   fillet, then carved. Negative inside; a bound.
/// \pre `suit` valid.
/// \detail `max(smin_t(packBodyOutsideMm(suit, p), W(p)), Carve(p))`, `t = k_pack_shell_mm`,
///   `W`, `Carve` as `packWingsOutsideMm`'s. Consequences (i)-(iii) of `packWingsOutsideMm` hold
///   for the whole shell. The value is `min(packBodyOutsideMm, packWingsOutsideMm)` within `t / 4`
///   wherever the carve does not bind, and equals `packBodyOutsideMm` wherever the wings are far
///   (`W >= B + t`) and the carve does not bind. No point outside `packShellBounds(suit)` is
///   inside. Pure, deterministic.
[[nodiscard]] double packShellOutsideMm(suit::SuitType suit, double r, double f, double u);

/// \brief The chest orbs of `suit` drawn with a generic housing (`buildThrusterHousingMesh`), in
///   `suitThrusters` order: every orb whose `thrusterBone` is `k_chest` and whose role is `k_waist`,
///   or which is a chest main with `!packHasCowl(suit, pod)`. Pure.
/// \pre `suit` valid.
[[nodiscard]] std::vector<std::size_t> packChestHousings(suit::SuitType suit);

// src/unbound/render/mount_mesh.hpp, buildPackShellMesh: "Surface nets of `packShellOutsideMm(suit,
//   ·)` (animation/pack_wings.hpp) ..." (the rest unchanged).

// src/unbound/render/suit_mesh.hpp, buildSuitMeshes' `k_backpack` clause:
//   "base `buildPackShellMesh(suit, chest_joint)` (the pack shell: spine, cowls, socket bosses,
//   shoulder wings), then `buildThrusterHousingMesh(suit, pod, chest_joint)` for every `pod` of
//   `packChestHousings(suit)` in order, then `buildArmSocketMesh` of every `armSockets(suit)`
//   entry; armour empty". No other clause draws a stalk.
```

## Acceptance criteria

1. Every shoulder orb sits in a cup at the end of a wing (tubes plus web) that grows out of the pack's top corner. No shoulder orb is joined to the pack by bare tubes only.
2. The heavy's waist orbs each sit in a housing; no stalk tube is drawn on any suit.
3. For every suit, every vertex of the pack shell mesh and of every chest housing mesh lies outside every firable rest column: `exhaustCarveMm(suitExhaustRays(suit), v) <= k_pack_cell_mm` for the shell and `<= k_housing_cell_mm` for the housings.
4. For every suit, no pack shell vertex lies within `k_stow_gap - 1 mm - k_pack_cell_mm` of a stow solid. The clause holds by construction; the test samples it.
5. The clearance table (`buildThrusterClearance`) is bit-for-bit unchanged for every suit: the obstacle body is untouched.
6. `packHasCowl` and `packChestHousings` follow their rules on all three suits.
7. The arm ready-path residuals of 26-10-20-03/04/05 are re-measured and reported. A residual growing is reported, not fixed, and is not a merge blocker; the developer accepted it.
8. Kernel hash unchanged; all gates green, including the moved and rewritten pack tests.
9. Issue 26-10-10-03 (c) closed (the coder deletes the item; the file stays if other items remain).

## Test contract

`PackBracket::web`:
- the rule per suit (knee equal to elbow or not);
- mirror pairs mirrored.

`packHasCowl`:
- true or false per the interval rule for every chest main of every suit;
- false for `k_shoulder`, `k_waist` and the foot roles.

`packShellBounds`: no sampled point outside it is inside `packShellOutsideMm` or `packWingsOutsideMm`; it contains every web triangle and cup ball.

`packWingsOutsideMm`, sampled per suit:
- (i) on every ray of every orb, inside its column, at several distances;
- (ii) around every stow solid;
- (iii) in each shoulder cavity;
- bracket points inside where (i)-(iii) do not bind;
- web interior points inside under the same condition;
- far points outside;
- mirror symmetry.

`packShellOutsideMm` (moved tests plus new):
- the consequences above;
- equality to `packBodyOutsideMm` far from the wings and the carve;
- the existing spine, cowl and boss tests re-pointed to the new header.

`packChestHousings`: by rule per suit (the heavy includes both waist orbs; light and medium none unless a cowl-less main exists).

`buildPackShellMesh` / `buildThrusterHousingMesh` on the chest: criterion 3; closed, non-empty, unit normals, `k_primary`.

`buildSuitMeshes` `k_backpack`: the base order (shell, housings in `packChestHousings` order, sockets); no stalk on any part; left = mirrored right where applicable; determinism; the vertex cap.

Smoke: `pack_shell_smoke_test` (moved to the new header) and `tests/render_sim/pack_shell_contract_test.cc` / `pack_shell_measure_test.cc`, with their measured logs updated. The clearance-table equality (criterion 5) runs as a smoke over all suits.

Do not test: the web's thickness or the look, residual numbers as assertions.

## Playtest steps

P-REN-21 (pack shell shape; replaces its text). `tools/scene_viewer/scenes/pack_shell_a_views.sh` (the coder rewrites its header's Correct, Wrong and Over-corrected lines to this step's).
- Correct:
  - one team-colour pack on the back, joined to the body;
  - from each top corner a wing reaches out to its shoulder orb, which sits in a cup;
  - from behind each wing reads as one part with the pack (tubes and web, no bare antennae);
  - the heavy's waist orbs sit in cups that grow out of the torso's sides;
  - stowed guns lie clear of every wing.
- Wrong: an orb on bare tubes; a gun through a wing; a wing through the helmet or a resting arm; a cup covering the orb's glowing dish; holes or thin slivers in a wing.
- Over-corrected: wings as broad as the shoulders, a wing hiding the orb, a pack that reads as a cape.

P-REN-22 (pack and flames). Per suit and camera `back` and `side`: `bazel-bin/tools/scene_viewer/scene_viewer --out /tmp/unbound_sv/pack_wings/<suit>_<jet>/<camera> --suit <suit> --suit-model mesh --camera <camera> --distance 3000 --size 1280x720 --at 300` with `<jet>` one of `down` (`--do "jet:800@0"`) and `right` (`--do "jet:800@0,move:r:800@0"`, the sideways jet `body_motion_b_ski_and_flight.sh` uses).
- Correct: no flame passes through a wing, cup, housing or the pack.
- Wrong: a flame entering any of them.

## Sequencing

1. `pack_shell`: `PackBracket::web`, `packHasCowl`, `packShellBounds` covering webs and cups. `packBracketsOutsideMm` and `packShellOutsideMm` stay for now, so callers still build. Tests for the additions. One commit.
2. `animation:pack_wings`: `packWingsOutsideMm`, the new `packShellOutsideMm` (under the same name, in the new header), `packChestHousings`. Delete the old two functions from `pack_shell` and move their callers and tests (`mount_mesh` include and dep; pack tests to a new `pack_wings_test.cc` plus the moved smoke). One commit; it builds alone and changes the drawn shell.
3. `suit_mesh`: the `k_backpack` base (housings instead of stalks), the Doxygen, the suit_mesh tests; the scene script header. One commit.
4. Tester pass; re-measure the ready-path residuals for the report.

It runs after PLAN-armor-3-feet and after PLAN-armor-4-shins (shared `suit_mesh.*`). It must merge before PLAN-armor-6-chest (the breastplate meets the pack).

Hand-over notes for the orchestrator:
- 26-10-10-03 (c) closed;
- the 26-10-20-03/04/05 residuals re-measured (report);
- MAP's animation thrusters line: `pack_wings.hpp` (shoulder wings, the drawn pack shell, chest housings), and `pack_shell.hpp` no longer holds the drawn shell;
- P-REN-21's text replaced.

## Developer decision (shoulder wing)

No orb loses a firing direction for armour: every orb keeps its full exhaust set, and the firing rule is not narrowed.
Where an orb's own exhaust columns carve its wing or cup, the carve wins; a wing that holds the orb only by a remaining stem or partial cup is accepted for now.
Deeper articulation of the outer thrusters (beyond turning the orb) is out of scope here and comes with the faction armour differentiation.
So: drop the attempt to remove the shoulder orb's columns that cross its wing; keep the round-1 wings, chest housings and start-up fix; fix only what is a defect under this rule (mesh folds, a cup too thin to mesh, a part left floating with no connection at all), and keep the clearance table and kernel hash unchanged.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (the pack's own constants; one engineering web thickness).
- [x] No new dependency edge violates MAP.md; no include cycle (`pack_wings` above `thruster_firing` and `thruster_layout_check`; nothing below depends on it; `render:mount_mesh -> animation` exists).
- [x] Simulation invariants in GUIDELINES.md hold (presentation only; the clearance table and kernel hash pinned unchanged).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
