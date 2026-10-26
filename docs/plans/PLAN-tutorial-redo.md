# PLAN-tutorial-redo: "press M" -- pick a restart spot and a suit, redo the legs

Status: ready (after PLAN-tutorial-legs, which has landed; in parallel with PLAN-tutorial-terrain)
Pair: normal
Backlog source: docs/backlog/PRIO1-tutorial-major-overhaul.md ("possibility to re-do the second phase with any armor (teach N and respawn position; no weapon select yet)"; "Learning nugget once E was done: press M for map, now respawn positions are choosable, L/M/H is choosable -> player is encouraged to re-try parcour with medium/heavy")
Concept sources: guidance/unbound - armors - public summary.csv (light/medium/heavy as the player's choice); guidance/unbound - loadout.csv row `general,"players can choose from three armor classes: light, medium and heavy ... Slots in comon: melee, sidearm and small weapon slots; arm-slot and pack-slot are also available to all."` (why every leg's tools fit every suit). Series: plan 6 of 9.
Owner of the plan: planner + developer.

## Goal

After leg E the tutor teaches the real map screen. M opens the spawn screen; the player picks one of the restart spots the course has unlocked (the roof and pillars A–D) and a suit (keys 1–3). On the next death or K the tutor respawns them there, in that suit, with the tools of the leg that starts there. This repeats until they pick again. The checklist does not rewind. It is the backlog's "re-try the parcour with medium/heavy" and the first time the player uses the game's real spawn screen.

## Decided with the developer

- The real map/spawn screen. The pick goes to the tutor, never the ordinary local respawn path (which would rebuild the server and wipe the course).
- A pick takes effect on the next death or K, as an alive re-pick does in the real game.
- The chosen suit lasts until changed: every later tutor respawn uses it.
- Every unlocked anchor is pickable: the roof-edge spot and pillars A–D once E is done, and each later section's respawn as its plan marks it.
- Weapons are not chosen: the tutor gives the row's tools in the chosen suit. Only the suit of the picked loadout counts.

## Scope

- In:
  - phase `k_map` after `k_leg_e`, with the unlock `k_map_screen`, its gate, the `{map}` placeholder and the completion rule `k_spawn_picked`;
  - `Step::pickable` on the anchors' rows;
  - `GameServer::setZoneOwners`;
  - the pure `pickableZoneOwners`;
  - `TutorialDirector::notePick` and the respawn suit and tools;
  - the shell: M and the spawn screen's loadout keys open in the tutorial with the gate; a tutorial publish is always reserve-only; the spawn screen stays up in the tutorial when M opened it;
  - the session: every RespawnRequest in a tutorial session goes to `notePick` and is swallowed;
  - melee reach by the ego's own suit;
  - per-suit validity of every row's weapons; per-suit wall-lock and hook tests.
