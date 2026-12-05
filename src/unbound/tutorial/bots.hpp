/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

#include "src/unbound/tutorial/course.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"

// The tutorial's scripted agents: one roster (the boss, then six target bots) and the three
// cluster scripts that drive the bots. Every script is a pure function of the bots' own
// simulation states, their anchors and the script's own memory, never a clock or device; none of
// them ever fires or melees, and only the heavy throws (the protector placement).
namespace unbound::tutorial {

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

/// \brief The heavy target bot's id.
inline constexpr std::uint64_t k_bot_heavy_id = 102;
/// \brief The first medium target bot's id (the second is + 1).
inline constexpr std::uint64_t k_bot_medium_id = 103;
/// \brief The first light target bot's id (the others are + 1 and + 2).
inline constexpr std::uint64_t k_bot_light_id = 105;

/// \brief Seconds from a bot's death to its respawn at its anchor.
inline constexpr double k_bot_respawn_s = 5.0;
/// \brief Horizontal distance from its anchor beyond which a resting bot walks home, mm.
inline constexpr std::int64_t k_bot_home_radius_mm = 1500;
/// \brief Ticks the heavy jets upward before it hovers.
inline constexpr std::int32_t k_hover_climb_ticks = 40;
/// \brief The share of the suit's energy at or below which the heavy's hover counts as empty.
inline constexpr double k_bot_empty_fraction = 0.02;
/// \brief The share of the suit's energy at or below which a medium's climb ends: the rest brakes
///   its fall, since a medium's jet cannot stop a fall from a climb that emptied it.
inline constexpr double k_pair_climb_reserve_fraction = 0.5;
/// \brief Height above its anchor below which a falling medium brakes, mm.
inline constexpr std::int64_t k_brake_height_mm = 9000;
/// \brief Fall speed at or above which a medium below k_brake_height_mm brakes, mm/s.
inline constexpr std::int64_t k_brake_speed_mm_s = 6000;
/// \brief The lights' ring radius, mm.
inline constexpr std::int64_t k_ring_radius_mm = 5000;
/// \brief The number of target points on the lights' ring (one every 60 degrees).
inline constexpr std::uint8_t k_ring_points = 6;
/// \brief Horizontal distance to its ring point at which a light advances to the next, mm.
inline constexpr std::int64_t k_ring_reach_mm = 1000;
/// \brief The shortest group countdown between two dashes, ticks.
inline constexpr std::int32_t k_dash_min_ticks = 100;
/// \brief The longest group countdown between two dashes, ticks.
inline constexpr std::int32_t k_dash_max_ticks = 300;
/// \brief The number of dash directions: forward, forward-left, forward-right, then the same
///   three upward.
inline constexpr std::uint8_t k_dash_directions = 6;
/// \brief The ring script's generator seed.
inline constexpr std::uint32_t k_ring_seed = 2611;

/// \brief The heavy bot's loadout: heavy, melee and the protector in the arm, nothing else.
inline constexpr Loadout k_bot_heavy_loadout{
    suit::SuitType::k_heavy,
    {weapon::WeaponType::k_sword, weapon::WeaponType::k_none, weapon::WeaponType::k_none,
     weapon::WeaponType::k_none, weapon::WeaponType::k_none, weapon::WeaponType::k_protector}};

/// \brief A melee-only loadout for `suit`.
[[nodiscard]] constexpr Loadout meleeOnlyLoadout(suit::SuitType suit) {
    return Loadout{
        suit,
        {weapon::WeaponType::k_sword, weapon::WeaponType::k_none, weapon::WeaponType::k_none,
         weapon::WeaponType::k_none, weapon::WeaponType::k_none, weapon::WeaponType::k_none}};
}

/// \brief The roster: the boss (100, k_boss_name, bossLoadout(), "boss", k_never), then the heavy
///   (102, "target-heavy-1", k_bot_heavy_loadout, "bot_heavy"), the mediums (103, 104,
///   "target-medium-1"/"target-medium-2", medium melee only, "bot_medium_a"/"bot_medium_b"), the
///   lights (105..107, "target-light-1".."target-light-3", light melee only, "bot_ring"); every bot
///   k_after_delay. Every loadout passes validateLoadout.
inline constexpr std::array<ScriptedAgent, 7> k_scripted_agents = {{
    {k_boss_agent_id, k_boss_name, bossLoadout(), k_boss_zone_name, RespawnPolicy::k_never},
    {k_bot_heavy_id, "target-heavy-1", k_bot_heavy_loadout, k_bot_heavy_zone_name,
     RespawnPolicy::k_after_delay},
    {k_bot_medium_id, "target-medium-1", meleeOnlyLoadout(suit::SuitType::k_medium),
     k_bot_medium_a_zone_name, RespawnPolicy::k_after_delay},
    {k_bot_medium_id + 1, "target-medium-2", meleeOnlyLoadout(suit::SuitType::k_medium),
     k_bot_medium_b_zone_name, RespawnPolicy::k_after_delay},
    {k_bot_light_id, "target-light-1", meleeOnlyLoadout(suit::SuitType::k_light),
     k_bot_ring_zone_name, RespawnPolicy::k_after_delay},
    {k_bot_light_id + 1, "target-light-2", meleeOnlyLoadout(suit::SuitType::k_light),
     k_bot_ring_zone_name, RespawnPolicy::k_after_delay},
    {k_bot_light_id + 2, "target-light-3", meleeOnlyLoadout(suit::SuitType::k_light),
     k_bot_ring_zone_name, RespawnPolicy::k_after_delay},
}};

/// \brief Ring point `k` (mod k_ring_points): `ring_centre` moved k_ring_radius_mm horizontally at
///   the angle k * 60 degrees from +x (counter-clockwise), rounded to whole mm, z unchanged. Pure.
[[nodiscard]] Vec3Point<ExactLength> ringPoint(Vec3Point<ExactLength> ring_centre, std::uint8_t k);

/// \brief The heavy's stage: resting on the ground, climbing, hovering, falling.
enum class HoverStage : std::uint8_t { k_rest, k_launch, k_hover, k_fall };

/// \brief The heavy's script memory. A fresh value is the script of a freshly spawned heavy.
struct HoverScript {
    HoverStage stage = HoverStage::k_rest;
    std::int32_t stage_ticks = 0;
    bool protector_pending = false;
};

/// \brief One tick of the hovering heavy (stages rest, launch, hover, fall), aimed along its walk
///   or at `protector_target` when placing.
/// \detail controls.tick = `now`. Rest: while not grounded no keys; grounded and farther than
///   k_bot_home_radius_mm (horizontal) from `anchor`, a walk home (view_yaw toward `anchor`,
///   move_forward); else, with `script->protector_pending`, one tick of throw_held with view_yaw
///   toward and aim_target = `protector_target`, and the flag cleared; else, at full energy
///   (vitals.energy >= describe(suit).energy), the stage turns to launch and this tick is the
///   launch's first; else no keys. Launch: jump_pressed on its first tick, jet_held with thrust_z
///   +1 for k_hover_climb_ticks ticks, then hover. Hover: while energy > k_bot_empty_fraction *
///   max, no keys on ticks with vz > 0 (the climb coasts out) and jet_held with thrust_z 0 on the
///   others (the jet cancels gravity, so the heavy holds the height where its climb peaked, from
///   rest on flat ground about 4.7 m and always below 6 m above its feet at launch); at or below it
///   the stage turns to fall and the tick has no keys. Fall: no keys; the first grounded tick turns
///   to rest (and acts as rest). Outside a walk or a placement view_yaw keeps the bot's current
///   look. Never fire_pressed, fire_held or melee_pressed. Deterministic. Pure but for *script.
/// \pre `script` non-null; `bot` is a living heavy.
[[nodiscard]] PlayerInputState hoverInput(PlayerState const& bot, Vec3Point<ExactLength> anchor,
                                          Vec3Point<ExactLength> protector_target, TickPoint now,
                                          HoverScript* script);

/// \brief The mediums' stage: the active one walks home, climbs, falls.
enum class PairStage : std::uint8_t { k_home, k_launch, k_fall };

/// \brief The mediums' shared memory: which is active (0 = a, 1 = b), its stage. A fresh value
///   starts with `a` active at home.
struct PairScript {
    std::uint8_t active = 0;
    PairStage stage = PairStage::k_home;
    std::int32_t stage_ticks = 0;
};

/// \brief One tick of both mediums: the active one homes, launches, falls and on landing hands
///   over; the inactive one homes when displaced, else holds no keys.
/// \detail controls.tick = `now` on both. When the active bot is null and the other is not, the
///   other becomes active at home. Active bot: home: grounded and farther than
///   k_bot_home_radius_mm (horizontal) from its anchor walks home (view_yaw toward,
///   move_forward); grounded within it turns to launch and this tick is the launch's first; not
///   grounded, no keys. Launch: jump_pressed and jet_held thrust_z +1 on its first tick, then
///   jet_held thrust_z +1 while energy > k_pair_climb_reserve_fraction * describe(suit).energy; at
///   or below it the stage turns to fall and this tick acts as fall. Fall: jet_held thrust_z +1 on
///   ticks where its feet are less than k_brake_height_mm above its anchor's z and vz <=
///   -k_brake_speed_mm_s, else no keys; when grounded, the other bot becomes active at home.
///   Inactive bot: grounded and farther than k_bot_home_radius_mm from its anchor walks home,
///   else no keys. A null bot's input is default but for its tick. Never fires, throws or
///   melees. Deterministic.
/// \pre `script` non-null; a non-null bot is a living medium.
[[nodiscard]] std::array<PlayerInputState, 2> pairInputs(PlayerState const* a, PlayerState const* b,
                                                         Vec3Point<ExactLength> anchor_a,
                                                         Vec3Point<ExactLength> anchor_b,
                                                         TickPoint now, PairScript* script);

/// \brief The lights' shared memory: each light's target ring point, the dash countdown, the last
///   dasher and direction (-1 for none), the generator state.
struct RingScript {
    std::array<std::uint8_t, 3> targets{};
    std::int32_t next_dash_ticks = 0;
    std::int8_t last_dasher = -1;
    std::int8_t last_direction = -1;
    std::uint32_t seed = 0;
};

/// \brief The generator's next value: seed' = (1103515245 * seed + 12345) mod 2^31 stored in
///   `*seed`, returned as seed' >> 16. Pure but for *seed.
/// \pre `seed` non-null.
[[nodiscard]] std::uint32_t nextRingDraw(std::uint32_t* seed);

/// \brief A fresh ring script: targets {0, 2, 4}, generator seeded with k_ring_seed, first
///   countdown k_dash_min_ticks + draw % (k_dash_max_ticks - k_dash_min_ticks + 1), no last
///   dasher or direction. Pure.
[[nodiscard]] RingScript makeRingScript();

/// \brief One tick of the three lights: each runs to its ring point, and now and then one dashes.
/// \detail controls.tick = `now` on all three. Each live light: when within k_ring_reach_mm
///   (horizontal) of ringPoint(ring_centre, target) its target advances by one (mod
///   k_ring_points); it then runs toward its target's point (view_yaw toward, move_forward). The
///   countdown decrements; on reaching 0 the dasher is drawn (draw % n) among the live lights
///   other than the last dasher in index order (none: nobody dashes this time), then the
///   direction among the six other than the last in index order (draw % n): 0 forward, 1
///   forward-left, 2 forward-right, 3..5 the same with jet_held and thrust_z +1. The dasher's tick
///   adds dash_pressed and, per direction, move_left or move_right; last dasher and direction
///   become these. Then the countdown redraws as k_dash_min_ticks + draw % (k_dash_max_ticks -
///   k_dash_min_ticks + 1). Null lights are dead: their input is default but for its tick and
///   their target is kept; they never dash. Never fires, throws or melees. Deterministic: the
///   same inputs and script give the same outputs and script.
/// \pre `script` non-null.
[[nodiscard]] std::array<PlayerInputState, 3> ringInputs(std::array<PlayerState const*, 3> lights,
                                                         Vec3Point<ExactLength> ring_centre,
                                                         TickPoint now, RingScript* script);

}  // namespace unbound::tutorial
