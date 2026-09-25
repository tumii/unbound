# PLAN-suit-common-table: one suit description table in //unbound/common, no suit CRTP

Status: ready
High pair: yes (the kernel signature change touches ~650 test references; a test that passed `HeavySuit{}` for a light-suited state silently changes what it covers if migrated carelessly)
Backlog source: docs/backlog/NEXT--1--investigate-architectural-debt.md, line "no bleed from physics defines outwards, suit and weapon constants are not physics but game specific!"; developer request, session 2026-09-25: "refactor the SUIT types to have a similar central description lookup that is used throughout the project to break the twisted dependency graph"
Concept sources: `csvs/unbound - numbers - armors.csv` rows "mass [kg],100,300,700", "heigth [m],1.8,2,2.2", "armor [hitpoints],500,1500,3500", "energy,1000,2000,4000", "energy-regen [per s],500,750,1000", "energy/dash,300,800,3200", "#thrusters,2,4,8", "relative air drag,1,2,4", "weaponslots,cc--sa--s,cc--sa--s--m,cc--sa--s--m--l", "#grenades,3,4,5"; `csvs/unbound - loadout.csv` rows "light, ... comes with no additional slot; can carry 3 grenades", "medium, ... comes with an additional medium slot; can carry 4 grenades", "heavy, ... comes with a medium and a large slot; can carry 5 grenades"
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

Suit data (names, mass, size, armor, energy, dash cost, thrusters, drag, weapon capacity, grenades) is game design, not physics. Today it lives in three CRTP classes in `physics/suit.hpp`, and about 35 hand-written `switch (suit)` sites in physics, render, app, serve, tools and the stress test each reach into those classes for one number. As a result, input, ui, overview, net, render and config-adjacent code all include a physics header just to name `SuitType`. This plan moves the data into one constexpr table in `//unbound/common/suit` (the same shape as `//unbound/common/weapon`). It also drops the suit CRTP: the kernel reads the suit from `PlayerState::suit_type`. Every consumer then does `suit::describe(t).field`. No gameplay number changes.

## Scope

- In:
  1. New `//unbound/common:suit` library: `SuitType` (`U8`, `k_count` sentinel), `SuitDescription`, `WeaponCapacity`, `k_suits`, `describe`, `name`, `displayName`, `suitFromName`, `weaponPositionCount`, plus the `suit_test` target.
  2. `unbound::SuitType` (physics) is deleted. Every use becomes `suit::SuitType`, with no transitional alias left at the end. `k_suit_type_count` is deleted; use `toUnderlying(suit::SuitType::k_count)`.
  3. The suit CRTP is removed: `SuitEntity`, `SuitEntityType`, `LightSuit`, `MediumSuit`, `HeavySuit`, the three `world_step.cpp` `*AnySuit` dispatchers and every explicit `<LightSuit|MediumSuit|HeavySuit>` instantiation. `step`, `spawnFiredProjectile` and `spawnThrownProjectile` lose their `Suit const&` parameter and read `state.suit_type`. The movement helpers and `airDragAccel` take a `suit::SuitType` or a drag coefficient instead of a suit object.
  4. `physics/suit.hpp` keeps only what is derived or physics-tuning: the typed shared movement constants, `k_thruster_force_newtons_per_unit`, `k_dash_jet_efficiency`, `k_first_eye_offset_mm`, and the free functions `suitCapsule`, `thrustAccel`, `groundFrictionCoeff`, `dashImpulse`, `dashOverchargeNs`, `eyeHeightMm`.
  5. These runtime helpers are deleted and their callers read the table: `suitDisplayName`, `suitRadiusMm`, `suitArmorMax`, `suitHeightMm`, `grenadeCountForSuit` (suit.hpp), `suitWeaponSlotCount`, `SuitCapacity`, `suitCapacity` (loadout.hpp), every file-local `massForSuitType` / `collisionVolumeForSuitType` / armor / energy / name switch (physics_world.cpp, explosion.cpp, projectile.cpp, grapple.cpp, grapple_step.cpp, deployable_step.cpp, render/renderer.cpp, render/suit_render.cpp, render/hud.cpp, render/hud_bar_values.cpp, app/session.cpp, app/main.cpp, physics/loadout_stats.cpp), `suitConfigName` / `suitFromConfigName` (app/loadout_config.cpp), `suitConfigToken` (serve/config_server.cpp), the two `"light"/"medium"/"heavy"` parsers in `tools/scene_viewer/scene_script.cpp`, and the energy literals in `tests/stress/stress_client.cpp`. This closes ISSUES "Physical-damage leftovers" (f).
  6. Headers and targets that included `physics/suit.hpp` only to name `SuitType` include `unbound/common/suit/suit_type.hpp` (or `suits.hpp` when they read the table) and depend on `//unbound/common:suit`. They drop their `//src/unbound/physics:types` dependency when nothing else in the target needs it.