- Out (follow-ups, do not add):
  - N, the loadout screen (range-bots plan);
  - weapon choice;
  - an immediate teleport on pick;
  - picks while dead (M opens the screen, but the funnel has no team step done in the tutorial, so the confirm does nothing; the tutor respawns within its delay anyway);
  - in-place suit change (armory);
  - per-suit leg C and D tests (terrain plan and playtest);
  - the heavy on leg B (the developer's playtest);
  - any map change.

## Current state

- `src/unbound/tutorial/steps.hpp`:
  - phases end `... k_leg_d, k_leg_e, k_done`; `k_phase_count` 29;
  - `Unlock` ends `k_melee, k_teams, k_count`;
  - every row's `weapons` is validated for light only;
  - the rows `k_roof` and `k_leg_a..k_leg_e` have target zones with linked spawn zones (`roof_edge`, `pillar_a..d`, `roof`).
- `src/unbound/tutorial/director.{hpp,cpp}`:
  - respawns are `spawnBodyAtAnchor(Loadout{k_light, step(m_phase).weapons}, 0)`, then `setAgentArm`;
  - the anchor moves on completing a phase with `respawn_after`;
  - `meleeReachesBlock(swing, k_light, ...)`.
- `src/unbound/server/game_server.hpp`: `zoneOwners()` holds the authored owners outside slice wars, set by `setModeRules`; `matchStateData()` carries them; there is no setter.
- `rules/spawn_select.hpp`: `spawnPickRefusal` refuses a point whose spawn zone's linked zone is `k_zone_closed` (`effectiveSpawnZoneTeam`); the map screen paints owners the same way (`shell/frame_assembly.cpp`).
- `shell/routing.cpp` (`RouteStage::k_map`, `k_funnel_keys`, `k_keypad_loadout`, `k_loadout_screen`): all closed by `!session.tutorial_active`.
- `shell/funnel.cpp`: `beginFunnelFrame` forces `app_mode = k_playing` every frame in a tutorial. `MapKey` opens the spawn screen with `map_edit_mode` while alive; `publishRespawn` in `map_edit_mode` issues a `reserve_only` RespawnRequest (`shell/funnel_state.cpp`).
- `app/session.cpp` (local physics thread):
  - a `reserve_only` RespawnRequest is swallowed;
  - any other RespawnRequest replaces the whole `GameServer` ("Fresh authoritative world on respawn");
  - `tutorial.director->beforeTick` runs a few lines later.
  - This loop has no unit seam (issue 26-10-25-14 notes the same for voice).
- `ui/tutorial_view.hpp`: `TutorialGates` has no map gate; `TutorialKeyNames` has no `map`.
- `GameServer::setAgentArm` follows the fresh-spawn rule for the arm slot (an entry only for a `k_weapon` arm).
- Issue 26-10-26-20 (a): the wall lock needs a 2 m/s drift toward the wall in tests.

## Design

### Course (steps.hpp)

- New `Phase::k_map`, between `k_leg_e` and `k_done`; `k_phase_count` 30.
  - target zone: none;
  - rule: `CompletionRule::k_spawn_picked`, new: the director accepted a pick (`notePick`) since this step's entry;
  - entry: none; weapons `k_w4`, slot 2; task group 7; opens `Unlock::k_map_screen`, new, before `k_count`.
  - task: "Pick a restart spot on the map".
  - message: "Press {map} for the map. Click a pillar or the roof to restart from, and pick a suit: 1 light, 2 medium, 3 heavy. Close the map and press {respawn}: you start there in that suit, with that leg's tools. Redo the legs as often as you like."
- `Step` gains `bool pickable = false`: completing this row makes its target zone's linked spawn zone (`CourseMap::respawn_after`) pickable on M. It is true on `k_roof`, `k_leg_a`, `k_leg_b`, `k_leg_c`, `k_leg_d` and `k_leg_e`. Later plans set it on their own anchor rows.
- Every row's `weapons` passes `validateLoadout` for light, medium and heavy: today's sets use only melee, side arm, small and arm positions. steps.hpp's `Step` doc says so.

### Server

`GameServer::setZoneOwners(owners)` replaces the live owners between ticks (API below). The next `setModeRules` or `resetWorld` restores the authored owners, as today. The wire is unchanged: `k_match_state` already carries `zone_owners`.

### Pickability (course.hpp, director)

- `pickableZoneOwners(map, pickable_spawn_zones)` (pure, below) closes every course zone that some spawn zone links to, unless one of its linked spawn zones is in the pickable set; every other zone keeps its authored owner. So the 2D anchors and the locked leg anchors read closed on the map screen and are refused by the real picker, with no new UI.
- The director keeps `m_pickable_spawn_zones` (ascending, unique). Completing a row with `pickable` and a `respawn_after` adds that spawn zone, and remembers the phase that unlocked it.
- On its first `beforeTick`, and whenever the set changed since, the director calls `server.setZoneOwners(pickableZoneOwners(map, set))`.

### The pick

`TutorialDirector::notePick(x_mm, y_mm, suit)`, called by the physics thread between ticks:
- ignored unless (x, y) lies in the footprint of a spawn zone in the pickable set (`pointInOrOnPlanShape`);
- otherwise:
  - the respawn anchor becomes that spawn zone;
  - the respawn suit becomes `suit`, and stays until the next accepted pick;
  - the respawn tools become `step(p + 1)`'s `weapons` and `spawn_slot`, where p is the phase whose completion unlocked that zone: the tools of the leg that starts there (roof edge: A's; A: B's, disc in hand; C: D's rubber arm; D: E's grapple; roof: `k_map`'s);
  - `k_spawn_picked` is satisfied.
- The next director respawn (death, or K, which is a suicide) uses anchor, suit and tools; nothing teleports.
- A later phase completion that moves the anchor returns the tools to `step(m_phase)`; the suit stays.
- Until the first pick, the suit is light and the tools are `step(m_phase)`, exactly as today.
- Every (re)spawn is `spawnBodyAtAnchor(Loadout{respawn suit, tools.weapons}, 0)`, then `setAgentArm(0, tools.weapons[k_arm])`, then the slot from `tools.spawn_slot`.

The melee lesson's `meleeReachesBlock` uses the swinging ego's own `spawn.suit_type`. It is light there in practice, but the code no longer assumes it.

