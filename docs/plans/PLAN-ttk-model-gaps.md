# PLAN-ttk-model-gaps: a true time to kill, and no unexplained blanks

Status: ready
Pair: normal
Backlog source: docs/backlog/weapon-balance-pass.md, issues 26-10-28-10 (mortar, melee, railgun not modelled) and 26-10-31-01 (blank cells), and 26-10-28-06 (clamped hit, accepted). Developer's session decisions: melee gets a modelled time; the railgun gets hits and its pouch, no time; a clamped session stays slightly weaker point-blank.
Concept sources: guidance/unbound - numbers - weapons.csv melee note "Melee ignores shield"; guidance/deviation-mortar-fuse.md ("the shell arms 0.5 s after launch"); guidance/deviation-boom-blaster-push-only.md ("a push with no damage by default").
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Seventh in the weapon rebalance. Requires PLAN-dps-readouts. It closes 26-10-28-10, 26-10-31-01 and 26-10-28-06.

## Goal

Every cell on the weapon table is either a number the sim has confirmed or says why there is none. The mortar's time also stops being wrong: the model lands a shell's impact before the shell has armed, which understates its time on a heavy.

## Scope

- In: the mortar's impact waits for arming in the model, and is sim-checked at arming range; a modelled and sim-checked melee time; dashes and notes for every empty cell; the railgun's pouch note; removal of the clamped issue's file and code link.
- Out: a time for the railgun or shock lance; any sim change; any change to clamped rounds.

## Current state

- `unbound/game/weapon_ttk.hpp`: `DirectHit::blast_delay` holds `arm_delay` for a fused row; `timeToKill` applies the impact on the shot tick. For the mortar this is impossible: a hit before arming bounces. An armed hit lands impact and blast on the same tick. With the mortar's direct hit at 125 from PLAN-direct-hit-blunt, the model kills a heavy with an impact at 5.40 s, where the sim needs 5.90 s.
- `src/unbound/physics/weapon_ttk_sim_test.cc` skips the mortar (`holdFireAt` is point-blank, where the shell is unarmed) and has no melee case.
- `hitsToKill` covers `k_melee`; `timeToKill` is empty for it. `resolveMeleeHits` resolves a swing on its commit tick (`physics_world.hpp`, `melee_committed`), and the swing cooldown is `meleeCooldown(t)`. Melee ignores the shield.
- `make_info_page.py`: `ttk(index)` gives `(n)` without a time; `weapon_row` leaves empty cells; `weapon_notes` has no reasons; `payload_row` leaves its cells empty; the link for 26-10-31-01 is at line 698. `pattern_ttk`, `graph_json` and `info_page.html` read `blast_delay_ticks`.
- `src/unbound/physics/projectile.cpp` line 639 carries the link for 26-10-28-06; `weapon_ttk.hpp`'s file comment already states the clamped shortfall.

## Design

Mortar:
- `DirectHit` gains `impact_delay`: shot to hit. It is `Fuse::arm_delay` for any fused row, 0 otherwise.
- `blast_delay` becomes hit to blast only: `Fuse::fuse_after_impact` of a sticky row, 0 otherwise.
- `timeToKill` applies impacts at `shotTick + ceil(impact_delay)` and blasts at that tick plus `ceil(blast_delay)`.
- This reads the mortar as fired at a target at exactly arming range, the earliest it can hit. Time to kill then keeps meaning "from the trigger, with the shortest flight the weapon allows".

Melee:
- `timeToKill(k_melee, suit)` is `(hitsToKill - 1) * ceil(meleeCooldown / tick)` ticks. The first swing lands on tick 0.
- `k_shock_lance` stays empty: its term depends on the target's energy.
- `isSlotDamageRow` does not change.

Info page:
- A cell with no value reads an en dash, never blank. That covers `weapon_row`, `payload_row` and `ttk`, including a `(n)`-less row. The `(n)` form stays for the railgun: hits without a time.
- New `weapon_notes` entries, exact text:
  - `k_railgun`: `pouch 3/4/5 shots, 30&nbsp;s refill per shot`, numbers from the JSON, followed by `no DpS or time: the pouch decides`.
  - Boom blaster: `knockback only, no damage by default`.
  - Ball launcher: `tutorial weapon, blunt hit only`.
  - Shock lance: `damage follows target energy`.
- `payload_row` gains the Notes entry `no damage or push` for the rubber payload.

`info_stats` weapons gain `impact_delay_ticks` (`ticksCovering(directHit(type)->impact_delay)`, 0 without a direct hit), `pouch_shots` (array in `k_suits` order, `armCapacity(suit, k_weapon)` for the railgun, else empty) and `pouch_refill_s`.

No sim, wire, map or key change.

### Public API sketch

