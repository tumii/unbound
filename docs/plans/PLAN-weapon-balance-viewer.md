# PLAN-weapon-balance-viewer: Damage-over-time viewer and one weapon table on the info page

Status: ready
Pair: normal
Backlog source: none (requested directly by the developer; the request is quoted under "Developer request")
Concept sources: none (presentation of the game's own tables); `guidance/deviation-mortar-fuse.md` (the mortar arms 0.5 s after launch) decides the mortar's arming delay
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Developer request

> add an interactive view to the info page -> equipment -> weapons. [...] a graphic representation of damage over time with horizontal lines marking L/M/H health. There shall be a check mark matrix to the left with weapon type rows and size columns. We can also cluster sidearms here (i.e. one row would be grenade launchers: x x x x with one field for thumper, S, M, and L (full name as tool tip), columns are headed SA, S, M, L. The step line graph shall consider spin-up times/arming times, but no flight time. Add an accuracy slider (e.g. 80% drops every 5th damage tick) and alpha slider (distance from target (default so zero which factors in direct hit damage, small values zero any direct hit damage and only compute from splash). All computations shall be done purely from the numbers in the code. No number shall be duplicated, I want to be able to change the values in code, rebuild and have the updated graphs available! Graph line color is from the weapon's, SA is dotted, S dashed, M normal, L fat (or double line if available). TTK for the armors is marked (line down from where the damage hits the health line, no further annotation with text, but hover over weapon and time. View shall be pan and zoom able. View default x max 5s. View default y max 3000 DMG. (Later changed by the developer: y max 5000.)
>
> The tables can be unified to one table below the weapon cards with columns Name, Cat, DpS, TTK L, TTK M, TTK H, V, R, RoF, DpP, FpP, Notes, where V is muzzle velocity, R is splash radius, DpP is damage per projectile, FpP is force per projectile. Notes has all other traits like: Shock, Magazine size and reload times, Only Arm Slot, time to arm, bouncy, sticky, (impact has no note, it is default),... mines/grenades have no rows, just the payloads.

## Goal

The developer balances weapons by editing the C++ tables and wants to see the effect without a spreadsheet: after `bazel build //src/unbound/serve:info_page` the equipment tab shows each weapon's cumulative damage over time against the three suits' kill pools, with accuracy and stand-off distance as live knobs, and one sortable-by-eye table with every weapon's numbers.
Every number on the page comes from `//tools/info_stats` (the game's tables and the functions the sim uses); the page holds formulas, never values.

## Scope

- In:
  - `info_stats` emits the data the viewer needs (shot schedule per weapon from `shotTick`, per-projectile hit split, blast delay in ticks including the arming delay, blast radius and full-falloff radius, weapon colour, kill pool per suit, tick length, fuse traits).
  - The direct-hit model counts a fused row's arming delay: the blast of a row whose `Fuse::arm_delay > 0` lands `arm_delay` after the hit (the mortar). Table TTK and graph agree.
  - The weapons section gets a "Damage over time" viewer: check-mark matrix (rows = weapon families with their sidearm, columns SA, S, M, L), SVG step-line graph, accuracy slider, alpha (stand-off distance) slider, kill-pool lines, TTK markers, hover tooltip, pan and zoom.
  - The per-card tables and the grenade chassis x payload matrix are replaced by one table below the weapon cards; grenades and mines appear as one row per payload.
- Out (non-goals and follow-ups):
  - Flight time, target motion, shield regeneration (the graph is cumulative damage dealt; the existing model already argues regen never enters at 100 % accuracy).
  - Graph lines for rows the game does not model on a schedule: railgun, boom blaster, ball launcher, melee, grenades, mines, deployables (they stay in the table).
  - The shock payload's energy-dependent term (`shockHitpoints`); a shock row's damage excludes it, its Notes say "shock".
  - Sorting or filtering the table, persisting the viewer state, exporting the graph.
  - Grenade chassis fuse timings beyond what the payload rows' Notes name (follow-up if the developer wants the chassis back).
  - A JavaScript test harness (ISSUE 26-10-28-03 tracks it; this plan does not close it).

## Current state

- `tools/info_stats/info_stats.cpp`: prints `{global, suits, weapons}` JSON; per weapon among others `category`, `family`, `pellets`, `cooldown_s`, `speed_kmh`, `hit_impulse`, `magazine`, `reload_s`, `spinup_s`, `blast_radius_m`, `blast_hp`, `blast_push`, `impact_hp`, `blast_delay_s`, `shot_hp`, `dps`, `to_kill[]`, `ttk_s[]` (suit order of `suit::k_suits`). Built into `//src/unbound/serve:info_stats_json` by a genrule.
- `unbound/kinematics/weapon_ttk.hpp/.cpp`: `isSlotDamageRow`, `directHit` (`DirectHit{impact_hp, blast_hp, blast_delay, pellets}`; `blast_delay` is the sticky `fuse_after_impact` only), `shotHitpoints`, `shotTick` (periodic per magazine), `sustainedDps`, `hitsToKill`, `timeToKill`. Internal helpers `ticksCovering`, `killPool` in the anonymous namespace. Tests: `unbound/kinematics/weapon_ttk_test.cc`, `src/unbound/physics/weapon_ttk_sim_test.cc` (skips `k_mortar`).
- `unbound/kinematics/explosion.hpp`: `explosionFalloff(Explosion const&, Vec3d const&)`: 1 up to R/2, linear to 0 at R; the literal 0.5 is inline.
- `unbound/common/weapon/fuse.hpp`: `Fuse{bounce_window, arm_delay, fuse_after_impact, hard_fuse, proximity_radius}`; only the mortar has `arm_delay` (0.5 s, see `guidance/deviation-mortar-fuse.md`).
- `unbound/common/weapon/weapons.hpp`: `weapon::color(WeaponType)` (projectile colour mixed with a tinting payload's); S/M/L of a family share it.
- `src/unbound/serve/info_page/make_info_page.py`: `weapon_group`, `per_shot`, `ttk`, `knockback`, `WEAPON_COLUMNS`, `weapon_card` (picture stub, traits, size table), `render_weapon_group`, `render_grenades` (chassis x payload matrix), `render_stats` (fills `WEAPONS_SIDEARM`, `WEAPONS_SIZED`, `WEAPONS_MELEE`, `WEAPONS_ARM`, `WEAPONS_DEPLOYABLE`, `GRENADES`). No py_test exists for it.
- `src/unbound/serve/info_page/info_page.html`: section `#equipment-weapons` (lines ~433-455) with the markers above and the explanatory `<p class="dim">`; one ES5 IIFE router script at the end; CSS tokens `--accent`, `--dim`, `--line`, `--text`, `--mono`.
- `src/unbound/serve/BUILD.bazel`: genrules `:info_stats_json` and `:info_page` (`--strict`).
- Issues touched: `nit-26-10-28-10-ttk-model-gaps.md` (mortar point-blank TTK reads 0.00 s; this plan models the arming delay but does not sim-check it, so the issue stays open; the orchestrator rewords its mortar bullet to "the arming-delay model is not sim-checked"). `low-26-10-28-03-page-script-unparsed.md` stays open.

## Design

### Data flow

```
C++ tables -> weapon_ttk / explosion (pure) -> info_stats JSON -> make_info_page.py -> info.html
                                                                    (matrix HTML, table HTML,
                                                                     graph JSON in a <script type="application/json">)
info.html JS: reads the graph JSON, computes the step series per selected weapon for the
              slider values, draws SVG.
```

No new dependency edge: `tools/info_stats` already depends on `common`, `game`, `kinematics`.

### C++ changes (kinematics)

1. `unbound/kinematics/explosion.hpp`: new constant `k_explosion_full_falloff_fraction = 0.5` (the existing literal, now named) and `explosionFalloffAt(MilliMeterF64 radius, MilliMeterF64 distance)`; `explosionFalloff` computes the distance and returns `explosionFalloffAt(explosionRadius(e), distance)`. Behaviour unchanged.
2. `unbound/kinematics/weapon_ttk.hpp/.cpp`:
   - `DirectHit::blast_delay` becomes `max(sticky fuse_after_impact, Fuse::arm_delay)` for a row with a Fuse (sticky term only for `k_sticky` rows, as today). Engineering choice that implements the request "consider arming times, no flight time": the round reaches the target at launch, an unarmed fused round deals its impact and the blast follows when it arms (proximity at point-blank). Only the mortar changes today; its table TTK moves from 0.00 s to about its arm delay for the light suit.
   - Public `killHitpoints(suit::SuitType)` replaces the anonymous `killPool` (same value: shield max + armor).
   - Public `ticksCovering(NanosecondI64)` moves out of the anonymous namespace (same behaviour) so `info_stats` emits tick counts the model itself uses.
   - `src/unbound/physics/weapon_ttk_sim_test.cc` keeps skipping the mortar (unchanged).

### info_stats additions

`global`: `tick_s` (`k_physics_tick_ns` / 1e9), `full_falloff_fraction` (`k_explosion_full_falloff_fraction`).
Per suit: `kill_hp` = `killHitpoints(type)`.
Per weapon (all rows; values 0 / empty where not applicable):
- `color`: `"#rrggbb"` from `weapon::color(type)` (alpha dropped).
- `shot_ticks`: `[shotTick(t,0), ..., shotTick(t,N)]` with `N = max(1, magazineRounds(t))` when `isSlotDamageRow(t)`, else `[]`. Shot k leaves on tick `shot_ticks[k % N] + floor(k / N) * (shot_ticks[N] - shot_ticks[0])` (this is exactly `shotTick`'s periodicity).
- `blast_delay_ticks`: `ticksCovering(directHit(t)->blast_delay)`, 0 without a direct hit. `blast_delay_s` stays and now includes the arming delay.
- `arm_delay_s`, `fuse_after_impact_s`, `bounce_window_s`, `hard_fuse_s`: from `extension<weapon::Fuse>(t)`, 0 without one.
- `graphed`: `isSlotDamageRow(t)`.

### Damage model the page computes (JS, mirrored once in Python for the build check)

Inputs: weapon `w`, accuracy `p` (integer percent, 0..100), stand-off distance `a` (metres, >= 0).
- Projectile index `j = k * pellets + i` for pellet i of shot k. Projectile j misses iff `floor((j + 1) * (100 - p) / 100) > floor(j * (100 - p) / 100)` (integer arithmetic). p = 80 misses j = 4, 9, 14, ...: every 5th; p = 100 never misses; p = 0 always misses.
- A hitting projectile adds `a == 0 ? impact_hp : 0` on its shot tick and `blast_hp * f(a)` on shot tick + `blast_delay_ticks`, with `f(a) = 1` for `a <= full`, `(R - a) / (R - full)` for `full < a < R`, 0 for `a >= R`, `R = blast_radius_m`, `full = full_falloff_fraction * R` (the same piecewise form `explosionFalloffAt` documents; R = 0 gives 0).
- The series is the cumulative sum over ticks, as steps (value constant between events, jump on the event tick). Time = tick * `tick_s`.
- TTK for suit s: the first event time at which the cumulative sum reaches `kill_hp[s]`; none if not reached before the series' horizon (the view's right edge, at most 600 s).
- At p = 100 and a = 0 this is `timeToKill`'s model: same events, same ticks. The generator's check (below) proves the emitted data reproduces `ttk_s`.

Where accuracy "drops every 5th damage tick": it is applied per projectile, so a single-pellet weapon drops every 5th shot (its impact and its blast together) and the shotgun every 5th pellet.

### Generator (`make_info_page.py`)

New pure functions (names fixed; docstrings carry the contract below):
- `graph_rows(weapons)`: the matrix rows. Each graphed weapon (`graphed` true, family not `flag`) belongs to a row keyed by its family; a sidearm joins a sized family per `SIDEARM_ROWS = {'thumper': 'grenade_launcher', 'pistol': 'chaingun'}` (decision: the thumper is the grenade launcher's sidearm, as the developer said; the pistol fires the chaingun's light bullet; the shotgun keeps a row of its own with only SA). Returns a list of `(row title, {column: weapon})` with columns `'SA'`, `'S'`, `'M'`, `'L'` from `category` (`side_arm` -> SA, else `SIZE_LABELS`); row order: the families in `LEAD_FAMILIES = ('disc_launcher', 'chaingun', 'grenade_launcher')` first, in that order (developer: the disc launcher is the canonical reference), then the remaining rows in first-appearance order of their sized family (a sidearm-only row at its sidearm's position). The row title is `family_title` of the sized rows (or the sidearm's display name for a sidearm-only row). A `SIDEARM_ROWS` key or value that matches no graphed weapon's `name`/`family` raises `ValueError` (the build fails; a renamed weapon is noticed).
- `pattern_ttk(weapon, kill_hp, tick_s)`: the model above at p = 100, a = 0; returns seconds or None.
- `check_graph_data(stats)`: for every graphed weapon and suit, `pattern_ttk` equals `ttk_s[i]` within `tick_s / 2`, else raises `ValueError` naming the weapon and suit. Called by `build` always (not only with `--strict`).
- `render_graph_matrix(weapons)`: the matrix HTML (below).
- `graph_json(stats)`: the compact JSON the page script reads: `{tick_s, full_falloff_fraction, suits: [{name, display_name, kill_hp}], weapons: [{name, display_name, column, color, shot_ticks, pellets, impact_hp, blast_hp, blast_delay_ticks, blast_radius_m}]}` for graphed weapons only; `</` escaped as `<\/`.
- `weapon_table(weapons)`: the unified table HTML (below).
- Removed: `WEAPON_COLUMNS`, `per_shot`, `knockback`, the table part of `weapon_card`, `render_grenades`. `weapon_card` keeps picture stub, title, traits.

Template markers after the change: `WEAPONS_SIDEARM`, `WEAPONS_SIZED`, `WEAPONS_MELEE`, `WEAPONS_ARM`, `WEAPONS_DEPLOYABLE` (cards only), `GRENADE_NOTE` (the existing "thrown at ... one every ..." sentence), new `WEAPON_GRAPH_MATRIX`, `WEAPON_GRAPH_DATA`, `WEAPON_TABLE`. `GRENADES` is removed.

### Section layout (`#equipment-weapons`)

Order: pitch line; the card groups as today (sidearms, sized, melee, arm, grenades and mines with `GRENADE_NOTE`, deployables); then `<h4 class="group" id="equipment-damage">Damage over time</h4>` with the viewer; then `<h4 class="group" id="equipment-weapon-table">All weapons</h4>` with the explanatory `<p class="dim">` (rewritten for the new columns) and the table.
Router: `#equipment/damage` and `#equipment/weapon-table` scroll to them like the existing parts.

### Viewer

Layout: a flex row, matrix left (fixed width), graph right (fills); below 700 px the matrix stacks above the graph. Sliders under the graph.

- Matrix: `<table class="graph-matrix">`, head row `SA S M L`, one row per `graph_rows` entry, `th` = row title, each cell a checkbox (`data-weapon="<name>"`, `title="<display_name>"`, `aria-label` the same) or empty. The checkbox's label carries a small swatch in the weapon's colour and line style. Clicking a column head toggles every box in the column (all on if any is off, else all off); clicking a row head does the same for the row. Default: the M column checked.
- Graph: one inline `<svg>` (viewBox in CSS pixels, redrawn on change; no library, no external resource). Axes with tick labels (time in s, damage in hp), nice step sizes (1, 2, 5 x 10^n) for the visible range.
- Default view: x 0..5 s, y 0..5000 hp (developer's numbers; all three kill pools are in view today).
- Kill-pool lines: one horizontal dashed line per suit at `kill_hp`, in `--dim`, labelled `L`, `M`, `H` at the right edge (the only text in the plot).
- Series: per checked weapon, an SVG `<path>` of the step series over the visible x range, stroke = weapon colour; style by column: SA `stroke-dasharray` dotted (1.5 px dots), S dashed, M solid 1.5 px, L double line (a 4.5 px stroke in the colour with a 1.5 px stroke in the page background on top).
- TTK markers: for each checked weapon and each suit whose pool is reached within the computed horizon, a vertical line in the weapon's colour and style from the crossing point (`ttk`, `kill_hp`) down to the x axis. No text.
- Hover: a transparent 10 px wide hit path over each series and each marker; the tooltip (an absolutely positioned `div`) shows the weapon's display name and the time under the pointer (series) or the TTK (marker) as `0.00 s`, nothing else. Touch: tap shows the tooltip.
- Pan and zoom: pointer drag pans; wheel zooms both axes around the pointer (factor 1.15 per notch), Shift+wheel x only, Alt+wheel y only; two-pointer pinch zooms both axes; double-click (double-tap) resets to the default view. The lower bound of each axis is clamped at 0; x span 0.05..600 s, y span 50..10^6 hp. Wheel over the graph does not scroll the page (`preventDefault`); elsewhere the page scrolls.
- Sliders (`<input type="range">` with a live value readout):
  - Accuracy: 0..100 %, step 1, default 100.
  - Alpha (stand-off distance): 0..max blast radius of the graphed weapons in m, step 0.1, default 0. Label "distance from target"; at 0 the direct hit counts (impact + full blast), above 0 the impact is dropped and only the falloff-scaled blast counts. The maximum comes from the data, never a literal.
- Redraw on every input change and on resize (`ResizeObserver`), batched with `requestAnimationFrame`. Series are computed up to the current x max only.
- The script reads `document.getElementById('weapon-graph-data').textContent` and is a second IIFE after the router, ES5 style like the router (`var`, `function`), no globals.

### Unified table

One `<table class="stats compact weapon-table">` below the cards, columns exactly `Name, Cat, DpS, TTK L, TTK M, TTK H, V, R, RoF, DpP, FpP, Notes` (TTK heads use each suit's initial from `display_name`, in `k_suits` order). Rows: every weapon whose `weapon_group` is not None and not `deployable`, grenades and mines excluded; then one row per grenade/mine payload. Order (developer: same as the matrix): first the matrix rows in matrix order, each as its sidearm then S, M, L; then the remaining shown weapons in `k_weapons` order (unclustered sidearms, unmodelled sized rows such as the boom blaster), then melee, arm (railgun, grapple), payload rows.
Cells (blank where the value is 0 or absent):
- Name: `display_name`, linked to its card (`#equipment/weapon-<family slug>`).
- Cat: `SA`, `S`, `M`, `L`, `Arm`, `Melee`; payload rows `Arm`.
- DpS: `number(dps, 0)`.
- TTK L/M/H: the existing format `0.67 s (2)` / `(2)` / blank.
- V: `number(speed_kmh, 0) km/h`.
- R: `number(blast_radius_m, 1) m`.
- RoF: `number(1 / cooldown_s, 1)/s`.
- DpP: `impact_hp + blast_hp` (one pellet's direct hit); melee rows `impact_hp` (the melee value info_stats already writes there).
- FpP: `number(hit_impulse + blast_push, 0) N·s`.
- Notes, comma-separated in this order, each only when it applies: `shock` (payload shock), `N pellets` (pellets > 1), `automatic`, `spin-up X s`, `magazine N / X s reload`, `arms after X s` (arm_delay), `bouncy` (behavior bouncy), `sticky, blast after X s` (behavior sticky; fuse_after_impact), `only arm slot` (category arm), `ignores shield` (melee). Impact behaviour gets no note.
- Payload rows: Name `<payload_display> payload`; DpP `blast_hp`, R, FpP `blast_push`, RoF from the grenade cooldown; Notes: the payload's own notes (`shock`) then `grenade: <chassis list>; mine: <chassis list>` from the rows' `behavior_display`. When the chassis of one payload disagree on a value, the cell shows `min–max`.

## Public API sketch

```cpp
// unbound/kinematics/explosion.hpp
/// \brief The fraction of a blast's radius out to which its falloff is 1.
inline constexpr double k_explosion_full_falloff_fraction = 0.5;

/// \brief Blast falloff at `distance` from the centre of a blast of `radius`: 1 for
///   distance <= k_explosion_full_falloff_fraction * radius, then linear to 0 at radius, 0 for
///   distance >= radius; 0 everywhere when radius <= 0.
/// \pre distance >= 0.
/// \detail Non-increasing in distance, strictly decreasing between the full-falloff distance and
///   radius. explosionFalloff is this at the Euclidean distance. Pure.
[[nodiscard]] double explosionFalloffAt(MilliMeterF64 radius, MilliMeterF64 distance);

// unbound/kinematics/weapon_ttk.hpp
/// DirectHit::blast_delay (doc changed): hit to blast: the larger of Fuse::fuse_after_impact of a
///   k_sticky row and Fuse::arm_delay of any fused row; 0 without a Fuse.

/// \brief Whole ticks covering `duration`: ceil(duration / k_physics_tick_ns), 0 for a
///   non-positive duration. Pure.
[[nodiscard]] std::int64_t ticksCovering(NanosecondI64 duration);

/// \brief The hitpoints a fresh `suit` loses before dying: k_shield_max_hitpoints plus its armor.
/// \pre suit < suit::SuitType::k_count.
[[nodiscard]] std::int64_t killHitpoints(suit::SuitType suit);
```

`timeToKill`, `hitsToKill`, `shotHitpoints`, `sustainedDps` keep their contracts; `timeToKill`'s `\detail` already speaks of `blast_delay` and now covers the arming delay through it.

Generator (Python, docstrings as the contract; the tester imports the module):

```python
SIDEARM_ROWS = {'thumper': 'grenade_launcher', 'pistol': 'chaingun'}
LEAD_FAMILIES = ('disc_launcher', 'chaingun', 'grenade_launcher')

def graph_rows(weapons):
    """Matrix rows for the graphed weapons (`graphed` true): list of (title, {column: weapon})
    with columns among 'SA', 'S', 'M', 'L'. A sidearm named in SIDEARM_ROWS joins the row of that
    family; any other sidearm gets a row of its own. LEAD_FAMILIES rows first, in
    that order, then the rest in first-appearance order of their sized family.
    Raises ValueError when a SIDEARM_ROWS key or value names no graphed weapon or family."""

def pattern_ttk(weapon, kill_hp, tick_s):
    """Seconds until the cumulative direct-hit damage of `weapon` (every projectile hits,
    distance 0) reaches `kill_hp`: events from shot_ticks (periodic), pellets, impact_hp,
    blast_hp, blast_delay_ticks; None when kill_hp is never reached because a shot deals 0."""

def check_graph_data(stats):
    """Raises ValueError naming weapon and suit when pattern_ttk of a graphed weapon differs
    from its ttk_s entry by more than tick_s / 2; returns None otherwise."""

def graph_json(stats):
    """The viewer's data as a JSON string (keys listed in the plan's Design), graphed weapons
    only, with '</' written as '<\\/'."""

def weapon_table(weapons):
    """The unified weapon table HTML: header Name, Cat, DpS, TTK L, TTK M, TTK H, V, R, RoF,
    DpP, FpP, Notes; one row per shown non-grenade, non-mine, non-deployable weapon, then one row
    per grenade/mine payload named '<payload_display> payload'."""
```

## Acceptance criteria

1. `bazel build //...` and `tools/run_tests.sh` pass; `unused_deps.py --check`, `dependency-graph.sh --check`, `check_docs_refs.py --check` pass.
2. `explosionFalloff` returns the same values as before for every input (only the literal moved into `k_explosion_full_falloff_fraction`).
3. `directHit(k_mortar)->blast_delay` equals the mortar's `Fuse::arm_delay`; every other row's `DirectHit` is unchanged.
4. `info_stats` output contains every key listed under "info_stats additions"; `shot_ticks` has `max(1, magazine) + 1` entries for every slot row and is empty otherwise; `kill_hp` equals shield + armor for each suit.
5. The build fails (generator exits 1 with the weapon and suit named) when the emitted schedule does not reproduce `ttk_s`.
6. No weapon, suit or tuning number is written in `info_page.html` or `make_info_page.py`; the only literals are view defaults (5 s, 5000 hp, zoom factor, span limits), slider steps, layout sizes and `SIDEARM_ROWS`. Changing a cooldown, magazine, spin-up, fuse, radius or impulse in C++ and rebuilding changes the graph and table.
7. The matrix has columns SA, S, M, L; the grenade launcher row holds Thumper in SA and Grenade Launcher S, M, L; each checkbox's tooltip is the full display name; column and row heads toggle their boxes; the M column is checked on load.
8. Line styles: SA dotted, S dashed, M solid, L double line, all in `weapon::color`.
9. Three horizontal kill-pool lines labelled L, M, H at `kill_hp`.
10. For each checked weapon a vertical TTK line per reached kill pool; hovering a series or a marker shows the weapon's display name and a time, nothing else.
11. At accuracy 100 % and distance 0 the TTK markers sit at the table's TTK for every graphed weapon (within one tick).
12. At 80 % accuracy every 5th projectile is missing from the series (the 5th, 10th, ... step of a single-pellet weapon does not rise).
13. Distance > 0 removes the impact steps; distance >= R removes a weapon's blast steps; non-exploding weapons stay flat at distance > 0.
14. Default view x 0..5 s, y 0..5000 hp; drag pans, wheel/pinch zooms, double-click resets; axes never show negative values.
15. The weapon cards have no tables; the grenade chassis x payload matrix is gone; one table with exactly the twelve columns follows the cards; grenades and mines appear only as payload rows.
16. The page has no external resource and no horizontal overflow at 390 px and 1280 px wide.

## Test contract

C++ (tester, `unbound/kinematics/` tests):
- `explosionFalloffAt`: radius <= 0 -> 0 for any distance; distance 0 and distance = full fraction x radius -> 1; distance strictly between -> in (0, 1) and decreasing; distance = radius and beyond -> 0. Agreement with `explosionFalloff` for a target at the same distance along x, y and z.
- `ticksCovering`: 0 and negative -> 0; exactly one tick -> 1; one tick + 1 ns -> 2.
- `killHitpoints`: equals `k_shield_max_hitpoints + describe(suit).armor` for each suit; strictly increasing light < medium < heavy is NOT asserted (tuning).
- `directHit`: for every row with a Fuse whose `arm_delay > 0`, `blast_delay >= arm_delay`; for a sticky row `blast_delay >= fuse_after_impact`; for a row without a Fuse `blast_delay == 0`. `timeToKill(k_mortar, s)` is at least `arm_delay` rounded up to ticks when `hitsToKill(k_mortar, s) == 1` and the impact alone does not kill.
- Existing `weapon_ttk_test.cc` pins that relied on the mortar's old zero delay are updated, not deleted.

Python (tester, new `py_test` `//src/unbound/serve:make_info_page_test` importing the generator; fixtures are hand-built minimal weapon dicts, not the real JSON):
- `graph_rows`: thumper and grenade_launcher S/M/L in one row with SA/S/M/L; a sidearm not in `SIDEARM_ROWS` alone in SA; a non-graphed weapon absent; a `SIDEARM_ROWS` target missing -> `ValueError`.
- `pattern_ttk`: single-pellet weapon without magazine -> shot index `ceil(kill/shot)-1` times interval; magazine weapon crossing a reload; multi-pellet; blast delay where a later impact lands before an earlier blast; zero damage -> None.
- `check_graph_data`: consistent fixture -> None; a fixture with `ttk_s` off by two ticks -> `ValueError` whose message names the weapon.
- `graph_json`: parses as JSON; only graphed weapons; a display name containing `</script>` comes out without `</`.
- `weapon_table`: header has the twelve column names in order; four grenade + four mine rows of four payloads -> four payload rows; a row with `pellets > 1` has "pellets" in Notes, an impact row has no behaviour note, a shock payload has "shock".
- Smoke: the genrule `:info_page` output contains `id="weapon-graph-data"`, the matrix table and the weapon table (extend `config_server_test.cc`'s `GetInfoServesTheInfoPage` by substring checks only).
- Do not test: colours, exact TTK values, line widths, slider ranges, view defaults.

## Playtest steps

`bazel build //src/unbound/serve:info_page`, open `bazel-bin/src/unbound/serve/info.html` in a desktop browser at 1280 px and in a phone-width window (390 px), equipment -> weapons -> Damage over time.

- P-INFO-xx Viewer defaults: M column checked, x 0..5 s, y 0..5000; L, M and H lines visible. Wrong: empty graph, all boxes checked, or lines in grey.
- P-INFO-xx Styles: check the grenade launcher row: thumper dotted, S dashed, M solid, L double, all one colour.
- P-INFO-xx TTK agreement: for disc launcher M and chaingun M the vertical markers sit at the table's TTK L/M (hover shows the same seconds).
- P-INFO-xx Accuracy: chaingun S at 80 %: every 5th step missing; markers move right. Over-corrected: steps missing at random places, or the first shot missing.
- P-INFO-xx Distance: disc launcher M, distance 0 -> impact + blast; small distance -> slightly lower steps (impact gone); beyond the blast radius -> flat line; chaingun flat for any distance > 0.
- P-INFO-xx Mortar: L column, mortar's step rises at the arm delay after the trigger (impact step first at 0).
- P-INFO-xx Pan/zoom: drag, wheel, Shift/Alt wheel, pinch on a touch device, double-click reset; the page does not scroll while wheeling over the graph.
- P-INFO-xx Rebuild: change the chaingun M cooldown in `weapons.hpp`, rebuild the page, the graph and table follow. (Revert afterwards.)

## Sequencing

1. `explosion.hpp`: constant + `explosionFalloffAt`, `explosionFalloff` delegating. Build and test.
2. `weapon_ttk.hpp/.cpp`: public `ticksCovering`, `killHitpoints`; `blast_delay` with arm delay; adjust the existing `weapon_ttk_test.cc` pins the mortar change breaks. Build and test.
3. `info_stats.cpp`: new keys (`kinematics:explosion` dep if not already transitively declared; run `unused_deps.py`). Old keys stay, so the page builds unchanged.
4. Generator: `graph_rows`, `pattern_ttk`, `check_graph_data` (wired into `build`), `graph_json`, `weapon_table`, `GRENADE_NOTE`; template: new markers and section order, card tables and matrix removed, `GRENADES` gone. Page builds with the table and a static matrix, no script yet.
5. Template: viewer CSS and the viewer script.
6. `src/unbound/serve/BUILD.bazel`: `py_test` target skeleton for the tester (`srcs` the test file, `deps` none, `data` none; the generator imported by path). Docs: MAP.md serve line names the viewer in one clause; STATUS.md info-page bullet one sentence (orchestrator).

Steps 1-3 touch only C++ and can run in parallel with any plan not touching `weapon_ttk` or `info_stats`. Steps 4-5 conflict with any plan editing `make_info_page.py` or `info_page.html`.

## Open questions

(none)

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (game tables via info_stats; view defaults from the developer; zoom factor, spans, sizes are stated engineering choices).
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Simulation invariants in GUIDELINES.md hold (no sim change; `directHit` is a presentation model, `stepWorld` untouched).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
