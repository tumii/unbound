# PLAN-match-summary-screen: the end-of-match and end-of-map screen per mode, with highlight replays

Status: in-progress
Pair: normal (recommended: a new pure `ui` leaf, a shell module, an app panel and a contained change to the live spool in `app/session.cpp`; every decision is written down, no sim or wire change, but it spans six packages and the session threads, so not `low`)
Backlog source: docs/backlog/game-modes-and-scoring.md (plan 5 of 5: laser-mark -> match-stats -> mode-scoring -> suit-limits -> match-summary-screen; the first four have landed), the goal "an extended scoreboard screen, showing some details and highlights of the game", the CTF / Duel / TDM stat lists, "Note: I think we can leave the Flag word out, since it is everywhere and clutters the view", "Stats are shown at the end of a round. At the end of the map, Winner stats are shown and accuracy/longest/most/hardest is globally evaluated and awarded", and "evaluate if we can have a picture-in-picture replay player here ... clicking on a stat would jump the player to the kill-cam".
Concept sources: guidance/unbound - gameplay.csv rows ",general,scoring in game should teach score-affine players to fullfill their respective role rather than only reflect k/d ratio" and ",role dependent,in objective-based game modes scores might differ per role per task"; guidance/unbound - spectating.csv row ",general,""have tools available (hotkeys for players, places, flags; mini stats (see starcraft)) at launch!"""; guidance/unbound - core features.csv row ",""...being a spectator """"e-sport"""""",implies good observer/replay support"; guidance/unbound - menus.csv row ",stats,""we all love bars moving from left to right, right? ...""". No `guidance/deviation-*.md` touches these rows.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

When a match or map ends, every player and spectator sees what happened: the mode's stats per player, the winner, and the awards with their values. Clicking an award replays its moment from the award winner's eyes out of the in-memory live buffer, so a great midair or a fast grab can be watched again right away.

This makes the server's stats visible: `MatchSummary` already reaches every client and nothing shows it today. It also starts the observer and replay story the concept asks for. The CTF role column shows each player's role, so scoring reflects more than kills and deaths.

## Decisions (developer, planning session)

- **Open and close.**
  - The screen opens by itself, passive and input-transparent, when a summary arrives. It stays through intermission and warmup until the next match goes live.
  - Holding Tab shows the live scoreboard instead.
  - A new rebindable key `bind_match_summary` (default `N`, free since the loadout screen moved to `L`) cycles closed → focused, passive → focused, and focused → closed.
  - Escape closes a focused screen.
  - A focused screen is modal like the loadout screen: it releases the mouse and blocks gameplay input.
- **Duel.**
  - After a set (`k_match` summary): two player cards side by side, the set winner marked.
  - After the map (`k_map` summary): one table of everyone who dueled, plus the map winner and the awards.
  - No per-set history: the summary does not carry it.
- **CTF.** One block per team with a role column (OFF / DEF / FLX), not sub-groups by role.
- **Highlight jump: in scope.**
  - An award with a moment is clickable when the live buffer holds that moment. The replay plays from the award winner's first person, starting `k_highlight_lead_ns` (3 s) before the moment, slowing into it as the kill-cam does, then returns to the screen.
  - "Only if recording is available": the live rewind buffer (`spectator_rewind_buffer`, default on, kept by listen hosts and joined clients) is the recording. Local play and `--replay` playback have none, so their awards are not clickable.
  - No config default changes: the buffer is already on by default.
- Decided by the planner (stated here so nobody re-asks):
  - Modes other than CTF and duel use the TDM layout.
  - The minimum rounds for a weapon to rank in top/flop accuracy is `k_accuracy_min_rounds` (10, `rules/awards.hpp`), not a second constant.
  - Spectators and `--replay` viewers get the same screen, passive and focusable, without clickable awards.
  - Highlights never start while the match is live, and a match going live ends a running highlight.

## Scope

- In:
  - A. A pure layout leaf `ui/match_summary_layout.{hpp,cpp}`: per mode and summary kind, the blocks, columns, formatted cells, accuracy lines, verdict and award lines of a `MatchSummary`; plus `awardReplayable`.
  - A. The binding `bind_match_summary` (default `N`) in config, the browser schema and the shell bindings.
  - A. A shell module `shell/match_summary.{hpp,cpp}`: open, focus and close state; auto-open on arrival; close when the match goes live; reset on a map change; draw gates. Routing stages and commands for the key and Escape. The focused screen as a modal (mouse, gameplay input).
  - A. An app panel `app/match_summary_screen.{hpp,cpp}` drawing the layout with ImGui in the logical UI viewport, passive or focused, reporting an award click. Wired in `app/main.cpp` for both backends.
  - B. A highlight request (`KillCamRequestKind::k_highlight` with agent and tick) and a `HighlightView` plus `rewind_first_tick` on `SessionView`.
  - B. The pure `recordingTimeOfTick` and `startHighlight` in `app/session_feed.{hpp,cpp}`, and their use in `publishLiveOrSpooled` (`app/session.cpp`).
  - B. The shell turns an award click into the request, leaves a running highlight on Escape, the summary key or a left click, and follows the viewer with the kill-cam camera.
- Out (non-goals and follow-ups):
  - Picture-in-picture (needs per-frame render-to-texture and a second replay world).
  - A grab cam (route fast-forward, then the grab in slow motion).
  - Clickable awards in `--replay` playback or local play.
  - Per-set duel history.
  - Team total rows.
  - Changes to the Tab scoreboard or to what the server records or sends (`MatchSummary`, `k_match_summary` stay as they are).
  - New stats.
  - A highlight from a full replay file.

## Current state

- Data: `unbound/state/match_stats.hpp`.
  - `MatchSummary {kind (k_match | k_map), mode, round_index, tick, winner_agent, winner_team, team_scores[k_max_teams + 1], rows, awards}`.
  - `SummaryRow {agent_id, name, team_id, present, base (PlayerStats: kills, deaths, damage_dealt, damage_taken, top_speed_mm_s, captures, returns, midairs), stats (MatchStatsRow: assists, grabs, capture_assists, carrier_kills, carrier_assists, spotted_carriers, ..., highlights, accuracy map WeaponType -> {fired, hit}), role (PlayerRole k_flex | k_offense | k_defense)}`.
  - `Award {kind (AwardKind, 11 kinds in display order), agent_id, value, moment (StatHighlight {value, tick, other_agent, set})}`.
  - Units: grab speeds mm/s, conversions ns, midair distances mm, damage hitpoints.
  - Award rules and value units: `src/unbound/rules/awards.hpp` `pickAwards`. `k_best_accuracy` is per mille; `k_most_efficient` is damage_dealt / kills; `k_hardest_to_kill` is damage_taken / max(deaths, 1); `k_best_damage_window` is the most damage within `k_damage_window` (3 s, `rules/match_stats.hpp`). A conversion's moment tick is the capture.
  - Rows: at most `k_max_summary_rows` = 64 (`net/messages.hpp`).