- Out (non-goals and follow-ups; put them in the hand-over, do not implement):
  - Any number change, and any new per-suit field the code does not already read. Shield stays the global `k_shield_max_hitpoints`, even though the armors CSV lists it per suit (500 for all three).
  - Moving the shared movement tuning (run, ski, jump, energy drain) into common or making it per suit.
  - `PhysicsEntity` / `ProjectileEntity` and the projectile CRTP classes (PLAN-projectile-weapon-identity territory). `PhysicsEntity` stays for them.
  - `defaultLoadout`, `suitHasSlot` and `capacityHolds` stay in `physics/loadout.hpp` (loadout policy); only their data source changes.
  - Per-suit presentation data stays where it is, with its switch: `thrusterLayout` (physics/thruster_layout.hpp), `overviewSuitGlyph` (render/minimap_layout.cpp), `botDisplayName` (physics/bot_name.hpp).
  - Moving `bot_name.hpp` or deriving bot names from `suit::name`.
  - Wire or config format changes: none. Suit bytes and config tokens stay identical.
  - Editing MAP.md, STATUS.md or GUIDELINES.md (the orchestrator does that on landing; see "Doc impact").

## Current state

- `src/unbound/physics/suit.hpp`: `enum class SuitType { k_light, k_medium, k_heavy }` (int-backed), `k_suit_type_count = 3`, raw `k_shared_*` movement doubles, `k_thruster_force_newtons_per_unit = 1950.0 / 2.0`, `k_dash_jet_efficiency = 0.9`, and the CRTP base `SuitEntity<Derived>`, which derives `collisionVolume`, `thrustAccel`, `groundFrictionCoeff`, `dashImpulse`, `dashOverchargeNs` and the shared accessors from the per-class raw data. It also holds `SuitEntityType`, the three classes `LightSuit` / `MediumSuit` / `HeavySuit` (raw values with CSV comments, plus an unused `slots()`), and five runtime switch helpers (`suitDisplayName`, `suitRadiusMm`, `suitArmorMax`, `suitHeightMm`, `grenadeCountForSuit`), plus `k_first_eye_offset_mm` and `eyeHeightMm`.
- `src/unbound/physics/entity.hpp` / `entity.cpp`: `PhysicsEntity<Derived>`, `PhysicsEntityType`, `volumeOf<Entity>()` (only suit users), and `airDragAccel<Entity>`, instantiated only for the three suits.
- Kernel templates on `SuitEntityType Suit`: `movement.hpp` (`walkDriveAccel`, `groundModeAccel`, `skiOmnidirectionalAccel`, `skiDirectionalAccel`, `skiSteerAccel`, `jumpImpulse`; instantiated in movement.cpp), `physics_world.hpp` (`step`, two overloads; instantiated at physics_world.cpp ~l.1877), `projectile.hpp` (`spawnFiredProjectile`, `spawnThrownProjectile`; instantiated at projectile.cpp ~l.1062), and `thruster_layout.hpp` (`detail::bootZFraction<Suit>`). `world_step.cpp` (~l.43–87) switches `state.suit_type` into them.
- `src/unbound/physics/loadout.hpp`: `suitWeaponSlotCount` (2/3/4), `SuitCapacity{sidearm, small, medium, large}`, `suitCapacity` ({1,1,0,0} / {1,1,1,0} / {1,1,1,1}), `suitHasSlot`, `capacityHolds`, `defaultLoadout`. `physics/weapon.hpp` `armCapacity(SuitType, ArmItem)` reads `grenadeCountForSuit`.
- Wire: `sync/serialization.cpp` `checkedSuit` rejects `raw >= k_suit_type_count` and writes the suit as `u8`. `net/messages.hpp` documents the same check.
- Configs store suit names as strings (`GameConfig::loadout_<i>_suit = "light"`, config/game_config.hpp ~l.454). They are mapped at the app edge (app/loadout_config.cpp ~l.159–193) and again in serve (config_server.cpp ~l.2031).
- The pattern to follow: `unbound/common/weapon/` (`weapon_type.hpp` enum, `weapon_description.hpp` struct, `weapons.hpp` table + `describe`/`name`/`displayName` + `static_assert(isKeyedByIndex(...))`, `weapons.test.cpp`, BUILD target `:weapon` + `:weapon_test`). `unbound/common/units.hpp` already has `KilogramF64`, `MilliMeterF64` and `PerMilliMeterF64`. `unbound/common/enum.hpp` has `toUnderlying` and `isKeyedByIndex`.
- `scripts/depgraph.py` only sees `//src/unbound/...`. Edges into `//unbound/common` are not checked, and package-level edges such as `input -> physics` remain because those packages also need `PlayerState`. What shrinks is target-level deps and the physics headers pulled in for one enum.
- Related plans: PLAN-weapon-common-cleanup (draft) and PLAN-projectile-weapon-identity (draft) both edit `world_step.cpp` and `projectile.hpp/.cpp`. See Sequencing.

## Design

### Files

