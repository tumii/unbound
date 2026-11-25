# PLAN-backside-main-slide-table: the main orbs' firing slides as data

Status: ready
Pair: low (recommended: one new header-only leaf, one predicate moved, every number given; no sim, wire or thread change)
Backlog source: docs/backlog/final-backside-redesign.md (series step 8 of 9): "it is paramount that all thrusters fire at their directions (...) if there is a blocker, there are two solutions: (...) animate fireing position outwards".
Concept sources: `guidance/unbound - movement.csv` (the 26 jet directions, already in `unbound/modelling/suit/thruster_field.hpp`). No deviation or under-playtest file touches thruster fields.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

First of three plans that split `PLAN-backside-thruster-fields`'s mains part:
1. this plan: the slide table and its interpolation, as pure data in `modelling`; no reader yet;
2. `PLAN-backside-main-fields`: the widened main fields, the leg rule, every `animation` exhaust column at the slid centre;
3. the render plan (still a draft in `PLAN-backside-thruster-fields`): drawn orbs that slide with their axis.

## Goal

Some exhaust directions of the widened main fields are blocked at rest: by the stowed guns behind the back (back-up jets), by the pelvis (inward down-forward jets) or by a neighbouring orb of the same cluster. The developer decided that an orb slides before it fires in those directions: outward for down-forward jets, back along its trunk for every other jet. The distance is just enough to clear. This plan puts the measured distances and the rule that interpolates them between jets into one leaf header. The `animation` checks and the drawn orbs then share one source.

## Scope

- In:
  1. New header-only target `//unbound/modelling:thruster_slide` (`unbound/modelling/suit/thruster_slide.hpp`) with the slide table, the anchor table, `thrusterJetSlideMm` and `thrusterSlideMm`.
  2. `isMainThruster` moves from `src/unbound/render/thruster_root.hpp` to `unbound/modelling/suit/thruster_placement.hpp` (beside `isHeelThruster`), so `animation` can use the same predicate in the next plan. `render` keeps the name through a using-declaration.
- Out:
  - Any reader of the table (fields, columns, pack carve): `PLAN-backside-main-fields`.
  - Drawing the slide: the render plan.
  - Shoulder and waist fields: a later plan.

## Current state

Cited from the code at f53b7b4 and probes tf-1..tf-6.

- `unbound/modelling/suit/thruster_field.hpp`:
  - `JetDirection` (`out`, `forward`, `up` in {-1, 0, 1});
  - `k_jet_directions` (26, lexicographic, index `9(o+1) + 3(f+1) + (u+1)`, minus 1 above 13);
  - `thrusterForbiddenMask` (unchanged here).
- `unbound/modelling/suit/thruster_placement.hpp` (target `//unbound/modelling:thruster_layout`, 114 rdeps):
  - `isHeelThruster(role)`, constexpr, at line 76;
  - `thrusterBone`.
- `unbound/modelling/suit/suit_thrusters.hpp`: `suitThrusters(suit)`, a span of `ThrusterGeometry{center, radius, side, role}`, mirror pairs right then left (left `center.right` negative).
- `src/unbound/render/thruster_root.hpp:66-71`: `isMainThruster(role)`, constexpr, in `namespace unbound::render`. Readers:
  - `thruster_root.cpp:244`;
  - `entity_effects_test.cc:1000` and `thruster_root_test.cc:60,385,389`, unqualified;
  - `pack_ridge_test.cc:1426`, as `render::isMainThruster`.
- The main roots of `render::thrusterRoots` (right twins, body frame, mm; tf-1 `POD` rows, unchanged by `PLAN-backside-anvil` and `PLAN-backside-shoulder-waist-roots`):

  | suit | role | root | orb centre |
  |---|---|---|---|
  | light | main_lower | (27, -107, 1005) | (50, -170, 939) |
  | medium | main_lower | (27, -129, 1122) | (50, -200, 1021) |
  | medium | main_upper | (60, -130, 1119) | (120, -200, 1091) |
  | heavy | main_lower | (27, -137, 1188) | (50, -245, 1101) |
  | heavy | main_upper | (60, -186, 1202) | (220, -245, 1171) |
  | heavy | main_lower_outer | (60, -138, 1185) | (150, -245, 1101) |
  | heavy | main_rear | (27, -185, 1205) | (100, -350, 1161) |

