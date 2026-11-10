# PLAN-eventlog-lines: short event-log lines with arrow, skull and flag symbols

Status: ready (start only after PLAN-event-distances and PLAN-hud-seed-sync have landed on `main`)
Pair: normal
Backlog source: docs/backlog/update-hud.md ("event log messages shorter/smaller")
Concept sources: guidance/unbound - hud.csv has no event-log row; the shapes are the draft's lines "(midair over n m) who --WEAPON-> whom (skull)", "who cratered (skull)", "who k'ed out (skull)", "(with n kph/over n m) who grabbed/caught/returned [FLAG] (flagsymbol?)", "since the text is right-aligned, the symbols should line up, the optional/bonus text is in front so if it is clipped ... only bonus stuff is lost". No deviation or under-playtest file applies.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

Event-log lines become short enough to read in a fight: names, a drawn arrow carrying the weapon's name, a skull or flag symbol in a fixed right-hand column, and the optional figures (midair distance, grab speed, pass or return distance) in front where clipping removes them first.
The log's font drops to the HUD caption size so eight lines fit the corner box with room to spare.

## Scope

- In:
  - `ui/event_log.hpp`: new segment shapes for every kind it prints (table in Design).
  - A glyph vocabulary (`render/feed_glyph.hpp`) carried by `ui::TextSegment` and `HudTextSegment`, measured and drawn by `render/hud.cpp`.
  - `font=13` on the `eventlog` element in `configs/default.hud.cfg`, `defaultHudLines()` and `GameConfig`'s copy.
  - The scene viewer's `--match` event log staged through `ui::eventLogFrom`.
- Out:
  - The centre announcement feed (`ui/flag_announcement.hpp`) keeps its sentences and `flagWordSegment`.
  - Colour collisions between names, weapon tints, flag tints and tone colours (issue 26-09-15-02) and the fade and ordering items of issue 26-09-15-01 stay open; this plan changes no colour rule.
  - Short weapon tags: the tag is `weapon::displayName` (developer decision). A tag column in the weapon table is a follow-up for the developer.
  - The spectator layout's event log keeps its font.

## Current state

- `src/unbound/ui/event_log.hpp`: `TextSegment {text, agent, tint, tint_value}`, `flagWordSegment`, `EventLogLine`, `EventActors`, `killWeaponName`, `eventLogLineFor` (sentences such as "[other] killed [subject] with Disc Launcher S", "[subject] k-ed out", "[subject] grabbed the flag with 112 kph"), `eventLogAlpha`. `ui/flag_announcement.hpp` uses the same `TextSegment`.
- `src/unbound/ui/session_derivations.cpp`: `eventLogFrom` resolves names and calls `eventLogLineFor`; `toHudSegments` turns `TextSegment`s into `HudTextSegment {text, color, outline}` (`render/view_state.hpp`, target `render:api`).
- `src/unbound/render/hud.cpp`: `segmentsWidth` and `drawTextSegments` (line 1542, 1559) handle text only; `drawEventLogElement` (line 1828) right-aligns each line inside `eventLogPlateRect` and clips at the element's left edge; `drawSkullSymbol` and `drawOverviewFlagSymbol` exist (declared in `render/hud.hpp`).
- After PLAN-event-distances: `MatchEventData::distance_mm` (k_kill midair flight, k_flag_taken detail 2 pass, k_flag_returned detail 0/2 distance from the stand; 0 = none) and `k_kill_detail_crater`.
- After PLAN-hud-seed-sync: the `eventlog` line `type=eventlog name=eventlog anchor=top-right offset=-8,8 size=396,208` is identical in `configs/default.hud.cfg`, `defaultHudLines()` and `game_config.hpp`, pinned equal by tests. Font is the grammar default 16; line pitch is `font_px + k_event_log_line_gap_px` (6).
- `tools/scene_viewer/scene_viewer.cpp` (line 477) hand-builds seven `HudAnnouncement` lines for `--match`.
- `docs/PLAYTEST.md` P-HUD-36 describes the old "killed ... with Sword" wording.

## Design

Modules: `render` (new leaf, `api` data, `hud` drawing), `ui`, `tools/scene_viewer`, plus three copies of one config line. New edge: `ui:event_log` -> `render:feed_glyph` (package edge `ui -> render` exists).

### Glyphs

