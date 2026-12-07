# PLAN-flag-denial-feed: k_flag_denial match event and its event-log line

Status: ready (starts after PLAN-flag-denial-awards lands)
Pair: low
Backlog source: none (the developer's request in the planning session, quoted in PLAN-flag-denial-awards.md Goal)
Concept sources: none beyond PLAN-flag-denial-awards.md.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Part 2 of 3 (part 1 `PLAN-flag-denial-awards.md`, part 3 `PLAN-flag-denial-replay.md`).

## Goal

Every flag denial and clutch return the server finds goes out as a one-shot match event, so live players see it in the event log ("(120 ms) A denied B [DEEP FLAG]") and recordings carry it for part 3's replay markers. The developer chose a server event over recomputing from recorded worlds, so the marker always agrees with the award, and asked for the live line.

## Scope

- In: `MatchEventKind::k_flag_denial` (value 16) with its field meanings; `GameServer` emits one per `flagDenials()` entry each tick; the match-event decoder accepts it; `eventLogLineFor` gives it a line and tone; `matchBannerFor` gives it a `k_none` banner.
- Out: replay highlights and markers (part 3); a centre banner, flag-feed announcement (`ui/flag_announcement.hpp`) or sound cue for it (both keep their `default` branch: nothing).

## Current state

- `unbound/game/match_event.hpp`: `MatchEventKind` 0..15 (`k_countdown = 15` last), `MatchEventData {kind, round_index, subject_agent, other_agent, winner_team, detail, value, distance_mm}`, a per-kind field table in the struct's Doxygen.
- `src/unbound/net/messages.cpp` `decodeMatchEvent` (line 1291): rejects `kind > k_countdown` ("net message: bad match event kind"), checks `winner_team <= k_max_teams` except a spectating k_team_joined, a k_kill value, a distance range.
- `src/unbound/server/game_server.cpp` `tick()`: `m_match_events = std::move(match_step.events)` (line 1030) after `stepMatch`; the summaries loop follows. After part 1, `m_flag_denials` holds the tick's denials (empty outside live, non-roam ticks). `GameServer::matchEvents()` Doxygen (`game_server.hpp:693-712`) lists which kinds appear when.
- `src/unbound/ui/event_log.hpp` `eventLogLineFor`: exhaustive switch over `MatchEventKind`; flag lines use `flagTagSegment(team)` ("[<TEAM> FLAG]", team tint) and a `k_flag` glyph last; `EventActors` carries `subject_name`, `other_name`, `subject_team`, `other_team` (filled for any event by `ui/session_derivations.cpp:255-260`).
- `src/unbound/render/visuals.hpp` (lines 820-831): exhaustive banner switch; flag and feed kinds `break` (no banner).
- `src/unbound/session/sound_feed.cpp` `flagCueFor` and `ui/flag_announcement.hpp` `flagAnnouncementFor` use `default:` -> nullopt.

## Design

Modules: `game` (data header), `net` (decoder), `server` (emission), `ui` (event-log line), `render` (banner switch case). No new dependency edge (event_log already includes match_event; game_server already depends on server:flag_denials after part 1).

Event fields (k_flag_denial): subject = `FlagDenial::actor`, other = `denied`, winner_team = `flag_team`, detail = 0 for k_denial / 1 for k_clutch_return, value = `margin` in whole ms (`margin_ns / 1'000'000`, a multiple of 10 in [0, 450]), round_index = `m_match.round_index` after stepMatch, distance_mm = 0.

Emission: in `tick()`, right after `m_match_events = std::move(match_step.events);`, append one event per `m_flag_denials` entry in order. So denial events follow the tick's own flag events (the k_flag_taken / k_flag_returned line shows first, the denial line right after it).

Decoder: last valid kind becomes `k_flag_denial`; a k_flag_denial with detail > 1 throws "net message: bad flag denial". No protocol version; recordings made before carry no such event.

Event-log line, N = `event.value`:
- detail 0: `(N ms) `, [subject], ` denied `, [other], ` `, FLAG, flag glyph.
- detail 1: `(N ms) `, [subject], ` saved `, FLAG, ` from `, [other], flag glyph.
- Tone: k_good when subject_agent == viewer_agent; else k_bad when other_agent == viewer_agent; else, for a numbered viewer team, k_good when subject_team == viewer_team, k_bad when other_team == viewer_team; else k_neutral. (In rabbit every player is team 0, so only the two players involved see a colour.)

### Public API sketch

`unbound/game/match_event.hpp`:

```cpp
enum class MatchEventKind : std::uint8_t {
    // ... 0..15 unchanged
    k_flag_denial = 16,
};
/// (struct Doxygen table, new row)
///   k_flag_denial  a flag denial or clutch return (src/unbound/server/flag_denials.hpp
///                  findFlagDenials): subject = the grabber or returner, other = the enemy it
///                  denied (any id, 0 included), winner_team = the flag's own team, detail = 0
///                  denial (a grab) / 1 clutch return, value = the margin in whole ms, a multiple
///                  of 10 in [0, 450], distance_mm 0
```

`src/unbound/net/messages.hpp` `decodeMatchEvent` Doxygen adds: "a kind byte above k_flag_denial, or a k_flag_denial whose detail is above 1, throws".

`src/unbound/server/game_server.hpp` `matchEvents()` Doxygen adds: "one k_flag_denial per flagDenials() entry, in that order, after the tick's stepMatch events (so only in the live phase outside roam)".

`src/unbound/ui/event_log.hpp` `eventLogLineFor` Doxygen adds the two k_flag_denial lines and the tone rule exactly as in Design; "Any other detail reads as 0."

`src/unbound/render/visuals.hpp`: k_flag_denial joins the "Feed lines (ui/event_log.hpp), not centre banners" case group.

### Blast radius

| Header | Target | rdeps |
|---|---|---|
| `unbound/game/match_event.hpp` | `//unbound/game:match_event` | 423 |
| `src/unbound/render/visuals.hpp` | `//src/unbound/render:visuals` | 101 |
| `src/unbound/server/game_server.hpp` (doc only) | `//src/unbound/server:game_server` | 107 |
| `src/unbound/ui/event_log.hpp` | `//src/unbound/ui:event_log` | 25 |
| `src/unbound/net/messages.hpp` (doc only) | `//src/unbound/net:messages` | 191 |

`match_event.hpp` is nearly tree-wide; its edit is one enum value plus Doxygen, together with the two exhaustive switches (step 1). Size: 7 files, 5 modules, about 30 coder turns.

### Derived data

None: no snapshot, kernel hash or replay format change (match events are one-shot datagrams, recorded as is).

## Acceptance criteria

- `MatchEventKind::k_flag_denial == 16`, documented in the struct table as above.
- `decodeMatchEvent(encodeMatchEvent(e)) == e` for a k_flag_denial; kind byte 17 throws; detail 2 on a k_flag_denial throws.
- `GameServer::matchEvents()` after a tick contains one k_flag_denial per `flagDenials()` entry, with the field mapping above, after every other event of that tick.
- `eventLogLineFor` returns the two lines and tones above; `matchBannerFor` (`visuals.hpp`) returns a `k_none` banner for it; `flagAnnouncementFor` and `flagCueFor` return nullopt for it.
- `bazel build //...` and `tools/run_tests.sh` pass.

## Test contract

- Codec: round trip with detail 0 and 1, value 0 and 450, other_agent 0; kind byte `k_flag_denial + 1` throws; detail 2 throws.
- `eventLogLineFor` k_flag_denial: segment texts for detail 0 and 1 (and detail 5 reading as 0); the last segment is the k_flag glyph; tone classes: viewer is subject -> good; viewer is other -> bad; viewer's numbered team is the subject's -> good; is the other's -> bad; team 0 viewer uninvolved -> neutral; spectator -> neutral.
- `GameServer` smoke (part 1's rabbit scenario): the tick with A's grab yields, in `matchEvents()`, a k_flag_taken for A followed by a k_flag_denial {subject A, other B, winner_team 0, detail 0, value = `flagDenials()[0].margin` in ms}.
- Banner: `matchBannerFor` returns a `k_none` banner for k_flag_denial whatever the viewer.
- Do not test: colours, pixel layout.

## Playtest steps

- P-MOD-90 Denial line in the event log (listen host + one joiner, 1280x720 and 1920x1080): repeat P-MOD-89 (a) and (c). Correct: right after "<joiner> grabbed [MERC FLAG]" the log shows "(N ms) <joiner> denied <host> [MERC FLAG]" in green on the joiner's screen and red on the host's; after the clutch return "(N ms) <host> saved [<TEAM> FLAG] from <joiner>". The line fits the log width at 720p with two 16-character names (a left clip may remove the "(N ms)" part first). Wrong: no line, a line for a far-away return, colours swapped.

## Sequencing

1. `unbound/game/match_event.hpp` enum value and Doxygen; `src/unbound/render/visuals.hpp` case; `src/unbound/ui/event_log.hpp` case returning nullopt for now; `src/unbound/net/messages.cpp/.hpp` decoder range and detail check. Builds green.
2. `src/unbound/server/game_server.cpp/.hpp`: append the events after `stepMatch`; Doxygen of `matchEvents()`.
3. `src/unbound/ui/event_log.hpp`: the two lines and the tone.

Sequential after `PLAN-flag-denial-awards.md`; `PLAN-flag-denial-replay.md` starts after this one.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] No measured premise; derived data listed.
- [x] Playtest IDs free; no "with tests" in coder steps.
- [x] No new dependency edge; no include cycle.
- [x] Blast radius filled in; the shared header is step 1 alone with its forced switches.
- [x] No sim change.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
