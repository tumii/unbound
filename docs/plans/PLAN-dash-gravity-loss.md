# PLAN-dash-gravity-loss: an upward dash pays the gravity loss its burn would

Status: ready
High pair: no
Backlog source: docs/backlog/NEXT--0--misc-findings-housekeeping.md
Concept sources: csvs/unbound - movement.csv rows "direction + 2x jet,dash in that direction (short burst, less energy-efficient but more punch)", "remark,jets are powerful but not overly economic, meaning you have to use terrain for good speeds/heights"; csvs/unbound - numbers - armors.csv row "energy/dash,300,800,3200".
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

The backlog line, quoted:

> * dash feels fine for the armors (will need more playtesting, but best balance yet), BUT: the upwards momentum seems not to incorporate gravity -> you gain much more by dashing upwards than you _should_ (at least from gut feeling) -> consider the amount of momentum gain against the "realistic" momentum gain if you would have jetted into that direction for that amount of energy, something seems off...

## Precondition: runs after PLAN-client-actions

Client-actions moves `step()`'s dash into the decide/apply split and renames fields (`prev.energy` → `vitals.energy` and so on). **Step 0:** on that `main`, find where the dash velocity change is applied (today `physics_world.cpp` ~1054, `new_v = new_v + dash_dir * dashImpulse(prev.suit_type)`) in both the decide and the apply/back-dated paths. Every such site changes the same way. Record the mapping in the first commit message.

## Goal

A dash buys `dash_energy_cost / k_energy_drain_per_second` seconds of jetting, delivered at once and at 90 % efficiency. Jetting upward for that long loses `g × t` to gravity. The dash skips that loss, so the heavy suit's 3.2 s burn becomes a 32 m/s vertical kick, while jetting straight up with the same energy gains about 4 m/s. Charging the dash the gravity loss along its direction makes "less energy-efficient but more punch" true in every direction, not only sideways.

## Scope

- In: `dashImpulse` takes the dash direction's vertical component and subtracts the gravity loss of the equivalent burn for upward components. Every call site passes the real direction.
- Out: dash energy cost, `k_dash_jet_efficiency`, overcharge duration, the ground projection of a grounded dash, jet physics, the tutorial course geometry.

## Current state

