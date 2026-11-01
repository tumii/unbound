# PLAN-spawn-funnel-1-model: the three-panel funnel as pure rules, and the auto-close setting

Status: ready
Pair: low
Backlog source: none; the developer's request in the planning session, quoted verbatim under "Source request" below. Plans 2-5 of this series refer to it.
Concept sources: guidance/unbound - gameplay.csv rows ",loadout (quick/graphical),choose the loadout you are going to spawn in next (either with graphical mouse interface or quick)" and ",spawn-where-you-want,after death choose spawn location inside your spawnzone; you will spawn shortly in chosen loadout"; guidance/unbound - gametypes.csv row ",spawn zones,usually approx 25% of the map close to your base; ...". No deviation file touches these rows.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## The series

The request is too large for one plan (six modules), so it is cut by where the code lands. Each plan leaves `main` green.

| Plan | Modules | Depends on |
|---|---|---|
| 1-model (this) | `config`, `ui` (new leaf) | nothing |
| 3-render | `render` | nothing; may run in parallel with 1 |
| 2-shell | `shell` | 1 (and 3 for the veil comment only) |
| 4-column | `app`, `tools/scene_viewer` | 1, 2, 3 |
| 5-cleanup | `ui`, `render`, `shell` (deletions only) | 4 |

Recommended order: 1, 3, 2, 4, 5.

## Source request

> * When first joining, the M screen opens (player has no body, initial state would be spectating in map overview mode)
> * On the M screen, everything is inactive (80% dimmed) except the Select Team part (top right panel)
> * Select Team panel has large (full width) buttons for the selectable teams (usually CORE, DEEP), below are two half-width buttons (AUTO, SPECTATE) next to each other. When hovering over the team, the according spawn zones light up. While team selecting, the current score board is drawn over the second and third right panel.
> * Once the team has been selected the panel becomes inactive, i.e., instead of the buttons, only a central SELECT TEAM is written, if we re-click that, we are back to selecting the team described above.
> * The active panel after team is the second on the right, the SELECT LOADOUT panel. When it is active, there are the 9 loadouts as buttons with the name below each other. They have H M L to their right (dependent on the suit the slot has) and right of that there is a n / m -> n of that armors in the team of m (limit, may be infinity); below the 9 slots, there is an EDIT LOADOUTS (key) button, that opens the loadout screen (L by default); The currently active loadout is glowing (dark font on bright background)
> * Once a loadout is selected, the last panel becomes active: SELECT SPAWN. Now, the map also becomes active and the possible spawn zones light up. The current effect that if you click on another location that everything dims stays. The select spawn panel (smallest by far), only has the hint to click and drag for position and orientation).
> * Once a selection was done, the M screen closes instantly.
> * If M is pressed while alive, the return is to the body, else to the spawn hold.
> * If L is selected from M and closed again, you return to M (with the updated loadouts)
> * If the SELECT TEAM panel is activated again, the current team is glowing, if the player selects another team, the funnel again is at the loadout selection, for the same team, the panel just closes again, everything else is remembered.
> * If M is pressed while a valid spawn point is there (default case after initial spawn), both loadout and spawn point selection are active, selecting either a loadout or a spawn point close the M by default.
> * There is an advanced setting to "auto close spawn selection screen on selection event" (default is enabled)
> * The layout is roughly as today: large map on the left; column with 3 rows on the right: team, loadout and spawn selection
> * Each panel is either active or inactive (full brightness vs 20%), active but locked or inactive panels just show their title in large letters in their center.

## Decisions taken with the developer (apply to the whole series)

