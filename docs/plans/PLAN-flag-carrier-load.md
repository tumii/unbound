# PLAN-flag-carrier-load: the carried flag's mass and air drag act on its carrier

Status: ready
High pair: no
Sequence: 6 of 12 from `polishing-and-overcharge.md` (after PLAN-flag-physics-2, which sets `k_flag_air_drag_coeff = 1e-5/mm`).
Backlog source: docs/backlog/polishing-and-overcharge.md ("model flag with mass and air drag (carrier gets this added! (Model as force dependent on movement acted by flag on carrier to not interfere with suit itself))")
Concept sources: csvs/unbound - gametypes.csv ctf row; csvs/unbound - numbers - armors.csv row "mass" (the suit masses the share is computed against). No CSV row for the flag's numbers (see PLAN-flag-physics-2).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

Carrying the flag should cost speed: a light suit feels 10 kg of cloth in the wind much more than a heavy does, which makes the carrier catchable and the suit choice matter in ctf. The suit's own tables and formulas stay untouched; the flag acts on the carrier as one external velocity correction per tick.

## Scope

- In: a pure helper computing the flag's per-tick velocity correction on its carrier; one call site in `step()`; applies exactly while `arm_item == ArmItem::k_flag`.
- Out: explosion/knockback mass share for carriers (`explosion.cpp` keeps the suit mass), grapple tether mass, HUD readout of the load, any suit table change, any state/wire change.

## Current state

- `physics/physics_world.cpp` `step()`: `new_v` is built from gravity, air drag, thrust, run/ski, then jump (`jumpImpulse`) and dash (`suit.dashImpulse()`) are layered at L~935-944, immediately followed by `Vec3<Length> new_pos = toLengthVec(prev.position) + new_v * k_physics_tick;` and the collision stages. The local `grounded` is in scope there. Suit mass: `suit.mass()` (`physics/suit.hpp`, light 100 kg).
- `physics/flag.hpp`: `k_flag_mass_kg`, `k_flag_air_drag_coeff` (acceleration form: `a = -c |v| v` on the flag's own mass).
- Client prediction runs the same `step()`, and `arm_item` is in `PlayerState` on the wire — prediction stays consistent with no protocol change.

## Design

Module: `physics` (`flag.hpp` for the pure helper — `:types`, deps already present; `physics_world.cpp` for the call).

Model: carrier (mass `M_s`) and flag (`m_f`) move as one body. The suit's own step yields a velocity change `dv = new_v - prev.velocity`. Its non-gravity part is `dv_ng = dv - g*dt` when airborne and `dv_ng = dv` when `grounded` (contact forces already cancel gravity; gravity accelerates both masses alike and must not be shared). The flag's drag force is `F_d = -m_f * c * |v| * v` with `v = prev.velocity`. The combined body's change is `(M_s * dv_ng + F_d * dt) / (M_s + m_f)`, so the correction added to `new_v` is

`delta = -(m_f / (M_s + m_f)) * (dv_ng + c * |v| * v * dt)`.

Call site: directly after the dash block and before `new_pos` is computed, guarded by `prev.arm_item == ArmItem::k_flag`. Collision response afterwards is unchanged. Rounding to fixed point happens where `step()` already rounds.

Effect sizes (for the playtester, not for tests): light at 40 m/s loses ≈ 1.45 m/s² to flag drag (16 000 mm/s² × 10/110) and 9 % of every thrust/dash/jump; heavy proportionally less.

### Public API sketch

```cpp
// physics/flag.hpp
/// \brief The velocity correction a carried flag adds to its carrier over one tick: the pair
///   moves as one body of `suit_mass + k_flag_mass_kg`, the flag contributing inertia against the
///   suit's own non-gravity velocity change and its own quadratic air drag:
///   `-(k_flag_mass_kg / (suit_mass + k_flag_mass_kg)) * (dv_non_gravity + k_flag_air_drag_coeff *
///   |velocity| * velocity * dt)`.
/// \pre `suit_mass > 0`; `dt > 0`.
/// \detail `velocity` is the carrier's velocity at the start of the tick; `dv_non_gravity` is the
///   suit's own velocity change this tick with gravity's `g * dt` removed when airborne (the caller
///   passes the full change when grounded). Zero `velocity` and zero `dv_non_gravity` give zero.
///   The result always opposes `dv_non_gravity` and `velocity`; its magnitude never exceeds
///   `|dv_non_gravity| + c |v|^2 dt`. Pure.
[[nodiscard]] Vec3<Speed> flagCarryVelocityCorrection(KilogramF64 suit_mass,
                                                      Vec3<Speed> const& velocity,
                                                      Vec3<Speed> const& dv_non_gravity,
                                                      NanosecondI64 dt);
```

## Acceptance criteria

- Two identical agents, same inputs (jet up 1 s from rest), one with `arm_item == k_flag`: the carrier's climb speed is lower by the mass share (within rounding), and free fall from rest (no input) is identical for both until drag matters.
- Level flight at equal start speed with no input: the carrier decelerates faster.
- Non-carriers are byte-identical to before (`replay_test` green without re-recording unless a fixture carries a flag).
- `suit.hpp` is not modified.

## Test contract

- `flagCarryVelocityCorrection`: zero inputs -> zero; thrust only (v = 0) -> exactly `-share * dv`; drag only (dv = 0) -> along `-v`, quadratic in `|v|` (doubling v quadruples it); light vs heavy mass -> light's is larger; direction classes (pure x, pure z, diagonal). Compare against the formula with the named constants, not literals. `\pre` violations undefined — not tested.
- `stepWorld` scenarios: the two acceptance comparisons as RELATIONS (carrier slower than non-carrier; free fall equal on the first tick). Dash while carrying: the gained speed is smaller than a non-carrier's.
- Smoke: ctf scene — grab, jet across, capture; asserts only that it completes and the carrier's top speed is below the twin's.
- Do not test: the 9 % figure, absolute speeds.

## Playtest steps

1. ctf, light suit: ski the same downhill line with and without the flag; with the flag the speed bar tops out visibly lower and jetting uphill is more sluggish. Wrong: no difference. Over-corrected: a light carrier cannot reach ~35 m/s on a route that gives 50 m/s without it.
2. Heavy: barely noticeable.

## Sequencing

1. Helper + tests.
2. Call site in `step()`; scenario tests; replay check.

## Open questions

(none)

## Ready checklist (planner)

- [x] API sketch has `\brief`, `\pre`, `\detail`.
- [x] Numbers: none new (reads PLAN-flag-physics-2's constants and the armor CSV masses).
- [x] No dependency change.
- [x] `stepWorld` pure and deterministic; correction is a function of state only.
- [x] Criteria and tests cover the "In" lines.
- [x] Open questions empty.
- Not checked: whether `grounded` at the call site already reflects this tick's support for attached (structure-face) states; treat `attached` like grounded (full `dv`).
