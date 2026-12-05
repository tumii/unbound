# PLAN-replay-timeline-markers: highlight markers on the replay timeline

Status: ready
Pair: normal
Backlog source: developer, while watching the 12-02 replays: "even better: give the highlights (longest midair etc.) marker on the timeline in the replay, so we can find good plays easier." Marker kinds: "Midairs, caps, multi-kills, long passes"; rebuilt midairs as candidate markers ("use the candidate markers if we are still under the mark").
Concept sources: none (replay viewer UI).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

When a replay file plays (`./play --replay FILE`), its timeline shows one small tick per highlight that `replay::findHighlights` finds (`PLAN-replay-highlights-scan`, part 1).
- Exact highlights draw solid; rebuilt midair candidates draw hollow.
- Hovering a tick shows a label: kind, who, distance, and the time to seek to.

Finding a play in a 13-minute replay then takes one look instead of watching it through.
This is part 2 of 2; jump keys and click-to-marker are a follow-up (Out of scope).

## Scope

- In:
  - new leaf `render/timeline_marker.hpp` (`TimelineMarker`, `TimelineMarkerKind`, `markerUnderCursor`);
  - `PlaybackView::markers`;
  - the replay thread scans the file once and publishes the markers;
  - new `session/timeline_markers.hpp` (`timelineMarkersFor`, `timelineMarkerLabel`);
  - `drawTimelineElement` draws the ticks and the hover label.
- Out:
  - keys to jump to the next or previous marker, and click-to-marker (they need config, input and shell changes: `PLAN-replay-highlight-jumps`, follow-up);
  - markers on the live rewind buffer (`spectator_rewind_buffer`), whose file grows while watched;
  - captures (their HUD presets have no timeline);
  - the 2D backend's HUD (the timeline is drawn by the shared ImGui HUD, so it gets the markers too; nothing backend-specific is added).

## Current state

- `src/unbound/render/view_state.hpp:68-83` `struct PlaybackView` (target `//src/unbound/render:api`, rdeps 237):
  - fields `active`, `file_name`, `start_ns`, `end_ns`, `position_ns`, `percent`, `paused`, `viewer`, `live`, `at_live`, `speed_fraction`.