- Add `unbound/common/suit/suit_type.hpp`, `suit_description.hpp`, `suits.hpp`, `suits.test.cpp`.
- `unbound/common/BUILD.bazel` gains:
  - `cc_library(name = "suit", hdrs = [the three headers], deps = [":enum", ":fundamental_types", ":units"])`. No dependency on `:weapon`: capacity is four named counts, not a category-keyed array.
  - `cc_test(name = "suit_test", srcs = ["suit/suits.test.cpp"], deps = [":suit", gtest, gtest_main])`.
- `//src/unbound/physics:types` adds `//unbound/common:suit`. So does every other target that names `suit::SuitType`.
- Include spelling: `#include "unbound/common/suit/suits.hpp"`, the same as the weapon headers.
- Dependency direction: `//src/...` → `//unbound/common:suit`. This is new but allowed: common is visible to `//src`, `//tests` and `//tools`. There is no edge from common into `src`.

### The table

`SuitType` keeps its enumerator order and values: `k_light = 0`, `k_medium = 1`, `k_heavy = 2`, then `k_count`. Wire bytes and value-initialised defaults are therefore unchanged.

| Field | Type | light / medium / heavy | Source |
|---|---|---|---|
| `name` | `std::string_view` | "light" / "medium" / "heavy" | today's config tokens |
| `display_name` | `std::string_view` | "Light" / "Medium" / "Heavy" | today's `LightSuit::name()` etc. |
| `mass` | `KilogramF64` | 100 / 300 / 700 kg | armors CSV "mass [kg]" |
| `height` | `MilliMeterF64` | 1800 / 2000 / 2200 mm | armors CSV "heigth [m]" |
| `radius` | `MilliMeterF64` | 300 / 500 / 700 mm | engineering choice (existing, not in the CSV) |
| `armor` | `I32` | 500 / 1500 / 3500 | armors CSV "armor [hitpoints]" |
| `energy` | `I32` | 1000 / 2000 / 4000 | armors CSV "energy" |
| `energy_regen_per_second` | `I32` | 500 / 750 / 1000 | armors CSV "energy-regen [per s]" |
| `dash_energy_cost` | `I32` | 300 / 800 / 3200 | armors CSV "energy/dash" |
| `thruster_count` | `U8` | 2 / 4 / 8 | armors CSV "#thrusters" |
| `air_drag` | `PerMilliMeterF64` | 2e-6 / 4e-6 / 8e-6 per mm | CSV "relative air drag" 1/2/4 × the existing 2e-6/mm base |
| `capacity` | `WeaponCapacity` | {1,1,0,0} / {1,1,1,0} / {1,1,1,1} | armors CSV "weaponslots" + loadout.csv suit rows |
| `grenades` | `U8` | 3 / 4 / 5 | armors CSV "#grenades" |

Each value is copied verbatim from today's `LightSuit` / `MediumSuit` / `HeavySuit` private constants, `suitCapacity` and `suitDisplayName`. The CSV comments move onto the table rows as `//` row comments, the same as `weapons.hpp` (the only permitted non-Doxygen comments, matching the weapon table). `weaponPositionCount(t)` is the sum of `capacity`, which gives 2 / 3 / 4, matching today's `suitWeaponSlotCount`. `physics/loadout.hpp` asserts at compile time that every suit's `weaponPositionCount` is ≤ 4 (the number of `k_weapon_n` positions).

### Physics after the CRTP

- `physics/suit.hpp` includes `unbound/common/suit/suits.hpp`, `core/units.hpp` and `physics/volume.hpp`, and nothing from `entity.hpp` or `slot.hpp`.
- The raw `k_shared_*` doubles become typed constants with the same values:
  - `k_run_top_speed` (`Speed`, 10000 mm/s)
  - `k_run_accel` (`Acceleration`, 64000 mm/s²)
  - `k_ski_friction_coeff` (`PerSecondF64`, 0.01/s)
  - `k_ski_min_speed` (`Speed`, 8000 mm/s)
  - `k_ski_steer_accel` (`Acceleration`, 6400 mm/s²)
  - `k_jump_impulse` (`Speed`, 4500 mm/s)
  - `k_jump_directional_boost` (`Speed`, 3000 mm/s)
  - `k_jump_min_interval` (`NanosecondI64`, 800 ms)
  - `k_energy_drain_per_second` (`I32`, 1000)

  Their existing Doxygen moves along with them, including the long rationale on the jump interval. The old names are deleted. References in comments (state.hpp ~l.178, physics_world.hpp ~l.59, deployable.hpp ~l.61) and in `heading_movement_test.cc` ~l.306 are updated.
