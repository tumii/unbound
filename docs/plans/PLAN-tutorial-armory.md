# PLAN-tutorial-armory: the pipe ride, the booths and their rotating weapons

Status: ready (after PLAN-tutorial-armory-map and PLAN-tutorial-redo)
Pair: normal
Backlog source: docs/backlog/PRIO1-tutorial-major-overhaul.md:
- "SE building" booths: "put a rotating render of the weapon into the booth -> if the player walks over it, he equips the weapon"; "a medium armor (player switches to medium armor when he has another one -> also add a light armor on top, as soon as the player is not light anymore)";
- the target list: "once we finished leg E, respawn is on roof, target tunnel entrance, then top floor; shooting part: respawn is always top floor";
- "Things that needs figuring out: pickup mechanic not part of the game -> tutor may overwrite player loadout".

Concept sources: guidance/unbound - loadout.csv rows:
- `general,"players can choose from three armor classes ... Slots in comon: melee, sidearm and small weapon slots; arm-slot and pack-slot are also available to all."`;
- `light,fastest armor ...; comes with no additional slot`;
- `medium,... comes with an additional medium slot`;
- `heavy,... comes with a medium and a large slot`.
These give the capacity rule the refusals teach. Series: plan 7b of 10.
Owner of the plan: planner + developer.

## Goal

After the map step:
- the tutor sends the player to the pipe on the roof and down into the armory;
- every booth shows its weapon turning in the air; stepping onto it equips that weapon, by the tutor and outside the rules;
- armour booths swap the suit in place;
- a booth the current suit cannot use is refused with a line that names the armour to take.

The player tries every weapon and learns the capacity rule. The tutor respawns them on the top floor with what they last took.

## Decided with the developer

- Pickups are tutor-only (no game pickup mechanic): course zones per booth; entering one makes the tutor equip.
- Positions:
  - side arms go to position 1, small to 2, medium to 3, large to 4;
  - melee weapons go to the melee slot, thrown weapons and deployables to the arm.
