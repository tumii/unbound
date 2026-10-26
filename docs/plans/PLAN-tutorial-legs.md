# PLAN-tutorial-legs: the 3D movement legs A-E after the boss

Status: ready
Pair: normal
Backlog source: docs/backlog/PRIO1-tutorial-major-overhaul.md ("second phase is movement in 3d: a) attaching/wall-riding b) disc/grenade jumping c) a speed section for teaching conserving energy d) a bounce section introducing the rubber grenades e) a swing section introducing the grappling hook"; "Leg A" .. "LEG E"; the target/respawn list "after boss: respawn in boss chamber, target on north balcony, then roof, box hanging the roof so we see it from the outside; leg A: respawn on the roof, target pillar A; leg B: respawn on pillar A, target pillar B; ...")
Concept sources: guidance/unbound - movement.csv rows `on wall: forward + ski,"wallrun/-slide (accelerate up to normal run speed, slide above)"`, `direction + jet,apply force vector in that direction`; guidance/unbound - loadout.csv row `arm-slot,"all armors; usually grenades (# carried varies on armor), or deployables but also unique choices for replacing the arm are available ..."`; guidance/unbound - weapons - public summary.csv rows `grappling hook,"as many shots as grenade slots, only clamps to 'hard' materials (this includes players and flags), cord can be cut by damage"` and `(rubber),makes one patch of the environment bouncy (100% return of kinetic energy) for short time`. No deviation file touches these rows. Series: plan 5 of 9 (module, dims, map-east, 2d-rooms, **legs**, redo, armory, range-bots, finale).
Owner of the plan: planner + developer.

## Goal

After the boss and the key setup, the tutor takes the player out of the East building and through five 3D movement legs on the square of pillars. Each leg teaches one mechanic: A wall-riding, B the blast jump, C skiing the bowl, D the rubber bounce, E the grapple. A leg with a mechanic completes only if the player used that mechanic on the flight that landed. The map lets most suits skip most mechanics: plain jump and jet reaches A and the roof, and a light suit crosses B without a disc. So the lesson is enforced by the tutor, not by distance. This is the "movement in 3D" half of TARGET's tutorial, which must showcase every movement mechanic.

## Scope

- In:
  - seven new phases between `k_keys` and `k_done`: `k_balcony`, `k_roof`, `k_leg_a` .. `k_leg_e`;
  - four technique completion rules with one shared latch and a per-row failure hint; leg C's empty-energy hint;
  - the arm changes in place: rubber grenades at D, grapple at E (`GameServer::setAgentArm`); a full arm pouch after every tutor (re)spawn;
  - map additions in the generator: leg A's three flying walls, leg E's three orbs, a `bowl` course zone, a spawn zone linked to `roof_edge`;
  - `tools/course_dims` grows a scripted-controller run (`runScripted`), mid-air starts and richer samples;
  - the leg tests in `tutorial_map_test`;
  - issue 26-10-26-15 closed (decided: technique gate, gap stays 103 m); issue 26-10-26-18 item (a) resolved.
- Out (follow-ups, do not add):
  - the M map screen, choosing the respawn and the suit, and any suit other than light. That is the next plan, `PLAN-tutorial-redo`. In this plan the ego is light throughout, like the rest of the course.
  - an in-place suit change (armory plan);
  - changing `LEG_B_GAP` or moving any pillar;
  - per-suit reach tests beyond those listed (the redo plan adds them);
  - the trench render (issue 26-10-26-16), the map leftovers in issue 26-10-26-17, the issue 26-10-26-18 items (b)-(e);
  - a scene-viewer tutorial mode.

## Current state

- `src/unbound/tutorial/steps.hpp`:
  - 22 phases ending `k_boss, k_view_3d, k_view_third, k_view_first, k_keys, k_done`; `k_phase_count = 22`;
  - `CompletionRule` has three unused rules, `k_in_zone_after_dash`, `k_in_zone_after_wall_ride` and `k_in_zone_at_speed` (issue 26-10-26-18 (a), linked from `steps.hpp:54`);
  - `Unlock::k_attach` exists, but no row opens it;
  - weapon sets `k_w0..k_w2`; every row's `weapons[k_arm]` is `k_none` (the default arm throw).
- `src/unbound/tutorial/course.hpp`:
  - `k_speed_gate_min_mm_s` exists;
  - `resolveCourseMap` requires every target zone name, then "start", "boss", "valley" and the five blocker zones;
  - `CourseMap` has `valley_zone`.
- `src/unbound/tutorial/director.{hpp,cpp}`:
  - the latches `m_dashed_this_phase` and `m_wall_ridden_this_phase`;
  - every ego (re)spawn is `resetAgent(0, spawnBodyAtAnchor(Loadout{k_light, step(m_phase).weapons}, 0))`;
  - `applyPhaseEntry` `k_grant_weapons` calls `setAgentWeapons(0, row.weapons, row.spawn_slot)`;
  - the hint is hard-coded in `rebuildView`: the valley line in `k_gap`, else "Stuck? {respawn} restarts the section." from `k_gap` on;
  - completing a phase whose target zone has a linked spawn zone moves the respawn anchor (`CourseMap::respawn_after`).
- `src/unbound/server/game_server.hpp`:
  - `setAgentWeapons` writes `spawn.loadout.weapons`, including the arm entry, but never re-derives `spawn.arm_weapon`, `live.arm` or the grapple;
  - `resetAgent` replaces the pouch with `carriedPouchFor` when a record exists, so a respawn carries a spent pouch (STATUS "Arm": "Pouch carries over death").