## Design

All in `unbound/modelling/` plus the using-declaration in `src/unbound/render/thruster_root.hpp`.
- New target `thruster_slide`, header-only, deps `:thruster_field`, `:thruster_layout`, `:frame_offset`, `//unbound/common:fundamental_types`, `//unbound/common:suit`, `//unbound/common:units`, `//unbound/common:vec3`.
  - Edges `modelling -> modelling` and `modelling -> common` are allowed.
  - BUILD comment: `# The main orbs' firing slides (presentation only; read by animation and render).`
- No new dependency edge between modules.

### Measured (probes)

All probes are under `generated/probe/tf-<n>/`, cumulative patches.
- tf-1 and tf-2: BASE f53b7b4.
- tf-3: BASE f53b7b4.
- tf-4 to tf-6: BASE ab22b22 (main roots, orbs, stows and bodies unchanged between them).

Sanity in every round:
- `suitThrusterFieldViolations` and `suitThrusterStowViolations` are empty on every suit, through the production functions;
- today's allowed jets have no body, orb, stow or pack blocker through the probe's own check;
- each round reproduced the previous round's rows.

Rule the table was measured by:
- The exhaust column of `flameObstaclePart` (3000 mm, outlet radius plus `k_thruster_clearance_margin_mm`) runs from the slid centre `c + s`, for every main and every jet of the widened field.
- It clears:
  - the body, with legs (thigh, knee, shin, ankle, foot) ignored on down-forward jets;
  - the glutes (`render3d::seatFormOutsideMm`);
  - every stow solid;
  - every other orb and the straight trunk from its root to its centre.
- The other orbs stand where the same world exhaust puts them: firing mains at their own slide, the rest at rest. The drawn variant, with dark mains on their calm-axis slide, is clean too (tf-5 `PASS3`, `PASS4`).
- `s` is the least whole millimetre at which nothing blocks, searched in 5 mm steps refined to 1 mm. A coupled fix-up then raised two entries by 5 mm steps until the whole cluster was clean for every world direction (tf-3, tf-5):
  - medium `main_lower` (1,-1,1), from 23 to 63;
  - heavy `main_lower` (0,-1,1), from 88 to 98.
- The developer forbade three costly pairs, which therefore have no row:
  - medium `main_upper` (-1,1,-1), 139 mm, against the hip joint;
  - heavy `main_rear` (-1,1,-1), 202 mm, and (0,1,-1), 107 mm, both against the outer lower orb.
- tf-6 checked the interpolation below against the table at every jet of every main: error 0.

### The rule

- A down-forward jet (`forward == 1 && up == -1`) slides straight out, `(σ, 0, 0)`.
- Every other jet slides back along the trunk, `unit(c - a)`: `c` the orb's centre, `a` its anchor, the right twin's root above (mirrored on the left).
- Between jets the slide is the trilinear interpolation of the 27-point lattice `{-1, 0, 1}³` at `q = e / max|e_a|`. Because `q` lies on the cube's surface, the centre point never gets weight: the interpolation is bilinear on the face holding `q`, exact at every jet and continuous across edges.

### Public API sketch

`unbound/modelling/suit/thruster_placement.hpp`, beside `isHeelThruster`:

```cpp
/// \brief Whether `role` is a main thruster: `k_main_lower`, `k_main_upper`,
///   `k_main_lower_outer` or `k_main_rear`. Pure, constexpr.
[[nodiscard]] constexpr bool isMainThruster(ThrusterRole role);
```

