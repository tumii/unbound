# PLAN-spectator-hud: the spectator HUD layout and its clickable elements (R4 of the replay series)

Status: ready
High pair: no
Backlog source: docs/backlog/add-replay-capabilities.md:
> - spectator hud shows one line per player showing:
>   * player name
>   * symbol for armor class (or simply L/M/H)
>   * bars for current health/shield/energy
>   * symbol for held-weapon
>   * speed (in configured unit) as a 3-digit number
>   * symbol for status (dead (skull), holding flag (flay w/ colored cloth), nothing)
>   => clickable if current view has free mouse to slerp into player (digestable)
>   => players are grouped by team (colored border around each block)
> - spectator hud also has play/pause buttons, a timeline where one can click to jump to that point in time (for live spectating this is a bonus to work, for offline replay review a must)
> - spectator hud also has a speed dial [...]
> - spectator hud disables compass by default and keys pressed overlay
> - spectator hud by default has no speed bars, instead: left and right the player lists for the two teams with stats.
> - timeline is at the bottom center of the screen, play etc. buttons above that

Concept sources: `csvs/unbound - spectating.csv` "general: have tools available (hotkeys for players, places, flags; mini stats (see starcraft)) at launch!"; `csvs/unbound - menus.csv` options "same applies for hud (position everything where you want it ...)"; TARGET "Parameterizable HUD".
Depends on: **PLAN-replay-playback (R2)** (`PlaybackView`, `PlaybackCommand`) and **PLAN-spectator-cameras (R3)** (`SpectatorCamera::flyToAgent`, free cursor).
Owner of the plan: planner + developer.

## Goal

Spectators and replay viewers get their own HUD layout, edited like the player HUD:
- one player list per team, with name, suit, three vital bars, held weapon, speed and status;
- for replays, a timeline, play buttons and a speed control at the bottom.

Everything in it is clickable with the free cursor: a player row flies the camera to that player, and the timeline jumps.

## Decisions (developer 2026-09-29; planner where marked)

- The HUD is built from **new HUD layout element types** in a **separate spectator layout** (64 `spectator_element_<i>` lines in the hud domain). It is editable in the browser HUD tab like the player HUD.
- Planner decision: the **weapon symbol is a text badge** for now (no weapon icon art exists): the first three letters of the weapon family, upper case, plus the size letter when the weapon has one ("DIS M", "CHA L", "PIS"). It is always drawn **monospaced**, 5 fixed-width cells (developer, 2026-09-29), so the badges line up in a column whatever the HUD font. Icons are a follow-up.
- Planner decision: the **suit symbol** reuses the overview suit glyph (dot, one bar, two bars) in the team hue. The **flag status** reuses the overview flag symbol with the carried flag's team cloth. The **skull** is a new small vector glyph.
- Planner decision: a row click flies to the player in the current follow view (first person when not following), using R3's fly-to.
- Timeline, transport and speed dial draw only when there is playback state (replay; R6 adds live spooling). For a live spectator without R6 they are hidden.

## Scope

