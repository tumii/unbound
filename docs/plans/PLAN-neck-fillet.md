# PLAN-neck-fillet: the neck widens into the shoulders (VF-14)

Status: ready
Pair: art-ultra
Backlog source: docs/backlog/improve-visual-fidelity-body-modelling.md: "transition from upper body to neck looks highly unnatural, see screenshot_20261116_084409.png ; shall be more human-like (gradual) transition".
Concept sources: none (no guidance row describes the drawn neck; no deviation file touches it).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

**Starts only after `PLAN-look-neck-hip-mechanism` is merged** (it calls `lookNeckPitch`). If `git grep -n lookNeckPitch unbound/kinematics/look_rig.hpp` finds nothing, stop and report.

## Goal

Seen from the front or back, the neck shall widen into the shoulders instead of standing as a plain post on a flat slab. Each mesh suit of every faction gets one fillet per side at the neck's base, fixed to the chest, running down toward the shoulder. The fillet is cut by the space the helmet sweeps through, so the head never enters it at any look. Drawn only: the box model, the simulation and every clearance rule stay as they are.

Developer decisions (2026-11-17): rigid on the chest; all three factions; side fillets and nothing else, after two probes showed that a slope rising up the neck, a ball at the neck's base and any flare in front of the neck do not fit under the moving helmet.

## Scope

- In:
  - A new leaf `render/neck_form` (header, source, target): the fillet's shape, the helmet's sweep, the form's solid and bounds.
  - The yoke's base carries the form: `buildUndersuitPartMesh` (DEEP, MERC) and the CORE skin (`coreSkinOutsideMm`, `buildCoreSkinPartMesh`, `coreMuscleReachMm`).
  - The Doxygen clause of `buildSuitMeshes` that bounds the anatomy base (`render/suit_mesh.hpp`).
  - A shot script `generated/sv/neck-fillet/shots.sh` and its pictures.