- A booth the suit cannot carry equips nothing. The tutor says why and points at the armour booth.
- A booth equips on every entry into its zone, so the player can swap back and forth.
- A suit swap keeps the weapons the new suit can carry and empties the positions it lacks.
- The light armour booth appears only while the player is not light.
- During the shooting part the respawn is the top floor. It is also pickable on M (redo's rule).
- The rotating render is 3D only.

## Scope

- In:
  - phases `k_pipe`, `k_armory`, `k_booths`;
  - the booth registry and the pure equip and swap rules;
  - `GameServer::setAgentSuit`;
  - the director's booth handling, refusal lines and respawn loadout;
  - `TutorialView::props`, the shell's `FrameScene::course_props`, the 3D draw of props (`render/course_prop.hpp`);
  - tests.
- Out:
  - the atrium bots and the protector special case (range-bots);
  - N (range-bots);
  - a scene-viewer tutorial mode (follow-up: props cannot be photographed by the art critic);
  - prop art beyond the held weapon's own parts;
  - any map change.

## Current state

After PLAN-tutorial-redo and PLAN-tutorial-armory-map:
- `steps.hpp`:
  - phases end `... k_leg_e, k_map, k_done`; `k_phase_count` 30;
  - `Step::pickable`;
  - `CompletionRule::k_spawn_picked`.
- The director (as merged in 6e3fbbd):
  - keeps `m_respawn_suit` and `m_respawn_tools`, a `std::optional<Phase>` (a row reference: the picked row after a `notePick`, nullopt = the active row);
  - `respawnTools()` returns that `Step`;
  - `spawnEgo` does `resetAgent`, then `setAgentWeapons(0, tools.weapons, tools.spawn_slot)` and `setAgentArm(0, tools.weapons[k_arm])`;
  - a phase completion that moves the anchor clears `m_respawn_tools`.
- `GameServer`:
  - `setAgentWeapons(agent, weapons, slot)` (the arm entry written as given);
  - `setAgentArm(agent, arm_weapon)`: the fresh-spawn rule, so `loadout.weapons[k_arm]` holds an entry only for a `k_weapon` arm; `spawn.arm_weapon` holds the arm weapon;
  - `setZoneOwners`;
  - no suit change.
- The map:
  - course zones `pipe_mouth`, `top_floor` (with a linked spawn zone);
  - one `booth_<weapon::name>` zone per `WeaponType` except `k_none` and `k_flag_throw`;
  - `booth_suit_light`, `booth_suit_medium` and `booth_suit_heavy`;
  - the pads on floors 29, 22, 15 and 8, and the ground.
- `ui/tutorial_view.hpp`: a dependency-free leaf; `marker` uses plain doubles.
- `shell/frame_assembly.cpp` turns `TutorialView::marker` into `SceneOverlays::course_markers`, then into `FrameScene::course_markers`, which only the 3D backend draws (`renderer3d_impl.cpp`, translucent box).
- `animation/weapon_motion.hpp` `weaponPartPoses(envelope, type, spin, fold, break, carrier)` and `modelling/weapon/weapon_geometry.hpp` `weaponBoxHalfExtents(type)`: what the held-weapon draw uses.

## Design

### Course rows (steps.hpp)

These rows go after `k_map`, before `k_done`; `k_phase_count` is 33. All three use weapons `k_w4` / slot 2 and task group 8.

| phase | target | rule | pickable | task | message |
|---|---|---|---|---|---|
| `k_pipe` | `pipe_mouth` | `k_in_zone` | no | "Find the pipe" | "From the roof's south-west corner a leaky pipe runs down into the big building in the south-west: the armory. Go to its mouth." |
| `k_armory` | `top_floor` | `k_in_zone` | yes | "Ride the pipe to the armory" | "Ride the pipe down. Its open quarter turns every few metres -- jump the holes or ride the walls. If you fall out, {respawn} takes you back to the roof." |
| `k_booths` | none | `k_booth_used` (new) | no | "Take a weapon from a booth" | "This is the armory. Step onto a booth to take its weapon: side arms on this floor, small, medium and large weapons on the floors below, melee and throwables on the ground. Bigger weapons need heavier armour -- the armour booths are on the medium and large floors. Each floor is open to the hall; jet in from there." |

`k_booth_used`: the director applied a booth (weapon or suit) since this step's entry.

### Booth registry and rules (course.hpp, pure)

`Booth` is a struct of a kind, a weapon and a suit; `booths()` lists them, and `boothZoneName(b)` names their zones (API below). `CourseMap` gains `booth_zone` (one index per `booths()` entry). `resolveCourseMap` requires every booth zone (the names after the existing ones), with the same missing, not-course and needs-z-span problem lines.

`boothEquip(booth, suit, weapons)`:
- For a weapon booth, the slot comes from `weapon::category`:
  - side arm → `k_weapon_1`, small → `k_weapon_2`, medium → `k_weapon_3`, large → `k_weapon_4`;
  - melee → `k_melee`, arm → `k_arm`.
- The new set is `weapons` with that slot replaced. It is applied when `validateLoadout(Loadout{suit, new})` holds; otherwise it is refused with the reason:
  - `k_needs_medium` when it validates for medium;
  - else `k_needs_heavy`;
  - the protector on a light or medium suit is `k_needs_heavy` too, because only heavy carries five grenade slots.
- The current slot becomes the replaced slot, except for `k_arm`, which keeps the current slot.

`suitSwapWeapons(weapons, suit)`:
- every position at or beyond `suit::weaponPositionCount(suit)` becomes `k_none`;
- if the set then fails `validateLoadout`, the arm entry also becomes `k_none` (the protector leaving heavy);
- the slot is the current one when it is still occupied and not `k_arm`, else `defaultSpawnSlot(new)`.

Here `weapons` is a loadout-form set whose `k_arm` entry is the arm weapon (`spawn.arm_weapon`, `k_none` for the default throw). The director builds it from the ego's state: `spawn.loadout.weapons` with `[k_arm] = arm_weapon == k_default_arm_throw ? k_none : arm_weapon`.

### Server: the suit in place

`GameServer::setAgentSuit(agent, suit, weapons, current_slot)` (API below):
- it changes the suit, the inventory as `setAgentWeapons` does, and the arm as `setAgentArm` does (full pouch);
- it refills armor and energy to the new suit's;
- it keeps position, velocity, look and shield.

### Director

- Booths are live from `k_booths` on, and after completion.
- The light armour booth is live only while the ego's suit is not light.
- Each afterTick, for each live booth, the director tests whether the ego's feet are in its zone (`mapZoneContains`). The rising edge (in now, out last tick, or the first tick after a respawn) queues the booth.
- The next beforeTick applies queued booths in queue order:
  - weapon booth: `boothEquip`, then:
    - arm slot: `setAgentArm(0, booth.weapon)`;
    - else: `setAgentWeapons(0, new, slot)` with `new[k_arm]` reset to the ego's stored arm entry;
    - refused: one tutor line per refusal (texts below);
  - suit booth: `suitSwapWeapons`, `setAgentSuit`, then `setAgentArm(0, new[k_arm])` (full pouch).
  - An applied booth satisfies `k_booth_used`. It sets the respawn suit to the ego's suit and the respawn tools to the ego's resulting loadout-form set and current slot. Respawns then return the player with what they took.
- Respawn tools become a value:
  - `m_respawn_tools` changes from `std::optional<Phase>` to `std::optional<RespawnTools>`, a private struct `{weapons (loadout form), spawn_slot, bool keep_on_anchor_move}`;
  - `respawnTools()` returns that value, or the active row's weapons and spawn_slot when unset;
  - `notePick` stores the picked row's weapons and slot with `keep_on_anchor_move = false` (redo's behaviour unchanged: an anchor move clears it);
  - a booth stores the ego's set with `keep_on_anchor_move = true`, so the player keeps the booth weapons through the later anchor moves (top floor, then the volcano bottom in the finale) until the next booth or pick;
  - `spawnEgo` is unchanged apart from reading the value.
  - This is a private refactor; the redo tests stay green.