- The free functions in the API sketch replace the `SuitEntity` members. **Each keeps its formula's operation order verbatim** (for example, `thrustAccel` stays `(thruster_count * k_thruster_force_newtons_per_unit / mass_in_kg) * (m / (s * s))`), so every double comes out bit-identical and `replay_test` keeps passing unmodified. `-ffp-contract=off` is already set.
- `step` takes a local `suit::SuitDescription const& suit_row = suit::describe(prev.suit_type);` and replaces each `suit.x()` with a row field, a typed constant or a free function. `spawnFiredProjectile` and `spawnThrownProjectile` do the same from `state.suit_type`.
- `stepWorld` (world_step.cpp) calls `step`, `spawnFiredProjectile` and `spawnThrownProjectile` directly. `stepAnySuit`, `spawnFiredAnySuit` and `spawnThrownAnySuit` are deleted.
- `entity.hpp`:
  - `template airDragAccel<Entity>` becomes the non-template `airDragAccel(PerMilliMeterF64 air_drag, Vec3<Speed> const& velocity)`, with the same body (`velocity * (-air_drag * magnitude(velocity))`) and defined in entity.cpp. `step` calls it with `suit_row.air_drag`.
  - `volumeOf` is deleted.
  - `PhysicsEntity` and `PhysicsEntityType` stay for the projectile classes. Their Doxygen stops mentioning suits.
- `thruster_layout.hpp`: `detail::bootZFraction<Suit>()` becomes `detail::bootZFraction(suit::SuitType)`, constexpr, reading `radius` and `height` from the table. The switch in `thrusterLayout` stays and gets a `k_count` fall-through to the light table, matching the other switches' existing fallback.
- Any other switch over `suit::SuitType` that remains (`bot_name.hpp`, `thruster_layout.hpp`, `minimap_layout.cpp`, `defaultLoadout`) keeps its current fallback value after the switch. `k_count` hits the fallback.
- Doxygen in touched headers (`physics_world.hpp` step, `movement.hpp` file comment, `projectile.hpp` spawn functions, `entity.hpp`) stops describing CRTP dispatch and states that the suit is read from the state's `suit_type`.

### Name mapping at the edges

- `app/loadout_config.cpp`:
  - It writes `suit::name(t)`.
  - It parses with `suit::suitFromName(s).value_or(suit::SuitType::k_light)`, the same fallback as today.
  - `installLoadoutChoices` builds the suit choices by iterating `suit::k_suits` (`.name`).
- `serve/config_server.cpp` uses `suit::name` for `/loadout_tables` tokens and `suit::displayName` where it showed `LightSuit::name()` via `loadoutStats`. The JSON keys and values are unchanged.
- `tools/scene_viewer/scene_script.cpp`: `--suit` and `--agent suit=` parse with `suit::suitFromName`. An unknown name still returns the same error strings (`"unknown --suit '<v>'"`, `"--agent: unknown suit '<v>'"`).
- `tests/stress/stress_client.cpp` sets `m_energy_max = suit::describe(m_config.suit).energy`.

### Threads, wire, config, keys

No thread changes. The wire is unchanged: the same `u8`, and the range check becomes `raw >= toUnderlying(suit::SuitType::k_count)`. No format bump. Config keys and tokens are unchanged. No change to KEYS.md.

### Public API sketch

