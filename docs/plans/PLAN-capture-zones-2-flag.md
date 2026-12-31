# PLAN-capture-zones-2-flag: a zone's flag and its owner, in the sim and on the wire

Status: ready
Branch: feature/capture-zones
Pair: normal
Backlog source: none; the developer's request is quoted in `docs/plans/PLAN-RUNWAY-capture-zones.md`
Concept sources: `guidance/unbound - gametypes.csv` row "spawn zones, usually approx 25% of the map close to your base; for 9v9 capturable side bases and thus spawn zones" (no deviation file touches it)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

A zone's flag remembers which team brought it home. While a team owns it, that team cannot pick it up at its stand and returns it when it lies in the field; the other team can take it and bring it home. This plan delivers the flag's side of that: state, touch rules and snapshot. The match reads it in `PLAN-capture-zones-2b-rules.md`.

## Scope

In:
- `FlagSpawn::zone_index`, `FlagLive::owner_team`, `FlagEvent::zone_index`.
- "Whose flag is this" as one function; the touch rules follow it.
- The capture rule: only the carrier's own team flag at home counts, and a captured zone flag gets the capturer's team as owner.
- Both state fields in the snapshot; snapshot version and kernel hashes.
- The stand of an owned zone flag detects enemies for its owner, like a team's own stand with half its radii.

Out:
- Which modes seed a zone's flag, zone owners, scoring, stats, overtime, flag reset: the 2b plan.
- Anything drawn or announced; respawning.

## Current state

After `PLAN-capture-zones-1-map.md`: `MapObjective::zone_index` (-1 = `k_objective_unlinked`) links a team-0 stand to its `k_flag` zone.

- `unbound/state/flag.hpp`: `FlagSpawn{team_id, stand}`, `FlagLive{phase, position, velocity, holder, return_remaining_ns, launches, plant_normal}`.
- `unbound/state/events.hpp`: `FlagEvent{kind, agent, flag_team, agent_team, origin}`; `flag_team` is always `spawn.team_id`. Eight emission sites, all in `src/unbound/physics/flag_step.cpp`.
- `unbound/kinematics/flag.hpp`: `flagIsOwn(flag, team)` is `team != k_merc_team && flag.spawn.team_id == team`; `flagHandleable` builds on it. Their readers (`flag_step.cpp`, `server/flag_denials.cpp`, `animation/arm_reach.cpp`) need no edit.
- `resolveFlagTouches` (`flag_step.cpp`): CAPTURE takes the first flag for which `flagIsOwn` holds and requires it `k_home`; GRAB skips own flags; RETURN handles own flags only.
- `src/unbound/physics/flag.hpp` `initialFlags(map)` copies `team_id` and `stand` from each stand.
- `src/unbound/sync/serialization.cpp` `putFlag`/`getFlag`: team u8, phase u8, stand, position, velocity, holder, return timer, launches, plant normal. `k_snapshot_format_version` is 90 in `serialization.hpp`.
- `src/unbound/physics/kernel_identity_test.cc`: `k_kernel_identity_hash` and `k_ski_lock_identity_hash`, folded over every tick's full snapshot, version byte included. Its map has stands of team 2, 1 and 1, none of team 0.
- `src/unbound/visibility/knowledge.cpp` `detectionSpheres(world, side)` places one `k_flag_stand_detection` (`unbound/game/knowledge.hpp`: full range 100 m, sparse range 250 m) at the stand of every flag with `spawn.team_id == side.team_id`, whatever its phase, for a numbered side. `sphereQuarters` and the round knowledge read the spheres from there. The target already depends on `//unbound/kinematics:flag`.
- No issue file is closed.

## Design