- Refusal lines, `{suit}` being the display name of the ego's suit:
  - `k_needs_medium`: "The {suit} suit has no place for a medium weapon. Take the medium armour on this floor first."
  - `k_needs_heavy` (large): "Only the heavy suit carries large weapons. The heavy armour is on this floor."
  - `k_needs_heavy` (protector): "Only the heavy suit carries the protector. The heavy armour is on the large-weapons floor."
- Props:
  - `TutorialView::props` lists one prop per live booth, rebuilt with the view;
  - the centre is the booth zone's footprint centre, at z = span min + 1.2 m (engineering choice: chest height);
  - weapon props carry `weapon` (the underlying value of `weapon::WeaponType`); suit props carry `is_suit` and `suit` (the underlying value of `suit::SuitType`).
  - Plain integers keep `ui/tutorial_view.hpp` dependency-free, as `TutorialMarker` uses doubles.

### Shell and render

- `frame_assembly.cpp` converts `context.tutorial->props` into `SceneOverlays::course_props`, then into `FrameScene::course_props` (`render/renderer_api.hpp` `CourseProp`), next to the markers.
- `render/course_prop.hpp` (new, pure, in `:api` or its own target under render):
  - `coursePropEnvelope(prop, now_ns)` is a `WeaponBoxPose` turning about +z at one turn per `k_course_prop_period_ns` (4 s), with half extents `weaponBoxHalfExtents(weapon)` × `k_course_prop_scale` (2.0; engineering choices: readable from a few metres);
  - the 3D backend draws its parts with `weaponPartPoses(envelope, weapon, 0, 0, 0, weapon::category(weapon))` in `weaponColor`, exactly like held weapons;
  - suit props: a translucent capsule of `suitCapsule(suit)` standing on the pad (a cylinder and two spheres) in `k_course_prop_suit_color` (pale blue, alpha 0.5, engineering).
- The 2D backend ignores props (the course is 3D by then).
- `tools/scene_viewer` leaves `course_props` empty, as it does `course_markers`.

### Dependencies

- `tutorial` uses `game` (validateLoadout, defaultSpawnSlot), `common` (weapon, suit) and `server`;
- `shell` reads ui and render types;
- the render backend reaches `animation` and `modelling` as the held-weapon draw does.
- No new edge. If `render/course_prop.hpp` needs an edge that `scripts/dependency_rules.txt` lacks, put it beside `entity_effects` in `:backend_3d` instead of `:api`.
- No wire or kernel change.
- The orchestrator updates STATUS, KEYS (nothing new) and PLAYTEST.

### Public API sketch

`src/unbound/server/game_server.hpp`:

```cpp
/// \brief Replaces a living agent's suit and inventory in place: spawn.suit_type = `suit`; the
///   inventory as setAgentWeapons(weapons, current_slot) would set it (cooldowns zeroed,
///   magazines re-stamped, spin 0); the arm as setAgentArm(armWeapon(Loadout{suit, weapons}))
///   would set it (fresh-spawn slot rule, full pouch for the new suit, grapple idle when the item
///   changes); vitals.armor and vitals.energy = the new suit's describe(suit).armor and .energy.
///   Position, velocity, look, body flags and shield are untouched. The tutor's armour booths.
/// \pre Between ticks. validateLoadout(Loadout{suit, weapons}); current_slot <
///   k_inventory_slot_count, weapons[current_slot] != k_none and current_slot !=
///   InventorySlot::k_arm. A violation returns false and changes nothing.
/// \detail Returns false and changes nothing when `agent_id` has no body or its arm holds the
///   flag. Records a loadout change. The capsule follows the suit from the next tick (feet stay
///   where they were).
[[nodiscard]] bool setAgentSuit(std::uint64_t agent_id, suit::SuitType suit,
                                std::array<weapon::WeaponType, k_inventory_slot_count> const& weapons,
                                std::uint8_t current_slot);
```

