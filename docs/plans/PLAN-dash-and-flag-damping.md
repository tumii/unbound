# PLAN-dash-and-flag-damping: stronger light and medium dashes, upward dashes that lift, a sturdier flag

Status: ready
Pair: normal (two small sim rules change; not `low`, which excludes sim changes)
Backlog source: docs/backlog/playtest-findings-11-04.md, "gameplay tuning":
> - dash for light/med too weak -> maybe also weaken upwards FULL compensation of gravity loss (upwards dashes bring very little lift atm) => half the loss upwards, more percent push (let's do 60/70/80 percent as starting point + write the constants in the plan for fast tuning iterations when playtesting)
> - flag should get more dampening again (0.2 and 0.1 too low, but cancellation of plane is good -> do 0.8 in ground 0.4 in flight next (plus write in the plan where those constants are for playtest tuning fast iterations))

Developer decisions (planning session):
- "60/70/80 percent" is the dash's **energy cost as a share of the suit's pool** (light/medium/heavy): 600 of 1000, 1400 of 2000, 3200 of 4000 (heavy unchanged, "its impulse is fine"). `k_dash_jet_efficiency` stays 0.9. Every suit then affords exactly one dash from a full pool; the light's two-dash pool is given up on purpose.
- "Half the loss upwards" applies to **every suit**, through one named constant.
- Flag: **more damping**, i.e. smaller push shares: planted **0.05**, flying **0.1** (the "0.8 / 0.4" in the draft is withdrawn). The planted cone rule stays.
- The draft's third item (impulse payload 3:1 and the conc'd flag landing next to its carrier) is **parked**, see "Out of scope / follow-ups".

Concept sources:
- `guidance/unbound - numbers - armors.csv` rows `,energy,1000,2000,4000`, `,energy-regen [per s],500,750,1000`, `,energy/dash,300,800,3200`, `,mass [kg],100,300,700`, `,#thrusters,2,4,8`.
- `guidance/unbound - movement.csv` row `,direction + 2x jet,"dash in that direction (short burst, less energy-efficient but more punch)"`.
- `guidance/under-playtest-dash-energy.md` (code 500/1300/3200 under tuning). This plan changes that to 600/1400/3200; the file is human-owned, the developer updates it (see "Out of scope / follow-ups").
- No CSV row gives the flag's push shares; no deviation file covers them.

## Goal

Light and medium dashes buy more speed per press. An upward dash gives real lift for every suit instead of losing almost all of it to gravity. Blasts and rounds push a flag about half as hard as today, so it no longer gets thrown around. All five knobs are named constants in three headers, so the developer can tune them between playtest rounds without reading code.

## Scope

- In:
  1. `dash_energy_cost` light 500 -> 600, medium 1300 -> 1400 (heavy stays 3200).
  2. New `k_dash_gravity_loss_share = 0.5`: an upward dash loses `k_dash_gravity_loss_share * k_gravity * up * burn` instead of `k_gravity * up * burn`.
  3. `k_flag_impulse_scale` 0.2 -> 0.1, `k_planted_flag_impulse_scale` 0.1 -> 0.05.
  4. Doxygen of the touched constants, of `dashImpulse` and of the suit table updated to the new rules; tests that break because they pinned the old contract retargeted as relations.
- Out:
  - Impulse payload push factor (3:1), conc'd-flag drop distance (parked; follow-ups).
  - `k_dash_jet_efficiency` (stays 0.9), dash overcharge rule, energy pools, regen, thrust.
  - Tutorial map geometry (`maps/tutorial_source/gen_tutorial.py`): no edit, see the gate in step 3.
  - `guidance/`, `docs/STATUS.md`, `docs/PLAYTEST.md` (human- or orchestrator-owned).

## Current state