```cpp
// unbound/game/weapon_ttk.hpp

/// \brief What one pellet of a weapon deals on a centre-mass direct hit, split the way the sim
///   applies it.
struct DirectHit {
    std::int32_t impact_hp = 0;  ///< the hit, applied on the hit tick
    std::int32_t blast_hp = 0;   ///< the blast at falloff 1; 0 for a row without weapon::Explosion
    NanosecondI64 impact_delay = 0 * ns;  ///< shot to hit: Fuse::arm_delay of a fused row, else 0.
                                          ///< The shortest flight at which the round can hit armed.
    NanosecondI64 blast_delay = 0 * ns;   ///< hit to blast: Fuse::fuse_after_impact of a sticky
                                          ///< row, else 0
    std::uint8_t pellets = 0;             ///< weapon::describe(t).firing.pellets
};

/// \brief Time from the first tick the trigger is pulled until a fresh `suit` dies to `t`, flight
///   excluded beyond the row's `impact_delay`; empty unless `isSlotDamageRow(t)` or `t == k_melee`.
/// \detail For a slot row, shot k's `pellets` impacts land on tick `shotTick(t, k) +
///   ceil(impact_delay / tick)`, and its `pellets` blasts `ceil(blast_delay / tick)` after that;
///   within one tick impacts before blasts; each instance goes through `splitArmorHit`. For
///   `k_melee`: `(hitsToKill(k_melee, suit) - 1) * ceil(meleeCooldown(k_melee) / tick)` ticks, the
///   first swing landing on tick 0 and the shield ignored. Empty for `k_shock_lance` and
///   `k_railgun`. Pure.
/// \pre `t < weapon::WeaponType::k_count`; `suit < suit::SuitType::k_count`.
[[nodiscard]] std::optional<NanosecondI64> timeToKill(weapon::WeaponType t, suit::SuitType suit);
```

`pattern_ttk`'s docstring and `graph_json` add `impact_delay_ticks`: shot k's impacts land `impact_delay_ticks` after its tick, and its blasts `blast_delay_ticks` after those. `check_graph_data` holds for every graphed row.

`weapon_table`'s docstring: "A cell without a value reads &ndash;; Notes says why when a whole readout is absent. `ttk` gives `0.67 s (2)`, `(2)` without a time, else &ndash;."

### Blast radius

| Header | Target | Dependents (of 1089) |
|---|---|---|
| `weapon_ttk.hpp` | `//unbound/game:weapon_ttk` | 17, plus `loadout_stats` readers by then |
| `info_stats.cpp` | `//tools/info_stats:info_stats` | 13 |

Size: 9 changed files (`weapon_ttk.hpp`, `weapon_ttk.cpp`, `weapon_ttk_sim_test.cc`, `info_stats.cpp`, `info_stats_reference.cc`, `make_info_page.py`, `info_page.html`, `projectile.cpp` comment, plus `make_info_page_test.py`). Game, physics test, tools, serve: four modules, because the model has to stay matched to its page; no sim code changes beyond removing a comment. About 90 coder turns.

## Acceptance criteria

- Mortar: on every suit, `timeToKill` matches the sim's kill tick at arming range, measured from the trigger, within one tick.
- Melee: on every suit, `timeToKill(k_melee, suit)` equals the sim's kill tick when swinging on every ready tick, with the shield untouched.
- `timeToKill` is empty for `k_shock_lance` and `k_railgun`.
- Every slot row other than the mortar keeps its `timeToKill`.
- The info page has no empty `<td>` in the weapon table, except the `Notes` of a row with nothing to note.
- Boom blaster, ball launcher, rubber payload, shock lance and railgun each say in Notes why numbers are absent.
- The railgun's note shows the pouch for each suit and the refill, read from `info_stats`.
- The strict info page builds, with `check_graph_data` holding for the mortar.
- Issue files 26-10-28-10, 26-10-31-01 and 26-10-28-06 and all their code links are gone. `weapon_ttk.hpp`'s clamped sentence stays.

## Test contract

- `directHit`:
  - Mortar: `impact_delay == arm_delay`, `blast_delay == 0`.
  - Sticky ex-tip row: `impact_delay == 0`, `blast_delay == fuse_after_impact`.
  - Unfused row: both 0.
  - Rework `BlastDelayCoversArmDelayAndStickyFuse` and `MortarOneShotKillWaitsForArming`.
- `timeToKill`:
  - Mortar: no tick before `ceil(arm_delay / tick)`; impact and blast of one shot on one tick.
  - Melee: relation above; one swing never kills a fresh suit it takes several for; grows from light to heavy.
  - Shock lance and railgun: empty.
- `weapon_ttk_sim_test`:
  - Mortar: a dry run with no target finds the shell's position at the tick after arming; the target stands there, at rest. Assert the kill tick minus the first-fire tick equals `timeToKill` for each suit, within one tick for flight rounding if the dry run lands between ticks.
  - Melee: swing in reach on every ready tick, for each suit; kill tick equals `timeToKill`.
- `info_stats`: the three keys.
- `pattern_ttk`: an `impact_delay_ticks` case in which an impact does not count before its delay.
- `weapon_notes`, `payload_row`, `ttk`, `weapon_row`: each text and dash above.
- Smoke: the strict page build.
- Do not test: hp or second literals, constants, internals.

## Playtest steps

Open the info page: no blank cell in the weapon table, and each dash row explains itself. Mortar on heavy reads 5.90 s with PLAN-weapon-numbers landed. In the viewer, tick the mortar and melee: the marker for heavy sits where the sim would. In `./play --host`, swing at a stationary heavy bot and time it against the table. Wrong: more than a swing off.

## Sequencing

1. `DirectHit::impact_delay` and `timeToKill` for the mortar, `info_stats` key, `pattern_ttk`, `graph_json`, `info_page.html`, in one commit, because `--strict` needs them together.
2. Mortar sim test.
3. Melee `timeToKill`, its sim test.
4. `make_info_page.py`: dashes and notes, `info_stats` pouch keys. Delete 26-10-31-01 and its link.
5. Delete 26-10-28-10 and its link. Delete 26-10-28-06 and its link at `projectile.cpp` line 639.

Requires PLAN-dps-readouts (the `Splash` column and the `weapon_ttk` move). Can run in parallel with PLAN-weapon-test-decoupling.

## Open questions

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