`src/unbound/tutorial/course.hpp`:

```cpp
/// \brief What a booth hands out.
enum class BoothKind : std::uint8_t { k_weapon, k_suit };

/// \brief One booth: a weapon (kind k_weapon) or an armour (kind k_suit).
struct Booth {
    BoothKind kind = BoothKind::k_weapon;
    weapon::WeaponType weapon = weapon::WeaponType::k_none;
    suit::SuitType suit = suit::SuitType::k_light;
};

/// \brief Every booth of the armory: one per WeaponType except k_none and k_flag_throw, in
///   WeaponType order, then the light, medium and heavy armour. Pure.
[[nodiscard]] std::span<Booth const> booths();

/// \brief "booth_" + weapon::name(b.weapon) for a weapon booth, "booth_suit_" + the suit's
///   name ("light", "medium", "heavy") for an armour booth. Pure.
[[nodiscard]] std::string boothZoneName(Booth const& b);

/// \brief Why a weapon booth refused.
enum class BoothRefusal : std::uint8_t { k_none, k_needs_medium, k_needs_heavy };

/// \brief A weapon booth's result: the set to apply and the slot to equip, or a refusal.
struct BoothResult {
    BoothRefusal refusal = BoothRefusal::k_none;
    std::array<weapon::WeaponType, k_inventory_slot_count> weapons{};
    std::uint8_t current_slot = 0;
};

/// \brief Weapon booth `booth.weapon` taken by a `suit` holding `weapons` (loadout form: the
///   k_arm entry is the arm weapon, k_none for the default throw) with `current_slot` equipped.
/// \detail The slot by weapon::category: side arm k_weapon_1, small k_weapon_2, medium
///   k_weapon_3, large k_weapon_4, melee k_melee, arm k_arm. new = weapons with that slot set to
///   booth.weapon. validateLoadout(Loadout{suit, new}): refusal k_none, weapons new, current_slot
///   the booth's slot (unchanged `current_slot` for k_arm). Otherwise: weapons and current_slot
///   unchanged, refusal k_needs_medium when validateLoadout(Loadout{k_medium, new}) holds, else
///   k_needs_heavy. Taking the weapon already in that slot is a valid equip. Pure.
/// \pre booth.kind == k_weapon; validateLoadout(Loadout{suit, weapons});
///   weapons[current_slot] != k_none.
[[nodiscard]] BoothResult boothEquip(Booth const& booth, suit::SuitType suit,
                                     std::array<weapon::WeaponType, k_inventory_slot_count> const& weapons,
                                     std::uint8_t current_slot);

/// \brief The set and slot after swapping to `suit`: every position k_weapon_n with n >
///   suit::weaponPositionCount(suit) emptied; then, if validateLoadout(Loadout{suit, set}) still
///   fails, the k_arm entry emptied too; current slot = `current_slot` when it is still occupied
///   and not k_arm, else defaultSpawnSlot(set). The result always validates for `suit`. Pure.
/// \pre The k_arm entry is k_none or fitsArmSlot; melee is occupied.
[[nodiscard]] BoothResult suitSwapWeapons(
    std::array<weapon::WeaponType, k_inventory_slot_count> const& weapons, suit::SuitType suit,
    std::uint8_t current_slot);
```

`CourseMap::booth_zone`: `std::vector<std::size_t>`, one per `booths()` entry. `resolveCourseMap`'s `\detail` adds the booth names to the required list, after the existing ones, in `booths()` order.

`src/unbound/tutorial/steps.hpp`:
- `Phase::k_pipe`, `k_armory`, `k_booths`;
- `CompletionRule::k_booth_used` ("the director applied a booth since this step's entry");
- the rows of Design;
- the derived-function docs extended (targets `pipe_mouth` and `top_floor`; group 8; `k_w4`).

