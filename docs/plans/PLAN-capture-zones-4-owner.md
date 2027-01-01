# PLAN-capture-zones-4-owner: a flag's announcement and overview name its owner

Status: ready
Branch: feature/capture-zones
Pair: normal
Backlog source: none; the developer's request is quoted in `docs/plans/PLAN-RUNWAY-capture-zones.md`
Concept sources: `guidance/unbound - gametypes.csv` row "spawn zones, usually approx 25% of the map close to your base; for 9v9 capturable side bases and thus spawn zones" (no deviation file touches it)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

A zone flag's match events say which zone it is and which team owned it, and the overview shows it under its owner. So the owner of a side base hears the flag alarm when the enemy takes its flag, and the next plan (4b) can word and colour the messages.

## Scope

In:
- `MatchEventData::zone_index`, on the wire.
- `winner_team` of a zone flag's events is the zone's owner when the event happened.
- The overview's flag team is the flag's owner.
- Replay facts leave zone flags out of passes.

Out:
- Message wording and tones, markers, spectator rows, voice timers: 4b. Until 4b lands, a message calls an owned zone flag by its owner's name ("[CORE FLAG]").
- Flag cloth, 2D flag, compass, outlines, the spawn zone overlay: 4c.
- The HUD score panel: it has one column per team flag, and a zone flag stays out of it. `FlagStatusView::team_id` keeps reading `spawn.team_id`, which is 0 for a zone flag and so draws no column.
- Scene viewer digest and expectations: cleanup plan.

## Current state

- `unbound/game/match_event.hpp`: for the flag kinds `winner_team` is "the flag's own team", 0 for every zone flag. The header has no deps.
- `src/unbound/rules/match.cpp` `MatchCall::announceStep` builds the flag events from `FlagEvent` before the step's last block writes `zone_owners` from the flags. So while it runs, `zone_owners` still holds the owners before the step, and after a capture the flag in `ctx.world` already has the new owner.
- `src/unbound/net/messages.cpp` `encodeMatchEvent` ends with the distance varint; `k_match_state` carries at most 255 zone owners.
- `src/unbound/session/sound_feed.cpp` `flagCueFor`: the alarm sounds for a listener whose team is `winner_team`, on a grab from the stand. It needs no change.
- `src/unbound/replay/playtest_facts.cpp`: one pending throw per `winner_team`, and `flewWholeWay` samples the first flag with that `spawn.team_id`. `replay/highlights.cpp` skips a long pass caught by a player of `winner_team`; with the owner there it stays right.
- `src/unbound/overview/overview.cpp` copies `flag.spawn.team_id`; every reader of `OverviewFlag::team_id` only picks a colour with it (`render/renderer.cpp`, `renderer3d_impl.cpp`, `hud.cpp`, `serve/config_server.cpp`).
- `flagTeam(flag)` and `isZoneFlag(flag)`: `unbound/kinematics/flag.hpp`. `k_flag_no_zone` (-1): `unbound/game/flag.hpp`.
- No issue file is closed.

## Design

- **Owner at the event.** In `announceStep`, an event whose `zone_index` z is in `[0, zone_owners.size())` gets `winner_team = zone_owners[z]`; every other event keeps `e.flag_team`. A capture therefore names the team that lost the zone, 0 when it was neutral; the capturer is the subject.
- **Wire.** The field is appended after the distance. Any build on another game version is refused at the Hello. No replay version bump: piece 2 raised the snapshot format to 91 on this branch, so no recording from `main` opens here anyway.
- **Overview.** `team_id = flagTeam(flag)`; no wire field.
- New dependency edges, all inside allowed module edges: `//unbound/game:match_event` -> `//unbound/game:flag`; `//src/unbound/overview:overview` -> `//unbound/kinematics:flag`.

### Public API sketch

`unbound/game/match_event.hpp`, `MatchEventData`, as its last member:

```cpp
/// \brief The `k_flag` zone the flag of a k_flag_taken, k_flag_returned, k_flag_captured or
///   k_flag_dropped event captures (an index into the map's zones), or k_flag_no_zone for every
///   other flag and every other kind. A reader checks it against its own map's zone count.
std::int32_t zone_index = k_flag_no_zone;
```

In the struct comment, once for the four flag kinds: "For a zone's flag (`zone_index` set) `winner_team` is the team that owned the zone when the event happened, 0 for a neutral one; for k_flag_captured that is the team that loses it."

