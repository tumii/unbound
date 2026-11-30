# PLAN-shoulder-pass-slide: shoulder flames fire when jetting straight back

Status: ready
Pair: low
Backlog source: none; developer request in the planning session: "jet flames are not drawn in first person anymore, investigate and fix (correct: if the player jets straight backwards, they see the shoulder thruster flames pointing forwards in view; currently: only works in 3rd person, not in first)"
Concept sources: guidance/unbound - armors - public summary.csv rows ",thrusters,general,"build into armor, no big backpack jetpack; main parts in legs and left/right back of the upper body, smaller thrusters distributed elsewhere"" and ",style,"thrusters are permissive features, slightly glowing when inactive, brightly when active. all main thrusters leave a visible trail."". guidance/deviation-thruster-orb-pairs.md (two orbs per CSV thruster) is untouched.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Jetting straight back (jet + back key, no up/down), the light and the medium suit light no thruster at all: no flame, no trail, no thruster light, in any camera. The defect is not first-person specific. It looks first-person specific because the player looks level in first person and down at the suit in third person, and looking down tilts the torso far enough to clear it. After this plan, jetting straight back lights both shoulder orbs of every suit at every view pitch from -40° to +20°, with their flames pointing forward, past the shoulders. That restores the backpedal read the thruster layout used to have (docs/issues/low-26-10-10-03-thruster-relocation-look.md item (a): "light and medium fire mains down and shoulders forward for the same input").

## Scope

- In: a shoulder-only "pass" slide in `unbound/modelling/suit/thruster_slide.hpp`. Between level forward and the shoulder's forward-down jet, the shoulder orb slides outward far enough that its exhaust column clears its own shoulder joint. `thrusterSlideMm` returns the larger of today's lattice slide and the pass slide for `k_shoulder`.
- In: a scene script for the art critic's stills.
- Out: the firing rule (`thrusterFiring`, the fallback split, `k_thruster_min_firing`), the obstacle rules (`isThrusterObstacle*`: the shoulder joint stays an obstacle, decided by the developer), the `k_jet_slides` rows, the mains (straight back lights no main on light or medium, before and after; not asked for), the heavy's `back_up` case (issue 26-10-10-03 (a) stays open), self_view levels (at `med`, the default, first person draws no thrusters by design, `render/self_view.hpp` `selfViewDraws`).

## Current state

- Firing: `render::thrusterPodPoses` (src/unbound/render/entity_effects.cpp) calls `thrusterFiring` (src/unbound/animation/thruster_firing.hpp) with the wanted exhaust. Jetting straight back that is world forward `(0, 1, 0)` (`thrusterDemand`: exhaust = −jet_thrust_dir). Step 2 fires the orbs whose `thrusterPodAllows` passes. With fewer than `k_thruster_min_firing` (2), step 3 splits only into heading components of share ≥ `k_thruster_split_min_share` (0.25). Straight back has one member (forward), so when every orb refuses forward, every orb is dark (doc of `thrusterFiring`, "Lit, every orb is dark exactly when ...").
- First and third person draw the same pods: renderer3d_impl.cpp calls `addThrusters` in both branches; first person only at `self_view == high` (`fp.body_effects`). `egoMotion`'s `applyLookPose` leaves the pods unchanged in this case (probe fp-flames-2: first and third rows identical for every suit and pitch).
- Cause, measured (probe fp-flames-3): backward flight leans the body back (`root_pitch` −0.183), so world forward is `(0, 0.983, −0.182)` in the shoulder orb's bone axes: 10.5° below the bone's forward. The clearance-table bit of that cell is 0 because `exhaustClearsBody` fails (`exhaustClearsPack` passes, `thrusterForbidden` is false). `flameObstaclePart` names the `k_shoulder_joint` on the orb's own side. Looking down to −40° tilts the torso forward, so world forward falls in a clear cell. The heavy clears at every pitch.
- Slide today (unbound/modelling/suit/thruster_slide.hpp): `thrusterSlideMm` interpolates the 26 jet slides on the cube face (`w(q_a, n)` weights). A shoulder's only row is jet `(0, 1, −1)`, straight out by light 1 mm, medium 28 mm, heavy 5 mm. So at tilt `t` below forward (no outward part) the shoulder slides `tan(t) · row`: medium 4.9 mm at 10°. The column needs 23 mm there (probe fp-flames-4).
- `thrusterSlideMm` readers: the firing check and the clearance table (thruster_firing.cpp `slidCenter`), the drawn orb centre (entity_effects.cpp `slewedThrusterPodPoses`), the pack carve (pack_shell.cpp `blockedOpenRays`), the layout check (thruster_layout_check.cpp, jets only, through `thrusterJetSlideMm`). Presentation only; no simulation code reads it.
- Issues: none closes. docs/issues/low-26-10-10-03-thruster-relocation-look.md (a) concerns the heavy's `back_up` and stays open.

