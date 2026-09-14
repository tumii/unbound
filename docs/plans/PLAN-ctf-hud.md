# PLAN-ctf-hud: the ctf HUD — score bar, navigation bar, flag announcements, flag highlight, team borders, capture/return columns, keycap re-sort

Status: ready
Backlog source: docs/backlog/ctf-stuff.md (lines 5–27; lines 1–4 are PLAN-flag-physics)
Concept sources: csvs/unbound - hud.csv rows "modability" ("almost all elements can be activated/deactivated, positioned, scaled,... from menus"), "minimap" ("only known objects are shown"), "etc." ("usual things like health/energy/...-bars are to be distributed by the user"); csvs/unbound - gametypes.csv row "capture the flag (ctf)" ("the bread-and-butter mode"); TARGET.md item 3 (scoreboard) and item 4 (parameterizable HUD)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

A ctf round is unreadable today: the score line is a small ImGui text, nobody is told when a flag is taken, there is no way to find the flags without the minimap, and the scoreboard has no ctf columns. This plan gives the player the four things a Tribes-lineage ctf HUD must have — a thick central score with match time and carrier/return status, a bottom compass strip with flag bearings, centre-screen flag announcements, and a world-anchored CAPTURE/RETURN marker — all as `hud` layout elements the player can move (TARGET item 4), plus team-coloured borders so the own team is always visible, captures/returns on the scoreboard (TARGET item 3, ISSUES "Per-mode scoreboard columns") and the keycap cluster re-sorted.

Draft lines this plan delivers are quoted at each Design subsection.

## Scope

- In:
  1. Score bar as a new `score` HUD element (thick central score, match time / "warmup", carrier name + "has the <colour> flag", dropped-flag return timer). The old `drawMatchHud` score/phase line goes.
  2. Navigation bar as a new `compass` HUD element (cardinal + intercardinal + two minor ticks between, own/enemy flag ticks, side arrows for flags out of view, FOV-wide, turns with the ego).
  3. Flag announcements as a new `announce` HUD element ("your/enemy flag was taken/returned/captured by <name>", top quarter by default, fade after 2 s). Wire: three new `MatchEventKind`s ride the existing reliable `k_match_event`.
  4. World-anchored highlight (3D backend): box corners + "CAPTURE"/"RETURN" above an off-stand flag; while the ego carries a flag, its own home stand gets corners + "CAPTURE" (developer decision 2026-09-14).
  5. `team_border=1` token on `panel`/`minimap`/`score`/`compass`: the border takes the local team's hue. Default layout sets it on status_box, weapons_box, minimap, score, compass.
  6. Scoreboard columns "captures" and "returns": `PlayerStats`, `ScoreEntryData` (`k_stats` wire), `ScoreRow`, `k_scoreboard_columns`, `drawScoreboard`.
  7. Keycap cluster (`keymap` element, set `free`) re-sorted into the draft's 5-column grid with visual group gaps; `set=slice` unchanged.
- Out (non-goals and follow-ups):
  - "detected enemies" on the compass (draft: "not for now").
  - Any physics/pose change (PLAN-flag-physics). This plan does not edit `physics/`.
  - Announcements for drops/throws, kills, or anything but the three flag events.
  - Highlight in the 2D backend (its slice view has no perspective anchor; draws nothing).
  - Per-mode scoreboard column *sets* and a weighted total score (ISSUES "Per-mode scoreboard columns"): the two columns are added unconditionally; the mode-dependent set stays open.
  - Browser HUD editor: the new types get a sized placeholder box in the preview, not a faithful drawing.
  - Team names beyond the four-entry table this plan adds.

## Current state