- Arrival: `SessionView::match_summary` / `map_summary` (`std::shared_ptr<MatchSummaryTag const>`, `{summary, received_at_ns}`, `shell/session_datums.hpp` ~327; `render/session_types.hpp` ~73).
  - Live sessions keep the latest of each kind and clear them on a map change or reconnect.
  - Replay and spooled views are rebuilt from the recording, so a summary is present there only within the one-shot window (30 s) before the playback position.
  - A duel set end sends a `k_match`. A CTF/TDM match end and a duel map end send a `k_map` (STATUS "Game modes, match flow").
  - Phase: `SessionView::match.phase` (`MatchViewState`, `render/session_types.hpp`). Presets: intermission duel 5 s, TDM 10 s, CTF 15 s; warmup 10 / 10 / 15 s (`unbound/game/game_mode.hpp`). Modes: roam, duel, shootout, arena, tdm, ctf, control, roughball, slice_wars.
- Tab scoreboard: `ui/scoreboard_layout.hpp` (pure) and `render/hud_common.hpp` `drawScoreboard`, shown while `FrameInputs::held_keys[k_key_tab]` (`shell/frame_assembly.cpp` ~485).
- Modal panel pattern (the loadout screen):
  - The shell owns `PanelFlags::loadout_screen_open`. Routing stages `k_loadout_escape` and `k_loadout_screen` emit `CloseLoadoutScreen` / `ToggleLoadoutScreen` (`shell/routing.{hpp,cpp}`, `followPanelCommand`).
  - `shell/shell.cpp` ~375 turns them into app panel commands `OpenLoadoutPanel` / `CloseLoadoutPanel`. `app/main.cpp` ~1380 executes them, draws with `drawModalDim()`, and reports clicks in `PanelActions` the next frame.
  - `shell/mouse_mode.hpp` `wantsRelativeMouse` releases the mouse for a modal (`MouseOwners`). `shell/controls.hpp` (~75) suppresses gameplay input while a panel is open.
  - The binding is `GameConfig::bind_loadout_screen{"L", ""}` (`config/game_config.hpp` ~499), its schema entry in `config/game_config_fields.cpp` ~580, and resolution in `app/binding_resolve.cpp` ~27.
- Live buffer and kill-cam (STATUS "Replay, spectating, kill-cam"):
  - A listen host and a joined client keep the whole map in a `k_low` live buffer when `spectator_rewind_buffer` (default true) is set (`app/main.cpp` ~695). The dedicated server and local play (`runPhysicsThread`) keep none.
  - `publishLiveOrSpooled` (`app/session.cpp` ~357) steps the `LiveSpool` (`SpoolState`, viewer id, cause, `killcam_ends`) with `nextSpoolState`. It starts a kill-cam with `startKillCam(start, head, death, lead, shot)` (`app/session_feed.hpp`) after `killerInBuffer` (`app/session.cpp` ~296), and publishes `KillCamView` (`shell/session_datums.hpp` ~261).
  - `KillCamRequest {request_id, kind k_interact | k_skip}` reaches the host and client threads.
  - The shell's death module keys the K/M death prompt, the spawn release and `landAfterDeath` on `KillCamView` (`shell/death.cpp`). A highlight must therefore not publish as a kill-cam.
  - The camera follows the kill-cam viewer through `CameraRequest{k_enter_killcam, killcam_viewer}` / `k_leave_killcam` (`shell/cameras.hpp` ~70, `shell/shell.cpp` ~555).
  - Recording time is the recorder's tick count × 10 ms (`replay/recorder.cpp`). `ReplayReader::worldAt(t)` gives the recorded world, with its `tick`, at a recording time; `start()` is the first world's time and `liveHead()` the newest.
- Dependency rules allow `ui -> state`, `ui -> game`, `ui -> world`, `ui -> render:speed_unit`, `ui -> render:api`, `shell -> ui`, `shell -> replay`, `app -> *` (`scripts/dependency_rules.txt`). `ui` may not reach `rules`, so the layout never names `k_damage_window`.
- Related issues, none closed: low-26-09-30-36 (kill-cam thread paths untested), low-26-09-30-37 (spooling untested paths).

## Design

### A1. `ui/match_summary_layout.{hpp,cpp}` (new target `//src/unbound/ui:match_summary_layout`)

Deps: `//unbound/state:match_stats`, `//unbound/game:game_mode`, `//unbound/common:weapon`, `//unbound/common:units`, `//src/unbound/render:speed_unit`, and the `world` target that provides `teamDisplayName` / `k_team_names` (`world/team_palette.hpp`). Pure, no ImGui, no new rules edge.

- Layout kind: `k_duel_cards` for `mode == k_duel && kind == k_match`; `k_table` otherwise.
- Columns, in this order (headers in quotes):
  - **CTF**: Role "Role", Kills "Kills", Assists "Assists", Captures "Caps", Capture assists "Cap assists", Grabs "Grabs", Carrier kills "Carrier kills", Carrier assists "Carrier assists", Returns "Returns", Spotted carriers "Spotted".
  - **Duel**: Kills "Kills", Deaths "Deaths", Damage dealt "Damage", Damage taken "Taken", Midairs "Midairs", Damage per kill "Dmg/kill", Taken per death "Taken/death".
  - **Every other mode**: the duel columns with Assists "Assists" after Deaths.
  - No header contains the word "Flag".
- Cells:
  - Integers in decimal.
  - Role: "OFF" / "DEF" / "FLX".
  - Dmg/kill: `damage_dealt / kills` (integer division), "-" when kills is 0.
  - Taken/death: `damage_taken / max(deaths, 1)` (integer division, the `k_hardest_to_kill` rule).
- Blocks (tables):
  - CTF and modes other than duel: one block per distinct `team_id` among the rows, numbered teams ascending, then team 0, then `k_spectator_team` last.
  - Duel map tables: one block (team 0) with every row.
  - Each block has `team_id`, `team_score = team_scores[team_id]` (0 for team 0 and the spectator team), and `winner = winner_team != 0 && team_id == winner_team`.
  - Block names come from the draw side: `teamDisplayName`, "Spectators" for `k_spectator_team`, nothing for team 0.
- Cards (duel set): one block per row with `team_id` 1 then 2 (team 1 left); every other row is left out. A missing duelist's card is absent.
- Row order within a block: present rows first, then:
  - CTF: captures desc, kills desc, damage_dealt desc, name asc.
  - Every other mode: kills desc, deaths asc, damage_dealt desc, name asc.