### Shell

- `ui::TutorialGates::map_screen` (true from `k_map`; all true once completed) and `ui::TutorialKeyNames::map` (`bind_map`, placeholder `{map}`); `gatesFor` maps `Unlock::k_map_screen`. The app fills `map` where it fills the other names.
- `shell::RouteContext` gains `tutorial_map_screen`. shell.cpp sets it to `tutorial_view.gates.map_screen || tutorial_view.completed`.
- `RouteStage::k_map` and `RouteStage::k_funnel_keys` replace `!session.tutorial_active` with `(!session.tutorial_active || context.tutorial_map_screen)`. The keypad loadout keys and N stay closed in the tutorial.
- `beginFunnelFrame`: in a tutorial, `app_mode` becomes `k_playing` unless `screen.spawn_screen_by_map_key` is set. M opens the screen and the funnel keeps it up.
- `publishRespawn`: in a tutorial session every publish takes the reserve-only branch: it issues `reserve_only`, ends `map_edit_mode` and returns to play, returning false. A tutorial publish therefore never sets `published_spawn`, never moves the active slice and never asks for a server rebuild.

### Session (app/session.cpp)

When `tutorial.director != nullptr`, every new RespawnRequest (`reserve_only` or not):
- calls `tutorial.director->notePick(x of respawn.initial_state's position, its y, respawn.loadout.suit)`;
- is swallowed: it never builds a new `GameServer`.

This sits where the reserve-only swallow is today, before `beforeTick`. A one-line comment states why: the tutorial's world must survive.

### Dependencies

No new edges:
- shell already reads `ui:tutorial_view`;
- app calls the director;
- the director reaches server, world and rules.

No wire or kernel change.

The orchestrator updates:
- KEYS.md Tutorial: M and the map screen's 1-9 from the map step on; N still inert;
- STATUS's Tutorial bullet;
- PLAYTEST.

### Public API sketch

`src/unbound/server/game_server.hpp`:

```cpp
/// \brief Replaces the live per-zone owners (zoneOwners(), what spawn picks and k_match_state
///   read) between ticks. The tutor's way to open and close spawn spots.
/// \pre Between ticks. `owners.size() == map().zones.size()` and every entry is in
///   [0, k_max_teams] or k_zone_closed; the active mode is not slice wars (whose front owns the
///   zones). A violation returns false and changes nothing.
/// \detail Lasts until the next setModeRules or resetWorld, which restore the authored owners.
///   Returns true on success; matchStateData() carries the new owners from then on.
[[nodiscard]] bool setZoneOwners(std::vector<std::uint8_t> owners);
```

`src/unbound/tutorial/course.hpp`:

```cpp
/// \brief The zone owners that make exactly `pickable_spawn_zones` pickable among the course's
///   anchors.
/// \detail One entry per map.zones, in map order. A zone of kind k_course to which at least one
///   spawn zone links (spawn_zones[s].zone_index) is k_zone_closed unless some spawn zone linked
///   to it is in `pickable_spawn_zones`, in which case it keeps its authored owner_team. Every
///   other zone keeps its authored owner_team. Indices in `pickable_spawn_zones` that are out of
///   range or unlinked are ignored. Pure.
[[nodiscard]] std::vector<std::uint8_t> pickableZoneOwners(
    GameMap const& map, std::span<std::size_t const> pickable_spawn_zones);
```

`src/unbound/tutorial/director.hpp`:

```cpp
/// \brief A spawn pick from the map screen, handed over by the physics thread between ticks.
/// \detail Ignored unless (x_mm, y_mm) lies inside (boundary included) the footprint of a spawn
///   zone in pickableSpawnZones(). Accepted: that spawn zone becomes the respawn anchor; `suit`
///   becomes the respawn suit until the next accepted pick; the respawn tools become the row after
///   the phase whose completion unlocked that zone (its weapons and spawn_slot); a k_spawn_picked
///   step completes on the next afterTick. Nothing moves now: the next director respawn (death
///   or K) uses them. A later phase completion that moves the anchor returns the tools to the
///   active row's; the suit stays.
/// \pre Between ticks; `suit` is a valid suit.
void notePick(double x_mm, double y_mm, suit::SuitType suit);

/// \brief The spawn zones pickable on the map screen, ascending: each completed row with
///   `pickable` adds its respawn_after spawn zone. Empty until k_roof completes.
[[nodiscard]] std::span<std::size_t const> pickableSpawnZones() const;
```