- HUD grammar: `render/hud_layout.hpp` (`HudElementType` panel/bar/weapons/chat/fps/ping/debug_vectors/text/line/circle/keymap/minimap/crosshair; `HudElement` tokens; `parseHudElement` L~150–200 doc; `serializeHudElement`; `defaultHudLines()` in `hud_layout.cpp` L881ff), `configs/default.hud.cfg` (14 lines used of 64). `render/hud.cpp` `drawHudLayout` dispatches per type to `draw*Element` (`drawPanelElement` L345, `drawKeymapElement` L734 — `cap_px = min(rect.w/cols, rect.h/rows) - 2`, `drawMinimapElement` L871); gates documented in `hud.hpp`.
- `render/view_state.hpp`: `HudState` (snapshot, has_player_state, layout, crosshair, keys, weapon_keys, key_labels, overview*, modal_open, speed_unit, bar_stat_visible, live_owned_mines, gameplay_hud/aim_hud/world_hud/slice_view, `viewer_heading_yaw_override`), `HudKeyLevels`, `HudKeyLabels`, `ScoreRow` (name, team_id, kills, deaths, damage_dealt, damage_taken, top_speed_mm_s). `app/hud_state.hpp` `HudStateInput` + `buildHudState` (pure), used by `main.cpp` and `tools/scene_viewer`.
- `render/renderer_api.hpp` `MatchHudView` (show, phase_name "warmup"/"live"/"intermission", phase_remaining_s, round_index, round_based, front_label, team_scores/team_colors ordered team 1..N, spectating/queue_position/up_next_name, banner_text/color/alpha) filled in `app/main.cpp` L2757–2823 from `MatchViewState` (`app/session.hpp` L156: mode, phase, phase_remaining_ns, team_scores, queue, events (`MatchEventTag{event, received_at_ns}`), local_agent_id, local_team). `render/hud_common.cpp` `drawMatchHud` L230 draws it as an ImGui window at the top centre (scores, `| live mm:ss`, front_label, spectator strip, banner).
- Match events: `world/match_event.hpp` `MatchEventKind` (0..4) + `MatchEventData{kind, round_index, subject_agent, other_agent, winner_team}`; `net/messages.cpp` L652 rejects `kind > k_elimination`; `server/game_server.cpp` `advanceMatchPhase` L584ff pushes into `m_match_events`; `game_host.cpp` L618–628 sends each over every joiner's reliable stream; `session.cpp` L1957 (client) / L1459 (host) → `pushMatchEvent` ring → `MatchViewState::events`; `render/visuals.hpp` L441–540 `matchBannerFor(event, viewer)` picks the centre banner (hold 2.5 s, fade 1 s).
- Flag events: `physics/events.hpp` `FlagEvent{kind grabbed/dropped/thrown/returned/captured, agent, flag_team, agent_team}`; only `game_server.cpp` L604 (captures → team score) consumes them. Clients never see them.
- Stats: `server/game_server.hpp` `PlayerStats{kills, deaths, damage_dealt, damage_taken, top_speed_mm_s}` accumulated at `game_server.cpp` L489–505; `net/messages.hpp` `ScoreEntryData` + `encodeStats`/`decodeStats`; `game_host.cpp` L196 builds entries, L690 broadcasts; `session.cpp` L1450 → `stats_buffer`; `main.cpp` L2740 joins into `ScoreRow`s; `ui/scoreboard_layout.hpp` `k_scoreboard_columns` (5 entries) + `layoutScoreboard`; `hud_common.cpp` `drawScoreboard` L117 (`BeginTable("scores", 6)`, `drawScoreboardStatCells`).
- Flags on the render side: `FrameScene::flags` (`std::vector<FlagState>`) and `flag_stands` (`app/frame_scene.hpp` L79–83) filled by `main.cpp` L2619; `renderer3d_impl.cpp` L963ff draws them (`findHolder`, `heldFlagPose`/`flagPoseAt`); `render/hud_overlays_3d.hpp` `drawNameplate3d` is the pattern for a world-anchored ImGui overlay (`render3d::worldToScreen(camera, w, h, point)` → `ScreenPoint{x, y, depth, behind}`); minimap pennants via `OverviewFlag`.
- Keycaps: `render/keycaps.hpp` (`Keycap{label, key_name, lit, col, row}`, `drawKeycaps(draw_list, origin, cap_px, gap_px, caps, show_key_names, lit_color)`, `keymapCaps`, `keymapGrid` 4x2/4x2, `resolveKeySet`); `keycaps.cpp` L112–127 the two cap tables; `app/hud_weapon_keys.cpp` `hudKeyLabels` (jump prefers `bind_up_jump`, ski prefers `bind_ski_down`).
- Team colours: `world/team_palette.hpp` `teamHue(team_id) -> optional<TeamHue>`, `k_no_team_hue`; `render/visuals.hpp` `teamColor` (SDL_FColor), `isNumberedTeam`, banner colours `k_banner_{neutral,good,bad,alert}_color`. `world/game_mode.hpp` `k_max_teams = 4`.
- Yaw convention: `physics/weapon_pose.hpp` `aimDirFromYawPitch(yaw, pitch) = (cos p cos y, cos p sin y, sin p)` — yaw 0 = world +x (east), yaw π/2 = +y = **north** (`overview.hpp`: "world +y draws UP the screen", north-up). `core/angle.hpp` `yawFromQuantum`. FOV: `GameConfig::fov_deg` (config), `FrameScene::fov_target_deg`.
- Browser HUD preview: `serve/config_server.cpp` L268 lists the types that carry `size=`; JS at L326/L513/L545 special-cases `crosshair`.
- STATUS.md: "The flag — first pick-up-able object", "Minimap again", "Match HUD" (search `drawMatchHud`), "Stats / scoreboard". ISSUES.md: "Per-mode scoreboard columns and total score" (partly closed by this plan: the two columns; the per-mode set stays), "Flag leftovers" (Out list: announcements, per-mode columns, grab/return/capture stats — closed here), "HUD elements are absolute pixels" (unchanged), "Minimap-again leftovers" (d) (unchanged).

## Design

Modules touched: `world` (`match_event.hpp`, `team_palette.hpp`), `net` (`messages.{hpp,cpp}`), `server` (`game_server.{hpp,cpp}`, `game_host.cpp`), `app` (`session.{hpp,cpp}`, `main.cpp`, `hud_state.{hpp,cpp}`, `hud_weapon_keys.cpp`, `frame_scene` unchanged), `render` (`renderer_api.hpp`, `view_state.hpp`, `hud_layout.{hpp,cpp}`, `hud.{hpp,cpp}`, `hud_common.{hpp,cpp}`, `hud_overlays_3d.{hpp,cpp}`, `renderer3d_impl.cpp`, `keycaps.{hpp,cpp}`, new `compass_layout.{hpp,cpp}`), `ui` (`scoreboard_layout.hpp`, new `flag_announcement.hpp`, new `flag_highlight.hpp`), `serve` (`config_server.cpp` preview JS), `configs/default.hud.cfg`, `tools/scene_viewer` (HudStateInput fields), docs.

New dependency edges (checked against `scripts/dependency_rules.txt` 2026-09-14): `render:hud -> render:compass_layout` (new target, deps `core` only) — add this one line to the rules file (`render:hud` is otherwise allowed exactly `overview, physics, render:api, render:hud_bar_values, render:hud_layout, render:hud_row_geometry, render:keycaps, render:minimap_layout, render:shield_regen, render:view_tuning, render:visuals, world`; **`render:hud -> ui` is not allowed and must not be added**). Therefore `AnnouncementTone` and `HudAnnouncement` live in `render/view_state.hpp` (`render:api`), and `ui:flag_announcement` includes `render/view_state.hpp` for the enum (`ui -> render:api` is allowed; `ui/scoreboard_layout.hpp` already does the same). `ui:flag_highlight` depends on `physics:types` (`flag.hpp`) only and is read by `render:backend_3d` (`render:backend_3d -> ui` allowed) and `render:hud_overlays_3d` (allowed). `app` reaches everything. Run `scripts/dependency-graph.sh --check` before the merge.

Threads: server thread produces events/stats; session thread publishes; render thread reads snapshots. Nothing touches `stepWorld`.

Wire changes (unversioned dev formats, GUIDELINES): `k_match_event` decode accepts kinds 0..7; `k_stats` rows gain two `int64` (captures, returns) after `top_speed_mm_s` — `encodeStats`/`decodeStats` and their size check; `net` round-trip tests updated. No snapshot change.

### Numbers

