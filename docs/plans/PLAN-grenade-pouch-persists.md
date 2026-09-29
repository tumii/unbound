# PLAN-grenade-pouch-persists: the arm pouch and its refill survive death and respawn

Status: ready
High pair: no
Backlog source: docs/backlog/side-fixes.md:
> * grenade slot recovery shall persist over respawns (to circumvent rail-cheese => fireing 5 times, respawn, fire 5 times,... or fast deployable replacements)

Developer decision 2026-09-29: carry the pouch count and the running refill over the respawn, clamped to the new item's capacity; the refill keeps running while dead (waiting dead refills exactly like waiting alive).
Concept sources: `csvs/unbound - loadout.csv` / armors CSV grenade counts per suit (`armCapacity`), unchanged.
Owner of the plan: planner + developer.

Scheduling: after PLAN-dev-time-scale (both edit `app/session.cpp`'s `runPhysicsThread`); in parallel with every arm plan (disjoint files).

## Goal

Suicide no longer refills the arm. Today every spawn starts with a full pouch, so "throw 5, press K, throw 5" (railgun shots, grenades, re-placing deployables) beats the refill timer. After this plan, the pouch you respawn with is the pouch you died with, advanced by the refill time that passed while you were dead.

## Scope

- In:
  1. A pure rule `carriedArmPouch` (game): from the last live pouch, the elapsed time and the new item's capacity to the new pouch.
  2. `GameServer` remembers each agent's last live pouch and tick (keyed by agent id, surviving death like the team) and applies the rule in `resetAgent`, before the existing live-placed trim.
  3. The local session's full-server rebuild on respawn carries the ego's pouch across through the same rule.
- Out: flag grabs (still empty the pouch, CSV "on flag pickup, grenades are lost"), `resetWorld` (map change, `/restart`, `/mode`: a fresh match starts full), a joining player's first spawn (full), bots' own respawns follow the server path automatically (included, not special-cased).

## Current state

- `src/unbound/physics/state.hpp` `AgentArm::items_ready`, `refill_remaining_ns` (refill rule in `physics_world.cpp` ~1943: a refill of `armReloadNs(item)` starts when the pouch is short, one item per refill).
- `src/unbound/app/session.cpp` `makeSpawnStateOnSurface` sets `items_ready = armCapacity(suit, item)`, `refill_remaining_ns = 0`.
- `src/unbound/server/game_server.cpp` `resetAgent` (~545): kills mines on an item change, then `items_ready = capacity - live_placed` (floored at 0), replaces or appends the agent. Keyed data that survives death already exists (team, marks; `game_server.hpp` ~36, ~208, ~257).
- Local play (`runPhysicsThread`, session.cpp ~1311-1324): a respawn builds a fresh world and a **new `GameServer`** (clock reset), so the server's memory is lost there; the host path (`runHostThread`) and joins use `resetAgent`.

## Design

`unbound/game/arm.hpp` (it already holds `armCapacity`, `armReloadNs`):

```cpp
/// \brief An arm pouch: how many items are ready and the running refill's remaining time.
struct ArmPouch {
    std::uint8_t items_ready = 0;
    NanosecondI64 refill_remaining = 0 * ns;
    constexpr bool operator==(ArmPouch const&) const = default;
};

/// \brief The pouch a respawn starts with: `last` (the pouch of the agent's last live tick) aged
///   by `dead_for` under the refill rule of `step()` for item `new_item` on suit `suit`, then
///   clamped to `armCapacity(suit, new_item)`.
/// \detail With `cap = armCapacity(suit, new_item)`, `r = armReloadNs(new_item)`, `n =
///   min(last.items_ready, cap)`, `left = last.refill_remaining` if `n < cap` else 0: if `n ==
///   cap` the result is `{cap, 0}`. Otherwise time `dead_for` first finishes the running refill
///   (`left`, or a fresh `r` when `left == 0`), then whole refills of `r` each, one item per
///   finished refill, until `cap`; the result's `refill_remaining` is what is left of the refill
///   running at the end (0 when full). `r == 0` (an item without reload) gives `{cap, 0}`. Pure,
///   integer arithmetic on ns.
/// \pre `dead_for >= 0`; `suit` valid.
[[nodiscard]] constexpr ArmPouch carriedArmPouch(ArmPouch last, NanosecondI64 dead_for,
                                                 suit::SuitType suit, ArmItem new_item);
```

`GameServer`:
- A private `std::unordered_map<std::uint64_t, PouchRecord>` (`ArmPouch pouch; TickPoint at;`). After each tick, every agent in the world with `armor > 0` and `arm.item != k_flag` writes `{its pouch, world tick}`. A flag carrier's record keeps the value from before the grab, because the grab empties the pouch by rule and the release restores the item.
- `resetAgent(id, state)`: if a record exists, `state.arm.items_ready/refill_remaining_ns = carriedArmPouch(record.pouch, world.tick - record.at, state.suit_type, state.arm.item)`, before the existing live-placed trim, which then applies `min(carried, cap - live_placed)`. No record: as today (full).
- `removeAgent` and `resetWorld` erase the record(s), as they do for marks.
- New public `std::optional<ArmPouch> carriedPouchFor(std::uint64_t agent_id, suit::SuitType suit, ArmItem item) const`: `carriedArmPouch(record, tick - at, suit, item)` when a record exists.

Local rebuild (`runPhysicsThread` respawn branch): before building the new world, `auto carried = server.carriedPouchFor(k_ego_agent_id, respawn.initial_state.suit_type, respawn.initial_state.arm.item)`; when engaged, stamp it into the ego of the new world (`items_ready`, `refill_remaining_ns`) before `GameServer` is constructed. The fresh server's clock restarts; the elapsed time was taken from the old server.

Sim: `step()` and `stepWorld` are unchanged; the kernel hash does not change (the identity scenario has no respawn through `resetAgent`; if it does, re-pin with the reason "pouch carried across respawn").

## Acceptance criteria

1. `carriedArmPouch` per its Doxygen for every class of the test contract.
2. On a server: an agent that spends its pouch, dies and respawns immediately with the same item has the same `items_ready` and the refill continuing; after waiting dead for `k * r` it has `k` more (up to capacity).
3. A respawn with a different arm item gets the count clamped to the new capacity, the refill continuing under the new item's reload.
4. Local play (K to die, respawn) behaves like 2 and 3.
5. `resetWorld`, a new joiner, and the first spawn after `removeAgent` start full.
6. The live-placed trim still applies on top (placed mines or markers still count against the pouch).
7. `bazel test //...` green.

## Test contract

`carriedArmPouch`: full pouch → full; empty pouch, `dead_for` 0 with a running refill → unchanged; `dead_for` exactly finishing the running refill → +1 and a fresh `r` running (or 0 when now full); `dead_for` spanning several refills; `dead_for` beyond filling → `{cap, 0}`; item change to a smaller capacity with more items → clamped, full; item change to a larger capacity → count kept, refill continues; `left == 0` while short → a fresh refill of `r` counted from 0; `r == 0` → full. Boundary: `dead_for` 1 ns below a finish (no item added).

`GameServer` (server tests, public API only): spend, kill, `resetAgent` → count kept; advance ticks while dead, then `resetAgent` → count increased by the relation; `removeAgent` then re-add → full; `resetWorld` → full; `carriedPouchFor` matches what `resetAgent` applies; placed mines still trim.

Smoke (`session_test`): local `runPhysicsThread` with the ego's pouch spent (throw via input), a suicide request and a respawn request; the respawned ego's `items_ready` is below capacity.

Do not test: specific reload times or capacities as literals (read them from `armReloadNs`/`armCapacity`).

## Playtest steps

`./play`, local, medium suit with grenades (4).
1. Throw all 4 grenades (F), press K, respawn at once. Correct: the arm row shows 0 ready and a refill in progress. Wrong: 4 ready.
2. Throw all, press K, wait on the map screen for about three refill times, respawn. Correct: about 3 ready.
3. Change the arm item in the loadout screen (N) to mines while short, respawn. Correct: the count is carried (clamped to the mine capacity).
4. `/restart`: everyone starts full.

## Sequencing

1. `ArmPouch`, `carriedArmPouch` + tests.
2. `GameServer` record, `resetAgent`, `removeAgent`/`resetWorld` erase, `carriedPouchFor` + tests.
3. Local rebuild path + smoke test.

## Open questions

None.

## Ready checklist (planner)

- [x] `\brief`/`\pre` present.
- [x] Every number has a source (the table's reload and capacity).
- [x] No new dependency edge (`server`, `app` already depend on `game`).
- [x] `stepWorld` untouched; the rule is applied at spawn by the server, as the pouch already is.
- [x] Criteria and tests cover every "In" line.
- [x] Open questions empty.