- `maps/tutorial_source/gen_tutorial.py` (generated `maps/tutorial`, `--check` py_test):
  - pillars A (158, 70) and D (158, -70) with tops at 36 m and radius 5; B (40, 70) and C (40, -70) with caps of radius 10;
  - the roof spans x 70..147, |y| <= 15, top `TOP_Z` = 36;
  - zones `balcony_north`, `roof`, `roof_edge` and `pillar_a..d`;
  - spawn zones linked to `roof` (100, 0) and to each pillar; no spawn zone is linked to `roof_edge`;
  - the trench void x 24..58, |y| <= 3 crosses the bowl bottom on the B–C line x = 40.
  - `LEG_B_GAP` = 103 carries `# ISSUE 26-10-26-15` (line 41).
- `src/unbound/tutorial/map_test.cc`: `LightJetHeldJumpJetNeverLandsOnB` (carries the `ISSUE 26-10-26-15` link, line 380) and `LightDiscJumpReachesB`.
- `tools/course_dims/maneuvers.hpp`:
  - `runManeuver` flies a `FlightPlan` (forward, one jump, jet, one disc shot);
  - `Sample` has x, y, z, grounded and energy;
  - the agent always settles onto a surface first;
  - the `FlightPlan` doc still says a jump on a jet-held tick is ignored, which has been false since jump-with-jet.
- Physics facts the design leans on:
  - wall lock (STATUS movement): ski plus the side key toward a face of 60 degrees or more sets `ski_locked`; in the sim this is `attach_held` + `ski_held` + the side move;
  - the grapple casts on F release; it holds on structures; it has 3/4/5 shots on a 30 s reload; range 40 m;
  - rubber payload: a 2 m burst, active 5 s, mirrors agent contacts faster than `k_rubber_min_bounce_speed`, no landing damage (`kinematics/rubber_patch.hpp` `rubberPatchActive`, `rubberPatchRadius`);
  - a self blast emits `DamageEvent{source k_explosion, source_owner == target_agent}`;
  - measured (`course_dims`): jump-jet reach light 101.4 m, medium 75.3 m, heavy 81.7 m; best disc reach light 214.6 m, medium 125.9 m, heavy 100.0 m (issue 26-10-26-15); jet climb 43.8 m, 32.4 m, 40.7 m.

## Design

### Course after `k_keys` (steps.hpp)

New `Phase` values, inserted in this order between `k_keys` and `k_done`; `k_phase_count` becomes 29. "slot" is `spawn_slot`; "group" is `task_group`.

| phase | target zone | rule | entry | weapons / slot | group | opens |
|---|---|---|---|---|---|---|
| `k_balcony` | `balcony_north` | `k_in_zone` | none | `k_w2` / 1 | 6 | |
| `k_roof` | `roof_edge` | `k_in_zone` | none | `k_w2` / 1 | 6 | |
| `k_leg_a` | `pillar_a` | `k_in_zone_after_wall_ride` | none | `k_w2` / 1 | 7 | `k_attach` |
| `k_leg_b` | `pillar_b` | `k_in_zone_after_blast_jump` | `k_grant_weapons` | `k_w2` / 2 | 7 | |
| `k_leg_c` | `pillar_c` | `k_in_zone` | none | `k_w2` / 2 | 7 | |
| `k_leg_d` | `pillar_d` | `k_in_zone_after_rubber_bounce` | `k_grant_weapons` | `k_w3` / 2 | 7 | |
| `k_leg_e` | `roof` | `k_in_zone_after_grapple` | `k_grant_weapons` | `k_w4` / 2 | 7 | |
| `k_done` | | `k_never` | none | `k_w4` / 2 | 7 | |

Weapon sets:
- `k_w3` is `k_w2` with `weapons[k_arm] = k_grenade_impact_rubber`;
- `k_w4` is `k_w2` with `weapons[k_arm] = k_grapple`;
- both pass `validateLoadout` for light.

Respawns follow from the linked spawn zones, as the draft's list asks:
- the boss chamber (`room_4`) stays the anchor through `k_balcony`, because `balcony_north` has no linked spawn zone;
- completing `k_roof` moves it to the new `roof_edge` spawn zone;
- completing A, B, C and D moves it to that pillar;
- completing E moves it to the `roof` spawn zone.

Texts. Every placeholder used exists in `ui::TutorialKeyNames`.

| phase | task | message | hint |
|---|---|---|---|
| `k_balcony` | "Go out onto the balcony" | "Head out through the north door onto the balcony." | |
| `k_roof` | "Get onto the roof" | "Now up: jet onto the roof, to the marker hanging over its edge." | |
| `k_leg_a` | "Ride the walls to pillar A" | "Three walls float north of the roof, on the way to pillar A. Climb above their lower edge first, then ride them: hold {down} and the side key ({left} or {right}) toward a wall, and jump with {up} to reach the next one. Land on pillar A." | "You did not ride a wall on the way. Press {respawn} to try again from the roof." |
| `k_leg_b` | "Blast-jump to pillar B" | "Pillar B lies far to the west. The disc launcher is in your hand: fire it at your feet with {fire} as you jump with {up}, then hold {jet} all the way." | "That landing had no blast jump. Press {respawn} to try again from pillar A." |
| `k_leg_c` | "Ski to pillar C" | "Pillar C stands south across the bowl. Drop into the bowl, ski down with {down}, jump the trench at the bottom and save your jet for the climb up to C." | "Out of energy in the bowl? Ski downhill without jetting and keep the jet for the climb. Press {respawn} to go back to pillar B." |
| `k_leg_d` | "Bounce up to pillar D" | "Your arm now throws rubber grenades: where one bursts, the ground bounces you back up and the fall does not hurt. Throw one with {throw} onto the flat ground between C and D, drop onto it and bounce up to pillar D." | "You reached D without a rubber bounce. Press {respawn} to try again from pillar C." |
| `k_leg_e` | "Swing back to the roof" | "Your arm now holds a grappling hook. Aim at an orb, hold {throw} and release to cast, then swing from orb to orb back to the roof. Press {throw} again to let go." | "You reached the roof without the hook. Press {respawn} to try again from pillar D." |

