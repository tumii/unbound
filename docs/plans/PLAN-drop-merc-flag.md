# PLAN-drop-merc-flag: a MERC flag on drop's sphere, in play only where flag scoring counts

Status: ready
Pair: normal
Backlog source: none (developer request in the planning session: "add a flag spawn on top of the drop map that spawns a MERC flag in ftdm and rabbit")
Concept sources: guidance/unbound - gametypes.csv, tdm row "each team as n lifes + every player has 2 spare ones (after team lifes are used up); there is a flag, who holds it scores double". No deviation or under-playtest file touches it.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The rabbit and ftdm presets score around a MERC (team 0) flag, but today only rabbit_hole has a MERC stand. This plan gives `drop` a MERC stand on top of its big central sphere. A MERC flag now exists only while flag scoring changes the score. So drop keeps its clean duel (the shipped default) and gets a flag in rabbit and ftdm. This holds whether the mode comes from the preset name or from a `.server.cfg` file.

## Scope

- In:
  - `flagScoringOn(ModeRules)` and `seededFlags(map, rules)` in a new server leaf.
  - `GameServer` creates flags through `seededFlags` and re-creates them when `setModeRules` flips the rule.
  - The client draws only the stands whose flag is in the world (`standsWithFlags` in `buildFrameScene`).
  - drop's generator writes a team-0 stand at the sphere apex, and `drop.json` is regenerated.
- Out:
  - Team flags (1, 2) are untouched: they spawn in every mode as today.
  - No per-stand mode field in the map format.
  - No bot flag-seeking.
  - No change to scoring numbers or presets.
  - No other map gets a stand.
  - No change to the chat or `/list` text.
- Decided side effect (developer): rabbit_hole in a non-scoring mode has no MERC flag and draws no stand. That covers plain ffa, tdm, duel, ctf and roam. Only rabbit_hole and drop author team-0 stands; every other shipped map's stands are team 1 and 2, the tutorial's included.

## Current state

- **Flag creation.** `initialFlags(GameMap const&)` (`src/unbound/physics/flag.hpp`) returns one `FlagState` per `k_flag_stand` objective in every mode, with the stand rounded to mm by `llround`.
  - Its only non-test caller is `GameServer` (`src/unbound/server/game_server.cpp`): both constructors and `resetWorld` (when the given flags are empty), and the `ResetFlags` edit in `applyEdits`.
  - The `ResetFlags` edit also gives every carrier (`arm.item == k_flag`) its arm item back. It carries `// ISSUE 26-11-03-19`.
- **When rules are set.** `GameServer::setModeRules` runs `SetModeRules` through `actOnMatch` and never touches flags.
  - Hosted, dedicated and local sessions construct the server first and call `setModeRules` before the first tick: `session/host_session.cpp:139`, `dedicated_server.cpp:82`, `local_session.cpp:212`.
  - `/mode` and `/map` set the rules, then rebuild the world (`host_commands.cpp` `rebuildOnActiveMap` → `GameHost::changeMap` → `resetWorld`; locally `local_commands.cpp`).
  - `resetWorld` ends with `setModeRules(modeRules())`.
  - `ModeRules{}` defaults to `scoring = k_none`, `flag_kill_holder = flag_kill_others = 1`, `flag_hold_score = 0` (`unbound/game/game_mode.hpp`).
- **Presets.** `k_mode_presets` (`unbound/game/rule_settings.hpp`) has:
  - rabbit = `k_ffa` (scoring `k_kills`, `team_count` 0) with holder 10, others 0, hold 1;
  - ftdm = `k_tdm` (scoring `k_lives`, `team_count` 2) with holder 2, others 1, hold 0.
  - `configs/rabbit.server.cfg` and `configs/ftdm.server.cfg` reach the same values as plain `game_mode = ffa`/`tdm` plus the flag keys. So the server cannot rely on the preset name.
- **Flag scoring** (`rules/match.cpp` `stepMatch` step 5, `flagKillMultiplier`):
  - Under `k_kills` a kill banks `flag_kill_holder` or `flag_kill_others`, and under `k_lives` an enemy kill costs the same multiplier.
  - Teamless `k_kills` with `flag_hold_score > 0` banks hold score per second carried.
  - Any other scoring kind ignores the flag numbers.