## Design

One header, `unbound/modelling/suit/thruster_slide.hpp` (target `//unbound/modelling:thruster_slide`). No new dependency edge, no new file in a module. Data (the per-suit table) and the function sit in the same leaf header, as the existing `k_jet_slides` and `thrusterSlideMm` do.

The pass slide of a right-twin exhaust `e` (bone axes right, forward, up; the left twin passes `x` negated, as `thrusterSlideMm` already does with `σ`):

- Tilt `t = atan2(−e.z, e.y)` in degrees (the downward tilt below forward in the forward-up plane). Outward share `u = |e.x| / |e|`.
- Zero unless `e.y > 0` and `e.z < 0`.
- Profile `P(t)` per suit, from `k_shoulder_pass_slides`:
  - `0` for `t ≤ rise_from_deg`;
  - linear to `peak_mm` at `full_from_deg`;
  - `peak_mm` up to `k_shoulder_pass_fall_from_deg` (41);
  - linear down to `R` at 45, where `R` is the suit's shoulder row of `k_jet_slides` at jet `(0, 1, −1)`.
- For `t > 45` (the down face of the cube): `P = R · e.y / (−e.z)`, the same decay toward straight down as the lattice slide of that row. This keeps the result continuous at 45°.
- Fade `F(u) = clamp((0.30 − u) / (0.30 − 0.02), 0, 1)`: 1 up to 0.02, 0 from 0.30.
- Pass slide `= F(u) · P(t)`.
- `thrusterSlideMm` for `k_shoulder` returns `(σ · max(L.x, pass), 0, 0)`, where `L` is today's lattice result in the right-twin frame. For every other role it is unchanged.

Numbers (probe fp-flames-4 and fp-flames-6: the least whole-mm outward slide at which the column clears body, pack and orbs, per degree of tilt and per 0.01 of outward share):

| suit | rise_from_deg | full_from_deg | peak_mm | R (row, unchanged) | measured least, o = 0: start / peak (at t) / at 41 / at 44 |
|---|---|---|---|---|---|
| light | 10 | 16 | 24 | 1 | 11° / 24 (25–31°) / 11 / 4 |
| medium | 5 | 12 | 56 | 28 | 6° / 56 (25–31°) / 41 / 32 |
| heavy | 10 | 16 | 37 | 5 | 11° / 37 (26–31°) / 20 / 9 |

- The fade's ends come from the least slide by share: the least slide over all tilts, divided by the suit's peak, falls to 0 at share 0.13 on light and heavy, and to 0.14 at share 0.20 on the medium. F lies above every measured point. The tightest measured point is the medium at share 0.01: F = 1 against 54/56. The tightest above share 0.02 is the medium at 0.20: F = 0.37 against 0.14 needed.
- Engineering choice: one fade for all three suits. Light and heavy get more slide than they need between shares 0.05 and 0.3 (measured clear, probe fp-flames-7).
- Every number above lives in `thruster_slide.hpp` as the named constants of the API sketch.