```cpp
// unbound/common/suit/suit_type.hpp
namespace unbound { inline namespace common { namespace suit {
/// \brief The three armor classes; values are wire bytes and must not be reordered.
enum class SuitType : U8 {
    k_light = 0,
    k_medium,
    k_heavy,
    //
    k_count  ///< sentinel for size check (must stay last); never a valid suit
};
}}}

// unbound/common/suit/suit_description.hpp
namespace unbound { inline namespace common { namespace suit {
/// \brief How many weapons of each size class a suit may carry across its numbered weapon
///   positions, wherever they sit. A weapon of class c may also use a slot of any larger class
///   (the rule lives in physics/loadout.hpp `capacityHolds`).
struct WeaponCapacity {
    U8 sidearm = 0;
    U8 small = 0;
    U8 medium = 0;
    U8 large = 0;
};

/// \brief Static properties of one \ref SuitType, the design data of csvs/unbound - numbers -
///   armors.csv. Everything derived from it (capsule, thrust, dash) lives in physics/suit.hpp.
struct SuitDescription {
    SuitType type;                  ///< key; equals the entry's index in \ref k_suits
    std::string_view name;          ///< lowercase, as spelled in config files ("light")
    std::string_view display_name;  ///< what a player reads ("Light")
    KilogramF64 mass;
    MilliMeterF64 height;           ///< capsule height, feet to head top
    MilliMeterF64 radius;           ///< capsule radius
    I32 armor;                      ///< armor hitpoints at spawn
    I32 energy;                     ///< energy pool
    I32 energy_regen_per_second;
    I32 dash_energy_cost;
    U8 thruster_count;
    PerMilliMeterF64 air_drag;      ///< times speed times velocity gives the drag deceleration
    WeaponCapacity capacity;
    U8 grenades;                    ///< grenade pouch size
};
}}}

// unbound/common/suit/suits.hpp
namespace unbound { inline namespace common { namespace suit {
/// \brief Every suit, indexed by \ref SuitType, ordered light, medium, heavy.
/// \detail Invariants checked by static_assert next to the table: one entry per SuitType, keyed by
///   index. For every row: mass, radius, energy, energy_regen_per_second and air_drag > 0;
///   height > 2 * radius (a valid capsule); 0 < dash_energy_cost <= energy (a full pool affords a
///   dash); thruster_count >= 1.
inline constexpr std::array k_suits = std::to_array<SuitDescription>({ /* table above */ });

/// \brief All static properties of `t`.
/// \pre `t` is `k_light`, `k_medium` or `k_heavy`; `k_count` or any other byte is undefined
///   behavior (callers that read untrusted bytes range-check against `k_count` first, as the wire
///   decoder does).
[[nodiscard]] constexpr SuitDescription const& describe(SuitType t);
/// \brief `describe(t).name`. \pre as `describe`.
[[nodiscard]] constexpr std::string_view name(SuitType t);
/// \brief `describe(t).display_name`. \pre as `describe`.
[[nodiscard]] constexpr std::string_view displayName(SuitType t);
/// \brief The suit whose `name` equals `s` exactly (case-sensitive), `std::nullopt` for any other
///   string, including "", a display name such as "Light", and surrounding whitespace.
[[nodiscard]] constexpr std::optional<SuitType> suitFromName(std::string_view s);
/// \brief How many numbered weapon positions `t` exposes: the sum of `describe(t).capacity`'s four
///   counts. Strictly increasing from light to medium to heavy.
/// \pre as `describe`.
[[nodiscard]] constexpr U8 weaponPositionCount(SuitType t);
}}}

// src/unbound/physics/suit.hpp (namespace unbound)
/// \brief The collision capsule of `t`: radius `describe(t).radius`, cylinder segment
///   `describe(t).height - 2 * radius` (so the total height equals `describe(t).height`).
/// \pre `t` valid (see suit::describe).
[[nodiscard]] constexpr Capsule suitCapsule(suit::SuitType t);
/// \brief Jet acceleration of `t`: `thruster_count * k_thruster_force_newtons_per_unit / mass`
///   (N/kg is m/s^2).
/// \pre `t` valid.
[[nodiscard]] constexpr Acceleration thrustAccel(suit::SuitType t);
/// \brief Ground friction rate of `t`: `(k_run_accel - air_drag * k_run_top_speed^2) /
///   k_run_top_speed`, the rate at which friction alone caps a flat run at `k_run_top_speed`.
/// \pre `t` valid.
[[nodiscard]] constexpr PerSecondF64 groundFrictionCoeff(suit::SuitType t);
/// \brief The dash's instant velocity change: `thrustAccel(t) * (k_dash_jet_efficiency *
///   dash_energy_cost / k_energy_drain_per_second) s`.
/// \detail Jetting drains `k_energy_drain_per_second` per second at `thrustAccel(t)`, so
///   `dash_energy_cost / k_energy_drain_per_second` seconds of jetting cost one dash; the dash
///   delivers that velocity change instantly, scaled by `k_dash_jet_efficiency` (< 1, so a dash
///   is never more efficient than jetting). Strictly increasing in dash cost and in thrustAccel.
/// \pre `t` valid.
[[nodiscard]] constexpr Speed dashImpulse(suit::SuitType t);
/// \brief How long a dash suspends `t`'s energy regen: `dash_energy_cost * 1e9 /
///   energy_regen_per_second` ns, floored to the nanosecond (integer arithmetic).
/// \pre `t` valid (regen > 0 is a table invariant).
[[nodiscard]] constexpr NanosecondI64 dashOverchargeNs(suit::SuitType t);
/// \brief First-person eye height above `t`'s feet: `describe(t).height - k_first_eye_offset_mm`.
/// \pre `t` valid.
[[nodiscard]] constexpr MilliMeterF64 eyeHeightMm(suit::SuitType t);

// src/unbound/physics/entity.hpp
/// \brief Quadratic drag acceleration on a body with drag coefficient `air_drag` moving at
///   `velocity`: `-air_drag * |velocity| * velocity`. Zero for zero velocity; always opposite to
///   `velocity`; magnitude `air_drag * |velocity|^2`.
Vec3<Acceleration> airDragAccel(PerMilliMeterF64 air_drag, Vec3<Speed> const& velocity);

// src/unbound/physics/movement.hpp: each helper's first parameter changes from `Suit const& suit`
// to `suit::SuitType suit`; the rest of each signature and every existing \brief/\detail/\pre
// stays, with "suit.runAccel()" etc. rewritten to the constant or free function it now reads.
// Example:
/// \pre `suit` valid (see suit::describe); plus the existing preconditions.
Vec3<Speed> jumpImpulse(suit::SuitType suit, Vec3<Speed> const& velocity,
                        Vec3<double> const& ground_normal,
                        Vec3<double> const& horizontal_direction);

// src/unbound/physics/physics_world.hpp
/// \brief Advances one agent by one tick with the tunables of `prev.suit_type` (existing Doxygen
///   kept, with `suit.x()` references rewritten to the table field / free function they read).
/// \pre `prev.suit_type` is a valid suit (not `k_count`).
PlayerState step(PlayerState const& prev, PlayerInputState const& input, GameMap const& map,
                 MovementConstraint const& constraint = MovementConstraint{});
