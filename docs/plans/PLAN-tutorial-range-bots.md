# PLAN-tutorial-range-bots: six scripted target bots in the atrium

Status: ready (after PLAN-tutorial-armory)
Pair: normal
Backlog source: docs/backlog/PRIO1-tutorial-major-overhaul.md "Bots in SE building" (the SW building's atrium):
- "one heavy-suit bot in the south of the atrium that jumps, hovers at low height until its energy is depleted and lands, waits until the e is full again; repeat. If it dies, it respawns 5s later (in spawn hold, then releases)";
- "two medium-suit bots in the middle of the atrium standing 8m apart. These jump and jet up until depleted, fall down (jet a bit before landing for no fall damage). Once the one has landed, the other flies up. If they are shot of place, they return to their position and repeat the jumping ritual. Also do respawn as the heavy once dead.";
- "three light-suit bots in the north of the atrium running in a 10m diameter circle (one every 60 degree as target position); they are dashing sporadically in one of the 6 forward/forward upward directions (not all at once, and not the same directions, just roughly one every 2s, bee-lining afterwards towards the target position)";
- "special case protector turret, if you walk there, an enemy protector turret spawns next to the heavy bot";
- "target will be north-tunnel entrance once every bot was destroyed once".

Concept sources: guidance/unbound - movement.csv rows `direction + 2x jet,"dash in that direction (short burst, less energy-efficient but more punch)"`, `only jet,apply force that cancels gravity (used to hover)`, and `'direction' is the linear combination of x,y and z-axis` (the dash directions); guidance/unbound - armors - public summary.csv (the three suits' flight). Series: plan 8 of 11.
Owner of the plan: planner + developer.

## Goal

The armory's hall gets moving targets, one cluster per suit, that show how each suit flies:
- a hovering heavy;
- two mediums taking turns at full jet climbs;
- three lights running a ring and dashing.

They are CORE, never shoot, and respawn 5 s after dying. The tutor scripts them as it scripts the boss. A new step asks the player to destroy each once. The protector booth makes the heavy plant an enemy protector turret, so the player meets a turret.

## Decided with the developer

- The bots are CORE (team 1) and pure targets: they never fire, throw or melee at the player. The heavy places one protector turret only when the player takes the protector booth.
- A bot respawns 5 s after its death at its anchor, in a spawn hold that releases by itself.
- The scripted agents form one roster: id, loadout, anchor and respawn policy. The boss is its first entry (no respawn); the bots follow.
- The "sporadic" choices come from a fixed-seed generator owned by the director, so the run stays deterministic.
- The next target after the bots (the tunnel entrance) and N belong to later plans (loadout-screen, finale).

## Scope

- In:
  - map: four course zones in the atrium for the bot anchors;
  - `tutorial/bots.hpp`: the roster table and the three cluster scripts (pure);
  - the director: spawn on `k_booths` entry, inputs, deaths, respawns, the protector request, the roster tags;
  - phase `k_bots` with the rule `k_bots_destroyed`;
  - tests.
- Out:
  - N and the loadout screen (`PLAN-tutorial-loadout-screen`);
  - the tunnel entrance (finale);
  - bots outside the tutorial;
  - any change to the boss's behaviour.

## Current state

After PLAN-tutorial-armory:
- Phases end `... k_map, k_pipe, k_armory, k_booths, k_done`; `k_phase_count` 33.
- The director spawns the boss (`k_boss_agent_id` 100) on `k_boss` entry with `bossLoadout()` and drives it with `bossInput` (`tutorial/boss.hpp`). It respawns only the ego.
- `rosterIdentities()` lists the tutor (101) and the boss.
- The map has the SW building: atrium x -270..-93, y -239..-19, floor = terrain 1 m; booth zones (`booth_protector` among them).
- `GameServer`: `assignTeam`, `resetAgent`, `setInput`, `addDeployable`.
- A protector is placed by its owner's arm (stepWorld; `placedDeployable` lives in physics, which tutorial must not use), so the heavy bot carries the protector in its arm and places it itself.
- Arm throw input: `throw_held` for one tick starts the spin-up and auto-launches `k_arm_spinup_ns` later (`bossInput`'s throw). A dash is `dash_pressed` with a held direction and enough energy (`physics_world.hpp` step(): `k_dash` actions carry `thrust = (move_x, move_f, thrust_z)`).

## Design

### Map (gen_tutorial.py)

Course zones (circles, z span 0..5), no spawn zones. Redo's `pickableZoneOwners` closes course zones that have spawn zones; these have none, so they never appear on the M screen.
- `bot_heavy`: centre (-180, -200), radius 3: the south.
- `bot_medium_a`: centre (-184, -130), radius 2.
- `bot_medium_b`: centre (-176, -130), radius 2: 8 m apart in the middle.
- `bot_ring`: centre (-180, -60), radius 5 (10 m diameter): the north.

`resolveCourseMap` requires these four after the booth zones, with the usual problem lines. `CourseMap` gains `bot_heavy`, `bot_medium_a`, `bot_medium_b` and `bot_ring` zone indices.

### Roster and scripts (tutorial/bots.hpp, new `:bots` target; pure)

- Ids: heavy 102; mediums 103, 104; lights 105, 106, 107 (above the tutor's 101).
- Loadouts:
  - heavy: `{melee, none, none, none, none, k_protector}`;
  - mediums and lights: melee only.
  - All pass validateLoadout. Nobody carries a gun.
- `k_scripted_agents`: the boss (id 100, `bossLoadout()`, anchor zone "boss", respawn never), then the six bots (anchors as below, respawn after `k_bot_respawn_s` = 5.0, the draft's 5 s), with each bot's display name for its roster tag.
  - The boss keeps its own spawn trigger (`k_spawn_boss`) and script, unchanged.
- Anchors:
  - heavy: `bot_heavy`'s centre;
  - mediums: their zones' centres;
  - lights: ring points at angles 0, 120 and 240 degrees on `bot_ring`'s circle (radius 5 m).

`HoverScript` (heavy), `hoverInput(bot, anchor, protector_target, script)`:
- `k_rest`, grounded: if farther than `k_bot_home_radius_mm` (1500) from the anchor, walk toward it (yaw toward, `move_forward`). Else, if a protector placement is pending, aim at `protector_target`, set `throw_held` for one tick and clear the pending flag. Else wait until energy equals the suit's maximum, then `k_launch`.
- `k_launch`: jump on its first tick; jet with `thrust_z` +1 for `k_hover_climb_ticks` (60, about 2 m for a heavy: "low height").
- `k_hover`: jet with `thrust_z` 0 (the CSV's hover) until energy <= `k_bot_empty_fraction` (0.02) of the maximum.
- `k_fall`: no keys until grounded, then `k_rest`.

`PairScript` (both mediums), `pairInputs(a, b, anchor_a, anchor_b, script) -> {input_a, input_b}`:
- One bot is active; it starts with `a`.
- Active bot:
  - `k_home`: walk back when off its anchor;
  - `k_launch`: jump, then jet `thrust_z` +1 until energy <= `k_bot_empty_fraction` of max;
  - `k_fall`: jet `thrust_z` +1 on every tick it is below `k_brake_height_mm` (6000) above its anchor's ground with vz <= -`k_brake_speed_mm_s` (6000). This is the draft's "jet a bit before landing".
  - Once grounded it hands over: the other bot becomes active in `k_home`.
- The inactive bot walks home when displaced, else idles.
- A missing bot (dead) is skipped: the other stays active.

`RingScript` (three lights), `ringInputs(lights[3], ring_centre, script) -> 3 inputs`:
- Each light runs (yaw toward, `move_forward`) to its target point P_k (the six points at k·60 degrees on the ring) and advances k when within 1000 mm. They start at P_0, P_2 and P_4.
- Dashes, group-wide:
  - `script.next_dash_ticks` counts down; at 0 one light dashes and the counter redraws uniformly in [100, 300] ticks (1–3 s, mean 2 s: "roughly one every 2s");
  - the dasher is drawn among the live lights other than the last dasher;
  - the direction is drawn among the six other than the last direction: forward, forward-left, forward-right, each flat or upward;
  - the dash tick sets `dash_pressed`, `move_forward`, `move_left`/`move_right` per direction, and for the upward three `jet_held` with `thrust_z` +1.
  - After the dash the light simply keeps running to its target ("bee-lining").
- Draws: `s' = (1103515245·s + 12345) mod 2^31`, value `s' >> 16`, seed `k_ring_seed` = 2611. `script` holds s. Uniform in [lo, hi] is `lo + value % (hi - lo + 1)`; a choice among n is `value % n`.

Constants (engineering choices unless named): `k_bot_respawn_s` 5.0 (draft), `k_bot_home_radius_mm` 1500, `k_hover_climb_ticks` 60, `k_bot_empty_fraction` 0.02, `k_brake_height_mm` 6000, `k_brake_speed_mm_s` 6000, `k_ring_radius_mm` 5000 (draft: 10 m diameter), the dash window [100, 300] ticks (draft: about one per 2 s), `k_ring_seed` 2611.

### Director

- `k_booths`' row gets `entry = EntryEffect::k_spawn_bots` (new). On entry every bot is assigned `k_core_team` and spawned at its anchor (makeSpawnState, spawn hold `k_tutorial_spawn_hold_s`).
- Every beforeTick: live bots get their cluster's inputs (`setInput`). Dead bots count down `k_bot_respawn_s` and respawn at the anchor with the spawn hold (the hold expires by itself: "in spawn hold, then releases"); their script resets.
- Each bot death (a `DeathEvent` with that victim, any cause) marks it destroyed once.
- `k_bots`: a new phase after `k_booths`, before `k_done`; `k_phase_count` 34.
  - rule `k_bots_destroyed`: every bot was destroyed once since `k_spawn_bots`;
  - task "Destroy each target bot once";
  - message "Six target bots fly in the hall: a heavy that hovers, two mediums taking turns, three lights that dash. Destroy each of them once -- try different weapons. They come back after a few seconds.";
  - weapons `k_w4` / slot 2, group 8.
- Protector booth: when the ego enters `booth_protector` (any suit, applied or refused) while the heavy bot is alive, the director sets the heavy's pending placement. `protector_target` is the point 3 m from the heavy's anchor toward the atrium's centre (+x). The turret is the heavy's own, so it is CORE and hostile to the DEEP ego. The draft: "an enemy protector turret spawns next to the heavy bot". A new placement replaces the bot's old turret (the game's own rule).
- `rosterIdentities()` adds the six bots after the boss: name `"target-<suit>-<n>"` (heavy 1, medium 1–2, light 1–3), body `Color{200,40,40,255}`, effect `Color{255,90,60,255}` (the boss's CORE hues), uid 0.

### Dependencies

`:bots` depends on state, kinematics (angles), game and common, like `:boss`. The director depends on `:bots`. No new edge. No wire or kernel change. The orchestrator updates STATUS, PLAYTEST and MAP (new target `:bots`).

### Public API sketch

`src/unbound/tutorial/bots.hpp`:

```cpp
/// \brief How a scripted agent comes back: never (the boss) or after k_bot_respawn_s.
enum class RespawnPolicy : std::uint8_t { k_never, k_after_delay };

/// \brief One scripted agent of the course: id, display name, loadout, anchor zone name and
///   respawn policy.
struct ScriptedAgent {
    std::uint64_t id = 0;
    std::string_view name;
    Loadout loadout;
    std::string_view anchor_zone;
    RespawnPolicy respawn = RespawnPolicy::k_never;
};

/// \brief The roster: the boss (100, k_boss_name, bossLoadout(), "boss", k_never), then the heavy
///   (102, "target-heavy-1", heavy {melee, none x4, k_protector}, "bot_heavy"), the mediums (103,
///   104, "target-medium-1/2", medium melee only, "bot_medium_a"/"bot_medium_b"), the lights (105..107,
///   "target-light-1..3", light melee only, "bot_ring"); every bot k_after_delay. Every loadout
///   passes validateLoadout.
inline constexpr std::array<ScriptedAgent, 7> k_scripted_agents = { /* as documented */ };

/// \brief The heavy's script memory.
struct HoverScript { /* stage, stage_ticks, protector_pending */ };

/// \brief One tick of the hovering heavy (stages in the plan: rest, launch, hover, fall), aimed
///   along its walk or at `protector_target` when placing.
/// \detail Rest: home walk when farther than k_bot_home_radius_mm from `anchor` (horizontal);
///   else, with `script->protector_pending`, one tick of throw_held with aim_target =
///   protector_target and the flag cleared; else, at full energy (describe(suit).energy), launch.
///   Launch: jump_pressed on its first tick, jet thrust_z +1 for k_hover_climb_ticks. Hover: jet
///   thrust_z 0 until energy <= k_bot_empty_fraction * max. Fall: no keys until grounded. Never
///   fire_pressed, fire_held or melee_pressed. Deterministic. Pure but for *script.
/// \pre `script` non-null; `bot` is a living heavy.
[[nodiscard]] PlayerInputState hoverInput(PlayerState const& bot, Vec3Point<ExactLength> anchor,
                                          Vec3Point<ExactLength> protector_target, TickPoint now,
                                          HoverScript* script);

/// \brief The mediums' shared memory: which is active, its stage.
struct PairScript { /* active (0/1), stage, stage_ticks */ };

/// \brief One tick of both mediums: the active one homes, launches (jump, jet +1 until energy <=
///   k_bot_empty_fraction of max), falls (jet +1 on ticks with height above its anchor below
///   k_brake_height_mm and vz <= -k_brake_speed_mm_s), and on landing hands over; the inactive one
///   homes when displaced, else holds no keys. A null bot is dead: the other stays active and the
///   null's input is default. Never fires, throws or melees. Deterministic.
/// \pre `script` non-null; a non-null bot is a living medium.
[[nodiscard]] std::array<PlayerInputState, 2> pairInputs(
    PlayerState const* a, PlayerState const* b, Vec3Point<ExactLength> anchor_a,
    Vec3Point<ExactLength> anchor_b, TickPoint now, PairScript* script);

/// \brief The lights' shared memory: each light's target index, the dash countdown, the last
///   dasher and direction, the generator state.
struct RingScript { /* targets[3], next_dash_ticks, last_dasher, last_direction, seed */ };

/// \brief A fresh ring script: targets {0, 2, 4}, generator seeded with k_ring_seed, first
///   countdown drawn from [100, 300], no last dasher or direction. Pure.
[[nodiscard]] RingScript makeRingScript();

/// \brief One tick of the three lights: each runs to its ring point (advancing on reaching
///   within 1000 mm); the group countdown decrements; at 0 one live light other than the last
///   dasher dashes in one of the six directions other than the last (forward, forward-left,
///   forward-right, flat or with jet_held and thrust_z +1), drawn from the script's generator, and
///   the countdown redraws from [100, 300]. Null lights are dead: skipped as runners and
///   dashers. Never fires, throws or melees. Deterministic: the same inputs and script give the
///   same outputs and script.
/// \pre `script` non-null.
[[nodiscard]] std::array<PlayerInputState, 3> ringInputs(
    std::array<PlayerState const*, 3> lights, Vec3Point<ExactLength> ring_centre, TickPoint now,
    RingScript* script);
```

`steps.hpp`:
- `Phase::k_bots`;
- `CompletionRule::k_bots_destroyed` ("every bot of k_scripted_agents with k_after_delay died at least once since the bots spawned");
- `EntryEffect::k_spawn_bots` ("every bot is assigned k_core_team and spawned at its anchor with the tutorial spawn hold");
- the `k_booths` row's entry and the `k_bots` row.

`course.hpp`: `CourseMap` gains the four bot zone indices; `resolveCourseMap` requires the four names.

`director.hpp` (docs): bots spawn on `k_spawn_bots`, are driven and respawned in `beforeTick`, and their deaths are counted in `afterTick`; the protector request on `booth_protector` entry; `rosterIdentities()` adds the six bots after the boss, in roster order.

## Acceptance criteria

1. The map has the four bot zones. resolveCourseMap on the baked map has no problems.
2. `k_steps` has 34 rows, with `k_bots` after `k_booths`. Entering `k_booths` spawns six CORE bots at their anchors.
3. No bot ever fires, throws (except the heavy's protector placement) or melees: no FireEvent and no MeleeSwingEvent from a bot id, over a 6000-tick run with the player idle.
4. The heavy, from rest at full energy:
   - jumps, rises, hovers until its energy is about empty, falls and rests;
   - it hovers below 6 m above its anchor;
   - the cycle repeats.
5. The mediums:
   - exactly one is airborne at a time, alternating;
   - neither takes landing damage over three full cycles (no `k_environment` DamageEvent on a medium);
   - each returns to within `k_bot_home_radius_mm` of its anchor before flying again, after being pushed off (teleported 5 m away).
6. The lights:
   - each passes all six ring points in order;
   - over 6000 ticks the group dashes between 20 and 45 times (about one per 2 s);
   - no two consecutive dashes share a dasher or a direction;
   - all six directions occur;
   - an upward dash carries `thrust_z` +1 in its `k_dash` action.
7. A bot killed respawns at its anchor after its 5 s delay, in spawn hold (no damage taken during the hold).
8. `k_bots` completes once each of the six bots has died once.
9. Entering `booth_protector` makes the heavy place one protector turret owned by it (CORE) within about 2 s of its next rest.
10. `rosterIdentities()` lists tutor, boss, then the six bots with their names.
11. `tools/run_tests.sh` and the merge-gate scripts pass.

## Test contract

Do not pin: the constants' values, exact tick counts of cycles, the generator's sequence beyond the stated properties.

Pure scripts (bots_test, hand-built states or a flat-floor `GameServer` for the cycle tests):
- `hoverInput`:
  - at rest at full energy it launches (jump on its first launch tick);
  - in hover `thrust_z` is 0 with jet held;
  - at energy below the threshold it releases;
  - off-anchor at rest it walks toward the anchor (yaw toward);
  - a pending protector gives exactly one `throw_held` tick, then is cleared;
  - never `fire_pressed`, `fire_held` or `melee_pressed` in any stage.
- `pairInputs`:
  - only the active bot launches;
  - handover on landing;
  - the brake jet fires below the height with a fast fall and not above it;
  - a null bot keeps the other active.
- `ringInputs` / `makeRingScript`:
  - targets advance at 1000 mm;
  - over 6000 ticks: the dash count is in [20, 45]; no repeated dasher or direction on consecutive dashes; every direction at least once; null lights never dash;
  - two runs from `makeRingScript` with the same states give identical inputs.
- Flat-floor `GameServer` cycles: criteria 4 and 5 (heavy and mediums driven by the scripts through `tick()`), with landing damage checked via `events().damage`.

Director (director_test):
- `advanceTo(k_booths)`: the six bots exist on `k_core_team` inside their zones;
- killing all six (`killAgent`) completes `k_bots`; killing five does not;
- a killed bot is back after the delay, at its anchor, with the spawn hold active;
- the ego entering `booth_protector`: within 300 ticks a protector deployable owned by 102 exists;
- `rosterIdentities()` order and names.

course_test: `resolveCourseMap` on a copy without "bot_ring" reports it missing.

Smoke: in director_test, from `k_booths`, 6000 ticks with an idle ego:
- no bot fire or melee event;
- the bots stay within 30 m of their anchors;
- then kill each once, and `k_bots` completes.

## Playtest steps

P-MOD-16 extension (tutorial, after the first booth):
1. Three clusters in the hall:
   - south, the heavy rises a little, hovers, drops, waits, again;
   - middle, two mediums climb in turn and land softly;
   - north, three lights run a ring and dash now and then, sometimes upward.
   - wrong: two mediums in the air at once; lights dashing together or always the same way.
2. Shoot each down. Each reappears about 5 s later at its spot, untouchable for a moment. The task completes after the sixth.
3. Disc a medium off its spot: it walks back before flying again.
4. Step onto the protector booth (as any suit): the heavy plants a turret next to itself, and the turret shoots at you.
5. Bots never shoot at you.

## Sequencing

1. Map: the four zones; regenerate; map test for their existence.
2. `tutorial/bots.hpp` and `:bots` with the scripts and the roster; bots_test.
3. course.hpp zone resolution; steps.hpp (`k_bots`, the rule, the entry effect); the director's spawn, drive, respawn, deaths, protector request and tags; steps, course and director tests.

Not in parallel with other tutorial plans.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source:
  - the draft (5 s, 8 m apart, 10 m circle, every 60 degrees, about one dash per 2 s, six directions);
  - the movement CSV (hover = jet without direction);
  - engineering choices named.
- [x] No new dependency edge.
- [x] Simulation invariants hold: scripts are pure; all edits are between ticks; the generator is the director's own state.
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.