`render/feed_glyph.hpp` (target `//src/unbound/render:feed_glyph`, no deps) holds the enum and its widths. A glyph segment has empty `text`; its colour is the segment's tint (weapon or team) or, untinted, the line's tone colour; its alpha is the line's.
Drawing, with the segment's box `font_px` high starting at `(x, y)` and `w = feedGlyphWidth`:
- shaft: a 1.5 px horizontal line across the whole width at `y + font_px / 2`.
- head: the same line to `x + w - font_px / 2`, then a filled triangle `font_px / 2` long and `font_px / 2` high pointing right, its tip at `x + w`.
- skull: `drawSkullSymbol` centred at `(x + w - font_px / 2, y + font_px / 2)`, size `font_px`.
- flag: `drawOverviewFlagSymbol`, filled, pole base at `(x + w - 0.8 * font_px, y + font_px)`, height `0.9 * font_px`, scale 1.
- blank: nothing.

### Lines

N m = `llround(distance_mm / 1000.0)`; a distance counts as shown when N >= 1. Speed text is today's (`speedInUnit`, rounded, a space, `speedUnitCaption`). `[name]` is a name segment with its agent id; TAG(w) is today's weapon segment (`killWeaponName(detail)`, tinted `k_weapon` for a weapon byte); FLAG(t) is `flagTagSegment(t)`. Every space shown is part of the neighbouring text segment as written.

| Event | Segments, left to right |
|---|---|
| kill, other != subject, detail a weapon byte or `k_kill_detail_melee` | bonus, `[other]`, `" "`, shaft, `" " + TAG + " "`, head, `" "`, `[subject]`, skull. Shaft and head carry the TAG's tint. Bonus: `"(midair N m) "` when `value == k_kill_value_midair` and the distance is shown, `"(midair) "` when midair without one, else no segment. |
| kill, detail `k_kill_detail_collision`, other != subject | `[other]`, `" "`, shaft, `" ram "`, head, `" "`, `[subject]`, skull; untinted. |
| kill, detail `k_kill_detail_crater` | `[subject]`, `" cratered"`, skull |
| kill, any other self-kill (`subject == other`) or detail `k_kill_detail_environment` | `[subject]`, `" k'ed out"`, skull |
| flag taken, detail 0 / 1 / 2 | bonus, `[subject]`, `" grabbed "` / `" picked up "` / `" caught "`, FLAG, flag. Bonus: detail 2 with a shown distance `"(N m) "`, otherwise `"(<speed text>) "`. |
| flag returned, detail 0 / 2 | bonus, `[subject]`, `" returned "` / `" intercepted "`, FLAG, flag. Bonus `"(N m) "` when shown, else none. |
| flag returned, detail 1 | FLAG, `" returned"`, flag |
| flag captured; dropped detail 0 / 1 | `[subject]`, `" captured "`; `" dropped "` / `" threw "`, FLAG, flag |
| player joined / left | `[subject]`, `" connected"` / `" left"`, blank |
| team joined | `[subject]`, `" joined " + flag_team_name` or `" spectating"`, blank |

The flag glyph is tinted `k_team` with the flag's team. Tones are exactly today's. Because every line ends in one glyph of the same width and lines are right-aligned, the symbols form one column and the bonus is the first thing the left clip removes.

### Font

The `eventlog` line gets `font=13` (the HUD caption size, `k_hud_row_caption_font_px`; developer decision) in all three copies; pitch 19 px, eight lines 152 px of the 208 px box.

### Scene viewer

`--match` stages its event log by calling `ui::eventLogFrom` on scripted `MatchEventTag`s with the scene's roster names (ego and the first two `--agent`s; fewer agents: fewer lines), newest first: a midair kill with distance, a plain kill, a ram, a crater, a k'ed-out, a grab with speed, a catch with distance, a return with distance. Update the `--match` Doxygen in `scene_script.hpp` to that list.

### Public API sketch

```cpp
// src/unbound/render/feed_glyph.hpp

/// \brief A drawn symbol a feed line segment can be instead of text.
enum class FeedGlyph : std::uint8_t {
    k_none,         ///< a text segment
    k_arrow_shaft,  ///< the arrow's tail, left of a kill line's weapon tag
    k_arrow_head,   ///< the arrow's line and head, right of the tag
    k_skull,
    k_flag,
    k_blank,        ///< an empty cell as wide as k_skull and k_flag
};

/// \brief The width, in px, a glyph segment takes in a line drawn at `font_px`: 0 for k_none,
///   `font_px` for k_arrow_shaft and k_arrow_head, `1.25 * font_px` for k_skull, k_flag and
///   k_blank (a quarter font of lead, then the symbol). Pure.
/// \pre font_px > 0.
[[nodiscard]] constexpr float feedGlyphWidth(FeedGlyph glyph, float font_px);
```

