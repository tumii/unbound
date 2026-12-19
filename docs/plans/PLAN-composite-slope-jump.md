# PLAN-composite-slope-jump: up_jump_jet jets instead of a jump that brakes or cannot happen, and no dash from its jet restart

Status: ready
Pair: normal
Backlog source: docs/backlog/add-input-wizard.md (third of three plans; needs PLAN-up-jet-composite merged)
Concept sources: guidance/unbound - movement.csv row "up, aka. jump","if jetting: jet upwards, if not: jump". No deviation file touches it.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The draft:

> check that up+jump+jet does NOT deadstop ego on slopes (we had bug reports for this; maybe the jump is done and that kills the momentum => the key handler shall only jump of a slope if it is NOT against the current velocity!)

The jump impulse is perpendicular to the ground (`jumpImpulse`, physics/movement.hpp). Skiing uphill, its horizontal part points downhill, against the travel.
Two probes measured it: holding `up_jump_jet` uphill ends 10 to 40 % slower than holding jet + up on slopes of 0.2 and steeper.
They also found a second cause. While `up_jump_jet` is held, every landing switches the jet off and every takeoff on again, so a contact under 300 ms counts as a dash double-tap. That spends energy and overcharges the suit.
The probes also show the grounded ticks after a jump, while its cooldown runs: the composite resolves to a jump that physics drops, so the body neither jumps nor jets. With W held this costs 6 to 24 % even on slope 0.1.
This plan makes the composite jet up instead of jumping in two cases: when the jump would push against an uphill travel, and when the jump cooldown would drop it. It also stops composite jet restarts from counting as dash taps.

## Scope

- In:
  - `EgoContext` gains the ego's velocity, ski-surface normal and jump cooldown, which `shell/ego_context` fills from the published local state.
  - New pure predicate `compositeJumpAgainstSlope(EgoContext)` in `input/keymap.hpp`.
  - New leaf header `unbound/kinematics/jump_cooldown.hpp` with the one-tick cooldown decay and the cooldown part of the jump gate. Physics `takeJumps` and the mapper both use it (one shared predicate; physics behaviour unchanged).
  - `KeyMapper::map`: `k_up_jump_jet` resolves as the airborne case (jet + up) when the slope predicate holds or the jump cooldown is not open.
  - `KeyMapper::map`: a dash tap is a jet rise on a frame where a jet key's own level rises, not a composite's resolved jet coming back on.
  - New allowed edge `tools/course_dims -> input` for the smoke test.
  - `docs/KEYS.md` lines for `bind_up_jump_jet` and the dash.
- Out:
  - Gating the elemental jump, `k_up_jump` (Shift) or a wall jump-off (decided: composites only, and never while attached).
  - Any physics change.
  - The remaining forward-held gap between `up_jump_jet` and jet + up on gentle slopes (see follow-ups).

## Current state