- **Stands on the client.** `flagStandObjectives(map)` (`world/spawn_zone.hpp`) feeds `app/main.cpp:658` and `:1286` and `tools/scene_viewer/scene_viewer.cpp:430`.
  - The stands travel through `AssemblyContext::flag_stands` into `FrameSceneInput::flag_stands`.
  - `buildFrameScene` (`shell/frame_scene.cpp:131`) copies them straight into `FrameScene::flag_stands`, which both renderers draw.
  - Snapshots carry each flag's `spawn.team_id` and `spawn.stand` (`net/messages_test.cc` round-trips them).
  - The tutorial hides flags only in `overview_frame` (`shell/frame_assembly.hpp:300`), not in the world, so the tutorial's stands are unaffected.
- **Map.** `maps/drop_source/gen_drop.py` writes `drop.json` with `"objectives": []`.
  - The big sphere is `BIG_SPHERE_CENTER_M = (0, 0, 40)` with `BIG_SPHERE_RADIUS_M = 3`, lifted by `z_rest_m`. Today `z_rest_m` is 5 m: `drop.json` has the sphere centre at 45000 mm.
  - An objective's `position_mm` is absolute unless `ground_relative`.
  - `topSurfaceHeight` excludes structures, so `ground_relative` cannot land a stand on the sphere.
  - `maps/drop.fpsmap` is a genrule output (`//maps:drop_fpsmap_gen`), not tracked.
- **Flag constants** (`unbound/game/flag.hpp`): `k_flag_grab_radius_mm` 1500 is horizontal, `k_flag_grab_half_height_mm` 3000 is vertical, and the stand is visual only, not a solid.

## Design

### Rule

A MERC flag is in play exactly when a flag changes the score:

`flagScoringOn(r) = (r.scoring ∈ {k_kills, k_lives} && r.flag_kill_holder != r.flag_kill_others) || (r.scoring == k_kills && r.team_count == 0 && r.flag_hold_score > 0)`

Checked against every mode:

| Mode | Scoring and numbers | `flagScoringOn` |
|---|---|---|
| rabbit | `k_kills`, 10 ≠ 0 | true |
| ftdm | `k_lives`, 2 ≠ 1 | true |
| plain ffa | 1 = 1, hold 0 | false |
| plain tdm | 1 = 1 | false |
| duel, shootout, slice_wars | `k_rounds` | false |
| ctf | `k_captures` | false |
| roam, `ModeRules{}` | `k_none` | false |

The two config files give the same results as their presets.

### Modules

Two code modules plus map data. No new dependency edge: server → game, physics and world are allowed in `scripts/dependency_rules.txt`, and shell already depends on world and state.

- **New** `src/unbound/server/flag_presence.hpp` and `.cpp`, target `//src/unbound/server:flag_presence`.
  - deps: `//src/unbound/physics:types` (flag.hpp, `initialFlags`), `//src/unbound/world:map_data`, `//unbound/game:game_mode`, `//unbound/state:flag`.
  - `:game_server` adds `":flag_presence"`.
- `GameServer`:
  - Every `initialFlags(m_map)` becomes `seededFlags(m_map, m_match.rules)`.
  - The `ResetFlags` body moves into a private `void resetFlags();` (flags := `seededFlags(m_map, m_match.rules)`, carriers released). The `ISSUE 26-11-03-19` comment moves with it.
  - `applyEdits` calls `resetFlags()`.
  - `setModeRules` records `bool const was_on = flagScoringOn(m_match.rules)` before `actOnMatch`. After it, when `was_on != flagScoringOn(m_match.rules)`, it calls `resetFlags()`. An unchanged rule leaves flags untouched, so `resetWorld`'s closing `setModeRules(modeRules())` changes nothing.
  - This is server-only match setup, outside `stepWorld`: no sim invariant is touched.
- `shell/frame_scene`: a new free function `standsWithFlags`. `buildFrameScene` sets `scene.flag_stands = standsWithFlags(input.flag_stands, input.flags)`. Callers keep passing all map stands.
  - The client reads presence from the snapshot, so there is no client copy of the server rule.
  - The scene viewer's synthetic home stands still match their own flags.
- **Map:** in `gen_drop.py` `main()`, `"objectives"` becomes `[{"kind": "flag_stand", "team": 0, "position_mm": [mm(big_x), mm(big_y), mm(big_z + z_rest_m + BIG_SPHERE_RADIUS_M)]}]`. That is the sphere apex, absolute, with no `ground_relative`.
  - The module docstring gains one line: "Objective: a team 0 (MERC) flag_stand on the big sphere's apex; it is in play only in modes where flag scoring counts (server/flag_presence.hpp)."
  - Regenerate with `python3 maps/drop_source/gen_drop.py`. Only `drop.json` changes, and its `objectives` read `[0, 0, 48000]`.
