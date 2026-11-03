# PLAN-commands-6-countdown-event: the `k_countdown` announcement and its banner

Status: ready
Pair: low (one enumerator in a shared header plus the four places that must name it: the wire decode bound, the banner switch, the banner kind and the event-log switch; nothing produces the event yet)
Backlog source: docs/backlog/commands-and-voting.md, the ready-up bullet. Developer, in the planning session: "after vote passed countdown 3, 2, 1 as announcment".
Concept sources: none. No deviation file applies.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Part 6 of the commands series (the ready layers are listed in `PLAN-commands-4-ready-state.md`). `unbound/game/match_event.hpp` has 247 reverse dependencies, so its edit is a plan of its own. It is kept API-stable and small, so that plan 7 then works inside `rules`.

Decisions taken by the planner (the developer may veto at review):
- The countdown is announced as centre banners, like ROUND and OVERTIME: "3", "2", "1" in the neutral colour. Value 0 reads "GO". Plan 7 emits it as the live phase starts in a continuous mode, so that the "1" does not hang into play for the banner's 2.5 s hold. A round-based mode gets its existing "ROUND 1" instead.
- The countdown is not an event-log line.

## Goal

The match can announce a countdown and every client shows it as a banner, before any rule emits one. Plan 7 only has to produce the event.

## Scope

- In: `MatchEventKind::k_countdown` and its field meaning; the decode bound in `net/messages.cpp`; `MatchBannerKind::k_countdown` and its `matchBannerFor` case; the `eventLogLineFor` case.
- Out: emitting the event (plan 7); banner timing constants (unchanged: hold 2.5 s, fade 1 s).

## Current state

- `unbound/game/match_event.hpp` (`//unbound/game:match_event`, 247 rdeps): `MatchEventKind` 0..14, last `k_map_end = 14`; the field table in `MatchEventData`'s `\detail`.
- `src/unbound/net/messages.cpp:1071`: `decodeMatchEvent` throws "net message: bad match event kind" for a byte above `k_map_end`.
- `src/unbound/render/visuals.hpp` (`//src/unbound/render:visuals`, 72 rdeps): `MatchBannerKind` (`:638`), `MatchBanner{kind, color, char const* text, shows_round}` (`:673`), `matchBannerFor` (`:697`), a `switch` over every kind with no `default`. `app/main.cpp:1808–1826` shows the newest live banner (newest wins).
- `src/unbound/ui/event_log.hpp` (`//src/unbound/ui:event_log`, 15 rdeps): `eventLogLineFor`, a `switch` over every kind; the banner-only kinds return `std::nullopt` (`:146–153`).
- `server/game_server.cpp:877` and `rules/match.cpp` compare kinds without a switch; they need no edit.

## Design

Modules: `game` (one enumerator), `net` (one bound), `render` (`visuals.hpp`), `ui` (`event_log.hpp`). No new edges, no new files. Every change is a value or a case. No signature changes.

### Public API sketch

`unbound/game/match_event.hpp`:

```cpp
enum class MatchEventKind : std::uint8_t {
    // … k_map_end = 14,
    k_countdown = 15,
};
```

and in `MatchEventData`'s `\detail` table:

```cpp
///   k_countdown    the warmup's ready countdown: value = whole seconds left (3, 2, 1), or 0 as
///                  the live phase starts; round_index = the current index, subjects 0,
///                  winner_team 0, detail 0
```

`net/messages.cpp`: the decode bound becomes `k_countdown`. `decodeMatchEvent`'s doc (if it names the last kind) follows.

`src/unbound/render/visuals.hpp`: `MatchBannerKind::k_countdown` is appended after `k_map_over`. `matchBannerFor`'s `\detail` gains:

```cpp
///   k_countdown shows its value as text to every viewer in `k_banner_neutral_color`: "3", "2",
///   "1" for values 3, 2, 1 and "GO" for 0; any other value is a k_none banner.
```

`src/unbound/ui/event_log.hpp`: `k_countdown` joins the banner-only kinds that return `std::nullopt`.

### Blast radius

| Header | Target | rdeps (of 1105) |
|---|---|---|
| `unbound/game/match_event.hpp` | `//unbound/game:match_event` | 247 |
| `src/unbound/render/visuals.hpp` | `//src/unbound/render:visuals` | 72 |
| `src/unbound/ui/event_log.hpp` | `//src/unbound/ui:event_log` | 15 |

`messages.cpp` is a `.cpp` (no rebuild fan-out beyond its target). `match_event.hpp` is the tree-wide header: its edit is one enumerator and one comment row, and this plan carries nothing else. Size: 4 files, 4 modules, each a one-case edit. About 15–30 coder turns.

### Derived data

The wire accepts one more kind byte. No message layout change, no snapshot or replay version. A replay recorded before this plan decodes unchanged.

## Acceptance criteria

1. `decodeMatchEvent` round-trips a `k_countdown` event (`encodeMatchEvent` then decode gives equal data) and still throws for the byte after it.
2. `matchBannerFor` of `k_countdown` gives text "3", "2", "1", "GO" for values 3, 2, 1, 0, in the neutral colour, for an own-team, enemy-team, teamless and spectating viewer alike; values 4 and -1 give `k_none`.
3. `eventLogLineFor` of `k_countdown` is `std::nullopt`.
4. The four merge-gate checks pass.

## Test contract

- `decodeMatchEvent`: `k_countdown` with each value round-trips; byte `k_countdown + 1` throws "net message: bad match event kind".
- `matchBannerFor` `k_countdown`: values 0..3 for the four viewer classes; out-of-range values give `k_none`; `shows_round` false.
- `eventLogLineFor` `k_countdown`: nullopt.
- Smoke: none (nothing produces the event before plan 7).
- Do not test: banner colour constants' values, hold or fade times.

## Playtest steps

None here; plan 7's P-MOD-47 covers the banners.

## Sequencing

1. One commit: the enumerator and its `\detail` row; the decode bound; the banner kind and case; the event-log case. Each `switch` without `default` needs its case in the same commit or the tree does not build.

Disjoint from plans 1, 2, 4 and 5; may run in parallel with them. Must merge before plan 7.

## Out of scope / follow-ups

- A per-kind banner hold (a countdown banner held 1 s instead of 2.5 s). "GO" covers the hang for now; revisit after playtest.

## Open questions

None.

## Ready checklist (planner)

- [x] API sketch: no new functions; the `\detail` rows describe each value class.
- [x] Numbers: values 3, 2, 1 from the developer; 0 as "GO" is the planner's decision, stated.
- [x] Current state cited (`messages.cpp:1071`, `visuals.hpp:638,673,697`, `event_log.hpp:146`, `main.cpp:1808`).
- [x] No geometric premises; derived data: wire kind range (no version).
- [x] No playtest IDs needed.
- [x] No new edge.
- [x] Blast radius: the 247-rdep header is this plan's only shared edit.
- [x] Simulation invariants untouched.
- [x] Criteria and tests cover every "In" line.
- [x] Open questions empty.
