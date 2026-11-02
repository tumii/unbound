# PLAN-dps-readouts: one DPS everywhere, direct and splash

Status: ready
Pair: normal
Backlog source: docs/backlog/weapon-balance-pass.md, issue 26-10-28-08 ("Done when every DPS readout in the game shows the same number as the info page"), with the developer's session decisions: exploding rows show direct and splash DPS everywhere; the railgun shows no DPS, but hits to kill and its pouch.
Concept sources: guidance/unbound - numbers - weapons.csv "dps" column (qualitative); guidance/unbound - weapons - public summary.csv. No deviation touches this.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Sixth in the weapon rebalance. Requires PLAN-weapon-ttk-to-game. The plan closes issue 26-10-28-08.

## Goal

A player sees one truthful DPS wherever they look. Exploding weapons show two numbers because a disc that hits directly and a disc that splashes are different weapons in practice, and the design leans on that difference.

## Scope

- In: `WeaponStats::dps` from `sustainedDps`; `sustainedSplashDps`; `splash_dps` on the loadout screen, browser loadout tab, wall signs and info page; railgun hits and refill on the loadout screen, browser tab and signs.
- Out: `shot_damage` and `knockback_ns` (they stay nominal); per-suit DPS; the rating (`nominalDps` stays what the rating test reads); railgun notes on the info page (PLAN-ttk-model-gaps); any DPS for thrown grenades or other unmodelled rows.

## Current state

- `unbound/game/loadout_stats.hpp` `WeaponStats::dps = nominalDps(t)`, set at `loadout_stats.cpp` line 150, with the issue link at line 33. The header's comment names `weapon_rating.hpp` as the source.
- Readers:
  - `unbound/game/sign_text.cpp` line 101 prints `DPS` when above 0.
  - `src/unbound/app/loadout_panel_model.cpp` line 68 always pushes a `dps` line; the header documents the order at line 93.
  - `src/unbound/serve/config_server.cpp` line 375 writes JSON; the shape is documented at `config_server.hpp` lines 191 and 220.
  - `src/unbound/serve/config_page/config_page.html` line 1761 renders it.
- `unbound/game/weapon_ttk.hpp`: `sustainedDps(t)` includes impact and blast; 0 unless `isSlotDamageRow(t)`.
- `tools/info_stats`: prints `dps`. `make_info_page.py` `weapon_row` shows it, with a header list in `weapon_table`.
- `unbound/game/weapon_rating.hpp`'s file comment says the loadout's dps readout calls `nominalDps`; that goes stale here.
- `armReloadNs(ArmItem::k_weapon)` in `unbound/game/arm.hpp` is the railgun's refill per shot.

## Design

- `sustainedSplashDps` sits beside `sustainedDps`, using the same schedule.
- `WeaponStats` gains `splash_dps`, `hits_to_kill` and `pouch_refill_s`. `//unbound/game:loadout_stats` gains `:weapon_ttk`.
- `hits_to_kill` and `pouch_refill_s` are filled only for `k_railgun`, and stay 0 for every other row. A row without DPS shows no DPS line rather than 0. Thrown grenades and other unmodelled rows therefore lose today's rated number too; only the railgun gets a replacement.
- Text, exact:
  - Sign, after the `DPS` line: `SPLASH DPS <round>` when `splash_dps > 0`; `HITS <l>/<m>/<h>` and `REFILL <r> S` for the railgun.
  - Loadout card, after the `dps` line: `splash dps <n>`, a new `StatKey::k_splash_dps`, higher is better. For the railgun, `hits <l>/<m>/<h>` and `refill <r> s`. A row with `dps == 0` omits the `dps` line.
  - Browser tab: the same lines as the card.
  - Info page: a new `Splash` column directly after `DpS`, blank until PLAN-ttk-model-gaps gives blanks their dash.
- JSON: the weapon objects `config_server.cpp` writes at line 370 gain `"splash_dps"`, `"hits_to_kill"` (array in `k_suits` order) and `"refill_s"`. `info_stats` weapons gain `splash_dps`.
- `hits_to_kill` is against each target suit, in `k_suits` order. It reads the shooter's weapon only.
- No sim, wire, map, key or config change.

### Public API sketch

```cpp
// unbound/game/weapon_ttk.hpp

/// \brief `t`'s sustained damage per second from its blasts alone, reloads included: as
///   `sustainedDps`, with `pellets * blast_hp` per shot in place of `shotHitpoints(t)`.
/// \detail 0 for a row without a blast, and 0 unless `isSlotDamageRow(t)`. Always at most
///   `sustainedDps(t)`; equal to it only for a row with `impact_hp == 0`. Pure.
/// \pre `t < weapon::WeaponType::k_count`.
[[nodiscard]] double sustainedSplashDps(weapon::WeaponType t);
```

```cpp
// unbound/game/loadout_stats.hpp, in WeaponStats

double dps = 0.0;         ///< `sustainedDps(type)`; 0 for a row the model does not cover.
double splash_dps = 0.0;  ///< `sustainedSplashDps(type)`; 0 for a row without a blast.
/// `hitsToKill(k_railgun, suit)` in `k_suits` order for `k_railgun`, all 0 for every other row.
std::array<std::int32_t, suit::k_suits.size()> hits_to_kill{};
/// `armReloadNs(ArmItem::k_weapon)` in seconds for `k_railgun`, 0 for every other row.
double pouch_refill_s = 0.0;
```

