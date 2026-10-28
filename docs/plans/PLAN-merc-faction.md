# PLAN-merc-faction: MERC, the third faction, as team 0

Status: ready
Pair: normal
Backlog source: docs/backlog/add-third-fraction-as-stub.md
Concept sources: guidance/unbound - fluff.csv rows `,name,alliance (army),miners (rebels),mercs` and `,design,"flowing forms, octopus-inspired","layered froms, inspect-inspired",basic geometric forms`; guidance/unbound - hud.csv row `,colors,"also a lot of 'world-colors' are configurable here. ..."` (the scheme/override system this plan extends to team 0). No `guidance/deviation-*.md` touches these rows.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The design sheets name three parties: alliance (CORE), miners (DEEP) and mercs.
The game has only the first two, and team 0 (every player in roam/arena free-for-all, every team-0 object) draws in an anonymous grey "no team" triple.
This plan makes team 0 **MERC**, a named faction with its own canonical colours, and removes the "no team" triple, so every agent and team-owned object belongs to a faction.
It is a stub: MERC gets a name, colours and an info-page card, but no suit design of its own.

Backlog text, quoted:

> next to CORE and DEEP, there is MERC.
> MERC team color is: #F3EADF
> MERC effect color is: #B82132
> MERC canonical player color is: #F05252
> They are the the default team for free for all modes (basically the 0 team, none is chosen, that is them -> no other "no team").

## Decisions taken with the developer

- **D1 Team 0 is MERC everywhere.** The grey `k_no_team_colors` triple is deleted. Team 0, `k_spectator_team` and every out-of-range id resolve to MERC's colours. This covers agents, unbound (team-0) spawn zones in every mode (a neutral zone in CTF glows crimson), team-0 flags and every other team-0 object.
- **D2 `color_scheme = canonical` applies to MERC** exactly as it does to CORE/DEEP. Armour is MERC team, thrusters/shields are MERC effect, and emissives are MERC player mixed `k_canonical_own_player_percent` toward the player's own colour. `default` and `override` keep their current rules.
- **D3 MERC is not a numbered team.** `isNumberedTeam(0)` stays false. Team assignment, `team_count`, the friendly-fire gate (`damageLands`: two MERC agents always damage each other), `colorRelation` and `teamRelation` are unchanged. The server and sim need no change: team 0 is already the free-for-all team (`assignTeam` allows 0 only when `team_count == 0`).
- **D4 Names.** Team 0's display name is `MERC` everywhere a team is named: scoreboard team-name row, event-log team names, "you were moved to MERC", and the funnel button `F1: MERC` (was `F1: play`).
  One exception: the `player_list` HUD element with `team=0` means "every player" (`rowsForTeam`), not team 0. It keeps its white `PLAYERS` title.
- **D5 Model viewer.** The model-shot `team` field takes `merc | core | deep` (default `merc`). `none` is no longer a team word. `flag` keeps `none | core | deep`, because there is no MERC flag.
- **D6 Info page.** The Story page's factions section gets a third stub card, "The Mercs", with the three MERC swatches.

## Scope

- In:
  1. `k_merc_team` (= 0) and the MERC colour triple; `canonicalTeamColors` becomes total (MERC for every id that is not 1..`k_max_teams`); `k_team_names[0] == "MERC"`; `teamDisplayName(0) == "MERC"`.
  2. `color_scheme = canonical` resolves MERC agents like numbered-team agents (D2).
  3. Every team-0 colour consumer reads MERC through the palette: renderers (automatic via `ColorPalette::teams[0]`), scoreboard frame/header, event-log team tint, browser overview colour.
  4. Team-0 naming in the scoreboard, event log, chat "moved to" line and funnel button (D4).
  5. Model-shot spec and config-page model tab: team words `merc|core|deep`, flag words `none|core|deep` (D5).
  6. Info page MERC stub card (D6).
  7. Doc comments that describe team 0 as "no team" colours are reworded (list in Design).
- Out (non-goals; do not add):
  - Any MERC suit geometry, skins or "basic geometric forms" look (fluff design row); MERC wears the shared suit meshes.
  - Server, sim, wire, map-format or config-key changes. MERC needs none.
  - Making team 0 a numbered/assignable team in team modes, or changing `colorRelation`/`teamRelation` (an FFA viewer still sees team-0 objects as neutral under `override`).
  - The `player_list team=0` title (D4 exception).
  - A team-name row for the single block of a teamless (FFA) scoreboard. `ui/scoreboard_layout.hpp` is unchanged.
  - Teams 3 and 4 (still placeholders).
  - Replacing literal `team == 0` / `team_id == 0` comparisons outside the files this plan touches.
  - Reconciling the info page's CORE/DEEP swatches with the in-game palette (they differ today; follow-up below).