- **No** map-format, wire or snapshot change, and no config key or `KEYS.md` change.

### Numbers

The stand sits at z = sphere centre + radius = (40 + `z_rest_m` + 3) m = 48000 mm today. It is derived in the script, never a literal.

Probe drop-merc-flag-1 (`generated/probe/drop-merc-flag-1/`, BASE a5ea6cb) placed the stand at (0, 0, 48000) and dropped a body of each suit from 50000 mm. Sanity passed: rabbit_hole's stand reads z −9000 as authored, and drop's bake carries the new stand.

| Case | light | medium | heavy |
|---|---|---|---|
| apex, x = 0 | grabs at tick 0, rests at z 48000 | same | same |
| 1 m off-axis | grabs at tick 0, slides to x 1309, z 47731 | grabs, x 1256, z 47767 | grabs, x 1269, z 47777 |
| on the peak under the sphere | no grab, rests at z 35000 | same | same |

Relation margins:

- **Rest after sliding off the apex:** horizontal 1256–1309 mm < grab radius 1500 mm, margin ≥ 191 mm.
- **Peak under the sphere:** vertical gap 48000 − 35000 = 13000 mm > 3000 mm half-height, margin 10000 mm. The flag cannot be taken through the sphere.

### Public API sketch

```cpp
// src/unbound/server/flag_presence.hpp
namespace unbound {

/// \brief Whether a flag changes the score under `rules`, the condition under which a MERC
///   (team 0) flag is in play.
/// \detail True when `rules.scoring` is ScoringKind::k_kills or k_lives and
///   `rules.flag_kill_holder != rules.flag_kill_others` (a kill's worth then depends on carrying,
///   flagKillMultiplier in rules/match.hpp), or when `rules.scoring` is k_kills,
///   `rules.team_count == 0` and `rules.flag_hold_score > 0` (stepMatch's hold score). False
///   otherwise, whatever the flag numbers, for every other scoring kind (k_none, k_rounds,
///   k_captures). Pure; total.
[[nodiscard]] bool flagScoringOn(ModeRules const& rules);

/// \brief The flags a match on `map` under `rules` starts with: `initialFlags(map)` without its
///   team-0 flags when `!flagScoringOn(rules)`.
/// \detail Flags of numbered teams are always kept. Kept flags are at home, in
///   `initialFlags(map)`'s order. A map with no stands gives an empty vector. Pure.
[[nodiscard]] std::vector<FlagState> seededFlags(GameMap const& map, ModeRules const& rules);

}  // namespace unbound
```

```cpp
// src/unbound/shell/frame_scene.hpp (namespace as buildFrameScene)

/// \brief The stands of `stands` that have a flag in `flags`, in `stands`' order.
/// \detail A stand is kept when some flag has `spawn.team_id == stand.team_id` and `spawn.stand`
///   equal to the stand's x, y, z, each rounded to whole mm by llround (initialFlags' rounding).
///   The flag's phase is not read: a carried or dropped flag keeps its stand drawn. Empty
///   `flags` gives an empty result. Pure.
[[nodiscard]] std::vector<MapObjective> standsWithFlags(std::vector<MapObjective> const& stands,
                                                        std::vector<FlagState> const& flags);
```

Doc changes on existing declarations; the coder writes them as stated:

- **`FrameSceneInput::flag_stands`:** "The map's own flag-stand objectives (static map data, the caller filters `map.objectives` to `k_flag_stand`); `buildFrameScene` keeps those `standsWithFlags` keeps against `flags`."
- **`buildFrameScene` \brief**, add: "`FrameScene::flag_stands` is `standsWithFlags(input.flag_stands, input.flags)`."
- **Both `GameServer` constructors and `resetWorld`:** replace "seeded from `map`'s own `k_flag_stand` objectives (`initialFlags`)" with "seeded by `seededFlags(map, modeRules())`". The constructors add: "at construction the rules are `ModeRules{}`, so a team-0 stand seeds no flag until `setModeRules` turns flag scoring on".
- **`GameServer::setModeRules` \detail**, add: "When `flagScoringOn(rules)` differs from `flagScoringOn` of the rules before the call, the world's flags are replaced by `seededFlags(map(), rules)` and every agent whose arm item is `k_flag` gets its weapon's arm item back, as at a ResetFlags. When it is the same, the flags are untouched."
- **Going live from warmup:** where `game_server.hpp` or `rules/match.hpp` describes `ResetFlags`, the flags go home as `seededFlags(map(), modeRules())`. Only the `game_server.hpp` wording changes; `rules/match.hpp` is not edited.