- Out (non-goals and follow-ups):
  - The neck post itself, the front and the back of the neck (the chin and the helmet's back sweep there), the yoke's slab edges.
  - `suitBody`, `BodyProportions`, joint limits, holds, thruster and stow rules: nothing of the box model changes (decision 18 of the runway).
  - The mannequin (non-mesh) suit model.
  - No new test of yours; tests are the tester's.

## Current state

Read from the code at `92e9d6d`.

- `unbound/modelling/suit/body.hpp`, `buildCoreBody`: the neck is a capsule of `neck_radius` (55 / 65 / 85 mm, light / medium / heavy) from `j[k_neck]` to `j[k_head]` on bone `k_neck`; the yoke is a tapered box on the chest bone, top half width `yoke_half.right` (80 / 95 / 120), bottom half width `yoke_bottom_half_right` (175 / 215 / 260), top at `yoke_bottom_up + 2 * yoke_half.up` (1520 / 1670 / 1824), centred `yoke_forward` (-40 / -50 / -60) behind the neck's axis.
- The visible neck is a stub between the yoke's top and `chin_up` (1550 / 1720 / 1890): 30 / 50 / 66 mm.
- `render/suit_mesh.cpp`, `partMesh`: `k_neck` and `k_yoke` have no armour in any style; their base is filled by `buildSuitMeshes` from `buildUndersuitPartMesh` (`render/anatomy_mesh.hpp`) or, on the grown CORE skin, `buildCoreSkinPartMesh` (`render/core_muscle.hpp`). So one form serves all three factions.
- The seat form is the pattern to follow: `render/seat_form.hpp` (shape, solid, bounds), united into the pelvis in `anatomy_mesh.cpp` (`buildUndersuitPartMesh`, the `seated` branch: smooth minimum and bounds) and in `core_muscle.cpp` (`coreSkinOutsideMm` at line 225, the reach at 310, the bounds at 356).
- `unbound/modelling/suit/anatomy.hpp`: `helmetShellOutsideMm(suit, right, forward, up)` is the drawn helmet shell in the body frame at rest.
- `render/core_beard` builds its strands at start-up from the skins by the drape rule (no checked-in table of positions), so it follows a changed yoke skin by itself.
- `render` already depends on `//unbound/kinematics:look_rig` (two targets in `src/unbound/render/BUILD.bazel`).

## Design

One module (`src/unbound/render`), one new leaf, two builders extended. New edges: `:neck_form -> //unbound/kinematics:look_rig`, `//unbound/modelling:anatomy`, `//unbound/modelling:suit`; `:anatomy_mesh -> :neck_form`; `:core_muscle -> :neck_form`. No thread, config, key, wire, map or simulation change.

### The form

Per side one round cone (a capsule with two radii), in the body frame at rest, mm, with `r = neck_radius`, `T` the yoke's top, `w = shoulder_half_width`:

| End | right | forward | up | radius |
|---|---|---|---|---|
| `a` (at the neck) | `1.05 r` | `-0.25 r` | `T - 0.15 r` | `0.5 r` |
| `b` (toward the shoulder) | `0.6 w` | `yoke_forward` | `shoulder_up` | `0.35 r` |

Both ends lie inside the core yoke, so the form stands off it by at most its own radius.

The helmet's sweep at a point is the least value of the drawn helmet shell over every head pitch from `k_look_neck_up_limit_deg` up to `k_look_neck_down_limit_deg` down in steps of 1 degree, the neck pitched by `lookNeckPitch`. The form is the cone with everything nearer than 6 mm to that sweep cut away (a smooth maximum, 10 mm). The yoke's base is the smooth minimum (20 mm) of its solid and the form.

Because the sweep reads the look rig's constants, the form follows them: it is valid with today's limits and with the look-down series' (probe below), and nothing here has to be re-made when `PLAN-look-down-numbers` lands.

### Numbers and their sources

All engineering values, fixed by probe `generated/probe/neck-form-3/` (BASE `92e9d6d`, three sanity lines held, no fixes), which built exactly this form:

| Measure | light | medium | heavy |
|---|---|---|---|
| Rise beside the neck above the yoke's top (mm) | 16 | 20 | 26 |
| Volume added per side (cm^3) | 42 | 65 | 100 |
| Least distance of the added volume to the helmet shell, today's limits / series' limits (mm) | 7.2 / 7.2 | 4.7 / 8.8 | 4.9 / 9.0 |
| Reach past the drawn yoke and chest (mm) | 8.5 | 1.7 | 0.0 |
| Utility-arm socket gap (mm) | 78 | 107 | 79 |
| Nearest chest thruster orb gap (mm) | 157 | 197 | 234 |
| Deepest point in a firable exhaust column (mm, negative = outside) | -20 | -22 | -74 |
| Outermost `right` above shoulder height, against a raised arm's inner side (mm) | 116 of 127 | 168 of 175 | 168 of 184 |

Front-view outline, highest body point above the yoke's top per 10 mm of `right` from the neck's surface outward (light, today then with the form): `-4 -8 -12 -20 -24 -28` becomes `16 12 4 -8 -16 -24`; from there outward unchanged. The step from the neck post to the shoulder (40 mm on the light) becomes a step of 20 mm and a slope.

Why nothing more (probes `generated/probe/neck-form-1/`, `neck-form-2/`, same BASE): within 40 mm of the mirror plane behind the neck the helmet's back comes down to the yoke's top at the look-up limit; in front of the neck the chin sweeps 40 to 75 mm below the yoke's top at the steepest look down; a ball of 1.15 neck radii about the neck joint is 13 / 17 / 31 mm inside the helmet at a level look.

### Public API sketch

New file `src/unbound/render/neck_form.hpp`, namespace `unbound::render3d` (as `seat_form.hpp`):

```cpp
// The neck form: one fillet per side at the neck's base, fixed to the chest, so the neck widens
// into the shoulders. Drawn only: the yoke's base is meshed as the smooth union of its solid with
// the form. The form is cut by the space the helmet sweeps through over the look rig's head
// range. The box model of the suit does not hold it. Pure.

/// \brief The fillet's radius at the neck and toward the shoulder, in neck radii (engineering).
inline constexpr double k_neck_fillet_radius_share = 0.5;
inline constexpr double k_neck_fillet_end_radius_share = 0.35;
/// \brief Where the fillet's neck end lies: `right` and behind the neck's axis in neck radii,
///   and below the yoke's top in neck radii (engineering).
inline constexpr double k_neck_fillet_out_share = 1.05;
inline constexpr double k_neck_fillet_back_share = 0.25;
inline constexpr double k_neck_fillet_sink_share = 0.15;
/// \brief The `right` of the fillet's shoulder end as a share of `shoulder_half_width`
///   (engineering).
inline constexpr double k_neck_fillet_reach_share = 0.6;
/// \brief The distance (mm) the form keeps from the helmet's sweep, and the width (mm) of the
///   smooth maximum that cuts it (engineering).
inline constexpr double k_neck_fillet_gap_mm = 6.0;
inline constexpr double k_neck_fillet_cut_round_mm = 10.0;
/// \brief The width (mm) of the smooth union that joins the form to the yoke (engineering).
inline constexpr double k_neck_fillet_blend_mm = 20.0;
/// \brief The head pitch step (degrees) of the helmet's sweep.
inline constexpr double k_neck_sweep_step_deg = 1.0;
/// \brief The least distance (mm) a yoke base vertex of the form keeps from the drawn helmet
///   shell at every head pitch of the look rig's range (engineering; measured 4.7).
inline constexpr double k_neck_fillet_clear_mm = 2.0;

/// \brief The right fillet of a suit: a round cone from `a` (radius `radius_a`) to `b` (radius
///   `radius_b`), body frame `(right, forward, up)` at rest, mm. The left is its mirror in `right`.
struct NeckFillet {
    std::array<double, 3> a{};
    std::array<double, 3> b{};
    double radius_a = 0.0;
    double radius_b = 0.0;
};

/// \brief The right fillet of `suit`.
/// \pre `suit` valid.
/// \detail With `p` the suit's body proportions, `r = p.neck_radius`, `T = p.yoke_bottom_up + 2 *
///   p.yoke_half.up`: `a = (k_neck_fillet_out_share r, -k_neck_fillet_back_share r, T -
///   k_neck_fillet_sink_share r)`, `radius_a = k_neck_fillet_radius_share r`; `b =
///   (k_neck_fillet_reach_share p.shoulder_half_width, p.yoke_forward, p.shoulder_up)`, `radius_b
///   = k_neck_fillet_end_radius_share r`. Both `a` and `b` lie inside the core yoke
///   (`bodyPartOutsideMm` of the `k_yoke` part of `suitCoreBody(suit)` negative); `radius_a >
///   radius_b`; every size grows from the light to the heavy. Pure, deterministic.
[[nodiscard]] NeckFillet neckFillet(suit::SuitType suit);

/// \brief The rest-frame point of the head bone that lies at body point `(right, forward, up)`
///   (mm, body frame at rest, chest unmoved) when the head is pitched by `head_pitch` (radians,
///   positive up, relative to the chest) and the neck by `lookNeckPitch(head_pitch)`.
/// \pre `suit` valid; finite input.
/// \detail With `N`, `H` the rest joints of `k_neck` and `k_head`, `L = H.up - N.up`, `n =
///   lookNeckPitch(head_pitch)`, `O = N + (0, -sin(n) L, cos(n) L)` (the posed head joint), `d =
///   point - O`: the result is `H + (d.right, d . (0, cos θ, sin θ), d . (0, -sin θ, cos θ))`,
///   `θ = head_pitch`. The inverse of how `torsoSkeletonPose` carries a head point for a motion
///   with that head pitch and neck pitch and nothing else (a test ties the two to 1e-6 mm). At
///   `head_pitch == 0` the point itself. Pure.
[[nodiscard]] std::array<double, 3> neckHeadRestPoint(suit::SuitType suit, double right,
                                                      double forward, double up,
                                                      double head_pitch);

/// \brief How far body-frame point `(right, forward, up)` lies outside the drawn helmet shell at
///   the head pitch that brings the shell nearest: the least `helmetShellOutsideMm(suit,
///   neckHeadRestPoint(suit, ·, θ))` over `θ = k_look_neck_up_limit_deg - i *
///   k_neck_sweep_step_deg` degrees, `i = 0, 1, ...` while `θ >= -k_look_neck_down_limit_deg`,
///   and `θ = -k_look_neck_down_limit_deg` itself. Negative where the helmet passes. Never above
///   `helmetShellOutsideMm(suit, ·)` at the point itself (the level look is one of the pitches).
///   Even in `right`. Pure.
/// \pre `suit` valid; finite point.
[[nodiscard]] double helmetSweepOutsideMm(suit::SuitType suit, double right, double forward,
                                          double up);

/// \brief Signed value (mm, negative inside) of both fillets of `suit` cut by the helmet's sweep,
///   at body-frame point `(right, forward, up)`.
/// \pre `suit` valid; finite point.
/// \detail With `C` the exact distance to the round cone `neckFillet(suit)` at `(|right|,
///   forward, up)`: when `C >= 2 k_neck_fillet_blend_mm` the value is `C` (the sweep is not
///   evaluated); otherwise `smax(C, k_neck_fillet_gap_mm - helmetSweepOutsideMm(suit, ·),
///   k_neck_fillet_cut_round_mm)`, `smax(f, g, k) = max(f, g) + max(k - |f - g|, 0)² / (4 k)`.
///   So: never below `C` (the solid lies inside the cones); every point with a value `<= 0` has
///   `helmetSweepOutsideMm >= k_neck_fillet_gap_mm`; even in `right`. Pure.
[[nodiscard]] double neckFormOutsideMm(suit::SuitType suit, double right, double forward,
                                       double up);

/// \brief The axis-aligned box both fillets lie in: `low`, `high` as `(right, forward, up)`,
///   symmetric in `right`: the two cone ends plus and minus their radii, joined with the mirror.
struct NeckFormBounds {
    std::array<double, 3> low{};
    std::array<double, 3> high{};
};

/// \brief The bounds of both fillets of `suit`. Every point with `neckFormOutsideMm <= 0` lies in
///   them. Pure.
/// \pre `suit` valid.
[[nodiscard]] NeckFormBounds neckFormBounds(suit::SuitType suit);
```

The round cone's distance (internal to `neck_form.cpp`; the function the probe ran):

```cpp
double roundCone(V const& p, V const& a, V const& b, double r1, double r2) {
    V const ba = sub(b, a);
    double const l2 = dotv(ba, ba);
    double const rr = r1 - r2;
    double const a2 = l2 - (rr * rr);
    double const il2 = 1.0 / l2;
    V const pa = sub(p, a);
    double const y = dotv(pa, ba);
    double const z = y - l2;
    V const q = sub(mul(pa, l2), mul(ba, y));
    double const x2 = dotv(q, q);
    double const y2 = y * y * l2;
    double const z2 = z * z * l2;
    double const k = sgn(rr) * rr * rr * x2;
    if (sgn(z) * a2 * z2 > k) return (std::sqrt(x2 + z2) * il2) - r2;
    if (sgn(y) * a2 * y2 < k) return (std::sqrt(x2 + y2) * il2) - r1;
    return ((std::sqrt(x2 * a2 * il2) + (y * rr)) * il2) - r1;
}
```

Changed Doxygen, signatures unchanged:

- `render/anatomy_mesh.hpp`, `buildUndersuitPartMesh`: beside the pelvis sentence add: "On `k_yoke` the meshed value is `smin(undersuitOutsideMm(suit, part_index, ·), neckFormOutsideMm(suit, ·), k_neck_fillet_blend_mm)` (render/neck_form.hpp) and the bounds also hold `neckFormBounds(suit)`, grown and rounded the same way: the yoke carries the neck fillets. Every other part is as stated."
- `render/core_muscle.hpp`, `coreSkinOutsideMm`: "On the `k_yoke` part the value is `smin` of the above with `neckFormOutsideMm(suit, ·)` by `k_neck_fillet_blend_mm`: the skin carries the neck fillets." `coreMuscleReachMm`: "for `k_yoke` also `k_neck_fillet_radius_share * neck_radius + k_neck_fillet_blend_mm / 4`, when larger" (the form stands off the yoke by at most its radius, the union by a quarter of the blend). `buildCoreSkinPartMesh`: the bounds on `k_yoke` also hold `neckFormBounds(suit)`.
- `render/suit_mesh.hpp`, `buildSuitMeshes`, the anatomy-base clause: after the pelvis exception add: "and `k_yoke`, whose base carries the neck fillets: every vertex of it lies within one cell of the drawn part or of the form (`neckFormOutsideMm`, render/neck_form.hpp) grown by `k_neck_fillet_blend_mm / 4`. A yoke base vertex of the form (one with `neckFormOutsideMm <= k_neck_fillet_blend_mm / 4`) keeps at least `k_neck_fillet_clear_mm` to the drawn helmet shell at every head pitch of the look rig's range, on every style." In the CORE skin clause the yoke's bound follows from the changed `coreMuscleReachMm`.

### Blast radius

`bazel query 'rdeps(//..., <target>)'`, counted at `92e9d6d`:

| Target | Dependents |
|---|---|
| `//src/unbound/render:anatomy_mesh` | 49 |
| `//src/unbound/render:core_muscle` | 42 |
| `//src/unbound/render:suit_mesh` | 38 |

All inside `render` and its tests. The new leaf is added first; the two builders are each one step.
Expected size: 8 files (2 new, `BUILD.bazel`, `anatomy_mesh.{hpp,cpp}`, `core_muscle.{hpp,cpp}`, `suit_mesh.hpp`) plus the shot script, 1 module, about 70 coder turns.

### Derived data

- The start-up meshes of the yoke (every faction, every suit) and the CORE beard's strands change; both are built at start-up, nothing is checked in.
- No kernel hash, snapshot version, hold table, joint-limit table or STATUS version block reads the drawn yoke.
- Screenshot baselines that show the neck: the orchestrator's usual refresh.

## Acceptance criteria

Each holds for the light, the medium and the heavy, and for the CORE, DEEP and MERC styles where a style is named.

- `tools/run_tests.sh` passes; `core_beard_test`, `seat_form_test`, the suit mesh tests and the thruster and pack tests pass without a relaxed bound (if one fails, report it: the form is not supposed to reach it).
- `neckFillet(suit)` gives the table of "The form" from the suit's proportions; both ends are inside the core yoke.
- Every point with `neckFormOutsideMm <= 0` has `helmetSweepOutsideMm >= k_neck_fillet_gap_mm`.
- The yoke's base of every style has vertices more than 8 mm above the yoke's top at `right` between 1.0 and 1.3 neck radii (the fillet is there), and none above the yoke's top by more than 2 mm within 0.6 neck radii of the mirror plane behind the neck's axis that the base without the form does not have (nothing is added behind the neck).
- A yoke base vertex of the form keeps at least `k_neck_fillet_clear_mm` to the drawn helmet shell at every head pitch from the look-up to the look-down limit in half-degree steps.
- No yoke base vertex of the form lies inside a firable rest exhaust column (`exhaustCarveMm(suitExhaustRays(suit), v) <= 0`), within 5 mm of an `armSockets(suit)` ball, or within 15 mm of a chest thruster orb.
- No part other than the yoke has a changed base or armour: for every part index but the yoke's, `buildSuitMeshes` returns what it returned before, vertex for vertex (the reviewer reads the diff: only the `k_yoke` branches are added).
- `generated/sv/neck-fillet/shots.sh` exists, follows `generated/sv/seat-form/shots.sh` in form (its header states views, correct, wrong, over-corrected), and its pictures are in `generated/sv/neck-fillet/before/` and `after/`: per faction and suit, shaded and clay, 1280x720: `front` and `back` at neck height, `quarter` from front, beside and above (the backlog screenshot's angle), each at a level look, and `quarter` again at the steepest look up and the steepest look down.
- The Doxygen of every declaration in the API sketch and the three changed clauses are in the headers as sketched.
- `scripts/dependency-graph.sh --check` and `python3 scripts/unused_deps.py --check` pass with the new edges.

## Test contract

"Every suit" is light, medium, heavy; "every style" CORE, DEEP, MERC. Positions to 1e-6 mm unless stated.

- `neckFillet`: the relations of its Doxygen from the suit's proportions and the constants (not literal millimetres); ends inside the core yoke; `radius_a > radius_b`; sizes grow from light to heavy.
- `neckHeadRestPoint`: `head_pitch == 0` returns the point; classes `head_pitch > 0`, `< 0` (the neck pitches) and at both limits. Tie: for a point rigid in the head, `torsoSkeletonPose` of a state at the origin facing `(1, 0, 0)` with `BodyMotion{.head_pitch, .neck_pitch = lookNeckPitch(head_pitch)}` places it where `neckHeadRestPoint` of that place returns the rest point (body frame as `armLayoutState` gives it; 1e-6 mm). Distances between two points are preserved.
- `helmetSweepOutsideMm`: at most `helmetShellOutsideMm` at the same point; even in `right`; negative at the rest position of the chin's underside and at that point carried to the look-down limit; positive 300 mm to the side of the head joint; equal to the least of `helmetShellOutsideMm(neckHeadRestPoint(·, θ))` over the documented pitch list (recomputed by the test).
- `neckFormOutsideMm`: never below the round cone's distance (the test recomputes the cone from `neckFillet`); a value `<= 0` implies `helmetSweepOutsideMm >= k_neck_fillet_gap_mm` over a 4 mm lattice of `neckFormBounds`; even in `right`; negative somewhere (the form is not cut away entirely) on every suit; every point with a value `<= 0` inside `neckFormBounds`; beyond `2 k_neck_fillet_blend_mm` from the cone the value is the cone's distance.
- `buildUndersuitPartMesh`, `buildCoreSkinPartMesh` on the yoke, every suit: closed, non-empty, deterministic (as today); the rise and nothing-behind-the-neck criteria above; every vertex within one cell of the smooth union's surface; every other part index gives the mesh it gave without the form (compare against a build of the plain solid where the test can state it, otherwise the existing per-part bounds).
- `coreMuscleReachMm(suit, k_yoke)`: at least the form's radius plus a quarter of the blend; still strictly increasing from light to heavy.
- `buildSuitMeshes`, every suit and style: the yoke clause as sketched (within one cell of the drawn part or of the form grown by a quarter of the blend); the helmet clearance, exhaust column, socket and orb criteria on the yoke's form vertices.
- Smoke: `core_beard_test`'s standing-heavy case and one new end-to-end case: for every suit and style, `buildSuitMeshes` then every yoke base vertex against the drawn helmet shell at head pitches from limit to limit in half-degree steps (form vertices keep `k_neck_fillet_clear_mm`; other vertices are not asserted, today's yoke touches the shell at the steepest look down).
- Must not be tested: the constants' values; millimetre positions of the fillet; rise, volume or clearance figures of the probe table; `roundCone` or any other internal directly; anything about the look (the art-critic's).