- Three panel states: **active** (expanded, alpha 1.0), **locked** (title only, alpha 0.6, not clickable), **done** (title only, alpha 0.2, clickable to reopen). Only SELECT TEAM is ever done; SELECT LOADOUT and SELECT SPAWN are active or locked.
- After a loadout is picked, SELECT LOADOUT stays active beside SELECT SPAWN (first walk and reopen alike).
- M/Escape before the funnel is complete keep today's refuse-and-nag (`ui::spawnScreenExit`).
- The auto-close setting governs only a screen **opened by M with a complete funnel and a remembered spot**: there a loadout pick or a spawn pick closes the screen iff the setting is on. Everywhere else a spawn pick always closes and a loadout pick never does. Off: the player leaves with M/Escape.
- SPECTATE closes the screen at once into the spectator cameras (today's `startWatching` path). Reopened while watching: SELECT TEAM active with SPECTATE glowing, the other two locked.
- The "Spawn Here"/"Set Spawn" button is dropped; a Settings button stays under the column.
- The loadout row readout `n / m`: n = live bodies on the funnel's team in that row's suit, the player's own body included; m = that suit's cap for the team; an unlimited cap prints `-`. A row whose suit is full is greyed and not clickable.
- A loadout picked inside the L editor does not auto-close M.
- The scoreboard over panels 2+3 is a compact board: name, K, D, SCORE.

## Goal

Make every rule of the new spawn screen (which panel is active, what is dimmed, when the screen closes, what a loadout row reads, where each panel sits) a pure, tested function in one new `ui` leaf, and add the advanced config key the close rule reads. Plans 2 and 4 then only wire and draw these rules, so the behaviour is pinned by unit tests rather than by playtests alone.

## Scope

- In: the config key `auto_close_spawn_screen`; the new header `src/unbound/ui/funnel_panels.hpp` with the panel model, alphas, the close rule, the suit readout, the spawn panel text, the owed panel, the compact scoreboard columns and the column geometry; its test.
- Out: any caller (plans 2 and 4); changing `ui/join_flow.hpp`, `ui/join_prompt.hpp` or `ui/scoreboard_layout.hpp` (shared headers; this plan only reads them); the in-game menu's live-apply list (plan 4, `app/config_menu.cpp`).

## Current state

- `ui/join_flow.hpp` (`//src/unbound/ui:join_flow`): `JoinFunnel`, `joinStage`, `canRequestSpawn`, `teamPlayable`, `suitAllowedForTeam`, `bodiesInSuit`, `localBodyTeam`, `teamOutOfLives`, `isLocalDuelist`.
- `ui/join_prompt.hpp`: the key hints (`k_team_keys_hint` ...), the refusal texts `k_spawn_zone_refusal_text`, `k_spawn_reserved_refusal_text`, `k_spawn_bounds_refusal_text`.
- `ui/spawn_screen_exit.hpp`: `spawnScreenExit`, `spawnZoneBlinkOn`, `spawnVeilAlpha`, `k_spawn_veil_max_alpha` (0.75).
- `ui/scoreboard_layout.hpp`: `ScoreboardColumn`, `ScoreboardColumnId`, `visibleScoreboardColumns(mode)`.
- `unbound/game/suit_cap.hpp`: `suitCap(thirds, team_size)`, `k_suit_cap_unlimited` (3).
- `config/game_config.hpp` + `config/game_config_fields.cpp`: the descriptor table, `k_advanced_keys` (41 entries), `kill_cam` as the model of a game-domain `BoolField`. `configs/default.game.cfg` holds `kill_cam = true`; `config/default_config_files_test` pins the shipped files complete.
- STATUS "Join funnel" line; no issue file covers the new panel model.

## Design

### Config (`//src/unbound/config:config`)

- `GameConfig::auto_close_spawn_screen` (`bool`, default `true`), in the `-- Game --` block next to `kill_cam`, with a comment: whether a spawn screen opened by M with a complete funnel and a remembered spot closes on a loadout or spawn pick.
- Descriptor `{"auto_close_spawn_screen", ConfigSection::k_game, BoolField{&GameConfig::auto_close_spawn_screen}}` after `kill_cam`; the key joins `k_advanced_keys` (array size 41 -> 42).
- `configs/default.game.cfg`: `auto_close_spawn_screen = true` after `kill_cam`.

### The new leaf `src/unbound/ui/funnel_panels.hpp`

Header-only, `cc_library(name = "funnel_panels", hdrs = ["funnel_panels.hpp"], visibility = public)` in `src/unbound/ui/BUILD.bazel`, deps `:join_flow`, `:join_prompt`, `:scoreboard_layout`, `//src/unbound/render:api` (`session_types.hpp`: `MatchViewState`), `//src/unbound/world` (`spawn_zone.hpp`: `SpawnPickRefusal`), `//unbound/game:game_mode` (`ModeKind`), `//unbound/game:suit_cap`, `//unbound/common:suit`. These are the labels `:join_flow` and `:join_prompt` already use. No new package edge: `ui` already reaches all of them. Namespace `unbound::ui`.

Numbers (all engineering choices made with the developer, living in this header):
- Alphas: active 1.0, locked 0.6, done 0.2 (developer).
- Map inactive veil alpha 0.8 ("80% dimmed", developer).
- Geometry, logical px: panel padding 8, row gap 4, team button height 36, AUTO/SPECTATE row height 28, loadout row height 26, EDIT LOADOUTS button height 28, spawn panel height 56, Settings button height 28; the gap between panels and the column frame come from the caller (`render::k_loadout_panel_margin_px`, `render::k_funnel_dialog_width_px`). With four teams at the minimum logical viewport (1280x720) the column ends at y = 666 + 16 bottom margin = 682 < 720.

### Public API sketch

```cpp
/// \brief How one of the spawn screen's three panels draws and whether it takes clicks.
enum class PanelState : std::uint8_t {
    k_active,  ///< expanded, full brightness, its buttons take clicks
    k_locked,  ///< its title only, k_locked_panel_alpha, takes no clicks (not reachable yet)
    k_done,    ///< its title only, k_done_panel_alpha, a click reopens it (SELECT TEAM only)
};

inline constexpr float k_active_panel_alpha = 1.0F;
inline constexpr float k_locked_panel_alpha = 0.6F;
inline constexpr float k_done_panel_alpha = 0.2F;
/// \brief The veil alpha over an inactive map (FrameScene::spawn_zone_veil).
inline constexpr float k_map_inactive_veil_alpha = 0.8F;

/// \brief The titles a collapsed panel shows.
inline constexpr char const* k_team_panel_title = "SELECT TEAM";
inline constexpr char const* k_loadout_panel_title = "SELECT LOADOUT";
inline constexpr char const* k_spawn_panel_title = "SELECT SPAWN";

/// \brief The alpha `state` draws at: k_active_panel_alpha, k_locked_panel_alpha or
///   k_done_panel_alpha. Pure.
[[nodiscard]] constexpr float panelAlpha(PanelState state);

/// \brief What the panel model is decided from.
struct FunnelPanelInputs {
    JoinFunnel funnel;             ///< the shell's join funnel
    bool team_panel_open = false;  ///< the player reopened SELECT TEAM (FunnelState, plan 2)
    bool team_choice = true;       ///< false in a tutorial session: the team is the director's
};

/// \brief The three panels, the map and the scoreboard overlay for one frame.
struct FunnelPanels {
    PanelState team = PanelState::k_active;
    PanelState loadout = PanelState::k_locked;
    PanelState spawn = PanelState::k_locked;
    bool map_active = false;             ///< map presses pick spawns; no inactive veil
    bool scoreboard_over_lower = false;  ///< the compact scoreboard covers loadout and spawn
};

/// \brief The panel states of the spawn screen.
/// \detail "Team owed" is: team_choice and (no team picked, or watching, or auto_pending, or
///   team_panel_open). Team owed -> team k_active, loadout and spawn k_locked, map inactive,
///   scoreboard_over_lower true. Otherwise team is k_done when team_choice, k_locked when not;
///   loadout is k_active iff a team is picked and not watching, else k_locked; spawn is k_active
///   iff loadout is k_active and funnel.loadout_confirmed, else k_locked; map_active == (spawn ==
///   k_active); scoreboard_over_lower false. has_body does not change the result. Pure.
[[nodiscard]] constexpr FunnelPanels funnelPanels(FunnelPanelInputs const& in);

/// \brief The panel a refused M/Escape nags about (its frame blinks, plan 4): k_team when
///   panels.team is k_active; else k_loadout when !funnel.loadout_confirmed; else k_spawn. Pure.
enum class FunnelPanelId : std::uint8_t { k_team, k_loadout, k_spawn };
[[nodiscard]] constexpr FunnelPanelId owedPanel(FunnelPanels const& panels, JoinFunnel const& funnel);

/// \brief Whether opening the spawn screen now makes it a "reopen with a spot", the only screen
///   the auto-close setting governs: canRequestSpawn(funnel) and !funnel.watching and has_spot.
///   Pure.
[[nodiscard]] constexpr bool reopenWithSpot(JoinFunnel const& funnel, bool has_spot);

/// \brief A selection on the spawn screen.
enum class FunnelPick : std::uint8_t { k_loadout, k_spawn };

/// \brief Whether `pick` closes the spawn screen.
/// \detail In a tutorial session (`tutorial`) or on a screen that is not a reopen with a spot:
///   true for k_spawn, false for k_loadout. On a reopen with a spot outside a tutorial:
///   `auto_close` for both. Pure.
[[nodiscard]] constexpr bool spawnScreenClosesOnPick(FunnelPick pick, bool reopen_with_spot,
                                                     bool auto_close, bool tutorial);

/// \brief The team size the suit cap is measured against for the local player on `team`:
///   match.team_population[team], plus 1 unless the local player is already counted in it.
/// \pre team <= k_max_teams; `local_body_team` as suitAllowedForTeam's.
/// \detail "Counted" is exactly suitAllowedForTeam's rule: the local body is on `team`
///   (local_body_team == team), or there is no local body, match.local_agent_id is in match.queue
///   and match.local_team == team. Pure.
[[nodiscard]] std::size_t suitCapTeamSize(MatchViewState const& match,
                                          std::optional<std::uint8_t> local_body_team,
                                          std::uint8_t team);

/// \brief A loadout row's suit readout: how many of the team wear the suit and its cap.
struct SuitCount {
    std::size_t in_suit = 0;
    std::optional<std::size_t> cap;  ///< nullopt: unlimited
};

/// \brief The readout for `suit` on `team`.
/// \pre `suit` is a valid SuitType; team <= k_max_teams.
/// \detail in_suit = others_in_suit + 1 when local_body_suit is set, local_body_team == team and
///   *local_body_suit == suit, else others_in_suit. cap is nullopt when the suit's
///   match.suit_cap_thirds entry is >= k_suit_cap_unlimited or !teamPlayable(team,
///   match.team_count); else suitCap(thirds, suitCapTeamSize(match, local_body_team, team)).
///   `others_in_suit` is bodiesInSuit over the other agents, as for suitAllowedForTeam. Pure.
[[nodiscard]] SuitCount suitCountFor(MatchViewState const& match,
                                     std::optional<std::uint8_t> local_body_team,
                                     std::optional<suit::SuitType> local_body_suit,
                                     std::uint8_t team, suit::SuitType suit,
                                     std::size_t others_in_suit);

/// \brief "<in_suit> / <cap>", or "<in_suit> / -" for an unlimited cap (decimal, one space each
///   side of the slash). Pure.
[[nodiscard]] std::string suitCountText(SuitCount const& count);

/// \brief 'L', 'M' or 'H' for k_light, k_medium, k_heavy.
/// \pre `suit` is one of those three.
[[nodiscard]] constexpr char suitLetter(suit::SuitType suit);

/// \brief The hint the active spawn panel shows when nothing else is owed.
inline constexpr char const* k_spawn_panel_hint = "click for position, drag for facing";
/// \brief The line the spawn panel shows while the funnel's team is out of lives.
inline constexpr char const* k_no_lives_text = "No lives left: watching until the match ends";

/// \brief The one line the active spawn panel shows: k_no_lives_text when `out_of_lives`; else
///   for a refusal k_spawn_zone_refusal_text (k_outside_zone), k_spawn_reserved_refusal_text
///   (k_reserved_nearby), k_spawn_bounds_refusal_text (k_outside_bounds); else
///   k_spawn_panel_hint. Pure.
[[nodiscard]] constexpr char const* spawnPanelText(bool out_of_lives, SpawnPickRefusal refusal);

/// \brief The compact scoreboard's columns: the entries of visibleScoreboardColumns(mode) whose
///   id is k_kills, k_deaths or k_score, in that table's order (SCORE stays last). Pure.
[[nodiscard]] std::vector<ScoreboardColumn> compactScoreboardColumns(ModeKind mode);

/// \brief A rectangle in logical UI px, top-left origin.
struct PanelRect {
    float x = 0.0F;
    float y = 0.0F;
    float w = 0.0F;
    float h = 0.0F;
};

/// \brief Where the column sits: its right edge, top, width and the gap between its parts.
struct ColumnFrame {
    float right_px = 0.0F;
    float top_px = 0.0F;
    float width_px = 0.0F;
    float gap_px = 0.0F;
};

/// \brief The column's fixed rectangles.
struct FunnelColumnLayout {
    PanelRect team;
    PanelRect loadout;
    PanelRect spawn;
    PanelRect scoreboard;  ///< loadout.y to spawn.y + spawn.h, the column's width
    PanelRect settings;    ///< the Settings button under the spawn panel
};

/// \brief The column for a mode with `team_count` teams (0 = teamless).
/// \pre frame.width_px > 0; team_count <= 4.
/// \detail Every rect has x = frame.right_px - frame.width_px and w = frame.width_px. team.y =
///   frame.top_px, team.h = 2*8 + rows*36 + rows*4 + 28 with rows = max(team_count, 1);
///   loadout.y = team.y + team.h + gap, loadout.h = 2*8 + 9*26 + 9*4 + 28; spawn.y = loadout.y +
///   loadout.h + gap, spawn.h = 56; settings.y = spawn.y + spawn.h + gap, settings.h = 28;
///   scoreboard = {x, loadout.y, w, spawn.y + spawn.h - loadout.y}. The rects never overlap and
///   keep their order. The geometry does not depend on panel states. Pure.
[[nodiscard]] constexpr FunnelColumnLayout funnelColumnLayout(ColumnFrame const& frame,
                                                              std::uint8_t team_count);
```

`suitCapTeamSize`, `suitCountFor`, `suitCountText` and `compactScoreboardColumns` may be `inline` rather than `constexpr`.

### Blast radius

Counted from the BUILD files (bazel was not available in the planning workspace; the orchestrator re-runs `bazel query 'rdeps(//..., <target>)' | wc -l` before dispatch):
- `//src/unbound/config:config` (`game_config.hpp`): 67 direct, 84 transitive of ~1050 targets. One field, in step 1 on its own.
- `//src/unbound/ui:funnel_panels`: new, 0 dependents.
- No other header changes.

Expected size: 6 files (`game_config.hpp`, `game_config_fields.cpp`, `configs/default.game.cfg`, `ui/funnel_panels.hpp`, `ui/funnel_panels_test.cc`, `ui/BUILD.bazel`), 2 modules, about 40 coder turns.

## Acceptance criteria

- `auto_close_spawn_screen` parses, serializes and appears in `GET /schema` as a game-domain bool behind "advanced options", default true; the shipped `default.game.cfg` carries it and `default_config_files_test` passes.
- `funnel_panels.hpp` declares exactly the API above with that Doxygen, header-only, in target `//src/unbound/ui:funnel_panels`.
- `funnelPanels` gives each of these: fresh join (no team) -> team active, others locked, map inactive, scoreboard on; team picked, no loadout -> team done, loadout active, spawn locked, map inactive; loadout confirmed -> team done, loadout and spawn active, map active; team_panel_open with a full funnel -> team active, others locked, scoreboard on; watching -> team active, others locked; auto_pending -> team active; team_choice false with a team and loadout -> team locked, loadout and spawn active.
- `funnelColumnLayout` fits 1280x720 for team_count 0..4 with `ColumnFrame{1280 - 16, 16, 320, 16}`: settings.y + settings.h <= 720 - 16.
- `scripts/dependency-graph.sh --check`, `python3 scripts/unused_deps.py --check`, `python3 scripts/check_docs_refs.py --check` and `tools/run_tests.sh` pass.

## Test contract

`src/unbound/ui/funnel_panels_test.cc`, target `funnel_panels_test`.

- `panelAlpha`: one case per state; locked lies strictly between done and active.
- `funnelPanels`: input classes = {no team, team picked, team + loadout} x {watching, not} x {auto_pending, not} x {team_panel_open, not} x {team_choice, not}, and has_body true/false for the complete funnel (must not change the answer). Assert every field. Invariants over all classes: map_active == (spawn == k_active); scoreboard_over_lower implies loadout and spawn k_locked; team is k_done only when team_choice; spawn k_active implies loadout k_active.
- `owedPanel`: one case per branch.
- `reopenWithSpot`: true only for a complete funnel, not watching, with a spot; false for each condition missing; true for has_body true as well (k_playing).
- `spawnScreenClosesOnPick`: the full 2 x 2 x 2 x 2 truth table.
- `suitCapTeamSize`: counted by body; counted as a queued entrant without body; not counted (id not in queue; body on another team); boundary team_population 0.
- `suitCountFor`: own body in the suit on the team (+1), own body in another suit, own body on another team, no body; cap nullopt for thirds == k_suit_cap_unlimited and for an unplayable team (team 0 with team_count > 0, k_spectator_team); a capped suit's cap equals suitCap of thirds and suitCapTeamSize (relation, not a literal).
- `suitCountText`: "0 / -", a capped value, multi-digit counts.
- `suitLetter`: the three suits.
- `spawnPanelText`: out_of_lives wins over every refusal; each refusal maps to its join_prompt.hpp constant; k_none gives the hint.
- `compactScoreboardColumns`: for k_ctf and a non-CTF mode, the ids are exactly kills, deaths, score in that order, and the CTF-only columns never appear.
- `funnelColumnLayout`: for team_count 0..4: rect order and non-overlap, equal x and w, the scoreboard spans loadout top to spawn bottom, the team panel grows with the team count (0 and 1 equal), the fit at 1280x720 stated above.
- Config: in `game_config_test`, the key round-trips (`false` written and read back) and a missing key yields true.
- Smoke: none (no entry point uses the leaf yet; plan 2 carries the smoke scenario).
- Do not test: the pixel constants as literals other than through the relations above, the exact hint wording beyond equality with the named constants.

## Playtest steps

None for this plan (no visible change). Plan 4 carries the series' playtest steps.

## Sequencing

1. Config field, descriptor, advanced key, `default.game.cfg`, config test. Builds and tests green alone.
2. `ui/funnel_panels.hpp` + BUILD target + test.

Disjoint from plan 3; may run in parallel with it.

## Open questions

None.

## Out of scope / follow-ups

- `suitAllowedForTeam` (join_flow.hpp) could call `suitCapTeamSize` instead of repeating the counted rule; left alone here because `join_flow.hpp` has ~67 dependents. Candidate for plan 5 or a later tidy.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (no sim change).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