The `beforeTick` `\detail` adds:
- on the first call, and whenever the pickable set changed, `setZoneOwners(pickableZoneOwners(...))`;
- respawns use the respawn suit and tools;
- melee reach uses the ego's suit.

The `afterTick` `\detail` adds `k_spawn_picked`.

`src/unbound/tutorial/steps.hpp`:
- `Phase::k_map`;
- `CompletionRule::k_spawn_picked` ("the director accepted a pick, notePick, since this step's entry");
- `Unlock::k_map_screen`;
- `Step::pickable` ("completing this row makes its respawn_after spawn zone pickable on the map screen");
- the `targetZoneName`, `taskGroup` and `weaponsForPhase` docs extended for `k_map` (none, 7, the grapple set).

`src/unbound/ui/tutorial_view.hpp`:
- `TutorialGates::map_screen`: "Lets the map key (bind_map) and the map screen's loadout keys through: from k_map on." The struct's gate list in `\detail` is updated.
- `TutorialKeyNames::map` (`bind_map`, `{map}`); the `TutorialView` placeholder list gains `{map}`.

`src/unbound/shell/routing.hpp`: `RouteContext::tutorial_map_screen` ("the tutorial lets M and the map screen's loadout keys through: its map gate is open or it is completed; false outside a tutorial"). The k_map and k_funnel_keys rows of `routeEventStep`'s `\detail` name it.

`src/unbound/shell/funnel.hpp` / `funnel_state.hpp`:
- `beginFunnelFrame` `\detail`: "In a tutorial app_mode becomes k_playing unless screen.spawn_screen_by_map_key."
- `publishRespawn` `\detail`: "In a tutorial session (session.tutorial_active) the request is always reserve_only, as in map_edit_mode; the result is false."

## Acceptance criteria

1. `k_steps` has 30 rows. `k_map` sits between `k_leg_e` and `k_done` with the row of Design. `pickable` is true on exactly `k_roof` and `k_leg_a..k_leg_e`. Every row's weapons pass `validateLoadout` for all three suits.
2. Before `k_map` the map gate is closed and M does nothing in the tutorial. From `k_map` on, M opens the real spawn screen and it stays up.
3. On that screen:
   - spots other than the unlocked anchors read closed and are refused;
   - the unlocked anchors are accepted;
   - keys 1-3 pick light, medium and heavy;
   - confirming returns to play without moving the player.
4. After an accepted pick, the next K or death respawns the ego at the picked anchor in the picked suit with that leg's tools (pillar C picked: the rubber arm; pillar D: the grapple; A: the disc in hand). The respawn after that is the same, until another pick. The checklist and the current phase are unchanged by picks.
5. `k_map` completes on the first accepted pick; then `k_done` completes the course as before.
6. In a tutorial session no RespawnRequest ever replaces the server: blocks, boss and course state survive a pick.
7. `GameServer::setZoneOwners`, `pickableZoneOwners` and `notePick` behave per their contracts for every class of the test contract.
8. In `tutorial_map_test`, the medium and heavy suits wall-lock on each leg A wall (with the 2 m/s drift of issue 26-10-26-20 (a)) and hook orb 1 from D.
9. `tools/run_tests.sh`, `check_docs_refs`, `dependency-graph.sh --check` and `unused_deps.py --check` pass.

## Test contract

Do not pin:
- the message text;
- private director state;
- concrete map indices (resolve them by zone name);
- spawn-zone coordinates beyond "inside its footprint".

`GameServer::setZoneOwners` (server tests):
- a valid vector on a roam server is applied: `zoneOwners()` and `matchStateData().zone_owners` equal it;
- `spawnPickRefusal` with `zoneOwners()` refuses a point in a spawn zone whose linked zone is closed;
- `setModeRules` afterwards restores the authored owners;
- rejected, unchanged: wrong size (one short, one long); an entry above `k_max_teams` that is not `k_zone_closed`; slice wars active.

`pickableZoneOwners` (course_test, on the baked map and on a small hand-built map):
- an empty set closes every course zone with a linked spawn zone and leaves capture zones and unlinked course zones at their authored owners;
- a set holding pillar_a's spawn zone opens `pillar_a` only;
- two spawn zones linked to one zone, with one of them in the set: open;
- out-of-range and unlinked indices are ignored;
- the size equals `map.zones.size()`.

