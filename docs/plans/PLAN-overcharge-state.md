# PLAN-overcharge-state: overcharged = 1 s without energy regen and without the arm; dashing overcharges you and hits like 1 s of jets

Status: ready
High pair: no
Sequence: 9 of 12 from `polishing-and-overcharge.md` (after PLAN-event-feed-polish; its `k_flag_dropped` line reports the drops this plan causes).
Backlog source: docs/backlog/polishing-and-overcharge.md ("Overcharged state (w/ visu) => no e regen, No arm usage for 1s"; "Add an overcharged state ... effect: for 1 second: no energy regen, No arm usage; triggered by: shocking weapon (grenade, shock melee weapon) and also by DASHING; this allows for a re-balance of the dashing to be more powerful => impulse shall be as much as 1s of jetting would have achieved, but instant")
Concept sources: csvs/unbound - weapons - public summary.csv "shock~ ... overcharges enemy (prohibits armor's generator to work for short time + damage proportinal to enemies current energy)" and "(shock) overcharge enemy (see melee); can force flagdrop on direct hit (drop without extra impuls)"; csvs/unbound - movement.csv "direction + 2x jet: dash in that direction (short burst, less energy-efficient but more punch)"; csvs/unbound - numbers - armors.csv row "energy/dash, 300, 800, 3200"; csvs/unbound - loadout.csv arm-slot row (the flag is an arm action).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

Overcharge becomes a real state with a price: for one second the suit regenerates no energy and its utility arm is dead — nothing thrown, fired, cast, held or picked up with it, the flag included. Shock hits inflict it; dashing inflicts it on yourself, and in exchange the dash becomes a serious move worth one full second of jet thrust, instantly.

## Scope

Developer decisions 2026-09-19, all binding:
- In: one duration, 1 s, for every source (`k_overcharge_ns`; the 2 s `k_shock_overcharge_ns` is replaced).
- In: while overcharged the arm does nothing: no grenade/mine/deployable throw or charge (a charge in progress is cancelled), no grapple cast, an attached grapple is released, no arm-slot weapon (railgun) fire, no flag throw, no flag grab, no flag return. A carried flag is dropped the moment its carrier is overcharged.
- In: a triggered dash sets the dasher's overcharge to 1 s; dash impulse = `thrustAccel() * 1 s` per suit; energy cost unchanged (CSV).
- In: input setting `dash_while_carrying` (default 0): the KeyMapper suppresses `dash_pressed` while the ego's `arm_item == k_flag`. The sim has no such rule.
- Out: visuals (PLAN-overcharge-visuals, next), a shock melee weapon (none exists in `melee_table.hpp`; any future `k_shock` hit already routes through the same field), emp/rubber payloads, capture-by-touch changes (moot: an overcharged agent no longer carries), re-grab lockout after the state ends, shock damage numbers, tutorial course retuning (playtest item).

## Current state

- `physics/state.hpp` L325-332 `PlayerState::overcharge_remaining_ns` (on the wire since format 30/31, `sync/serialization.cpp` L453/L512). Raised to `k_shock_overcharge_ns` (2 s, `physics/shock.hpp`) by shock blasts (`explosion.cpp` L137) and direct hits (`projectile.cpp` L774); decayed in `physics_world.cpp` L1589; regen gated on `prev.overcharge_remaining_ns <= 0` at L1278 (edge-hold/grip drain still applies — keep).
- Dash: `physics_world.cpp` L677-679 `dash_triggered = input.dash_pressed && <direction held> && prev.energy >= suit.dashEnergyCost()`; impulse at L938-944 `new_v += dash_dir * suit.dashImpulse()`; `suit.hpp` `k_shared_dash_impulse_mm_per_second = 4500`, `dashImpulse()`, `thrustAccel()` (= thrusters × force / mass). `physics/projectile.hpp` L237 has a comment (and possibly a test) asserting an arm throw "must still clearly out-launch a dash (~4.5 m/s)" — revisit: compare against the new value or drop the claim.
- Arm in `step()`: L1423 arm-slot railgun fire; L1492-1512 throw charge (`arm_held`, `armUsesThrowKey`), `grapple_cut`; L1593-1595 `throw_requested_this_tick`, `grapple_target`. `grapple_requested_this_tick` (state.hpp L278).
- Flag: `physics/flag_step.hpp` `resolveFlagTouches` (acting agents need `armor > 0`, `spawn_hold_remaining_ns == 0`), `applyForcedFlagDrops` (shock direct hit -> `k_in_place`), `launchFlag`, arm release rule ("Arm release = `arm_item = stowed_arm_item; grenades_ready = 0; grenade_reload_remaining_ns = 0`").
- Input: `input/keymap.hpp` settings struct (the one holding `dash_double_tap_window`, L~70-77), `EgoContext::arm_item`; `config/game_config.hpp` L271 `dash_double_tap_ms`, fields in `game_config_fields.hpp`; `configs/default.input.cfg`.
- HUD: `render/hud_bar_values.cpp` L122 appends " OC" — stays until the next plan.
- ISSUES "Shock-payload leftovers" (a) (no suit visual: next plan), (d) (re-grab 2 ticks after a shock drop: now blocked for the 1 s window — note as mitigated).

