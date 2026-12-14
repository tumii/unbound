/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <span>
#include <string>
#include <vector>

#include "src/unbound/world/map_data.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/state/controls.hpp"

// Headless physics probes for map dimensions: scripted manoeuvres flown through the real
// GameServer::tick() on a flat probe world, and the per-suit measures the tutorial's disc-jump gap
// and jet climbs are derived from. Tool and test only.
namespace unbound::course_dims {

/// \brief The probe world's take-off platform top, mm.
inline constexpr std::int64_t k_platform_top_mm = 100000;
/// \brief The platform's east edge, mm: flights cross it heading +x; reaches are measured from it.
inline constexpr std::int64_t k_platform_edge_x_mm = 0;
/// \brief How far behind the edge the take-off feet stand, mm.
inline constexpr std::int64_t k_takeoff_setback_mm = 2000;
/// \brief Where the climb probe stands (x, mm; y 0, on the floor at z 0).
inline constexpr std::int64_t k_climb_spot_x_mm = 500000;
/// \brief Settle ticks before a manoeuvre's tick 0, at most.
inline constexpr std::int32_t k_settle_ticks = 100;
/// \brief Manoeuvre ticks a platform flight or climb runs at most.
inline constexpr std::int32_t k_max_flight_ticks = 3000;
/// \brief The probes' inventory: melee and the small disc launcher in position 1 (valid for every
///   suit).
inline constexpr std::array<weapon::WeaponType, k_inventory_slot_count> k_probe_weapons = {
    weapon::WeaponType::k_sword, weapon::WeaponType::k_disc_launcher_s,
    weapon::WeaponType::k_none,  weapon::WeaponType::k_none,
    weapon::WeaponType::k_none,  weapon::WeaponType::k_none};

/// \brief The probe world: flat terrain at z 0 over 2 km x 2 km centred on the origin, and one box
///   platform with top k_platform_top_mm spanning x in [-100 m, k_platform_edge_x_mm], y in
///   [-50 m, 50 m]. Region index built. Pure.
[[nodiscard]] GameMap probeMap();

/// \brief The scripted inputs of one manoeuvre, in manoeuvre ticks (tick 0 = first tick after
///   settling).
/// \detail `jump_tick`: the one tick with jump_pressed; jet is held from the tick after it with
///   `thrust_z` (the jet starts on the tick after `jump_tick`, the probe's convention; a jump on
///   a jet-held tick fires too). `jet_ticks`: the jet is held from the tick after `jump_tick` for
///   `jet_ticks` ticks (0: never held), or to the end of the run when -1 (default). `forward`:
///   move_forward on every tick. `disc`: on `fire_tick` only, fire_pressed and fire_held are
///   set and aim_target is the point `aim_behind_mm` behind the feet of the state before
///   `fire_tick` (result[fire_tick]) along the heading, at sample 0's feet z (the take-off
///   surface); no aim_target on any other tick. With fire_tick 0 that is sample 0's feet. Every
///   tick: view_yaw = the manoeuvre's yaw, view_pitch 0.
struct FlightPlan {
    bool disc = false;
    std::int32_t jump_tick = 0;
    std::int32_t fire_tick = 0;
    std::int64_t aim_behind_mm = 0;
    std::int8_t thrust_z = 1;
    bool forward = true;
    std::int32_t jet_ticks = -1;
};

/// \brief One agent's manoeuvre: suit, inventory (equipped slot = defaultSpawnSlot), start feet
///   position, heading and plan, plus a mid-air start.
/// \detail `airborne` false: the agent settles onto the surface under the start position first
///   (see runManeuver), and the start velocity is ignored. `airborne` true: the body is placed
///   with its feet exactly at (feet_x_mm, feet_y_mm, feet_z_mm) and velocity (start_vx_mm_s,
///   start_vy_mm_s, start_vz_mm_s), no settle tick runs, and result[0] is that placed state.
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

/// \brief One manoeuvre tick's outcome: feet position (mm), velocity (mm/s), grounded, energy,
///   whether the body is wall-locked (AgentBody::ski_locked), whether its grapple is attached
///   (GrapplePhase::k_attached) and the agent's armor (live.vitals.armor).
struct Sample {
    std::int64_t x_mm = 0, y_mm = 0, z_mm = 0;
    bool grounded = false;
    std::int32_t energy = 0;
    std::int64_t vx_mm_s = 0, vy_mm_s = 0, vz_mm_s = 0;
    bool ski_locked = false;
    bool grapple_attached = false;
    std::int32_t armor = 0;  ///< the agent's live.vitals.armor