- `src/unbound/physics/suit.hpp`: `k_energy_drain_per_second = 1000`, `k_dash_jet_efficiency = 0.9`, `thrustAccel(t)` (`thruster_count × 975 N / mass`), `dashImpulse(t) = thrustAccel(t) × (0.9 × dash_energy_cost / 1000) s`, `dashOverchargeNs`.
- `src/unbound/physics/physics_world.cpp` ~1054–1060: `world_dir = normalized(walk_direction.xy, dir_z)`; `dash_dir` = `world_dir` projected onto the ground plane when grounded, else `world_dir`; `new_v += dash_dir * dashImpulse(prev.suit_type)`.
- The free thrust-vectoring jet branch adds gravity (`accel = gravity + dir × thrustAccel × ground_effect`), so jetting along `d` for `t` seconds changes velocity along `d` by `(thrustAccel − g × d_z) × t`, ignoring drag and ground effect.
- Today's numbers (derived, for the plan only; do not test them): straight-up dash light 5.3, medium 9.4, heavy 32.1 m/s; jetting straight up with the same energy light 2.9, medium 2.6, heavy 4.3 m/s.
- `src/unbound/physics/suit_test.cc` (`dashImpulse` relation tests), `physics_world_test.cc` (horizontal dash tests calling `dashImpulse(suit)`).
- ISSUES "Dash-energy leftovers" (b) (the heavy lunge is the developer's call) and (c) (tutorial dash wall height).

## Design

Only `physics/suit.hpp` (`dashImpulse`), the dash application sites in `physics/physics_world.cpp` (plus the apply-path site client-actions added), and the tests change. No new dependency, no wire change (velocity is already state).

Formula, with `up` the z component of the final unit `dash_dir` (after the grounded projection) and `burn = dash_energy_cost / k_energy_drain_per_second` seconds:

`dashImpulse(t, up) = max(0, k_dash_jet_efficiency × thrustAccel(t) − k_gravity × max(0, up)) × burn`

The result is applied along `dash_dir` exactly as today. Horizontal and downward dashes are unchanged. Straight up, derived: light ≈ 2.3, medium ≈ 1.5, heavy ≈ 0.7 m/s. The developer chose full gravity loss on 2026-09-26, accepting that the heavy's vertical dash becomes nearly useless. `k_gravity` comes from `physics/sim_constants.hpp`; include it in `suit.hpp` if it is not already reachable (both are in `physics`, no new edge).

### Public API sketch

```cpp
/// \brief The dash's instant velocity change along its unit direction, whose vertical component
///   is `up`: `max(0, k_dash_jet_efficiency * thrustAccel(t) - k_gravity * max(0, up)) *
///   (dash_energy_cost / k_energy_drain_per_second) s`.
/// \pre `t` valid; `-1 <= up <= 1`.
/// \detail A dash buys `dash_energy_cost / k_energy_drain_per_second` seconds of jetting and
///   delivers it at once at `k_dash_jet_efficiency`. Jetting along a direction with an upward
///   component loses `k_gravity * up` per second of it to gravity, and so does the dash
///   (developer 2026-09-26): a dash is never more effective along its direction than jetting
///   that way with the same energy. `up <= 0` gives the same value as `up == 0`; for `up > 0`
///   the value is non-increasing in `up` and never negative. Strictly increasing in dash cost
///   and in thrustAccel while positive.
[[nodiscard]] constexpr Speed dashImpulse(suit::SuitType t, double up);
```

`step()`'s Doxygen (physics_world.hpp) sentence about the dash impulse: say "`dashImpulse(suit, dash_dir.z)` along `dash_dir`".

## Acceptance criteria

1. `dashImpulse(t, up)` has the Doxygen above; the one-argument form is gone (grep empty).
2. For every suit and `up <= 0`: `dashImpulse(t, up) == dashImpulse(t, 0)`, and that equals the pre-plan value (`thrustAccel(t) × k_dash_jet_efficiency × burn`).
3. For every suit and every `up` in (0, 1]: `dashImpulse(t, up) < (thrustAccel(t) − k_gravity × up) × burn` wherever the right side is positive, and `dashImpulse` is non-increasing in `up` and `>= 0`.
4. Through `stepWorld`, an airborne dash straight up adds `dashImpulse(suit, 1)` of vertical velocity (within the same tolerance the existing horizontal dash tests use for that tick's other contributions), for every suit; a horizontal airborne dash is unchanged.
5. `tutorial_course_test` and every existing dash test stay green, or are updated by relation (report each change).
6. `bazel test //...` green after each step.

## Test contract

Names the tester may use: `dashImpulse`, `thrustAccel`, `k_dash_jet_efficiency`, `k_energy_drain_per_second`, `k_gravity`, `suit::describe(t).dash_energy_cost`. Parameterise over every suit.

- `dashImpulse` classes: `up` = −1, −0.5, 0 (all equal each other and the horizontal formula); `up` = 0.25, 0.5, 1 (strictly decreasing across these while positive, each below the jet equivalent `(thrustAccel − k_gravity × up) × burn` where that is positive); boundary `up` = 0 equals `up` = −0 and the horizontal formula; the result is never negative. The precondition violation (`|up| > 1`) is undefined and not tested.
- `stepWorld` smoke: an airborne agent at rest, dashing straight up (jet held, up thrust, the dash edge): the vertical velocity change on the dash tick is `dashImpulse(suit, 1)` plus the tick's own gravity and jet contribution, compared by the existing dash-test tolerance pattern. A 45° up-forward dash: the velocity change along the dash direction is `dashImpulse(suit, sin 45°)`.
- Do not test: any per-suit literal speed, the heavy's number, tuning of efficiency or cost.

## Playtest steps

1. Each suit, standing still in the air (hover), double-tap up. Correct: a small hop up; light the most, heavy barely. Wrong: the heavy still rockets tens of metres.
2. Each suit, horizontal dash: unchanged from today (PLAYTEST 641 still holds).
3. Tutorial "Dash over the wall" with the light suit: can you still get over it with an up-forward dash? If not, report it. The wall height is a map-editor change (ISSUES "Dash-energy leftovers" (c)), not this plan's.

## Sequencing

1. Change `dashImpulse` to the two-argument form, update every call site to pass `dash_dir.z` and every test to pass 0 where it tested a horizontal dash. Builds and passes alone.
2. Add the new relation tests and the stepWorld up-dash tests.

Touches only `physics/suit.hpp`, `physics/physics_world.{hpp,cpp}` and their tests, so it is parallel-safe with every other plan of this batch. It must not run beside PLAN-client-actions.

## Open questions

None. Developer 2026-09-26: full gravity loss.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
