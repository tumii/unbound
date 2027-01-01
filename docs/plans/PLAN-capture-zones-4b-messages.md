# PLAN-capture-zones-4b-messages: side bases in messages and markers

Status: ready
Branch: feature/capture-zones
Pair: normal
Backlog source: none; the developer's request is quoted in `docs/plans/PLAN-RUNWAY-capture-zones.md`
Concept sources: `guidance/unbound - gametypes.csv` row "spawn zones, usually approx 25% of the map close to your base; for 9v9 capturable side bases and thus spawn zones" (no deviation file touches it)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The event log and the centre announcements call a side base's flag by the base's name, and their colour tells each player whether the event is good or bad for his team. The flag markers, spectator rows and voice timers treat an owned zone flag as its owner's.

## Scope

In:
- Wording and tone of the four flag kinds for zone flags.
- `flagHighlights` for zone flags.
- The flag team in spectator rows and voice timers.

Out:
- Colours of the 3D and 2D flag, compass, outlines, zone overlay: 4c.
- The HUD score panel: zone flags stay out of it (`PLAN-capture-zones-4-owner.md`).
- A cap on the length of a zone name in the bake: follow-up for the cleanup plan. The only map with such a zone calls it "side base".

## Current state

After `PLAN-capture-zones-4-owner.md`: `MatchEventData::zone_index`, and `winner_team` is the zone's owner at the event (for a capture the team that loses it, 0 for neutral).

- `src/unbound/ui/event_log.hpp`: `flagTagSegment(team)` gives "[CORE FLAG]" tinted in the team's colour, `flagWordSegment(team)` the word "flag"; `detail::flagTone(kind, viewer_team, flag_team)` knows only own and enemy, so to it a neutral flag is the enemy's: an enemy capturing a neutral base would read as good news.
- `src/unbound/ui/flag_announcement.hpp` `flagAnnouncementFor(event, viewer_team, subject_name)`: "the flag was taken by <name>"; it does not know the actor's team.
- `src/unbound/ui/session_derivations.cpp` `eventLogFrom` and `announcementsFrom` resolve names and teams; the second has no stats. Callers: `src/unbound/shell/shell.cpp` and `tools/scene_viewer/scene_viewer.cpp`.
- `src/unbound/ui/flag_highlight.hpp` `flagHighlights`: every team-0 flag gets `k_capture` in every phase; its `k_home` check for the viewer's own stand reads `spawn.team_id`, so it never picks a zone flag.
- `src/unbound/ui/spectator_rows.cpp` and `src/unbound/shell/voice_timers.cpp` (`voiceTimerMark`) copy the carried flag's `spawn.team_id` for the symbol's colour.
- `GameMap::zones[i].name` is unique within a map and not empty.
- No issue file is closed.

## Design

- **Names.** A zone flag is "[SIDE BASE FLAG]" in the log and "the side base flag" in the announcement, tinted in the owner's colour (team 0: MERC's). A zone index outside the map's zones gives today's wording by team.
- **Tones** for zone flags, numbered viewer; any other viewer is neutral:

| Event | Viewer's team owns the zone | Otherwise |
|---|---|---|
| taken, captured | bad | good when the actor is on the viewer's team, else bad |
| dropped, thrown | good | bad when the actor is on the viewer's team, else good |
| returned | good | bad when another team owns the zone, neutral when nobody does |

- Team flags and the MERC flag keep today's text and tones.
- **Markers.** An owned zone flag behaves for its owner like its own flag, and like the MERC flag for everyone else.
- New parameters are trailing with defaults, so the scene viewer and existing tests compile unchanged; `shell.cpp` passes the loaded map's zones and the view's stats.
- Dependency edges: `//src/unbound/ui:spectator_rows` and `//src/unbound/shell:voice_timers` gain `//unbound/kinematics:flag`, `//src/unbound/ui:session_derivations` gains `//src/unbound/world:map_data` and, where the header now names them, `event_log` gains `//unbound/game:flag`. All are existing module edges.