- **Constant.** `k_flag_no_zone = -1` in `unbound/game/flag.hpp`. `src/unbound/physics/flag.hpp` pins it with `static_assert(k_flag_no_zone == k_objective_unlinked)`, since `unbound/state` cannot include `world`.
- **Field order.** Each new field is the last member of its struct, so existing aggregate initialisers keep their meaning.
- **Capture.** The carrier's home flag is the first flag with `spawn.team_id == agent.spawn.team_id`, for a numbered agent team. Do not use `flagIsOwn` there: it is also true for an owned zone's flag, whose stand must not count.
- **Owner.** Written in one place, the CAPTURE branch, and only for a zone flag. GRAB, RETURN, drops, throws, the timer return and `launchFlagProjectile` leave it alone.
- **Events.** Every emission site sets `zone_index` from the flag's `spawn`. Build the event in one file-local helper rather than extending eight initialisers.
- **Wire.** `putFlag` writes `zone_index` as i16 directly after `team_id`, and `owner_team` as u8 directly after `phase`; `getFlag` reads in that order. `k_snapshot_format_version` goes up by one from the branch's value at that time.
- **Detection** (the developer's choice, 2027-01-01). `detectionSpheres` takes every flag with `flagTeam(flag) == side.team_id`, a zone flag with the new `k_zone_stand_detection`. That constant is written as half of `k_flag_stand_detection`'s two ranges (50 m and 125 m today), so it follows a retuned home stand. As at home, the flag's phase does not matter: an owned zone detects while its flag is being carried away, until the enemy captures it.
- No new dependency edge between modules; `//unbound/state:events` gains the dep `//unbound/game:flag`. No thread, config key or binding.

### Public API sketch

`unbound/game/flag.hpp`:

```cpp
/// \brief `FlagSpawn::zone_index` and `FlagEvent::zone_index` of a flag that captures no zone.
inline constexpr std::int32_t k_flag_no_zone = -1;
```

`unbound/state/flag.hpp`:

```cpp
/// \brief What a flag is for the whole session: its team, its stand and the zone it captures.
struct FlagSpawn {
    std::uint8_t team_id = 1;
    Vec3Point<ExactLength> stand;
    /// Index into `GameMap::zones` of the zone this flag captures (`MapObjective::zone_index`), or
    /// `k_flag_no_zone`. A flag with a zone (a zone flag) has `team_id` 0. Rides the wire.
    std::int32_t zone_index = k_flag_no_zone;
};
// FlagLive, new last member:
    /// The team that owns a zone flag: 0 = nobody, else the numbered team that captured it last.
    /// Always 0 for every other flag. Written only by the CAPTURE of `resolveFlagTouches`. Rides
    /// the wire.
    std::uint8_t owner_team = 0;
```

`unbound/state/events.hpp`, new last member of `FlagEvent`, and one sentence in its `\brief` ("`zone_index` is the flag's `FlagSpawn::zone_index`"):

```cpp
    std::int32_t zone_index = k_flag_no_zone;
```

`unbound/kinematics/flag.hpp`:

```cpp
/// \brief Whether `flag` captures a zone: `flag.spawn.zone_index != k_flag_no_zone`. Pure.
[[nodiscard]] constexpr bool isZoneFlag(FlagState const& flag);

/// \brief The team `flag` belongs to right now: `spawn.team_id` when that is a numbered team, else
///   `live.owner_team` (0 = nobody: the MERC flag, and a zone flag no team owns). Pure; ignores
///   phase.
[[nodiscard]] constexpr std::uint8_t flagTeam(FlagState const& flag);

/// \brief Whether `flag` is the own flag of an agent on `agent_team`: `agent_team` is a numbered
///   team (not `k_merc_team`) and equals `flagTeam(flag)`. A team 0 agent has no own flag: to it
///   every flag, a team 0 flag included, is another team's. Pure; ignores phase.
[[nodiscard]] constexpr bool flagIsOwn(FlagState const& flag, std::uint8_t agent_team);
```

`flagHandleable` keeps its code and its contract.

`src/unbound/physics/flag.hpp`, `initialFlags`: "`team_id`, `stand` and `zone_index` copied from the objective"; `owner_team` stays 0.

`src/unbound/physics/flag_step.hpp`, `resolveFlagTouches`, rule (1) reads:

```
(1) CAPTURE -- an agent on a numbered team with arm_item == k_flag touching (flagTouches) with a
  clear line (flagLineClear) its team's flag, the first flag with spawn.team_id == the agent's team,
  while that flag is k_home, returns the flag it carries to that flag's own stand and releases the
  arm (k_captured). When the carried flag is a zone flag (isZoneFlag), its owner_team becomes the
  agent's team; the owner_team of every other flag never changes. A zone flag the agent's team owns
  is not its team's flag: its stand captures nothing. A team 0 agent never captures.
```

Rules (2) and (3) keep their wording; add: "So a zone flag nobody owns is grabbed by every team and returned by none; an owned one is returned by its owner while `k_dropped` or catchable, is never grabbed by its owner, and is grabbed by every other team, at its stand too. GRAB and RETURN keep `owner_team`." In `advanceFlags`, add to the timer return: "`owner_team` is kept". Every `FlagEvent` mentioned in this header carries the flag's `zone_index`; say so once in the file comment.

`src/unbound/sync/serialization.hpp`, added to the `@throws` list of `deserializeWorldState`:

```
  - a flag `FlagSpawn::zone_index` below k_flag_no_zone, message "deserialize: bad flag zone_index"
  - a `FlagLive::owner_team` byte above k_max_teams, message "deserialize: bad flag owner_team"
```

and to the layout paragraph of `k_snapshot_format_version`: "A flag record starts `u8 team_id, i16 zone_index, u8 phase, u8 owner_team`". Precondition of `serializeWorldState`: every flag's `zone_index` fits i16.

`unbound/game/knowledge.hpp`:

```cpp
/// \brief The sphere of the stand of a zone flag, sensing for the team that owns the zone: half of
///   `k_flag_stand_detection`'s full range and half of its sparse range.
inline constexpr DetectionSphere k_zone_stand_detection{k_flag_stand_detection.full_range / 2.0,
                                                        k_flag_stand_detection.sparse_range / 2.0};
```

`src/unbound/visibility/knowledge.hpp`, `detectionSpheres` (and the same rule in `sphereQuarters`' clause (a)):

```
Numbered side: first one sphere at flag.spawn.stand per world.flags entry with flagTeam(flag) ==
  side.team_id (whatever its phase), in world.flags order: k_zone_stand_detection for a zone flag
  (isZoneFlag), k_flag_stand_detection for every other. A zone flag nobody owns gives no sphere to
  any side. The rest is unchanged.
```

### Blast radius

Dependents (`bazel query 'rdeps(//..., <target>)' | wc -l`, at 7047ed60f):

| Target | Dependents |
|---|---|
| `//unbound/game:flag` | 1154 |
| `//unbound/state:flag` | 871 |
| `//unbound/state:events` | 668 |
| `//unbound/kinematics:flag` | 593 |
| `//unbound/game:knowledge` | 569 |
| `//src/unbound/visibility:knowledge` | 40 |
| `//src/unbound/physics:types` (`physics/flag.hpp`) | 505 |
| `//src/unbound/physics:sim` | 492 |
| `//src/unbound/sync:serialization` | 374 |

The headers under `unbound/` and `physics/flag.hpp` change in step 1 only, so the tree rebuilds once. Size: 14 files (`game/flag.hpp`, `game/knowledge.hpp`, `state/flag.hpp`, `state/events.hpp`, `state/BUILD.bazel`, `kinematics/flag.hpp`, `physics/flag.hpp`, `flag_step.hpp/.cpp`, `serialization.hpp/.cpp`, `kernel_identity_test.cc`, `visibility/knowledge.hpp/.cpp`), most of them a few lines, about 50 coder turns. That is slightly over the usual file and module limit: state, rule and wire of one datum cannot land apart without a client that predicts wrongly, and detection is one condition on top.

### Derived data

- `k_snapshot_format_version`: updated here. `docs/STATUS.md`'s version block follows at merge (orchestrator).
- `k_kernel_identity_hash` and `k_ski_lock_identity_hash`: both rewritten in step 3, because the layout and the version byte are hashed. They must hold unchanged through step 2: no scenario has a zone flag. `k_game_versions` is not touched.
- Recorded replays of older builds stop loading, as with every snapshot version.
- Agent entry tables (`tools/entry_tables`), baked maps, hold tables, layouts: none.

## Acceptance criteria

1. `flagTeam`, `isZoneFlag` and `flagIsOwn` are as sketched; no other function decides whose flag a flag is for a touch.
2. A captured zone flag is `k_home` at its stand with `owner_team` = the capturer's team.
3. No statement outside the CAPTURE branch of `resolveFlagTouches` and `getFlag` assigns `owner_team`.
4. Touching the stand of an owned zone flag while carrying any flag captures nothing.
5. On a map without a linked stand, every touch gives the result it gives today: `kernel_identity_test.cc` is unchanged in every commit before the one that changes the snapshot layout.
6. Every `FlagEvent` carries its flag's `zone_index`.
7. A world with zone flags survives serialize -> deserialize with both fields equal; both range checks throw their messages.
8. `k_snapshot_format_version` is one higher, and both hashes are updated in that same commit, whose message says that only the layout moved them.
9. An owned zone flag gives its owner's side one `k_zone_stand_detection` at its stand in every phase, and no other side one; both ranges are computed from `k_flag_stand_detection`, not written as numbers.

## Test contract

- `flagTeam`: team 1 and 2 flags (whatever `owner_team` holds); a team-0 flag with owner 0, 1, 2.
- `isZoneFlag`: `k_flag_no_zone`, 0, a positive index.
- `flagIsOwn` / `flagHandleable`: zone flag with owner 0, 1, 2 x agent team 0, 1, 2 x every phase. Unowned: handleable by all while home or dropped. Owned: its owner only while dropped; every other team while home or dropped. Carried and flying: nobody.
- `initialFlags`: a linked and an unlinked stand; `owner_team` is 0.
- `resolveFlagTouches`, on a map with a stand of team 1, of team 2 and two linked team-0 stands:
  - carrier of an unowned zone flag at its own team flag, home: captured, owner = its team, arm released, event with `flag_team` 0, `agent_team` the capturer's and the right `zone_index`;
  - the same with its team flag carried or dropped elsewhere: nothing;
  - carrier of the other zone's flag, and carrier of the enemy team's flag, at the stand of a zone flag its team owns: nothing;
  - carrier of the enemy team's flag at its own team flag: captured as before, no `owner_team` changes;
  - owner at its zone flag, home: nothing; dropped: returned, owner kept; flying and catchable: returned, owner kept;
  - enemy at an owned zone flag, home: grabbed, owner kept; its capture then changes the owner to the enemy;
  - unowned and dropped: grabbed by either team, returned by neither;
  - an unlinked team-0 flag captured by a numbered agent keeps `owner_team` 0.
- `advanceFlags`: the timer return of an owned zone flag keeps the owner, and its event carries the `zone_index`; so do the events of a drop and a throw.
- Snapshot: round trip with owner 0 and `k_max_teams`, zone `k_flag_no_zone` and 0; owner `k_max_teams + 1` and zone `k_flag_no_zone - 1` throw on decode.
- `k_zone_stand_detection`: each range is half of the home stand's.
- `detectionSpheres` / `sphereQuarters`: a zone flag with owner 0, 1, 2 x side 1, 2 and a teamless side, in every phase, gives the owner's side one zone sphere at the stand and nobody else any; a team flag beside it keeps its full sphere and the order is `world.flags`' order; an unlinked team-0 flag gives none. An enemy 1 mm inside and 1 mm outside the zone sphere's sparse range (capsule centre at stand height, no other sphere near) gives at least one quarter and 0; one inside its full range gives all.
- Smoke scenario through `stepWorld`: an agent of team 1 walks or skis off a linked stand with the flag to its own stand (place the stands a few metres apart), captures it, and an agent of team 2 then takes it from the stand. The state after each step is serialized and decoded, and the decoded world steps to the same flags as the original.
- Do not test: the numeric snapshot version, byte offsets, the hash values beyond the identity test itself.

## Playtest steps

None: nothing seeds a zone's flag in a match before the 2b plan. Supersedes none.

## Sequencing

Each step builds on its own, passes the existing tests and ends in a commit.

1. `k_flag_no_zone`, the three struct members, `isZoneFlag`, `flagTeam`, `flagIsOwn`, `initialFlags` with its `static_assert`, the dep of `//unbound/state:events`, `k_zone_stand_detection`.
2. `flag_step.hpp/.cpp`: the CAPTURE rule, the owner, `zone_index` in every event. Both kernel hashes still hold; if one moves, the change is wrong.
3. `serialization.hpp/.cpp`: the two fields, their checks, the version; the two hash constants from the failing test's output.
4. `visibility/knowledge.hpp/.cpp`: the zone sphere.

Not beside another plan that changes the snapshot layout or the kernel.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim is cited from code read for this plan (piece 1's part from its plan).
- [x] Geometric, manoeuvre or search premises: none; derived data is listed.
- [x] Playtest steps: none needed.
- [x] Playtest and issue IDs: none used; no "with tests" in coder steps.
- [x] No new module edge; no include cycle.
- [x] Blast radius filled in; shared-header edits are step 1; 14 files, slightly over the limit, with the reason.
- [x] Simulation invariants hold: `stepWorld` stays pure, the new state is integral and on the wire.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