- `src/unbound/render/hud.cpp:2329-2361` `drawTimelineElement(PlaybackView const&, HudRect const&, HudElement const&)` (target `//src/unbound/render:hud`, rdeps 19):
  - backdrop;
  - `render::timelineLayout(rect, fraction)` (`spectator_hud_geometry.hpp`: bar = the rect's full width and its middle third; `handle_x`);
  - track, played fill, handle;
  - position clock left of the rect and duration right of it, text through `addTextWithHalo`.
- `src/unbound/session/replay_thread.hpp:55-56`, step 6: `setReplayPlayback({true, file_name, start, end, position, percent, paused, viewerAt(position)})` every iteration. `runReplayThread` owns the `replay::ReplayReader` (target `//src/unbound/session:replay_thread`, rdeps 8).
- `net/messages.hpp:640` `decodeRoster(datagram) -> std::vector<AgentIdentity>` (`agent_id`, `name`); `ReplayReader::convergentAt(t)` returns the latest roster datagram at or before t.
- Dependency rules: `session -> replay`, `session -> render:api` and `session -> net` exist; `render:api -> render:<leaf>` edges are listed per target (e.g. `render:api -> render:spectator_row`, `scripts/dependency_rules.txt:819`).
- `findHighlights` and `Highlight` come from `PLAN-replay-highlights-scan` (must be merged first).

## Design

### Data (render leaf)

New header-only target `//src/unbound/render:timeline_marker` (`timeline_marker.hpp`), no deps beyond the standard library:
- `TimelineMarkerKind`;
- `TimelineMarker { std::int64_t time_ns; std::int64_t start_ns; TimelineMarkerKind kind; bool exact; std::string label; }`;
- `markerUnderCursor`.

`view_state.hpp` includes it, and `PlaybackView` gains `std::shared_ptr<std::vector<TimelineMarker> const> markers;` (null = none). Rules: add `render:api -> render:timeline_marker`, `render:hud -> render:timeline_marker` and `session -> render:timeline_marker`.

### Building the markers (session)

New `src/unbound/session/timeline_markers.hpp/.cpp`, target `//src/unbound/session:timeline_markers`, deps `//src/unbound/replay:highlights` and `//src/unbound/render:timeline_marker`. The roster decode (`//src/unbound/net:messages`) stays in `replay_thread.cpp`, which builds the names map:
- `timelineMarkerLabel(highlight, names)` builds the label text (format in the API below);
- `timelineMarkersFor(highlights, names)` maps each highlight to a marker (kind by name, `exact`, times, label).
- Names: from the roster datagram `reader.convergentAt(reader.end())` (`decodeRoster`); an id the roster lacks prints as `#<id>`.

`runReplayThread`:
- before its loop, it calls `replay::findHighlights(reader)` once (probe: under 1 s for five 12–27-minute files together) and builds `std::make_shared<std::vector<TimelineMarker> const>(timelineMarkersFor(...))`;
- a throw from the scan is caught: no markers, and one line `[replay] <file>: highlights: <what>` on stdout;
- step 6 passes that pointer as `PlaybackView::markers` every iteration (the same pointer, no copy).
- `replay_thread.hpp`'s step 6 doc names the field.
- The live paths (`session_feed.cpp` `SpoolPublisher::publish`, `live_spool.cpp`) leave it null.

### Drawing (render:hud)

In `drawTimelineElement`, after the bar and before the handle, for each marker in `playback.markers` (when non-null):
- x = `layout.bar.x + clamp((time_ns − start_ns) / (end_ns − start_ns), 0, 1) × layout.bar.w`;
- a tick from `rect.y` to `layout.bar.y` (the rect's top third), 2 px wide (at least `max(2, rect.h × 0.06)`);
- colour by kind:

  | kind | colour (RGBA) |
  |---|---|
  | midair kill and candidate | 255, 150, 40, 255 |
  | capture | 255, 230, 80, 255 |
  | multi-kill | 240, 70, 70, 255 |
  | long pass | 80, 210, 255, 255 |

- exact markers are filled; a candidate is the same rect drawn as an outline only.
- Hover: when ImGui's mouse position is inside `rect` (y within rect, x within the bar plus the hit radius), `markerUnderCursor` picks the nearest marker within `k_marker_hit_px` (6 px).
  - Its label draws with `addTextWithHalo` at `e.font_px`, centred on the marker's x, its bottom 4 px above `rect.y`, clamped horizontally inside the display.
  - The hovered tick draws 2 px wider.

### Public API sketch

```cpp
// src/unbound/render/timeline_marker.hpp
namespace unbound {

/// \brief What a timeline marker marks (mirrors replay::HighlightKind; render:api may not
///   depend on replay).
enum class TimelineMarkerKind : std::uint8_t { k_midair, k_capture, k_multi_kill, k_long_pass };

/// \brief One highlight on the replay timeline. Times are recording ns, the clock of
///   PlaybackView::position_ns.
struct TimelineMarker {
    std::int64_t time_ns = 0;   ///< where the tick stands
    std::int64_t start_ns = 0;  ///< where watching it starts (shown in the label)
    TimelineMarkerKind kind = TimelineMarkerKind::k_capture;
    bool exact = true;          ///< false: a rebuilt midair candidate, drawn hollow
    std::string label;          ///< the hover text
    bool operator==(TimelineMarker const&) const = default;
};

/// \brief How far (px) from a marker's x the cursor still hovers it.
inline constexpr float k_marker_hit_px = 6.0F;

/// \brief The index of the marker of `markers` whose x on a bar from `bar_x` of width `bar_w`
///   is nearest to `cursor_x`, when that distance is <= k_marker_hit_px; nullopt otherwise or
///   when `end_ns <= start_ns`. A marker's x is bar_x + clamp((time_ns - start_ns) /
///   (end_ns - start_ns), 0, 1) * bar_w. Ties go to the lower index. Pure.
/// \pre bar_w >= 0.
[[nodiscard]] std::optional<std::size_t> markerUnderCursor(
    std::span<TimelineMarker const> markers, std::int64_t start_ns, std::int64_t end_ns,
    float bar_x, float bar_w, float cursor_x);

}  // namespace unbound

// src/unbound/render/view_state.hpp, struct PlaybackView, new last field:
    /// \brief The replay file's highlights (session/timeline_markers.hpp), ordered by time; null
    ///   when none were scanned (live buffers, a scan that failed).
    std::shared_ptr<std::vector<TimelineMarker> const> markers;

// src/unbound/session/timeline_markers.hpp
namespace unbound::session {

/// \brief The hover text of `h`, names from `names` (agent id -> name; a missing id prints
///   "#<id>"), D = round(distance_mm / 1000) metres, T = playbackClockText-style "m:ss" of
///   (h.start - reader start) as given in `start_offset_ns`:
///   k_midair_kill      "midair kill  <subject> -> <other>  <D> m  @T"
///   k_midair_candidate "midair?  <subject> -> <other>  <D> m  @T"
///   k_capture          "capture  <subject>  @T"
///   k_multi_kill       "<count>x kill  <subject>  @T"
///   k_long_pass        "pass  <subject>  <D> m  @T"
///   Fields are separated by two spaces; "m:ss" is whole minutes unpadded and seconds two
///   digits, truncated (0 ns -> "0:00", 61'999'000'000 ns -> "1:01"). Pure.
[[nodiscard]] std::string timelineMarkerLabel(replay::Highlight const& h,
                                              std::map<std::uint64_t, std::string> const& names,
                                              std::int64_t start_offset_ns);

/// \brief One marker per highlight, in order: time_ns = h.time, start_ns = h.start, kind
///   (both midair kinds -> k_midair), exact = h.exact, label = timelineMarkerLabel(h, names,
///   h.start - recording_start_ns). Pure.
[[nodiscard]] std::vector<TimelineMarker> timelineMarkersFor(
    std::span<replay::Highlight const> highlights,
    std::map<std::uint64_t, std::string> const& names, std::int64_t recording_start_ns);

}  // namespace unbound::session
```

### Blast radius

- `render/view_state.hpp` (`//src/unbound/render:api`): rdeps 237; one added field and include. This is step 1, on its own; the field defaults to null, so nothing else changes.
- New `render/timeline_marker.hpp`: new leaf, header only.
- `render/hud.cpp` (`:hud`, a `.cpp`): rdeps 19.
- New `session/timeline_markers.*`; `session/replay_thread.cpp` and `.hpp` (rdeps 8).
- `render/BUILD.bazel`, `session/BUILD.bazel`, `scripts/dependency_rules.txt`.
- Files: 10 (3 new); modules render, session. About 80 coder turns.

### Derived data

None: no state, wire or replay format change. `docs/status/network.md` (replay line) and `docs/KEYS.md` need no key change; the status line is the orchestrator's on merge.

## Acceptance criteria

- `markerUnderCursor`, `timelineMarkerLabel` and `timelineMarkersFor` follow their Doxygen (pinned by `//src/unbound/render:timeline_marker_test` and `//src/unbound/session:timeline_markers_test`).
- `git grep -n "markers" src/unbound/session/replay_thread.cpp` shows the scan once before the loop and the pointer in `setReplayPlayback`.
- `scripts/dependency-graph.sh --check` and `python3 scripts/unused_deps.py --check` pass with the three new rules.
- P-REP-33 passes at 720p and 1080p (playtest): ticks at the right places, the hover label readable and inside the window.

## Test contract

- `markerUnderCursor`:
  - an empty list → nullopt;
  - a cursor exactly on a marker → its index;
  - `k_marker_hit_px` away → that index; just beyond (+0.01 px) → nullopt;
  - two markers within reach → the nearer; equidistant → the lower index;
  - a marker before start or after end clamps to the bar's ends;
  - `end_ns <= start_ns` → nullopt;
  - `bar_w` 0 → every marker at bar_x.
- `timelineMarkerLabel`: one case per kind with names present; a missing id → "#<id>"; distance rounding (1499 mm → "1 m", 1500 → "2 m"); the clock at 0, 59.999 s, 61.999 s.
- `timelineMarkersFor`: order kept; both midair kinds map to k_midair with `exact` from the highlight; `start_ns` and `time_ns` copied.
- Do not test: colours, pixel sizes, the drawn tick (presentation), the scan itself (part 1's tests).

## Playtest steps

- P-REP-33 Highlight markers on the replay timeline.
  1. `./play --replay replays/20261202-211148-ubd_drop-client-low.ubreplay` at 1280×720, then at 1920×1080.

  - Correct:
    - orange ticks (5 solid midair kills; hollow candidates), and red multi-kill ticks if any;
    - hovering a tick shows e.g. "midair kill  <name> -> <name>  90 m  @3:28" fully inside the window;
    - seeking a few seconds before a tick shows that play.
  - Wrong: ticks at the wrong place (a midair kill tick away from where the kill-feed line appears), the label cut off at a window edge, the label shown without hovering.
  - Over-corrected: ticks so tall or wide that the bar's played fill is hard to read.

## Sequencing

1. `timeline_marker.hpp` (leaf target), `view_state.hpp` field and include, the `render:api -> render:timeline_marker` rule. Builds alone (the 237-target rebuild, once).
2. `session/timeline_markers.hpp/.cpp` and target; rule `session -> render:timeline_marker`.
3. `replay_thread.cpp/.hpp`: scan, markers, step 6.
4. `hud.cpp`: ticks and hover label; rule `render:hud -> render:timeline_marker`.

Starts after `PLAN-replay-highlights-scan` merges. Disjoint from `PLAN-follow-first-person-viewmodel`, except that both rebuild `render:api` dependents; run them one after the other to avoid two 237-target rebuilds in parallel worktrees.

## Out of scope / follow-ups

- `PLAN-replay-highlight-jumps` (not yet written):
  - `bind_replay_next_highlight` / `bind_replay_prev_highlight` seeking to a marker's `start_ns` − 1 s with `PlaybackCommandKind::k_jump_to`;
  - a click within `k_marker_hit_px` of a tick seeks there instead of to the clicked x.
  - It touches config (rdeps 116), input, shell and KEYS.md, hence a plan of its own. A default key still has to be chosen; PageUp/PageDown is taken (`bind_weapon_slot_3 = 3, PageDown`).
- Markers on the live rewind buffer.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result: the scan's run time (probe 3: five files under 1 s).
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle (three new rules named).
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (presentation only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