- Player winner: `winner_agent != 0 && agent_id == winner_agent`.
- Accuracy (every mode except CTF, per player):
  - The qualifying weapons are those with `fired >= k_accuracy_min_rounds`. That constant lives in `rules/awards.hpp`, which `ui` may not include, so move it to `unbound/game/` (new header `unbound/game/accuracy.hpp`). `rules/awards.hpp` then includes it. The value and name are unchanged.
  - Sorted by `hit * 1000 / fired` desc, then `fired` desc, then `WeaponType` value asc.
  - `top` = the first min(3, n); `flop` = the last min(3, n − |top|), listed worst first. With n ≤ 3, `flop` is empty.
  - Each line: `{weapon, per_mille, text}` with text `"<display_name> <p>%"`, where `p = (per_mille + 5) / 10`.
- Verdict:
  - `winner_team != 0` → `"<TEAM NAME> WINS"`;
  - else `winner_agent != 0` → `"<row name> WINS"` (`"?" WINS` when no row has that id);
  - else `"DRAW"`.
- Title:
  - `k_match` in duel: `"SET <round_index + 1>"`.
  - `k_map` in duel: `"MAP OVER"`.
  - Every other summary: `"MATCH OVER"`.
- Award lines, in `summary.awards` order: `{kind, label, agent_id, player (row name, "?" when absent), value text, moment_tick (set iff award.moment.set)}`.
  - Labels: Fastest grab, Slowest grab, Quickest conversion, Longest conversion, Longest midair kill, Longest midair hit, Most midairs, Best burst, Best accuracy, Most efficient, Hardest to kill.
  - Value text:
    - grab speeds: `round(speedInUnit(value, unit))` + " " + `speedUnitCaption(unit)`;
    - conversions: `m:ss.t` (minutes, two-digit seconds, tenths, all truncated);
    - midair distances: `round(value / 1000)` + " m";
    - best burst: value + " dmg";
    - most midairs: value + " midairs";
    - best accuracy: `value / 10` "." `value % 10` "%";
    - most efficient: value + " dmg/kill";
    - hardest to kill: value + " dmg/death".
- `awardReplayable(line, rewind_first_tick, highlights_allowed)` is true iff:
  - `highlights_allowed`, and
  - `line.moment_tick` is set, and
  - `rewind_first_tick` is set, and
  - `*rewind_first_tick <= *line.moment_tick`.

### A2. Binding

- `GameConfig::bind_match_summary{"N", ""}` next to `bind_loadout_screen`.
- Its `game_config_fields.cpp` entry (`ConfigSection::k_input`).
- `ShellBindings::match_summary` resolved in `app/binding_resolve.cpp`.
- Follow every non-test occurrence of `bind_loadout_screen` in `config/`, `app/binding_resolve.*` and the shell bindings struct; nothing else.

### A3. Shell: `shell/match_summary.{hpp,cpp}` (new target in `//src/unbound/shell`)

State and functions are in the API sketch. Behaviour:

- **Observe** (once per frame, before routing):
  1. A different `view.session.map_name` resets the state and stores the name.
  2. When the view is a highlight, a kill-cam or a live-buffer spool (`view.highlight.active || view.killcam.active || (view.replay_playback.active && view.replay_playback.live)`), nothing else happens. `last_phase` is not updated either.
  3. A tag in `view.match_summary` / `view.map_summary` that differs from the stored latest of its kind (`sameSummary`: kind, round_index, tick) replaces it. Then `shown` is the new tag (the map one when both are new this frame) and `open` is true; `focused` is unchanged.
  4. When `last_phase` is set and not `k_live` and `view.match.phase == k_live`, close (open and focused false). `last_phase` becomes `view.match.phase`.
- **Toggle** (the key):
  - Closed: `shown` = the newer of the two latest tags by `summary.tick` (the map one on equal), then open and focused; nothing when neither exists.
  - Open, not focused: focused.
  - Focused: closed.
- **Close** (Escape): closed.
- **Drawn** iff all of these hold:
  - `open`;
  - Tab not held;
  - settings, loadout screen and chat closed;
  - `app_mode == k_playing` (not the map screen);
  - no kill-cam or death zoom on;
  - no highlight active.
- **Routing** (`shell/routing.{hpp,cpp}`), new stages and commands `ToggleMatchSummary`, `CloseMatchSummary`, `LeaveHighlight`:
  - `k_summary_escape`, right after `k_loadout_escape`:
    - while `view.highlight.active`, a non-repeat Escape down, a non-repeat summary-key down or a left button down gives `LeaveHighlight` and ends the event;
    - otherwise, while focused, a non-repeat Escape down that no ImGui popup or text field owns gives `CloseMatchSummary` and ends.
  - `k_summary_key`, right after `k_loadout_screen`: a fresh summary-key down, with settings and loadout screen closed and outside the tutorial, gives `ToggleMatchSummary` and ends; a repeat gives nothing.
- The routing context's `PanelFlags` gains `match_summary_focused` (the shell fills it from its own state) and `followPanelCommand` follows the two summary commands.
- **Modal:** `MouseOwners` gains `match_summary_focused`, part of `modal_open` in `wantsRelativeMouse`. Every place that reads `loadout_screen_open` to suppress gameplay input (`shell/controls.hpp`, `voiceMenuAllowed`) reads `match_summary_focused` too.
- **Frame output** (to the app):
  - the tag to draw (null when not drawn);
  - `focused`;
  - `highlights_allowed = !replay_mode && view.match.phase != k_live`;
  - `view.rewind_first_tick`.

  Name the fields beside the loadout screen's in the shell's frame output.

### A4. App panel: `app/match_summary_screen.{hpp,cpp}`

- `drawMatchSummaryScreen` lays one centred ImGui window out in the logical UI viewport (`render/ui_scale.hpp`; the same logical 1280×720 at 720p and 1080p), at most 1200×640 logical px. The rows area scrolls when it overflows (64 rows).
  - Top: title and verdict, the verdict in the winning team's effect colour (`paletteTeam`), white otherwise.
  - Middle: the cards side by side, or the table with one framed block per team and the team name and score in its header; winners marked with a filled star "*" before the name; absent rows greyed.
  - Accuracy lines under each player as a smaller second line (table) or two lists (card).
  - Bottom: the awards list.
  - Footer hint: passive `"<N>: details"`, focused `"<N> / Esc: close"`, with `<N>` the binding's primary label.
- Passive: no inputs (`ImGuiWindowFlags_NoInputs`), no dim.
- Focused: `drawModalDim()` first. Award lines with `awardReplayable` are buttons; the others are text, with a tooltip on a non-replayable award with a moment: "replay not available".
- A clicked award returns `HighlightPick{agent_id, tick}`. `main.cpp` puts it into the next frame's `PanelActions::highlight_pick`.
- `main.cpp`: build `layoutMatchSummary(tag->summary, speed unit)` and draw after the HUD and before the settings/loadout panels, for both backends.

### B1. Session datums (`shell/session_datums.hpp`, `shell/killcam.hpp`)