`k_done` keeps its text. Until the later plans add phases, the course completes on leaving leg E. That writes `tutorial_completed = 1`, as entering `k_done` does today.

`Step` gains `std::string_view hint` (empty = none). `CompletionRule`:
- delete `k_in_zone_after_dash` and `k_in_zone_at_speed`;
- keep `k_in_zone_after_wall_ride`;
- add `k_in_zone_after_blast_jump`, `k_in_zone_after_rubber_bounce` and `k_in_zone_after_grapple`.

`isTechniqueRule(rule)` is true for exactly those four. This resolves issue 26-10-26-18 (a): the coder deletes item (a) from the issue file, and moves the `steps.hpp:54` link to `course_test.cc`, above its physics checks, as `// ISSUE 26-10-26-18 Tutorial rooms: leftovers from review`.

### The technique latch (course.hpp, director)

- One latch, `m_technique_latch`, in the director. It is false on every phase entry and after every director (re)spawn of the ego.
- Each tick of a technique row, afterTick updates it with `nextTechniqueLatch(latch, techniqueUsed(...), ego grounded && !egoInZone(target))`:
  - a use sets it;
  - standing on ground outside the target clears it;
  - on a tick where both happen, the use wins;
  - so the latch means "the mechanic was used on the flight that is landing now".
- The row completes when the ego is in its target zone and the latch is set.
- Rule-specific use (`techniqueUsed`, pure, documented below):
  - wall ride: `ski_locked`;
  - blast jump: a self-inflicted `k_explosion` `DamageEvent` from any own blast, disc or grenade ("disc/grenade jumping" in the draft);
  - rubber bounce: vz turned from a fall of at least `k_rubber_min_bounce_speed` to rising, with the feet within `rubberPatchRadius + k_rubber_touch_margin_mm` of an active patch;
  - grapple: grapple phase `k_attached`.
- Failure hint:
  - during a technique row, the first tick the ego is grounded inside the target zone with the latch clear latches `m_row_hint_shown`;
  - during `k_leg_c`, it latches on the first tick the ego is grounded inside the new `bowl` course zone with `energy <= k_bowl_hint_energy_fraction * suit::describe(suit).energy`;
  - `m_row_hint_shown` clears on phase entry;
  - while it is set, `view.hint` is the row's `hint`, key-substituted at display like the other hints. It takes precedence over the `k_gap` valley line and the generic "Stuck?" line.
- Constants (course.hpp, engineering choices):
  - `k_rubber_touch_margin_mm = 1000.0`: covers a capsule's half-width plus one tick's travel at the speed of a 36 m fall (about 0.27 m), rounded up;
  - `k_bowl_hint_energy_fraction = 0.05`: "empty" without needing an exact 0.

### Arm in place (server)

`GameServer::setAgentArm(agent_id, arm_entry)` (API below):
- sets `weapons[k_arm]`;
- re-derives `spawn.arm_weapon` and `live.arm` with a full pouch, an idle charge and no cooldown;
- drops a live rope.

The director uses it:
- in `applyPhaseEntry` `k_grant_weapons`, after `setAgentWeapons(0, row.weapons, row.spawn_slot)`: `setAgentArm(0, row.weapons[k_arm])`;
- after every `resetAgent` of the ego (first spawn and respawns): `setAgentArm(0, step(m_phase).weapons[k_arm])`.

So every tutor respawn starts with a full pouch. A failed leg D or E can be retried at once, instead of waiting 10 s per grenade or 30 s per grapple shot. In room 3 a death now also refills the grenades, which is intended (tutor outside the rules).

`setAgentWeapons` keeps its behaviour. Its doc gains one sentence: the arm entry is written as given, the derived arm state is untouched, and the arm changes through `setAgentArm`.

### Map (gen_tutorial.py, regenerated outputs)

- Leg A walls: `WALLS` holds three boxes, 0.5 m thick, from z `TOP_Z + 5` = 41 to `TOP_Z + 11` = 47:
  - wall 1: x 147.5..148.0, y 21..33; its rider face x = 148 faces east, so the rider holds `{left}`;
  - wall 2: x 156.0..156.5, y 37..49; its rider face x = 156 faces west;
  - wall 3: x 149.5..150.0, y 53..63; its rider face x = 150 faces east.