### Public API sketch

`src/unbound/ui/event_log.hpp`:

```cpp
/// \brief The words naming a flag in the centre feed: "flag", or `zone_name` + " flag" when
///   `zone_name` is not empty ("side base flag"); tinted k_team with `team` (the flag's owner for a
///   zone flag). No agent. Pure.
[[nodiscard]] inline TextSegment flagWordSegment(std::uint8_t team,
                                                 std::string_view zone_name = {});

/// \brief The event log's name for a flag: "[" + the team's display name, or `zone_name` when it
///   is not empty, in ASCII upper case + " FLAG]" ("[DEEP FLAG]", "[SIDE BASE FLAG]"); tinted
///   k_team with `team`. No agent, no glyph. Pure.
[[nodiscard]] inline TextSegment flagTagSegment(std::uint8_t team,
                                                std::string_view zone_name = {});

/// \brief The tone of a zone flag's event for a viewer: `owner_team` owned the zone at the event
///   (0 = nobody), `actor_team` is the acting agent's team (0 when unknown or no agent).
/// \detail A viewer on no numbered team: k_neutral. owner_team == viewer_team: taken and captured
///   k_bad, returned and dropped k_good. Otherwise: taken and captured k_good when actor_team ==
///   viewer_team, else k_bad; dropped k_bad when actor_team == viewer_team, else k_good; returned
///   k_bad when owner_team is a numbered team, else k_neutral. Pure.
/// \pre `kind` is one of the four flag kinds.
[[nodiscard]] constexpr AnnouncementTone zoneFlagTone(MatchEventKind kind,
                                                      std::uint8_t viewer_team,
                                                      std::uint8_t owner_team,
                                                      std::uint8_t actor_team);
```

`EventActors` gains `std::string_view zone_name;`: "the name of the zone `event.zone_index` names; empty for an event without a zone or with an index outside the map's zones". In `eventLogLineFor`'s comment FLAG becomes `flagTagSegment(event.winner_team, actors.zone_name)`, and the tones gain: "a flag kind with `event.zone_index != k_flag_no_zone`: zoneFlagTone(kind, viewer_team, event.winner_team, actors.subject_team)". A timer return passes actor team 0.

`src/unbound/ui/flag_announcement.hpp`:

```cpp
[[nodiscard]] inline std::optional<FlagAnnouncement> flagAnnouncementFor(
    MatchEventData const& event, std::uint8_t viewer_team, std::string_view subject_name,
    std::uint8_t subject_team = 0, std::string_view zone_name = {});
```

Its comment: `[flag]` = `flagWordSegment(event.winner_team, zone_name)`; `subject_team` is the acting agent's team and is read only for an event with a zone, whose tone is `zoneFlagTone`.

`src/unbound/ui/session_derivations.hpp`:

```cpp
/// \brief The name of the zone `event.zone_index` names in `zones`; empty when the index is
///   k_flag_no_zone or outside `zones`. The view points into `zones`. Pure.
[[nodiscard]] std::string_view eventZoneName(MatchEventData const& event,
                                             std::span<MapZone const> zones);
```

`eventLogFrom` gains a last parameter `std::span<MapZone const> zones = {}`; `announcementsFrom` gains `std::span<PlayerScore const> stats = {}, std::span<MapZone const> zones = {}`. Both: "a zone flag is named by eventZoneName; the actor's team comes from `stats`, 0 when absent". In `announcementsFrom` the stats set only the tone: a name segment's colour stays as documented.

`src/unbound/ui/flag_highlight.hpp`, a case before (n): "(z) A zone flag (`isZoneFlag`) that the viewer's numbered team owns (`flagIsOwn`): k_return on the flag while it is not k_home, nothing at home. Every other zone flag follows (n)." It comes in the same index order.

