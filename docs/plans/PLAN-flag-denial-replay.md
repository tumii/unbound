# PLAN-flag-denial-replay: replay highlights and timeline markers for flag denials

Status: ready (starts after PLAN-flag-denial-feed lands)
Pair: low
Backlog source: none (the developer's request in the planning session, quoted in PLAN-flag-denial-awards.md Goal: "Also finally in the replays (gets marker)")
Concept sources: guidance/unbound - menus.csv row "stats", "... also rewatch your last games from server-sided recordings ..." (loose).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Part 3 of 3 (part 1 `PLAN-flag-denial-awards.md`, part 2 `PLAN-flag-denial-feed.md`).

## Goal

A replay's timeline shows a marker at every flag denial and clutch return, read from the recorded `k_flag_denial` match events (part 2), so the marker always matches the server's award. `replay_info --highlights` lists them too.

## Scope

- In: two `replay::HighlightKind`s read from k_flag_denial events; a `margin_ms` field on `Highlight` and in the `--highlights` line; one `TimelineMarkerKind::k_flag_denial` for both, its colour and hover labels.
- Out: recomputing denials from recorded worlds (files recorded before part 2 get no markers, by decision); changing how other highlights are found.

## Current state

- `src/unbound/replay/highlights.hpp`: `HighlightKind {k_midair_kill, k_midair_candidate, k_capture, k_multi_kill, k_long_pass}`; `Highlight {kind, time, start, subject, other, distance_mm, count, relative_speed_mps, score, exact}`; `findHighlights(ReplayReader&)` reads every one-shot message once, maps event ticks to recording time, and builds k_capture from each `k_flag_captured` (time = start = the message's; `highlights.cpp:215-221`); the midair-kill fallback start is `max(reader.start(), time - 2 s)` (`highlights.cpp:208`); ordered by time, then kind (enum order). `highlightKindToken`, `formatHighlightLine` ("highlight kind=<token> time_ms=... exact=<yes|no>").
- `src/unbound/render/timeline_marker.hpp`: `TimelineMarkerKind {k_midair, k_capture, k_multi_kill, k_long_pass}` ("mirrors replay::HighlightKind, both midair kinds in one").
- `src/unbound/render/hud.cpp` `timelineMarkerColor` (line 2333): exhaustive switch, one colour per kind.
- `src/unbound/session/timeline_markers.hpp/.cpp`: `timelineMarkerLabel` (per-kind text, two spaces between fields, "@m:ss" of the start offset), `timelineMarkersFor`, `markerKindOf` (exhaustive switch).
- After part 2: `MatchEventKind::k_flag_denial` with subject = actor, other = denied, winner_team = flag team, detail 0 denial / 1 clutch return, value = margin ms.
- `replay_info --highlights` (`src/unbound/replay/replay_info_main.cpp`) prints `formatHighlightLine` per highlight; no script parses these lines (`grep` over `tools/`, `scripts/`).

## Design

Modules: `replay`, `render` (marker data header + colour), `session`. No new edge.

- `HighlightKind` appends `k_flag_denial`, `k_clutch_return` (after `k_long_pass`).
- From each `k_match_event` of kind k_flag_denial: detail 1 -> k_clutch_return, any other detail -> k_flag_denial; time = the message's recording time; start = max(reader.start(), time - `k_flag_denial_lead_ns`); subject = subject_agent; other = other_agent; margin_ms = value; distance 0, count 1, score 0, exact true.
- `k_flag_denial_lead_ns` = 2 s: engineering choice, the same lead the midair-kill fallback uses, enough to see the enemy's approach.
- Marker: both kinds -> `TimelineMarkerKind::k_flag_denial`, colour `IM_COL32(90, 230, 130, 255)` (green, distinct from the four existing colours).
- Labels: k_flag_denial `"denied  <subject> -> <other>  <M> ms  @T"`, k_clutch_return `"clutch return  <subject> -> <other>  <M> ms  @T"`, M = margin_ms.
- `formatHighlightLine` appends ` margin_ms=<m>` after `exact=...` on every line (0 for other kinds).

### Public API sketch

`src/unbound/replay/highlights.hpp`:

```cpp
/// \brief How long before a flag denial or clutch return its highlight's watching starts, ns.
inline constexpr std::int64_t k_flag_denial_lead_ns = 2'000'000'000;

enum class HighlightKind : std::uint8_t {
    // ... existing five, then:
    k_flag_denial,    ///< a flag denial from a k_flag_denial event, detail 0 (exact)
    k_clutch_return,  ///< a clutch return from a k_flag_denial event, detail 1 (exact)
};

struct Highlight {
    // ... existing fields, then:
    std::int32_t margin_ms = 0;  ///< flag denial kinds: the event's value (ms), else 0
};
```

`findHighlights` Doxygen gains:

```
///   - k_flag_denial / k_clutch_return: each k_flag_denial event, detail 1 -> k_clutch_return,
///     any other detail -> k_flag_denial; time the message's; start = max(reader.start(), time -
///     k_flag_denial_lead_ns); subject the event's subject (the grabber or returner), other its
///     other (the denied enemy), margin_ms its value; distance 0, count 1, exact true.
```

`highlightKindToken`: adds "flag_denial", "clutch_return".
`formatHighlightLine`: the line ends `... exact=<yes|no> margin_ms=<m>`, one space before it.

`src/unbound/render/timeline_marker.hpp`:

```cpp
enum class TimelineMarkerKind : std::uint8_t { k_midair, k_capture, k_multi_kill, k_long_pass,
                                               k_flag_denial };  ///< k_flag_denial: both denial kinds
```

`src/unbound/session/timeline_markers.hpp` `timelineMarkerLabel` Doxygen adds:

```
///   - k_flag_denial      "denied  <subject> -> <other>  <M> ms  @T"
///   - k_clutch_return    "clutch return  <subject> -> <other>  <M> ms  @T"
///   with M = h.margin_ms;
```

and `timelineMarkersFor`: "both flag denial kinds -> k_flag_denial".

### Blast radius

| Header | Target | rdeps |
|---|---|---|
| `src/unbound/render/timeline_marker.hpp` | `//src/unbound/render:timeline_marker` | 248 |
| `src/unbound/replay/highlights.hpp` | `//src/unbound/replay:highlights` | 14 |
| `src/unbound/session/timeline_markers.hpp` | `//src/unbound/session:timeline_markers` | 10 |

`timeline_marker.hpp` gets one enum value in step 1 with the one switch it forces (`hud.cpp`). Size: 6 files, 3 modules, about 25 coder turns.

### Derived data

None (no format change; recordings already store match events).

## Acceptance criteria

- `findHighlights` returns one k_flag_denial or k_clutch_return per recorded k_flag_denial event, fields as above, in the existing time-then-kind order.
- `formatHighlightLine` ends with ` margin_ms=<m>` for every kind; tokens "flag_denial" and "clutch_return".
- `timelineMarkersFor` maps both kinds to `TimelineMarkerKind::k_flag_denial` with the labels above; `timelineMarkerColor` has a case for it.
- `bazel build //...` and `tools/run_tests.sh` pass.

## Test contract

- `findHighlights` over a written replay with one world and k_flag_denial events: detail 0 -> k_flag_denial, 1 -> k_clutch_return, 7 -> k_flag_denial; subject, other (0 included), margin_ms = value; start clamped to `reader.start()` for an event less than `k_flag_denial_lead_ns` after the start, else time - lead; a file without such events gives none of these kinds; same-time ordering with a capture follows enum order (capture first).
- `formatHighlightLine`: a denial line with margin 120 ends "exact=yes margin_ms=120"; an existing kind ends "margin_ms=0".
- `highlightKindToken` for both new kinds.
- `timelineMarkerLabel` for both kinds, names missing from the map printing "#<id>".
- `timelineMarkersFor` maps both kinds to k_flag_denial.
- Smoke: a replay file holding part 2's k_flag_denial event (written with the replay writer as `highlights_test.cc` does) -> `findHighlights` -> `timelineMarkersFor` yields one k_flag_denial marker whose label names both players and the margin.
- Do not test: the colour value, `k_flag_denial_lead_ns` as a literal (use the constant).

## Playtest steps

- P-REP-41 Denial markers in a replay (1280x720): during P-MOD-89 on the host `/record start`, do (a) and (c), `/record stop`, then `./play --replay replays/<file>`. Correct: green ticks on the timeline at the denial and the clutch return; hovering shows "denied  <joiner> -> <host>  <N> ms  @m:ss" and "clutch return  <host> -> <joiner>  <N> ms  @m:ss" with the same N as the end-screen award. `bazel run //src/unbound/replay:replay_info -- --highlights replays/<file>` lists `kind=flag_denial` and `kind=clutch_return` lines with that margin. Wrong: no tick, a tick at the wrong moment, N differing from the award.

## Sequencing

1. `src/unbound/render/timeline_marker.hpp` enum value; `src/unbound/render/hud.cpp` colour case. Builds green.
2. `src/unbound/replay/highlights.hpp/.cpp`: kinds, field, constant, the event read, tokens, line format.
3. `src/unbound/session/timeline_markers.hpp/.cpp`: kind mapping and labels.

Sequential after `PLAN-flag-denial-feed.md`.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] No measured premise; derived data listed.
- [x] Playtest ID free; no "with tests" in coder steps.
- [x] No new dependency edge.
- [x] Blast radius filled in; the shared header is step 1 alone.
- [x] No sim change.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