## Design

Modules: `physics` (`shock.hpp` -> constant, `suit.hpp`, `physics_world.cpp`, `flag_step.hpp/.cpp`, `world_step.cpp`), `input:keymap`, `config`, `app` (config -> KeyMapper settings bridge, where `dash_double_tap_ms` is bridged). No new edge. No wire change (field exists; values only shrink).

- Constant: `physics/shock.hpp` `k_overcharge_ns = 1'000'000'000 * ns` replaces `k_shock_overcharge_ns` everywhere (rename, do not alias). Draft number.
- Predicate: `isOvercharged(PlayerState const&)` = `overcharge_remaining_ns > 0`, in `state.hpp`.
- Gate timing: every arm gate reads the state at the START of the tick (`prev`), so a tick is wholly overcharged or not. A dash or shock hit on tick T blocks the arm from tick T+1 through the tick where the timer reaches 0.
- `step()`: when `isOvercharged(prev)`: `arm_held = false`; any charge in progress resets exactly as a cancelled charge does today (find the existing cancel path, e.g. on slot loss; if none exists, zero the charge timer and `release_locked`); `throw_requested_this_tick = false`; `grapple_requested_this_tick = false`; an attached grapple is cut the same way `grapple_cut` does; fire with `current_slot == k_arm` is refused like an empty-cooldown press (no `FireEvent`, cooldown untouched). Weapon slots 1-4 and melee are unaffected.
- Dash: `dashImpulse()` = `thrustAccel() * (1.0 * s)`; delete `k_shared_dash_impulse_mm_per_second`. On `dash_triggered`: `out.overcharge_remaining_ns = k_overcharge_ns` (after the decay line, so it is exactly 1 s on the dash tick's output). Dashing while already overcharged is allowed and restarts the second.
- Flag: new `dropFlagsOfOverchargedCarriers(next, events_out)` in `flag_step`, called by `stepWorld` immediately before `advanceFlags` (after `applyForcedFlagDrops`): every agent with `arm_item == k_flag`, `armor > 0`, `isOvercharged` loses the flag: arm released, flag `k_flying` from its carried position with the CARRIER'S velocity (it is let go, not pushed), `return_remaining_ns = flag_return_ns`, `FlagEvent{k_dropped, carrier}`. `resolveFlagTouches`: an overcharged agent performs no grab and no return (capture needs a carried flag, so it cannot occur). The shock direct-hit `k_in_place` drop stays as landed (zero velocity) and fires first.
- KeyMapper: settings gain `bool dash_while_carrying = false`; when false and `ego.arm_item == ArmItem::k_flag`, `dash_pressed` is never set (the double-tap is consumed, not deferred). Config: input domain `dash_while_carrying = 0` (0/1), default file updated; browser/config menu pick it up through the field table.

### Public API sketch

```cpp
// physics/shock.hpp
/// \brief How long overcharge lasts from any source (shock hit, own dash) -- developer decision
///   2026-09-19. See `PlayerState::overcharge_remaining_ns`.
inline constexpr NanosecondI64 k_overcharge_ns = 1'000'000'000 * ns;

// physics/state.hpp
/// \brief Whether `state` is overcharged: `overcharge_remaining_ns > 0`. While true at the start
///   of a tick the agent regenerates no energy and its arm is inert for that tick: no throw or
///   charge, no grapple cast (an attached cord is cut), no arm-slot weapon fire, no flag throw,
///   grab or return.
[[nodiscard]] constexpr bool isOvercharged(PlayerState const& state);

// physics/suit.hpp (SuitBase)
/// \brief The dash's instant velocity change: what one second of full jet thrust would add,
///   `thrustAccel() * 1 s`.
static constexpr Speed dashImpulse();

// physics/flag_step.hpp
/// \brief Every living (`armor > 0`) agent of `*next` with `arm_item == k_flag` and
///   `isOvercharged` lets its flag go: the arm is released (as a throw does), the flag becomes
///   `k_flying` at its carried position with velocity = the carrier's velocity,
///   `return_remaining_ns = next->flag_return_ns`, holder 0, and `FlagEvent{k_dropped, carrier id,
///   flag team}` is emitted. Agents that hold no flag despite `arm_item == k_flag` only get the
///   arm released, no event. `events_out` may be null. Pure over its inputs.
void dropFlagsOfOverchargedCarriers(WorldState* next, WorldStepEvents* events_out);

/// \brief (changed) resolveFlagTouches ... only agents with `armor > 0`,
///   `spawn_hold_remaining_ns == 0` AND `!isOvercharged(agent)` act ...

// input/keymap.hpp (settings)
/// Whether a dash is issued while the ego carries the flag (a dash overcharges and so drops it).
bool dash_while_carrying = false;
```

## Acceptance criteria

- No occurrence of `k_shock_overcharge_ns` or `k_shared_dash_impulse_mm_per_second` remains.
- A shock hit and a dash each leave `overcharge_remaining_ns == k_overcharge_ns` on that tick's output; it reaches 0 after exactly 100 ticks; energy does not rise during them (given no other drain it is constant) and rises on the tick after.
- During those ticks: throw key, grapple key, arm-slot fire produce no projectile, no cast, no charge progress; an attached grapple is detached on the first overcharged tick; slots 1-4 fire normally.
- A carrier who dashes or is shock-hit (blast, not only direct) no longer has the flag one tick later; it cannot re-grab or return a flag until the state ends; a `k_dropped` flag event exists.
- Dash speed gain from rest equals `thrustAccel() * 1 s` per suit (within fixed-point rounding), energy cost per CSV.
- KeyMapper with the default setting and `ego.arm_item == k_flag`: a jet double-tap yields `dash_pressed == false`; with the setting on, true.
- `replay_test`: re-recorded (dash changes any fixture that dashes); the commit says so.

## Test contract

- `isOvercharged`: 0, 1 ns, `k_overcharge_ns`.
- `dashImpulse`: equals `thrustAccel() * 1 s` for the three suits (relation only).
- `step()`/`stepWorld` scenarios: (a) dash -> overcharged 100 ticks, regen frozen then resumes; (b) each arm action × overcharged/not (grenade throw, mine, grapple cast, attached grapple, arm railgun fire, flag throw); charge-in-progress cancelled; (c) boundary: action requested on the dash tick itself still works (gate reads `prev`), on the last overcharged tick blocked, on the next tick allowed; (d) dash with insufficient energy -> no dash, no overcharge; (e) dash while overcharged -> timer back to `k_overcharge_ns`.
- `dropFlagsOfOverchargedCarriers`: carrier overcharged; carrier not overcharged (no-op); dead carrier (left to `advanceFlags`); inconsistent `k_flag` arm without a flag; flag velocity equals the carrier's; null `events_out`.
- `resolveFlagTouches`: overcharged agent on an enemy home flag, on its own dropped flag -> nothing; next tick after expiry -> grab.
- KeyMapper: setting × carrying × double-tap matrix; suppression does not leave a stale tap that fires later (third tap after the window behaves as a first tap).
- Config: `dash_while_carrying` parses 0/1, serialises, default file pinned.
- Smoke: ctf over `LoopbackLink` — carrier with the setting on dashes; server and client agree the flag is `k_flying` next tick and the client predicted the same overcharge value.
- Do not test: the literal 1 s, thrust numbers, energy costs.

## Playtest steps

1. Roam, light suit: double-tap jet with a direction — a hard shove (roughly a full second of jet in one tick); energy bar stays flat for a second afterwards, then refills. Wrong: old 4.5 m/s nudge. Over-corrected: a heavy dash reads as teleport-like or chains to absurd speed (if so, tune via thrust, not here).
2. Right after a dash press the grenade key, the grapple key, select and fire the arm railgun: nothing for one second, then normal. Dash while hooked: the cord lets go.
3. ctf: carry the flag and double-tap jet: nothing (default). Set `dash_while_carrying = 1` in the input config: the dash happens and the flag falls away from you, moving with your old speed. Run over an enemy flag within a second of dashing: no pickup.
4. Second client throws a shock grenade near the carrier (not a direct hit): flag drops; carrier cannot pick it back up for a second (compare ISSUES "Shock-payload leftovers" (d)).
5. Tutorial dash wall phase still completable (expected: easier).

## Sequencing

1. `k_overcharge_ns` rename + `isOvercharged`; adjust shock tests (they compared against the old name; keep them symbolic).
2. Arm gates in `step()` + tests.
3. `dashImpulse` formula + dash overcharge + tests; re-check the `projectile.hpp` L237 claim; re-record `replay_test`.
4. `dropFlagsOfOverchargedCarriers` + `resolveFlagTouches` gate + `stepWorld` call + tests.
5. KeyMapper setting, config field, default file, bridge in `app`; tests.
6. Smoke test.

## Open questions

(none)

## Ready checklist (planner)

- [x] API sketch has `\brief`; no real preconditions beyond existing ones.
- [x] Numbers sourced (1 s and "1 s of jetting": draft + developer; energy cost: armors CSV).
- [x] No new dependency edge; `input:keymap` already reads `physics:types` (`ArmItem`).
- [x] `stepWorld` pure, fixed-point, affine time (timer is a duration; gates read `prev`).
- [x] Criteria and tests cover every "In" line.
- [x] Open questions empty.
- Not checked: the exact cancel path for a charge in progress and the exact statement that refuses an arm-slot fire; the actual magnitude of `thrustAccel() * 1 s` per suit (playtest step 1 judges it).