`spectatorRows` and `voiceTimerMark`: `flag_team` is `flagTeam(flag)` of the carried flag.

### Blast radius

Dependents, at dd9c8ea3d: `//src/unbound/ui:event_log` 34, `flag_announcement` 30, `session_derivations` 28, `spectator_rows` 26, `flag_highlight` 22, `//src/unbound/shell:voice_timers` 22.
Size: 12 files (`event_log.hpp`, `flag_announcement.hpp`, `session_derivations.hpp/.cpp`, `flag_highlight.hpp`, `spectator_rows.hpp/.cpp`, `voice_timers.hpp/.cpp`, `shell.cpp`, two `BUILD.bazel`), two modules, about 45 coder turns.
`main` has changed `session_derivations.*`, `shell.cpp` and both `BUILD.bazel` since the fork, so the branch's merge from `main` may conflict there.

### Derived data

None.

## Acceptance criteria

1. When CORE captures a neutral "side base", the log reads "<name> captured [SIDE BASE FLAG]" and the announcement "the side base flag was captured by <name>"; both are good for CORE, bad for DEEP and neutral for a spectator.
2. When DEEP then grabs that flag, both messages are bad for CORE, good for DEEP, and the flag's name has CORE's colour.
3. Every message and tone of a team flag and of the MERC flag is as before; existing `event_log`, `flag_announcement` and `session_derivations` tests pass unedited.
4. The owner sees no marker on its zone flag at home and a RETURN marker while it is away; the other team sees CAPTURE in both cases, except its own carrier.
5. An event whose zone index the loaded map does not have gives a line named by team, without a read outside the zones.

## Test contract

- `zoneFlagTone`: every kind times viewer (owner, other numbered team, 0, spectator) times owner (0, 1, 2) times actor (viewer's team, other team, 0), against the table.
- `flagTagSegment`, `flagWordSegment`: with and without a name; mixed case; tint for team 0, 1, 2.
- `eventLogLineFor`, `flagAnnouncementFor`: each flag kind and each `detail` with a zone: full segment list and tone; a zone event with an empty name; the same kinds without a zone as the counterexample.
- `eventZoneName`: -1, 0, last index, size, empty zones.
- `eventLogFrom`, `announcementsFrom`: an actor found in the stats, and one missing; zones left out.
- `flagHighlights`: zone flag neutral, owned by the viewer's team, owned by the other, in each phase, carried by the viewer and by others; a viewer on team 0 and a spectator; the viewer's own stand marker while he carries a zone flag.
- `spectatorRows`, `voiceTimerMark`: carried zone flag with owner 0 and 1; team flag.
- Smoke scenario: the smoke of `PLAN-capture-zones-4-owner.md`, its `matchEvents()` fed through `eventLogFrom` and `announcementsFrom` with the map's zones and the server's stats: the texts and tones of criteria 1 and 2.
- Do not test: pixel positions, fade times, palette values.

## Playtest steps

None: the texts and tones are tested, and the picture as a whole is checked with 4c. Supersedes none.

## Sequencing

Each step builds on its own and ends in a commit.

1. `event_log.hpp` and `flag_announcement.hpp`.
2. `session_derivations`, and the arguments in `shell.cpp`.
3. `flag_highlight.hpp`, `spectator_rows`, `voice_timers`, with their deps.

Not beside another plan that edits `shell.cpp`.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] No new number; every criterion was checked against the tone table and the marker rule.
- [x] Every "Current state" claim is cited from code read for this plan (piece 4 from its plan, since it has not landed).
- [x] Geometric, manoeuvre or search premises: none; derived data is listed.
- [x] Playtest steps: none needed.
- [x] Playtest and issue IDs: none used; no "with tests" in coder steps.
- [x] No new module edge; no include cycle.
- [x] Blast radius filled in; no shared header changes; two modules, 12 files.
- [x] Simulation invariants hold: nothing in `stepWorld` changes.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