    friend bool operator==(Sample const&, Sample const&) = default;
};

/// \brief A scripted run's input source: the input for manoeuvre tick `t`, given the latest
///   sample (result[t], i.e. the state before tick t).
using Controller = std::function<PlayerInputState(std::int32_t t, Sample const& last)>;

/// \brief Runs `m` on `map` like runManeuver, but every manoeuvre tick's input is
///   `controller(t, last)`; `m.plan` is ignored. Same result shape: result[0] the settled (or
///   placed, for `airborne`) state, result[t + 1] the state after tick t, fewer samples when the
///   body is lost. Deterministic for a deterministic controller.
/// \pre As runManeuver; for `airborne`, the start position lies inside the play bounds and not
///   inside a solid.
[[nodiscard]] std::vector<Sample> runScripted(GameMap const& map, Maneuver const& m,
                                              Controller const& controller);

/// \brief Flies `m` on `map` through GameServer::tick() and returns the settled state and the
///   state after every manoeuvre tick, in order.
/// \detail Spawns agent 0 (team 0, no spawn hold) with feet at the start position, settles it (up
///   to k_settle_ticks no-key ticks with the heading set, until grounded), then runs max_ticks
///   ticks of the plan's inputs (see FlightPlan). `result[0]` is the settled state; `result[t + 1]`
///   is the state after manoeuvre tick t. The result has max_ticks + 1 samples, or fewer when the
///   agent lost its body. Deterministic. It is runScripted with the plan's inputs as controller;
///   an `airborne` start skips the settle as there.
/// \pre validateLoadout(Loadout{m.suit, m.weapons}); the start position lies above a surface of
///   `map` within the play bounds; m.max_ticks >= 0; plan.jump_tick, plan.fire_tick >= 0;
///   plan.jet_ticks >= -1.
[[nodiscard]] std::vector<Sample> runManeuver(GameMap const& map, Maneuver const& m);

/// \brief A platform flight's measures.
/// \detail The flight is the samples from index jump_tick (the last state before the jump) up to
///   its end: the first sample with index > jump_tick whose feet z < k_platform_top_mm, or that is
///   grounded with x < k_platform_edge_x_mm (landed back), or the last sample. `reach_mm`:
///   the largest x past the platform edge among flight samples at or above the platform top
///   before the flight ends, >= 0.
///   `apex_gain_mm`: highest feet z over the flight minus k_platform_top_mm (>= 0, since the flight
///   starts on the top). `flight_ticks`: end index - jump_tick.
struct FlightResult {
    std::int64_t reach_mm = 0;
    std::int64_t apex_gain_mm = 0;
    std::int32_t flight_ticks = 0;

    friend bool operator==(FlightResult const&, FlightResult const&) = default;
};

/// \brief Runs `plan` for `suit` from the take-off feet on probeMap()'s platform heading +x and
///   measures it (FlightResult). Deterministic.
/// \pre `map` is probeMap() (or has the same platform); plan.jump_tick < k_max_flight_ticks.
[[nodiscard]] FlightResult flyFromPlatform(GameMap const& map, suit::SuitType suit,
                                           FlightPlan const& plan);

/// \brief The probes' measures for one suit.
/// \detail `disc_jump` / `disc_plan`: the best platform flight over the search
///   {disc true, jump_tick in {0,5,10,20,30}, fire_tick = jump_tick + d with d in
///   {5,10,15,20,25,30,40}, aim_behind_mm in {0,500,1000,1500}, thrust_z 1, forward true}: run,
///   jump, jet forward-up and fire at the ground under the feet while airborne. Best = largest
///   reach, ties to the earlier run in jump_tick-major, then d, then aim-ascending order;
///   flyFromPlatform(map, suit, disc_plan) reproduces disc_jump exactly.
///   `jump_jet`: the platform flight {disc false, jump_tick 0}. `jet_climb_mm`: highest feet z
///   minus start feet z of a standing jump plus straight-up jet {disc false, jump_tick 0,
///   thrust_z 1, forward false} at the climb spot.
struct SuitDims {
    suit::SuitType suit = suit::SuitType::k_light;
    FlightResult disc_jump;
    FlightPlan disc_plan;
    FlightResult jump_jet;
    std::int64_t jet_climb_mm = 0;
};

/// \brief measureSuit as SuitDims documents it. Deterministic. \pre `map` is probeMap().
[[nodiscard]] SuitDims measureSuit(GameMap const& map, suit::SuitType suit);

/// \brief measureSuit for light, medium, heavy, in that order. \pre `map` is probeMap().
[[nodiscard]] std::vector<SuitDims> measureAll(GameMap const& map);

/// \brief The dims as one line of JSON, integers only, keys in exactly this order:
///   {"suits":[{"suit":"<name>","disc_jump_reach_mm":N,"disc_jump_apex_mm":N,
///   "disc_jump_ticks":N,"disc_plan":{"jump_tick":N,"fire_tick":N,"aim_behind_mm":N},
///   "jump_jet_reach_mm":N,"jump_jet_apex_mm":N,"jet_climb_mm":N}, ...]}
///   one object per entry of `dims` in order; <name> is the suit's name as suitFromName reads it
///   ("light", "medium", "heavy"); no whitespace. Pure.
[[nodiscard]] std::string dimsJson(std::span<SuitDims const> dims);

}  // namespace unbound::course_dims