## Playtest steps

One step, the next free `P-REN-<NN>` (101 when this was written; 100 is claimed by `PLAN-buckler-emitter`):

- Scene viewer or the game, suit model `mesh`, each faction, each suit, no gun: look at the neck from the front, from behind and from above the shoulder, at a level look, looking fully up and fully down.
- Correct: from the neck's sides a short slope runs down onto the shoulders; the neck no longer stands as a post on a flat step; nothing touches the helmet at any look; the back and the front of the neck look as before.
- Wrong: a lump or horn beside the neck; a visible notch where the helmet's sweep cut the form; the helmet or chin entering the form; a seam between the fillet and the yoke; the CORE beard lying in or floating off the changed skin.
- Over-corrected: the shoulders read as a collar or pads, or the neck disappears.

## Sequencing

Each step builds and leaves `tools/run_tests.sh` green on its own. Before step 1 run `generated/sv/seat-form/shots.sh`-style shots for the `before` pictures (step 4's script, written first, is the tool).

1. `src/unbound/render/neck_form.hpp`, `neck_form.cpp`, the `neck_form` target in `src/unbound/render/BUILD.bazel` (deps: `//unbound/common:suit`, `//unbound/common:units`, `//unbound/kinematics:look_rig`, `//unbound/modelling:anatomy`, `//unbound/modelling:body_solid`, `//unbound/modelling:suit`). No user yet.
2. `anatomy_mesh.hpp`, `anatomy_mesh.cpp` (+ dep `:neck_form`): the `k_yoke` branch beside the pelvis one (value and bounds). DEEP and MERC now show the fillet.
3. `core_muscle.hpp`, `core_muscle.cpp` (+ dep `:neck_form`): `coreSkinOutsideMm`, the reach and the bounds on `k_yoke`. `suit_mesh.hpp`: the clause. CORE now shows it.
4. `generated/sv/neck-fillet/shots.sh`, the `before` pictures from the commit before step 2 and the `after` pictures.

Shares `anatomy_mesh` and `core_muscle` with any other body-form plan: not side by side with one. Independent of `PLAN-joint-limits-neck` and `PLAN-look-down-numbers` (the form follows the look rig's constants by itself).

## Out of scope / follow-ups

- A neck that rises into the shoulders needs room the helmet does not leave on these proportions: a longer neck or lower shoulders in the box model. Parked with the box-model adaptation after the VF series (runway decision 18).
- Ridges flanking the helmet from its half width outward (free room there): offered to the developer, not chosen.
- Not established by the probes: the arms against the fillet in the throw's raised pose and the hand carry (the fillet ends 7 to 16 mm inside a vertical arm's inner side); the look itself (the prober cannot render); the neck mail's plate size on the fillet (ISSUE 26-11-16-10 covers the neck's ring).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers (the rise criterion of 8 mm against measured 16 / 20 / 26; the clearance of 2 mm against measured 4.7).
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] Geometric premises carry probe results with passed sanity lines (`neck-form-1` to `-3`); derived data is listed.
- [x] The playtest ID is the next free one; the issue named exists; no "with tests" in coder steps.
- [x] New dependency edges named; `render` already depends on the look rig; no include cycle (`neck_form` is a leaf).
- [x] Blast radius filled in; the plan fits the size limit.
- [x] Simulation invariants hold (drawn only).
- [x] Acceptance criteria hold for every suit and style they quantify over, at 720p for the shots.
- [x] Open questions empty.