`src/unbound/render/thruster_root.hpp`: the definition at lines 66-71 is replaced by `using unbound::isMainThruster;` inside `namespace unbound::render`. So `render::isMainThruster` and every unqualified call still compile unchanged.

`unbound/modelling/suit/thruster_slide.hpp` (new):

```cpp
// How far a main orb slides before it fires along a jet of its field, and between jets: the
// firing position moves clear of the stowed guns, the pelvis and the cluster's own orbs.
// Presentation only (never read by the simulation). Pure.
namespace unbound {
inline namespace modelling {

/// \brief One non-zero slide: the orb of `role` on `suit` firing along jet `jet` (right-twin
///   frame `(out, forward, up)`) slides `distance_mm` (measured: the least whole millimetre at
///   which its exhaust column clears the body, legs excepted on down-forward jets, the glutes,
///   the stows, the other orbs and their trunks, with the whole cluster slid for the same world
///   exhaust).
struct MainJetSlide {
    suit::SuitType suit;
    ThrusterRole role;
    JetDirection jet;
    I32 distance_mm;
};

/// \brief Every non-zero slide, by suit, role, then jet index. A (suit, role, jet) without a row
///   slides 0.
inline constexpr std::array<MainJetSlide, 28> k_main_jet_slides{{ /* table below */ }};

/// \brief Where a main role's trunk leaves the ridge at rest: the right twin's root (body frame,
///   mm), the point a slide along the trunk points away from. Equal to the `point` of the right
///   twin's `render::thrusterRoots(suit)` entry (asserted there).
struct MainSlideAnchor {
    suit::SuitType suit;
    ThrusterRole role;
    FrameOffsetMm root;
};

/// \brief The anchor of every main role of every suit, by suit then role.
inline constexpr std::array<MainSlideAnchor, 7> k_main_slide_anchors{{ /* table below */ }};

/// \brief The slide (mm, the orb's bone axes `(right, forward, up)`) of an orb of `role` on
///   `side` of `suit` firing along jet `k`.
/// \pre `suit` valid; `k < k_jet_direction_count`.
/// \detail With `g = k_jet_directions[k]`, `d` the `distance_mm` of the row of
///   `k_main_jet_slides` with this `suit`, `role` and `jet == g` (0 when there is none), and `σ =
///   -1` on `k_left`, else `+1`:
///   - `d == 0`: `(0, 0, 0)`;
///   - `g.forward == 1 && g.up == -1` (down-forward): `(σ d, 0, 0)`, straight out;
///   - otherwise: `d u` with `u = unit(c - a)`, `c` the centre of the orb of `role` on `side`
///     (`suitThrusters(suit)`), `a` the anchor of `role` (`k_main_slide_anchors`) with `right`
///     multiplied by `σ`: back along its trunk.
///   So the left twin's slide is the right twin's with `right` negated; `|slide| == d`; every
///   role without a row (`k_shoulder`, `k_waist`, the heel roles) slides 0 at every jet. A main
///   role of `suit` with a row has an anchor.
[[nodiscard]] Vec3<double> thrusterJetSlideMm(suit::SuitType suit, ThrusterRole role,
                                              ThrusterSide side, std::size_t k);