`weaponStats`' Doxygen, the card line order in `loadout_panel_model.hpp`, the sign lines in `sign_text.hpp` and the JSON shape in `config_server.hpp` are updated to the exact text above, because the tester pins them from those headers.

`info_stats` JSON: each weapon gains the number `splash_dps`, after `dps`, `sustainedSplashDps(type)`; `info_stats_reference` prints the same.

`weapon_table` Doxygen: header `Name, Cat, DpS, Splash, TTK ..., V, R, RoF, DpP, FpP, Notes`; the `Splash` cell is `number(w['splash_dps'], 0)`, blank when 0.

### Blast radius

| Header | Target | Dependents (of 1089) |
|---|---|---|
| `weapon_ttk.hpp` | `//unbound/game:weapon_ttk` | 17 |
| `loadout_stats.hpp` | `//unbound/game:loadout_stats` | 124 |
| `sign_text.hpp` | `//unbound/game:sign_text` | 112 |
| `loadout_panel_model.hpp` | `//src/unbound/app:loadout_panel_model` | 9 |
| `config_server.hpp` | `//src/unbound/serve:serve` | 8 |

`loadout_stats.hpp` and `sign_text.hpp` hold doc and field changes, so each is its own step.

Size: 12 changed files (`weapon_ttk.hpp`, `weapon_ttk.cpp`, `loadout_stats.hpp`, `loadout_stats.cpp`, `game/BUILD.bazel`, `sign_text.hpp`, `sign_text.cpp`, `loadout_panel_model.hpp`, `loadout_panel_model.cpp`, `config_server.hpp`, `config_server.cpp`, `config_page.html`), then `info_stats.cpp`, `info_stats_reference.cc` and `make_info_page.py` in a last step, 15 in all. That is a little over the usual limit and spans game, app, serve and tools. It is one readout through its readers, with no sim code; the last step can be cut into a follow-up if the first four run long. About 110 coder turns.

## Acceptance criteria

- `WeaponStats::dps == sustainedDps(t)` for every firing row.
- `WeaponStats::splash_dps == sustainedSplashDps(t)` for every firing row.
- For every slot row, the loadout card, browser tab, sign and info page's DpS all round to one number.
- Every row with a blast shows both numbers in all four places; every slot row without one shows only `dps`.
- The railgun shows no DPS anywhere, and shows hits to kill for each suit and its refill on the card, browser tab and sign.
- A row with `dps == 0` shows no `dps` line.
- `nominalDps` is read by no production code outside `weapon_rating.hpp`.
- `weapon_rating.hpp`'s file comment no longer names the loadout readout.
- The issue file 26-10-28-08 and its link at `loadout_stats.hpp` are gone.

## Test contract

- `sustainedSplashDps`:
  - Row with blast and direct: below `sustainedDps`, above 0.
  - Row with no blast: 0.
  - Non-slot row: 0.
  - Magazine and non-magazine rows each use the full cycle: the ratio to `sustainedDps` equals `blast_hp / (impact_hp + blast_hp)`.
- `weaponStats`: `dps`, `splash_dps` as relations above, for one row of each class; railgun `hits_to_kill` equals `hitsToKill` per suit and `pouch_refill_s` equals `armReloadNs`; all zero on another row.
- `signLines`: the new lines' text and order for a disc, a chaingun and the railgun; no `DPS` line for the railgun.
- `loadoutPanelModel`: card line order for those three; `k_splash_dps` delta direction.
- `config_server`: the three new keys and their rounding, from `config_server.hpp`'s documented shape.
- `info_stats`: `splash_dps` key. `make_info_page`: header list and cell.
- Smoke: `sign_text_test` end to end for a disc, and `config_server_test`'s loadout JSON.
- Do not test: DPS literals, tuning, constants. Update any test that pins a rated DPS on a readout to the relation.

## Playtest steps

Loadout screen, `./play --host`, each suit: pick disc S. The card reads `dps` and `splash dps`, and the same two numbers appear on the wall sign, in the browser tab (`./play --configure`) and on the info page. Pick chaingun S: one number. Pick the railgun: no `dps`, `hits` with three numbers, `refill 30 s`. Wrong: any two places disagree. Check at 720p and 1080p that the extra line fits the card and the sign. Over-corrected: the card overflows or the sign truncates.

## Sequencing

1. `sustainedSplashDps` in `weapon_ttk.hpp` and `.cpp`, with its test.
2. `loadout_stats.hpp`, `loadout_stats.cpp`, `game/BUILD.bazel`: fields and `dps` swap, with the tests they break. The issue link goes here.
3. `sign_text.hpp`, `sign_text.cpp`.
4. `loadout_panel_model.hpp`, `.cpp`.
5. `config_server.hpp`, `.cpp`, `config_page.html`.
6. `info_stats.cpp`, `info_stats_reference.cc`, `make_info_page.py`. Delete the issue file.

Each step builds on its own, since a reader that has not moved yet still compiles. Can run in parallel with PLAN-weapon-test-decoupling (disjoint files), but not with PLAN-ttk-model-gaps (`weapon_ttk.*`, `info_stats`, `make_info_page.py`).

## Open questions

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan's slight size excess is stated with a cut point.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