- How the wall numbers were chosen:
  - the line runs from the roof's NE corner (147, 15) to A (158, 70); the walls go left, right, left, as the draft asks;
  - the lateral gaps are 8 m and 6 m;
  - each lower edge is 5 m above the roof (the draft's "at least 5m above the ceiling level");
  - they are engineering choices, to be tuned by the playtest (P-MOD below).
- Leg E orbs: `ORBS` holds three spheres of radius 1.5 m (`{"kind": "sphere", "center_mm": [...], "radius_mm": 1500}`):
  - the centres sit on the line from D (158, -70) to the roof's SE corner (147, -15), at t = 0.25, 0.5 and 0.75 from D: (155.25, -56.25), (152.5, -42.5), (149.75, -28.75);
  - heights 52, 50 and 48 m (`TOP_Z + 16, + 14, + 12`, "of slightly lowering height");
  - consecutive centres are 14 m apart, and orb 1 is at most 25 m from any point of D's top, both inside the 40 m grapple range;
  - with the band's 50 % rest length, a rider hangs above the roof's height.
- A new zone `course("bowl", poly(24, 56, -56, 56), -40, 30)`. Its z span is the bowl surface below the pillar caps; it excludes the trench floor (-49), so a player stuck in the trench gets the generic "Stuck?" line.
- `spawn_zones()` gains `("roof_edge", (143.0, 11.0), TOP_Z)`: on the roof, near leg A's start corner, linked to `roof_edge`.
- Delete the `# ISSUE 26-10-26-15` line, and delete `docs/issues/low-26-10-26-15-decide-leg-b-disc-only.md`. The decision: technique gate, gap stays 103 m. A heavy's best disc jump (100 m) falls short of B; whether feathering makes it is the developer's playtest.

### course_dims

- `Sample` gains `ski_locked`, `grapple_attached` and the velocity components.
- `Maneuver` gains `airborne` and its start velocity.
- `runScripted` runs a test-supplied `Controller` instead of a `FlightPlan`. `runManeuver` becomes `runScripted` with the plan's controller, and its results are unchanged.
- The stale `FlightPlan` sentence is corrected.
- `FlightPlan`, `flyFromPlatform`, `measure*` and `dimsJson` keep their contracts (the JSON output is unchanged).

### Modules and dependencies

- Edges used: tutorial -> kinematics (`//unbound/kinematics:rubber_patch`), tutorial -> state, tutorial -> server, course_dims -> state. All are already allowed by `scripts/dependency_rules.txt`; no new edge.
- No stepWorld, wire or kernel change. `setAgentArm` is a between-tick server edit, like `setAgentWeapons`, and its change reaches clients through the snapshot and `loadoutChanges`.
- No new key; the attach key is now gated open from `k_leg_a` on. The orchestrator updates KEYS.md's Tutorial section ("attach from leg A; the legs after the key setup") and STATUS's Tutorial bullet.

### Public API sketch

`src/unbound/server/game_server.hpp`:

```cpp
/// \brief Replaces a living agent's arm in place: `weapons[k_arm] = arm_entry`, `spawn.arm_weapon =
///   armWeapon(loadout)`, and `live.arm` = {item armItemForWeapon(arm_weapon), charge 0, cooldown 0,
///   items_ready armCapacity(suit, item), refill 0}; a grapple not idle becomes the default (idle)
///   AgentGrapple. Position, velocity, energy, armor, shield, the other slots and the current slot
///   are untouched. Calling it with the arm the agent already holds refills its pouch. The tutor's
///   arm grants and its respawn refill.
/// \pre Between ticks. `arm_entry == k_none` or `fitsArmSlot(arm_entry)`, and validateLoadout of
///   the agent's suit with its weapons and `arm_entry` in k_arm holds; a violation returns false
///   and changes nothing.
/// \detail Returns false and changes nothing when `agent_id` has no body, when its arm holds the
///   flag (`live.arm.item == ArmItem::k_flag`), or when its current slot is InventorySlot::k_arm.
///   Records a loadout change (loadoutChanges) on success. Deployables are untouched (a mine
///   loadout's mines are resetAgent's business). The pouch record (carriedPouchFor) is not
///   changed here; the next tick records the full pouch.
[[nodiscard]] bool setAgentArm(std::uint64_t agent_id, weapon::WeaponType arm_entry);
```

`setAgentWeapons` keeps its declaration. Its `\detail` gains: "`weapons[k_arm]` is written as given; `spawn.arm_weapon` and `live.arm` are not re-derived (use setAgentArm to change the arm)."

`tools/course_dims/maneuvers.hpp`:

```cpp
/// \brief One manoeuvre tick's outcome: feet position (mm), velocity (mm/s, rounded), grounded,
///   energy, whether the body is wall-locked (AgentBody::ski_locked) and whether its grapple is
///   attached (GrapplePhase::k_attached).
struct Sample {
    std::int64_t x_mm = 0, y_mm = 0, z_mm = 0;
    bool grounded = false;
    std::int32_t energy = 0;
    std::int64_t vx_mm_s = 0, vy_mm_s = 0, vz_mm_s = 0;
    bool ski_locked = false;
    bool grapple_attached = false;

    friend bool operator==(Sample const&, Sample const&) = default;
};

/// \brief One agent's manoeuvre (unchanged fields as before) plus a mid-air start.
/// \detail `airborne` false: as before, the agent settles onto the surface under the start
///   position first. `airborne` true: the body is placed with its feet exactly at (feet_x_mm,
///   feet_y_mm, feet_z_mm) and velocity (start_vx_mm_s, start_vy_mm_s, start_vz_mm_s), no settle
///   tick runs, and result[0] is that placed state.
struct Maneuver {
    suit::SuitType suit = suit::SuitType::k_light;
    std::array<weapon::WeaponType, k_inventory_slot_count> weapons = k_probe_weapons;
    std::int64_t feet_x_mm = 0, feet_y_mm = 0, feet_z_mm = 0;
    std::uint16_t yaw = 0;
    FlightPlan plan;
    std::int32_t max_ticks = k_max_flight_ticks;
    bool airborne = false;
    std::int64_t start_vx_mm_s = 0, start_vy_mm_s = 0, start_vz_mm_s = 0;
};

/// \brief A scripted run's input source: the input for manoeuvre tick `t`, given the latest
///   sample (result[t], i.e. the state before tick t).
using Controller = std::function<PlayerInputState(std::int32_t t, Sample const& last)>;

/// \brief Runs `m` on `map` like runManeuver, but every manoeuvre tick's input is
///   `controller(t, last)`; `m.plan` is ignored. Same result shape: result[0] the settled (or
///   placed) state, result[t + 1] the state after tick t, fewer samples when the body is lost.
///   Deterministic for a deterministic controller.
/// \pre As runManeuver; for `airborne`, the start position lies inside the play bounds and not
///   inside a solid.
[[nodiscard]] std::vector<Sample> runScripted(GameMap const& map, Maneuver const& m,
                                              Controller const& controller);
```

The `FlightPlan` `\detail` drops "(step() ignores a jump on a tick whose jet is held, so the jump tick itself holds no jet)". It says instead: the jet starts on the tick after `jump_tick` (the probe's convention; a jump on a jet-held tick fires too).

`src/unbound/tutorial/steps.hpp`:

```cpp
/// \brief The course's phases, in play order. (\detail lists every phase as today, plus:)
///   k_balcony (out of room 4 onto the north balcony), k_roof (the marker over the roof edge),
///   k_leg_a..k_leg_e (the five 3D movement legs: wall ride to A, blast jump to B, ski to C,
///   rubber bounce to D, grapple back to the roof), then k_done.
enum class Phase : std::uint8_t { /* ... k_keys, */ k_balcony, k_roof, k_leg_a, k_leg_b,
                                  k_leg_c, k_leg_d, k_leg_e, k_done };
inline constexpr std::size_t k_phase_count = 29;

/// \brief How the active step completes. (\detail as today, minus the two deleted rules, plus:)
///   k_in_zone_after_wall_ride / k_in_zone_after_blast_jump / k_in_zone_after_rubber_bounce /
///   k_in_zone_after_grapple: the ego's feet lie in the step's target zone AND the technique
///   latch is set. The latch is false on the step's entry and after every director (re)spawn of
///   the ego; each tick it becomes nextTechniqueLatch(latch, techniqueUsed(rule, ...), ego
///   grounded and outside the target zone) (tutorial/course.hpp) -- "the technique was used on
///   the flight that lands".
enum class CompletionRule : std::uint8_t {
    k_never, k_name_answered, k_in_zone, k_in_zone_after_wall_ride, k_in_zone_after_blast_jump,
    k_in_zone_after_rubber_bounce, k_in_zone_after_grapple, k_jumped, k_ski_ticks, k_fired,
    k_group_cleared, k_group_hit_or_cleared, k_boss_dead, k_view_not_side_2d, k_view_third,
    k_view_first, k_keys_configured, k_group_meleed,
};

/// \brief Whether `rule` is one of the four technique rules (k_in_zone_after_wall_ride,
///   k_in_zone_after_blast_jump, k_in_zone_after_rubber_bounce, k_in_zone_after_grapple). Pure.
[[nodiscard]] constexpr bool isTechniqueRule(CompletionRule rule);

/// \brief One row of the course (\detail as today, plus:) `hint`: the row's failure hint (may hold
///   key placeholders), empty = none; shown as TutorialView::hint once the row's hint condition
///   was met during the step (TutorialDirector::afterTick). `weapons[k_arm]` is the arm the row
///   grants with k_grant_weapons and refills on every respawn.
struct Step { /* ..., */ std::string_view hint; };
```

The `\detail` text of `targetZoneName`, `taskGroup`, `weaponsForPhase`, `spawnSlotForPhase` and the four `*VisibleForPhase` helpers is updated to the new table. Their contracts do not change. The new values:
- targetZoneName: `k_balcony` "balcony_north", `k_roof` "roof_edge", `k_leg_a..d` "pillar_a..d", `k_leg_e` "roof";
- taskGroup: 6 for `k_balcony` and `k_roof`; 7 for `k_leg_a..k_leg_e`, and `k_done` shares 7;
- weaponsForPhase: `k_leg_d` holds the rubber arm; `k_leg_e` and `k_done` hold the grapple arm;
- spawnSlotForPhase: 2 from `k_leg_b` on.

`src/unbound/tutorial/course.hpp`:

```cpp
/// \brief The name of the course zone that is the bowl for k_leg_c's energy hint.
inline constexpr std::string_view k_bowl_zone_name = "bowl";
/// \brief The energy share at or below which k_leg_c's bowl hint counts the pool as empty.
inline constexpr double k_bowl_hint_energy_fraction = 0.05;
/// \brief How far past a rubber patch's radius the ego's feet may be on the tick its fall turns
///   into a rise, mm.
inline constexpr double k_rubber_touch_margin_mm = 1000.0;

/// \brief Whether the ego used the technique `rule` asks for on this tick.
/// \detail k_in_zone_after_wall_ride: ego.live.body.ski_locked. k_in_zone_after_blast_jump:
///   `damage` holds an event with source DamageSource::k_explosion and source_owner ==
///   target_agent == ego.spawn.agent_id (any own blast: disc or grenade). k_in_zone_after_rubber_bounce:
///   `prev` is set, prev's vz <= -k_rubber_min_bounce_speed, ego's vz > 0, and for some patch p
///   of `patches` with rubberPatchActive(p, now) the distance from ego's feet (body.position) to
///   p.center is <= rubberPatchRadius(p) + k_rubber_touch_margin_mm. k_in_zone_after_grapple:
///   ego.live.grapple.phase == GrapplePhase::k_attached (any target). Every other rule: false.
///   Pure.
/// \pre `prev`, when set, is the same agent's state one tick earlier.
[[nodiscard]] bool techniqueUsed(CompletionRule rule, std::optional<PlayerState> const& prev,
                                 PlayerState const& ego, std::span<DamageEvent const> damage,
                                 std::span<RubberPatch const> patches, TickPoint now);

/// \brief The technique latch after one tick: true when `used_now`; else false when
///   `grounded_outside_target`; else `latch`. Pure.
[[nodiscard]] constexpr bool nextTechniqueLatch(bool latch, bool used_now,
                                                bool grounded_outside_target) {
    return used_now || (latch && !grounded_outside_target);
}

struct CourseMap {
    // ... as today, plus:
    /// Index into map.zones of the zone named k_bowl_zone_name.
    std::size_t bowl_zone = 0;
};

/// \brief (as today; the required names become) every targetZoneName in phase order (now
///   including "balcony_north", "roof_edge", "pillar_a".."pillar_d", "roof", each once, first
///   occurrence order), then "start", "boss", "valley", "bowl", then blockerZoneName(0..4). Pass
///   (3) covers target, valley, bowl and blocker zones ("course zone \"bowl\" needs a z span").
[[nodiscard]] CourseMap resolveCourseMap(GameMap const& map);
```

The `k_speed_gate_min_mm_s` definition is deleted from course.hpp.

`src/unbound/tutorial/director.hpp` (doc only; the signatures are unchanged):
- `beforeTick` `\detail`:
  - every (re)spawn of the ego is followed by `setAgentArm(0, step(phase).weapons[k_arm])`, so the pouch is full;
  - `k_grant_weapons` is `setAgentWeapons(0, row.weapons, row.spawn_slot)`, then `setAgentArm(0, row.weapons[k_arm])`;
  - `k_leg_b`, `k_leg_d` and `k_leg_e` grant on entry: the disc in hand, the rubber arm, the grapple arm.
- `afterTick` `\detail` adds:
  - the technique rules, the latch per `CompletionRule`, and the two hint conditions with their precedence. During a technique row: grounded inside the target zone with the latch clear. During `k_leg_c`: grounded inside "bowl" with energy at or below `k_bowl_hint_energy_fraction` of its suit's `describe(suit).energy`. The latched row hint takes precedence over the valley line and the "Stuck?" line, and it clears on phase entry.
  - `k_balcony` to `k_leg_e` complete in their target zones;
  - entering `k_done` (now after `k_leg_e`) completes the course.
- The private latches `m_dashed_this_phase` and `m_wall_ridden_this_phase` become `m_technique_latch` and `m_row_hint_shown`.

`src/unbound/ui/tutorial_view.hpp`, the `TutorialGates` `\detail` and the `attach` brief: "attach >= k_leg_a" (side_view still only once completed).

## Acceptance criteria

1. `k_steps` has 29 rows in Phase order; `steps_test` passes. The seven new rows carry exactly the target zone, rule, entry, weapons, slot, group, opens, task, message and hint of the Design tables.
2. A fresh light run reaches `k_balcony` after `k_keys`. Each new phase completes only in its target zone. Completing it moves the respawn anchor as listed in Design: room 4 through `k_balcony`, `roof_edge` after `k_roof`, the pillar after A to D, and `roof` after E.
3. Legs A, B, D and E do not complete when the ego lands in the target zone without the technique on that flight. They complete when it lands after the technique. Standing on ground outside the target between the technique and the landing voids it, and so does a director respawn.
4. Landing in a technique leg's target without the technique shows that row's hint, key-substituted, until the phase ends. During `k_leg_c`, standing in the bowl with an empty pool shows C's hint.
5. Entering `k_leg_d` gives the ego, in place, `arm.item k_grenade`, `arm_weapon k_grenade_impact_rubber` and a full pouch (`armCapacity(light, k_grenade)`). Entering `k_leg_e` gives `arm.item k_grapple` and a full pouch. Position and velocity are unchanged by both grants.
6. After any director respawn the ego's arm pouch is full, even when it died with an empty pouch.
7. `GameServer::setAgentArm` behaves per its contract for every input class of the test contract.
8. The map carries three leg A walls and three leg E orbs as specified, the `bowl` zone, and a spawn zone linked to `roof_edge`. `gen_tutorial.py --check` passes on the checked-in outputs. resolveCourseMap on the baked map has no problems.
9. In `tutorial_map_test`:
   - a light suit wall-locks on each of the three walls;
   - light's and medium's disc jumps from A land on B;
   - a light suit skis from the bowl's north slope across the trench and lands on C;
   - a light suit standing on D's top hooks orb 1;
   - `LightJetHeldJumpJetNeverLandsOnB` is gone.
10. `runManeuver` results are unchanged by the course_dims change: `course_dims` prints the same JSON as before; its existing tests pass.
11. Issue 26-10-26-15's file and both of its links are gone. Issue 26-10-26-18 no longer lists item (a), and its link sits in `course_test.cc`. `python3 scripts/check_docs_refs.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/unused_deps.py --check` pass.
12. `tools/run_tests.sh` is green.

## Test contract

Do not pin:
- tuning values: wall and orb coordinates beyond the relations below, latch constants, energy values, exact tick counts, the texts' wording;
- private director state.

Assert relations to the map's zones and structures and to the step table.

`GameServer::setAgentArm` (server tests, `flatFloor()` world):
- valid change on a living light agent (default arm, then `k_grapple`): returns true;
  - `loadout.weapons[k_arm] == k_grapple`, `arm_weapon == k_grapple`, `live.arm.item == k_grapple`, `items_ready == armCapacity(light, k_grapple)`, `charge_ns == 0`;
  - position, velocity, energy and current slot are unchanged;
  - the next tick's `loadoutChanges()` holds the agent's row.
- `k_grenade_impact_rubber`: `item == k_grenade`, `arm_weapon` the rubber grenade.
- `k_none` (back to the default throw): `arm_weapon == weapon::k_default_arm_throw`.
- Same arm on a spent pouch (throw grenades until `items_ready` drops): returns true and the pouch is full again.
- A grapple attached, or flying, when the arm is changed (cast at a box structure, then setAgentArm with a grenade): the grapple phase is `k_idle`.
- Rejected, returning false with the state unchanged:
  - no body (unknown id);
  - an arm holding the flag (grab a flag on a map with one, or set up the state through resetAgent with `arm.item = k_flag`);
  - current slot `k_arm` (a railgun in the arm, selected);
  - an entry that `fitsArmSlot` rejects (`k_flag_throw`, or a medium weapon);
  - an entry `validateLoadout` rejects for the suit (the protector on light).
- `setAgentWeapons` with a different arm entry: weapons written, `live.arm.item` unchanged (pins the documented split).

`techniqueUsed` (course_test, hand-built `PlayerState`, events and patches):
- wall ride: `ski_locked` true gives true, false gives false.
- blast jump:
  - a self `k_explosion` event gives true;
  - each of these gives false: an other agent's blast on the ego; the ego's blast on another agent; a self `k_projectile` or `k_environment` event; an empty span.
- rubber: true when prev vz = -k_rubber_min_bounce_speed - 1 m/s, ego vz > 0 and the feet are at the patch centre with the patch active. Each of these gives false:
  - prev unset;
  - prev vz above `-k_rubber_min_bounce_speed`;
  - ego vz <= 0;
  - feet farther than `rubberPatchRadius + k_rubber_touch_margin_mm` (the boundary: exactly at that distance is true, 1 mm beyond is false);
  - the patch not active (spawned this tick, or past its lifetime);
  - no patches.
- grapple: phase `k_attached` gives true; `k_flying`, `k_retracting` and `k_idle` give false.
- Any non-technique rule (`k_in_zone`) gives false whatever the inputs.

`nextTechniqueLatch`: all eight input combinations (`used_now` wins; else ground outside clears; else it holds).

`isTechniqueRule`: true for exactly the four rules over every `CompletionRule` value.

`resolveCourseMap`:
- the baked map has no problems and `bowl_zone` names "bowl";
- a copy without "bowl" reports `course zone "bowl" missing`;
- "bowl" without a z span reports `course zone "bowl" needs a z span`;
- the required-name order includes "bowl" after "valley" (a map missing both lists valley's line first).

steps_test:
- the new rows' target zones exist in the map;
- every row's `weapons` passes `validateLoadout` for light, and `weapons[spawn_slot] != k_none`;
- `isTechniqueRule(rule)` implies a target zone and a non-empty hint;
- `k_leg_c`'s hint is non-empty;
- `unlocksAt(k_leg_a)` has `k_attach` and `unlocksAt(k_roof)` does not.

Director (director_test; extend `completeActivePhase` with these recipes):
- Wall ride: resetAgent the ego beside wall 1's rider face, as in the map test below, and tick with ski, attach and `move_left` until `ski_locked` (at most 100 ticks); then resetAgent into `pillar_a`'s zone.
- Blast jump: tick with an injected self `k_explosion` DamageEvent while the ego is airborne outside the zone, then resetAgent into `pillar_b`'s zone.
- Rubber bounce, on the C–D band:
  - throw a rubber grenade at the ground about 3 m ahead (throw held at least 0.5 s, then released, aim at that point), and tick until `state().rubber_patches` holds an active patch;
  - resetAgent the ego 6 m above the patch centre with vz -8 m/s, and tick until vz > 0;
  - then resetAgent into `pillar_d`'s zone.
- Grapple:
  - resetAgent the ego onto D's top centre;
  - hold throw 60 ticks with yaw, pitch and `aim_target` on orb 1's centre (the map's sphere structure nearest D), then release, and tick until the grapple is attached (at most 300 ticks);
  - then resetAgent into `roof`'s zone.

Director cases:
- Each technique leg: landing in the zone without the technique leaves the phase and shows the hint; after the recipe the phase advances.
- Technique then ground outside then the zone: no advance.
- Technique, then death and director respawn, then the zone: no advance.
- `k_leg_c` completes in `pillar_c`'s zone with no technique.
- C's hint: the ego grounded inside "bowl" with `energy` 0 (resetAgent with energy 0) shows the row hint; with full energy, no hint.
- Grants: on entering `k_leg_d` and `k_leg_e`, `arm.item`, `arm_weapon` and a full pouch; on entering `k_leg_b`, current slot 2.
- Respawn refill: empty the pouch (throw until 0), kill, wait the delay, and the respawned ego has a full pouch.
- Gates: `view().gates.attach` is false before `k_leg_a` and true from it on.
- The task list runs from `k_balcony` in group 6 and from `k_leg_a` in group 7.
- Entering `k_done` from `k_leg_e` completes the course.

`tutorial_map_test` (physics through `course_dims::runScripted`, light unless stated):
- Geometry:
  - three wall boxes, each with lower edge >= TOP_Z + 5 and top above the lower edge;
  - in y order, wall 1 lies west of the line from the roof's NE corner to A's centre, wall 2 east of it, wall 3 west of it;
  - all lie between the roof's north edge and A's south edge;
  - three spheres whose centres lie within 0.5 m (plan view) of the line from D's centre to the roof's SE corner, with centre z strictly decreasing from D toward the roof and every centre above TOP_Z;
  - consecutive centres, and D's top centre to orb 1, are closer than the grapple row's `range`;
  - the `bowl` zone exists with a span whose top is below TOP_Z;
  - a spawn zone is linked to `roof_edge`, and its surface lies inside its span (the existing spawn-span test covers it).
- Wall lock, for each wall:
  - an `airborne` start 1 m off the rider face, on the rider side, 1 m north of the wall's south end, feet 2 m above its lower edge;
  - start velocity (0, 10 m/s north, 0), yaw north;
  - controller: forward, `ski_held`, `attach_held`, and the move toward the wall every tick;
  - some sample among the first 100 has `ski_locked`.
- Disc jump to B, light and medium:
  - the existing `fromA`/`landsOnB` search (jump tick {0, 2, 4, 6, 8, 10}, aim behind {0, 500, 1000, 1500}, jet ticks {100, 150, 200, 250, 300, -1});
  - some plan lands on B for each of the two suits.
- Ski to C:
  - start settled on the terrain at (40, 50), yaw south;
  - controller: forward and ski every tick; one jump on the first tick the feet's y is below 3 m + lead; the jet (thrust_z +1, forward) held from the first tick y is below -jet_start to the end;
  - search lead {4, 8, 12} m and jet_start {20, 30, 40, 50} m;
  - some combination gives a grounded sample within C's cap radius, at most 1 m below TOP_Z;
  - max 1500 ticks.
- Grapple from D:
  - start settled on D's top centre, weapons `k_probe_weapons` with `weapons[k_arm] = k_grapple`;
  - controller: throw held ticks 0..59 and released at 60; view yaw and pitch from the start eye (feet + 1.5 m) to orb 1's centre, `aim_target` = that centre every tick;
  - some sample from tick 60 to 300 has `grapple_attached`.
- Unchanged: the volcano and trench tests, and `LightDiscJumpReachesB` (or its generalisation above).

course_dims: `runScripted` with a controller that reproduces a `FlightPlan` gives exactly `runManeuver`'s samples (the plan's disc search case). An `airborne` start gives `result[0]` at the placed feet and velocity. The existing `course_dims` tests are unchanged.

Smoke scenario: in director_test, advance from `k_keys` through `k_done` with the recipes above. Each leg is entered once, the respawn anchor follows the table, the arm grants land, and the view completes.

Fail-stop: if no combination of a documented search lands (ski to C, a wall lock, the grapple hook), do not reshape the map. Report it as a physics finding: the geometry here is a draft for the playtest.

## Playtest steps

P-MOD-14 extension (tutorial, `./play --tutorial` or `/map tutorial` with `tutorial_completed = 0`; light suit; 1080p, then 720p for the hint lines):

1. After the key setup, walk out of room 4's north door: the balcony target completes, then the marker hangs over the roof edge and is visible from the balcony. Jet up onto the roof.
   - wrong: no marker visible from the balcony.
2. Leg A:
   - jet straight to A without touching a wall: the hint appears and the task stays open; K brings you back to the roof;
   - ride wall 1 (hold S and A), jump to wall 2, then wall 3, and land on A: it completes. Say whether 8 m and 6 m between the walls feel right, and whether the 41 m lower edge forces the climb first.
   - wrong: a wall cannot be locked; a wall-to-wall jump that is only possible with the jet.
   - over-corrected: walls so close you lock onto two at once.
3. Leg B:
   - fly to B without the disc (light can): the hint appears;
   - disc-jump (fire at your feet as you jump, then hold the jet): it completes.
4. Leg C: drop into the bowl, ski down and jump the trench at the bottom.
   - wrong: the trench edge sucks you in when skiing straight at it (issue 26-10-26-17 (d)), or the climb to C is impossible without a jet reserve;
   - run dry on purpose: the energy hint appears.
5. Leg D: the arm row shows the rubber grenade. Throw it onto the flat band, drop from C onto the patch, bounce, and jet onto D: it completes. Jetting onto D directly shows the hint. After K the pouch is full again.
6. Leg E: the arm row shows the grapple. Hook orb 1 from D, swing to orbs 2 and 3, and let go over the roof: it completes, and "Part 1 complete" follows.
   - wrong: the swing drops you below the roof's height between orbs; an orb out of reach from the previous swing.
7. Developer only (issue 26-10-26-15's decision): try leg B as medium and as heavy, with feathering and larger weapons, through `/map tutorial` in free play with the suit chosen on the spawn screen. Can a heavy make the 103 m gap? (The probes say its best disc jump falls about 3 m short.)

## Sequencing

Each step builds and passes `tools/run_tests.sh` on its own.

1. Server: `setAgentArm` in `game_server.{hpp,cpp}`, the `setAgentWeapons` doc sentence, and the server tests. Independent of the other steps.
2. course_dims:
   - `Sample` fields (fill them in `sampleOf`), `Maneuver::airborne` and the start velocity, `Controller`, `runScripted`;
   - `runManeuver` re-expressed through it;
   - the `FlightPlan` doc fix;
   - no new BUILD dep (`//unbound/state:controls` and `:agent` are already deps);
   - course_dims tests.
3. Map:
   - `gen_tutorial.py`: `WALLS`, `ORBS`, a `sphere()` record helper, the "bowl" zone and the `roof_edge` spawn zone;
   - remove the ISSUE 15 line; regenerate the outputs (`python3 maps/tutorial_source/gen_tutorial.py`);
   - `map_test.cc`: the geometry and physics tests above; delete `LightJetHeldJumpJetNeverLandsOnB` and the ISSUE 15 link;
   - delete the issue 15 file.
   - It needs step 2. resolveCourseMap does not yet require "bowl", so the tree stays green.
4. Course API:
   - `course.hpp`/`course.cpp`: `k_bowl_zone_name`, the two constants, `techniqueUsed`, `nextTechniqueLatch`, `CourseMap::bowl_zone`, "bowl" in the required names; delete `k_speed_gate_min_mm_s`;
   - `steps.hpp`: `isTechniqueRule` and the `CompletionRule` change. The director's switch maps the three kept technique rules to `in_target_zone() && m_technique_latch` (the latch is wired in step 5; with no row using them yet the tree is green). The deleted dash and speed rules lose their director code.
   - course_test cases; the issue 18 edit and the link move.
   - It needs step 3's map for the baked-map tests.
5. Course table and director:
   - the seven rows, `Step::hint`, `k_w3`/`k_w4` and `k_phase_count`;
   - the director's latch, hints, grants and refill (it needs step 1);
   - the `tutorial_view.hpp` gate docs;
   - `steps_test` and `director_test`.

Steps 1 and 2 can run in parallel. Do not run this plan in parallel with another tutorial plan: they share `steps.hpp`, `director.*` and `gen_tutorial.py`.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source:
  - CSV rows (grapple shots, rubber);
  - measured dims (issue 26-10-26-15, `course_dims`);
  - the draft (5 m above the roof, lowering orbs, the 103 m gap kept by the developer);
  - engineering choices named as such (the wall spacing, the orb radius and heights, the latch constants).
- [x] No new dependency edge; no include cycle (tutorial -> kinematics, state, server are allowed).
- [x] Simulation invariants hold: no stepWorld change; `setAgentArm` is a between-tick authoritative edit.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