`src/unbound/tutorial/director.hpp`, doc only:
- `afterTick` adds booth entry edges and `k_booth_used`;
- `beforeTick` adds the booth application, refusal lines and the respawn loadout from booths.

`src/unbound/ui/tutorial_view.hpp`:

```cpp
/// \brief A rotating booth item the 3D view draws: a weapon (`weapon` = the underlying value of
///   weapon::WeaponType) or, when `is_suit`, an armour (`suit` = the underlying value of
///   suit::SuitType). Millimetres, world frame: the item's centre.
struct TutorialProp {
    double center_x_mm = 0.0, center_y_mm = 0.0, center_z_mm = 0.0;
    std::uint8_t weapon = 0;
    std::uint8_t suit = 0;
    bool is_suit = false;
};
// TutorialView gains:
/// \brief One prop per live booth (tutorial/course.hpp's booths(); the light armour only while the
///   ego is not light), from the first view on; empty outside a tutorial.
std::vector<TutorialProp> props;
```

`src/unbound/render/renderer_api.hpp`:

```cpp
/// \brief A booth item turning in the world (3D only): `weapon` drawn from its held parts, or,
///   when `suit` is set, that suit's capsule.
struct CourseProp {
    Vec3d center_mm;
    weapon::WeaponType weapon = weapon::WeaponType::k_none;
    std::optional<suit::SuitType> suit;
};
// FrameScene gains `std::vector<CourseProp> course_props;` (main-shell-owned like course_markers;
// buildFrameScene leaves it empty).
```

`src/unbound/render/course_prop.hpp`:

```cpp
/// \brief One turn of a course prop, ns (4 s; engineering choice).
inline constexpr std::int64_t k_course_prop_period_ns = 4'000'000'000;
/// \brief How much larger than held a prop is drawn (engineering choice: readable from a few
///   metres).
inline constexpr double k_course_prop_scale = 2.0;

/// \brief The prop's weapon envelope at `now_ns`: centre prop.center_mm; up +z; forward
///   (cos a, sin a, 0) with a = 2 pi * (now_ns mod k_course_prop_period_ns) /
///   k_course_prop_period_ns (a in [0, 2 pi)); right = cross(forward, up); half_extents =
///   weaponBoxHalfExtents(prop.weapon) * k_course_prop_scale. Pure.
/// \pre prop.weapon != k_none; now_ns >= 0.
[[nodiscard]] WeaponBoxPose coursePropEnvelope(CourseProp const& prop, std::int64_t now_ns);
```

## Acceptance criteria

1. `k_steps` has 33 rows. `k_pipe`, `k_armory` and `k_booths` follow `k_map` with the Design rows. `k_armory` is pickable.
2. `booths()` has one entry per `WeaponType` except `k_none` and `k_flag_throw`, plus the three armours. `resolveCourseMap` on the baked map resolves every booth zone with no problem.
3. `boothEquip` and `suitSwapWeapons` behave per their contracts for every class of the test contract.
4. `GameServer::setAgentSuit` behaves per its contract.
5. In a run past `k_booths`:
   - stepping onto any side-arm or small booth in any suit equips it in its position and in hand;
   - a medium booth on light is refused with the medium line and the loadout is unchanged;
   - after the medium armour it is taken;
   - large weapons need heavy;
   - grenades, mines, grapple, railgun and marker go to the arm with a full pouch;
   - the protector needs heavy;
   - re-entering a booth equips again.
6. The armour booths swap the suit in place. Position and velocity are kept, and armor and energy are full. Positions the new suit lacks are emptied. The light armour booth is live (zone and prop) exactly while the suit is not light.
7. After a death in the armory the ego respawns on the top floor with the suit and loadout of its last booth.
8. In 3D, every live booth shows its prop turning at chest height above the pad: weapons in their held look at twice the size, armours as translucent capsules. The 2D view and the scene viewer are unchanged.
9. `tools/run_tests.sh` and the merge-gate scripts pass.

## Test contract

Do not pin: the line texts beyond the reason they name, the prop period and scale values, colours, booth positions.

`boothEquip`:
- each category in a suit that carries it: the slot as listed, `current_slot` that slot, except arm, which keeps the slot;
- medium on light: `k_needs_medium`, set unchanged;
- large on light and on medium: `k_needs_heavy`;
- protector on light and on medium: `k_needs_heavy`; on heavy: applied;
- the same weapon again: applied, unchanged set;
- melee booths: the melee slot;
- every booth weapon gives a result that validates for the suit when applied.