`src/unbound/rules/match.hpp`, `stepMatch` step 3: "winner_team the flag's team, and for an event with a `zone_index` inside `prev.zone_owners` that zone's owner in `prev`; `zone_index` copied".

`src/unbound/net/messages.hpp`, `encodeMatchEvent` layout: `... | varint distance_mm | zigzag varint zone_index`. `decodeMatchEvent`: "Bytes after the zone index are ignored"; it also throws on a zone index below -1 or above 254 ("net message: bad event zone") and on one missing ("net message: truncated match event").

`src/unbound/overview/overview.hpp`: `OverviewFlag::team_id` "the team the flag belongs to right now (flagTeam): an owned zone flag's owner, 0 for a neutral one and the MERC flag"; the `buildOverviewFrame` comment the same.

`src/unbound/replay/playtest_facts.hpp`: "Passes: events with a `zone_index` other than k_flag_no_zone neither set, clear nor complete a throw. Grabs count them."

### Blast radius

Dependents, at dd9c8ea3d: `//unbound/game:match_event` 604, `//src/unbound/overview:overview` 556, `//src/unbound/net:messages` 326, `//src/unbound/rules:match` 206.
Size: 12 files (`match_event.hpp`, `match.hpp/.cpp`, `messages.hpp/.cpp`, `overview.hpp/.cpp`, `playtest_facts.hpp/.cpp`, `unbound/game/BUILD.bazel`, `overview/BUILD.bazel`, `replay/BUILD.bazel` if it needs a dep), about 30 coder turns. Five modules, but one to a few lines in each; they are together here so that both wide headers rebuild the tree once.
`main` has changed `messages.hpp/.cpp` since the fork (the stats message), so the branch's merge from `main` may conflict there.

### Derived data

The `k_match_event` layout (covered by the game version). No kernel hash, snapshot, map or table change.

## Acceptance criteria

1. In CTF an enemy's grab of an owned zone flag from its stand gives an event with the owner as `winner_team`, and `flagCueFor` answers `k_flag_alarm` for the owner's players and `k_flag_grab` for everyone else.
2. A capture of a neutral zone carries `winner_team` 0, a capture from a team that team.
3. Every event of a team flag and of the MERC flag is as before, with `zone_index` -1.
4. An `OverviewFlag` of an owned zone flag has its owner's team; those of the other flags are unchanged.
5. Both kernel hashes are unchanged.

## Test contract

- `stepMatch`: for each of grab (stand, ground, air), drop, throw, return (agent, timer) and capture of a zone flag, with the zone neutral, owned by 1 and owned by 2: `winner_team`, `zone_index`. A capture whose flag in `ctx.world` already has the new owner still names the old one. `zone_index` equal to `zone_owners.size()`: `winner_team` is the event's flag team, `zone_index` is copied. Team flags and the MERC flag beside it.
- `encodeMatchEvent`/`decodeMatchEvent`: round trip with -1, 0 and 254; -2 and 255 rejected; cut before the zone index rejected; a byte after it ignored.
- `flagCueFor` with the events of criterion 1: owner, enemy, spectator, MERC listener.
- `buildOverviewFrame`: neutral, owned and MERC flag, team flag; encode and decode keep the team.
- `findPlaytestFacts`: a throw and catch of CORE's flag with a zone flag owned by CORE grabbed in between is still a pass; a throw and catch of a zone flag is none; its grab from the stand counts.
- Smoke scenario, `GameServer` on `//maps:ubdev_side_base` in ctf: team 1 captures the zone, a team-2 body then grabs its flag: `matchEvents()` holds the capture with `winner_team` 0 and the grab with `winner_team` 1, both with zone 0.
- Do not test: message texts, colours, member order.

## Playtest steps

None: the tests cover everything here. Supersedes none.

## Sequencing

Each step builds on its own and ends in a commit.

1. `MatchEventData::zone_index` with its dep, the codec, and `announceStep`.
2. `playtest_facts`.
3. The overview.

## Open questions

None.

## Ready checklist (planner)

- [x] Every new declaration in the API sketch has `\brief`; no function with a precondition is added.
- [x] Every number has a source (254: the last index of the 255 owners `k_match_state` carries), and every criterion was checked against the rules.
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises: none; derived data is listed.
- [x] Playtest steps: none needed.
- [x] Playtest and issue IDs: none used; no "with tests" in coder steps.
- [x] No new module edge; no include cycle (`bazel query somepath` from both new deps back is empty).
- [x] Blast radius filled in; the two wide headers change in one plan, by one member and comments.
- [x] Simulation invariants hold: nothing in `stepWorld` changes.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
