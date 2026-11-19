# PLAN-flag-drop-on-respawn: a carried flag never survives its carrier's body

Status: ready
Pair: low
Backlog source: docs/backlog/playtest-findings-11-18.md ("one can respawn with the flag -> make sure the flag holder ALWAYS drops the flag on death")
Concept sources: guidance/unbound - gametypes.csv row 35 "passing & flag-drag" (the flag is the carrier's while held; nothing says a respawn keeps it). No deviation file touches flags.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

A flag carrier who respawns without dying first (a spawn picked on the spawn screen while the body is alive, the server's go-live respawn, a promotion respawn) keeps the flag today: the new body walks off with it. After this plan, the flag drops where the old body was, exactly as on a death, so a capper cannot reset its position by respawning.

## Scope

- In: `advanceFlags` drops a `k_carried` flag whose holder is present and alive but no longer holds the flag in its arm (`arm.item != ArmItem::k_flag`). The drop happens at the flag's own stored position, which is the old body's position from the tick before. The new body's arm is left alone.
- Out: the carrier-points window after a respawn (ISSUE 26-11-17-10, a separate decision). The doubled flag-arm release (ISSUE 26-11-03-19). Any change to `GameServer::resetAgent`, `GameHost` or the client.

## Current state

- `GameServer::resetAgent` (src/unbound/server/game_server.cpp:575) replaces a present body wholesale (`agent = std::move(state)`, line ~620) and keeps the agent id. It never looks at flags. It runs for a spawn request while alive: `GameHost::respawnLocal` (game_host.cpp:769, the host ego), a joiner's `SpawnRequest` (game_host.cpp:1057), `spawnPromoted` with `replace_body` (line 216) and `respawnForLive` (line 259, preceded by `ResetFlags`, so it is already safe). The client asks for such a spawn from the spawn screen with a body (shell/funnel.hpp `applyFunnelCommand`, RespawnKey/MapRelease paths). K while alive is a suicide and is already safe.
- `advanceFlags` (src/unbound/physics/flag_step.cpp:218, contract physics/flag_step.hpp:76-97), `k_carried` branch: when the holder is present with `armor > 0`, the flag follows it (`position = holder.live.body.position`). Otherwise it drops at the holder's position (dead) or at the flag's own `position` (holder missing), releases the holder's arm (`releaseFlagArm`, flag_step.cpp:96: arm item back to `armItemForWeapon(arm_weapon)`, `items_ready = 0`, `refill_remaining_ns = 0`), resets the return timer and emits `FlagEvent{k_dropped, old holder, flag team, 0}`.
- So a respawned body (alive, same id, `arm.item` from its fresh loadout) is read as the holder, and the flag follows the new body. Capture needs `arm.item == k_flag` (`resolveFlagTouches`, flag_step.cpp:270-310), so the new body cannot capture, but the flag rides along on it and on the HUD.
- Every path that sets `k_carried` also sets the holder's arm to `k_flag` in the same pass: GRAB, flag_step.cpp:~328. Every path that changes a live carrier's arm also moves the flag in the same pass: `launchFlag` (throw), `dropFlagsOfOverchargedCarriers`, `applyForcedFlagDrops`, capture, `ResetFlags` (game_server.cpp:151). `setAgentArm` and `setAgentWeapons` refuse a flag carrier (game_server.cpp:656, 684). So "a live holder whose arm is not `k_flag`" arises only from a body replacement.
- Order in `stepWorld` (world_step.cpp:754-761): forced drops, overcharge drops, `advanceFlags`, then `resolveFlagTouches`. So the drop lands before any touch of the same tick.

## Design

- One rule change in `advanceFlags`' `k_carried` branch (physics, `//src/unbound/physics:sim`; no new file, no new edge):
  - follow only when the holder is present, `armor > 0` **and** `holder.live.arm.item == ArmItem::k_flag`;
  - otherwise drop. The pole base is: the holder's `live.body.position` when the holder is present with `armor <= 0` (as today); otherwise the flag's own `live.position` (holder missing, as today, or a live holder that does not hold the flag: the old body's position, since `position` was last written from that body the tick before);
  - `releaseFlagArm(holder)` only when the holder is present **and** its `arm.item == ArmItem::k_flag`, so a respawned body keeps its fresh arm pouch;
  - velocity zero, owner the old holder, return timer reset, `FlagEvent{k_dropped, old holder, flag team, 0}`, exactly as the existing drop.
- The client predicts with the same `stepWorld`, so no client change and no shared-predicate question.
- Numbers: none new.

### Public API sketch

The changed contract of `advanceFlags` (physics/flag_step.hpp). Only the `k_carried` sentence changes; the rest of the existing Doxygen stays word for word.

```cpp
/// \brief Advances every flag of `*next` by one tick, index `i` in vector order.
///   `k_carried`: follows its holder (looked up by id in `next->agents`: `position =
///   holder.live.body.position`) while the holder is present, has `armor > 0` and holds the flag
///   (`arm.item == ArmItem::k_flag`). Otherwise it drops through `launchFlagProjectile` with zero
///   velocity. The pole base is `holder.live.body.position` for a present holder with
///   `armor <= 0`, else the flag's own `position`: a missing holder, or a present live holder
///   whose arm no longer holds the flag (its body was replaced, e.g. a respawn that kept the id),
///   so the flag drops where the old body was last. Owner the old holder, return timer reset. The
///   holder's arm is restored (`arm_item = armItemForWeapon(arm_weapon)`, pouch cleared) only
///   when the holder is present and its arm item is `k_flag`; a replaced body's arm is untouched.
///   A `FlagEvent{k_dropped, old holder, flag team, 0}` is emitted; the return timer does not
///   decay on that tick. `k_flying`: ... (unchanged)
/// \pre `dt > 0`; `next->flags.size() < 2^30`; `next->flag_return_ns >= 0`.
void advanceFlags(WorldState* next, GameMap const& map, NanosecondI64 dt,
                  WorldStepEvents* events_out);
```

### Blast radius

- `src/unbound/physics/flag_step.hpp` (doc only) and `flag_step.cpp`, both in `//src/unbound/physics:sim`: 280 dependents (`bazel query 'rdeps(//..., //src/unbound/physics:sim)' | wc -l`). Unavoidable for a sim rule; the change is one branch and its Doxygen, API-stable (no signature change).
- Size: 2 changed files, 1 module, about 15 coder turns.

### Derived data

- Kernel identity hash: unchanged. Its scenario replaces no body, so `physics/kernel_identity_test.cc` must still pass with `0x8577bc4177652e33`; if it fails, that is a defect in the change, not a hash to update.
- Snapshot format, replay format, maps, hold tables: untouched.

## Acceptance criteria

- `advanceFlags` follows the holder only when it is present, alive and its `arm.item == ArmItem::k_flag` (flag_step.cpp diff).
- A `k_carried` flag whose holder is present, alive and not holding the flag ends the tick `k_flying` with its flag projectile at pole base = the flag's position before the tick, and with zero velocity. `return_remaining_ns` equals `next->flag_return_ns`, and exactly one `FlagEvent{k_dropped, holder, flag team, 0}` is emitted.
- That holder's `live.arm` is identical before and after the tick (arm item, `items_ready`, `refill_remaining_ns`).
- Dead-holder and missing-holder drops are unchanged (existing flag_step_test cases pass unmodified).
- Through `GameServer`: a carrier respawned by `resetAgent` at another position no longer carries the flag after the next `tick()`. The flag lies (flying or dropped) at the old body's position, not at the new spawn.
- `physics/kernel_identity_test` passes without a hash change.

## Test contract

`advanceFlags` (physics, tester adds to `flag_step_test.cc`):
- Classes for a `k_carried` flag with holder id H:
  - (a) H present, `armor > 0`, `arm.item == k_flag`: flag `position` = H's position, still `k_carried`, no event;
  - (b) H present, `armor <= 0`: drop at H's position, H's arm released (existing behaviour, keep green);
  - (c) H missing: drop at the flag's own position (existing);
  - (d) new: H present, `armor > 0`, `arm.item != k_flag`, with H's body position different from the flag's stored position: the flag drops at the flag's stored position, not at H's. It is `k_flying` with its projectile `flagProjectileId(i, launches)`, holder cleared as `launchFlagProjectile` does, one `k_dropped` event naming H. H's `live.arm` is unchanged field by field.
- Boundary: (d) with `arm.item` each non-flag value the setup can build (`k_weapon`, `k_grapple`): same result.
- Same tick: in class (d), the flag is not grabbed back by H in the same `stepWorld` tick, even when H stands on the flag's position. Assert through `stepWorld` that after the tick the flag is not `k_carried` by H. H may grab it on a later tick by the normal GRAB rule; do not assert that.
- Smoke (server, `//src/unbound/server` test beside `game_server` tests): a `GameServer` with a CTF map fixture. Agent A carries the enemy flag: build the world through `GameServer::resetWorld(map, initial)` with A's `arm.item = k_flag` and the flag `k_carried` with holder A, as `game_server_test.cc` and `flag_catch_smoke_test.cc` set up carried flags. Then `resetAgent(A, fresh state at another point)`, then `tick()`. The flag is not carried by A; its horizontal position is within 1 mm of A's pre-respawn position (the flag rests or flies from there); `events().flags` holds a `k_dropped` naming A. The same tick it cannot be caught by A, because A is the flag projectile's owner inside `k_flag_owner_catch_grace_ns`.
- Do not test: the return timer's value beyond "reset to `flag_return_ns`", projectile ids beyond `flagProjectileId`, or any tuning constant.

## Playtest steps

- P-MOD-76 Respawn drops the carried flag (`./play --host`, `/force mode ctf`, `/force bot spawn 0 1`, map `drop`). Grab the enemy flag, walk 20 m toward your base, press M and pick a spawn (confirm). Correct: the flag lies where you stood when you respawned, the event log says you dropped it, and the new body has no flag on its arm or HUD. Wrong: the flag rides on the new body, or it appears at the new spawn point. Over-corrected: the flag returns home at once (it should lie on the ground with its normal return timer).

## Sequencing

1. `physics/flag_step.cpp` rule change and the `advanceFlags` Doxygen in `physics/flag_step.hpp`, one commit (`physics: a carried flag drops when its holder's arm no longer holds it`). The tree stays green; `kernel_identity_test` unchanged.

Runs in parallel with every other plan of this series. It shares no file with PLAN-launch-clearance, PLAN-buckler-dome-hit or PLAN-funnel-reset-on-map-mode-change; it shares `physics:sim` rebuilds only.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result: none here (a rule on state, no geometry).
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