- `KillCamRequestKind::k_highlight` with `KillCamRequest::highlight_agent` (`std::uint64_t`, 0) and `highlight_tick` (`TickPoint`).
- `struct HighlightView { bool active; std::uint64_t viewer_id; std::uint32_t ends; }` and `SessionView::highlight`.
- `SessionView::rewind_first_tick` (`std::optional<TickPoint>`, nullopt without a live buffer).
- `inline constexpr NanosecondI64 k_highlight_lead_ns = 3'000'000'000 * ns;` in `shell/killcam.hpp` next to the kill-cam constants. Source: this plan's evaluation (a highlight starts 3 s before its moment); an engineering choice.

### B2. Pure spool helpers (`app/session_feed.{hpp,cpp}`)

`recordingTimeOfTick` and `startHighlight` per the API sketch. `startHighlight` reuses `startKillCam` with death = shot = the moment, so the existing slow-motion curve and the `k_killcam_tail_ns` end apply unchanged.

### B3. `publishLiveOrSpooled` (`app/session.cpp`)

- `LiveSpool` gains `bool highlight`, `std::uint32_t highlight_ends`, and a cache `std::optional<std::pair<NanosecondI64, TickPoint>> first_tick` (reader start → its world's tick).
- Each iteration with a reader: when `reader->start()` differs from the cached start (or nothing is cached), cache `{start, reader->worldAt(start).tick}`. Publish `rewind_first_tick` = the cached tick on the live view (new `SessionViewBuilder::setRewindFirstTick`); nullopt without a reader. The spooled view keeps the live value, like session info.
- A new `k_highlight` request (same dedup as the other kinds) when:
  - there is a reader;
  - no death kill-cam runs (`!spool->state.killcam || spool->highlight`);
  - the live view's `match.phase != k_live`.

  It calls `startHighlight(*reader, head, agent, tick)`. A value replaces `spool->state`, sets `spool->viewer_id = agent` and `spool->highlight = true`; nullopt drops the request. `k_skip` and `k_interact` act on a highlight exactly as on a kill-cam (`leaveKillCam` / `interactKillCam`).
- Starting a death kill-cam (the pending kill-cam path) sets `spool->highlight = false`.
- While `spool->highlight` and the live view's `match.phase == k_live`: `leaveKillCam`.
- After `nextSpoolState`: `killcam_ended` with `spool->highlight` counts `highlight_ends`, not `killcam_ends`. Whenever `spool->state.killcam` is empty, `spool->highlight` becomes false.
- Publish: with `spool->highlight`, `KillCamView` stays inactive (its `ends` as before) and `HighlightView{true, viewer_id, highlight_ends}`. Otherwise `HighlightView{false, 0, highlight_ends}` and `KillCamView` as today.

### B4. Shell highlight wiring

- `PanelActions::highlight_pick` (`std::optional<HighlightPick>`) → `issue(KillCamRequest{0, k_highlight, agent, tick})`.
- `LeaveHighlight` → `issue(KillCamRequest{0, k_skip})`.
- `highlightCameraRequest` (API sketch) feeds the cameras when the death module's `killcamCameraRequest` is `k_none`.
- The summary stays open and focused under a highlight, so it is back when the highlight ends.
- The way back is shown during the highlight:
  - The shell's frame output gains `highlight_hint` (= `view.highlight.active`).
  - With it set, `main.cpp` calls `drawHighlightHint` (API sketch) every frame, after the HUD, for both backends, with the summary binding's primary label.
  - The line reads `"Esc / <N> / click: back to summary"`. It is bottom-centred in the logical UI viewport, its baseline 48 logical px above the bottom edge, white on a dark backdrop at alpha 160/255, and input-transparent.
  - 48 px and alpha 160 are engineering choices: clear of the bottom HUD row and readable over a bright sky.

### Numbers and threads

- Numbers:
  - `k_highlight_lead_ns` 3 s (above).
  - `k_accuracy_min_rounds` 10 (moved, unchanged).
  - Panel max 1200×640 logical px: an engineering choice inside the 1280×720 logical viewport.
  - Rounding rules as stated.
- Threads: the shell and app run on the render thread. The highlight start runs on the host or client session thread inside `publishLiveOrSpooled`. `worldAt` decodes are bounded by `recordingTimeOfTick`'s O(log n) probes, once per request, plus one decode per buffer restart for the first-tick cache.
- Unchanged: no sim, wire, snapshot, kernel-hash or replay-format change. `KillCamRequest` is in-process only.

### Public API sketch

`src/unbound/ui/match_summary_layout.hpp` (namespace `unbound::ui`):

```cpp
/// \brief Whether a summary draws as two duel cards or as a table.
enum class SummaryLayoutKind : std::uint8_t { k_duel_cards, k_table };

/// \brief One stat column of a summary table, in display order per mode (summaryColumns).
enum class SummaryColumnId : std::uint8_t {
    k_role, k_kills, k_deaths, k_assists, k_damage_dealt, k_damage_taken, k_midairs,
    k_damage_per_kill, k_taken_per_death, k_captures, k_capture_assists, k_grabs,
    k_carrier_kills, k_carrier_assists, k_returns, k_spotted,
};

/// \brief One ranked weapon of a player's accuracy: the weapon, hit * 1000 / fired, and the
///   drawn text "<display_name> <(per_mille + 5) / 10>%".
struct AccuracyLine { weapon::WeaponType weapon; std::int64_t per_mille = 0; std::string text; };

/// \brief One player of a block: who, whether present and the summary's winner, one formatted
///   cell per column of the layout, and the accuracy lines (empty for CTF).
struct SummaryPlayer {
    std::uint64_t agent_id = 0;
    std::string name;
    std::uint8_t team_id = 0;
    bool present = true;
    bool winner = false;
    std::vector<std::string> cells;
    std::vector<AccuracyLine> top;
    std::vector<AccuracyLine> flop;
};

/// \brief A team block (table) or one card (duel set).
struct SummaryBlock {
    std::uint8_t team_id = 0;
    std::int64_t team_score = 0;
    bool winner = false;
    std::vector<SummaryPlayer> players;
};

/// \brief One award as drawn; `moment_tick` is set iff the award has a moment.
struct SummaryAwardLine {
    AwardKind kind = AwardKind::k_most_midairs;
    std::string label;
    std::uint64_t agent_id = 0;
    std::string player;
    std::string value;
    std::optional<TickPoint> moment_tick;
};

/// \brief Everything the summary screen draws.
struct MatchSummaryLayout {
    SummaryLayoutKind kind = SummaryLayoutKind::k_table;
    std::string title;
    std::string verdict;
    std::vector<SummaryColumnId> columns;
    std::vector<std::string> headers;  ///< one per column
    std::vector<SummaryBlock> blocks;
    std::vector<SummaryAwardLine> awards;
};

/// \brief The columns of `mode`'s summary, in display order.
/// \detail ModeKind::k_ctf: role, kills, assists, captures, capture assists, grabs, carrier kills,
///   carrier assists, returns, spotted. k_duel: kills, deaths, damage dealt, damage taken,
///   midairs, damage per kill, taken per death. Every other mode: the duel list with assists
///   after deaths. Pure.
[[nodiscard]] std::vector<SummaryColumnId> summaryColumns(ModeKind mode);

/// \brief The header of `column`: "Role", "Kills", "Deaths", "Assists", "Damage", "Taken",
///   "Midairs", "Dmg/kill", "Taken/death", "Caps", "Cap assists", "Grabs", "Carrier kills",
///   "Carrier assists", "Returns", "Spotted". Pure.
[[nodiscard]] std::string_view summaryHeader(SummaryColumnId column);

/// \brief The cell of `column` for `row`: integers in decimal; role "OFF" / "DEF" / "FLX";
///   damage per kill = damage_dealt / kills (integer division), "-" when kills == 0; taken per
///   death = damage_taken / max(deaths, 1) (integer division). Pure.
[[nodiscard]] std::string summaryCell(SummaryColumnId column, SummaryRow const& row);

/// \brief `row`'s ranked weapons: those with fired >= k_accuracy_min_rounds, by hit * 1000 /
///   fired desc, then fired desc, then WeaponType value asc; `first` = the first min(3, n),
///   `second` = the last min(3, n - |first|) worst first (empty when n <= 3). Pure.
[[nodiscard]] std::pair<std::vector<AccuracyLine>, std::vector<AccuracyLine>> accuracyRanking(
    MatchStatsRow const& row);

/// \brief The label of `kind`: "Fastest grab", "Slowest grab", "Quickest conversion",
///   "Longest conversion", "Longest midair kill", "Longest midair hit", "Most midairs",
///   "Best burst", "Best accuracy", "Most efficient", "Hardest to kill". Pure.
[[nodiscard]] std::string_view awardLabel(AwardKind kind);

/// \brief `award.value` as drawn, units per AwardKind (rules/awards.hpp pickAwards): grab speeds
///   round(speedInUnit(value, unit)) + " " + speedUnitCaption(unit); conversions "m:ss.t"
///   (truncated: 61'250'000'000 ns -> "1:01.2"); midair distances round(value / 1000) + " m";
///   best burst value + " dmg"; most midairs value + " midairs"; best accuracy
///   "<value / 10>.<value % 10>%"; most efficient value + " dmg/kill"; hardest to kill
///   value + " dmg/death". Pure.
/// \pre `award.value >= 0`.
[[nodiscard]] std::string awardValueText(Award const& award, SpeedUnit unit);

/// \brief The whole layout of `summary` (Design A1: kind, title, verdict, columns, headers,
///   blocks with their order and winners, accuracy lines except for CTF, award lines in
///   `summary.awards` order with player "?" for an id no row has).
/// \pre `summary.rows.size() <= k_max_summary_rows` (64).
/// \detail Duel k_match: one card per row with team_id 1 then 2, every other row left out.
///   Duel k_map: one block (team 0) of every row. Every other mode: one block per distinct row
///   team_id, numbered teams ascending, then 0, then k_spectator_team; team_score =
///   team_scores[team_id] for a numbered team, else 0. Rows inside a block: present first, then
///   CTF captures desc, kills desc, damage_dealt desc, name asc; other modes kills desc, deaths
///   asc, damage_dealt desc, name asc. Verdict: winner_team != 0 -> "<teamDisplayName> WINS";
///   else winner_agent != 0 -> "<its row name, or ?> WINS"; else "DRAW". Title: duel k_match
///   "SET <round_index + 1>", duel k_map "MAP OVER", otherwise "MATCH OVER". Pure.
[[nodiscard]] MatchSummaryLayout layoutMatchSummary(MatchSummary const& summary, SpeedUnit unit);

/// \brief Whether an award line is a clickable highlight: `highlights_allowed`, a moment, a live
///   buffer (`rewind_first_tick` set), and the moment at or after the buffer's first tick. Pure.
[[nodiscard]] bool awardReplayable(SummaryAwardLine const& line,
                                   std::optional<TickPoint> rewind_first_tick,
                                   bool highlights_allowed);
```

`unbound/game/accuracy.hpp`:

```cpp
/// \brief The fewest rounds of a weapon that rank it for accuracy: the best-accuracy award
///   (rules/awards.hpp) and the summary's top/flop lists (ui/match_summary_layout.hpp).
inline constexpr std::int64_t k_accuracy_min_rounds = 10;
```

`src/unbound/shell/match_summary.hpp` (namespace `unbound::shell`):

```cpp
/// \brief The summary screen across frames.
struct MatchSummaryScreenState {
    std::shared_ptr<MatchSummaryTag const> latest_match;  ///< newest k_match seen
    std::shared_ptr<MatchSummaryTag const> latest_map;    ///< newest k_map seen
    std::shared_ptr<MatchSummaryTag const> shown;         ///< what the screen shows
    bool open = false;
    bool focused = false;  ///< implies open
    std::optional<MatchPhase> last_phase;
    std::string map_name;
    bool highlight_shown = false;  ///< the cameras follow a highlight viewer
};

/// \brief Whether two tags carry the same summary: equal kind, round_index and tick. Null equals
///   only null. Pure.
[[nodiscard]] bool sameSummary(MatchSummaryTag const* a, MatchSummaryTag const* b);

/// \brief Folds this frame's view into `state` (Design A3 "Observe", steps 1-4 in order).
/// \detail Step 2's skip: `view.highlight.active`, `view.killcam.active`, or
///   `view.replay_playback.active && view.replay_playback.live`. A `--replay` view (playback
///   active, not live) is observed. Step 3 keeps `focused` as it was.
void observeMatchSummaries(MatchSummaryScreenState& state, SessionView const& view);

/// \brief The summary key: closed -> open and focused on the newer of latest_match / latest_map
///   by summary.tick (latest_map on equal ticks), no change when both are null; open and not
///   focused -> focused; focused -> closed (open and focused false). `shown` changes only on the
///   closed -> open step.
void toggleMatchSummary(MatchSummaryScreenState& state);

/// \brief Closes the screen: open and focused false; everything else kept.
void closeMatchSummary(MatchSummaryScreenState& state);

/// \brief The frame facts the draw gate reads.
struct SummaryDrawGates {
    bool tab_held = false;
    bool settings_open = false;
    bool loadout_screen_open = false;
    bool chat_open = false;
    AppMode app_mode = AppMode::k_playing;
    bool after_death_view = false;  ///< a kill-cam or the death zoom is on
    bool highlight_active = false;  ///< SessionView::highlight.active
};

/// \brief Whether the screen draws this frame: `state.open`, `state.shown` non-null, and none of
///   tab_held, settings_open, loadout_screen_open, chat_open, after_death_view, highlight_active,
///   with app_mode == k_playing. Pure.
[[nodiscard]] bool matchSummaryDrawn(MatchSummaryScreenState const& state,
                                     SummaryDrawGates const& gates);

/// \brief The camera request of a highlight: `view.highlight.active` and not
///   `state.highlight_shown` -> k_enter_killcam with `killcam_viewer = view.highlight.viewer_id`,
///   and highlight_shown becomes true; not active and highlight_shown -> k_leave_killcam, and
///   highlight_shown becomes false; otherwise k_none.
[[nodiscard]] CameraRequest highlightCameraRequest(MatchSummaryScreenState& state,
                                                   SessionView const& view);
```

`src/unbound/shell/session_datums.hpp` and `shell/killcam.hpp`:

```cpp
enum class KillCamRequestKind : std::uint8_t {
    k_interact,   ///< a camera key, the look button or a HUD click: keep the kill-cam up
    k_skip,       ///< any other key or button: leave the kill-cam (or highlight) for live
    k_highlight,  ///< replay `highlight_tick` from `highlight_agent`'s first person
};

/// \brief One kill-cam or highlight input from the render thread; a host or client thread acts
///   once per new request_id (0 = none).
/// \detail k_interact and k_skip act on a running kill-cam or highlight and are ignored when none
///   runs. k_highlight starts a highlight (app::startHighlight) unless a death kill-cam runs, the
///   live match phase is k_live, the thread has no live buffer, or startHighlight gives nullopt;
///   then it is dropped. `highlight_agent` and `highlight_tick` are read only for k_highlight.
struct KillCamRequest {
    std::uint64_t request_id = 0;
    KillCamRequestKind kind = KillCamRequestKind::k_interact;
    std::uint64_t highlight_agent = 0;
    TickPoint highlight_tick = tickFromNanos(0);
};

/// \brief The highlight a host or client thread is showing from its live buffer; inactive
///   otherwise. A highlight never shows as a KillCamView.
/// \detail `viewer_id` is whose first person the shell follows. `ends` counts, for the whole
///   session, the highlights that ended on their own; it is published whether or not one is active.
struct HighlightView {
    bool active = false;
    std::uint64_t viewer_id = 0;
    std::uint32_t ends = 0;
};

// SessionView gains:
    /// The running highlight (KillCamRequestKind::k_highlight); inactive otherwise.
    HighlightView highlight;
    /// The world tick of the live buffer's first recorded world; nullopt when the session keeps no
    /// live buffer (local play, `spectator_rewind_buffer` off, `--replay`, before the first world).
    std::optional<TickPoint> rewind_first_tick;

/// \brief How far before its moment a highlight starts replaying.
inline constexpr NanosecondI64 k_highlight_lead_ns = 3'000'000'000 * ns;
```

`src/unbound/app/session_feed.hpp`:

```cpp
/// \brief The earliest recording time in [start, end], on the k_physics_tick_ns grid from
///   `start`, at which `tick_at` reaches `tick` (tick_at(t) >= tick); `end` when it never does.
/// \pre start <= end; `tick_at` is non-decreasing on [start, end].
/// \detail `start` when tick_at(start) >= tick. Found by bisection: at most
///   ceil(log2((end - start) / k_physics_tick_ns + 1)) + 1 calls of `tick_at`. Pure apart from
///   `tick_at`.
[[nodiscard]] NanosecondI64 recordingTimeOfTick(
    NanosecondI64 start, NanosecondI64 end, TickPoint tick,
    std::function<TickPoint(NanosecondI64)> const& tick_at);

/// \brief The highlight of `agent` at world tick `tick` over the live buffer [reader.start(),
///   head], or nullopt when it cannot play.
/// \pre reader.start() <= head when `reader.hasWorld()`.
/// \detail nullopt when !reader.hasWorld(), tick < reader.worldAt(reader.start()).tick, or
///   tick > reader.worldAt(head).tick. Otherwise, with m = recordingTimeOfTick(reader.start(),
///   head, tick, t -> reader.worldAt(t).tick): nullopt when `agent` has a body neither in
///   reader.worldAt(max(reader.start(), m - k_highlight_lead_ns)) nor in reader.worldAt(m) (a
///   world that fails to decode counts as without it); else startKillCam(reader.start(), head, m,
///   k_highlight_lead_ns, m).
[[nodiscard]] std::optional<SpoolState> startHighlight(replay::ReplayReader& reader,
                                                       NanosecondI64 head, std::uint64_t agent,
                                                       TickPoint tick);
```

`src/unbound/app/match_summary_screen.hpp` (ImGui; not unit-tested beyond a smoke that it draws):

```cpp
/// \brief An award the player clicked: replay `tick` from `agent_id`'s first person.
struct HighlightPick { std::uint64_t agent_id = 0; TickPoint tick = tickFromNanos(0); };

/// \brief Draws `layout` as Design A4 says, in the logical UI viewport `window_width` x
///   `window_height`: passive (input-transparent, no dim) or `focused` (modal dim, replayable
///   awards as buttons). Returns the clicked award's pick (focused only), else nullopt.
/// \pre An ImGui frame is open.
std::optional<HighlightPick> drawMatchSummaryScreen(ui::MatchSummaryLayout const& layout,
                                                    bool focused,
                                                    std::optional<TickPoint> rewind_first_tick,
                                                    bool highlights_allowed,
                                                    std::string_view key_label,
                                                    ColorPalette const& palette, int window_width,
                                                    int window_height);

/// \brief The line that says how to leave a running highlight: `highlightHintText(key_label)`,
///   bottom-centred in the logical UI viewport `window_width` x `window_height` with its baseline
///   48 logical px above the bottom edge, white on a dark backdrop (alpha 160/255),
///   input-transparent.
/// \pre An ImGui frame is open.
void drawHighlightHint(std::string_view key_label, int window_width, int window_height);

/// \brief "Esc / <key_label> / click: back to summary"; `key_label` "unbound" when empty. Pure.
[[nodiscard]] std::string highlightHintText(std::string_view key_label);
```

## Acceptance criteria

1. For each of CTF, duel and every other mode, `summaryColumns` gives the Design A1 list, and no header contains "Flag".
2. `layoutMatchSummary` follows the API Doxygen for every combination of mode (CTF, duel, TDM, one teamless mode) and kind (`k_match`, `k_map`).
3. A duel `k_match` gives exactly the team-1 and team-2 rows as cards (fewer when one is missing). A duel `k_map` gives one block of every row.
4. `accuracyRanking` excludes weapons under `k_accuracy_min_rounds`, never lists a weapon in both lists, and returns at most 3 per list. `k_accuracy_min_rounds` exists once (in `unbound/game/accuracy.hpp`), and `rules/awards.hpp` uses it.
5. `awardValueText` and `awardLabel` match the Doxygen for all 11 kinds and all three speed units.
6. A new summary opens the screen passively. Both kinds arriving in one frame show the map one. Closing and re-observing the same summary does not reopen it. The next match going live closes it. A map change resets it.
7. The summary key cycles closed → focused → closed and passive → focused. Escape closes a focused screen. Neither works with the settings menu or loadout screen open, or in the tutorial.
8. While focused, the mouse is released (`wantsRelativeMouse` false) and gameplay input is suppressed as with the loadout screen. While passive, nothing about input changes.
9. While Tab is held, the summary is not drawn and the scoreboard is.
10. The screen fits the logical viewport at 1280×720 and 1920×1080 for 2 to 64 rows, scrolling the rows area beyond its height. Confirmed by screenshots (Playtest).
11. An award is clickable exactly when `awardReplayable` holds. Local play and `--replay` never offer one; the live phase never offers one.
12. A click on a replayable award shows that player's first person from 3 s before the moment, slows into the moment and ends on its own about `k_killcam_tail_ns` after it, then the focused screen is back. Escape, the summary key or a left click leaves earlier. The match going live ends it.
13. While a highlight runs, and only then, the hint line `highlightHintText(<summary key label>)` is drawn bottom-centre at 1280×720 and 1920×1080, and it names the bound key (after a rebind too).
14. A highlight never raises `KillCamView::active` or `KillCamView::ends`, so the death prompt, spawn release and after-death landing never react to it. A death kill-cam replaces a running highlight.
15. No change under `src/unbound/physics/`, `src/unbound/sync/`, `src/unbound/net/` or `src/unbound/server/`. `scripts/dependency-graph.sh --check` and `python3 scripts/unused_deps.py --check` pass.

## Test contract

`ui/match_summary_layout_test.cc` (summaries built in the test):

- **`summaryColumns`:** CTF, duel, TDM and one other mode (e.g. arena) give their lists. Check relations: the duel list is a subsequence of the TDM list, and TDM adds exactly assists. No header contains "Flag".
- **`summaryCell`:**
  - each column against its source field;
  - damage per kill with kills 0 ("-"), 1 and many;
  - taken per death with deaths 0 (equals damage_taken) and > 0;
  - each role value.
- **`accuracyRanking`:**
  - n = 0, 1, 3, 4, 6 and 7 qualifying weapons (assert sizes and disjointness);
  - a weapon at exactly `k_accuracy_min_rounds` included, one below excluded;
  - an accuracy tie broken by fired, then by weapon value;
  - the text built from `display_name` and the rounding rule (per mille 545 → "55%", 544 → "54%").
- **`layoutMatchSummary`:**
  - Block order: numbered teams ascending, team 0, then spectators.
  - Row order: present before absent; then each tiebreak in turn, with rows that differ only in that key.
  - team_score taken from team_scores; winner flags for a team win, a teamless (`winner_agent`) win and a draw.
  - Verdict strings; titles for duel set, duel map and CTF.
  - Duel cards: both duelists plus two spectator rows → two cards; only team 2 present → one card.
  - CTF has no accuracy lines; TDM has them.
  - Award order kept; "?" for an unknown agent; `moment_tick` set iff `moment.set`.
- **`awardLabel`:** 11 distinct non-empty labels.
- **`awardValueText`:** per kind. Grab speed in each unit equals `round(speedInUnit(...))` with the caption. Conversion 61'250'000'000 ns → "1:01.2", 9'999'999'999 → "0:09.9". Midair 12'499 mm → "12 m", 12'500 → "13 m". Accuracy 543 → "54.3%", 1000 → "100.0%".
- **`awardReplayable`:**
  - no moment → false;
  - no buffer → false;
  - moment before the buffer's first tick → false;
  - moment equal to it → true;
  - `highlights_allowed` false → false.
- Do not assert pixel sizes, colours or ImGui calls.

`shell/match_summary_test.cc`:

- **`observeMatchSummaries`:**
  - arrival opens passive;
  - both kinds new in one frame → the map one is shown;
  - the same summary again after a close → stays closed;
  - a newer one while focused → shown changes, focus kept;
  - phase warmup → live closes, intermission → warmup does not, live → live does not;
  - a map-name change resets everything;
  - frames with a highlight, a kill-cam or a live spool change nothing (including `last_phase`), so a recorded live phase seen during a highlight does not close the screen;
  - a `--replay` view (playback active, not live) is observed.
- **`toggleMatchSummary`:**
  - every transition;
  - closed with neither tag → stays closed;
  - newer-by-tick selection, with the map tag on equal ticks.
- **`closeMatchSummary`:** closes, keeps everything else.
- **`matchSummaryDrawn`:** each gate alone blocks it; all clear draws.
- **`highlightCameraRequest`:** enter once with the viewer, k_none while it runs, leave once, k_none after.
- **Routing** (`shell/routing_test.cc` or the module's test), through the public routing function:
  - the summary key toggles, a repeat does nothing, and it is ignored with the settings or loadout screen open or in the tutorial;
  - Escape closes only when focused;
  - with `view.highlight.active`, Escape, the key and a left press give `LeaveHighlight`.
- **`wantsRelativeMouse`:** false with `match_summary_focused`, otherwise unchanged.

`app/session_feed_test.cc`:

- **`recordingTimeOfTick`**, with a synthetic `tick_at`:
  - tick at or before the first → `start`;
  - beyond the last → `end`;
  - an exact middle hit;
  - a plateau (equal ticks over several times) → the earliest time reaching it;
  - the result is on the grid;
  - the probe count is within the stated bound (count calls).
- **`startHighlight`**, over a reader built as in `live_spooling_smoke_test` / `killcam_smoke_test`:
  - empty reader → nullopt;
  - tick before the first world → nullopt;
  - tick after head → nullopt;
  - agent absent at both probe times → nullopt;
  - a valid tick → a state equal to `startKillCam(start, head, m, k_highlight_lead_ns, m)` with `m` = `recordingTimeOfTick`'s result.

Smoke, `app/highlight_smoke_test.cc` (scaffold of `killcam_smoke_test.cc`'s `KillCamMatch`: a `GameHost`, a client-role `RecordingSession` with a live buffer, spool stepped by hand):

- Play 6 s; note a world tick T at which the host ego has a body (4 s in).
- `startHighlight(reader, head, k_ego_agent_id, T)`:
  - the first published position is the moment's recording time minus `k_highlight_lead_ns`;
  - the host ego is in the published world;
  - stepping `nextSpoolState` without commands ends it on its own (`killcam_ended`) no later than the moment plus `k_killcam_tail_ns` plus one tick;
  - positions never decrease.
- A second start, then `leaveKillCam` → live at once.

`app/match_summary_screen_test.cc` (only the pure part):

- `highlightHintText("N")` is "Esc / N / click: back to summary".
- A rebound label appears verbatim; an empty label gives "unbound".
- `highlight_hint` in the shell's frame output equals `view.highlight.active`; check it alongside the shell tests.

Must not be tested:

- The panel's pixel geometry or colours.
- The intermission or warmup preset values.
- The exact `k_highlight_lead_ns` beyond its use through the constant.
- The kill-cam slow-motion curve values (already covered).
- `publishLiveOrSpooled` internals beyond the published `HighlightView`, `KillCamView` and `rewind_first_tick` contracts (it is file-local; cover them through the smoke where reachable and leave the rest to review).

## Playtest steps

Area `P-HUD` for the screen, `P-REP` for highlights; the orchestrator numbers them.

Settings: `./play --host` with a second machine joining (`./play --connect <host IP>`), bots on, 3D, `spectator_rewind_buffer` on (default). Run each step at 1280×720 and at 1920×1080 windowed, and take a screenshot (`bind_screenshot`) of each layout at both sizes.

1. **TDM.** Server `game_mode tdm`, `score_limit 3` (three team lives).
   - When a team runs out, the screen opens by itself on both machines, without stealing the mouse:
     - "MATCH OVER", the winning team in its colour;
     - one block per team with name and score;
     - columns Kills to Taken/death;
     - top and flop accuracy under players who fired at least 10 rounds of a weapon;
     - awards at the bottom.
   - Moving and looking still work while it is passive.
   - Tab shows the live board while held.
   - N: the cursor appears and the screen dims behind.
   - The screen closes when the next match goes live.
   - Wrong: no screen, the screen grabs the mouse while passive, or it stays during live play.
   - Over: it reopens by itself after you close it in the same intermission.
2. **Highlight.** On the focused TDM screen (N), click "Longest midair kill" (or any award with a moment).
   - The view switches to that player's first person 3 s before, slows into the moment, ends shortly after, and the screen is back.
   - Throughout, a line at the bottom centre reads "Esc / N / click: back to summary", readable over sky and terrain at both sizes, and it disappears with the highlight.
   - Repeat and press Escape during it: it leaves at once. Repeat with N, then with a left click: both leave at once. N afterwards closes the summary.
   - Rebind `bind_match_summary` to another key: the line names the new key.
   - Wrong: the view starts at the wrong moment or player, the death prompt (K/M) appears, or the game thinks you died.
   - Count and ratio awards (most midairs, most efficient) are not clickable.
3. **CTF.** `game_mode ctf`, `score_limit 1`.
   - Role column with OFF / DEF / FLX.
   - Columns Kills to Spotted, no "Flag" anywhere, no accuracy lines.
   - CTF awards (grab speeds in your speed unit, conversions as m:ss.t).
   - Click "Fastest grab": the grabber's view of the grab.
4. **Duel.** `game_mode duel`, `score_limit 1`, `match_limit 2`.
   - After each set: two cards "SET n", the winner starred.
   - After the second set: "MAP OVER", one table, awards.
5. **No recording.** Local play (`./play`, bots, tdm `score_limit 3`): the screen shows; awards are never clickable (tooltip "replay not available"). Same with `spectator_rewind_buffer` off on the joiner.
6. **Replay.** Record the TDM match with `/record start` on the host and play it back with `./play --replay replays/<file>`. Near the match end the summary appears passively; N focuses it; awards are not clickable.
7. **Spectator.** A third machine joins and stays spectating (F8). The same screen opens at the match end, and highlights work from its own buffer.

## Sequencing

Phase A (screen; awards drawn but never clickable until Phase B):

1. `unbound/game/accuracy.hpp` with `k_accuracy_min_rounds` moved from `rules/awards.hpp` (which includes it), plus BUILD deps. Build green.
2. `ui/match_summary_layout.{hpp,cpp}` with its BUILD target and deps. Builds alone. The tester's layout tests follow.
3. Binding `bind_match_summary` (config field, schema entry, `ShellBindings`, resolve). Builds alone.
4. `shell/match_summary.{hpp,cpp}`:
   - `MatchSummaryScreenState` in `ShellState`, observe called each frame;
   - routing stages and commands (Toggle, Close; LeaveHighlight declared, routed only when `view.highlight.active`, which is never true yet);
   - `PanelFlags::match_summary_focused`, `MouseOwners`, controls and voice-menu suppression;
   - the frame output fields.

   Build and tests green. Tester: shell and routing tests.
5. `app/match_summary_screen.{hpp,cpp}` and the `main.cpp` wiring (`highlights_allowed` passed as computed; `rewind_first_tick` is always nullopt until B2, so nothing is clickable). Build green.

Phase B (highlights):

6. Datums: `KillCamRequestKind::k_highlight` and its fields, `HighlightView`, `SessionView::highlight` and `rewind_first_tick`, `k_highlight_lead_ns`. Build green.
7. `recordingTimeOfTick` and `startHighlight` in `app/session_feed.{hpp,cpp}`. Tester: session-feed tests and the highlight smoke.
8. `app/session.cpp`: `LiveSpool` fields, the first-tick cache and `setRewindFirstTick`, the `k_highlight` handling, phase cut, end counting and publishing (Design B3). Build and tests green.
9. Shell wiring: `PanelActions::highlight_pick` → request, `LeaveHighlight` → `k_skip`, `highlightCameraRequest` merged after the death module's, and the `highlight_hint` frame output. `main.cpp` stores the panel's pick into the next `PanelActions` and draws `drawHighlightHint` while `highlight_hint` is set. Build and tests green.

Each step builds and leaves a green tree. Phase A can merge alone if Phase B needs another round.

Parallel: disjoint from the open drafts. It overlaps `app/session.cpp` and `shell/routing.*` with anything touching the kill-cam or routing, so do not run it next to such a plan.

Docs for the orchestrator on landing:

- KEYS.md: `bind_match_summary`, default N, with the passive/focused/close cycle and the highlight leave keys.
- STATUS:
  - "Game modes, match flow": the summary screen.
  - "Replay, spectating, kill-cam": highlights from the live buffer.
  - "HUD": a line for the screen.
- PLAYTEST: the steps above.
- MAP: `ui:match_summary_layout`, `shell:match_summary`, `app:match_summary_screen`, `unbound/game/accuracy.hpp`.

## Out of scope / follow-ups (for the orchestrator to file as issues)

- Picture-in-picture highlight player (render-to-texture, second replay world thread).
- Grab cam: route fast-forward, then the grab in slow motion.
- Highlights from a full replay file (local play, `--replay` playback).
- Per-set duel history on the map summary (needs a summary field).
- Team total rows on the summary tables.

## Open questions

(none)

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (`k_highlight_lead_ns` from the evaluation, `k_accuracy_min_rounds` moved unchanged, the panel size and rounding as stated engineering choices, presets quoted).
- [x] No new dependency edge violates MAP.md: `ui` reaches state, game, world, common and render:speed_unit only (allowed); shell -> ui and app -> * exist; the moved constant puts `rules -> game`, which exists.
- [x] Simulation invariants in GUIDELINES.md hold (no sim change; highlights read the recording only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