/// \pre as above.
PlayerState step(PlayerState const& prev, PlayerInputState const& input, GameMap const& map,
                 MovementConstraint const& constraint, std::span<StructurePrimitive const> solids,
                 std::uint8_t live_owned_mines_count = 0);

// src/unbound/physics/projectile.hpp: the same change; the suit is `state.suit_type`.
/// \pre `state.suit_type` valid; plus the existing pellet_index precondition.
ProjectileState spawnFiredProjectile(PlayerState const& state, PlayerInputState const& input,
                                     MovementConstraint const& constraint,
                                     std::size_t pellet_index = 0);
/// \pre `state.suit_type` valid.
ProjectileState spawnThrownProjectile(PlayerState const& state, PlayerInputState const& input,
                                      MovementConstraint const& constraint);
```

### Doc impact (for the orchestrator on landing, not the coder)

- MAP.md physics:
  - "Suits are CRTP, no vtables" becomes "Suits are rows of `//unbound/common:suit` (`suit::describe`), no vtables".
  - The `suit.hpp` bullet now names the derived free functions.
  - Add a `common/suit` line wherever `common/weapon` is listed.
- STATUS.md l.672 ("CRTP `step<Suit>`") is updated the same way.
- ISSUES "Physical-damage leftovers" (f) is closed.
- GUIDELINES.md needs no edit: a table lookup keyed by a small enum is data, not runtime polymorphism.

## Acceptance criteria

- `unbound/common/suit/{suit_type,suit_description,suits}.hpp` and `suits.test.cpp` exist. `//unbound/common:suit` and `//unbound/common:suit_test` build and pass.
- For each of light, medium and heavy, every `k_suits` field equals the value the old class, `suitCapacity`, `suitWeaponSlotCount` or `suitDisplayName` gave. Step 1 proves this with a temporary `static_assert` that is deleted in step 2.
- `grep -rnE "\bLightSuit\b|\bMediumSuit\b|\bHeavySuit\b|SuitEntity|SuitEntityType|volumeOf|k_suit_type_count|suitDisplayName|suitRadiusMm|suitArmorMax|suitHeightMm|grenadeCountForSuit|suitWeaponSlotCount|SuitCapacity|suitCapacity\(|AnySuit|massForSuitType|collisionVolumeForSuitType|suitConfigName|suitFromConfigName|suitConfigToken|k_shared_" src tools tests unbound` finds nothing.
- `grep -rn "enum class SuitType" src` finds nothing. `grep -rn "using suit::" src tools tests` finds nothing. Every use is spelled `suit::SuitType`.
- `grep -rnE "switch \((state\.|prev\.|m_config\.|loadout\.)?suit(_type)?\)" src tools tests` lists only `bot_name.hpp`, `thruster_layout.hpp`, `minimap_layout.cpp` and `loadout.hpp` (`defaultLoadout`).
- `grep -rn '"light"\|"medium"\|"heavy"' src tools tests --include=*.cpp --include=*.hpp`, excluding `_test.cc` and `config/game_config.hpp`'s default values, finds nothing outside `unbound/common/suit/suits.hpp`.
- No non-test file outside `src/unbound/physics/` includes `physics/suit.hpp` unless it calls one of that header's own functions or constants (`suitCapsule`, `thrustAccel`, `groundFrictionCoeff`, `dashImpulse`, `dashOverchargeNs`, `eyeHeightMm`, `k_first_eye_offset_mm`, the typed shared constants).
- `step`, `spawnFiredProjectile`, `spawnThrownProjectile`, the six movement helpers and `airDragAccel` are non-template functions with the signatures above. movement.cpp, physics_world.cpp, projectile.cpp and entity.cpp contain no explicit instantiations.
- `bazel test //...` passes. `replay_test` passes unmodified. No test changes an expected value. Deleted tests are only those that pinned a raw tuning literal, such as `EXPECT_EQ(LightSuit::energyMax(), 1000)`, or tested the removed CRTP concept.
- `scripts/dependency-graph.sh --check` reports no disallowed edge that it did not report before this plan.
- Wire bytes are unchanged: `sync` and `net` round-trip tests pass without changes to their expected encodings.

## Test contract

Tests for the new common library go in `unbound/common/suit/suits.test.cpp`. Physics tests stay in `src/unbound/physics/suit_test.cc` (rewritten against the free functions) and the existing kernel tests. Assert relations and documented formulas, never table literals.

- `suit::describe`
  - Classes: each valid `SuitType`.
  - Assert: `describe(t).type == t` for all three.
  - Assert the documented invariants per row: positive mass, radius, energy, regen and drag; `height > 2 * radius`; `0 < dash_energy_cost <= energy`; `thruster_count >= 1`.
  - `k_count` is a precondition violation and undefined: do not test it.
  - Also check at compile time: `static_assert(name(SuitType::k_heavy) == "heavy")`-style folding for one suit, to prove that the constexpr use works.
- `suit::name` / `suit::displayName`
  - All names are pairwise distinct, and so are all display names.
  - Names are lowercase (`name == lowercase(name)`).