```cpp
// src/unbound/ui/event_log.hpp

struct TextSegment {
    std::string text;
    std::uint64_t agent = 0;
    SegmentTint tint = SegmentTint::k_none;
    std::uint8_t tint_value = 0;
    /// Not k_none: the segment is this symbol, `text` is empty, `agent` is 0, and `tint` colours
    /// the symbol.
    render::FeedGlyph glyph = render::FeedGlyph::k_none;
};

/// \brief The event log's name for `team`'s flag: text "[" + the team's display name
///   (world/team_palette.hpp teamDisplayName) in ASCII upper case + " FLAG]", e.g.
///   "[DEEP FLAG]", "[TEAM 3 FLAG]"; tinted `SegmentTint::k_team` with `tint_value = team`; no
///   agent, no glyph. Pure.
[[nodiscard]] TextSegment flagTagSegment(std::uint8_t team);

/// \brief The event-log line `event` shows a viewer on `viewer_team` (with stable id
///   `viewer_agent`), or nullopt for the round-taxonomy kinds (0-4), k_overtime, k_map_end and
///   k_countdown.
/// \detail <the Lines table above, row by row, as prose: segment order, exact texts, which
///   segments are glyphs, the bonus rules with N = llround(distance_mm / 1000.0) shown when
///   N >= 1, the speed text, the tints>. The last segment of every line is a glyph of
///   k_skull, k_flag or k_blank. Tones: <today's tone rules, word for word>. `killWeaponName`
///   is unchanged. Unknown detail values read as today (a flag detail outside its list as 0).
[[nodiscard]] std::optional<EventLogLine> eventLogLineFor(MatchEventData const& event,
                                                          std::uint64_t viewer_agent,
                                                          std::uint8_t viewer_team,
                                                          EventActors const& actors,
                                                          render::SpeedUnit speed_unit);
```

The coder writes the `\detail` out in full from the table; the tester pins shapes from that Doxygen.

```cpp
// src/unbound/render/view_state.hpp

struct HudTextSegment {
    std::string text;
    std::optional<SegmentColor> color;
    std::optional<SegmentColor> outline;
    /// Not k_none: draw this symbol in `color` (the line's tone colour when unset) instead of
    /// text; `text` is empty. Its width is feedGlyphWidth(glyph, the line's font).
    render::FeedGlyph glyph = render::FeedGlyph::k_none;
};
```

`render/hud.hpp`, the event-log paragraph: a line's width is the sum of its text segments' text widths and its glyph segments' `feedGlyphWidth`; glyphs draw as in "Glyphs" above.
`ui/session_derivations.hpp` `eventLogFrom`: "a glyph segment keeps its glyph and resolves its colour by its tint like a text segment".

### Blast radius

| Header | Target | Dependents |
|---|---|---|
| `render/view_state.hpp` | `//src/unbound/render:api` | 185 |
| `ui/event_log.hpp` | `//src/unbound/ui:event_log` | 16 |
| `render/feed_glyph.hpp` (new) | new leaf | `render:api`, `ui:event_log`, `render:hud` |
| `config/game_config.hpp` (one literal) | `//src/unbound/config:config` | 89 |

`view_state.hpp` is widely included: its one added member (and the new leaf it includes) is step 1, alone.
Size: about 12 files, modules `render`, `ui`, `tools/scene_viewer` (plus one literal in `config`), about 90 coder turns.

### Derived data

- The three copies of the `eventlog` line: in scope, kept equal.
- `scene_script.hpp`'s `--match` Doxygen and any canned scene's header comment that quotes the old lines: in scope.
- `docs/PLAYTEST.md` P-HUD-36 is superseded by P-HUD-40 below (orchestrator).
- No wire, snapshot, replay or kernel change.

## Acceptance criteria

- For every `MatchEventKind` the log prints and every detail value of the Lines table, `eventLogLineFor` returns exactly the table's segments; no line contains "killed", "with ", "the " or "k-ed out".
- Every returned line's last segment is a glyph of k_skull, k_flag or k_blank, and those three have equal `feedGlyphWidth`.
- A midair kill with `distance_mm` 83 600 starts with "(midair 84 m) "; with 400 or 0 with "(midair) "; a non-midair kill has no bonus segment.
- A catch with a shown distance shows metres and no speed; a catch without one shows the speed; a timer return has no name and no bonus.
- Tones for every line equal those before this plan for the same event and viewer.
- The `eventlog` line carries `font=13` in `configs/default.hud.cfg`, `defaultHudLines()` and `GameConfig{}`, and the three are equal.
- `tools/scene_viewer/scenes/match_b_shootout_strip.sh` (1280x720 and 1920x1080, `--match`, `--hud configs/default.hud.cfg`) shows the staged log: skulls and flags in one right-aligned column, the arrow running through the weapon name in the weapon's colour, the long 32-byte names clipping the bonus text first, and no line outside the log's box.
- `ui/flag_announcement.hpp`'s lines are unchanged.

## Test contract

