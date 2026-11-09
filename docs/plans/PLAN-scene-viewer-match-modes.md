# PLAN-scene-viewer-match-modes: the scene viewer stages a mode, a phase, shootout lines and a banner

Status: ready
Pair: normal
Backlog source: docs/backlog/MINOR4-scene-viewer-match-modes.md
Concept sources: guidance/unbound - gametypes.csv row "shootout (team-duel-mode),"like above, only that the survivor respawns at his last hitpoints, the looser is replaced by his next-in-line team-mate"" (the line this plan makes photographable; no rule of it changes). No `guidance/deviation-*.md` or `under-playtest-*.md` touches the scoreboard, the match strip or the viewer.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

HUD that depends on the game mode or the match phase (shootout LINE column, the intermission "next round" strip, round banners) merges today without pictures, because the scene viewer cannot stage it; its checks fall to playtest steps.
This plan gives the viewer script grammar for mode, phase, player names and one banner, and makes it draw them through the same derivation the game uses, so the art critic judges the game's rules and not a copy of them.
To make that possible the derivation, today inline in `app/main.cpp`, becomes one pure function with a header contract.

## Scope

- In: `app::matchHudViewFrom`, the `MatchViewState` -> `MatchHudView` derivation as a pure function in a new app leaf; `main.cpp` calls it, behaviour unchanged.
- In: viewer grammar `--match-mode`, `--match-phase`, `--match-banner`, `--name`, `--agent name=`.
- In: viewer fixtures: a staged `MatchViewState` (mode, phase, shootout lines from the scene's agents, one match event), score rows with names and line places.
- In: the viewer feeds that state to the `score` element, to `FrameScene::match` (strip, banner, the Tab board's mode) and to the map-select column's compact board.
- In: three canned scenes that shoot the shootout board, the intermission strip with a banner, and the compact board, each at 1280x720 and 1920x1080 with 32-byte names.
- Out: any change to what the game draws. A clipped strip or an ugly board seen in the new pictures is a finding for its own draft, not for this coder.
- Out (follow-up, next plan of this draft): the duel ladder strip (queue place, "up next", the spectating line: `MatchViewState::queue` and the `spectating` input stay empty/false in the viewer) and the slice-wars front label (`zone_owners` stays empty; it needs a map with slice zones).
- Out: `docs/issues/low-26-09-15-12-scene-viewer-state-flags.md` stays as it is (its grey row still comes from a fixture).
- Out: the report's D6 gap "-" for no line place and the blank LINE total in `render/hud_common.cpp`; only the strip half of D6 gets a contract here.

## Current state

All read for this plan at `a38cb31`.

- `tools/scene_viewer/scene_script.hpp`: `SceneScript::match` (`--match`, no value) and `SceneScript::scoreboard` (`--scoreboard`); `SceneAgentSpec` has no name. Parser in `scene_script.cpp`: value flags in one `else if (flag == ...)` chain, `--agent` pairs split on `,` then on the first `=` (`parseAgentSpec`), "needs" checks after the whole argv (lines 930 to 969), the ego built from the script's top-level fields after them.
- `tools/scene_viewer/scene_viewer.cpp`:
  - `--match` builds a `MatchHudView scripted_match` once (show, phase "live", 260 s, `round_based` false, scores {1, 0}, one `FlagStatusView` per world flag with carrier name "guy"); `mode` is never set (stays `k_roam`). It goes only to `shell_hud_inputs.match` (the `score` HUD element).
  - `FrameScene::match` is never set, so `render::drawMatchHud` returns at `!match.show` and `render::drawScoreboard(s.scoreboard, s.match.mode, ...)` (`render/renderer3d_impl.cpp:691`, `renderer2d_impl.cpp:242`) always gets `k_roam`.
  - `--scoreboard` sets `scene.scoreboard = sceneScoreRows(world)`.
  - `--menu map-select` passes a default `MatchViewState` to the funnel column, `ui::suitCountFor` and `ui::compactScoreboardColumns(match.mode)`; the compact board draws while `funnel_panels.scoreboard_over_lower` (stages `team` and `reopen`, `ui/funnel_panels.hpp`).
  - `sceneRoster` gives a roster tag (name `botDisplayName(suit)`) to every non-ego agent with a `body=` or `effect=` key.
  - Scene agents have `agent_id == index in script.agents` (`scene_runner.hpp` `buildSceneSetup`); the ego is id 0.
- `tools/scene_viewer/scene_fixtures.hpp`: `sceneScoreRows(WorldState const&)`: one present row per agent (name `botDisplayName`, score = agent id), then one absent row "left_the_match" per team; `line_position` stays 0.
- `src/unbound/app/main.cpp` lines 1768 to 1876: the match HUD view is built inline from `view->match` (`MatchViewState`, `render/session_types.hpp`): phase name, clock, round, overtime, slice-wars front label, team scores, spectating, queue place, up-next name, the shootout strip rows (only `mode == k_shootout && phase == k_intermission`, via `ui::shootoutLineText(teamDisplayName(team), names)`), the banner (`matchBannerFor`, `k_match_banner_hold_s` 2.5, `k_match_banner_fade_s` 1.0, `render/visuals.hpp`) and one `FlagStatusView` per flag. No header function, no test.
- `src/unbound/render/renderer_api.hpp` `MatchHudView`; `render/hud_common.hpp` `drawMatchHud`, `matchStripHasContent`, `drawScoreboard`; `ui/scoreboard_layout.hpp`: the LINE column is `shootout_only`; `ui/shootout_line.hpp` `shootoutLinePosition`, `shootoutLineText`.
- `rules/shootout.hpp` `shootoutShownLine`: lines are empty in warmup, the remaining line in live, the next round's line in an intermission. `session/session_feed.cpp` `makeMatchView`: `round_based = rulesFor(mode).life == LifeKind::k_round_based`.
- `unbound/game/game_mode.hpp`: `modeKindFromName` (exact, case-sensitive `modeName`), `rulesFor`, `k_max_teams` 4. `src/unbound/net/messages.hpp`: `k_max_player_name_bytes` = 32 (the viewer never links `net`).
- `scripts/dependency_rules.txt` already allows `tools/scene_viewer -> app`, `ui`, `rules`, `render:api`, `render:visuals`; `app -> *`.
- STATUS "Maps, world, editor, tools" says the viewer "cannot show ... match banners"; the orchestrator rewrites that bullet when this lands.

## Design

Two modules: `src/unbound/app` (one new leaf, one call site) and `tools/scene_viewer`. No new package edge. No sim, wire, config or key change; main thread only.

### 1. `app:match_hud_view` (new leaf)

`src/unbound/app/match_hud_view.hpp` and `.cpp`, target `//src/unbound/app:match_hud_view`, namespace `unbound::app`, no ImGui. Deps as the code needs them, from: `//src/unbound/render:api`, `//src/unbound/render:visuals`, `//src/unbound/rules:slice_wars`, `//src/unbound/ui:shootout_line`, `//src/unbound/world:team_palette`, `//unbound/game:game_mode`, `//unbound/game:match_phase`, `//unbound/state:agent`, `//unbound/state:flag`, `//unbound/common:units`.

The function body is `main.cpp`'s block moved, statement for statement; `main.cpp` keeps `name_for` and replaces the block by one call with

- `allowed = !tutorial_active || tutorial_view.show_teams`,
- `spectating = shell.cameras.spectating && !shell.death.killcam_on && !shell.death.death_zoom.has_value()`,
- `now_ns = frame.epoch_now_ns`, `flags = flags`,
- `ego = local_view.has_body ? &snapshot : nullptr`, `others = bots`.

`ego` is a raw pointer on purpose: nullable and non-owning (GUIDELINES "References ... over pointers").

### 2. Viewer grammar (`scene_script.hpp`, `scene_script.cpp`)

| Flag | Value | Stored in | Error text |
|---|---|---|---|
| `--match-mode` | a `modeName` (`roam`, `duel`, `shootout`, `ffa`, `tdm`, `ctf`, `control`, `roughball`, `slice_wars`) | `SceneScript::match_mode`, default `k_tdm` | `unknown --match-mode '<v>'` |
| `--match-phase` | `warmup`, `live`, `intermission` | `SceneScript::match_phase`, default `k_live` | `unknown --match-phase '<v>'` |
| `--match-banner` | a banner token, table in section 3 | `SceneScript::match_banner`, default nullopt | `unknown --match-banner '<v>'` |
| `--name` | 1 to 32 bytes | `SceneScript::name`, copied into `agents[0].name` | `invalid --name '<v>'` |
| `--agent name=` | 1 to 32 bytes (no `,`: the pair separator splits there first) | `SceneAgentSpec::name` | `--agent: invalid name '<v>'` |

- Each flag repeated: the last wins.
- `--match-mode`, `--match-phase`, `--match-banner` without `--match`: `--match-mode needs --match` (the same form for the other two), checked after the whole argv like the existing "needs" checks, in this order: mode, phase, banner.
- The default mode is `tdm` because it keeps today's plain `--match` picture: two teams, continuous, so the view shows, scores read 1 : 0, no round prefix, and the Tab board has the same columns as `roam`.
- 32 is `k_max_player_name_bytes`' value, kept as `k_scene_name_max_bytes` in `scene_script.hpp` with a comment naming the wire constant (the viewer must not link `net`).

### 3. Viewer fixtures (`scene_fixtures.hpp`, `scene_fixtures.cpp`)

Banner tokens, with `ego` = agent id 0, `rival` = agent id 1 (it need not exist), `own` = `script.agents[0].team`, `other` = 2 when `own` is 1, else 1, `round` = `k_scene_match_round_index`:

| Token | `kind` | `subject_agent` | `other_agent` | `winner_team` | `value` |
|---|---|---|---|---|---|
| `round_start` | `k_round_start` | ego | rival | 0 | 0 |
| `round_won` | `k_round_end` | ego | 0 | own | 0 |
| `round_lost` | `k_round_end` | rival | 0 | other | 0 |
| `round_draw` | `k_round_end` | 0 | 0 | 0 | 0 |
| `match_won` | `k_match_end` | ego | 0 | own | 0 |
| `match_lost` | `k_match_end` | rival | 0 | other | 0 |
| `up_next` | `k_up_next` | ego | 0 | own | 0 |
| `eliminated` | `k_elimination` | ego | rival | 0 | 0 |
| `opponent_down` | `k_elimination` | rival | ego | 0 | 0 |
| `overtime` | `k_overtime` | 0 | 0 | 0 | 0 |
| `go` | `k_countdown` | 0 | 0 | 0 | 0 |

`detail` is 0 and `round_index` is `round` in every row. The text and colour are whatever `matchBannerFor` gives the ego; with `--ego-team 0` the won/lost tokens read as a draw or "OVER", which is the game's own rule and not checked by the parser.

Numbers (engineering choices, in `scene_fixtures.hpp`): `k_scene_match_round_index` = 2 (the banner reads "ROUND 3"), `k_scene_match_remaining_ns` = 260 s (today's 4:20), team 1's score 1 and every other score 0 (today's 1 : 0). The staged event is received at 0 ns and the viewer passes the shot time as `now_ns`, so a shot at 0 to 2500 ms shows the banner opaque, at 3000 ms half faded, from 3500 ms not at all.

### 4. Viewer wiring (`scene_viewer.cpp`)

- Delete the hand-built `scripted_match`. With `--match`, inside `render_tick`: `match_state = sceneMatchView(script, world)`, then `scripted_match = app::matchHudViewFrom(match_state, {.allowed = true, .spectating = false, .now_ns = scene_input.now_ns, .flags = world.flags, .ego = nullptr, .others = world.agents}, name_fn)` where `name_fn(id)` is `sceneAgentName` of the world agent with that id, else `"agent <id>"`.
- `shell_hud_inputs.match = &scripted_match` as today, and new: `scene.match = scripted_match` after `buildFrameScene`. Without `--match` both stay as today (null, default).
- `--scoreboard`: `sceneScoreRows(script, world, lines)` with `lines = match_state.shootout_lines` under `--match`, else all empty.
- `--menu map-select`: the column's `match`, `suitCountFor` and `compactScoreboardColumns` read `match_state` under `--match`, else the default `MatchViewState` as today; the compact board's rows come from the same three-argument `sceneScoreRows`.
- `sceneRoster`: a non-ego agent also gets a tag when it has a `name=`; every tag's name is `sceneAgentName`. The ego (id 0) still gets none.
- The scripted announcement and event-log feeds of `--match` stay untouched.

Visible change to existing pictures: with `--match --flags` the carried flag's label reads the carrier's scene name (`bot_<suit>` or its `--name`) instead of "guy". Nothing else of a plain `--match` shot changes.

### 5. Canned scenes (`tools/scene_viewer/scenes/`)

Same header and shape as `ui_a_hud.sh` (`out="${1:-/tmp/unbound_sv/<name>}"`, the built binary, never a build); each script runs the viewer twice, `--size 1280x720` into `"$out/720"` and `--size 1920x1080` into `"$out/1080"`. All use `--hud configs/default.hud.cfg --ego-team 1 --at 0`, the ego named `--name Core_Player_With_A_Long_Name_001`, and five more agents, two on team 1 and three on team 2, each with a 32-byte `name=` of the same pattern (`Core_..._002`, `_003`, `Deep_Player_With_A_Long_Name_001` to `_003`) and its own `x=`/`y=` 2 m apart.

- `match_a_shootout_board.sh`: `--match --match-mode shootout --match-phase live --scoreboard`.
- `match_b_shootout_strip.sh`: `--match --match-mode shootout --match-phase intermission --match-banner round_won`.
- `match_c_shootout_spawn_board.sh`: the map and menu flags of `ui_d_map_select.sh` plus `--funnel-stage team --match --match-mode shootout --match-phase live`.

Example (one of the two runs of `match_b`):

```sh
bazel-bin/tools/scene_viewer/scene_viewer --out "$out/1080" --size 1920x1080 \
    --hud configs/default.hud.cfg --ego-team 1 --name Core_Player_With_A_Long_Name_001 \
    --agent team=1,x=2000,y=0,name=Core_Player_With_A_Long_Name_002 \
    --agent team=1,x=4000,y=0,name=Core_Player_With_A_Long_Name_003 \
    --agent team=2,x=0,y=2000,name=Deep_Player_With_A_Long_Name_001 \
    --agent team=2,x=2000,y=2000,name=Deep_Player_With_A_Long_Name_002 \
    --agent team=2,x=4000,y=2000,name=Deep_Player_With_A_Long_Name_003 \
    --match --match-mode shootout --match-phase intermission --match-banner round_won \
    --at 0
```

### Public API sketch

`src/unbound/app/match_hud_view.hpp`:

```cpp
/// \brief What the match HUD view needs besides the match state.
struct MatchHudContext {
    /// False hides the whole view (the tutorial before it shows teams).
    bool allowed = true;
    /// The local player watches as a spectator, outside a kill cam and a death zoom.
    bool spectating = false;
    /// Now, on the clock `MatchEventTag::received_at_ns` was stamped with.
    std::int64_t now_ns = 0;
    std::span<FlagState const> flags;
    /// The local body, or null without one. Nullable and non-owning.
    PlayerState const* ego = nullptr;
    /// Every other body in view.
    std::span<PlayerState const> others;
};

/// \brief The display name of an agent id.
using AgentNameFn = std::function<std::string(std::uint64_t)>;

/// \brief The match HUD view of `match` for one frame. Pure.
/// \pre `name_for` is callable.
/// \detail Field by field:
///   - `mode`, `round_index`, `round_based`: copied from `match`.
///   - `show`: (`match.round_based` or `match.team_count > 0`) and `context.allowed`. Every
///     other field is filled whatever `show` is.
///   - `phase_name`: "warmup", "live" or "intermission" for `match.phase`.
///   - `phase_remaining_s`: `match.phase_remaining_ns` in seconds.
///   - `overtime`: `match.overtime != OvertimeKind::k_none` and the phase is live.
///   - `front_label`: in k_slice_wars with non-empty `zone_owners` and a front
///     (`sliceWarsFrontOf`), "front: slice <front + 1>/<zone_owners.size()>"; else empty.
///   - `team_scores`: `match.team_scores[team]` for team 1..`match.team_count`, in that order.
///   - `spectating`: `context.spectating`.
///   - `queue_position`: 1 + the index of the first `match.queue` entry equal to
///     `match.local_agent_id`; 0 when it is not queued.
///   - `up_next_name`: `name_for(match.queue[match.team_count])` when the queue is longer than
///     `match.team_count`; else empty.
///   - `shootout_line_rows`: only in k_shootout and the intermission phase: for team
///     1..`match.team_count` ascending, each team with a non-empty `match.shootout_lines[team]`
///     gives one row `ui::shootoutLineText(teamDisplayName(team), names)`, `names` being
///     `name_for` of the line's ids in order. Empty in every other mode and phase, whatever the
///     lines hold.
///   - banner: over `match.events` oldest first, an event counts when
///     `matchBannerFor(event, {match.local_agent_id, match.local_team})` is not k_none and its
///     fade is above 0, where age = (`context.now_ns` - `received_at_ns`) in seconds and fade is
///     1 up to `k_match_banner_hold_s`, then 1 - (age - hold) / `k_match_banner_fade_s`. The
///     last event that counts sets `banner_text` (the banner's text, plus " " and the event's
///     `round_index + 1` when the banner `shows_round`), `banner_color` (the banner's colour,
///     alpha 1) and `banner_alpha` (the fade clamped to [0, 1]). No event counts: empty text,
///     alpha 0.
///   - `flags`: one entry per `context.flags` entry in order: `team_id` and `phase` of the flag;
///     k_carried: `carrier_name` = `name_for(holder)` and `carrier_team` = the team of
///     `context.ego` when its agent id is the holder, else of the first `context.others` body
///     with that id, else 0; k_flying and k_dropped: `return_remaining_s` = the flag's
///     `return_remaining_ns` in seconds; every other field default.
[[nodiscard]] MatchHudView matchHudViewFrom(MatchViewState const& match,
                                            MatchHudContext const& context,
                                            AgentNameFn const& name_for);
```

`tools/scene_viewer/scene_script.hpp` (data; the parse rules go into the field comments and into `parseSceneArgs`' `\detail` list):

```cpp
/// \brief Longest `--name` / `--agent name=` in bytes: the value of the wire's
///   k_max_player_name_bytes (net/messages.hpp), which the viewer cannot include.
inline constexpr std::size_t k_scene_name_max_bytes = 32;

/// \brief `--match-banner <token>`: the one match event `--match` stages, as the ego sees it.
/// \detail Tokens are the enumerator names without `k_` (`round_start`, `round_won`,
///   `round_lost`, `round_draw`, `match_won`, `match_lost`, `up_next`, `eliminated`,
///   `opponent_down`, `overtime`, `go`); any other value is the parse error
///   `"unknown --match-banner '<v>'"`. The event of each token: `sceneMatchEvent`.
enum class SceneMatchBanner {
    k_round_start, k_round_won, k_round_lost, k_round_draw, k_match_won, k_match_lost,
    k_up_next, k_eliminated, k_opponent_down, k_overtime, k_go,
};

// in SceneAgentSpec:
    /// `name=<text>`: the agent's display name, 1..k_scene_name_max_bytes bytes, else
    ///   `"--agent: invalid name '<v>'"`. nullopt: `botDisplayName` of its suit. For `agents[0]`
    ///   it is `SceneScript::name`.
    std::optional<std::string> name;

// in SceneScript:
    /// `--name <text>`: the ego's display name, 1..k_scene_name_max_bytes bytes, else
    ///   `"invalid --name '<v>'"`; copied into `agents[0].name`. Repeated: the last wins.
    std::optional<std::string> name;
    /// `--match-mode <mode>`: the staged match's mode, a `modeName` (`modeKindFromName`); any
    ///   other value is `"unknown --match-mode '<v>'"`. Needs `--match`, else
    ///   `"--match-mode needs --match"`. Repeated: the last wins. Default k_tdm.
    ModeKind match_mode = ModeKind::k_tdm;
    /// `--match-phase warmup|live|intermission`; any other value is
    ///   `"unknown --match-phase '<v>'"`. Needs `--match`, else `"--match-phase needs --match"`.
    ///   Repeated: the last wins. Default k_live.
    MatchPhase match_phase = MatchPhase::k_live;
    /// `--match-banner <token>`: see SceneMatchBanner. Needs `--match`, else
    ///   `"--match-banner needs --match"`. Repeated: the last wins. nullopt: no event.
    std::optional<SceneMatchBanner> match_banner;
```

`SceneScript::match`'s comment is rewritten to: `--match` stages `sceneMatchView` for the `score` element, the match strip, the banner and the Tab board's mode, plus the scripted announcement and event-log feeds (that part of the text stays).
The three "needs --match" checks run after the whole argv, mode before phase before banner, so flag order does not matter.

`tools/scene_viewer/scene_fixtures.hpp`:

```cpp
/// \brief The round index the staged match and its event carry.
inline constexpr std::uint32_t k_scene_match_round_index = 2;
/// \brief The staged phase clock.
inline constexpr std::int64_t k_scene_match_remaining_ns = 260'000'000'000;

/// \brief The display name of `agent` in the scene: `script.agents[id].name` when
///   `id = agent.spawn.agent_id` indexes `script.agents` and that name is set, else
///   `botDisplayName(agent.spawn.suit_type)`. Pure.
[[nodiscard]] std::string sceneAgentName(SceneScript const& script, PlayerState const& agent);

/// \brief The match event `banner` stages for an ego with agent id 0 on team `ego_team`. Pure.
/// \detail With rival = agent id 1 and other = 2 when `ego_team` is 1, else 1; (kind, subject,
///   other agent, winner team):
///   k_round_start (k_round_start, 0, 1, 0); k_round_won (k_round_end, 0, 0, ego_team);
///   k_round_lost (k_round_end, 1, 0, other); k_round_draw (k_round_end, 0, 0, 0);
///   k_match_won (k_match_end, 0, 0, ego_team); k_match_lost (k_match_end, 1, 0, other);
///   k_up_next (k_up_next, 0, 0, ego_team); k_eliminated (k_elimination, 0, 1, 0);
///   k_opponent_down (k_elimination, 1, 0, 0); k_overtime (k_overtime, 0, 0, 0);
///   k_go (k_countdown, 0, 0, 0). `round_index` is k_scene_match_round_index, `detail` 0 and
///   `value` 0 in every one.
[[nodiscard]] MatchEventData sceneMatchEvent(SceneMatchBanner banner, std::uint8_t ego_team);

/// \brief The match state `--match` stages over `world`. Pure.
/// \pre `script.agents` is not empty (every parsed script has the ego).
/// \detail `mode` = `script.match_mode`; `phase` = `script.match_phase`; `round_based` and
///   `team_count` from `rulesFor(mode)` (round based: `life == LifeKind::k_round_based`);
///   `phase_remaining_ns` = k_scene_match_remaining_ns; `round_index` =
///   k_scene_match_round_index; `team_scores[1]` = 1 when `team_count >= 1`, every other score
///   0; `local_agent_id` = 0; `local_team` = `script.agents[0].team`.
///   `shootout_lines`: in k_shootout outside warmup, for teams 1 and 2 the agent ids of
///   `world.agents` on that team in ascending id; every line empty in warmup and in every other
///   mode. `events`: with `script.match_banner` exactly one tag, `sceneMatchEvent(banner,
///   local_team)` received at 0 ns; else empty. Every other field keeps `MatchViewState`'s
///   default.
[[nodiscard]] MatchViewState sceneMatchView(SceneScript const& script, WorldState const& world);

/// \brief The `--scoreboard` rows: one present row per agent of `world` in `world.agents` order
///   (name `sceneAgentName`, its team, the agent id as score, `line_position` =
///   `ui::shootoutLinePosition(shootout_lines, team, agent id)`), then one absent row per team
///   that has agents (`present == false`, name "left_the_match", line_position 0), lowest team
///   first. Empty `world`: empty. Pure.
[[nodiscard]] std::vector<ScoreRow> sceneScoreRows(
    SceneScript const& script, WorldState const& world,
    std::array<std::vector<std::uint64_t>, k_max_teams + 1> const& shootout_lines);

/// \brief `sceneScoreRows(SceneScript{}, world, {})`: every name `botDisplayName`, every
///   `line_position` 0.
[[nodiscard]] std::vector<ScoreRow> sceneScoreRows(WorldState const& world);
```

### Blast radius

Counts from `bazel query 'rdeps(//..., <target>)' | wc -l` (the tree has 1277 targets):

- `//tools/scene_viewer:scene_script` (`scene_script.hpp`): 20, all in `tools/scene_viewer` and `tools/bench`. Edited once, in step 2.
- `//tools/scene_viewer:scene_fixtures` (`scene_fixtures.hpp`): 4.
- `//src/unbound/app:match_hud_view`: new; users are `app:main` and `tools/scene_viewer:scene_viewer`.
- `src/unbound/app/main.cpp`: a binary source, nothing depends on it.
- No shared header is edited (`render:api` with 183 dependents is read only).

Size: 12 files (`app/match_hud_view.hpp`, `.cpp`, `app/BUILD.bazel`, `app/main.cpp`; `scene_script.hpp`, `.cpp`, `scene_fixtures.hpp`, `.cpp`, `scene_viewer.cpp`, `tools/scene_viewer/BUILD.bazel`; three scene scripts counted as one), 2 modules, about 90 coder turns.

### Derived data

None: no sim, snapshot, kernel hash, replay, map, hold table or config change. Docs the orchestrator updates on landing: the STATUS scene-viewer bullet ("cannot show ... match banners"), MAP's `app` list (`match_hud_view.hpp`) and its `tools/scene_viewer` bullet (`scene_fixtures`: staged match).

## Acceptance criteria

- `src/unbound/app/match_hud_view.hpp` declares `MatchHudContext`, `AgentNameFn` and `matchHudViewFrom` with the Doxygen above; `main.cpp` fills its `MatchHudView` by one call to it and no longer calls `matchBannerFor` or `ui::shootoutLineText` itself.
- `matchHudViewFrom` gives shootout strip rows only for `k_shootout` in the intermission phase, for every other mode and phase none, whatever `shootout_lines` holds.
- `parseSceneArgs` accepts `--match-mode` for each of the nine `modeName`s, `--match-phase` for the three phases, `--match-banner` for the eleven tokens, `--name` and `--agent name=`, with the errors of the Design table; each of the three match flags without `--match` is its "needs --match" error.
- `sceneMatchView` gives non-empty lines only in `k_shootout` outside warmup, and then each of teams 1 and 2 lists exactly the world's agents of that team.
- With `--match --match-mode shootout --match-phase live --scoreboard`, the `line_position` of every present row on team 1 or 2 is its 1-based place among its team's agents by ascending id, and 0 for a row on any other team; without `--match` every `line_position` is 0.
- In `scene_viewer.cpp` the staged view reaches `shell_hud_inputs.match`, `FrameScene::match` and the map-select column from one `sceneMatchView` result per rendered tick; no `MatchHudView` field is assigned by hand there.
- A parsed plain `--match` script has mode `k_tdm`, phase `k_live`, no banner; its staged view shows, reads phase "live", scores {1, 0}, no strip rows, banner alpha 0.
- `tools/scene_viewer/scenes/match_a_shootout_board.sh`, `match_b_shootout_strip.sh` and `match_c_shootout_spawn_board.sh` exist; each writes `720/0.png` and `1080/0.png` under its output directory (run outside the sandbox by the orchestrator, PNGs counted).
- `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

`app::matchHudViewFrom` (construct `MatchViewState` by hand; a name function that returns a string derived from the id):
- `show`: round based with 0 teams; continuous with teams; continuous with 0 teams (false); any of them with `allowed` false (false). The other fields are still filled when `show` is false.
- Phase name for each of the three phases; `overtime` true only for a non-none kind in live.
- `team_scores`: length equals `team_count`, order team 1 first; `team_count` 0 gives none.
- Queue: local id first, later, absent (0); `up_next_name` with queue length equal to `team_count` (empty) and one longer (the name of that entry).
- Front label: slice wars with owners that have a front (the documented format); slice wars with empty owners; another mode with owners (empty).
- Strip rows: shootout intermission with both lines; with one empty line (one row, the other team's); shootout live and warmup with lines set (none); another mode in intermission with lines set (none). The row text equals `ui::shootoutLineText` of the team's display name and the names, not a literal.
- Banner: no events; one event at age 0 (alpha 1, text of `matchBannerFor`); a round start (text ends in the event's `round_index + 1`); age exactly the hold (alpha 1); 1 ns past the hold (below 1, above 0); 1 ns before hold + fade (above 0); exactly hold + fade (no banner); an event that is k_none for this viewer (someone else's elimination) is skipped; two counting events: the later in the list wins; an expired later event leaves the earlier counting one.
- Flags: home, carried by the ego (team from `ego`), carried by an `others` body, carried by an unknown id (team 0, name still from `name_for`), dropped (remaining seconds); order follows `context.flags`. Agent id 0 is an ordinary holder.

`parseSceneArgs`: each new flag valid and invalid; `--match-mode Shootout` (case) is unknown; each match flag without `--match`; flag order (`--match` last) is accepted; repeated flag, last wins; `--name` of 1, 32 (accepted) and 33 bytes and empty (rejected); `--agent name=` likewise; a name with spaces is kept as given; plain `--match` keeps the defaults; the ego's `agents[0].name` equals `--name`.

`sceneAgentName`: named agent; unnamed agent (`botDisplayName` of its suit); an agent id beyond `script.agents`.

`sceneMatchEvent`: each of the eleven tokens against the documented tuple, for ego team 1 and ego team 2 (the "other" team flips); and for each token on a numbered ego team, `matchBannerFor(event, {0, ego_team})` is not `k_none`.

`sceneMatchView` (worlds from `buildSceneSetup` of a parsed script): `round_based` and `team_count` equal `rulesFor(mode)`'s for every mode; lines for shootout live and intermission (per team, ascending id, ego included); empty in shootout warmup and in a non-shootout mode; an agent on team 0 or 3 is in no line; events empty without a banner and exactly one with it.

`sceneScoreRows` (three arguments): names from the script; `line_position` equals `ui::shootoutLinePosition` for present rows and 0 for absent rows; empty lines give 0 everywhere; the one-argument form equals the three-argument form with a default script and empty lines.

Smoke: `scene_viewer --out <tmp> --match --match-mode shootout --match-phase intermission --match-banner round_won --scoreboard --name <32 bytes> --agent team=2,x=2000,y=0,name=<32 bytes> --hud default --at 0` exits 0 and writes `0.png` (skip on exit 3, as the other smoke tests do); `--match-mode shootout` without `--match` exits 2.

Do not test: pixel content of any PNG, the banner hold and fade lengths as numbers (use the constants), the literal value of `k_scene_match_round_index` or `k_scene_match_remaining_ns`, banner texts or colours as literals, the strip's layout, ImGui drawing.

## Playtest steps

None new: the game draws what it drew. P-MOD-62 (shootout line and strip) and P-MOD-55 (round banners) stay open and now also confirm that the extraction changed nothing. What the new pictures show is judged by the art critic from the three canned scenes.

## Sequencing

1. `src/unbound/app/match_hud_view.hpp`, `.cpp`, the `match_hud_view` target in `src/unbound/app/BUILD.bazel`; `main.cpp` calls it; `:main` gains the dep and loses the deps `main.cpp` no longer includes directly (run `python3 scripts/unused_deps.py --check`). Builds alone; the game is unchanged.
2. `scene_script.hpp`, `scene_script.cpp`, `:scene_script` deps (`//unbound/game:game_mode`, `//unbound/game:match_phase`): the constant, the enum, the fields, the parsing and the "needs" checks. Builds alone; nothing reads the fields yet.
3. `scene_fixtures.hpp`, `.cpp`, `:scene_fixtures` deps (`//src/unbound/ui:shootout_line`, `//unbound/game:game_mode`, `//unbound/game:match_event`, `//unbound/game:match_phase`, `//unbound/state:agent`): the four new functions; the one-argument `sceneScoreRows` stays and delegates, so every existing caller and test compiles.
4. `scene_viewer.cpp` and `:scene_viewer` deps (`//src/unbound/app:match_hud_view`): the wiring of Design section 4.
5. The three scene scripts.

Step 1 touches only `app`, steps 2 to 5 only `tools/scene_viewer`. The plan can run beside PLAN-ffa-score-column and the flag-score plans (disjoint files; they edit comments in `render/view_state.hpp`, which this plan only reads). It cannot run beside another plan that edits `app/main.cpp`'s match HUD block or `scene_script.hpp`.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (the three fixture constants are today's viewer values or stated choices; 32 is the wire constant's value), and every criterion was recomputed from the rules (banner window 0 to 2500 ms opaque, gone from 3500 ms, from hold 2.5 s and fade 1.0 s).
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] No geometric, manoeuvre or search premise, so no probe; derived data listed (none).
- [x] No new playtest ID; the issue named exists; shot times are 0 ms; no "with tests" in coder steps.
- [x] No new dependency edge: every `tools/scene_viewer` and `app` edge used is in `scripts/dependency_rules.txt`.
- [x] Blast radius filled in; no shared header is edited; 12 files, 2 modules.
- [x] Simulation invariants hold (sim untouched).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
