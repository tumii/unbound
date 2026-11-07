# PLAN-hand-carry-probe: measure a lowered hand-gun carry against body, robot guns and view

Status: ready
Pair: normal (a tool only, but its geometry and ranking must be exact for the numbers to be trusted)
Backlog source: none; the developer's request and decisions are quoted in `PLAN-hand-carry-1-record.md`. The pose decision this probe serves: "a lower carry (less blocking the screen, but still visible) so we do not run into conflicts esp at extreme down angles".
Concept sources: as `PLAN-hand-carry-1-record.md`.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Feeds `PLAN-hand-carry-2-pose.md` (draft): its open question Q1 (the carry geometry) is decided from this probe's output. Independent of `PLAN-hand-carry-1-record` (disjoint files); the two can run in parallel.

## Goal

Decide the lowered carry from measurements, not guesses. While the rail, an arm-slot gun or the heavy's large gun is selected, the hand gun is to sit in a lowered carry in the chest frame.

This plan adds a tool mode, `search --carry`, that searches a small grid of carry candidates. For every suit, every hand-held gun and every look pitch, it measures each candidate's clearance against:
- the body, the thrusters and the tube stows;
- the robot-carried guns and arms;
- the right hand's comfortable reach;
- the first-person view.

It prints the ranked candidates with their worst cases. The output goes into the commit message, where the planner reads it to finish part 2. Nothing in the game changes.

## Scope

- In:
  - `tools/arm_layout/carry_probe.{hpp,cpp}` (new library `:carry_probe`).
  - A `--carry [--suit light|medium|heavy]` mode of `//tools/arm_layout:search`.
  - The run's report in the final commit message.
- Out:
  - Any change under `src/` or `unbound/`.
  - Moving the private sampling helpers of `animation/arm_layout.cpp` into a public header (follow-up).
  - The human arm's joint limits and limb overlaps in the carry: part 2 checks them with `heldArmPoseViolations`.
  - The transition paths (held -> carry, carry -> stow).
  - A lateral offset of the carry: the grid has none; part 2 may ask for one if the report shows the body as the binding obstacle.

## Current state

- `tools/arm_layout/`:
  - Libraries `:layout_search`, `:hold_search`, `:tube_search`.
  - The binary `:search` (`search_main.cpp`) selects a mode by flag (`--hold`, `--tubes`, default the layout search) and prints its usage in `usage()`.
  - The libraries use threads (`<thread>`, `<mutex>`) and are deterministic.
- The model scene (`src/unbound/animation/arm_layout.hpp`), all pure:
  - `armLayoutState(suit, p)`: view yaw pi/2, so the view is +y and up is +z.
  - `armLayoutTorso(suit, p)`: the rest skeleton at p = 0, every bone's axes the unit axes, so the chest's right is +x, forward +y and up +z. At other pitches the chest bends forward or leans back.
  - `armLayoutAim(suit, p)`: frame `(0, cos p, sin p)` from the eye `E`.
  - `armLayoutMotion(p)`.
  - `suitArmLayout(suit)`: the table's layout.
  - `armGunSet(suit, side)`: side +1 is `k_railgun`, `k_grapple` and every `k_small` weapon; side -1 is the heavy's large and medium guns.
  - `armLayoutReady(layout, suit, w, side, p, tau)` -> `ArmReadyPose{gun, joint[3], ...}` (`arm_ready_pose.hpp:39-44`); tau = 1 is the settled draw.
  - `armLayoutHang(layout, suit, w, side, p)` -> `{joint[3], gun}`.
  - `armLayoutStows(suit)`: `ArmLayoutStow{weapon, carrier, solids[2], solid_count}` at rest; carried by the chest at pitch p.
  - `k_arm_layout_pitches` (37: -89, -85..85 in 5s, 89) and `k_arm_ready_pitches` (13).
  - The sampling and distance helpers (`partSamples`, `partDistanceMm`, `segmentDistanceMm`) are private to `arm_layout.cpp` (anonymous namespace, `:129-250`).