/// \brief The slide (mm, bone axes) of an orb of `role` on `side` of `suit` firing along `e`
///   (bone axes, any length).
/// \pre `suit` valid; `e` non-zero (a zero `e` is undefined).
/// \detail With `σ` as above, `e' = (σ e.x, e.y, e.z)`, `m = max(|e'.x|, |e'.y|, |e'.z|)`, `q =
///   e' / m`, the weight of lattice value `n` in {-1, 0, 1} on an axis with coordinate `q_a`
///   `w(q_a, n) = 1 - |q_a|` for `n == 0`, `|q_a|` for `n == sign(q_a)`, 0 otherwise; and
///   `S(g)` the right-side `thrusterJetSlideMm(suit, role, k_right, k)` of jet `g`: the result
///   is `R = Σ over the 26 jets g of w(q.x, g.out) w(q.y, g.forward) w(q.z, g.up) S(g)` with
///   `R.x` multiplied by `σ`. Consequences:
///   - at every positive multiple of jet `k`'s direction `(σ g.out, g.forward, g.up)` it equals
///     `thrusterJetSlideMm(suit, role, side, k)`;
///   - scale-invariant, continuous in `e`;
///   - mirror rule: `k_left` with `e` equals `k_right` with `e.x` negated, result `x` negated;
///   - the weights are non-negative and sum to 1, so the result is a convex combination of at
///     most four jet slides of one cube face; midway between two jets on a face edge (`q` with
///     one coordinate `±1/2` between them) it is their mean;
///   - zero for every role without a row.
///   Pure.
[[nodiscard]] Vec3<double> thrusterSlideMm(suit::SuitType suit, ThrusterRole role,
                                           ThrusterSide side, Vec3<double> const& e);

}  // namespace modelling
}  // namespace unbound
```

The table, verbatim (tf-5 `FINAL`; distances in mm; `(o, f, u)`):

| suit | role | jet | mm |
|---|---|---|---|
| light | main_lower | (-1,-1,1) | 68 |
| light | main_lower | (-1,1,-1) | 85 |
| light | main_lower | (0,-1,1) | 51 |
| light | main_lower | (1,-1,1) | 51 |
| medium | main_lower | (-1,-1,1) | 42 |
| medium | main_lower | (0,-1,1) | 23 |
| medium | main_lower | (1,-1,1) | 63 |
| medium | main_upper | (-1,-1,-1) | 11 |
| medium | main_upper | (-1,-1,1) | 103 |
| medium | main_upper | (-1,0,-1) | 67 |
| medium | main_upper | (0,-1,1) | 100 |
| medium | main_upper | (0,1,-1) | 15 |
| medium | main_upper | (1,-1,1) | 77 |
| heavy | main_lower | (-1,-1,1) | 45 |
| heavy | main_lower | (0,-1,1) | 98 |
| heavy | main_lower | (1,-1,1) | 90 |
| heavy | main_lower | (1,0,0) | 66 |
| heavy | main_upper | (-1,-1,-1) | 13 |
| heavy | main_upper | (-1,-1,0) | 61 |
| heavy | main_upper | (-1,-1,1) | 127 |
| heavy | main_upper | (-1,0,-1) | 77 |
| heavy | main_upper | (-1,1,-1) | 17 |
| heavy | main_upper | (0,-1,1) | 6 |
| heavy | main_lower_outer | (-1,-1,1) | 109 |
| heavy | main_lower_outer | (0,-1,1) | 42 |
| heavy | main_lower_outer | (1,-1,1) | 14 |
| heavy | main_rear | (0,-1,1) | 10 |
| heavy | main_rear | (1,1,-1) | 37 |

Anchors: the "root" column of the Current state table (right twins).

The coder computes `unit(c - a)` in `double` from the integer millimetres of `suitThrusters` and the anchor, as the probe did. The table's distances are the first whole millimetre that clears, so their margins are under 1 mm. Do not round, scale or re-derive them.

### Blast radius

| changed header | target | rdeps |
|---|---|---|
| `thruster_placement.hpp` (one constexpr function added) | `//unbound/modelling:thruster_layout` | 114 of 1617 |
| `thruster_slide.hpp` (new) | `//unbound/modelling:thruster_slide` | 0 |
| `thruster_root.hpp` (definition replaced by a using-declaration) | `//src/unbound/render:thruster_root` | 27 |

