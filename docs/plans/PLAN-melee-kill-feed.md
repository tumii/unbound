# PLAN-melee-kill-feed: the kill feed names the melee weapon

Status: ready
Pair: low (one decision, written down; a small producer change and doc fixes along its consumers)
Backlog source: docs/backlog/polish-melee.md (item "melee weapons shall be named as such (speed lance does show up as \"melee\") in the kill feed")
Concept sources: guidance/unbound - weapons - public summary.csv rows `,default,"all kinds of the usual (sword, axe, mace,...) ..."`, `,(speed) lance,"weapon with a bit of range, damage proportional to relative speed",`, `,shock~,...`. No deviation file touches them.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Part 2 of 3 of the melee polish draft. Depends on `PLAN-melee-rename.md` (part 1: `k_sword`, `k_shock_baton`, the sword's grey) having landed. Part 3 is `PLAN-shock-baton-model.md`, independent of this one.

## Goal

A melee kill reads "A killed B with Sword", "with Shock Baton" or "with Speed Lance", with the weapon word in that weapon's colour, instead of "with melee" for all three. A speed-lance kill and a sword kill are different stories; the feed should tell them apart.

## Scope

- In:
  - `stepMatch` puts the melee weapon's byte into a melee kill's `detail` when the death names a melee-category weapon.
  - The event log then names and tints it through the existing weapon path.
  - A shared predicate `weapon::isMeleeWeapon`, used by the server rule (`rules/match.cpp`) and the client's kill-cam shot search (`session/session_feed.cpp`).
  - Doc corrections along the path, including the corrupted `\brief` of `killWeaponName` (`event_log.hpp:73` holds a backspace byte where `\b` was).
- Out:
  - Retiring `k_kill_detail_melee`: it stays as the fallback for a melee death that names no melee weapon (none is emitted today; recordings made before this plan carry it).
  - Any new wording ("stabbed", "zapped").
  - Feed colour collisions (issue 26-09-15-02).
  - The kill cam's behaviour: a melee kill still starts at `death_time`, see Design.

## Current state

- `src/unbound/rules/match.cpp:637-660` `MatchCall::announceStep`: for each `DeathEvent` with killer ≠ victim, `DamageSource::k_melee` → `detail = k_kill_detail_melee`; `k_projectile`/`k_explosion` → the weapon byte. Documented at `rules/match.hpp:150-153` (step 2).
- `DeathEvent::weapon` already carries the melee weapon (`unbound/state/events.hpp:133-134`, "copied like `cause`"). The melee `DamageEvent` sets `weapon = meleeWeapon(melee_weapon)` (`physics/physics_world.cpp:439-446`), and `resolveSpeedLanceHits` sets `k_speed_lance` (`physics/speed_lance.cpp:103`; `events.hpp:24-29`). So the information is there; `stepMatch` drops it.
- `unbound/game/match_event.hpp:32-35` documents `k_kill_detail_melee = 250` as "a k_kill whose damage cause was a melee swing"; lines 69-73 document the k_kill fields.
- `src/unbound/ui/event_log.hpp:73-82` `killWeaponName(detail)`: "melee" for 250, "the world" for any byte ≥ `k_count` other than that, else `weapon::displayName` of the byte. Line 73's doc comment starts with a raw backspace byte instead of `\b` (`od -c` shows `\b r i e f`). Lines 116-122: the weapon segment is tinted `SegmentTint::k_weapon` with `tint_value = event.detail` whenever `detail < k_count`, resolved by `ui/session_derivations.cpp:96` to `weaponHue(detail)`.
- `src/unbound/session/session_feed.cpp:474-482` `fatalShotTime`: returns `death_time` at once for `detail >= k_count` or `k_none`, else searches the recording for the weapon's fatal round. A melee weapon byte would find no round (no `k_explosion`/`k_despawn`/`k_fire` event carries a melee weapon) and also return `death_time`, after a pointless scan. Documented at `session_feed.hpp:262-280`, step 1 "(melee, environment, collision)".
- `weapon::category(w)` exists (`unbound/common/weapon/weapons.hpp:769`); there is no melee predicate.
- Tests that pin the old mapping:
  - `rules/match_test.cc:684-685` builds a `DeathEvent{.cause = k_melee}` with the default `weapon = k_none` and expects `k_kill_detail_melee`. That stays true under this plan's fallback.
  - `ui/event_log_test.cc:44` expects `killWeaponName(250) == "melee"`. That stays true.

## Design

- `weapons.hpp` gains `isMeleeWeapon` (API below). It is the one predicate both the server rule and the client search use.
- `announceStep`: `k_melee` → `isMeleeWeapon(e.weapon) ? static_cast<std::uint8_t>(e.weapon) : k_kill_detail_melee`.
- `fatalShotTime` step 1 adds "or `isMeleeWeapon` of the byte" → `death_time` (a swing fires no round). The result is unchanged; the scan is skipped and the contract says why.
- `killWeaponName` and `eventLogLineFor` need no code change: a melee weapon byte is `< k_count`, so it already gets `displayName` and the `k_weapon` tint. Only their docs change.
- No wire or format change: `MatchEventData::detail` is already a byte holding weapon values. Old recordings keep showing "melee" for their melee kills.
- Modules: `common/weapon` (the predicate), `rules`, `game` (doc), `ui` (doc), `session`. No new dependency edge: `rules` and `session` already depend on `//unbound/common:weapon` (`match.cpp` and `session_feed.cpp` already call into `weapon::`).

### Public API sketch

```cpp
// unbound/common/weapon/weapons.hpp
/// @brief Whether \p t is a melee-category weapon (`category(t) == WeaponCategoryType::k_melee`):
///        true for the sword, the shock baton and the speed lance, false for \ref WeaponType::k_none
///        and every other row
/// @pre `t` is a row of \ref k_weapons (`toUnderlying(t) < toUnderlying(WeaponType::k_count)`);
///      undefined otherwise (callers holding a raw byte check the range first)
[[nodiscard]] constexpr bool isMeleeWeapon(WeaponType t);

// unbound/game/match_event.hpp
/// \brief `MatchEventData::detail` for a k_kill whose damage cause was a melee swing that names no
///   melee-category weapon (`DeathEvent::weapon` not `weapon::isMeleeWeapon`); every melee kill
///   stepMatch announces names its weapon's byte instead. Above every `weapon::WeaponType` byte, so
///   a raw weapon and this sentinel never collide.
inline constexpr std::uint8_t k_kill_detail_melee = 250;
//   k_kill doc line: detail = the raw weapon::WeaponType byte of the killing weapon (the fired
//   weapon, or the melee weapon of a swing or a held speed lance) / k_kill_detail_melee /
//   k_kill_detail_environment / k_kill_detail_collision

// src/unbound/rules/match.hpp, stepMatch \detail step 2, the cause mapping becomes:
///      ... by cause: k_melee -> the `DeathEvent::weapon` byte when `weapon::isMeleeWeapon` of it
///      (a sword, shock-baton or speed-lance kill names its weapon), else k_kill_detail_melee;
///      k_environment -> k_kill_detail_environment, k_collision -> k_kill_detail_collision,
///      k_projectile/k_explosion -> the weapon byte; ...

// src/unbound/ui/event_log.hpp
/// \brief "melee" for `k_kill_detail_melee`, "the world" for `k_kill_detail_environment` or any
///   other byte past the last `weapon::WeaponType`, else the display name of the raw weapon byte
///   (a melee kill's byte names its weapon: `weapon::displayName(k_sword)` and so on).
[[nodiscard]] constexpr std::string_view killWeaponName(std::uint8_t detail);
//   eventLogLineFor \detail, k_kill ordinary line: "...; the weapon segment is tinted `k_weapon`
//   with `tint_value = event.detail` when `event.detail` is a `weapon::WeaponType` (melee weapons
//   included), untinted (the `k_kill_detail_melee` fallback or "the world") otherwise; ..."

// src/unbound/session/session_feed.hpp, fatalShotTime \detail step 1 becomes:
///   1. `kill_detail >= toUnderlying(weapon::WeaponType::k_count)` (the melee fallback,
///      environment, collision), `kill_detail` naming `k_none`, or `kill_detail` naming a weapon
///      with `weapon::isMeleeWeapon` (a swing fires no round) -> `death_time`.
```

### Blast radius

- `//unbound/common:weapon` (`weapons.hpp`, one new constexpr function): 889 dependents. This is the only shared-header edit. It is step 1 on its own, additive and API-stable.
- `//unbound/game:match_event` (doc only): 298. `//src/unbound/rules:match` (doc and `.cpp`): 73. `//src/unbound/session:session_feed`: 25. `//src/unbound/ui:event_log` (doc only): 15.
- Size: 7 files (`weapons.hpp`, `match_event.hpp`, `match.hpp`, `match.cpp`, `event_log.hpp`, `session_feed.hpp`, `session_feed.cpp`), 5 modules (four of them doc lines only), about 20-30 coder turns. Five modules is over the guideline count. It is accepted because the contract runs producer → event → two consumers, and splitting would leave a doc saying "melee" while the code says otherwise.

### Derived data

- Kernel hash, snapshot version, replay format: unchanged. `stepMatch` is not part of `stepWorld`, and `MatchEventData`'s layout is unchanged.
- Old recordings: their melee kills keep `detail = 250` and read "with melee". Accepted.
- Tests pinning the mapping: `match_test.cc:684-685` still holds (its death has `weapon = k_none`); the tester adds the new classes.

## Acceptance criteria

- `weapon::isMeleeWeapon(t)` is true exactly for the three rows whose category is `k_melee`.
- `stepMatch` on a `DeathEvent{killer ≠ victim, cause = k_melee, weapon = w}` announces `detail == toUnderlying(w)` for each of `k_sword`, `k_shock_baton`, `k_speed_lance`, and `k_kill_detail_melee` for `weapon = k_none`.
- The resulting event-log line ends in the segment `weapon::displayName(w)`, tinted `SegmentTint::k_weapon` with `tint_value == toUnderlying(w)`, for each of the three.
- `fatalShotTime` returns `death_time` for each melee weapon byte, whatever the recording holds.
- `event_log.hpp` contains no control byte (`grep -P '[\x00-\x08]' src/unbound/ui/event_log.hpp` prints nothing).
- `rules/match.cpp` and `session/session_feed.cpp` both call `weapon::isMeleeWeapon` (no inline category comparison).
- `tools/run_tests.sh` and the three merge-gate scripts pass.

## Test contract

- `weapon::isMeleeWeapon`:
  - classes: each melee-category row → true; `k_none` → false; one row of each other category (side arm, small, medium, large, arm) → false;
  - iterate `k_weapons` and assert it equals `category(t) == k_melee`;
  - out-of-range bytes are a precondition violation: not tested.
- `stepMatch` (`rules/match.hpp`):
  - a non-self melee death with each melee weapon → detail is that weapon's byte;
  - a melee death with `weapon = k_none` → `k_kill_detail_melee`;
  - a melee self-kill → `k_kill_detail_environment` (step 2's self-kill rule wins, unchanged);
  - `value` is still `k_kill_value_midair` for a midair melee death.
- `eventLogLineFor` (`ui/event_log.hpp`):
  - a k_kill with a melee weapon byte → segments `[other][" killed "|" midaired "][subject][" with "][displayName(w)]`, the last tinted `k_weapon` with `tint_value = detail`;
  - `k_kill_detail_melee` → "melee", untinted.
- `killWeaponName`: each melee weapon byte → its display name (relation to `weapon::displayName`, not literals).
- `fatalShotTime` (`session/session_feed.hpp`):
  - a melee weapon byte with a recording that holds `k_fire`/`k_explosion` events of the same killer and some projectile weapon → `death_time` (the search does not pick another weapon's round);
  - the existing classes stay.
- Smoke: two agents on teams 1 and 2, the attacker holding `k_sword` in its melee slot and facing the target well inside the sword's `meleeOf(k_sword).range`, the target's armor low enough that one hit zeroes it. `stepWorld` (`physics/world_state.hpp:240`) the tick the attacker's melee control commits a swing, and repeat ticks until `events.deaths` holds the target's death with `cause == DamageSource::k_melee`. Feed that step's events to `stepMatch`. The announced k_kill's `eventLogLineFor` text ends in "with " + `weapon::displayName(k_sword)`.
- Must not be tested: the colour values behind the tint, the sentinel's numeric value 250 beyond "≥ k_count", wording other than the contract above.

## Playtest steps

- P-HUD-36 (the next free HUD id after P-HUD-35): `./play --host` with a bot or second client on a flat map.
  1. Kill an enemy with the sword (E). Correct: the right-hand event log reads "<you> killed <them> with Sword", the word Sword in the sword's light grey.
  2. Repeat with the shock baton (loadout L, melee slot). Correct: "with Shock Baton" in cyan.
  3. Repeat with the speed lance. Correct: "with Speed Lance" in white.

  Wrong: "with melee" for any of them. Check at 1280x720 and 1920x1080 that the longest line ("… midaired … with Shock Baton") is not clipped.

## Sequencing

1. `weapons.hpp`: add `isMeleeWeapon` with its doc. Build. Commit. (Whole-tree rebuild; additive.)
2. `match.cpp` mapping and `match.hpp` step-2 doc; `match_event.hpp` docs. Build, `tools/run_tests.sh`. Commit.
3. `session_feed.cpp`/`.hpp` step 1. `event_log.hpp` docs: rewrite line 73's comment with a real `\brief` and the new wording. Build, test, commit.

Can run in parallel with `PLAN-shock-baton-model.md` (disjoint files). Not with `PLAN-melee-rename.md`, which must land first.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result; derived data is listed. (No geometry.)
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit (module count accepted, see Blast radius).
- [x] Simulation invariants in GUIDELINES.md hold (`stepWorld` untouched).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