## Current state

- `src/unbound/world/team_palette.hpp` (header-only, `//src/unbound/world`):
  - `TeamColors{team, effect, player}`.
  - `k_no_team_colors` is the grey triple (74,78,87)/(179,179,199)/(153,153,173).
  - `canonicalTeamColors(uint8_t) -> std::optional<TeamColors>`: CORE 1, DEEP 2, placeholders 3/4, nullopt otherwise. It has a `static_assert(k_max_teams == 4)`.
  - `k_team_names = {"", "CORE", "DEEP", "team 3", "team 4"}`.
  - `isNumberedTeam` returns true for 1..4.
  - `teamDisplayName` gives the table entry for a numbered team, else `"team <n>"`.
- `unbound/game/game_mode.hpp`: `k_max_teams = 4`. The `k_spectator_team` (255) doc says "Team 0 means 'no team' (roam's FFA)".
- `src/unbound/world/color_resolve.{hpp,cpp}`:
  - `canonOf` is `canonicalTeamColors(t).value_or(k_no_team_colors)`.
  - In `resolveAgentColors`, `k_canonical` applies team canon only `if (isNumberedTeam(who.team_id))`, so team 0 behaves like `k_default`.
- `src/unbound/world/color_palette.{hpp,cpp}`: `canonicalPaletteTeams()` uses `value_or(k_no_team_colors)`. `paletteTeam(p, t)` returns `teams[t]` for numbered `t`, else `teams[0]`.
- Production callers of the palette API outside `world/`:
  - `src/unbound/serve/config_server.cpp:561-566` (`overviewAgentColorHex`, `value_or(k_no_team_colors)`).
  - `src/unbound/render/hud_common.cpp:218-244` (scoreboard: `team_hue` only for a numbered `block.team_id`, else `k_scoreboard_neutral_color` and the text "no team" / "team %u").
  - `src/unbound/ui/session_derivations.cpp:103-105` (`k_team` tint: white unless numbered).
  - `src/unbound/app/shell_panels.cpp:124-140` (funnel `F1: play`).
  - `src/unbound/server/game_host.cpp:402` and `src/unbound/app/session.cpp:1469` ("you were moved to " + `teamDisplayName`; becomes "MERC" automatically).
  - `src/unbound/render/hud.cpp:1975` (`player_list` title, unchanged per D4).
- `src/unbound/serve/model_shot_spec.{hpp,cpp}`: one word table `k_team_words{"none","core","deep"}` serves both `team` and `flag`. `src/unbound/serve/config_page/config_page.html:2386-2402,2512-2513` has a matching `modelTeams` list used for both selects.
- `src/unbound/serve/info_page/info_page.html:11-12,631-681`: CORE and DEEP stub cards and a closing paragraph "The sheets also name a third party, the mercs ...".
- STATUS.md: "Colour roles team/effect/player (`world/team_palette.hpp`: CORE 1, DEEP 2)", "Teams: `AgentSpawn::team_id` (0 none, ...)", "Zone team 0 = unbound", "F1-F4 teams (F1 = no teams)". PLAYTEST.md P-COLOR-07 states the old canonical-on-team-0 behaviour, and P-CFG-16 lists the model teams. The orchestrator rewrites these when the plan lands; the coder does not touch them.
- Issues touched (not closed): `low-26-10-18-01-fixed-colours-collide-with-team-palette` item (c) describes the unbound zone as "no-team effect ... near-black". After this plan it reads as dimmed MERC crimson, so the orchestrator re-words the item after the playtest.

## Design

Dependency direction is unchanged: `game` (leaf) <- `world` <- `render`/`ui`/`serve`/`app`. No new edge and no new BUILD dep: every file touched already depends on the target it reads.