- Files: `thruster_slide.hpp` (new), `unbound/modelling/BUILD.bazel`, `thruster_placement.hpp`, `src/unbound/render/thruster_root.hpp`; tests (the tester's): `unbound/modelling/suit/thruster_slide_test.cc` with its BUILD target.
- Modules: `modelling`, plus one line in `render`.
- About 20–40 coder turns.

### Derived data

None. Nothing reads the table yet; no mesh, table, carve or disk data changes.

## Acceptance criteria

1. `//unbound/modelling:thruster_slide` exists, header-only, with the deps above. `thruster_slide.hpp` holds `MainJetSlide`, `k_main_jet_slides` (the 28 rows above, in suit, role, jet-index order), `MainSlideAnchor`, `k_main_slide_anchors` (the 7 anchors) and the two functions with the Doxygen of the sketch.
2. `isMainThruster` is defined once, in `thruster_placement.hpp`. `src/unbound/render/thruster_root.hpp` holds `using unbound::isMainThruster;` and no definition (`grep -rn "constexpr bool isMainThruster" src unbound` prints one line).
3. `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check`, `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

`isMainThruster`: true for the four main roles, false for `k_shoulder`, `k_waist`, `k_heel_outer`, `k_heel_inner`.

`k_main_jet_slides` and `k_main_slide_anchors`:
- every row's role is in `thrusterRoles(row.suit)` and is a main role;
- every distance is positive;
- no two rows share (suit, role, jet);
- every (suit, role) of a slide row has exactly one anchor;
- rows are ordered by suit, role, then jet index.

`thrusterJetSlideMm`, every suit, every role of `thrusterRoles`, both sides, every `k`:
- With a row: `|slide|` equals the row's distance within 1e-9.
  - On a down-forward jet the slide is `(σ d, 0, 0)`.
  - Otherwise it is parallel to `c - a` (the orb's centre minus its anchor mirrored to its side): the cross product is zero and the dot product positive.
- Without a row: zero.
- Left twin equals right twin with `x` negated.
- Shoulder, waist and heel roles: zero at every `k`.

`thrusterSlideMm`:
- equals `thrusterJetSlideMm` at `s · (σ g.out, g.forward, g.up)` for every jet and `s` in {0.25, 1, 7} (within 1e-9);
- midway between two edge-adjacent jets of one face it equals their mean, e.g. on the heavy `main_upper` right twin: at `(-1, -0.5, -1)` the mean of the jets (-1,-1,-1) and (-1,0,-1);
- mirror rule over a sample of non-jet directions;
- a role without a row gives zero for any `e`;
- continuity: for a sample of directions, moving `e` by 1e-6 (relative) moves the result by less than 1e-3 mm;
- `|thrusterSlideMm| <=` the largest `|thrusterJetSlideMm|` of the role, for every sampled `e`.
- Must not test the distances as literals (compare with the table rows), the zero `e` precondition, or internal weights beyond the documented midpoint rule.

Smoke: on every suit, for every main twin and every row of its role, `thrusterSlideMm` along the row's jet direction `(σ g.out, g.forward, g.up)` equals `thrusterJetSlideMm` of that jet. The plan adds no app entry point; the next plan wires it in.

## Playtest steps

None: nothing reads the table yet.

## Sequencing

1. `thruster_placement.hpp`: add `isMainThruster`. `src/unbound/render/thruster_root.hpp`: replace the definition with `using unbound::isMainThruster;`. Builds.
2. `unbound/modelling/suit/thruster_slide.hpp` and its BUILD target: tables, functions, Doxygen. Builds.
3. Run the merge-gate scripts; hand off.

No coder step touches tests or merges. Runs after `PLAN-backside-shoulder-waist-roots` lands (both touch `thruster_root.hpp`); before `PLAN-backside-main-fields`.

On landing, the orchestrator adds a line to `docs/MAP.md`'s modelling section for `thruster_slide.hpp`.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (tf-5 FINAL, tf-1 POD), and every criterion was recomputed from them.
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] The geometric premise (the table) carries probe results tf-1..tf-6, sanity passed in each; derived data: none.
- [x] No playtest step (nothing drawn); no issue IDs; no scene shot times; no "with tests" in coder steps.
- [x] No new dependency edge between modules; no cycle.
- [x] Blast radius filled in; one module plus one render line.
- [x] Simulation invariants untouched (presentation data only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