Director (director_test, via the existing harness and `advanceTo`):
- `pickableSpawnZones()`: empty before `k_roof` completes. At `k_map` it holds the six spawn zones linked to `roof_edge`, `pillar_a`..`pillar_d` and `roof`, and the server's `zoneOwners()` equal `pickableZoneOwners` of that set.
- At `k_map`:
  - `notePick` inside pillar_c's spawn zone with medium, then K and the delay: the respawned ego is medium, inside pillar_c's spawn zone, with `arm.item == k_grenade` and the rubber `arm_weapon`, and a full pouch for medium;
  - another death respawns it the same way;
  - `notePick` inside pillar_d's spawn zone with heavy: the next respawn is heavy with the grapple.
- `notePick` outside every spawn zone, or inside a locked one (the start zone), changes nothing (next respawn as before) and does not complete `k_map`.
- `k_map` completes on the first accepted pick, and `view().completed` follows on `k_done`.
- `view().gates.map_screen`: false before `k_map`, true from it on.
- Melee: at `k_melee`, an ego swing reaching the block removes it (unchanged), with the reach computed for the ego's suit. Covered by the existing test.

steps_test:
- all rows valid for all three suits;
- `unlocksAt(k_map)` has `k_map_screen` and `unlocksAt(k_leg_e)` does not;
- `gatesFor` maps `map_screen`;
- `pickable` rows all have target zones with linked spawn zones on the baked map.

Shell (routing_test, funnel tests):
- tutorial active with `tutorial_map_screen` false: M yields no MapKey, and the map screen's digit keys yield no ChooseLoadout;
- with it true: M yields MapKey in play and SpawnScreenExit on the spawn screen, and the digits yield ChooseLoadout;
- outside a tutorial: unchanged.
- `beginFunnelFrame` in a tutorial keeps the spawn screen while `spawn_screen_by_map_key`, and forces play otherwise.
- `publishRespawn` in a tutorial session issues `reserve_only`, returns false and leaves `published_spawn` unset, also outside `map_edit_mode`.
- `substituteKeyNames` resolves `{map}`.

Map test: the existing wall-lock and hook tests extended to medium and heavy (criterion 8). If a heavy or medium case fails, do not commit it red and do not reshape the map. File the numbers as an issue and report.

Smoke: in director_test, advance to `k_map`, `notePick` pillar_a with heavy, kill the ego, and check the respawned heavy at A with the disc in hand. Then advance through `k_done`. The session's swallow has no unit seam; criterion 6 is confirmed by the playtest.

## Playtest steps

P-MOD-15 extension (tutorial; continue after leg E):
1. The map step appears. Press M: the real spawn screen opens and stays up. The 2D start spots read closed; the roof spot and pillars A–D are open.
   - wrong: the screen flashes and closes; closed spots accept a click.
2. Press 2 (medium) and click pillar A's spot. Close the map: you stay where you are and the task completes ("Part 1 complete" follows). Press K: you respawn on A as medium, disc in hand.
3. Leg B as medium: the disc jump should just make it. Then pick C as heavy and press K: heavy on C with the rubber grenade.
4. Kill yourself twice: both respawns are heavy on C.
5. Blocks and the boss's body state survive every pick (look back into the rooms; the doors stay open).
6. 720p and 1080p: the map step's message fits the prompt area.
7. Developer (the issue 26-10-26-15 decision): leg B as heavy, with feathering.

## Sequencing

Each step builds and passes `tools/run_tests.sh` on its own.

1. `GameServer::setZoneOwners` plus server tests.
2. `ui/tutorial_view.hpp`: `map_screen`, `map` and `{map}` substitution; app fills `map`; ui tests.
3. Course:
   - `steps.hpp`: `k_map`, `k_spawn_picked`, `k_map_screen`, `pickable`, and all-suit validity;
   - `course.hpp`: `pickableZoneOwners`;
   - director: `notePick`, `pickableSpawnZones`, owners, respawn suit and tools, melee suit;
   - steps, course and director tests.
   - It needs steps 1 and 2.
4. Shell: `RouteContext::tutorial_map_screen` and the two stages, `beginFunnelFrame`, `publishRespawn`; shell tests.
5. Session: the tutorial RespawnRequest goes to `notePick` and is swallowed. Needs step 3.
6. Map test: medium and heavy wall lock and hook.

It runs in parallel with PLAN-tutorial-terrain. They share only `src/unbound/tutorial/steps.hpp`: terrain edits `k_leg_c`'s two strings, this plan adds a row and enum values, so merge them one after the other. Do not run it in parallel with armory, range-bots or finale.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source: the suit keys 1-3 are the funnel's existing suit defaults (KEYS.md); there are no new constants.
- [x] No new dependency edge.
- [x] Simulation invariants hold: no stepWorld change; `setZoneOwners` and respawns are between-tick server edits.
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.