- `feedGlyphWidth`: each enumerator at two font sizes; the three end-cell glyphs equal; k_none 0. `font_px <= 0` is a precondition violation, not tested.
- `flagTagSegment`: teams 0, 1, 2, a numbered team above 2, the spectator sentinel (text from `teamDisplayName`, upper-cased); tint and value; assert through `teamDisplayName`, not literals.
- `eventLogLineFor`, per row of the table: segment count and order, which are glyphs, name segments' agent ids, tints and tint values, the fixed words; classes for the bonus: no midair, midair with `distance_mm` 0, 499, 500, 1 499, 1 500 and a large value (N by the rounding rule); catch with and without a shown distance; return detail 0, 1, 2 with and without distance; speed text in each `SpeedUnit` through `speedInUnit` and `speedUnitCaption`; weapon tag text through `killWeaponName`; a melee weapon byte, `k_kill_detail_melee`, collision, crater, environment, a self-kill with a weapon byte; every non-printing kind gives nullopt; tones for viewer on the killer's team, the victim's team, a third team, team 0.
- The last-segment rule over every printing kind.
- `eventLogFrom`: glyph segments survive with their tint colour; a name keeps its colour and outline; at most `k_event_log_max_visible` lines.
- Shipped file: the `eventlog` element's font equals `k_hud_row_caption_font_px`; eight lines at that pitch fit its height.
- Smoke: `eventLogFrom` over one midair kill, one crater and one catch for a viewer on team 1 yields three lines, newest first, each ending in the expected glyph.
- Must not be tested: glyph drawing geometry (line thickness, triangle size, symbol offsets), the 1.25 and 1.0 width factors as literals beyond the documented relations, pixel widths of text.

## Playtest steps

- P-HUD-40 Event log lines (`./play --host` ctf with one bot per team and a second client; 3D; 1280x720 then 1920x1080; unphotographed beyond the staged scene):
  - Kill the bot with a disc on the ground, then in the air from a distance, then ram it, then with the sword. Correct: "you ──Disc Launcher S──▶ bot ☠", the midair one prefixed "(midair N m)" with a plausible distance, "ram" on the arrow, "Sword" in its colour; skulls in one column at the right edge. Wrong: old sentences, a skull column that wanders with name length, the arrow in the tone colour.
  - Jump off a height to die, then press K. Correct: "you cratered ☠", then "you k'ed out ☠".
  - Grab the enemy flag at speed, throw it to the second client who catches it, let the bot's flag be returned by touch. Correct: "(N kph) you grabbed [DEEP FLAG] ⚑", "(N m) mate caught [DEEP FLAG] ⚑", "(N m) you returned [CORE FLAG] ⚑"; flag symbols in the skull column, in the flag's colour.
  - Give both players 32-character names. Correct: only the bracketed figures in front are cut. Over-corrected: 13 px too small to read at arm's length at 1080p (note it; the font is one token in the hud file).

## Sequencing

1. `render/feed_glyph.hpp` with its BUILD target, and `HudTextSegment::glyph` in `view_state.hpp` (dep added). Whole tree rebuilds once; nothing uses it yet.
2. `render/hud.cpp` / `hud.hpp`: `segmentsWidth` and `drawTextSegments` handle glyph segments. Green; no glyph is produced yet.
3. `ui/event_log.hpp` (`TextSegment::glyph`, `flagTagSegment`, the new `eventLogLineFor` with its full Doxygen), `ui/BUILD.bazel` dep, `session_derivations.cpp`/`.hpp` (carry the glyph). From here the game shows the new lines.
4. `font=13` in `configs/default.hud.cfg`, `hud_layout.cpp` `defaultHudLines()` and `game_config.hpp`, one commit.
5. `tools/scene_viewer/scene_viewer.cpp` and `scene_script.hpp`: stage through `eventLogFrom`.

Not parallel with a plan that edits `view_state.hpp`, `hud.cpp` or the hud file (PLAN-vote-hud comes after).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where real; `eventLogLineFor`'s `\detail` is the Lines table, to be written out by the coder.
- [x] Every number has a source (font 13: developer; widths: engineering choice stated as relations).
- [x] Current state cited from code read for this plan; two entries describe the state after earlier plans and say so.
- [x] No probe: no geometry premise beyond symbol sizes, which the art-critic judges on the staged scene.
- [x] P-HUD-40 free after 38 and 39; issue IDs exist; the scene script uses `--at 0`; no "with tests".
- [x] New edge `ui -> render:feed_glyph` is inside the allowed `ui -> render` direction.
- [x] Blast radius filled in; the shared header is step 1.
- [x] No sim change.
- [x] Criteria and test contract cover every "In" line.
- [x] Open questions empty.