| Constant | Value | Where | Source |
|---|---|---|---|
| `k_announce_hold_s` | 2.0 s | `ui/flag_announcement.hpp` | draft "fade after 2s" |
| `k_announce_fade_s` | 0.5 s | same | engineering (the match banner uses 1.0; a feed line is shorter) |
| `k_announce_max_visible` | 3 | same | engineering |
| announce default | `anchor=top pivot=top offset=0,270 font=20` | `defaultHudLines` | draft "top quarter of the screen" (270 = 1080/4), "configurable" |
| score default | `anchor=top pivot=top offset=0,8 size=440,56 bg=#00000070 border=1 team_border=1` | same | engineering; centre column 120 px, side columns 160 px |
| score fonts | score 28 px, second row 14 px, side rows 14 px | `hud.cpp` constants | draft "central and thick" |
| compass default | `anchor=bottom pivot=bottom offset=0,-16 size=320,36 bg=#00000070 border=1 team_border=1` | same | engineering: clears the default keys element (`-248` right offset, 230 wide) at 1280 px |
| compass ticks | every 15°: 8 major (N NE E SE S SW W NW, 12 px, label 10 px) + 16 minor (6 px) | `hud.cpp` | draft "N, NW, W, SW, ... plus two un-named smaller ticks between each" |
| flag tick | 4 px wide, full bar height, flag's team hue | `hud.cpp` | draft "thick tick" |
| side arrow | 8 px filled triangle at the bar's edge, same hue | `hud.cpp` | draft "colored arrow to the side" |
| highlight | corner length 10 px, 2 px thick, label 14 px, box half-width = 0.35 × projected pole length, min 12 px | `hud_overlays_3d.cpp` | engineering |
| keymap default size | `230,90` (was 180,90), offset `-248,-24` unchanged | `defaultHudLines` | 5 columns + 2 group gaps |
| keycap group gap | `group_gap_px = cap_px * 0.5` | `hud.cpp` `drawKeymapElement` | draft "clearly split visually" |
| team names | `k_team_names[k_max_teams + 1] = {"", <name of hue 1>, <hue 2>, <hue 3>, <hue 4>}` | `world/team_palette.hpp` | draft "has the blue flag"; the coder names each hue by its actual colour in `teamHue` (e.g. red/blue/green/yellow) |
| scoreboard table | 8 columns (name + 7 stats) | `hud_common.cpp` | draft "add captures and returns" |

### 1. Score bar — `score` element

> score should be central and thick; below score, there shall be the remaining match time, "live" can go, match time is replaced by "warmup" if we are not live yet; if a flag is taken by the enemy (e.g., red flag is taken by player "guy" of the blue team), then left of the red flag, there shall be the name "guy" and in the second row "has the blue flag" (same on the opposite side ...); if a flag was dropped, the return-home timer is shown there.

`MatchHudView` gains `std::vector<FlagStatusView> flags` (one per `FrameScene::flags`, same order):
```cpp
struct FlagStatusView {
    std::uint8_t team_id = 0;       // the flag's own team
    FlagPhase phase = FlagPhase::k_home;
    std::string carrier_name;       // k_carried only (roster name, "bot_<suit>" or "player N")
    std::uint8_t carrier_team = 0;  // k_carried only
    double return_remaining_s = 0;  // k_flying/k_dropped only
};
```
`main.cpp` fills it beside the existing `MatchHudView` block from the `flags` snapshot + `name_for`/roster + `agents` (carrier team = the holder's `team_id` from the snapshot's agents; 0 if the holder is not in view). `HudState` gains `MatchHudView const* match` (non-owning; `HudStateInput::match` copied through; null in the scene viewer unless scripted) and `std::uint8_t local_team` (from `MatchViewState::local_team`; `HudStateInput::local_team`).