Why max with the lattice: at every jet the result stays the jet's measured slide (the pass is 0 at `(0, 1, 0)`, equals `R` at `(0, 1, −1)`, and is faded to 0 at every jet with an outward part). Directions today's slide already clears keep at least that slide.

### Public API sketch

```cpp
/// \brief A shoulder orb's outward pass slide between level forward and its forward-down jet, by
///   suit (`shoulderPassSlideMm`): the least slide at which its exhaust column clears its own
///   shoulder joint, the pack and the other orbs at rest, rounded up to a profile.
struct ShoulderPassSlide {
    suit::SuitType suit;
    double rise_from_deg;  ///< tilt below forward (degrees) up to which the pass is 0
    double full_from_deg;  ///< tilt from which the pass is `peak_mm`; > rise_from_deg
    I32 peak_mm;           ///< the pass on the plateau, mm, > 0
};

/// \brief One row per suit, light, medium, heavy: {10, 16, 24}, {5, 12, 56}, {10, 16, 37}.
inline constexpr std::array<ShoulderPassSlide, 3> k_shoulder_pass_slides{...};

/// \brief Tilt (degrees) up to which the pass holds `peak_mm`; from here it falls linearly to the
///   suit's forward-down row distance at 45 degrees.
inline constexpr double k_shoulder_pass_fall_from_deg = 41.0;

/// \brief Outward share `|e.x| / |e|` up to which the pass is not faded, and from which it is 0.
inline constexpr double k_shoulder_pass_fade_from_share = 0.02;
inline constexpr double k_shoulder_pass_fade_to_share = 0.3;

/// \brief The outward pass slide (mm, >= 0) of a shoulder orb of `suit` firing along `e`, in the
///   right twin's bone axes `(right, forward, up)`, any length.
/// \pre `suit` valid; `e` finite and non-zero (zero `e` is undefined).
/// \detail With `t = atan2(-e.z, e.y)` in degrees, `u = |e.x| / |e|`, the suit's row of
///   `k_shoulder_pass_slides` (`a = rise_from_deg`, `b = full_from_deg`, `p = peak_mm`), `R` the
///   `distance_mm` of the suit's `k_jet_slides` row for `k_shoulder` at jet `(0, 1, -1)` and
///   `f = k_shoulder_pass_fall_from_deg`:
///   - 0 when `e.y <= 0` or `e.z >= 0`;
///   - otherwise `F(u) * P(t)` with
///     `F(u) = clamp((k_shoulder_pass_fade_to_share - u) /
///             (k_shoulder_pass_fade_to_share - k_shoulder_pass_fade_from_share), 0, 1)` and
///     `P(t) = p * clamp((t - a) / (b - a), 0, 1)` for `t <= f`,
///     `p + (R - p) * (t - f) / (45 - f)` for `f < t <= 45`,
///     `R * e.y / (-e.z)` for `t > 45`.
///   Consequences: 0 for `t <= a`; `p` for `b <= t <= f` and `u <= 0.02`; `R` at `t == 45`,
///   `u <= 0.02`; 0 for `u >= 0.3`; even in `e.x`; scale-invariant; continuous in `e` (at
///   `t == 45` both pieces give `F(u) * R`; toward straight down and toward forward it tends to 0);
///   non-decreasing in `t` on `[a, b]` and non-increasing in `u` at fixed `t`. Pure.
[[nodiscard]] inline double shoulderPassSlideMm(suit::SuitType suit, Vec3<double> const& e);

/// \brief (doc change, signature unchanged) The slide (mm, bone axes) of an orb of `role` on
///   `side` of `suit` firing along `e` (bone axes, any length).
/// \pre `suit` valid; `e` non-zero (a zero `e` is undefined).
/// \detail ... existing lattice definition `R` unchanged ...; then for `role == k_shoulder`,
///   `R.x` (right-twin frame, before the `σ` multiplication) is replaced by
///   `max(R.x, shoulderPassSlideMm(suit, (σ e.x, e.y, e.z)))`. Consequences, replacing the
///   current list where they differ:
///   - at every positive multiple of jet `k`'s direction it still equals
///     `thrusterJetSlideMm(suit, role, side, k)` (the pass is 0 at `(0, 1, 0)`, equals the row at
///     `(0, 1, -1)` and is 0 at every jet with an outward part);
///   - scale-invariant, continuous in `e`, mirror rule as before;
///   - for `k_shoulder` the result is `(σ s, 0, 0)` with `s >= 0`, and `s >=` both the lattice
///     value and the pass; its length never exceeds `max(longest jet slide of the role,
///     peak_mm of the suit)`; for every other role the result is the lattice value, so it never
///     exceeds that role's longest jet slide;
///   - zero exactly where it was before: a shoulder's slide is non-zero exactly when
///     `e.y > 0 && e.z < 0 && |e.x| < max(|e.y|, |e.z|)`.
///   Pure.
[[nodiscard]] inline Vec3<double> thrusterSlideMm(suit::SuitType suit, ThrusterRole role,
                                                  ThrusterSide side, Vec3<double> const& e);
```

Implementation note for the coder (verified as compiling and correct by probe fp-flames-7, BASE c572026): the body of `shoulderPassSlideMm` up to the `t > 45` branch, which this plan adds. Look up the suit's row of `k_shoulder_pass_slides` and the `k_jet_slides` row `{suit, k_shoulder, {0, 1, -1}}` with a loop each, as `thrusterJetSlideMm` does. Add `#include <numbers>` for `std::numbers::pi`. In `thrusterSlideMm`, insert the `max` just before `result.x *= sigma;`, using the local `ex` (= `sigma * e.x`) already defined there.

### Blast radius

- `//unbound/modelling:thruster_slide` (header only): 81 dependents (`bazel query 'rdeps(//..., //unbound/modelling:thruster_slide)'`). Every edit is inside this header and keeps its API (additions only, the `thrusterSlideMm` signature unchanged), so it is one step.
- New file: `tools/scene_viewer/scenes/thruster_shoulder_pass_a_jet_back.sh` (no dependents).
- Size: 2 changed files, 1 module plus a scene script, about 20–40 coder turns.

### Derived data

- Clearance tables (`buildThrusterClearance`): built at start-up from `thrusterSlideMm`, so they follow automatically; nothing is stored.
- Pack carve (`pack_shell.cpp` `blockedOpenRays`): it carves along every open cell whose column clears the body from the slid centre, so the larger shoulder slides can add cut rays near the shoulders. Built at start-up and in scope: the stills below show it. No relation test fails on it: probe fp-flames-7 ran //unbound/modelling/..., //src/unbound/animation/... and //src/unbound/render/... plus the flight tuck smoke. 221 tests, 220 pass. The only failure is the planned contract change below. spine_foot_test passed in 123 s with the rule, against 145 s without it.
- Drawn orb position: a shoulder orb firing 12–41° below forward now stands up to 24 / 56 / 37 mm further out (light / medium / heavy). Intended.
- `k_jet_slides`, `k_trunk_slide_anchors`, layout-check tables (jets only): unchanged. Kernel hash, snapshot version, wire: untouched (presentation only).
- Relation test with a changed margin: `ThrusterSlideMm.NeverLongerThanTheRolesLongestJetSlide` (unbound/modelling/suit/thruster_slide_test.cc:413) fails as written for the six shoulder orbs: light 13.4 vs 1, medium 31.2 vs 28, heavy 20.6 vs 5 at its sample directions (probe fp-flames-5). The tester changes its bound to the new contract (the role's longest jet slide, or the suit's `peak_mm` for `k_shoulder`, whichever is larger).

## Acceptance criteria

- `unbound/modelling/suit/thruster_slide.hpp` declares `ShoulderPassSlide`, `k_shoulder_pass_slides`, `k_shoulder_pass_fall_from_deg`, `k_shoulder_pass_fade_from_share`, `k_shoulder_pass_fade_to_share` and `shoulderPassSlideMm` with the values and doc of the API sketch. `thrusterSlideMm`'s doc states the shoulder `max` and the consequences listed above.
- For every suit, both shoulder orbs, at rest: along every `e = normalized(±o, cos t, −sin t)` with `o` in [0, 0.4] and `t` in [0°, 45°], the exhaust from `center + thrusterSlideMm(...)` clears the body (`exhaustClearsBody`), the pack (`exhaustClearsPack`) and every other orb (`flameClearsOrb`, the other orbs slid for the same `e`). Measured 0 failures in 7421 directions per orb, probe fp-flames-7.
- Through `stepWorld`, `resolveBodyMotion` and `render::thrusterPodPoses`, an airborne agent jetting straight back (jet held, back held, no up/down) fires both shoulder orbs on light, medium and heavy at view pitch −40°, −15°, 0° and +20°, with the third-person motion and with `applyLookPose` of it. Measured 2 lit shoulders in all 24 cases, probe fp-flames-7. Before the change: 0 on light at 0° and +20°, 0 on medium at −15°, 0° and +20°.
- `thrusterSlideMm` for every role other than `k_shoulder` is bit-for-bit unchanged (the existing thruster_slide_test cases other than `NeverLongerThanTheRolesLongestJetSlide` pass unchanged).
- `tools/run_tests.sh` is green.

## Test contract

`shoulderPassSlideMm(suit, e)`, each suit:
- Zero classes: `e.y <= 0` (e.g. `(0, 0, −1)`, `(0, −1, −0.2)`); `e.z >= 0` (`(0, 1, 0)`, `(0, 1, 0.3)`); `u >= 0.3` (`(0.32, 1, −0.5)` normalised share ≥ 0.3); `t` one degree below the suit's `rise_from_deg` with `u = 0`.
- Plateau: `t` in [`full_from_deg`, 41] with `u <= 0.02` equals the suit's `peak_mm` (a relation to the table, not a literal).
- At `t = 45`, `u = 0`: equals the suit's `k_jet_slides` shoulder row at `(0, 1, −1)`.
- Boundaries: `u` at 0.02 − 1e-6 and 0.02 + 1e-3 (full vs. slightly faded); `u` at 0.3 − 1e-3 (> 0) and 0.3 + 1e-6 (0); `t` at 45 ± 1e-6 (equal within 1e-3 mm: continuity across the two pieces, also with `u = 0.1`).
- Relations: even in `e.x`; scale-invariant (`e` and `3.7 e`); non-decreasing in `t` across [rise_from_deg, full_from_deg] at `u = 0`; non-increasing in `u` at fixed `t` = 25°; never above the suit's `peak_mm`.
- Precondition: zero `e` is undefined; not tested.

`thrusterSlideMm` (existing tests stay, except as noted):
- Jet equality, mirror rule, continuity, exact-zero region: unchanged expectations, now also covering the shoulder pass.
- `NeverLongerThanTheRolesLongestJetSlide`: bound becomes `max(longest jet slide of the role, peak_mm of the suit if role == k_shoulder)`.
- Shoulder: result is `(σ s, 0, 0)`, with `s` = `max(lattice, shoulderPassSlideMm(suit, (σ e.x, e.y, e.z)))`. The lattice part is checked through the jet-weight definition the existing tests use, or simply `s >= shoulderPassSlideMm(...)` with equality where the pass exceeds `tan(t) · R` (for example medium, `e = (0, cos 20°, −sin 20°)`).

Relation (src/unbound/animation, beside thruster_firing_test): the clearance sweep of the second acceptance criterion, with every exhaust clear. Use the public `exhaustClearsBody`, `exhaustClearsPack`, `flameClearsOrb` and `isThrusterOrbObstacle`, with `t` in 0.25° steps and `o` in 0.01 steps.

Smoke (src/unbound/app, modelled on `flight_tuck_smoke_test`): the third acceptance criterion. Per suit and view pitch: 1.2 s of `stepWorld` with `jet_held`, `move_back`, free heading, energy refilled each tick and `resolveBodyMotion` every 10 ms. Then call `render::thrusterPodPoses` with the clearance table of the drawn tuck step. Assert that both `k_shoulder` pods fire, for the motion and for `applyLookPose(motion, pitch)`.

Do not test: the table's literal numbers (24/56/37, 10/16, 5/12, 41, 0.02, 0.3) beyond the relations above, exact slide values at arbitrary tilts, which mains fire, or pack mesh vertex counts.

## Playtest steps

P-REN-137 Shoulder flames when jetting straight back. Stills: `tools/scene_viewer/scenes/thruster_shoulder_pass_a_jet_back.sh`. `./play`, graphics `self_view = high`, `suit_model = mesh`, flat map, each suit (light, medium, heavy), each faction.
1. First person, look level, hold jet and back (no up/down) until moving back fast.
   - Correct: two flames enter the view from the left and right edges, pointing forward past the shoulders.
   - Wrong: no flame at all.
   - Over-corrected: a flame crossing the screen centre or the crosshair.
2. Same, looking 20° up and 40° down.
   - Correct: flames in every case.
3. Third person (chase camera), level look, same input.
   - Correct: both shoulder orbs lit, flames forward along the arms' outside, clear of the shoulder balls.
   - Wrong: a flame through a shoulder ball.
   - Over-corrected: the orb visibly far from the shoulder, its trunk stretched.
4. From the side at 3 m, release back, then press it again.
   - Correct: the shoulder orbs move out a few centimetres as they turn forward, and back as they turn up or down.
   - Wrong: an orb jumping.
5. Look at the pack's upper corners above the shoulders.
   - Wrong: a new notch or hole that was not there before.

## Sequencing

1. `unbound/modelling/suit/thruster_slide.hpp`: add the constants, `ShoulderPassSlide` table and `shoulderPassSlideMm` (with the `t > 45` piece), add the `max` in `thrusterSlideMm`, and update both docs as in the API sketch. Builds on its own. `//unbound/modelling:thruster_slide_test` then fails only `NeverLongerThanTheRolesLongestJetSlide`, which the tester updates.
2. `tools/scene_viewer/scenes/thruster_shoulder_pass_a_jet_back.sh`, in the style of `thruster_slew_a_reversal.sh` (header comment with Correct / Wrong, `set -euo pipefail`, runs the built binary only). Per suit light / medium / heavy, team 0:
   - `--map flat --spawn-xy 0,0 --suit <suit> --suit-model mesh --self-view high --size 1280x720 --do "jet:1500@0,thrust_z:u:300@0,move:b:1500@0,look:0,0@0" --at 700,1000,1300`;
   - once with `--camera first` and once with `--camera third`;
   - output `<out>/<suit>_<camera>/`, default out `generated/sv/shoulder-pass-slide/thruster_shoulder_pass_a_jet_back`.
   - Shot times are multiples of 10 ms. The `move` grammar takes `f|b|l|r` (tools/scene_viewer/scene_script.cpp).

Disjoint from other plans unless one edits thruster_slide.hpp; check `docs/plans/` for one that does before running in parallel.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric premises carry probe results: generated/probe/fp-flames-2 (BASE 42a02f6), fp-flames-3 (BASE 42a02f6), fp-flames-4, fp-flames-6 and fp-flames-7 (BASE c572026); sanity lines passed.
- [x] Playtest ID P-REN-137 free; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge; no include cycle.
- [x] Blast radius filled in; the shared-header edit is a single API-stable step; the plan fits the size limit.
- [x] Simulation invariants untouched (presentation only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