- `unbound/common/suit/suits.hpp` (`//unbound/common:suit`): `k_suits` rows carry `dash_energy_cost` 500 / 1300 / 3200 with `energy` 1000 / 2000 / 4000, `energy_regen_per_second` 500 / 750 / 1000, `mass` 100 / 300 / 700 kg, `thruster_count` 2 / 4 / 8. A static_assert next to the table checks `0 < dash_energy_cost <= energy` and that the dash's share of the pool rises strictly light < medium < heavy (`a.dash_energy_cost * b.energy < b.dash_energy_cost * a.energy`). The table's Doxygen ends "so the light affords more, weaker dashes per full pool than the heavy".
- `unbound/kinematics/suit.hpp` (`//unbound/kinematics:suit`): `k_dash_jet_efficiency = 0.9`, `thrustAccel(t) = thruster_count * 975 N / mass`, `dashImpulse(t, up)` = `lossless = k_dash_jet_efficiency * thrustAccel(t) * burn`, `burn = dash_energy_cost / k_energy_drain_per_second` s (`k_energy_drain_per_second = 1000`); for `up > 0` returns `max(0, lossless - k_gravity * up * burn)`. A static_assert checks the level dash rises strictly light < medium < heavy. `dashOverchargeNs(t) = dash_energy_cost * 1e9 / energy_regen_per_second` ns (floored).
- `dashImpulse` is applied in `src/unbound/physics/agent_drive.cpp` `applyDashes` (`dash_dir * dashImpulse(suit, dash_dir.z)`), the cost in `vitals_step.cpp` and gated in `agent_drive.cpp` / `action_gate.cpp`. They all read the table and the function, so none changes.
- `unbound/game/flag.hpp` (`//unbound/game:flag`): `k_flag_impulse_scale = 0.2` (flying flag: `applyExplosionForce` via `flagBlastVelocityDelta`, the round pair pass in `projectile.cpp`, shockwave parts in `shockwave.cpp`), `k_planted_flag_impulse_scale = 0.1` (planted flag: `plantedFlagBlastVelocityDelta`, shockwave planted push). `plantedFlagBlastVelocityDelta` scales the flying delta by `k_planted_flag_impulse_scale / k_flag_impulse_scale` (`flag_hit_volume.cpp:125`). The 10 degree cone (`k_flag_unearth_min_elevation`) is unchanged.
- `k_flag_conc_speed_mm_s` (conc'd drop) does not read either share; the thrown flag's speed (`flagThrowSpeed`) neither.
- Readers that update by themselves: `render/hud_bar_values.cpp` (energy-bar dash marks at `k * cost / energy`), `game/loadout_stats.cpp` (shows `dash_energy_cost`), `tools/info_stats` (prints cost, `dashImpulse(t, 0)`, `dashOverchargeNs`; the info page is built from it).
- STATUS: "Jet with ground effect, dash, jump, air drag and overcharge: rules and numbers in the physics headers and the suit rows" (no numbers to rewrite); version block `k_kernel_identity_hash` (the kernel identity scenario contains dashes and two flag stands).
- Issues: none closed. Related, untouched: `low-26-11-03-06-retune-coupled-tests` (impulse retune, parked item), `low-26-10-27-12-pipe-dash-leftovers` (tutorial pipe).

## Design

Values and one formula term; no new file, no new dependency edge, no wire or snapshot-layout change (dash cost, shares and the gravity share are compiled constants, not serialized).

### Numbers

| Knob | File (target, dependents of 1208) | Old | New | Source |
|---|---|---|---|---|
| `dash_energy_cost` light | `unbound/common/suit/suits.hpp` (`//unbound/common:suit`, 887) | 500 | 600 | developer: 60 % of 1000 |
| `dash_energy_cost` medium | same | 1300 | 1400 | developer: 70 % of 2000 |
| `dash_energy_cost` heavy | same | 3200 | 3200 | developer: 80 % of 4000, "fine" |
| `k_dash_gravity_loss_share` (new) | `unbound/kinematics/suit.hpp` (`//unbound/kinematics:suit`, 397) | (1, implicit) | 0.5 | developer: "half the loss upwards" |
| `k_dash_jet_efficiency` | same | 0.9 | 0.9 | unchanged |
| `k_flag_impulse_scale` | `unbound/game/flag.hpp` (`//unbound/game:flag`, 540) | 0.2 | 0.1 | developer |
| `k_planted_flag_impulse_scale` | same | 0.1 | 0.05 | developer |

This table is the playtest tuning sheet: edit the value in the named file and rebuild (`./play` rebuilds). The rebuild size per file is in the second column.

Derived dash values, recomputed from the rule (`thrustAccel` light 19.5, medium 13.0, heavy 11.143 m/s^2; `k_gravity` 9.81 m/s^2; burn = cost / 1000 s):

| Suit | burn old -> new | level `dashImpulse(t,0)` old -> new | straight up `dashImpulse(t,1)` old -> new | 45 deg up `dashImpulse(t,0.7071)` old -> new | `dashOverchargeNs` old -> new |
|---|---|---|---|---|---|
| light | 0.5 -> 0.6 s | 8.78 -> 10.53 m/s | 3.87 -> 7.59 m/s | 5.31 -> 8.45 m/s | 1.0 -> 1.2 s |
| medium | 1.3 -> 1.4 s | 15.21 -> 16.38 m/s | 2.46 -> 9.51 m/s | 6.19 -> 11.52 m/s | 1.733 -> 1.867 s |
| heavy | 3.2 s | 32.09 m/s (same) | 0.70 -> 16.40 m/s | 9.90 -> 20.99 m/s | 3.2 s (same) |

Consequences the coder and tester rely on:
- Level dash still strictly light < medium < heavy (10.53 < 16.38 < 32.09): the static_assert holds.
- Share of the pool 0.6 < 0.7 < 0.8: the table's static_assert holds. `energy / dash_energy_cost` (integer) is 1 for every suit: **one dash per full pool for every suit**. The suit table's sentence "so the light affords more, weaker dashes per full pool than the heavy" is false and goes.
- `k_dash_jet_efficiency * thrustAccel(t) > k_gravity * k_dash_gravity_loss_share` for every suit (17.55, 11.70, 10.03 > 4.905 m/s^2): `dashImpulse(t, up)` is strictly positive on `[-1, 1]` for the shipped table (the `max(0, ...)` clamp stays for other tables).
- A level dash is still below jetting the same energy (0.9 < 1). An upward dash now **exceeds** jetting the same energy along its direction (`(thrustAccel - k_gravity * up) * burn`) exactly when `k_dash_gravity_loss_share * k_gravity * up > (1 - k_dash_jet_efficiency) * thrustAccel(t)`, i.e. `up > (1 - k_dash_jet_efficiency) * thrustAccel(t) / (k_dash_gravity_loss_share * k_gravity)`: up > 0.398 (light, 23.4 deg), 0.265 (medium, 15.4 deg), 0.227 (heavy, 13.1 deg). The Doxygen promise "never more effective along its direction than jetting" therefore goes; the level promise stays.

Flag shares: the planted/flying ratio stays 0.5, so `plantedFlagBlastVelocityDelta`'s rule ("`k_planted_flag_impulse_scale / k_flag_impulse_scale` times the flying delta") and its tests are untouched. Every flag push halves. For example, at a blast's centre a disc (4000 N·s on the 10 kg flag) gives a flying flag 40 m/s (was 80) and a planted one 20 m/s (was 40); an explosive grenade (600 N·s) gives 6 and 3 m/s (were 12 and 6).

### Public API sketch

`unbound/kinematics/suit.hpp`, after `k_dash_jet_efficiency`:

```cpp
/// \brief Share of gravity's pull over the dash's burn that an upward dash loses (the upward
///   tuning knob of the dash): 0.5. Jetting upward for the same energy loses all of it, so above
///   a suit-dependent steepness an upward dash adds more along its direction than jetting would.
/// \detail In [0, 1]: 0 makes an upward dash as strong as a level one, 1 makes it lose what jetting
///   loses. Read only by `dashImpulse`.
inline constexpr double k_dash_gravity_loss_share = 0.5;
```

`dashImpulse` (signature unchanged), new Doxygen:

```cpp
/// \brief The dash's instant velocity change along its unit direction, whose vertical component
///   is `up`: `max(0, k_dash_jet_efficiency * thrustAccel(t) - k_dash_gravity_loss_share *
///   k_gravity * max(0, up)) * (dash_energy_cost / k_energy_drain_per_second) s`.
/// \pre `t` valid; `-1 <= up <= 1`. Values outside are undefined (not checked).
/// \detail A dash buys `burn = dash_energy_cost / k_energy_drain_per_second` seconds of jetting
///   and delivers it at once at `k_dash_jet_efficiency`. Classes of `up`:
///   - `up <= 0` (level or downward): exactly `dashImpulse(t, 0)`, the lossless value; it is
///     below what jetting the same energy adds (`thrustAccel(t) * burn`), since
///     `k_dash_jet_efficiency < 1`.
///   - `up > 0`: the lossless value minus `k_dash_gravity_loss_share * k_gravity * up * burn`,
///     clamped at 0; non-increasing in `up`, strictly decreasing while positive, never negative.
///     Because the dash loses only a share of gravity, it may exceed jetting the same energy
///     along that direction (`(thrustAccel(t) - k_gravity * up) * burn`); it does so exactly when
///     `k_dash_gravity_loss_share * k_gravity * up > (1 - k_dash_jet_efficiency) * thrustAccel(t)`.
///   Strictly increasing in dash cost and in thrustAccel while positive. For the shipped suit
///   table the value is positive for every `up` in [-1, 1], and `dashImpulse(t, 0)` is strictly
///   increasing light < medium < heavy (static_assert below): one dash of a heavier suit is the
///   stronger burst.
[[nodiscard]] constexpr Speed dashImpulse(suit::SuitType t, double up);
```

`unbound/common/suit/suits.hpp`, the `k_suits` Doxygen's last sentence becomes:

```cpp
///   ... The dash's share of the pool rises strictly from light to medium to heavy
///   (`a.dash_energy_cost * b.energy < b.dash_energy_cost * a.energy` for each lighter a before
///   heavier b): the light's dash costs the smallest part of its pool.
```

and the `dash_energy_cost` rows read 600, 1400, 3200 (no inline comments; the share is in the doc sentence above).

`unbound/game/flag.hpp`:

```cpp
/// \brief Share of the velocity change a projectile, a blast or a shockwave part would give a
///   free body of the flag's mass that a FLYING flag receives: 0.1. Read by `applyExplosionForce`,
///   `resolveProjectileCollisions` (pair pass) and `applyShockwavePushes` (free flag rounds).
inline constexpr double k_flag_impulse_scale = 0.1;
/// \brief Share of the velocity change a blast or a shockwave part would give a free body of the
///   flag's mass that a PLANTED (`k_dropped`) flag receives: 0.05, below the flying share, so a
///   flag stuck in the ground is sturdier. Read by `plantedFlagBlastVelocityDelta` and
///   `applyShockwavePushes` (planted flags).
inline constexpr double k_planted_flag_impulse_scale = 0.05;
```

`static_assert(0.0 < k_planted_flag_impulse_scale && k_planted_flag_impulse_scale < k_flag_impulse_scale && k_flag_impulse_scale <= 1.0, "...")` is added under them (the documented ordering, made a compile-time invariant).

### Blast radius

| Header | Target | Dependents (of 1208) | Change |
|---|---|---|---|
| `unbound/game/flag.hpp` | `//unbound/game:flag` | 540 | two values, Doxygen, one static_assert |
| `unbound/common/suit/suits.hpp` | `//unbound/common:suit` | 887 | two row values, one doc sentence |
| `unbound/kinematics/suit.hpp` | `//unbound/kinematics:suit` | 397 | one constant, one term, Doxygen |

All three are shared headers, but the edits are value and API-stable (no signature changes), and each one is a step of its own. Expected size: 3 headers plus about 5 test files retargeted (`physics/suit_test.cc`, `common/suit/suits_test.cc`, `physics/vitals_step_test.cc`, `physics/kernel_identity_test.cc`, and any flag test that pins a magnitude), 3 modules (`common`, `kinematics`, `game`), about 40 coder turns, dominated by three full rebuilds.

### Derived data

- Kernel identity hash (`physics/kernel_identity_test.cc`): the scenario dashes, so step 2 and step 3 change it, and step 1 may (if a blast reaches a flag). Re-pin in the step that fails it; the commit message names the change ("flag push shares halved", "dash cost 60/70/80 % of pool", "upward dash loses half of gravity"). The orchestrator copies the final hash into STATUS's version block.
- Snapshot version: unchanged (no serialized field). Replays recorded before the change replay differently (sim rule change); dev builds only, nothing to migrate.
- Info page stats (`tools/info_stats`, `info_stats_reference`): regenerated from the headers at build; `info_stats_test` compares two readers of the same headers, so it stays green.
- HUD energy-bar dash marks: derived from the table (light one mark at 60 % instead of two at 50/100 %, medium one at 70 %, heavy one at 80 %).
- Relation tests the new values must satisfy, with current margin:
  - `//src/unbound/tutorial:map_test` `TutorialMapPhysicsTest.EverySuitDashesAcrossThePipeHole` (forward + jet + dash, `up` about 0.707): every suit's dash along that direction grows (light 5.31 -> 8.45, medium 6.19 -> 11.52, heavy 9.90 -> 20.99 m/s). It is green today; its landing margin (how far short of plan fraction 1.0 the dash lands) **could not be measured during planning** (the planner sandbox cannot build a modified tree). An overshoot past the pipe's end is the risk, so this test is the gate of step 3.
  - `TutorialMapPhysicsTest.ALightRiderWithoutADashFallsIntoThePipeHole`: does not dash; unaffected.
  - `RingInputsTest.*` (tutorial bots): input-only, no physics; unaffected.
  - `StepDashEnergyTest.EverySuitDashesWhatAFullPoolAffordsThenIsRefusedThenRegenerates`: setup `energy - affordable*cost + regen_tick < cost` holds with `affordable = 1` (light 405 < 600, medium 607 < 1400, heavy 810 < 3200).

## Acceptance criteria

1. `unbound/game/flag.hpp`: `k_flag_impulse_scale == 0.1`, `k_planted_flag_impulse_scale == 0.05`, the static_assert `0 < planted < flying <= 1` present; Doxygen states 0.1 and 0.05.
2. `unbound/common/suit/suits.hpp`: `dash_energy_cost` rows 600, 1400, 3200; the table Doxygen no longer claims the light affords more dashes per pool.
3. `unbound/kinematics/suit.hpp`: `k_dash_gravity_loss_share == 0.5` with the Doxygen above; `dashImpulse`'s upward term is `k_dash_gravity_loss_share * k_gravity * up * burn`; its Doxygen matches the sketch (no "never more effective than jetting" claim for `up > 0`).
4. No other production file changes (`git diff --stat main` lists only the three headers and test files).
5. `tools/run_tests.sh` green, including `//src/unbound/tutorial:map_test` unchanged in its assertions.
6. `kernel_identity_test` re-pinned; the commits that re-pin it name the rule change in their message.
7. Every retargeted test asserts a relation to the named constants or table fields, never the literals 600, 1400, 0.5, 0.1, 0.05 (`grep -nE '\b(600|1400|0\.05)\b'` over the touched test hunks finds none used as a tuning value).

## Test contract

- `dashImpulse(t, up)`, for each of light, medium, heavy:
  - Class `up <= 0`: `up` in {-1, -0.5, -0.0, 0}: equals `dashImpulse(t, 0)`; `dashImpulse(t, 0)` equals `k_dash_jet_efficiency * thrustAccel(t) * burn` and is below `thrustAccel(t) * burn` and above 0.
  - Class `up > 0`: for `up` in {1e-6, 0.25, 0.5, 0.7071, 1}: equals `max(0, dashImpulse(t, 0) - k_dash_gravity_loss_share * k_gravity * up * burn)` (tolerance 1e-9 relative); strictly below the previous `up`'s value; strictly positive (shipped table).
  - Boundary at 0: `dashImpulse(t, 1e-6) < dashImpulse(t, 0)` and `dashImpulse(t, -1e-6) == dashImpulse(t, 0)`.
  - Relation to jetting: at `up = 1` the dash exceeds `(thrustAccel(t) - k_gravity) * burn` for every suit (the shipped table crosses below `up = 0.4`). Do not assert "below the jet equivalent" for any `up > 0`. The crossing condition from the Doxygen may be tested as a predicate (exceeds iff `k_dash_gravity_loss_share * k_gravity * up > (1 - k_dash_jet_efficiency) * thrustAccel(t)`) at `up` one step (1e-3) on each side of the crossing value computed from the constants.
  - Ordering: `dashImpulse(light, 0) < dashImpulse(medium, 0) < dashImpulse(heavy, 0)`.
  - Precondition violation: `up` outside [-1, 1] is undefined; not tested.
- `k_suits`: `0 < dash_energy_cost <= energy` per row; share strictly rising light < medium < heavy (the cross-multiplied form). Do not assert how many dashes a full pool affords per suit, nor that the light affords more than the heavy.
- `stepEnergy` (`physics/vitals_step.hpp`, contract unchanged): one dash from a full pool leaves `min(energy, energy - cost + regen_tick)`. A two-dash count from a full pool now exceeds every suit's pool. Where `EachDashCostsTheSuitDashCostAndTheDashTickStillRegenerates` asserts `2 * cost <= energy`, it starts from a pool of `2 * cost` only if that fits the suit, else asserts the documented clamp; the coder picks the minimal rewrite and lists it.
- Flag shares: `0 < k_planted_flag_impulse_scale < k_flag_impulse_scale <= 1`. Existing relational tests (flying delta = share * free delta; planted = planted/flying ratio * flying) stay as they are. A test that asserts a magnitude derived from the old values (for example "a disc pops a planted flag at least N m/s") is rewritten against `k_*_impulse_scale * peak_impulse * falloff / flag mass`.
- Smoke (through `stepWorld`, the app's entry): a heavy at rest in the air at full energy presses dash with jet held and no direction key (straight up) for one tick. Its vertical velocity gain is within 1 % of `dashImpulse(heavy, 1.0)` (gravity's one tick inside the tolerance, as `authored_actions_test` does), and its energy drops by `dash_energy_cost`. The same for light. Existing `authored_actions_test` "an upward dash adds dashImpulse(suit, up)" already has this shape; extend it to all three suits if it is not already.
- Must not be tested: the literal values 600, 1400, 0.5, 0.1, 0.05, 0.9; dash speeds in m/s; how far a flag flies; HUD mark positions as numbers (relation `k * cost / energy` only).

## Playtest steps

The orchestrator replaces `P-MOV-11` (dash shares, now stale: "light ... a second right away empties it ... two dash marks") and its two sub-bullets with `P-MOV-23`, and replaces `P-WPN-54` with `P-WPN-62`.

- P-MOV-23 Dash 60/70/80 and upward lift (`testbed`, `bots 1`, tdm, `respawn_delay_s 3`, 3D mesh, then repeat in 2D). Each suit at full energy:
  - Level dash (double-tap jet + forward): light visibly stronger than before; medium slightly stronger; heavy unchanged. Energy bar after one dash: light about 40 %, medium about 30 %, heavy about 20 %. A second dash right away is refused for every suit. The bar shows one dash mark (light at 60 %, medium 70 %, heavy 80 %). Wrong: light still gets two dashes from a full bar; two marks on the light bar.
  - Hovering, double-tap jet with no direction (straight up): every suit clearly rises. Expect roughly 3 m (light), 5 m (medium) and over 10 m (heavy) above the hover before falling. Wrong: heavy barely moves (old rule). Over: an upward dash out-climbs a full jet burst and becomes the default way to gain height; note the suit for re-tuning `k_dash_gravity_loss_share`.
  - Tutorial pipe lesson ("dash across that hole"), each suit: the dash clears the hole and lands on the far pipe floor, not past the pipe's end. Tutorial "Dash over the wall" as light with an up-forward dash still clears it.
  - Judge: are light and medium dashes now worth their energy in a fight? (Tune `dash_energy_cost` in `unbound/common/suit/suits.hpp`, `k_dash_gravity_loss_share` in `unbound/kinematics/suit.hpp`.)
- P-WPN-62 Flag damping (`./play --host`, `/force mode ctf`, `/force map dangerous_crossing_t2`; grab the enemy flag, K to drop and plant it):
  - A disc into the ground about 1 m beside the planted pole pops the flag out about half as far as before. A disc at the cloth's height beside it still moves nothing (the cone stays). An explosive grenade at its foot gives at most a small hop.
  - A thrown flag hit by a disc in flight is knocked aside, clearly less than before; a flat throw carries as far as before (drag unchanged).
  - Wrong: a planted flag slides sideways, or pushes look unchanged. Over: a flag ignores everything but a mortar. Tune `k_flag_impulse_scale` / `k_planted_flag_impulse_scale` in `unbound/game/flag.hpp`.

## Sequencing

Each step builds and passes `tools/run_tests.sh` on its own and is one commit. The steps are disjoint and may land in any order, but run them in this order so the hash is re-pinned once per rule.

1. Flag shares: `unbound/game/flag.hpp` values, Doxygen, static_assert. Run `tools/run_tests.sh`. Retarget any flag test that pinned an old magnitude (Test contract), re-pin `kernel_identity_test` if it fails. Commit "flag push shares halved: flying 0.1, planted 0.05" (540 dependents rebuild).
2. Dash cost: `unbound/common/suit/suits.hpp` rows 600/1400 and the doc sentence. Retarget `common/suit/suits_test.cc` (`AFullPoolAffordsADashAndTheLightAffordsMoreThanTheHeavy`: keep the per-row "affords one", drop the light-vs-heavy count) and `physics/vitals_step_test.cc` (`EachDashCostsTheSuitDashCostAndTheDashTickStillRegenerates`), plus any other failure that pinned the old count. Re-pin the hash. Commit "dash cost 60/70/80 % of the pool" (887 dependents).
3. Upward dash: `unbound/kinematics/suit.hpp` constant, term, Doxygen. Retarget `physics/suit_test.cc` `DashImpulseUpwardLosesGravityAndStaysBelowTheJetEquivalentForEverySuit` to the new rule (it asserts "below the jet equivalent", now false). Re-pin the hash. **Gate:** `bazel test //src/unbound/tutorial:map_test` must pass with its assertions unchanged. If `EverySuitDashesAcrossThePipeHole` fails, do not edit the map or the test and do not commit this step. Stop and hand back with the failing suit and its last sample's plan fraction and height from the test output (the fix is a map plan). Commit "upward dash loses half of gravity" (397 dependents).

No other plan in `docs/plans/` touches these files; this plan can run beside any of them.

Not for the coder (developer / orchestrator after landing): update `guidance/under-playtest-dash-energy.md` to 600/1400/3200 and add the upward-dash efficiency note (see follow-ups); STATUS kernel hash; PLAYTEST steps above.

## Out of scope / follow-ups

- **Parked: impulse payload 3:1** (draft: "if explosive has impulse to damage 1:1, then impulse has 2:1 -> maybe we go 3:1 (affects gren launcher etc. aswell)"). Findings for the next planning session:
  - Impulse rows (impulse grenades and mines of every chassis, `k_grenade_launcher_s/m/l`, `k_thumper`) deal only push damage (`bluntHitpoints(peak_impulse)`, κ = 0.125 hp per N·s, `unbound/game/damage.hpp`), so push and damage are coupled. Impulse grenade today: 1200 N·s, 150 hp; explosive grenade: 600 N·s, 300 hp.
  - Recommended design: rows in `unbound/common/weapon/explosion.hpp` carry the push (`peak_impulse = k_impulse_push_factor * today's value`, factor 1.5 for 3:1). The damage side divides by the factor for `k_impulse` in one shared function used by `blastCentreHitpoints` and `applyExplosionForce` (both the agent and the deployable damage lines). Push readers (`explosionVelocityDelta`, flag deltas, loadout "knockback", info_stats) then need no change. Blast radius: `//unbound/common:weapon` 890 of 1208.
  - Issue `low-26-11-03-06-retune-coupled-tests` lists 13 targets that broke on a scratch push doubling; budget their retargeting.
- **Parked: conc'd flag picked up again at once.** `applyForcedFlagDrops` runs after the blast passes and launches the flag at `carrier velocity (post-blast) + normalize(round velocity) * k_flag_conc_speed_mm_s` (8 m/s). A stronger blast therefore moves the carrier, not the gap. The carrier's re-grab grace is `k_flag_owner_catch_grace_ns` (250 ms) for a flying flag only, and grab radius 1.5 m, so the gap is about 2 m at grace end. A thrown grenade usually hits while descending, so the conc direction often points into the ground: the flag may plant at the carrier's feet, where no grace applies to a planted flag. Candidate fixes: raise `k_flag_conc_speed_mm_s`, lift the conc direction above the horizontal, or extend the grace to a force-dropped flag in any state. Needs a `runScripted` probe of a descending direct hit on a grounded carrier before deciding.
- Developer: `guidance/under-playtest-dash-energy.md` names 500/1300/3200. Also, an upward dash steeper than 13 to 23 degrees now beats jetting the same energy, against the movement CSV's "less energy-efficient but more punch". An under-playtest note for that is the developer's call.