- In:
  1. `render/hud_layout`: element types `player_list` (with `team=`), `timeline`, `transport`, `speed_dial`.
  2. `render:spectator_hud_geometry` (new, pure): the row, bar, button and handle rectangles, shared by drawing and hit-testing, and `spectatorHudHit`.
  3. `render:spectator_row` (data leaf) and `ui:spectator_rows` (new, pure): `buildSpectatorRows` (one row per player, grouped by team, dead players included) and `weaponBadge`.
  4. `render/hud.cpp`: the drawers for the four types, plus the skull glyph.
  5. `HudState`: `spectator_rows`, `playback` (pointer to R2's `PlaybackView`), and which layout is active.
  6. Config: `spectator_element_1..64` (hud domain) with the default spectator layout below.
  7. The browser HUD tab switches between the player layout and the spectator layout (the preview draws the new types as labelled boxes).
  8. `main.cpp`:
     - uses the spectator layout while watching or in a replay;
     - a left click is hit-tested against the spectator HUD first, then R3's top-view pick;
     - row → `flyToAgent`; timeline click and drag → `PlaybackCommand::k_jump_to`; transport buttons → jumps and pause; speed dial → faster, slower, reset.
- Out:
  - Weapon icon art, and per-player stats columns beyond the draft's list (kills and score stay on Tab).
  - Event marks on the timeline (kills, caps; follow-up).
  - The live-spectator timeline (R6 provides its `PlaybackView`, and these elements then draw unchanged).
  - Drag-and-drop editing of the spectator layout in game.

## Current state

- `render/hud_layout.hpp`:
  - `HudElementType` (panel … eventlog, 18 types); `HudElement` fields, e.g. `team_border` (panel/minimap/score/compass);
  - `parseHudElement`/`serializeHudElement` (round-trip identity), `parseHudLayout(std::array<std::string, 64>)`, `resolveHudRect`.
- `render/hud.hpp` `drawHudLayout(hud_state, w, h)`:
  - draws each element on ImGui draw lists under gates (`gameplay_hud`, `aim_hud`, `world_hud`);
  - `drawOverviewAgentSymbol` / `overviewSuitGlyph` and `drawOverviewFlagSymbol` exist;
  - `render/speed_unit.hpp` `speedInUnit(mm_per_s, unit)`, `HudState::speed_unit`.
- `render/view_state.hpp` `HudState` (snapshot of the followed agent, layout pointer, `match`, `flags`, `speed_unit`, …); `app/hud_state.hpp` `buildHudState(HudStateInput)` builds it.
- Config: `config/game_config.hpp` `hud_element_1..64` (hud domain, `game_config_fields.cpp:177-208`); the running game re-reads the active `.hud.cfg` about once a second and keeps the last good layout.
- Browser: `serve/config_server.cpp` HUD tab (225+) edits one text row per `hud_element_N` and previews boxes at 1920×1080 (`hudElementsFromValues`, `renderHudPreview`).
- Suit maxima: the suit tables in `//unbound/common/suit` (armor, shield, energy maxima per suit), used by today's `bar` element.
- R2: `SessionView::replay_playback` (`PlaybackView{active, start_ns, end_ns, position_ns, percent, paused, viewer}`), `PlaybackCommand` into `runReplayThread`. R3: `SpectatorCamera`, free cursor, `cursorRay`.

## Design

### Grammar additions (`parseHudElement`)

- **Types:** `player_list`, `timeline`, `transport`, `speed_dial`. All four require `size=`.
- **`team=<n>`:** required on `player_list` ("missing required key: team"), an integer 0..`k_max_teams` ("team must be 0..<k_max_teams>"). `0` lists every player (teamless modes). It is "unknown key: team" on every other type.
- **`team_border=0|1`:** also accepted on `player_list`. When set, the block's border takes the hue of the list's team (not the local team, unlike the other types; for team 0, `k_no_team_hue`).
- **Round trip:** `serializeHudElement` emits `team=` right after `size=` for `player_list`, and identity holds.

### Rows (`buildSpectatorRows`, pure, `ui`)

One `SpectatorRow` per player known to the stats rows (`present` ones) or present as an agent:

| Field | Source |
|---|---|
| `agent_id`, `team` | stats row team, else the agent's `team_id` |
| `name` | roster name, else stats name, else the derived bot name (same rule as the scoreboard) |
| `suit` | the agent's suit, else the last known one from the previous rows, else light |
| `health`, `shield`, `energy` | fractions in [0, 1] of the suit maxima; 0 when dead |
| `weapon` | the held weapon (`currentWeapon(agent)`), `k_none` when dead |
| `speed_mm_s` | horizontal-plus-vertical speed magnitude, 0 when dead |
| `status` | `k_dead` (no living body), `k_flag` (carries a flag; `flag_team` = that flag's team), else `k_none` |
| `followed` | equals the camera's follow target |

Ordered by team, then by agent id. Spectators (team `k_spectator_team`) are excluded.

### Geometry (`render:spectator_hud_geometry`, pure; drawing and hit-testing use the same functions)

- **`player_list` rect:**
  - title bar of one text line (the team name "TEAM <n>", or "PLAYERS" for team 0), then one row per matching row, row height = `font_px × 1.6`;
  - rows beyond the rect's height are not drawn;
  - within a row, left to right: suit glyph (square, row height); name (the remaining width after the fixed parts, clipped); three stacked thin bars (health, shield, energy, 20 % of the width); weapon badge (`k_weapon_badge_cells` monospace cells); speed as `%3d` in 3 monospace cells in the configured unit, clamped to 999; status glyph (square, row height).
- **`timeline`:** a horizontal bar filling the rect's middle third; the played part filled; a handle at `(position − start) / (end − start)`; `m:ss` of position left and of the duration right.
- **`transport`:** five equal square buttons centred in the rect: ⏮ −30 s, −5 s, play/pause, +5 s, ⏭ +30 s.
- **`speed_dial`:** three regions: "−" button, the percent label (a click resets), "+" button.

`spectatorHudHit(layout, hud_state, w, h, x, y)` returns the action of the topmost enabled element under the point, in layout order from last to first: `{k_follow, agent_id}`, `{k_seek, recording ns}`, `{k_jump_by, ns}`, `{k_toggle_pause}`, `{k_faster}`, `{k_slower}`, `{k_reset_speed}`. It returns nullopt elsewhere, and for playback elements when `hud_state.playback` is null or inactive.

### Drawing (`drawHudLayout`)

- `player_list` draws while `hud_state.spectator_rows` is non-null. The block background is `bg` and the border `border`/`team_border`. The followed row is highlighted by a 1 px white outline. Dead rows are dimmed to 50 % alpha.
- Bar colours are the natural colours of today's `bar` element.
- **Monospaced text:** the weapon badge and the speed digits are drawn with `drawMonospaced`. Each character is centred in its own cell of width `monospaceCellWidth(font_px)` (the width of "M" at that size), so they line up in columns even if the HUD font is proportional. The badge always occupies `k_weapon_badge_cells` (5) cells, left-aligned and padded with blanks; the speed always occupies 3 cells, right-aligned.
- The skull glyph (`drawSkullSymbol`): a circle with two eye holes and a jaw bar, white on the row.
- `timeline`, `transport` and `speed_dial` draw only while `hud_state.playback` is non-null and active. The play/pause glyph shows the action a click takes (▶ while paused).

### Which layout, and the default spectator layout

`HudState::layout` points at the spectator layout while watching (`usesSpectatorCameras`) or in a replay; otherwise the player layout. Both are parsed and re-read like today. Default `spectator_element_*` lines:

```
type=score name=score anchor=top offset=0,12 size=520,40
type=player_list name=team1 anchor=left pivot=left offset=12,0 size=380,420 team=1 bg=#00000080 border=2 team_border=1
type=player_list name=team2 anchor=right pivot=right offset=-12,0 size=380,420 team=2 bg=#00000080 border=2 team_border=1
type=eventlog name=eventlog anchor=top-right offset=-12,60 size=420,200
type=chat name=chat anchor=bottom-left offset=16,-140 size=520,200
type=minimap name=minimap anchor=top-left offset=12,12 size=220,220
type=bar name=health anchor=bottom offset=-160,-110 size=100,10 stat=health
type=bar name=shield anchor=bottom offset=0,-110 size=100,10 stat=shield
type=bar name=energy anchor=bottom offset=160,-110 size=100,10 stat=energy
type=speed_dial name=speed anchor=bottom offset=260,-58 size=150,32
type=transport name=transport anchor=bottom offset=0,-58 size=240,36
type=timeline name=timeline anchor=bottom offset=0,-12 size=900,28
```

- There is no `compass`, `keymap` or `bar stat=speed` (draft: disabled by default).
- The three vital bars show the followed player's HUD (draft: "getting their hud"). They draw only while following, through the existing `gameplay_hud` gate.
- The coder may adjust offsets so nothing overlaps at 1280×720 and 1920×1080. That is acceptance criterion 8, and the offsets above are a starting point, not a contract.

### Input (`main.cpp`)

- Left mouse down while spectating or in a replay, with the cursor free and not over an ImGui window: `spectatorHudHit`. On a hit:
  - `k_follow` → `camera.flyToAgent(id, current follow view or first person)`;
  - `k_seek` → `PlaybackCommand{k_jump_to, ns}` (in live mode without playback, never hit);
  - the others → their `PlaybackCommand`s.
- While the button stays down after a `k_seek`, every frame the cursor's timeline position changes sends another `k_jump_to` (scrubbing).
- A miss falls through to R3's top-view pick.

### Browser HUD tab

A two-button switch "player HUD" / "spectator HUD" above the rows chooses which 64 keys the rows edit and the preview shows. The preview's generic box drawing covers the new sized types, labelled by `name=`, or by the type when there is no name. The server-side validation of a hud domain save runs `parseHudLayout` on both 64-line sets, so errors in either are reported per line, as today.

### Dependencies

- **The row data type is a render leaf.** `render/spectator_row.hpp` (`render:spectator_row`, deps `common` only) holds `SpectatorRow`/`SpectatorStatus`, because `HudState` (in `render:api`) points at rows and `ui -> render:api` already exists. A `ui` type there would close a cycle.
- `ui:spectator_rows` (`buildSpectatorRows`, `weaponBadge`) → `render:spectator_row`, `render:api` (roster and score tags), `physics:types`, `common`.
- `render:spectator_hud_geometry` → `render:hud_layout`, `render:speed_unit`, `render:spectator_row`.
- `render:api` → `render:spectator_row`; `render:hud` → `render:spectator_hud_geometry`.
- New rules: `render:spectator_row -> common`, `render:api -> render:spectator_row`, `render:spectator_hud_geometry -> render:hud_layout`, `render:spectator_hud_geometry -> render:speed_unit`, `render:spectator_hud_geometry -> render:spectator_row`, `render:hud -> render:spectator_hud_geometry`, `ui -> render:spectator_row`.
- No cycle: nothing under render depends on `ui:spectator_rows`.

### Public API sketch

```cpp
// src/unbound/render/hud_layout.hpp  (changes)
// HudElementType gains: k_player_list, k_timeline, k_transport, k_speed_dial (appended).
// HudElement gains:
    /// \brief `player_list` only: 0 = every player, else the team listed (1..k_max_teams).
    std::uint8_t team = 0;
// parseHudElement's \detail gains: "`player_list`, `timeline`, `transport` and `speed_dial` require
//   `size=`; `player_list` requires `team=<0..k_max_teams>` (errors "missing required key: team",
//   "team must be 0..<k_max_teams>") and accepts `team_border=0|1`; `team=` on any other type is
//   \"unknown key: team\"." serializeHudElement emits `team=` right after `size=` for player_list.
```

```cpp
// src/unbound/render/spectator_row.hpp  (//src/unbound/render:spectator_row, leaf, deps common)
namespace unbound::render {
enum class SpectatorStatus : std::uint8_t { k_none, k_dead, k_flag };
/// \brief One player-list line, already resolved (ui::buildSpectatorRows builds it).
struct SpectatorRow {
    std::uint64_t agent_id = 0;
    std::uint8_t team = 0;
    std::string name;
    suit::SuitType suit = suit::SuitType::k_light;
    float health = 0.0f, shield = 0.0f, energy = 0.0f;  ///< fractions of the suit maxima, [0, 1]
    weapon::WeaponType weapon = weapon::WeaponType::k_none;
    double speed_mm_s = 0.0;
    SpectatorStatus status = SpectatorStatus::k_none;
    std::uint8_t flag_team = 0;  ///< k_flag only
    bool followed = false;
};
}

// src/unbound/ui/spectator_rows.hpp  (//src/unbound/ui:spectator_rows)
namespace unbound::ui {
using render::SpectatorRow;
using render::SpectatorStatus;
/// \brief The spectator list rows (see PLAN-spectator-hud "Rows").
/// \detail One row per present stats row and per agent not in the stats (union by agent id), minus
///   spectators; sorted by team, then agent id. A present stats row without a living agent is
///   `k_dead` with zero vitals, zero speed and `k_none` weapon; an agent carrying a flag
///   (`flags[i]` carried by it) is `k_flag` with that flag's team; `name` is the roster name, else
///   the stats name, else `botDisplayName(suit)` (`unbound/game/bot_name.hpp`); `followed` is `agent_id == followed`. `previous` supplies
///   the suit of a dead player no longer in `agents` (same id); else light.
[[nodiscard]] std::vector<SpectatorRow> buildSpectatorRows(
    std::vector<PlayerState> const& agents, std::vector<PlayerTag> const& roster,
    std::vector<PlayerScore> const& stats, std::vector<FlagState> const& flags,
    std::optional<std::uint64_t> followed, std::vector<SpectatorRow> const& previous);
/// \brief First three letters of `weapon::describe(w).family` in upper case, then " S"/" M"/" L"
///   when the weapon has a size class; "" for k_none; the family's own letters when it is shorter
///   than three.
[[nodiscard]] std::string weaponBadge(weapon::WeaponType w);
}
```

```cpp
// src/unbound/render/spectator_hud_geometry.hpp  (//src/unbound/render:spectator_hud_geometry)
namespace unbound::render {
struct RowLayout {
    HudRect row, suit, name, health, shield, energy, weapon, speed, status;
};
/// \brief The rows of a player_list at `rect`: a title band of `font_px * 1.6`, then consecutive
///   rows of that height for `row_count` rows, only those fully inside `rect`; parts as in
///   PLAN-spectator-hud "Geometry" (bars stacked in 20 % of the width).
[[nodiscard]] std::vector<RowLayout> playerListRows(HudRect const& rect, float font_px,
                                                    std::size_t row_count);
/// \brief The timeline's bar (the rect's middle third) and handle centre x for `fraction` clamped
///   to [0, 1]; `fractionAt(x)` is the inverse, clamped.
struct TimelineLayout {
    HudRect bar;
    float handle_x = 0.0f;
    [[nodiscard]] double fractionAt(float x) const;
};
[[nodiscard]] TimelineLayout timelineLayout(HudRect const& rect, double fraction);
/// \brief Five square buttons (side = min(rect.h, rect.w / 5)), centred, left to right:
///   -30 s, -5 s, play/pause, +5 s, +30 s.
[[nodiscard]] std::array<HudRect, 5> transportButtons(HudRect const& rect);
/// \brief The speed dial's minus button, label and plus button (squares of side rect.h at the ends,
///   the label between).
[[nodiscard]] std::array<HudRect, 3> speedDialParts(HudRect const& rect);

enum class SpectatorHudActionKind : std::uint8_t {
    k_follow, k_seek, k_jump_by, k_toggle_pause, k_faster, k_slower, k_reset_speed,
};
struct SpectatorHudAction {
    SpectatorHudActionKind kind = SpectatorHudActionKind::k_follow;
    std::uint64_t agent_id = 0;  ///< k_follow
    std::int64_t ns = 0;         ///< k_seek: recording time; k_jump_by: signed delta
};
/// \brief The action under (x, y): the enabled spectator element latest in `layout` whose part
///   contains the point (see PLAN-spectator-hud "Geometry"); a player_list row gives k_follow of
///   its row's agent (rows filtered by the element's team, 0 = all, in `hud_state.spectator_rows`
///   order); timeline -> k_seek of start + fraction*(end - start); transport -> k_jump_by
///   -30 s / -5 s / +5 s / +30 s or k_toggle_pause; speed dial -> k_slower / k_reset_speed /
///   k_faster. Timeline, transport and speed dial only while `hud_state.playback` is non-null and
///   active. nullopt otherwise.
/// \pre w > 0 && h > 0.
[[nodiscard]] std::optional<SpectatorHudAction> spectatorHudHit(HudLayout const& layout,
                                                                HudState const& hud_state, int w,
                                                                int h, float x, float y);
}
```

```cpp
// src/unbound/render/view_state.hpp  HudState gains:
    std::vector<render::SpectatorRow> const* spectator_rows = nullptr;  ///< null: player lists draw nothing
    PlaybackView const* playback = nullptr;  ///< null or inactive: timeline/transport/speed dial draw nothing
// PlaybackView moves from app/session_view.hpp (R2) to render/view_state.hpp so render can name it
// (session_view.hpp includes it); its fields are unchanged.
// src/unbound/render/hud.hpp gains:
/// \brief A skull glyph centred at `center`, `size_px` across, in `color`.
void drawSkullSymbol(ImDrawList* draw_list, ImVec2 center, float size_px, ImU32 color);
/// \brief Draws `text` one character per cell of `monospaceCellWidth(font_px)`, each character
///   centred in its cell, starting at `top_left`; `cells` cells are used (text longer than `cells`
///   is cut, shorter text leaves blank cells at the end).
void drawMonospaced(ImDrawList* draw_list, ImVec2 top_left, float font_px, std::string_view text,
                    std::size_t cells, ImU32 color);

// src/unbound/render/spectator_hud_geometry.hpp gains (pure, no ImGui):
/// \brief Characters the weapon badge occupies ("DIS M").
inline constexpr std::size_t k_weapon_badge_cells = 5;
/// \brief The x offsets of `cells` monospace cells of width `cell_w` starting at `x`: cell i at
///   x + i * cell_w. Pure.
[[nodiscard]] std::vector<float> monospaceCellXs(float x, float cell_w, std::size_t cells);
```

## Acceptance criteria

1. Build, tests, `unused_deps.py --check`, `dependency-graph.sh --check` green with only the seven new rules named in Design.
2. The grammar accepts and round-trips the four types and `team=`, and rejects the stated errors with the stated messages.
3. A live spectator and a replay viewer see the default spectator layout; a player sees the player layout. Editing either file changes only that layout (re-read within a second).
4. Each row shows, for every suit (light, medium, heavy) and every held weapon: name, suit glyph, three bars matching the player's vitals, weapon badge (monospaced; the badges and the speed digits of all rows line up in columns), speed in the configured unit (km/h, m/s, mph as configured) as three digits clamped at 999, and the status glyph (skull when dead, the carried flag's colour when carrying).
5. Rows are grouped by team with the team-hued border. A teamless mode lists everyone in a `team=0` list, or in each list that asks for team 0.
6. Clicking a row flies to that player (R3). Clicking or dragging the timeline jumps and scrubs. Each transport button and each speed-dial part does its action. Clicks outside the HUD still reach R3's top-view pick.
7. Timeline, transport and speed dial are hidden for a live spectator (until R6) and shown in replays.
8. At 1280×720 and 1920×1080 the default spectator layout has no overlapping elements and every row is readable with 8 players per team.
9. The browser HUD tab edits both layouts; saving a broken spectator line reports its line.

## Test contract

- **Grammar**: parse and serialize each new type, with and without `name`/`bg`/`border`/`team_border`. `team=` absent, 0, `k_max_teams`, `k_max_teams + 1`, non-integer, and on a `panel` (unknown key). `size=` missing on each new type. Round-trip identity.
- **`buildSpectatorRows`**:
  - a living agent row (fractions against its suit's maxima, weapon, speed magnitude);
  - a present stats row without an agent → dead row, with the suit from `previous`;
  - flag carrier → `k_flag` with that flag's team;
  - spectators excluded;
  - order by team then id;
  - name fallbacks (roster, then stats, then bot name);
  - `followed`;
  - a non-present stats row is not listed.
  - Fractions are compared to the suit table values, never to literals.
- **`monospaceCellXs`**: equal spacing, first at `x`, count `cells`, 0 cells → empty. `RowLayout.weapon` is at least `k_weapon_badge_cells` cells wide and `RowLayout.speed` at least 3, for a cell width taken from the font size.
- **`weaponBadge`**: every `WeaponType` gives either "" (only `k_none`) or 3 upper-case letters optionally followed by a space and S/M/L, so it never exceeds `k_weapon_badge_cells`; the size letter matches the weapon's size class; two weapons of the same family and size give the same badge.
- **Geometry**:
  - `playerListRows` rows are consecutive, of equal height, inside the rect; the count is capped by height;
  - the parts do not overlap and lie inside the row;
  - `timelineLayout` handle at fraction 0 and 1 is at the bar ends; `fractionAt` inverts and clamps;
  - `transportButtons` are equal squares, centred, in order;
  - `speedDialParts` squares are at the ends.
- **`spectatorHudHit`**:
  - a row centre → `k_follow` of that row's agent, respecting the element's team filter;
  - the timeline at 0 %, 50 %, 100 % → start, midpoint, end;
  - each transport button and each dial part;
  - playback absent or inactive → nullopt for the playback elements, player rows still hit;
  - a disabled element is not hit;
  - overlapping elements → the later one wins;
  - outside every element → nullopt.
- **Do not test:** colours, pixel positions of the default layout, the browser JS, glyph shapes.

## Playtest steps

1. Spectate a 4v4 bot match (F8). Left and right lists show each team, with a team-coloured border. Names, suit glyphs, bars moving with damage, weapon badges, and speed changing as they ski; a skull while dead; a coloured flag on the carrier.
2. Click a player: the camera glides into their first person, and the bottom bars show their health, shield and energy.
3. In a replay: the timeline at the bottom with the time, and the buttons above it. Click the middle of the timeline: the replay jumps to half time. Drag the handle: it scrubs. Click play/pause, ±5 s, ±30 s, and the speed −/label/+.
4. At 720p and 1080p nothing overlaps; with 8 players per team every row is readable.
5. In the browser HUD tab, switch to "spectator HUD", move the timeline, save: the game shows it moved within a second.
6. Are the weapon badges readable enough, or do you want icons now (follow-up)?

## Sequencing

1. Grammar additions + tests (`render/hud_layout.*`; the browser preview keeps working, since unknown types were already boxes).
2. `render:spectator_row` (data leaf) and `ui:spectator_rows` + tests.
3. `render:spectator_hud_geometry` + `spectatorHudHit` + tests; dependency rules.
4. `HudState` fields, move `PlaybackView`, the drawers and `drawSkullSymbol`.
5. Config `spectator_element_*` with defaults; layout selection in `main.cpp`/`hud_state`.
6. `main.cpp` click handling and scrubbing.
7. Browser HUD tab switch.

Steps 5–6 touch `main.cpp` and config, so they must not run in parallel with R2 step 8 or R3 steps 4–5.

## Open questions

(none)

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where real.
- [x] Every number has a source (layout offsets are a starting point, bounded by acceptance 8; row height 1.6 × font and bar share 20 % are engineering choices for readability).
- [x] Seven new edges named; the row type is a render leaf so `HudState` does not reach `ui`; no cycle.
- [x] No simulation change.
- [x] Acceptance and test contract cover every In line.
- [x] Open questions empty.
