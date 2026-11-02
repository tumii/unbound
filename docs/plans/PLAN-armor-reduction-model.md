# PLAN-armor-reduction-model: the armor damage reduction rule in data, TTK model and info page

Status: ready
Pair: normal
Backlog source: developer decision in the planning session for docs/backlog/weapon-balancing.md: passive damage reduction of 1/2/4 on light/medium/heavy, never on the shield; docs/backlog/weapon-balance-pass.md ("A rebalance has to carry these along: the info page's DpS and TTK table, the damage-over-time viewer")
Concept sources: guidance/unbound - numbers - armors.csv rows "armor [hitpoints],500,1500,3500" and "shield [hitpoints],500,500,500". The CSV has no reduction row; the orchestrator records the accepted deviation when PLAN-armor-reduction-sim lands.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Second of eight plans, after PLAN-direct-hit-blunt. It adds the rule with every reduction at 0, so nothing changes in play; PLAN-armor-reduction-sim then switches it on. The split exists because `make_info_page.py --strict` fails the build when its TTK differs from `info_stats`, and the sim test compares the sim with the TTK model: at 0 all of them agree whichever side lands first.

## Goal

Every readout that predicts a kill understands the reduction before the sim applies it, so the switch in the next plan is a few lines.

## Scope

- In: `SuitDescription::armor_damage_reduction` at 0 for every suit; the rule as pure functions; per-instance `hitsToKill` and `timeToKill`; `info_stats` JSON; the page's `pattern_ttk`, suit table row and viewer kill markers.
- Out: any change in `stepWorld`; values other than 0; `sustainedDps` per suit (it stays raw); the raw damage curve in the viewer; any weapon number.

## Current state

- `unbound/common/suit/suit_description.hpp`, `suits.hpp`: `k_suits`, invariants by `static_assert` beside the table.
- `unbound/kinematics/weapon_ttk.cpp`: `hitsToKill` and `timeToKill` compare a running sum with `killHitpoints` (shield + armor). A reduction depends on which hit reaches armor, so a sum no longer works.
- `tools/info_stats/info_stats.cpp` prints suits and weapons; `info_stats_reference.cc` reprints them from public headers; `info_stats_test.py` compares.
- `src/unbound/serve/info_page/make_info_page.py`: `pattern_ttk(weapon, kill_hp, tick_s)` is a second copy of the sum; `check_graph_data` raises when it differs from `ttk_s`; `graph_json` feeds the viewer; `render_suit_table` lists suit stats.
- `src/unbound/serve/info_page/info_page.html`: `computeSeries` sums damage per tick, one curve for all suits; `redraw` places each suit's kill marker where the sum reaches `kill_hp`.

## Design

- New leaf `unbound/game/armor_hit.hpp`, target `//unbound/game:armor_hit`, no deps. Plain integers, so it does not pull in `suit`, and `physics_world.cpp` can use it in the next plan.
- `//unbound/kinematics:weapon_ttk` gains `//unbound/game:armor_hit`.
- Damage instance: one pellet's impact, one pellet's blast, or one melee swing. Each is reduced on its own.
- Within one tick the model applies all impacts, then all blasts, because `resolveProjectileCollisions` runs before the explosions. `weapon_ttk_sim_test` is the authority: if it disagrees in the next plan, the model's order follows the sim.
- `hitsToKill` for slot rows and the railgun walks shots in order with no timing: per shot all impacts, then all blasts.
- `timeToKill` walks the timed events. It builds them up to `hitsToKill + 1` shots, because the timed order can move which instance straddles the shield.
- `killHitpoints` stays shield plus armor. It is the raw pool, and the page's kill lines read it.
- Viewer: the curve stays raw and suit-independent. Only the kill markers change: they sit on the time the suit really dies, so with a reduction a marker can stand slightly right of where the curve crosses that suit's line. That is correct and is said in the viewer's caption.
- Python and JavaScript each restate the rule in one small function, because neither can call C++. `make_info_page_test.py` covers the Python one; `check_graph_data` ties it to `info_stats`.
- No wire, map, config or key change. `k_suits` is static data.

Numbers: `armor_damage_reduction` 0 on all three rows here; the values arrive in PLAN-armor-reduction-sim.

### Public API sketch

```cpp
// unbound/common/suit/suit_description.hpp, in SuitDescription after `armor`

/// Hitpoints taken off each damage instance that reaches armor. Never applies to the shield.
/// >= 0 for every row.
I32 armor_damage_reduction;
```