Numbers:
- MERC colours: from the backlog draft (the developer's word), `#F3EADF` team = (243,234,223), `#B82132` effect = (184,33,50), `#F05252` player = (240,82,82), alpha 255. They live in `team_palette.hpp` only.
- `k_merc_team = 0`: existing convention (team 0 is the FFA team, STATUS "Teams").
- `k_canonical_own_player_percent` is unchanged (existing constant).

### Data: `unbound/game/game_mode.hpp`

Add `k_merc_team` next to `k_spectator_team`. Reword the `k_spectator_team` `\detail`: "Team 0 is MERC (`k_merc_team`), the free-for-all side; a spectator has no body in the world at all, so it gets its own sentinel rather than a team."

### Data: `src/unbound/world/team_palette.hpp`

- Delete `k_no_team_colors` and add `k_merc_colors`.
- Make `canonicalTeamColors` return `TeamColors` (total). Keep the `static_assert`.
- Change `k_team_names[0]` to `"MERC"`.
- `teamDisplayName` uses the table for 0..`k_max_teams`.

### Resolver: `src/unbound/world/color_resolve.cpp`

- `canonOf` becomes `canonicalTeamColors` (delete the helper or keep it as a one-line forward).
- In `resolveAgentColors`, delete the `if (isNumberedTeam(who.team_id))` gate: the `k_canonical` mix applies to every team id.
- `colorRelation` and `teamRelation` are unchanged.

### Palette: `src/unbound/world/color_palette.hpp`

`canonicalPaletteTeams()` uses `canonicalTeamColors(t)` directly. Code is otherwise unchanged; update the doc wording (sketch below).

### Consumers

- `src/unbound/serve/config_server.cpp` `overviewAgentColorHex`: `canonicalTeamColors(team_id).effect`. Its comment says "MERC's for team 0 and every id that is not numbered".
- `src/unbound/render/hud_common.cpp` `drawScoreboard`:
  - `team_hue` is always `opaqueSdlColor(paletteTeam(palette, block.team_id).effect)` (no optional). It frames every block, including the single block of a teamless board.
  - The `k_team_name` row (teamed boards only, unchanged) tints its wash from that hue and prints `teamDisplayName(block.team_id)` in it. This deletes the "no team" and "team %u" branches.
  - Delete `k_scoreboard_neutral_color` from `src/unbound/render/hud_overlay_tuning.hpp`, together with the `IM_COL32(200, 200, 210, ...)` fallback literal. Reword the `k_scoreboard_name_row_bg_alpha` comment ("tinted from the block's team effect colour").
- `src/unbound/ui/session_derivations.cpp` `tintColorFor`, case `k_team`: `return toSegmentColor(paletteTeam(palette, tint_value).effect);` for every value (drop the white branch). Rewrite the comment above it to match.
- `src/unbound/app/shell_panels.cpp`: the label is `"F" + std::to_string(team == k_merc_team ? 1 : team) + ": " + teamDisplayName(team)`, which gives `F1: MERC` in a teamless mode and `F1: CORE`/`F2: DEEP` as before. Reword the column comment ("the single teamless `F1: MERC`").
- `src/unbound/render/hud.cpp` `drawPlayerListElement`: **no change** (D4 exception).

### Model shot (D5)

- `src/unbound/serve/model_shot_spec.cpp`: split `k_team_words` into `k_team_words{"merc", "core", "deep"}` and `k_flag_words{"none", "core", "deep"}`.
  - The parser reads `team` from the first table and `flag` from the second.
  - `modelShotArgs` prints from the matching table.
  - The serve package keeps its own word tables (no new dep on `game`).
- `src/unbound/serve/model_shot_spec.hpp`: update the key-table comment and the field comments (sketch below).
- `src/unbound/serve/config_page/config_page.html`:
  - Replace `modelTeams` with `modelTeamOptions = [['merc', 'MERC'], ['core', 'CORE'], ['deep', 'DEEP']]` and `modelFlagOptions = [['none', 'none'], ['core', 'CORE'], ['deep', 'DEEP']]`.
  - `fillModelTeamSelects` fills `model-team` from the first list and `model-flag` from the second.
  - The request line becomes `['team', field('model-team') || 'merc']`.
  - The comment above becomes "The team words mirror world/team_palette.hpp's k_team_names[0..2]; the flag words name the two flag-owning teams or none".

### Info page (D6): `src/unbound/serve/info_page/info_page.html`

- `:root`: add `--merc-1:#f3eadf; --merc-2:#b82132; --merc-3:#f05252;`.
- `#story-factions` heading: `The Core, the Deep and the Mercs`.
- Add a third card after `#story-deep`, built exactly like the other two:
  - `<div class="card faction stub" id="story-merc">`
  - shot `picture: Merc suit`
  - `<h4>The Mercs</h4>`
  - aka `free agents &middot; the sheets' &ldquo;mercs&rdquo;`
  - stub-note `stub &mdash; suits not yet designed`
  - colour-scheme swatches `bone white &middot; primary` (`--merc-1`), `crimson &middot; secondary` (`--merc-2`), `coral red &middot; emissive` (`--merc-3`)
  - background `Fighters for hire with no side. Every free-for-all match is played as MERC. To be written.`
  - design elements `Basic geometric forms, per the <a href="#design/fluff">sheets</a>. To be designed.`
- Delete the closing `<p class="dim">The sheets also name a third party ...</p>`.

### Doc-comment sweep (code comments only; describe the present, no history)

Reword every "no team" / "no-team colours" phrase that now means MERC:
- `src/unbound/render/hud_layout.hpp:156` ("MERC's colours on team 0")
- `src/unbound/render/hud_common.hpp:51-53` (see sketch)
- `src/unbound/render/hud_overlay_tuning.hpp:136-141`
- `src/unbound/render/visuals.hpp:374` ("an UNBOUND zone, team 0, takes MERC's effect colour")
- `src/unbound/shell/routing.hpp:155` ("0 is MERC, the teamless modes' team")
- `src/unbound/tutorial/director.hpp:256` ("The tutor's grey is an engineering choice: it never has a body ...". Drop the reference to team_palette.)
- `src/unbound/config/game_config.hpp:172-173` ("canonical" (the team's colours, MERC's in a teamless mode))
- `src/unbound/ui/session_derivations.hpp:100-108` (see sketch)

Leave "teamless" where it means `team_count == 0` (server, join flow, spectator camera); that meaning is unchanged.

### Public API sketch

`unbound/game/game_mode.hpp`:

```cpp
/// \brief MERC, team 0: the team of every agent while `ModeRules::team_count == 0` (roam, arena)
///   and the owner of every team-0 object (an unbound spawn zone, a mine).
/// \detail Not a numbered team (`isNumberedTeam` is false): never counted in `team_count`, never
///   assignable while `team_count > 0`, and two agents on it are always enemies to each other.
inline constexpr std::uint8_t k_merc_team = 0;
```

`src/unbound/world/team_palette.hpp`:

```cpp
/// \brief MERC's three roles: team #F3EADF, effect #B82132, player #F05252, every alpha 255.
///   Also the colours of every id that is not a numbered team (the spectator sentinel, any
///   out-of-range id): there is no other "no team" triple.
inline constexpr TeamColors k_merc_colors{Color{243, 234, 223, 255}, Color{184, 33, 50, 255},
                                          Color{240, 82, 82, 255}};

/// \brief `team_id`'s canonical colours: CORE (1), DEEP (2), placeholders for 3 and 4, and
///   `k_merc_colors` for every other value (`k_merc_team`, `k_spectator_team`, out of range).
/// \detail Total: every input yields a triple. Every numbered team's `effect` differs from every
///   other numbered team's `effect` and from `k_merc_colors.effect`; teams 1, 2 and MERC differ
///   pairwise in every role; all alphas are 255.
[[nodiscard]] constexpr TeamColors canonicalTeamColors(std::uint8_t team_id);

/// \brief Display name per team id 0..k_max_teams: "MERC", "CORE", "DEEP", "team 3", "team 4";
///   every entry non-empty and pairwise distinct. Every text naming a team reads it.
inline constexpr std::array<std::string_view, k_max_teams + 1> k_team_names;

/// \brief Whether `team_id` is a numbered team, `1..k_max_teams` (not MERC (0), not the spectator
///   sentinel).
[[nodiscard]] constexpr bool isNumberedTeam(std::uint8_t team_id);

/// \brief The text naming team `team_id`: `k_team_names[team_id]` for `team_id <= k_max_teams`
///   (so `k_merc_team` reads "MERC"), else "team <team_id>" (decimal; e.g. the spectator
///   sentinel reads "team 255").
[[nodiscard]] inline std::string teamDisplayName(std::uint8_t team_id);
```

`src/unbound/world/color_resolve.hpp` (only the changed `\detail`s; `colorRelation`, `teamRelation` and `resolveProjectileColor` are unchanged):

```cpp
/// \brief `who`'s three roles as `viewer` sees them under `settings`.
/// \detail C = `canonicalTeamColors(who.team_id)` (MERC's triple for team 0 and for every id that
///   is not a numbered team).
///   k_default: team C.team; player `who.player` else C.player; effect `who.effect` else C.effect.
///   k_canonical, every team id: team C.team; player `mixPercent(C.player, *who.player,
///   k_canonical_own_player_percent)` (C.player when `who.player` is nullopt); effect C.effect.
///   k_override: the k_canonical result, then each role `mixPercent(role, o.color, o.percent)`
///   with `o` from `settings.own` (relation own) or `settings.enemy` (relation enemy) per
///   `colorRelation(viewer, who.agent_id, who.team_id)`; relation neutral applies none.
///   The overrides in `settings` are ignored under k_default and k_canonical.
[[nodiscard]] ResolvedColors resolveAgentColors(ColorSettings const& settings, ColorViewer viewer,
                                                ColorIdentity const& who);

/// \brief Team `team_id`'s own roles (flag, zone, HUD, team marks) as `viewer` sees them.
/// \detail C as in resolveAgentColors (MERC's triple for every id that is not numbered).
///   k_default and k_canonical: C. k_override: C with each role mixed by the side
///   `teamRelation(viewer, team_id)` picks (neutral: C).
[[nodiscard]] ResolvedColors resolveTeamColors(ColorSettings const& settings, ColorViewer viewer,
                                               std::uint8_t team_id);
```

`src/unbound/world/color_palette.hpp` (doc only):

```cpp
/// \brief The canonical triple of every team slot, `canonicalTeamColors(t)` as `ResolvedColors`
///   (index 0 is MERC).
[[nodiscard]] constexpr std::array<ResolvedColors, k_max_teams + 1> canonicalPaletteTeams();

/// \detail (ColorPalette) `teams[t]` is `resolveTeamColors(settings, viewer, t)` for every `t` in
///   0..k_max_teams; `teams[0]` (MERC) also serves every id that is not numbered (the spectator
///   sentinel, out of range), which all resolve alike. A default-constructed palette equals
///   `buildColorPalette(ColorSettings{}, ColorViewer{})`.

/// \brief Team `team_id`'s resolved roles: `palette.teams[team_id]` for a numbered team, else
///   `palette.teams[0]` (MERC). Equals `resolveTeamColors(palette.settings, palette.viewer,
///   team_id)` for a palette built by `buildColorPalette`.
[[nodiscard]] ResolvedColors const& paletteTeam(ColorPalette const& palette, std::uint8_t team_id);
```

`src/unbound/ui/session_derivations.hpp` `eventLogFrom` `\detail`, the changed sentence:

```cpp
///   ... for `k_team`, `paletteTeam(palette, tint_value).effect` for every value (team 0, the
///   spectator sentinel and out-of-range ids read MERC's effect); for `k_none`, `nullopt`, the
///   line's own tone colour. A `k_team_joined` line names its team with `k_team_names` (team 0:
///   "MERC").
```

`src/unbound/render/hud_common.hpp` `drawScoreboard` `\detail`, the changed sentences:

```cpp
///   ... a teamless board (no row carries a nonzero team_id) draws as one block. Every block is
///   framed in `paletteTeam(palette, block.team_id).effect` (a teamless board's block and a
///   team-0 group in MERC's); on a teamed board each block's header row names it with
///   `teamDisplayName(block.team_id)` in that colour over a wash of it.
```

`src/unbound/serve/model_shot_spec.hpp`:

```cpp
//   team          merc | core | deep                                 merc
//   flag          none | core | deep (carries that team's flag)      none
...
    U8 team = 0;        ///< 0 MERC, 1 CORE, 2 DEEP (parsed from merc | core | deep)
    int flag_team = 0;  ///< 0 no flag, 1 CORE, 2 DEEP (parsed from none | core | deep)
...
/// \detail ... in_hand as its word, team as its team word (merc | core | deep), flag as its flag
///   word (none | core | deep), integers in decimal, ...
```

`parseModelShotText` and `parseModelShotArgs` keep their error texts: a word outside its key's table is `invalid team '<v>'` / `invalid flag '<v>'` (with the `line <n>: ` prefix in the text form). So `team = none` and `flag = merc` are both invalid.

## Acceptance criteria

1. `k_no_team_colors` no longer exists (`grep -rn k_no_team_colors src unbound tools` is empty). `canonicalTeamColors` returns `TeamColors` for every `uint8_t`, and no caller uses `value_or` on it.
2. `canonicalTeamColors(0)`, `canonicalTeamColors(k_spectator_team)` and `canonicalTeamColors(k_max_teams + 1)` all equal `k_merc_colors`, and `k_merc_colors` holds the three backlog colours.
3. `k_team_names[k_merc_team]` is "MERC", and `teamDisplayName(k_merc_team)` returns it.
4. Under `color_scheme = canonical`, a team-0 human resolves to MERC team/effect and to MERC player mixed toward its own player colour; a team-0 bot resolves to exactly `k_merc_colors`. This holds for every suit, because the resolver does not read the suit.
5. Under `color_scheme = default`, every FFA agent's armour (team role) is MERC's team colour on light, medium and heavy, in the mesh, body and capsule models and in 2D. Configured player/effect colours still win for humans.
6. `paletteTeam(palette, t).effect` is MERC's effect for `t` in {0, `k_spectator_team`, `k_max_teams + 1`}. Unbound spawn zones, team-0 flags/compass marks and the browser overview's team-0 agents draw in it with no per-site code.
7. Tab scoreboard: in roam, one block framed in MERC's effect colour at 720p and 1080p. In a teamed mode, CORE/DEEP blocks look unchanged, and a team-0 group reads "MERC" in crimson.
8. Event log: a "flag" word tinted for team 0 (or the spectator sentinel) draws MERC's effect, not white.
9. Funnel panel in a teamless mode shows `F1: MERC`; in a teamed mode `F1: CORE`, `F2: DEEP` as before. The `player_list` element with `team=0` still titles "PLAYERS" in white.
10. Model shot: `team` accepts merc|core|deep (default merc) and rejects `none`; `flag` accepts none|core|deep and rejects `merc`. `modelShotArgs` round-trips through `parseModelShotArgs`. The config-page model tab offers MERC/CORE/DEEP for team and none/CORE/DEEP for flag, and renders with the default team without an error.
11. The info page Story tab shows three faction cards (Core, Deep, Mercs). The Mercs card carries the three MERC swatches, and the "third party" paragraph is gone.
12. No code comment in the touched files calls team 0's colours "no team"; `python3 scripts/check_docs_refs.py --check`, `python3 scripts/unused_deps.py --check` and `scripts/dependency-graph.sh --check` pass; `tools/run_tests.sh` is green.

## Test contract

General: assert relations between the public tables and functions, never RGB literals. The MERC colours are tunable data; do not pin `#F3EADF` etc. Do not test `k_scoreboard_*` tuning, ImGui drawing, HTML/JS content or the info page. Do not assert the exact "MERC" string beyond `teamDisplayName(k_merc_team) == k_team_names[k_merc_team]` and non-emptiness/distinctness.

- `canonicalTeamColors(team_id)`:
  - Classes: numbered 1..`k_max_teams`; `k_merc_team`; `k_spectator_team`; out of range (`k_max_teams + 1`, 254).
  - Expect:
    - every non-numbered class equals `k_merc_colors`;
    - numbered effects are pairwise distinct and distinct from `k_merc_colors.effect`;
    - teams 1, 2 and MERC differ pairwise in each of team/effect/player;
    - every alpha is 255.
  - Boundaries: 0, 1, `k_max_teams`, `k_max_teams + 1`, 255.
  - No preconditions.
- `k_team_names` / `teamDisplayName` / `isNumberedTeam`:
  - Every entry 0..`k_max_teams` is non-empty and pairwise distinct.
  - `teamDisplayName(t) == k_team_names[t]` for `t` in 0..`k_max_teams`.
  - `teamDisplayName` of `k_max_teams + 1`, `k_spectator_team` and 255 reads "team " + decimal.
  - `isNumberedTeam(k_merc_team)` is false (unchanged contract, re-assert at the boundary).
- `resolveAgentColors`:
  - Classes: scheme (default, canonical, override) × agent team (0, numbered, spectator sentinel/out of range) × identity (human with colours, bot).
  - k_canonical:
    - a team-0 bot equals `k_merc_colors` as `ResolvedColors`;
    - a team-0 human has team = MERC team, effect = MERC effect, and player = `mixPercent(MERC player, own, k_canonical_own_player_percent)`, so it differs from both MERC player and own player when they differ;
    - a spectator-sentinel/out-of-range agent resolves like team 0.
  - k_default: a team-0 human gets MERC team plus its own player/effect.
  - k_override at 0 % equals k_canonical for team 0.
  - An FFA viewer (`ColorViewer{0, 0}`) with an enemy override at 100 % recolours another team-0 agent fully.
- `resolveTeamColors` / `paletteTeam` / `canonicalPaletteTeams`:
  - Under default and canonical, team 0 equals the MERC triple.
  - `paletteTeam(p, k_spectator_team) == paletteTeam(p, 0)` and `paletteTeam(p, k_max_teams + 1) == paletteTeam(p, 0)` for every scheme and for a numbered and a team-0 viewer.
  - A default-constructed `ColorPalette`'s `teams[0]` equals MERC.
- `eventLogFrom` (public entry for the tint): a `k_flag_taken` event with `winner_team` 0, then with `k_spectator_team`, yields a "flag" segment whose colour equals `paletteTeam(ColorPalette{}, 0).effect`. Numbered teams keep their own effect (existing test).
- `parseModelShotText` / `parseModelShotArgs` / `modelShotArgs`:
  - `team` classes: each of merc/core/deep maps to 0/1/2; `none`, `MERC` (wrong case), `0` and `` are invalid with the documented error text.
  - `flag` classes: none/core/deep map to 0/1/2; `merc` is invalid.
  - A default spec's `team` is 0.
  - `modelShotArgs(spec)` contains `--team merc` for team 0 and `--flag none` for flag 0.
  - Round trip: `parseModelShotArgs(modelShotArgs(spec) + {"--out", "x"})` equals `spec` for team ∈ {0,1,2} × flag ∈ {0,1,2}.
  - Precondition (`team`, `flag_team` in [0, 2]) violations are undefined; do not test them.
- Smoke scenario: build `buildColorPalette(ColorSettings{.scheme = k_canonical}, ColorViewer{0, 0})` (FFA viewer). Then:
  - `paletteAgent(palette, {7, k_merc_team, nullopt, nullopt})` equals `paletteTeam(palette, k_merc_team)`, which equals `canonicalTeamColors(k_merc_team)` as `ResolvedColors`;
  - `teamDisplayName(k_merc_team)` is non-empty and differs from every numbered team's name.

Existing tests the change invalidates are updated by the coder in the same step (see Sequencing). The tester then adds the contract tests above.

## Playtest steps

Run from the repo root. Settings go in the game config through `./play --configure` (game tab) or the config file.

- P-MERC-01 FFA armour, default scheme. Settings: `game_mode = roam`, `bots = 3`, `color_scheme = default`, your `player_color`/`effect_color` anything but red. Run `./play`, spawn once as light, once as medium and once as heavy (loadout keys), and look at bots and yourself in third person at 720p.
  - Correct: every suit's armour plates are bone white; the bots' thrusters and shields are crimson and their emissives coral red; your own thrusters/emissives keep your colours on bone-white plates.
  - Wrong: gunmetal/grey plates (the old no-team triple), or bots in teal/gold.
  - Over-corrected: plates blown out to flat white with no visible shading or plate seams.
- P-MERC-02 FFA canonical. Same as P-MERC-01 with `color_scheme = canonical` (applies live).
  - Correct: your thrusters and shield turn crimson whatever your effect colour; your emissives coral red with a faint lean toward your own player colour; bots identical to you apart from that lean.
  - Wrong: your own thrusters keep your effect colour.
  - This replaces the canonical half of P-COLOR-07. Its override half is unchanged.
- P-MERC-03 2D. P-MERC-01's settings with `--//src/unbound/render:backend=2d`.
  - Correct: capsules filled bone white and readable against the slice background; nameplates in player colours.
  - Wrong: capsules vanish against a light background.
- P-MERC-04 Scoreboard and funnel. Roam with bots, at 1280x720 and at 1920x1080:
  - Hold Tab. Correct: one block framed crimson, no header row.
  - Die and open the funnel. Correct: the team button reads `F1: MERC`.
  - Then `game_mode = tdm`: Tab shows CORE (teal) and DEEP (gold) blocks as before, and the funnel shows `F1: CORE`, `F2: DEEP`.
  - Wrong: a grey frame in roam, or `F1: play`.
- P-MERC-05 Browser. `./play --configure`.
  - Story tab: three faction cards in one grid (two per row at a narrow window), the Mercs card with bone white, crimson and coral red swatches.
  - Model tab: team list MERC/CORE/DEEP, flag list none/CORE/DEEP; render the default (MERC, no flag), then each suit. Correct: bone-white armour.
  - This updates P-CFG-16's team list.
- P-MERC-06 Team-0 world marks. Not covered by a playtest: no shipped map authors a team-0 spawn zone, and the tester's `paletteTeam` tests cover the colour. If a map with an unbound zone exists when this lands, open its spawn screen in tdm. Correct: the unbound zone glows crimson.

## Sequencing

Each step builds and passes `tools/run_tests.sh` on its own.

1. **Palette data.**
   - Add `k_merc_team` and the reworded `k_spectator_team` doc in `unbound/game/game_mode.hpp`.
   - In `team_palette.hpp`: `k_merc_colors` replaces `k_no_team_colors`, `canonicalTeamColors` becomes total, `k_team_names[0] = "MERC"`, `teamDisplayName` and `isNumberedTeam` docs updated.
   - Update the callers: `color_resolve.cpp` (`canonOf`), `color_palette.hpp` (`canonicalPaletteTeams` and docs), `config_server.cpp` (`overviewAgentColorHex` and comment).
   - Update the tests that stop compiling or contradict the new contract:
     - `src/unbound/world/team_palette_test.cc`: the nullopt test becomes "non-numbered ids equal `k_merc_colors`"; the empty-at-zero test becomes "every entry non-empty and distinct"; `teamDisplayName(0)` reads the table;
     - `src/unbound/world/color_palette_test.cc` `canon()` helper;
     - `src/unbound/shell/shell_test.cc:465`, `src/unbound/shell/frame_scene_test.cc:622-638`, `src/unbound/world/skatepark_map_test.cc:801-802` (drop `*`/`->` on the now-total return).
   - At this step `k_canonical` still treats team 0 as default, so `CanonicalOnTeamZeroEqualsDefault` still passes.
2. **Canonical on MERC (D2).**
   - `color_resolve.cpp`: drop the `isNumberedTeam` gate in `resolveAgentColors`. Update the `color_resolve.hpp` docs per the sketch and the `game_config.hpp:172-173` comment.
   - Rewrite `color_palette_test.cc` `CanonicalOnTeamZeroEqualsDefault` into the new contract: a team-0 bot under canonical equals the MERC triple, and a human's player is mixed.
3. **Team-0 naming and UI colours.**
   - `hud_common.cpp`/`.hpp` scoreboard; `hud_overlay_tuning.hpp` (delete `k_scoreboard_neutral_color`, reword comments).
   - `session_derivations.cpp`/`.hpp` tint. Rewrite `session_derivations_test.cc` `EveryNumberedTeamResolvesTheFlagColourAndAnUnknownTeamIsWhite` so that team 0 resolves to `paletteTeam(ColorPalette{}, 0).effect`.
   - `shell_panels.cpp` funnel label.
   - The remaining doc-comment sweep (`hud_layout.hpp`, `visuals.hpp`, `routing.hpp`, `director.hpp`).
4. **Model shot words (D5).** `model_shot_spec.{hpp,cpp}`, `config_page.html` model tab, and `model_shot_spec_test.cc` (`team = none` → `team = merc` at line 157; the defaults test at 64-65 still holds).
5. **Info page card (D6).** `info_page.html` only.

Steps 4 and 5 touch files disjoint from steps 1-3 and from each other: they may run in any order or in parallel. Steps 1 → 2 → 3 are ordered.
Parallel with other plans: conflicts with anything editing `world/team_palette.hpp`, `world/color_resolve.*`, `render/hud_common.cpp`, `serve/model_shot_spec.*`, `serve/config_page/config_page.html` or `serve/info_page/info_page.html`. Today no other plan in `docs/plans/` touches them.

For the orchestrator on landing (not the coder):
- STATUS bullets to rewrite in place: "Teams: ... (0 none ...)" → 0 is MERC; "Colour roles ... CORE 1, DEEP 2" → add MERC 0; "Zone team 0 = unbound" (unbound zones draw in MERC colours); "F1 = no teams" → "F1 = MERC".
- PLAYTEST: replace the canonical half of P-COLOR-07 with P-MERC-02, update P-CFG-16's team list, and add P-MERC-01..05.
- Issue `low-26-10-18-01` item (c): re-word after P-MERC-06 or a map-select look.

## Out of scope / follow-ups

- MERC suit look ("basic geometric forms", fluff design row): a backlog item for the developer.
- Info page CORE/DEEP swatches (`--core-*`, `--deep-*`) do not match `canonicalTeamColors(1|2)`. A follow-up could generate the page's swatches from `team_palette.hpp` (the GUIDELINES "one source of truth" rule).
- A team-name header row for the FFA scoreboard block.
- `teamRelation` for an FFA viewer looking at team-0 objects (today neutral under `override`).
- Scene viewer `--ego-team 0` (issue 26-10-20-02) would let the art-critic shoot a MERC ego in a scripted scene.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real (`modelShotArgs`' existing `\pre` kept; the others have none).
- [x] Every number has a source (MERC colours: backlog draft; `k_merc_team`: existing team-0 convention).
- [x] No new dependency edge violates MAP.md; no include cycle (no new edge at all).
- [x] Simulation invariants in GUIDELINES.md hold (no sim, wire or state change).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