- The hand-held side:
  - `animation/held_arm_model.hpp:85-87` `placedOn(suit, weapon, carrier)` -> `{weapons, slot}`.
  - `heldCases` (`:100-121`) enumerates the hand-held guns: per carrier class `k_side_arm`, `k_small`, `k_medium` with non-zero capacity, every weapon of those categories that `carrierTakes(c, category)`.
  - `kinematics/weapon_pose.hpp:611` `firingWeaponPose(state, aim, slot)`.
  - `animation/human_arm_pose.hpp:499` `gripPalmPoint(box, type, suit, side)`.
  - `:186` `k_hold_reach_fraction = 19/20`.
  - The right-hand reach rule is `heldArmReportFor`'s `k_reach` clause (`held_arm_model.hpp:188-191`): `m = k_hold_reach_fraction * R - |G.palm - G.forward * wristToPalm - shoulder|`, with `R = upper_arm_length + forearm_length` and `shoulder` the right shoulder of the torso. Reuse the same computation (`detail::gripTarget`, the torso's right shoulder, the suit's arm lengths) as `held_arm_model.cpp` does.
- Other geometry:
  - `animation/weapon_motion.hpp:126` `weaponPartPoses(envelope, w, spin, fold, break, carrier)`.
  - `animation/body_pose.hpp:109` `bodyPartPosesOn(state, pose, layer)` and `:161` `posedBodyPartOutsideMm(state, layer, part, p)` (signed; negative inside).
  - `modelling/suit/suit_geometry.hpp:833` `suitThrusters`.
  - `animation/skeleton_frame.hpp:223` `restPointOn`.
  - `:150` `k_utility_arm_segment_radius = 35 mm`.
- View: `configs/default.game.cfg:17` `fov_deg = 90`, a vertical field of view (`render/fov.hpp:12`: "straight into Camera3D::vertical_fov"). The playtest resolution is 1280x720, aspect 16:9.

## Design

### The candidate carry

A candidate is `CarryCandidate{drop_mm, back_mm, tilt_deg}`. For suit `S`, hand gun `w` on carrier `c` (`placedOn(S, w, c)` -> `weapons`, `slot`) and view pitch `p`:

1. `S0` = `armLayoutState(S, 0)` with `spawn.loadout.weapons = weapons` and `live.slots.current = slot`. The level held box is `H0 = firingWeaponPose(S0, armLayoutAim(S, 0), slot)`.
2. `G0 = gripPalmPoint(H0, w, S, BodySide::k_right)`.
3. The rest carry `C_rest`:
   - Rotate `H0` (centre and axes) about the axis through `G0` along +x (the rest chest's right) by `-tilt_deg`, so the muzzle drops.
   - Then translate by `(0, -back_mm, -drop_mm)`: back along the chest's forward, down along its up.
4. At pitch `p`, `C_p` is `C_rest` moved by the rigid map that takes the rest chest frame onto the chest bone of `armLayoutTorso(S, p)`. This is the same map `weaponBoxPoses` documents for stowed slots: body-relative, not along the view.

The grid (an engineering choice: wide enough to bracket a carry from just under the held pose to hip height):
- `drop_mm` in {150, 200, 250, 300, 350};
- `back_mm` in {0, 50, 100, 150, 200};
- `tilt_deg` in {20, 30, 40, 50, 60}.

That is 125 candidates. All are judged per suit and shared across suits.

### The cases a candidate is measured in

For suit `S`:
- **Hand guns**: `heldCases`' gun set (every `w` on every hand-held carrier `c` the suit has).
- **Pitches**: stage 1 uses `k_arm_ready_pitches`; stage 2 uses `k_arm_layout_pitches`.
- **Robot cases**, with `L = suitArmLayout(S)`:
  - Selected side +1: the arm slot with `k_railgun` and with every `k_small` weapon of `armGunSet(S, +1)` (not `k_grapple`, which never makes the arm slot selectable). The ready pose is `armLayoutReady(L, S, r, +1, p, tau)` for tau in {0, 0.25, 0.5, 0.75, 1}.
  - Selected side -1 (heavy only): every gun of `armGunSet(S, -1)`, the same five taus.
  - The other side's hang (heavy only): with side +1 selected, every gun of `armGunSet(S, -1)` hanging (`armLayoutHang(L, S, ., -1, p)`); with side -1 selected, `k_railgun` hanging on side +1.

### Gaps

Signed mm, positive clear, negative the penetration depth. The worst over every case is kept with the case that attains it.

- **Carry samples**:
  - Stage 2: the parts `weaponPartPoses(C_p, w, 0, 0, 0, c)`, each as its oriented box (a cylinder's or frustum's radial extents both the larger of its `x` and `y`, as `heldArmReportFor` does), sampled on a 5 x 5 grid per face, edges included.
  - Stage 1: the envelope box `C_p` alone, 3 x 3 per face.
- **Signed point-box distance**: Euclidean distance to the box surface outside, minus the depth to the nearest face inside.
- **The gaps**:
  - `body_mm`: min over carry samples and parts `B` of `posedBodyPartOutsideMm(state, BodyLayer::k_drawn, part, sample)`. `B` is the parts of `bodyPartPosesOn(S_p, armLayoutTorso(S, p), k_drawn)` without `k_upper_arm`, `k_elbow_joint`, `k_forearm` and `k_hand` (as `armFiringViolations`), with `k_backpack`, `k_head` and `k_jaw` included.
  - `orb_mm`: min of `|sample - centre| - radius` over `suitThrusters(S)` placed with `restPointOn(S, torso, thrusterBone(orb), centre)`.
  - `robot_gun_mm`: the min of two signed distances, computed both ways so that neither box can poke into the other unseen:
    - every carry sample against every part box of `weaponPartPoses(ready.gun, r, 0, 1 - tau, 0, k_arm or k_large)`;
    - every sample of those parts (5 x 5 per face; 3 x 3 in stage 1) against the carry part boxes.
  - `robot_arm_mm`: min over carry samples of the distance to the two segments `ready.joint[0]-[1]`, `[1]-[2]`, minus `k_utility_arm_segment_radius`.
  - `hang_mm`: as `robot_gun_mm` against the other side's hanging gun (`fold 1`), plus as `robot_arm_mm` against its two segments.
  - `stow_mm`: min of signed box distance from carry samples to each solid of `armLayoutStows(S)` carried by the posed chest. Skip entries whose `weapon == w` (its own stow is empty while it is carried).
  - `reach_mm`: the `k_reach` margin `m` of the right hand on `gripTarget(C_p, w, S, k_right)` from the right shoulder of `armLayoutTorso(S, p)`.
- **View**, at pitch 0 only, from `E` of `armLayoutAim(S, 0)` looking along +y with up +z, vertical FOV 90 degrees and aspect 16:9 (horizontal half-angle `atan(16/9)`):
  - `visible`: at least one sample of the carry's front half (`dot(sample - C_0.center, C_0.forward) > 0`) lies inside the frustum.
  - `screen_share`: the fraction of a 64 x 36 grid of pixel-centre rays that hit any carry part box (ray-OBB slab test).

### Ranking

Hard requirements rank before soft ones, so a candidate that fails a hard requirement can never beat one that meets it.

- **Hard per suit**: a candidate passes suit `S` when `body_mm`, `orb_mm`, `robot_gun_mm`, `robot_arm_mm`, `hang_mm`, `stow_mm` and `reach_mm` are all `>= 0` over every case of `S`.
- **Order**, compared lexicographically:
  1. Number of `(suit, gun)` pairs with a failing hard gap, ascending.
  2. Number of `(suit, gun)` pairs not `visible`, ascending.
  3. The largest `screen_share` over all `(suit, gun)`, ascending (less screen covered).
  4. The smallest hard gap over everything, descending (more margin).
  5. `(drop_mm, back_mm, tilt_deg)` ascending (deterministic tie-break).
- **Shared ranking**: over all three suits.
- **Per-suit ranking**: the same order restricted to one suit.

### Stages and expected run time

1. **Stage 1**, all 125 candidates on the coarse samples at 13 pitches. About 3 suits x about 15 guns x 13 pitches x 125 candidates x 54 samples x about 80 obstacle boxes, about 3e8 point-box distances. Expected under 15 s on one thread.
2. **Stage 2**, the 10 best candidates of stage 1's shared ranking, plus each suit's best if not among them, on the full samples at 37 pitches. Expected under 90 s on one thread.

Threads as in `hold_search.cpp` are allowed; the result must not depend on the thread count. `--suit` restricts both stages to one suit; then the shared ranking is that suit's.

### Output (stdout, the contract the planner reads)

```
carry probe: suits light medium heavy; stage 1 125 candidates (<s> s); stage 2 <n> candidates (<s> s)
shared rank 1: drop <mm> back <mm> tilt <deg>: fail <n> unseen <n> share <0.000> min <mm>
  <suit> <carrier> worst body <mm> (<weapon> pitch <p>) orb <mm> (...) gun <mm> (<weapon> vs <robot> tau <t> pitch <p>) arm <mm> (...) hang <mm> (...) stow <mm> (...) reach <mm> (...) share <0.000> visible yes|no
  ... one line per suit and hand carrier
shared rank 2..5: (same)
best light: (rank-1 line and its per-carrier lines, light only)
best medium: ...
best heavy: ...
```

Numbers are mm with one decimal; shares have three decimals. Weapon names come from `weapon::describe(w).name` and suits from `suit::name`. The exact field order above is the contract; spacing is free.

### Public API sketch

`tools/arm_layout/carry_probe.hpp`, namespace `unbound::tools`:

```cpp
/// \brief One lowered-carry candidate in the rest chest frame: the level held box turned muzzle
///   down by `tilt_deg` about the chest's right through the right-hand grip, then moved
///   `back_mm` back and `drop_mm` down.
struct CarryCandidate {
    double drop_mm = 0.0;
    double back_mm = 0.0;
    double tilt_deg = 0.0;
};

/// \brief The 125 grid candidates: drop {150, 200, 250, 300, 350} x back {0, 50, 100, 150, 200}
///   x tilt {20, 30, 40, 50, 60}, in that nesting order (drop outermost).
[[nodiscard]] std::vector<CarryCandidate> carryGrid();

/// \brief The carry box of `w` on `carrier` for `suit` at view pitch `pitch_deg` (model frame of
///   `armLayoutState`): the construction of the plan's "The candidate carry". At pitch 0 with
///   `{0, 0, 0}` it equals `firingWeaponPose` of the level held state exactly; at any pitch it is
///   that pitch's chest-carried copy of the rest carry (rigid: the same box relative to the
///   chest bone at every pitch).
/// \pre `suit` valid; `carrier` a hand-held class `suit` has (`k_side_arm`, `k_small` or
///   `k_medium`); `placedOn(suit, w, carrier)`'s precondition; `pitch_deg` in [-89, 89].
[[nodiscard]] WeaponBoxPose carryBox(suit::SuitType suit, weapon::WeaponType w,
                                     weapon::WeaponCategoryType carrier,
                                     CarryCandidate const& candidate, double pitch_deg);

/// \brief One worst gap and the case that attains it.
struct CarryWorst {
    double gap_mm = std::numeric_limits<double>::infinity();  ///< signed; < 0 penetration depth
    weapon::WeaponType weapon = weapon::WeaponType::k_none;   ///< the hand gun
    weapon::WeaponType robot = weapon::WeaponType::k_none;    ///< the robot gun, k_none if none
    double tau = 1.0;                                         ///< the robot gun's ready progress
    I32 pitch_deg = 0;
};

/// \brief The worst gaps of one candidate for one suit and one hand carrier, over that carrier's
///   guns, the given pitches and every robot case (plan "Gaps"); `visible` and `screen_share` at
///   pitch 0 (`screen_share` the largest over the guns, `visible` true only if every gun is).
struct CarryGaps {
    CarryWorst body, orb, robot_gun, robot_arm, hang, stow, reach;
    bool visible = false;
    double screen_share = 0.0;
    /// \brief The smallest of the seven hard gaps.
    [[nodiscard]] double minHardMm() const;
    /// \brief Every hard gap `>= 0`.
    [[nodiscard]] bool passes() const;
};

/// \brief `CarryGaps` of `candidate` for `suit` and `carrier` at `pitches`, on the stage-2
///   samples when `full` and on the stage-1 samples otherwise. A suit without a large carrier
///   has no side -1 cases and `hang.gap_mm` stays +infinity. Pure, deterministic.
/// \pre as `carryBox` for every gun of the carrier; every pitch in [-89, 89].
[[nodiscard]] CarryGaps carryGaps(suit::SuitType suit, weapon::WeaponCategoryType carrier,
                                  CarryCandidate const& candidate, std::span<I32 const> pitches,
                                  bool full);

/// \brief One ranked candidate: its gaps per (suit, hand carrier) and the rank keys.
struct CarryRanked {
    CarryCandidate candidate;
    std::vector<std::pair<std::pair<suit::SuitType, weapon::WeaponCategoryType>, CarryGaps>> gaps;
    int failing_pairs = 0;  ///< (suit, gun) pairs with a hard gap < 0
    int unseen_pairs = 0;   ///< (suit, gun) pairs not visible at pitch 0
    double max_share = 0.0;
    double min_hard_mm = 0.0;
};

/// \brief The two-stage probe over `suits` (plan "Stages"): stage 1 on every grid candidate,
///   stage 2 on the best 10 of stage 1 plus each suit's best; returns stage 2's candidates in
///   the shared ranking's order (plan "Ranking"). Deterministic; independent of `threads`.
/// \pre `suits` non-empty, each valid; `threads >= 1`.
[[nodiscard]] std::vector<CarryRanked> carryProbe(std::span<suit::SuitType const> suits,
                                                  int threads);

/// \brief Writes the report of the plan's "Output" for `ranked` (shared ranks 1 to 5, then the
///   best per suit of `suits`) and the two stage timings to `out`.
void printCarryReport(std::FILE* out, std::span<suit::SuitType const> suits,
                      std::span<CarryRanked const> ranked, double stage1_s, double stage2_s);
```

`search_main.cpp`: a new mode, `search --carry [--suit light|medium|heavy]`, which runs `carryProbe` (threads `std::thread::hardware_concurrency()`, at least 1) and `printCarryReport`, then returns 0. The usage line `       search --carry [--suit light|medium|heavy]` goes into `usage()`, with one sentence: "with --carry the lowered hand-gun carry candidates ranked against body, robot guns, reach and view".

### Placement

- New `cc_library` `:carry_probe` in `tools/arm_layout/BUILD.bazel`.
- Its deps are what it includes; expected:
  - `//src/unbound/animation:arm_layout`, `:arm_ready_pose`, `:body_pose`, `:held_arm_model`, `:human_arm_pose`, `:skeleton_frame`, `:weapon_motion`;
  - `//unbound/common:suit`, `:units`, `:weapon`;
  - `//unbound/game:loadout`;
  - `//unbound/kinematics:weapon_pose`;
  - `//unbound/modelling:suit`, `:weapon`;
  - `//unbound/state:agent`.
  - `scripts/unused_deps.py --check` decides the final list.
- `:search` gains `:carry_probe`.
- Tools may depend on `src/`; nothing in the game links it. No dependency rule changes.

### Blast radius

Only `tools/arm_layout` targets change: `:carry_probe` (new), `:search` (a binary, no rdeps), and new test targets. Nothing under `src/` or `unbound/` is touched, so 0 game targets rebuild beyond what the tool links.

Size: 4 files (`carry_probe.hpp`, `carry_probe.cpp`, `BUILD.bazel`, `search_main.cpp`) in 1 module. About 60 coder turns, mostly the sampling and the ranking.

### Derived data

None. No table, layout, map, hash or version changes. The run's report is a measurement, not committed data.

## Acceptance criteria

1. `bazel run //tools/arm_layout:search -- --carry` prints the report of "Output" for all three suits and exits 0. Each stage's time printed is under its expected bound (15 s and 90 s) on the coder's machine, or the coder's report says by how much it is over.
2. The final commit message of the plan contains the whole report of that run, verbatim, under a line `carry probe report:`.
3. `carryBox(suit, w, c, {0, 0, 0}, 0)` equals `firingWeaponPose` of the level held state, for every suit and hand-held gun.
4. At every pitch of `k_arm_layout_pitches`, the box of a candidate relative to the chest bone of `armLayoutTorso(suit, pitch)` is the same as at pitch 0 (rigid, body-relative).
5. `carryProbe` gives the same result with 1 and with 4 threads.
6. The ranking follows "Ranking" exactly: a candidate with fewer failing pairs ranks first whatever its share or margin.
7. `tools/run_tests.sh`, `scripts/dependency-graph.sh --check`, `python3 scripts/unused_deps.py --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

- **`carryGrid`**: 125 entries, every combination exactly once, drop outermost.
- **`carryBox`**:
  - The identity candidate at pitch 0 equals `firingWeaponPose` (criterion 3), for one gun per hand carrier per suit.
  - Rigidity over pitch (criterion 4).
  - Boundaries: `pitch_deg` -89 and 89.
  - A pure drop moves the centre by exactly `drop_mm` down along the chest's up at pitch 0, and the axes do not change.
  - A pure tilt keeps `gripPalmPoint` of the box fixed. It turns `forward` about +x by `tilt_deg`, muzzle down: the angle between the held and the carried `forward` is `tilt_deg`, their `x` components are equal, and the carried `z` is the smaller. Within 1e-6. The held box converges on the aim point, so it is not exactly level; do not assert `z == -sin(tilt)`.
- **`carryGaps`** (stage-1 samples are enough for the classes; use `--suit`-sized inputs):
  - A candidate whose box centre lands inside the chest gives `body.gap_mm < 0`, and `passes()` is false. Build it directly as a `CarryCandidate`, `tilt` 0, with `back_mm = held.y - chest.y` and `drop_mm = held.z - chest.z` (mm; `held` the level held box's centre, `chest` the chest part's centre). Take the chest part from `bodyPartPosesOn` on `armLayoutTorso(suit, 0)`, and the held box from `carryBox` with the identity candidate.
  - A candidate far below the feet (`drop_mm` 3000) gives `body`, `orb`, `robot_gun`, `robot_arm`, `stow` gaps `> 0` but `reach.gap_mm < 0` and `visible` false.
  - On light and medium, `hang.gap_mm` is +infinity.
  - The worst case's recorded `pitch_deg` is one of the given pitches, and its `weapon` belongs to the carrier's gun set.
  - `minHardMm` is the smallest of the seven.
- **Ranking** (`carryProbe` on one suit, or the ranking on crafted `CarryRanked` values if the coder exposes the comparator; the header only promises order through `carryProbe`'s result):
  - The result is sorted by the five keys.
  - It holds at least 10 entries for one suit, or every stage-1 candidate if fewer.
  - It is identical for 1 and 4 threads.
- **Smoke**: `search --carry --suit light` exits 0, and its first line starts with `carry probe:`. Tag it `manual` if it runs over 30 s.
- Do not test: which candidate wins, any gap's value, the timings.

## Playtest steps

None.

## Sequencing

1. `carry_probe.hpp` with the declarations and docs; `carry_probe.cpp` with `carryGrid` and `carryBox`; the BUILD target. Builds. Commit.
2. `carryGaps` (samples, signed box distance, segment distance, the frustum and screen-share rays). Commit.
3. `carryProbe`, the ranking and the stages, with threads; then `printCarryReport`. Commit.
4. `search_main.cpp`: the `--carry` mode and the usage line; the `:search` dep. Commit.
5. Run `tools/run_tests.sh` and the three gate scripts. Run `bazel run //tools/arm_layout:search -- --carry` and put its full stdout in the message of the final commit under `carry probe report:` (an empty commit is fine if nothing else changed).

Each step builds on its own. The plan can run in parallel with `PLAN-hand-carry-1-record` (disjoint files).

## Open questions

None.

## Out of scope / follow-ups

- `PLAN-hand-carry-2-pose`: takes the shared rank-1 candidate (or a per-suit one if the report shows no shared candidate passing) as its carry, and asks the developer if none passes.
- A public geometry helper header for `arm_layout.cpp`'s private sampling and distance functions, shared with this probe.

## Ready checklist (planner)

- [x] Every declaration in the API sketch has `\brief`, and `\pre` where real.
- [x] Every number has a source: the grid is an engineering choice stated as such; FOV 90 vertical and 16:9 come from the config and the playtest resolution; the radius and reach fraction come from the code.
- [x] Current-state claims cited from code read for this plan.
- [x] This plan is itself the probe; its search states its run time, is coarse-to-fine, and ranks hard before soft.
- [x] No playtest step; no issue IDs; no "with tests" in coder steps.
- [x] No new dependency edge outside tools.
- [x] Blast radius filled; 4 files in 1 module.
- [x] Simulation invariants untouched.
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.