`suitSwapWeapons`:
- heavy → medium: position 4 emptied, the rest kept;
- heavy → light: positions 3 and 4 emptied;
- heavy with the protector → medium: arm emptied;
- current slot in an emptied position: `defaultSpawnSlot`;
- current slot kept when still occupied;
- light → heavy: unchanged set;
- the result validates for the target suit in every case.

`booths()`, `boothZoneName`: count and order as documented; `boothZoneName` of `k_pistol` is "booth_pistol" and of the medium armour "booth_suit_medium"; names are unique.

`resolveCourseMap`: the baked map has no problems; a copy missing one booth zone reports that booth's missing line.

`GameServer::setAgentSuit`:
- light → heavy on a flat floor: true; suit, weapons, slot, arm item and full pouch for heavy, armor and energy for heavy; position, velocity and shield unchanged; one loadout change row on the next tick;
- heavy → light with a light-valid set: true;
- rejected, nothing changed: an invalid set for the suit; `current_slot` empty or `k_arm`; no body; flag in arm.

Director (director_test harness):
- advance to `k_booths`. resetAgent the ego into `booth_pistol`'s zone: `current_slot == k_weapon_1` and pistol there; `k_booth_used` completes.
- light in `booth_chaingun_m`: unchanged loadout and one queued tutor line containing "medium".
- medium armour then `booth_chaingun_m`: medium, chaingun_m in position 3.
- leave and re-enter `booth_pistol` after taking the shotgun: pistol again.
- `booth_grenade_bouncy_shock`: `arm_weapon` that grenade, full pouch.
- `props`: one per booth, minus the light armour while light; the light armour appears after the medium armour.
- death on the top floor: the respawn is medium with the last loadout.
- booth tools survive an anchor move: take a booth weapon, complete a later phase that moves the anchor (in the test: `k_armory` completing after a booth taken on the way, or a resetAgent into a later target), die, and the respawn still holds the booth weapon. An M pick's row tools still clear on an anchor move (redo's test stays green).

`coursePropEnvelope`: at `now_ns` 0 forward is +x; at a quarter period +y; at one period +x again; up +z; right ⟂ forward and up; half extents scale with the weapon's.

Shell: `buildFrameAssembly` with a tutorial view holding props gives `course_props` with matching centres, weapons and suits; without a tutorial, empty.

Smoke: in director_test, from `k_map`:
- pick nothing;
- advance through `k_pipe` and `k_armory` (resetAgent into the zones);
- take the heavy armour, then a large weapon;
- die;
- the respawn is heavy on the top floor holding it.

## Playtest steps

P-MOD-16 (new; tutorial after the map step; 1080p, then 720p for the refusal lines):
1. The marker leads to the pipe mouth on the roof's SW corner. Riding the pipe ends on the armory's top floor. Falling out and pressing K returns you to the roof.
2. On the top floor, four pistol-sized props turn over amber pads. Stepping on one equips it (slot 1, in hand). Stepping on another swaps.
3. Fly down to the medium floor as light. A medium weapon refuses with the "take the medium armour" line. Take the medium armour: the suit changes where you stand, and a light armour prop appears next to it. Now the medium weapon goes to slot 3.
4. Large floor: heavy armour, then the mortar. Back to light: slots 3 and 4 empty.
5. Ground floor: grenades and mines go to the arm (F throws or places them); the grapple, railgun and marker too. The protector as light is refused.
6. Die on purpose: you respawn on the top floor with the suit and weapons you last took.
7. Props look right: weapons read as the held models, twice the size, turning slowly. Over-corrected: so large they clip the floor above.

## Sequencing

1. `GameServer::setAgentSuit` plus server tests.
2. course.hpp: `Booth`, `booths`, `boothZoneName`, `boothEquip`, `suitSwapWeapons`, `CourseMap::booth_zone` and resolution; course tests. Needs the armory map.
3. ui/render/shell: `TutorialProp`, `CourseProp`, `render/course_prop.hpp` and its 3D draw, the frame-assembly conversion; tests.
4. steps.hpp rows and the director's booths, lines, respawn loadout and props; steps and director tests. Needs steps 1-3.

Not in parallel with other tutorial plans (shared `steps.hpp`, `director.*`).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source:
  - the loadout CSV (positions and classes);
  - the draft (booth contents, light armour rule);
  - engineering choices named (prop height, period, scale, colour).
- [x] No new dependency edge (fallback stated for the render target).
- [x] Simulation invariants hold: `setAgentSuit` is a between-tick server edit; no stepWorld change.
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.