Drawing (`drawScoreElement`, gated `gameplay_hud && match != nullptr && match->show`): three columns in the rect — left `[0, 160)`, centre `[160, 280)`, right `[280, 440)` scaled proportionally to `rect.w / 440`.
- Centre row 1 (28 px, centred): the team scores separated by `:` — each score in its team colour; `team_scores` is ordered team 1..N (2 for ctf; N scores for N teams; empty → "0").
- Centre row 2 (14 px, centred): `phase_name == "warmup"` → `"warmup"`; `"live"` → `mm:ss` of `phase_remaining_s` when `> 0`, else `"--:--"`; `"intermission"` → `"intermission " + mm:ss`. Round-based modes prefix `"round N "` (keeps duel's readout; `clockText` from `hud_common.cpp`).
- Side columns: team 1's flag on the left, team 2's on the right (team `i` → column `i` of the first two; a third/fourth team's flag is not shown — ctf is two-team). `k_carried`: row 1 `carrier_name` in the carrier's team colour, row 2 `"has the " + k_team_names[flag.team_id] + " flag"`. `k_flying`/`k_dropped`: row 1 `"dropped"`, row 2 `"back in " + ceil(return_remaining_s) + " s"`. `k_home`: nothing. Left column left-aligned, right column right-aligned.
- `bg`, `border`, `team_border` as any panel.

`drawMatchHud` (hud_common.cpp) no longer draws the scores/phase line; it keeps `front_label`, the spectator strip and the banner, with its window top at `k_match_hud_top_px = 72.0f` (below the default score element: 8 + 56 + 8). `MatchHudView::phase_name`/`team_scores` stay (the element reads them).

### 2. Navigation bar — `compass` element

> a compass view that has ticks at the cardinal compass directions (N, NW, W, SW, ..., plus two un-named smaller ticks between each of these), a friendly-colored thick tick for the own flag and enemy-colored one for the enemy flag ... it covers as much as the fov views and turns with ego, so if we look at North and a bit to the left, we have the N tick a bit to the right of the center, and if the direction of the enemy flag is in the view cone, we have a tick that would point us there. Flags out of view get a colored arrow to the side which would need less turning to see them.

Pure layout in `render/compass_layout.hpp` (`:compass_layout`, deps `core` only, no ImGui):
```cpp
namespace unbound::render {
/// \brief A thing the compass points at: its world bearing (radians, the yaw convention of
///   physics/weapon_pose.hpp -- 0 = +x/east, pi/2 = +y/north, counter-clockwise from above) and
///   the team hue to draw it in (0 = none).
struct CompassTarget { double bearing_rad = 0.0; std::uint8_t team_id = 0; };
/// \brief One drawn mark: `x_frac` in [0, 1] across the bar (0 = left edge) for an in-view
///   mark; `side` -1/+1 for an out-of-view target's edge arrow (`x_frac` then unused).
///   `kind`: k_major (named cardinal/intercardinal, `label` set), k_minor, k_target.
enum class CompassMarkKind : std::uint8_t { k_major, k_minor, k_target };
struct CompassMark {
    CompassMarkKind kind = CompassMarkKind::k_minor;
    float x_frac = 0.5f;
    int side = 0;
    std::uint8_t team_id = 0;
    char const* label = "";
};
/// \brief Every mark of a bar centred on `view_yaw_rad` spanning `fov_rad` (the horizontal FOV):
///   the 24 heading ticks every 15 degrees (`k_major` at N/NE/E/SE/S/SW/W/NW with those labels --
///   N is bearing pi/2, E is 0 -- `k_minor` at the two in between) that fall inside
///   `[view_yaw - fov/2, view_yaw + fov/2]` (inclusive), each at `x_frac = 0.5 - delta / fov`
///   where `delta = wrapToPi(bearing - view_yaw)` -- a bearing LEFT of the view (positive
///   delta, counter-clockwise) draws LEFT of centre, so looking a little left of north puts N a
///   little right of centre; then one `k_target` per `targets` entry: in view (`|delta| <=
///   fov/2`) at the same `x_frac`, out of view as `side = delta > 0 ? -1 : +1` (the edge that
///   needs less turning). Order: ticks by increasing `x_frac`, then targets in input order.
/// \pre `0 < fov_rad <= 2*pi`.
/// \detail Pure. `view_yaw_rad` may be any real (wrapped). `targets` may be empty.
[[nodiscard]] std::vector<CompassMark> compassMarks(double view_yaw_rad, double fov_rad,
                                                    std::span<CompassTarget const> targets);
}
```
`HudState` gains `std::vector<FlagState> const* flags` (non-owning; `HudStateInput::flags`), `double fov_deg` (`HudStateInput::fov_deg`, from `GameConfig::fov_deg`; default 90), and `std::optional<double> compass_yaw_rad` — **derived in `buildHudState`**: `yawFromQuantum(snapshot.view_yaw)` when `has_player_state`, else `nullopt`. (The mouselook writes the ego's `view_yaw` into the input every frame, so the snapshot's yaw is the camera's yaw within one tick; a followed agent's own yaw is what a spectator sees.)

`drawCompassElement` (gated `world_hud && has_player_state && compass_yaw_rad && flags != nullptr`): targets = one per flag in `*flags` with `bearing = atan2(flag.position.y - snapshot.position.y, flag.position.x - snapshot.position.x)` (a flag within 1 m horizontally is skipped), `team_id = flag.team_id`. Draw: a 1 px baseline at 70 % of the rect height; ticks up from it; labels above major ticks; `k_target` a 4 px wide bar over the full height in `teamColor(team_id)` (`k_no_team_hue` for 0); side arrows as filled triangles at the left/right edge, vertically centred. Cardinal ticks white at alpha 200, minor at alpha 120. `bg`/`border`/`team_border` as a panel. `fov_rad = fov_deg * pi / 180`.

### 3. Announcements — `announce` element + wire

> for now it only has the "your flag was taken by", "your flag was returned by", "your flag was captured by" (same with "enemy flag" and always with the player name inserted); messages appear between score bar and crosshair (horizontally centered, top quarter of the screen, ofc. configurable, but that would be the default) and fade after 2s

Wire: `world/match_event.hpp` `MatchEventKind` gains `k_flag_taken = 5`, `k_flag_returned = 6`, `k_flag_captured = 7`; field meaning: `subject_agent` = the acting agent (0 for a timed return), `winner_team` = the flag's team, `other_agent` = 0, `round_index` = current. `GameServer::advanceMatchPhase` pushes one per `FlagEvent` of kind `k_grabbed`/`k_returned`/`k_captured` **in every mode** (a flag stand in tdm announces too; scoring stays gated on `ScoringKind::k_captures` as today); `k_dropped`/`k_thrown` produce none. `net/messages.cpp` L652: reject `kind > k_flag_captured`. Nothing else on the path changes (host and joiners already receive every match event). `matchBannerFor` returns `k_none` for the three new kinds (they are feed lines, not centre banners) — add the cases to its switch.

Pure text in `ui/flag_announcement.hpp` (dependencies: `world/match_event.hpp`, `render/view_state.hpp` for `AnnouncementTone`, which lives there because `render:hud` may not depend on `ui`):
```cpp
// render/view_state.hpp
namespace unbound { enum class AnnouncementTone : std::uint8_t { k_neutral, k_good, k_bad }; }
// ui/flag_announcement.hpp
namespace unbound::ui {
struct FlagAnnouncement { std::string text; AnnouncementTone tone = AnnouncementTone::k_neutral; };
inline constexpr double k_announce_hold_s = 2.0;
inline constexpr double k_announce_fade_s = 0.5;
inline constexpr std::size_t k_announce_max_visible = 3;
/// \brief The feed line `event` shows a viewer on `viewer_team`, or nullopt for every kind other
///   than k_flag_taken/k_flag_returned/k_flag_captured. `subject_name` is the acting agent's
///   display name (already resolved by the caller; ignored when `event.subject_agent == 0`);
///   `flag_team_name` the flag team's colour word (`k_team_names[event.winner_team]`).
/// \detail Whose flag: `own = (viewer_team == event.winner_team)`; a viewer on no numbered team
///   (0 or the spectator sentinel) gets the colour form. Texts, exactly:
///   taken:    own "your flag was taken by <name>" (k_bad) | enemy "enemy flag was taken by
///             <name>" (k_good) | neutral "<colour> flag was taken by <name>" (k_neutral)
///   returned: own "your flag was returned by <name>" (k_good) | enemy "enemy flag was returned
///             by <name>" (k_bad) | neutral "<colour> flag was returned by <name>"; with
///             `subject_agent == 0` the " by <name>" suffix is dropped ("your flag was returned").
///   captured: own "your flag was captured by <name>" (k_bad) | enemy "enemy flag was captured
///             by <name>" (k_good) | neutral "<colour> flag was captured by <name>".
[[nodiscard]] std::optional<FlagAnnouncement> flagAnnouncementFor(MatchEventData const& event,
    std::uint8_t viewer_team, std::string_view subject_name, std::string_view flag_team_name);
/// \brief Opacity of a feed line `age_s` after it was received: 1 for `age_s <=
///   k_announce_hold_s`, then linear to 0 at `k_announce_hold_s + k_announce_fade_s`, 0 after.
///   Negative ages read as 0 age. Pure.
[[nodiscard]] constexpr double announcementAlpha(double age_s);
}
```
`HudState` gains `std::vector<HudAnnouncement> announcements` (`struct HudAnnouncement { std::string text; AnnouncementTone tone; float alpha; }` in `view_state.hpp`, newest first, at most `k_announce_max_visible`, alpha > 0 only). `main.cpp` builds it in the match block: for each `MatchViewState::events` tag (newest last) → `flagAnnouncementFor(tag.event, match.local_team, name_for(subject), k_team_names[winner_team])`, alpha from `announcementAlpha(age)` with the same `banner_now_ns` ageing; keep the last three with alpha > 0, newest first. `HudStateInput::announcements` copied through.

`drawAnnounceElement` (gated `gameplay_hud`): content-sized (no `size=`), each line at `e.font_px`, centred on the element's anchor x, stacked downward with a pitch of `font_px + 6`; colour by tone: `k_banner_neutral_color`/`k_banner_good_color`/`k_banner_bad_color` (visuals.hpp) at the line's alpha; a 1 px dark halo (offset ±1 px black at the same alpha) for legibility over terrain. `e.color` is ignored for tone lines (tone wins; documented).

### 4. Flag highlight (3D)

> highlight off-stand flag with box corners and CAPTURE or RETURN text above (instead of a health bar)

Pure decision in `ui/flag_highlight.hpp` (dependency `physics:types` for `FlagState`):
```cpp
namespace unbound::ui {
enum class FlagHighlightWord : std::uint8_t { k_capture, k_return };
/// \brief One marker: `flag_index` into the input vector; `at_stand` true = mark the stand
///   (`FlagState::stand`), false = mark the flag itself (`position`, or the holder for k_carried).
struct FlagHighlight { std::size_t flag_index = 0; bool at_stand = false; FlagHighlightWord word = FlagHighlightWord::k_capture; };
/// \brief Which flags a viewer (`viewer_agent_id` on `viewer_team`) gets a marker for
///   (developer decision 2026-09-14): (a) every flag of ANOTHER team that is not k_home and is
///   not held by the viewer -> k_capture on the flag; (b) every flag of the viewer's OWN team that
///   is not k_home -> k_return on the flag; (c) while the viewer holds a flag
///   (`flagIndexHeldBy(flags, viewer_agent_id)`), the viewer's own team's flag that IS k_home ->
///   k_capture at its stand. A viewer on no numbered team (0 / spectator) gets (a) for every
///   off-stand flag and never (b)/(c). Output in `flags` index order, (c) last.
/// \detail Pure. Team 0 flags count as "another team" for everyone.
[[nodiscard]] std::vector<FlagHighlight> flagHighlights(std::vector<FlagState> const& flags,
                                                        std::uint64_t viewer_agent_id, std::uint8_t viewer_team);
}
```
`hud_overlays_3d.hpp` gains `drawFlagMarker3d(camera, w, h, Vec3 base_mm, Vec3 top_mm, SDL_FColor color, char const* label)`: projects both points (`worldToScreen`; skip when either is `behind`), draws four L-shaped corners of a box whose vertical extent is the projected pole and half-width `max(12 px, 0.35 × projected height)`, and `label` centred 4 px above the top edge with a dark halo. `renderer3d_impl.cpp` calls it per `flagHighlights(s.flags, s.ego.agent_id, s.ego.team_id)` result when `s.ego_has_body` (spectators: `viewer_team = k_spectator_team`, agent 0 → rule (a)): base/top from `flagPoseAt(position)` or, for a carried flag, from `heldFlagPose(holder, ...)` (the same pose the flag is drawn at; holder missing → skip), `flagPoseAt(stand)` for `at_stand`; colour `teamColor(flag.team_id)`; label "CAPTURE"/"RETURN". Gated like nameplates (`gameplay_hud`/the existing world-overlay gate in the 3D `drawFrame`). Nothing replaces a health bar (flags never had one; the draft's "instead of" is a design instruction, not a removal).

### 5. Team-coloured borders

> add a thin team-colored border around the backgrounded clusters (score, health, weapons, navigation, minimap)

`HudElement` gains `bool team_border = false`; grammar token `team_border=0|1` accepted on `panel`, `minimap`, `score`, `compass` (the four types with a `border`), "unknown key: team_border" elsewhere; serialized as `team_border=1` only when true. When true and `border_px > 0`, the outline colour is `teamColor(hud_state.local_team)` (alpha from `e.color.a`), falling back to `k_no_team_hue` when `local_team` is not a numbered team. Default layout: `status_box`, `weapons_box` get `border=1 team_border=1` (they have `bg` and no border today); `minimap` (already `border=1`) gets `team_border=1`; `score`/`compass` as in the numbers table.

### 6. Scoreboard columns

> scoreboard: add "captures" and "returns" as columns

`PlayerStats` gains `std::int64_t captures = 0, returns = 0`; `game_server.cpp`'s stats pass (L489ff) adds, from `events.flags`: `k_captured` → `m_stats[e.agent].captures += 1`; `k_returned` with `e.agent != 0` → `m_stats[e.agent].returns += 1` (a timed return credits nobody). `ScoreEntryData` gains the same two fields (wire order: after `top_speed_mm_s`, before `team_id`); `encodeStats`/`decodeStats` + size check; `game_host.cpp` L196 copies them; `session.cpp` L1450 copies them into the published entries; `ScoreRow` gains `captures`, `returns`; `main.cpp` L2740 joins them; `ScoreboardTotals` gains both; `k_scoreboard_columns` becomes 7 entries with `k_sum` for both; `drawScoreboard`: 8-column table, headers "caps" and "rets", `drawScoreboardStatCells` takes both. Sort order unchanged (kills, then damage).

### 7. Keycap cluster

> ```
> Up            Forward              Jet
> Down   Left   Back      Right      Attach
> ```
> I.e., have the clear navigation cluster and the "combined" keys clearly split visually (though the hint would be RMB at both: up and jet, if somebody binds "up-jet")

`Keycap` gains `int group = 0`; `drawKeycaps` gains `float group_gap_px` (x of a cap = `origin.x + col * (cap_px + gap_px) + group * group_gap_px`). `keymapCaps(k_free)`: UP (col 0,row 0,group 0, label `labels.jump`, tag "UP"), DOWN (0,1,0, `labels.ski`, "DOWN"), LEFT (1,1,1), FWD (2,0,1), BACK (2,1,1), RIGHT (3,1,1), JET (4,0,2), ATT (4,1,2); `keymapGrid(k_free) = {5, 2}`. `k_slice` unchanged except JET gets `group = 1` (same visual split). `drawKeymapElement`: `cap_px = min((rect.w - 2 * group_gap) / cols, rect.h / rows) - gap` with `group_gap_px = 0.5 * cap_px` (compute cap_px first from `rect.w / (cols + 1)`, i.e. two half-cap gaps equal one cap). `hudKeyLabels` (`app/hud_weapon_keys.cpp`): `jet` reads `bind_jet` when bound, else `bind_up_jump_jet` (`config/game_config_fields.cpp` L254, the only composite that includes jet); `jump` keeps preferring `bind_up_jump`, else `bind_jump`, and additionally falls back to `bind_up_jump_jet` when both are empty — so a player who binds only `bind_up_jump_jet` sees the same key under UP and JET. Default `keys` element `size=230,90`.

### Grammar summary (hud_layout.hpp)

New `HudElementType` values `k_score`, `k_compass`, `k_announce` (words `score`, `compass`, `announce`); `score` and `compass` require `size=`; `announce` is content-sized and rejects `size=` ("unknown key: size", like `crosshair`); new token `team_border` (types listed in §5). `serializeHudElement` emits `team_border=1` after `border`. `defaultHudLines()` appends, after `keys`: `score` (name `score`), `compass` (name `compass`), `announce` (name `announce`); updates `status_box`, `weapons_box`, `minimap`, `keys` as above. `configs/default.hud.cfg` mirrors lines 3, 8, 13, 14 and adds 15–17. The `hud_layout_test` round-trip and the default-lines pin are updated. Browser preview (`serve/config_server.cpp`): add `score`/`compass` to the sized-type list at L268 and draw them as labelled boxes; `announce` as a text placeholder; `team_border` is an ordinary boolean token in the form.

### Public API sketch (beyond the blocks above)

```cpp
// render/hud_layout.hpp
enum class HudElementType : std::uint8_t { ..., k_crosshair,
    k_score,     ///< the match score bar (render/hud.cpp's drawScoreElement; reads HudState::match)
    k_compass,   ///< the navigation bar (drawCompassElement; render/compass_layout.hpp)
    k_announce,  ///< the flag announcement feed (drawAnnounceElement; HudState::announcements)
};
struct HudElement { ...
    /// \brief `panel`/`minimap`/`score`/`compass` only: draw the `border` in the local team's hue
    ///   (`teamColor(HudState::local_team)`, `k_no_team_hue` when teamless) instead of `color`.
    bool team_border = false;
};
// parseHudElement \detail additions: "`score` and `compass` require `size=`; `announce` never
// takes `size=` ("unknown key: size"); `team_border=0|1` (the `enabled` 0/1 rule) is accepted on
// `panel`, `minimap`, `score` and `compass` and is "unknown key: team_border" on every other type."

// render/hud.hpp drawHudLayout \detail additions: "`score` requires `gameplay_hud &&
// hud_state.match != nullptr && hud_state.match->show`; `compass` requires `world_hud &&
// has_player_state && compass_yaw_rad && flags != nullptr`; `announce` requires `gameplay_hud`
// and draws nothing with an empty `announcements`. A `team_border` outline reads `local_team`."

// render/view_state.hpp
struct HudAnnouncement { std::string text; AnnouncementTone tone; float alpha = 1.0f; };
struct HudState { ...
    MatchHudView const* match = nullptr;              // non-owning, may be null
    std::uint8_t local_team = 0;
    std::vector<FlagState> const* flags = nullptr;    // non-owning, may be null
    double fov_deg = 90.0;
    /// \brief Yaw the compass is centred on: `yawFromQuantum(snapshot.view_yaw)` when
    ///   `has_player_state`, else nullopt (set by app::buildHudState, never by a backend).
    std::optional<double> compass_yaw_rad;
    std::vector<HudAnnouncement> announcements;       // newest first, alpha > 0 only
};
struct ScoreRow { ...; std::int64_t captures = 0; std::int64_t returns = 0; };

// app/hud_state.hpp
struct HudStateInput { ...
    MatchHudView const* match = nullptr;
    std::uint8_t local_team = 0;
    std::vector<FlagState> const* flags = nullptr;
    double fov_deg = 90.0;
    std::vector<HudAnnouncement> announcements;
};
// buildHudState \detail addition: "`compass_yaw_rad = has_player_state ?
// yawFromQuantum(snapshot.view_yaw) : nullopt` (with `snapshot` the followed agent's state when
// following); `match`, `local_team`, `flags`, `fov_deg`, `announcements` copied through."

// render/keycaps.hpp
struct Keycap { std::string_view label; std::string_view key_name; bool lit = false; int col = 0; int row = 0;
    /// \brief Visual group; drawKeycaps shifts a cap right by `group * group_gap_px`.
    int group = 0; };
/// \brief ... `group_gap_px` extra x-shift per `Keycap::group` (0 = no split).
/// \pre `cap_px > 0`; `group_gap_px >= 0`; `draw_list` non-null.
void drawKeycaps(ImDrawList* draw_list, ImVec2 origin, float cap_px, float gap_px, float group_gap_px,
                 std::span<Keycap const> caps, bool show_key_names, ImU32 lit_color);
/// \brief keymapCaps \detail: k_free is now a 5x2 grid in three groups -- group 0: UP (0,0)
///   `labels.jump`, DOWN (0,1) `labels.ski`; group 1: FWD (2,0), LEFT (1,1), BACK (2,1), RIGHT
///   (3,1); group 2: JET (4,0), ATT (4,1); `label` the bound key, `key_name` the tag, lit from
///   `levels` (UP from `levels.jump`, DOWN from `levels.ski`). k_slice unchanged except JET has
///   group 1. keymapGrid(k_free) == {5, 2}.

// world/team_palette.hpp
/// \brief The colour word of each numbered team's hue, index = team id (0 = ""), for HUD text
///   ("has the blue flag"). One source: named from `teamHue`'s own table.
inline constexpr std::array<char const*, k_max_teams + 1> k_team_names = {"", "...", "...", "...", "..."};

// server/game_server.hpp  PlayerStats: captures/returns (doc: "k_captured credits the capturer;
//   k_returned with agent != 0 credits the returner; a timed return credits nobody")
// net/messages.hpp  ScoreEntryData: captures/returns; encodeStats/decodeStats doc lists the two
//   new int64s after top_speed_mm_s and the new fixed row size.
// world/match_event.hpp  MatchEventKind: k_flag_taken/k_flag_returned/k_flag_captured with the
//   field table extended: "subject = the grabber/returner (0 = timed return)/capturer,
//   winner_team = the FLAG's team, other = 0".
// render/hud_overlays_3d.hpp
/// \brief Draws a world-anchored flag marker: four box corners around the projected segment
///   `base_mm`..`top_mm` (half-width max(12 px, 0.35 x projected height)) in `color`, `label`
///   centred above with a 1 px dark halo. Draws nothing when either point projects `behind`.
void drawFlagMarker3d(render3d::Camera3D const& camera, int viewport_w, int viewport_h,
                      render3d::Vec3 const& base_mm, render3d::Vec3 const& top_mm, SDL_FColor color, char const* label);
```

## Acceptance criteria

- `parseHudElement` accepts `type=score`/`compass` with `size=`, rejects them without; accepts `type=announce` without `size=` and rejects it with; `team_border=1` accepted on panel/minimap/score/compass, rejected elsewhere; round-trip identity holds for all new tokens.
- `defaultHudLines()` and `configs/default.hud.cfg` contain the three new elements and the four updated ones; the existing "default cfg equals defaultHudLines" pin (if any) passes.
- `drawHudLayout` draws `score` only with a non-null, `show` match view; `compass` only with a body/followed agent and a flags pointer; `announce` only with lines.
- The score element shows: both team scores, `warmup` in warmup, `mm:ss` while live with a clock, `--:--` while live without, carrier name + "has the <colour> flag" on the flag's side while carried, "dropped" + "back in N s" while free.
- `drawMatchHud` no longer draws the scores/phase text; spectator strip, front label and banner unchanged.
- `compassMarks` satisfies its Doxygen: N right of centre when looking slightly left of north; a target 10° outside the FOV on the left gives `side == -1`; exactly 24 heading ticks per full circle; labels N/NE/E/SE/S/SW/W/NW at bearings π/2, π/4, 0, −π/4, −π/2, −3π/4, π, 3π/4.
- `MatchEventKind` 5/6/7 round-trip through `encodeMatchEvent`/`decodeMatchEvent`; 8 is rejected; the server emits one `k_flag_taken`/`k_flag_returned`/`k_flag_captured` per grab/return/capture in every mode; joiners receive them (`net_session_test`).
- `flagAnnouncementFor` produces the exact strings in its Doxygen for own/enemy/neutral × taken/returned/captured, drops " by <name>" for agent 0 returns, returns nullopt for kinds 0..4.
- `announcementAlpha`: 1 at 0 and 2.0 s, 0.5 at 2.25 s, 0 at 2.5 s and beyond.
- `flagHighlights` follows its three rules (tests below).
- The 3D backend draws corners + CAPTURE/RETURN for those markers; the 2D backend draws none.
- A `team_border` outline is drawn in the local team's hue; teamless → `k_no_team_hue`.
- `ScoreEntryData`/`PlayerStats`/`ScoreRow` carry captures/returns; the server credits capturer and non-timed returner; `encodeStats`/`decodeStats` round-trip; the scoreboard shows two more columns and their sums.
- `keymapGrid(k_free) == {5, 2}`; `keymapCaps(k_free)` has the eight caps at the documented cells/groups; `drawKeycaps` shifts group 1 by one and group 2 by two `group_gap_px`; the default `keys` element is 230 px wide.
- `scripts/dependency-graph.sh --check` passes; `bazel test //...` green.

## Test contract

Pure functions (test from the headers; `render:hud` drawers are not unit-tested — screenshots by the art critic):

`parseHudElement` / `serializeHudElement` (`hud_layout_test`): the acceptance lines above as cases: `type=score anchor=top offset=0,8 size=440,56 team_border=1` parses; without `size=` → error mentioning `size`; `type=announce anchor=top offset=0,270 size=1,1` → "unknown key: size"; `type=bar ... team_border=1` → "unknown key: team_border"; `team_border=2` → the 0/1 error; serialize omits `team_border` when false and emits `team_border=1` when true; parse(serialize(e)) == e for an element of each new type. Do not test: exact default offsets/sizes beyond "the default lines parse without error and contain one element of each new type".

`compassMarks(view_yaw, fov, targets)`:
- `view_yaw = π/2, fov = π/2, no targets` → the N mark has `x_frac == 0.5` (1e-9), E and W are absent (±π/2 lies exactly on the edge — inclusive: assert both present at 0 and 1), 7 marks total (N, NE, NW, and 4 minors).
- `view_yaw = π/2 + 0.1` → N's `x_frac > 0.5`.
- Target at bearing `view_yaw + fov/2 + 0.1` → `side == -1`; at `view_yaw - fov/2 - 0.1` → `side == +1`; at `view_yaw` → `x_frac == 0.5`, `side == 0`, `team_id` copied.
- Wrap: `view_yaw = 5π` behaves as `π`; a bearing of `-π` and `π` produce the same mark.
- `fov = 2π` → 24 heading marks, 8 with labels.
- Precondition `fov <= 0`: undefined, not tested.

`flagAnnouncementFor` (`ui/flag_announcement_test`): the 3 kinds × {own, enemy, neutral(viewer 0), spectator} with `subject_name = "guy"`, `flag_team_name = "red"` → exact strings and tones; `k_flag_returned` with `subject_agent == 0` → "your flag was returned" / "enemy flag was returned" / "red flag was returned"; every kind 0..4 → nullopt. `announcementAlpha`: 0, 2.0, 2.25, 2.5, 10, −1 (→ 1).

`flagHighlights` (`ui/flag_highlight_test`): flags [team1 home, team2 home] with viewer (agent 7, team 1) → empty; team2 dropped → one `{1, false, k_capture}`; team1 dropped → `{0, false, k_return}`; team2 carried by agent 7 → `{1 at stand? no: rule (c)}` → exactly one marker `{0, true, k_capture}` (own home stand); team2 carried by agent 9 → `{1, false, k_capture}`; both off-stand and viewer carries team2 → `{0,false,k_return}` only (no stand marker since own flag is not home); viewer team 0 with team1 dropped and team2 dropped → two `k_capture` markers; viewer spectator sentinel → same as team 0.

`keymapCaps`/`keymapGrid` (`keycaps_test`): grid {5,2}; the eight caps' `(col,row,group)`; UP lit from `levels.jump`, DOWN from `levels.ski`; labels from the right `HudKeyLabels` fields; `k_slice` unchanged except JET `group == 1`.

`layoutScoreboard` (`scoreboard_layout_test`): a block's totals sum captures and returns; `k_scoreboard_columns.size() == 7`.

`encodeStats`/`decodeStats`, `encodeMatchEvent`/`decodeMatchEvent` (`net` message tests): round-trip a row with `captures = 3, returns = 2`; kind 7 round-trips, kind 8 rejected; a stats datagram one byte short of the new row size is rejected.

`GameServer` (`game_server_test`): a scripted grab → `matchEvents()` contains `k_flag_taken{subject = grabber, winner_team = flag team}`; capture → `k_flag_captured` and `stats()[capturer].captures == 1`; touch-return → `k_flag_returned` with subject and `returns == 1`; timed return → `k_flag_returned` with subject 0 and no stat change; in `tdm` (kills scoring) a grab still yields `k_flag_taken` and no score change. Use the existing flag test fixture from `flag_step_test`/`game_server_test`.

`buildHudState` (`hud_state_test`): `compass_yaw_rad` equals `yawFromQuantum(snapshot.view_yaw)` with a body, the followed agent's when following, nullopt when free-flying; `match`/`flags`/`local_team`/`fov_deg`/`announcements` copied through.

`hudKeyLabels` (`hud_weapon_keys_test`): with `bind_jet` empty and `bind_up_jump_jet = "Mouse Right"`, `labels.jet == "Mouse Right"`; with `bind_jet` bound it wins; with `bind_up_jump`, `bind_jump` empty and `bind_up_jump_jet` bound, `labels.jump` is that key too.

Smoke: `net_session_test`-style host + one client on a map with two stands: the client grabs, the host receives `k_flag_taken` and a stats broadcast with `captures == 0`; client captures → both see `k_flag_captured` and the client's `captures == 1`; `drawHudLayout` is exercised through `tools/scene_viewer` with `--flags` and a `HudStateInput` carrying a scripted `MatchHudView` (add a `--match` switch that fills two scores, phase live 4:20, team-2 flag carried by "guy") — screenshots for the art critic, not assertions.

Must not be tested: pixel positions, fonts, colours, the exact default offsets, the 2.0/0.5 s numbers beyond the boundary values named above, ImGui output.

## Playtest steps

3D backend, 1280×720 and 1920×1080, `--host` on `dangerous_crossing_t2`, `mode = ctf`, at least one other client (or a bot on the other team):
1. Top centre: a thick `0 : 0` in team colours with `warmup` under it; after warmup `mm:ss` counting down. Wrong: the old small `blue 0 | live 09:59` text; no clock.
2. The border of the status box, weapons box, minimap, score bar and compass is your team's colour; switch team (F-keys) — all five change together.
3. Bottom centre: the compass. Face north (the minimap's up): the N tick is centred. Turn a little left: N drifts right. Both flags show as thick coloured ticks when in the FOV cone; turn away — an arrow appears at the edge nearer to them; turning that way brings the tick back at that edge. Wrong: arrows on the far side; ticks moving with the mouse the wrong way; the bar not spanning the FOV (check: an object at the screen's left edge has its tick at the bar's left edge).
4. Grab the enemy flag: "enemy flag was taken by <you>" appears centred at the top quarter, fades ~2 s later; the enemy sees "your flag was taken by <you>" in red. Score bar: on the enemy flag's side your name and "has the <colour> flag". Your own stand shows corners + CAPTURE.
5. Throw the flag: the flag on the ground shows corners + CAPTURE for you; the enemy sees RETURN. Score bar side shows "dropped / back in N s" counting down from 60 (PLAN-flag-physics) or 30 (if that plan has not landed).
6. Capture: announcement "enemy flag was captured by <you>"; score `1 : 0`; Tab scoreboard shows `caps 1` for you; a teammate touching your dropped flag shows `rets 1`.
7. Keycaps (bottom right): Up/Down alone on the left, Left/Forward/Back/Right in the middle, Jet/Attach on the right with visible gaps; the key names read correctly; with only `bind_up_jet`-style composite bound both Up and Jet show that key.
8. Spectate (no body): score bar and announcements still show; compass hidden while free-flying, shown while following a player (turning with that player).
9. HUD editor in the browser: the three new elements appear, can be moved, `team_border` toggles; a saved layout round-trips.

## Sequencing

Each step leaves the tree green.
1. `world/match_event.hpp` new kinds; `net/messages.cpp` decode range; `visuals.hpp` `matchBannerFor` `k_none` cases; `world/team_palette.hpp` `k_team_names`. Tests.
2. `server`: `PlayerStats` captures/returns + accumulation; `advanceMatchPhase` flag → match events. `net`: `ScoreEntryData` fields + codec + tests; `game_host.cpp` copy. `game_server_test`.
3. `app/session.cpp` stats copy; `render/view_state.hpp` `ScoreRow` fields; `main.cpp` join; `ui/scoreboard_layout.hpp` columns; `hud_common.cpp` scoreboard columns.
4. `ui/flag_announcement.hpp` + test; `ui/flag_highlight.hpp` + test; `render/compass_layout.{hpp,cpp}` + test (all leaves; parallelisable).
5. `render/hud_layout.{hpp,cpp}`: types, `team_border`, defaults; `configs/default.hud.cfg`; `hud_layout_test`; `serve/config_server.cpp` preview list.
6. `render/renderer_api.hpp` `FlagStatusView`/`MatchHudView::flags`; `view_state.hpp` `HudState`/`HudAnnouncement` fields; `app/hud_state.{hpp,cpp}` + test; `tools/scene_viewer` (`--match`, fields).
7. `render/hud.cpp`: `drawScoreElement`, `drawCompassElement`, `drawAnnounceElement`, `team_border` in panel/minimap; `hud_common.cpp` `drawMatchHud` trimmed + `k_match_hud_top_px`; `main.cpp` fills `FlagStatusView`s, `announcements`, `local_team`, `flags`, `fov_deg`.
8. `render/keycaps.{hpp,cpp}` + test; `hud.cpp` `drawKeymapElement`; `hud_weapon_keys.cpp` jet fallback + test.
9. `hud_overlays_3d.{hpp,cpp}` `drawFlagMarker3d`; `renderer3d_impl.cpp` call per `flagHighlights`.
10. Screenshots (scene viewer `--flags --match`, both resolutions) for the art critic; `scripts/dependency-graph.sh --check`; docs: KEYS.md unchanged; PLAYTEST steps copied by the orchestrator.

Parallel with PLAN-flag-physics: yes — disjoint files (this plan edits no `physics/` file; it reads `flag.hpp`/`flag_pose.hpp`). Steps 4 and 8 can run in parallel with 1–3 (disjoint files).

## Open questions

(none)

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle (the one new rules line `render:hud -> render:compass_layout` is named in Design; `render:hud -> ui` verified NOT allowed, so the tone enum sits in `render:api`).
- [x] Simulation invariants in GUIDELINES.md hold (nothing in `stepWorld` changes; events stay a side channel; stats and announcements are server-side consumers of the event stream, GUIDELINES "keep game events flowing through the sim").
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.

Not checked by the planner: whether a test pins `configs/default.hud.cfg` against `defaultHudLines()` (coder updates it if so); the browser preview JS's exact type-list shape at `config_server.cpp` L268.