- `src/unbound/input/keymap.cpp:45-52`: `can_jump = ego.has_body && (ego.grounded || ego.attached)`. `k_up_jump_jet` is a jump when `can_jump`, otherwise jet + up. PLAN-up-jet-composite rewrites these lines into `up_composite`/`down_composite` with the level-attach rule; this plan edits that version.
- `keymap.cpp:99-107`: `jet_rising = risingEdge(jet, m_prev_jet)`. On a rise, `dash_pressed` is set when `now - m_last_jet_rise <= dash_double_tap_window`, then `m_last_jet_rise = now`. `jet` is the resolved jet, so a held `k_up_jump_jet` that lands (jet off) and takes off again (jet on) rises again.
- `src/unbound/input/keymap.hpp:108-128` `EgoContext`: `has_body`, `grounded`, `attached`, `jetting`, weapons, slot, arm item, melee, suit, `facing_face_normal`. It has no velocity and no surface normal.
- `src/unbound/shell/ego_context.cpp:7-21` `egoContextFrom(view, nearest_face_normal)`: fills from `view.local.state` (a `PlayerState`); all defaults when `!local.has_body`. Test `src/unbound/shell/ego_context_test.cc`.
- `unbound/state/agent.hpp:82-130` `AgentBody`: `velocity` (`Vec3<ExactSpeed>`, mm/s; `.x.numerical_value_in(mm / s)`, as in `server/game_server.cpp:1324`); `ski_normal` (`Vec3<double>`, the outward unit normal of the ski field's surface at the end of the tick, zero when `skiing` is false, quantized); `ski_locked`.
- `unbound/kinematics/suit.hpp:29,39`: `k_jump_impulse` 4500 mm/s, `k_jump_min_interval` 800 ms.
- `unbound/state/agent.hpp:146-149` `AgentBody::jump_cooldown_remaining` (`NanosecondI64`): set to `k_jump_min_interval` by a jump, decayed every tick. `step()`'s jump gate drops a press while it runs, without queueing it.
- `src/unbound/physics/agent_drive.cpp:159-162` `takeJumps`: `decayed_jump_cooldown = std::max<NanosecondI64>(0 * ns, prev.live.body.jump_cooldown_remaining - k_physics_tick_ns * ns)`; a jump needs `grounded && jump_pressed && jumpGate(grounded, decayed)`. `src/unbound/physics/action_gate.cpp:240-242` `jumpGate` = `grounded && decayed <= 0 * ns`. `k_physics_tick_ns` is in `unbound/kinematics/tuning.hpp:25` (target `//unbound/kinematics:tuning`).
- `scripts/dependency_rules.txt:770-772`: `input -> game, kinematics, state`; `physics -> kinematics` allowed (line 70). `physics/action_gate.hpp` is out of the mapper's reach, so the shared piece goes into kinematics.
- `scripts/dependency_rules.txt:1117-1123`: `tools/course_dims` may reach server, rules, world, structure, state, game and kinematics, but not input.

## Probe results

`probes/slope-jump-2/` (BASE `660388abaf1f9da0526b4d3b038f25db2bf155c6`, cumulative patch over `probes/slope-jump-1/`, BASE `c0c83a799`).
Setup:
- Tilted planes of slope s (height `s * x`) and each suit, placed on the surface at 10 or 20 m/s along it, uphill or downhill.
- 300 ticks through `GameServer::tick()`, with inputs from the real `KeyMapper` (ski held).
- Variants: `ujj` (`k_up_jump_jet`), `jet_up` (`k_jet` + `k_up`), and each of them with W.
- Round 2 disables the dash, because round 1's airborne start fired a spurious one. All 240 rows have 0 dashes.

Sanity:
- The mapper sanity lines match keymap.hpp's contract.
- Flat hang time is 92 ticks (`kinematics/suit.hpp` documents about 94).
- Every round-1 row without a jump reproduced bit for bit.

Forward speed at t = 2 s, `ujj` relative to `jet_up`, uphill:

| slope | without W, 10 / 20 m/s (all suits) | with W, 10 / 20 m/s |
|---|---|---|
| 0.1 | -5.5 to -5.7 % / -2.7 to -2.8 % | light -9.0 / -6.5 %, medium -24 / -19 %, heavy -23 / -17 % |
| 0.2 | -10.6 to -11.6 % / -4.9 to -5.6 % | light -14 / -10.6 %, medium -21 / -16 %, heavy -19 / -14 % |
| 0.4 | -21 to -23 % / -10 to -12 % | -3 to -24 % |
| 0.7 | -35 to -39 % / -18 to -21 % | -21 to -28 % |

- Downhill, `ujj` is equal or faster in every row without W, and within 9 % with W.
- No run comes to a stop: the lowest uphill forward speed is 5.2 m/s.
- Trace (light, slope 0.4, 10 m/s): the jump tick takes 1.72 m/s off the forward speed, as expected (4500 × sin 21.8° ≈ 1671 mm/s). After it come 3 grounded ticks with neither jump nor jet.
- Round 1, with the dash still enabled, showed the jet re-rise after takeoff firing a dash 50 ms after the previous rise (+7.8 m/s vertical, -610 energy).

Decision rule, fixed before round 2: "a loss of at least 10 % in most of a slope's uphill rows puts that slope under the gate".
- Slope 0.2 passes (9 of 12 rows); slope 0.1 fails (4 of 12, all of them W-held medium/heavy).
- The threshold therefore lies between them: the gate opens above an uphill steepness of 0.1, in sine terms.

## Design

Modules:
- `kinematics`: new leaf `jump_cooldown.hpp`.
- `physics`: `agent_drive.cpp` calls it; refactor only.
- `input`: EgoContext, predicate, mapper.
- `shell`: `ego_context`.
- `tools/course_dims`: smoke test.
- `scripts/dependency_rules.txt`: one new edge `tools/course_dims -> input`, test-only.

No sim behaviour, wire or snapshot change. The physics edit replaces an inline expression with the same expression behind a function; `physics/kernel_identity_test` must still pass with an unchanged hash. The mapper runs on the client, and the server sees only the resulting `jump_pressed`, `jet_held` and `thrust_z`.

Cooldown mirror:
- The server admits a jump on the tick it steps when `decayedJumpCooldown(prev.jump_cooldown_remaining) <= 0` (and grounded).
- The mapper asks the same question of the last published ego state: `jumpCooldownOpen(ego.jump_cooldown_remaining)`.
- That state is up to a frame stale, so near the cooldown's end the two can differ by one tick:
  - The mapper still jets while the server would already jump: the jump comes one frame later, on the next rising edge of the jump signal.
  - Or the mapper sends a jump the server drops: the same as today.
- Neither case loses the jump for good while the key stays held. When the cooldown opens, the composite's jump signal rises and `jump_pressed` fires.

Constants (in `keymap.hpp`):
- `k_composite_jump_uphill_min = 0.1`. The gate's threshold on `-dot(n_h, v_h) / |v_h|`, the uphill steepness along the travel: `sin(slope angle) * cos(angle between the travel and straight up the slope)`. Slope 0.1 straight up gives 0.0995, below it, so it is not gated. Slope 0.2 gives 0.196, so it is gated. Source: probes slope-jump-2, decision rule above.
- `k_composite_jump_min_speed_mm_s = 500.0`. Below this horizontal speed the travel has no direction worth protecting, and a press is a hop from (near) standstill. Engineering choice: a tenth of `k_jump_impulse`, below the 5.2 m/s lowest speed the probe saw.

Mapper (on top of PLAN-up-jet-composite's rule):

```
ujj_jumps    = can_jump && jumpCooldownOpen(ego.jump_cooldown_remaining)
               && !compositeJumpAgainstSlope(ego)
up_composite = k_up_jet || (k_up_jump_jet && !ujj_jumps)
jump         = k_jump || k_up_jump || (k_up_jump_jet && ujj_jumps)
jet          = k_jet || k_up_jet || (k_up_jump_jet && !ujj_jumps)
```

The level-attach rule is unchanged. While attached, the slope predicate is false, so a wall jump-off stays a jump once the cooldown is open.
While attached with the cooldown running, the composite resolves to jet + up, and the level rule drops its up: a level jet along the wall until the jump is ready.
Held on flat ground, the composite jumps, jets in the air, and on landing jets on the ground until the cooldown opens, then jumps again.

Dash tap:
- `jet_key = k_jet || k_up_jet || k_up_jump_jet` (raw levels, after the tutorial mask; the mapper only sees levels).
- A dash tap is a frame where `risingEdge(jet)` and `risingEdge(jet_key)` both hold. Only such a frame reads and updates `m_last_jet_rise`.
- A resolved jet that comes back on while the key stays held is not a tap and leaves `m_last_jet_rise` alone. A key press that resolves to a jump (no jet) is not a tap either.
- For `k_jet` and `k_up_jet` the resolved jet equals the key level, so their dash behaviour is unchanged.
- Add `bool m_prev_jet_key` to the mapper state; `reset()` clears it.

### Public API sketch

```cpp
// unbound/kinematics/jump_cooldown.hpp (new, header-only; target //unbound/kinematics:jump_cooldown,
// deps :tuning, //unbound/common:units, visibility public)

/// \brief The jump cooldown after one physics tick's decay: `max(0, remaining - one physics
///   tick)`. What step()'s jump gate compares on the tick that starts with `remaining`. Pure.
[[nodiscard]] constexpr NanosecondI64 decayedJumpCooldown(NanosecondI64 remaining);

/// \brief Whether the cooldown part of the jump gate is open on the tick that starts with
///   `remaining`: `decayedJumpCooldown(remaining) <= 0`, i.e. `remaining` is at most one physics
///   tick (a negative `remaining` counts as open). Pure.
[[nodiscard]] constexpr bool jumpCooldownOpen(NanosecondI64 remaining);

// src/unbound/physics/agent_drive.cpp takeJumps: decayed_jump_cooldown =
//   decayedJumpCooldown(prev.live.body.jump_cooldown_remaining); nothing else changes.

// src/unbound/input/keymap.hpp

/// \brief The least uphill steepness along the travel (sine of the slope angle times the cosine of
///   the angle between the travel and the slope's fall line) at which up_jump_jet stops jumping.
///   Above slope 0.1 (5.7 degrees) straight up; measured, see compositeJumpAgainstSlope.
inline constexpr double k_composite_jump_uphill_min = 0.1;

/// \brief The least horizontal speed, mm/s, at which a jump can count as against the travel.
inline constexpr double k_composite_jump_min_speed_mm_s = 500.0;

struct EgoContext {
    // ... existing members unchanged ...
    /// The ego's velocity, mm/s (AgentLive::body.velocity); zero without a body.
    Vec3d velocity_mm_s{};
    /// The outward unit normal of the surface the ego skis on (AgentLive::body.ski_normal); zero
    /// while it does not ski and without a body.
    Vec3d ski_normal{};
    /// The ego's jump cooldown (AgentLive::body.jump_cooldown_remaining); 0 without a body.
    NanosecondI64 jump_cooldown_remaining = 0 * ns;
};

/// \brief Whether a jump off the ego's ski surface would push against its travel up the slope, so
///   up_jump_jet resolves as jet + up instead of a jump.
/// \detail With `n_h = (ski_normal.x, ski_normal.y)` and `v_h = (velocity_mm_s.x,
///   velocity_mm_s.y)`: true iff `has_body && !attached`, `|n_h| > 0`, `|v_h| >=
///   k_composite_jump_min_speed_mm_s` and `-dot(n_h, v_h) / |v_h| > k_composite_jump_uphill_min`.
///   So: never while attached (a wall jump-off stays a jump), never without a ski normal (not
///   skiing, airborne, flat ground has `n_h == 0`), never below the speed floor, never downhill or
///   across the fall line (`dot >= 0`). `grounded` is not read: without a ski normal there is
///   nothing to gate. Pure.
[[nodiscard]] bool compositeJumpAgainstSlope(EgoContext const& ego);

// KeyMapper class doc, "Elemental expansion": the up_jump_jet sentence becomes
/// `up_jump_jet` resolves to a jump when `ego.has_body && (ego.grounded || ego.attached) &&
///   jumpCooldownOpen(ego.jump_cooldown_remaining) && !compositeJumpAgainstSlope(ego)`
///   (kinematics/jump_cooldown.hpp: the jump physics would admit), otherwise to a jet-up (`jet_held`, an up for `thrust_z`, no
///   `jump_pressed`), also without a body;
// and the dash sentence becomes
/// a dash tap is a frame where the expanded jet signal rises AND the level of `k_jet || k_up_jet
///   || k_up_jump_jet` rises; a dash fires when a tap comes within `dash_double_tap_window` of the
///   previous tap. A jet that comes back on while its key stays held (up_jump_jet after a
///   landing) and a press that resolves to a jump are no taps and leave the window untouched.
//   (the carrier exception and the rest of the paragraph unchanged)

// src/unbound/shell/ego_context.hpp, egoContextFrom \detail adds:
///   `velocity_mm_s` is `view.local.state.live.body.velocity` in mm/s, `ski_normal` is
///   `view.local.state.live.body.ski_normal` and `jump_cooldown_remaining` is
///   `view.local.state.live.body.jump_cooldown_remaining`; all zero without a body.
```

### Blast radius

| Header | Target | rdeps (of 2048) |
|---|---|---|
| `input/keymap.hpp` | `//src/unbound/input:keymap` | 71 |
| `shell/ego_context.hpp` | `//src/unbound/shell:ego_context` | 22 |
| `kinematics/jump_cooldown.hpp` (new) | `//unbound/kinematics:jump_cooldown` | 0 today |
| `physics/agent_drive.cpp` (source only, plus one BUILD dep) | its physics target | relinks only |

There are 11 files:
- New: `jump_cooldown.hpp`.
- Changed: kinematics and physics `BUILD.bazel`, `agent_drive.cpp`, keymap.hpp/.cpp, ego_context.hpp/.cpp, `scripts/dependency_rules.txt`, KEYS.md.
- The tester adds the course_dims test BUILD.

That makes four modules, over the size guide. The kinematics and physics part is one new five-line header and a one-line call, and it is sequencing step 1 of its own with an unchanged kernel hash as its check. The rest stays in input and shell. About 50 to 70 coder turns.

### Derived data

None: no sim behaviour, snapshot, map or table change. `physics/kernel_identity_test` must pass with the hash unchanged (`0x198460c6c9e081e4`, STATUS); a changed hash means the refactor changed behaviour and is a bug.

## Acceptance criteria

1. `compositeJumpAgainstSlope` and the two constants exist with the sketch's contract; `EgoContext` has `velocity_mm_s`, `ski_normal` and `jump_cooldown_remaining`; `egoContextFrom` fills them.
2. `KeyMapper::map` resolves `k_up_jump_jet` by the Design rule. Elemental `k_jump` and `k_up_jump` are unaffected. An attached ego is never slope-gated.
2a. `decayedJumpCooldown`/`jumpCooldownOpen` exist in `unbound/kinematics/jump_cooldown.hpp`. `takeJumps` computes its decayed cooldown with `decayedJumpCooldown`, and `physics/kernel_identity_test` passes unchanged.
3. The dash tap follows the Design rule. Two presses of `k_jet` or of `k_up_jet` inside the window still dash. A held `k_up_jump_jet` across a landing and takeoff does not.
4. Smoke in `tools/course_dims`: on a plane of slope 0.4 uphill, for each suit at 10 m/s, the `k_up_jump_jet` run's samples equal the `k_jet` + `k_up` run's samples tick for tick. On the same plane downhill, the `k_up_jump_jet` run sets `jump_pressed` at least once.
5. `scripts/dependency_rules.txt` carries `tools/course_dims -> input`; `scripts/dependency-graph.sh --check` passes.
6. `docs/KEYS.md`: the `bind_up_jump_jet` row says it jets up instead of jumping when skiing up a slope steeper than about 6 degrees. The dash paragraph says a jet coming back on under a held key is no tap.
7. `tools/run_tests.sh` and `tools/merge_gate.sh --config=quiet` pass.

## Test contract

- `compositeJumpAgainstSlope` (`//src/unbound/input:keymap_test`). Build `ski_normal` as the unit normal of slope `s` falling along -x: `normalize(-s, 0, 1)`.
  - Classes: no body; attached; not skiing (zero normal); flat ski normal `(0,0,1)`; horizontal speed below or at the floor; travel straight up, straight down and across the slope; diagonal travel.
  - Boundary on steepness, travel straight up at 10 m/s. The value is `s / sqrt(1 + s^2)`; take s so that it is 0.0999 → false and 0.1001 → true.
  - Boundary on speed, slope 0.4 straight up: `|v_h|` 499 mm/s → false, 501 → true.
  - Travel at 60 degrees from straight up on slope 0.4: the value is `0.371 * 0.5 = 0.186` → true. At 75 degrees: `0.371 * 0.259 = 0.096` → false.
  - Vertical velocity does not matter: the same `v_h` with any `v.z` gives the same answer.
- `decayedJumpCooldown`/`jumpCooldownOpen` (new `//unbound/kinematics:jump_cooldown_test`). With `t` = one physics tick (`k_physics_tick_ns`), take `remaining` in {negative, 0, t - 1 ns, t, t + 1 ns, `k_jump_min_interval`}:
  - decayed = max(0, remaining - t);
  - open exactly for remaining <= t.
  - A static_assert-style check that both are constexpr.
- `KeyMapper::map`:
  - Cooldown: `k_up_jump_jet` grounded, slope predicate false, with `jump_cooldown_remaining` one tick + 1 ns (closed): `jet_held` true, `thrust_z` +1, no `jump_pressed`. With exactly one tick (open): a jump.
  - Cooldown, held key: frames grounded with the cooldown closed (jet), then the same held level with the cooldown open: `jump_pressed` on the opening frame (the jump signal rises) and no `dash_pressed`.
  - Cooldown while attached: `k_up_jump_jet`, closed cooldown: `jet_held`, `thrust_z` 0 (the level rule), no jump. Open: a jump.
  - `k_jump` and `k_up_jump` with the cooldown closed still set `jump_pressed` (physics decides, as today).
  - `k_up_jump_jet`, grounded, slope predicate true: `jet_held` true, `thrust_z` +1, no `jump_pressed`.
  - Predicate false (each false class above): a jump on the press frame and no jet.
  - Attached, with velocity and normal that would gate if not attached: a jump.
  - `k_jump` and `k_up_jump` with the predicate true still jump.
  - Dash:
    - (a) `k_up_jump_jet` held: airborne (jet rises with the key), then grounded for 2 frames (jet off), then airborne again within the window. No `dash_pressed`.
    - (b) Then release and press within the window of the first key rise, airborne: `dash_pressed`.
    - (c) Two `k_jet` presses 200 ms apart give a dash, at 400 ms none (window 300 ms, the shipped default; take the window from `KeymapSettings{}`, not a literal).
    - (d) `k_up_jump_jet` pressed while grounded (a jump, no jet), then pressed again airborne within the window: no dash, because the first press was no tap.
    - (e) `reset()` between (a) and (b) forgets the previous tap.
- `egoContextFrom` (`//src/unbound/shell:ego_context_test`): with a body, the three new fields equal the state's velocity (mm/s), `ski_normal` and `jump_cooldown_remaining`. Without a body, all are zero.
- Smoke (`tools/course_dims`, new test, the shape of `probes/slope-jump-2/`):
  - A tilted plane built with `map_fixtures_detail::buildTiltedLayer`, its body placed on the surface with a velocity along it (`Maneuver::airborne`), driven through `runScripted`.
  - The controller builds `EgoContext` from each `Sample`: `has_body`, `grounded`, `attached = ski_locked`, `velocity_mm_s` from the sample, and `ski_normal` = the plane's unit normal while `grounded`, else zero.
  - `Sample` carries no jump cooldown, so the controller tracks it the way physics does: k_jump_min_interval after a tick whose input had `jump_pressed` while the sample was grounded and the tracked cooldown open, else `decayedJumpCooldown` of it.
  - It then calls `KeyMapper::map` with ski held plus the variant's keys.
  - Assert criterion 4 for every suit: uphill, `ujj` samples == `jet_up` samples; downhill, at least one `jump_pressed`.
  - Plus a flat plane (slope 0), light suit, `ujj` held with W for 300 ticks: on every tick whose sample is grounded, the input has `jet_held` or `jump_pressed`. In other words, no idle ground ticks under a held composite.
  - Optional: uphill at slope 0.4, the `ujj` forward speed at t = 200 is not below `jet_up`'s. That follows from equality and needs no literal.
- Do not test: the probe's percentages, `k_jump_impulse`, the threshold's exact value beyond the boundary pairs above.

## Playtest steps

- P-MOV-43 Up+jump+jet uphill (fresh dir `rm -rf "$TMPDIR/ub-ujj"; ./play --config-dir "$TMPDIR/ub-ujj"`, wizard to the end, skip the tutorial; in the browser input tab set `bind_up_jump_jet = Mouse Right` and clear `bind_jet`; local skatepark, 3D first person, each suit once).
  - Ski down a slope, then up the opposite one while holding right mouse the whole time.
  - Correct: going up, you lift off and climb with the jet and do not hop. Going down or on flat ground, a fresh right-mouse press hops. Held on flat ground, it hops, jets, and after landing keeps jetting until it hops again, with no moment where nothing happens. The energy bar drains evenly while you hold it over bumps.
  - Wrong: a hop on the uphill that kills your speed. A sudden burst (dash) and an energy drop when you touch down and lift off again.
  - Over-corrected: no hop at all on flat ground, or no jump-off from a wall ride.

Supersedes no existing step.

## Sequencing

0. `unbound/kinematics/jump_cooldown.hpp` and its BUILD target; `physics/agent_drive.cpp` `takeJumps` uses `decayedJumpCooldown` (physics BUILD dep added). `bazel test //src/unbound/physics:kernel_identity_test` passes with the hash unchanged. Builds alone.
1. `keymap.hpp`: the constants, the `EgoContext` fields and the `compositeJumpAgainstSlope` declaration and doc; `keymap.cpp`: the predicate. Builds alone: nothing calls it yet.
2. `keymap.cpp`: the `ujj_jumps` rule (with `jumpCooldownOpen`; keymap BUILD dep `//unbound/kinematics:jump_cooldown`), the `jet_key` dash tap and `m_prev_jet_key` (cleared in `reset()`), and the `KeyMapper` doc.
3. `shell/ego_context.hpp/.cpp`: fill the two fields.
4. `scripts/dependency_rules.txt`: `tools/course_dims -> input` (needed by the tester's smoke test BUILD block).
5. `docs/KEYS.md`.

Runs after PLAN-up-jet-composite (same lines of `keymap.cpp`). It is disjoint from PLAN-key-wizard, so the two can run in parallel.

## Out of scope / follow-ups

- The cooldown rule closes the idle ground ticks the probes showed. It was not measured in a third probe round; the flat-plane smoke assertion pins it instead. Below the slope gate (slope 0.1 and gentler), the jump tick itself still costs its perpendicular impulse's horizontal part (at most 4500 × sin 5.7° ≈ 450 mm/s), by design.
- ISSUE 26-11-05-06 (an applied jump press sets the cooldown without a jump) is related but untouched. With this plan the composite sends fewer presses into a closed cooldown, but the elemental keys still do.
- Walking (not skiing) uphill has no ski normal, so it is not gated.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result with a passed sanity line; derived data is listed.
- [x] Playtest steps hold only what a human must see, in absolute terms, and name the steps they supersede.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md (one new allowed edge named); no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (no sim change).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