```cpp
// unbound/game/armor_hit.hpp

/// \brief How one damage instance divides between a shield and the armor behind it.
struct ArmorHit {
    std::int32_t shield_absorbed = 0;  ///< hitpoints the shield takes
    std::int32_t armor_demand = 0;     ///< hitpoints demanded from armor, after the reduction
};

/// \brief Divides `damage` over `shield`, then reduces what overflows onto armor.
/// \pre `shield >= 0`, `reduction >= 0`.
/// \detail `shield_absorbed = min(shield, max(0, damage))`; `armor_demand = max(0, overflow -
///   reduction)`, `overflow` being `damage - shield_absorbed`. The shield takes its part unreduced,
///   and a hit the shield fully absorbs is not reduced at all. `{0, 0}` for `damage <= 0`.
///   `armor_demand` is not clamped to any armor left. Pure, constexpr.
[[nodiscard]] constexpr ArmorHit splitArmorHit(std::int32_t shield, std::int32_t damage,
                                               std::int32_t reduction);

/// \brief What `damage` demands from armor on a path with no shield in it (a melee swing):
///   `max(0, damage - reduction)`; 0 for `damage <= 0`.
/// \pre `reduction >= 0`.
/// \detail Pure, constexpr.
[[nodiscard]] constexpr std::int32_t reducedArmorDamage(std::int32_t damage,
                                                        std::int32_t reduction);
```

```cpp
// unbound/kinematics/weapon_ttk.hpp

/// \brief The number of shots that kill a fresh `suit`.
/// \detail For `isSlotDamageRow(t)` or `k_railgun`: walks shots in order on a full shield and full
///   armor, applying each shot's `pellets` impacts and then its `pellets` blasts as separate
///   instances through `splitArmorHit` with the suit's `armor_damage_reduction`; the result is the
///   count of shots when armor reaches 0. For `k_melee`: the smallest n >= 1 with
///   `n * reducedArmorDamage(meleeHitArmorDamage(k_melee), reduction) >= armor`. 0 for every other
///   row, `k_shock_lance` included, and when no instance of `t` exceeds the reduction. Pure.
/// \pre `t < weapon::WeaponType::k_count`; `suit < suit::SuitType::k_count`.
[[nodiscard]] std::int32_t hitsToKill(weapon::WeaponType t, suit::SuitType suit);

/// \brief Time from the first tick the trigger is pulled until a fresh `suit` dies to `t`, flight
///   excluded; empty unless `isSlotDamageRow(t)`.
/// \detail Applies instances tick by tick through `splitArmorHit` on a full shield and full armor:
///   shot k's `pellets` impacts on tick `shotTick(t, k)`, its `pellets` blasts `ceil(blast_delay /
///   tick)` later; within one tick impacts before blasts. The result is the first tick armor
///   reaches 0, times the tick. With a reduction of 0 this equals the first tick the cumulative
///   damage reaches `killHitpoints(suit)`. Shield regeneration never enters, as before. Pure.
/// \pre `t < weapon::WeaponType::k_count`; `suit < suit::SuitType::k_count`.
[[nodiscard]] std::optional<NanosecondI64> timeToKill(weapon::WeaponType t, suit::SuitType suit);
```

`info_stats` JSON: each entry of `suits` gains the integer key `armor_damage_reduction`, directly after `armor`. `info_stats_reference` prints `armor_damage_reduction` keyed by suit name, as it does `kill_hp`, and `info_stats_test.py` compares it.

```python
# src/unbound/serve/info_page/make_info_page.py

def pattern_ttk(weapon, suit, shield, tick_s):
    """Seconds until `weapon` (every projectile hits, distance 0) kills `suit` from full `shield`
    and full `suit['armor']`: shot k deals `pellets` separate impacts of impact_hp on its tick and,
    when blast_hp > 0, `pellets` separate blasts of blast_hp blast_delay_ticks later, impacts first
    within a tick. Each instance goes to the shield first; what overflows loses
    suit['armor_damage_reduction'], at least 0, and comes off armor. The result is the first event
    tick on which armor reaches 0, times tick_s; None when no instance exceeds the reduction, or
    the schedule has fewer than two entries."""
```

`graph_json` gains a top-level integer `shield`, and each `suits` entry gains `armor` and `armor_damage_reduction`; every other key is unchanged. `render_suit_table` gains the row label `Damage reduction`, with each suit's `armor_damage_reduction`.

`info_page.html`: `computeSeries` also returns `events`, a list of `{tick, hp}` per instance, impacts before blasts within a tick. A new `killTick(events, suit)` walks them on `data.shield` and `suit.armor` with `suit.armor_damage_reduction`, and `redraw` places the marker from it.

### Blast radius

| Header | Target | Dependents (of 1089) |
|---|---|---|
| `suit_description.hpp`, `suits.hpp` | `//unbound/common:suit` | 769 |
| `armor_hit.hpp` (new) | `//unbound/game:armor_hit` | 0 today |
| `weapon_ttk.hpp` | `//unbound/kinematics:weapon_ttk` | 17 |
| `info_stats.cpp` | `//tools/info_stats:info_stats` | 13 |

`suit_description.hpp` and `suits.hpp` are nearly tree-wide, so they are step 1 on their own: one field, three zeros, one invariant.

Size: 11 changed files (`suit_description.hpp`, `suits.hpp`, `armor_hit.hpp`, `game/BUILD.bazel`, `kinematics/BUILD.bazel`, `weapon_ttk.hpp`, `weapon_ttk.cpp`, `info_stats.cpp`, `info_stats_reference.cc`, `make_info_page.py`, `info_page.html`) plus tests. It spans five modules, over the usual limit. The spread is one readout chain with one line in `common` and a new leaf in `game`, it cannot be cut further without a red `--strict` page build, and no sim code changes. About 100 coder turns.

## Acceptance criteria

- `suit::describe(s).armor_damage_reduction == 0` for every suit, and a `static_assert` rejects a negative value.
- Every `hitsToKill` and `timeToKill` result, and the page's TTK table, equals its value before this plan, because every reduction is 0.
- `weapon_ttk_sim_test` passes unchanged.
- `bazel build //...` passes with the strict info page.
- The page's suit table shows a `Damage reduction` row with three cells.
- The `info_stats` JSON has `armor_damage_reduction` on every suit, and `info_stats_test` passes.

## Test contract

- `splitArmorHit`:
  - Hit below the shield: all absorbed, demand 0, whatever the reduction.
  - Hit exactly equal to the shield: all absorbed, demand 0.
  - Hit past the shield: overflow less the reduction.
  - Empty shield: damage less the reduction.
  - Overflow at or below the reduction: demand 0.
  - `damage` 0 and negative: `{0, 0}`.
  - Reduction 0: `shield_absorbed + armor_demand == damage` for positive damage.
  - A violated precondition is undefined; do not test it.
- `reducedArmorDamage`: above, equal to and below the reduction; non-positive damage; reduction 0 is the identity.
- `hitsToKill`, `timeToKill`:
  - With today's zeros they keep every existing relation, rewritten to the documented walk.
  - The tester cannot set a reduction through `k_suits` here, so the walk's reduction branch is covered by `splitArmorHit` here and by the sim plan's tests.
  - `killHitpoints` is unchanged.
- `info_stats`: the key's presence, position and value per suit.
- `pattern_ttk`: rework the existing cases to the new signature with `armor_damage_reduction` 0, and add cases with a reduction above 0: a hit exactly equal to the shield pays no reduction; a many-pellet weapon pays once per pellet; no instance above the reduction gives None.
- `graph_json`: the three new keys. `render_suit_table`: the row label.
- Smoke: the normal `//src/unbound/serve` info page build with `--strict`.
- Do not test: constants, internals, the JavaScript beyond the strings the page already pins.

## Playtest steps

Open the info page: the TTK table and the viewer read exactly as before, and the suit table shows `Damage reduction` 0 / 0 / 0. Wrong: any TTK cell moved.

## Sequencing

1. `suit_description.hpp`, `suits.hpp`: the field, three zeros, the invariant. Tree-wide rebuild, nothing else in this commit.
2. `armor_hit.hpp`, its target and test. Nothing uses it yet.
3. `weapon_ttk.cpp`, `weapon_ttk.hpp`, `kinematics/BUILD.bazel`, and their tests.
4. `info_stats.cpp`, `info_stats_reference.cc`, and their test.
5. `make_info_page.py`, `info_page.html`, and their test.

Each step builds on its own, because with zeros the old and new rule agree. Requires PLAN-direct-hit-blunt. Runs before PLAN-armor-reduction-sim.

## Open questions

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan's size excess is stated with its reason.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