- `suit::suitFromName`
  - Every suit's `name` round-trips.
  - These return `nullopt`: `""`, `"Light"` (the display name), `" light"`, `"light "`, `"LIGHT"`, `"bot_light"`, `"unknown"`.
- `suit::weaponPositionCount`
  - Equals the sum of the four capacity counts for each suit.
  - Strictly increasing from light to medium to heavy (documented).
  - Every suit's count is ≤ the number of `InventorySlot::k_weapon_n` positions. That is a physics test, in `loadout_test.cc`.
- `suitCapsule(t)`
  - For each suit: `radius == describe(t).radius`; the total capsule height (segment + 2 × radius) equals `describe(t).height`.
- `thrustAccel(t)`
  - For each suit: equals `thruster_count * k_thruster_force_newtons_per_unit / mass` within 1e-9 relative.
- `groundFrictionCoeff(t)`
  - For each suit: the documented formula.
  - Friction at `k_run_top_speed` plus drag at `k_run_top_speed` balances `k_run_accel`, within 1e-9 relative.
- `dashImpulse(t)`
  - For each suit: the documented formula.
  - Strictly less than `thrustAccel(t)` × (cost / drain) seconds, because efficiency < 1.
- `dashOverchargeNs(t)`
  - For each suit: equals the documented integer expression, compared exactly, since it is integer arithmetic.
- `eyeHeightMm(t)`
  - For each suit: `describe(t).height - k_first_eye_offset_mm`.
  - Strictly below the capsule top.
- `airDragAccel(c, v)`
  - Zero velocity gives zero.
  - Nonzero `v`: the result is antiparallel to `v`, with magnitude `c * |v|^2`.
  - Doubling `|v|` quadruples the magnitude.
  - `c = 0` gives zero.
- `step` (reads `prev.suit_type`)
  - Two states identical except `suit_type` (light vs heavy), both airborne and jetting straight up for one tick: the light state gains strictly more upward speed than the heavy one, because the light suit has more thrust per kg.
  - For each suit, a jet tick drains energy, and a dash tick with enough energy deducts exactly `describe(t).dash_energy_cost`.
  - Precondition: `suit_type == k_count` is undefined. Do not test it.
- `spawnFiredProjectile` / `spawnThrownProjectile`
  - For each suit, the spawned projectile starts outside `suitCapsule(state.suit_type)` of its owner. This is the existing muzzle-clearance relation, now keyed by the state.
- Wire decode
  - A suit byte equal to `toUnderlying(suit::SuitType::k_count)` is rejected. `k_count - 1` is accepted.
- Config edge (`app/loadout_config`)
  - A config suit string of `"medium"` loads as medium.
  - An unknown string loads as light (the documented fallback).
  - The installed suit choices are exactly the three names, in table order.
- Scene script
  - `--suit heavy` parses.
  - `--suit Heavy` returns the documented `unknown --suit` error.
- Smoke
  - Existing `replay_test`, unmodified: a recorded multi-agent match with light, medium and heavy agents replays to the same state hash.
  - Plus one new `physics_world_test` case: a three-agent `stepWorld` (one agent per suit, all jetting and firing for 100 ticks) runs with no suit-typed argument anywhere and leaves each agent's energy ≤ its own `describe(suit).energy`.
- Do not test:
  - Any table literal (masses, 1000 energy, 3 grenades, and so on).
  - The typed shared constants' values.
  - Enumerator numeric values, other than `k_count` as the decode bound.
  - Internal locals of `step`.

## Playtest steps

No behaviour should change. Run `./play`, local game, testbed map.

1. Spawn as each of light, medium and heavy in turn (loadout screen, N).
   - Correct: the HUD armor and energy bars start full at the same size as on `main`. The loadout screen shows "Light", "Medium" and "Heavy" with the same stats (mass, armor, energy, thrusters, weapon slots). The heavy can still equip mortar and large weapons; the light cannot.
   - Wrong: any stat that differs from a `main` build, or a heavy restricted to two weapon positions.
2. For each suit, jet straight up from standstill for one second, then double-tap to dash.
   - Correct: the light rises fastest. The heavy dash is the long lunge with the ~3.2 s regen pause.
   - Wrong: all three suits feel identical, which would mean the kernel is reading one suit for everyone.
3. Host with one bot per suit (`\bot spawn` or the default fill) and open the minimap.
   - Correct: dot and bar glyphs per suit as before, with bot names `bot_light` / `bot_medium` / `bot_heavy`.
4. `./play --configure`, loadout tab.
   - Correct: the suit dropdown lists light / medium / heavy. Switching the suit filters the weapon positions as before.

## Sequencing

Each step builds and passes `bazel test //...` on its own. Commit after each.