### Blast radius

| Target | Dependents (of 1582) | Change |
|---|---|---|
| `//src/unbound/server:flag_presence` | 0 | new leaf |
| `//src/unbound/server:game_server` | 92 | `game_server.hpp`: doc lines and one private member function |
| `//src/unbound/shell:frame_scene` | 18 | one new declaration and doc |
| `//maps:drop_fpsmap_gen` | 37 | data |
| `//maps:drop_fpsmap` | 4 | data |

No header that the whole tree includes is touched. Size: 9 files (`flag_presence.hpp`/`.cpp`, `server/BUILD.bazel`, `game_server.hpp`/`.cpp`, `frame_scene.hpp`/`.cpp`, `gen_drop.py`, `drop.json`), two code modules, about 40–60 coder turns.

### Derived data

- `maps/drop_source/drop.json` is regenerated (in scope). `drop.fpsmap` is rebuilt by the genrule; nothing tracked.
- No map-format version, snapshot version, kernel hash, hold table or layout change.
- Existing drop replays hold world states and are unaffected.
- STATUS `docs/status/modes.md` (Teams / flags bullet) and STATUS.md are the orchestrator's on landing.

## Acceptance criteria

1. **Server leaf.** `src/unbound/server/flag_presence.hpp` declares `flagScoringOn` and `seededFlags` with the Doxygen above. `//src/unbound/server:game_server` depends on `:flag_presence`. `scripts/dependency-graph.sh --check` and `python3 scripts/unused_deps.py --check` pass.
2. **Predicate truth table.** `flagScoringOn` is true for `withModePreset(rulesFor(k), p)` of both `k_mode_presets` rows. It is false for `rulesFor(k)` of every `ModeKind` in `k_all_mode_kinds` and for `ModeRules{}`.
3. **No `initialFlags` left in `game_server.cpp`.** Every flag creation there goes through `seededFlags` with the server's current rules.
4. **Rule flip in `setModeRules`.** After construction on a map with a team-0 stand and `setModeRules(rabbit rules)`, `state().flags` holds that flag at home. A following `setModeRules(rulesFor(k_duel))` removes it and leaves no agent with arm item `k_flag`. The same holds for ftdm rules in place of rabbit.
5. **Team flags unaffected.** Numbered-team flags are present under every mode's rules, as before.
6. **Stand filter.** `buildFrameScene` output holds exactly the input stands that `standsWithFlags` keeps.
7. **drop's bake.** `maps/drop.fpsmap` has exactly one objective: `k_flag_stand`, team 0, at x = y = 0, z = the big sphere's centre z + its radius. drop's sphere is the only sphere at x = y = 0, so the test finds it in `map.structures` rather than pinning 48000.
8. **Script owns the stand.** `gen_drop.py` writes that objective from its sphere constants; rerunning it reproduces the committed `drop.json` byte for byte.
9. **Merge gate.** `tools/run_tests.sh` is green, and `python3 scripts/check_docs_refs.py --check` passes (no plan names in comments).

## Test contract

- **`flagScoringOn`:**
  - Classes: each `ScoringKind`, crossed with holder == others or holder != others, crossed with hold 0 or > 0, crossed with `team_count` 0 or > 0.
  - Boundaries: holder = others ± 1; `flag_hold_score` 0 versus 1.
  - The true cases: (`k_kills` or `k_lives`) with holder ≠ others; `k_kills` + teamless + hold > 0.
  - Pin the false cases: `k_lives` with teams and hold > 0 but equal multipliers; `k_kills` with teams and hold > 0 but equal multipliers; `k_rounds` or `k_captures` with unequal multipliers.
  - Presets are read through `k_mode_presets` and `withModePreset`, never as literals.
  - No preconditions.
- **`seededFlags`:**
  - A map with a team-0, a team-1 and a team-2 stand: scoring on keeps all 3 in `initialFlags` order; scoring off keeps the team-1 and team-2 flags in order.
  - A map with only team-0 stands under off rules gives an empty vector.
  - An empty map gives an empty vector.
- **`GameServer`** (public API only):
  - Construct on a team-0-stand map: the flags are empty.
  - `setModeRules` with a scoring-on preset: one home flag.
  - Same-rule repeat: a carried flag stays carried. Put a carrier in through `resetWorld` with a composed world, as `flag_respawn_drop_smoke_test` does.
  - Flip off while the flag is carried: the flag is gone and the carrier's arm item is not `k_flag`.
  - `resetWorld` under on rules re-seeds the MERC flag.
  - The warmup → live `ResetFlags` under off rules seeds none.
- **`standsWithFlags`:** each of the following once.
  - A matching flag at home, carried and dropped: kept.
  - Same position, other team: dropped.
  - Same team, position off by 1 mm: dropped.
  - Position with a fractional mm that rounds to the flag's stand: kept.
  - Empty flags: empty result.
  - Order is preserved with two kept stands.
- **Existing tests:**
  - `shell/frame_scene_test.cc` `FlagsAndFlagStandsPassThroughUnblended` pins the old pass-through; it changes to the new contract.
  - Server, session, client and net tests whose fixtures leave `MapObjective::team_id` at its default 0 under non-scoring rules may lose their flag. Adjust them to set a numbered team or scoring rules where the test is about flags, never by weakening the assertion.
- **Smoke** (`//src/unbound/server`, data `//maps:drop_fpsmap`):
  - Load `maps/drop.fpsmap` into a `GameServer` and `setModeRules(rabbit preset rules)`.
  - Place a body of each suit 2 m above the stand with no input. Within 400 ticks the MERC flag is `k_carried` by that body.
  - The same with `rulesFor(k_duel)`: no flag exists.
  - Expect the probe's tick-0 grab, but assert only "within 400 ticks".
- **Must not test:** grab radii, stand coordinates as literals, preset numbers as literals, private `resetFlags`.

## Playtest steps

P-MOD-80, drop MERC flag:

1. `./play --host`. In chat: `/force map drop rabbit`.
   - Correct: a grey stand and a flag stand on the very top of the floating centre sphere. Jet onto it and you pick it up; your score ticks up while you carry it.
   - Wrong: no stand or flag, the stand floating off the sphere or buried in it, or no pickup on landing.
2. `/mode ftdm` with 1 bot (`/bots 1`). Correct: same flag; a kill while carrying banks more than one without.
3. `/mode duel`, then `/mode ffa`. Correct: no stand and no flag on the sphere.
   - Wrong (over-corrected): the team spawn zones or anything else missing.
4. `/force map rabbit_hole ffa`: no cavern flag or stand. `/mode rabbit`: the cavern flag is back.

Judge at 720p. The stand disc (1.5 m radius) overhangs the 3 m sphere's curve by about 0.4 m at its rim; accepted as is.

## Sequencing

1. Add `server/flag_presence.hpp`/`.cpp` and the `cc_library` in `src/unbound/server/BUILD.bazel`. This builds alone.
2. `game_server.hpp`/`.cpp`: add the `:flag_presence` dep, the private `resetFlags()`, `seededFlags` at every flag creation, the flip in `setModeRules`, and the doc wording above. Builds; flag-fixture tests may change, and the tester owns them.
3. `shell/frame_scene.hpp`/`.cpp`: `standsWithFlags` and its use in `buildFrameScene`, plus the doc wording. Builds.
4. `gen_drop.py`: the objective and docstring line. Run it and commit the regenerated `drop.json`. Builds; `bazel build //maps:drop_fpsmap`.

Steps 1–3 must not run alongside a plan editing `game_server.*` or `frame_scene.*`; step 4 is disjoint from everything else. No merging or rebasing on `main` by the coder.

## Out of scope / follow-ups

- A per-stand mode field in the map format, if a map ever wants a MERC flag in a non-scoring mode.
- Bots that seek or defend the MERC flag.
- `ISSUE 26-09-30-28` (gen_drop hard-coded numbers) stays open; this plan adds no literal to the script.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real (none are).
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers (predicate truth table above).
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] The placement premise carries probe drop-merc-flag-1 (BASE a5ea6cb, sanity passed, no fixes).
- [x] P-MOD-80 is free; ISSUE 26-11-03-19 and 26-09-30-28 exist; no scene shots.
- [x] No new dependency edge; no include cycle.
- [x] Blast radius filled in; no tree-wide header; 9 files, two code modules.
- [x] Simulation invariants untouched (server setup only, outside `stepWorld`).
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.