1. **Common table.** Add `unbound/common/suit/*` and the BUILD targets with values mirrored from physics. Nothing uses them yet. In `physics/suit.hpp`, add a temporary block of `static_assert`s: every raw accessor of `LightSuit`, `MediumSuit` and `HeavySuit`, `suitCapacity`, `suitWeaponSlotCount` and `suitDisplayName` equals the matching `suit::describe(suit::SuitType::k_x)` field (compare `U8` and `I32` by value, quantities with `==`). It proves the copy is exact. The old `unbound::SuitType` and the new `suit::SuitType` coexist in different namespaces; the assert block converts by `k_light` ↔ `k_light` name.
2. **Retire the physics enum.** Delete `enum class SuitType` and `k_suit_type_count` from physics/suit.hpp. Add a transitional `using suit::SuitType;` inside `namespace unbound` in physics/suit.hpp, deleted in step 5. The three classes' raw accessors now return `suit::describe(...)` fields, and their private constants go. Delete the step-1 asserts and the unused `slots()`. Replace `k_suit_type_count` uses with `toUnderlying(suit::SuitType::k_count)` (serialization.cpp, messages docs, any test). Add `//unbound/common:suit` to `physics:types` deps.
3. **Runtime helpers to table reads.** Replace every item in Scope In 5 with `suit::describe(t).field`, `suit::name`, `suit::displayName`, `suit::suitFromName` or `suit::weaponPositionCount`, then delete the helpers. This includes `loadout.hpp`'s `SuitCapacity`/`suitCapacity`, whose readers use `suit::WeaponCapacity` and `describe(t).capacity`. Do this file by file; the CRTP classes still exist, so the kernel is untouched.
4. **Drop the CRTP.** This is one atomic commit, because signatures and all callers change together.
   - Add the typed shared constants and the free functions to physics/suit.hpp.
   - Change `airDragAccel`, the movement helpers, `step`, `spawnFiredProjectile`, `spawnThrownProjectile` and `bootZFraction` as specified.
   - Delete the instantiations, the `*AnySuit` dispatchers, `SuitEntity`, `SuitEntityType`, the three classes, `volumeOf` and the `k_shared_*` doubles.
   - Migrate every test. `step(s, in, map, XSuit{}, ...)` becomes `step(s, in, map, ...)`. Where `XSuit` is not light, first check whether `s.suit_type` is already `k_x`: `makeSpawnState` from a loadout sets it, and a default `PlayerState` is light. If it is not, set `s.suit_type = suit::SuitType::k_x` before the call, so the test covers the same suit as before. `XSuit::energyMax()` and the like become `suit::describe(suit::SuitType::k_x).energy`, and derived members become the free functions.
   - Rewrite `suit_test.cc` against the free functions per the test contract, deleting its CRTP-concept and literal-pinning cases.
5. **Qualify and cut includes.**
   - Delete the transitional `using suit::SuitType;`. Spell `suit::SuitType` everywhere (sed-able: `\bSuitType::` → `suit::SuitType::`, then fix declarations).
   - Files that included `physics/suit.hpp` only for the enum or table include `unbound/common/suit/suit_type.hpp` or `suits.hpp` instead. Expected: `input/keymap.hpp`, `ui/join_flow.hpp`, `ui/session_derivations.hpp`, `overview/overview.hpp`, `net/messages.hpp`, `render/session_types.hpp`, `render/hud.hpp`, `render/minimap_layout.hpp`, `render/suit_render.hpp`, `render/view_cameras.hpp` (unless it calls `eyeHeightMm`), `physics/bot_name.hpp`, `app/shell_panels.cpp`, `server/game_host.hpp`, `tests/stress/*`, `tools/scene_viewer/scene_script.hpp`.
   - Add `//unbound/common:suit` to each target's deps. Remove `//src/unbound/physics:types` from a target only when no header of the target includes any other physics header.
   - Run `scripts/dependency-graph.sh --check`.
6. **Doxygen sweep.** Remove the CRTP wording from `physics_world.hpp`, `movement.hpp`, `projectile.hpp`, `entity.hpp` and `view_tuning.hpp`'s comment that names `HeavySuit`.

Parallelism: run this plan after PLAN-weapon-common-cleanup has landed, since both edit `world_step.cpp`, `projectile.hpp/.cpp` and `loadout.hpp`. Do not run it in parallel with PLAN-projectile-weapon-identity (`projectile.hpp/.cpp` spawn functions), PLAN-arm-item-extensions (`weapon.hpp` `armCapacity`, `loadout.hpp`) or anything that edits `physics_world.cpp`. It has no file overlap with PLAN-client-actions, PLAN-win2-internet-test or PLAN-win6-portable-verify.

## Open questions

(none)

Decided with the developer on 2026-09-25: the suit CRTP is dropped entirely, with a runtime `SuitType` read from the state rather than one template over the table. The qualification to `suit::SuitType` happens in this plan, with no follow-up cleanup plan.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (armors CSV and loadout CSV rows, the existing radius and drag-base engineering choices; no new number).
- [x] No new dependency edge violates MAP.md; no include cycle (common never includes src).
- [x] Simulation invariants in GUIDELINES.md hold: `stepWorld` stays pure; state stays fixed-point; formulas keep their operation order so results are bit-identical.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
