/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "src/unbound/world/map_data.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/projectile_type.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/ended_round.hpp"
#include "unbound/state/explosion.hpp"
#include "unbound/state/flag.hpp"
#include "unbound/state/knowledge.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/state/world.hpp"

// The renderer-free, wire-friendly top-down read of a world: what a HUD
// minimap, a future spawn map or a browser watch view draws. No SDL, no
// ImGui, no drawing -- a read of the world, the same standing as
// weapon_pose.hpp/loadout.hpp. Positions are compact int32 millimetres (the
// render/wire boundary rounding), never mp-units types past this header.

namespace unbound {

inline constexpr std::size_t k_overview_agent_cap = 64;
inline constexpr std::size_t k_overview_shot_cap = 128;
inline constexpr std::size_t k_overview_blast_cap = 32;
inline constexpr std::size_t k_overview_flag_cap = 8;
inline constexpr std::size_t k_overview_beam_cap = 64;
/// \brief Horizontal speed below which an agent's overview heading is reported as (0, 0).
inline constexpr double k_overview_heading_min_speed_mm_s = 100.0;

/// \brief One agent with a body, as the overview shows it.
struct OverviewAgent {
    std::uint64_t agent_id = 0;
    std::int32_t x_mm = 0;
    std::int32_t y_mm = 0;
    /// Unit horizontal velocity direction * 1000, or (0, 0) when the horizontal speed is below
    /// `k_overview_heading_min_speed_mm_s`.
    std::int16_t heading_milli_x = 0;
    std::int16_t heading_milli_y = 0;
    std::uint8_t team_id = 0;
    suit::SuitType suit = suit::SuitType::k_light;
    /// True for exactly the agent whose id equals the source's `viewer_agent_id` (at most one).
    bool is_viewer = false;
    /// True when the source's knowledge holds only sparse information on this agent (1 to 3
    /// quarters): drawn as a hollow team-coloured ring (no suit shape).
    bool sparse = false;
    friend bool operator==(OverviewAgent const&, OverviewAgent const&) = default;
};

/// \brief One in-flight projectile.
struct OverviewShot {
    std::int32_t x_mm = 0;
    std::int32_t y_mm = 0;
    /// The projectile's body (`weapon::projectile` of its weapon), the one byte the minimap and
    /// the browser watch view colour a dot by.
    weapon::ProjectileType kind = weapon::ProjectileType::k_ball;
    /// The round's `spawn.owner` and `spawn.owner_team`, so a drawer can resolve its side colour
    /// (paletteProjectile). Not carried by the overview codec.
    std::uint64_t owner = 0;
    std::uint8_t owner_team = 0;
    friend bool operator==(OverviewShot const&, OverviewShot const&) = default;
};

/// \brief One explosion still in the world, with its age at the source's `now`.
struct OverviewBlast {
    std::int32_t x_mm = 0;
    std::int32_t y_mm = 0;
    std::int32_t radius_mm = 0;
    std::int64_t age_ns = 0;
    // ISSUE 26-12-08-07 the OverviewBlast::kind doc says shot dots use colorForProjectileKind
    /// The body of the blast's source weapon (`weapon::projectile(Explosion::source_weapon)`), so
    /// the ring draws in that projectile's colour -- the same colorForProjectileKind lookup a
    /// shot's dot uses.
    weapon::ProjectileType kind = weapon::ProjectileType::k_ball;
    friend bool operator==(OverviewBlast const&, OverviewBlast const&) = default;
};

/// \brief One beam-kind round (isBeamProjectile; today the rail slug), live or ended: from its
///   fire origin (`start`) to where it is or ended (`end`), whole world millimetres, and its age
///   at the source's `now` since its spawn tick (negative when spawned after `now`; kept as is).
///   Drawers fade it by the round's beam window (render::beamTrailAlpha).
///   \todo ISSUE 26-12-07-13 OverviewBeam's doc names render::beamTrailAlpha
struct OverviewBeam {
    std::uint64_t round_id = 0;
    std::int32_t start_x_mm = 0;
    std::int32_t start_y_mm = 0;
    std::int32_t end_x_mm = 0;
    std::int32_t end_y_mm = 0;
    std::int64_t age_ns = 0;
    weapon::ProjectileType kind = weapon::ProjectileType::k_rail_slug;
    std::uint64_t owner = 0;
    std::uint8_t owner_team = 0;
    friend bool operator==(OverviewBeam const&, OverviewBeam const&) = default;
};

/// \brief One flag: where it is now and where its stand is.
struct OverviewFlag {
    std::int32_t x_mm = 0;
    std::int32_t y_mm = 0;
    std::int32_t stand_x_mm = 0;
    std::int32_t stand_y_mm = 0;
    std::uint8_t team_id = 0;
    /// True iff the flag's phase is FlagPhase::k_home (position == stand).
    bool at_home = true;
    friend bool operator==(OverviewFlag const&, OverviewFlag const&) = default;
};

/// \brief The renderer-free top-down read of a world at one instant: what a minimap, a spawn map
///   or a browser watch view draws. Positions are plain world millimetres (map centre (0, 0));
///   every overview drawer maps them north-up (world +y draws UP the screen, render/
///   minimap_layout.hpp's overviewToScreen).
struct OverviewFrame {
    std::int64_t tick_ns = 0;
    std::int32_t map_width_mm = 0;
    std::int32_t map_depth_mm = 0;
    std::vector<OverviewAgent> agents;
    std::vector<OverviewShot> shots;
    std::vector<OverviewBlast> blasts;
    std::vector<OverviewFlag> flags;
    std::vector<OverviewBeam> beams;
    friend bool operator==(OverviewFrame const&, OverviewFrame const&) = default;
};

/// \brief What `buildOverviewFrame` reads: the split vectors the render loop holds (or the three
///   members of one WorldState), the instant blasts are aged against, and who is looking.
struct OverviewSource {
    std::span<PlayerState const> agents;
    std::span<ProjectileState const> projectiles;
    std::span<Explosion const> explosions;
    std::span<FlagState const> flags;
    TickPoint now = tickFromNanos(0);
    /// The agent whose row gets `is_viewer` (the ego, or a spectator's follow target); nullopt =
    /// nobody (the browser view).
    std::optional<std::uint64_t> viewer_agent_id;
    /// The viewing side's knowledge of its enemies, or null for none (every agent shown in full).
    /// Non-owning.
    TeamKnowledge const* knowledge = nullptr;
    /// Rounds that ended recently (SessionView::ended_rounds, oldest end first); their beam-kind
    /// entries become beams. Empty (the default) gives beams of live rounds only.
    std::span<EndedRound const> ended_rounds;
};

/// \brief Builds the overview of `source` for `map`. Pure.
/// \detail `tick_ns = toNanos(source.now)`; `map_width_mm`/`map_depth_mm` from `map.width_m` /
///   `depth_m` (llround of metres * 1000). One `OverviewAgent` per `source.agents` entry in order,
///   position = that state's `position` x/y in whole millimetres (int32 -- every map is far
///   smaller than 2^31 mm), heading from `velocity` x/y as documented on OverviewAgent, `team_id`
///   and `suit_type` copied, `is_viewer = (agent_id == *viewer_agent_id)`. One `OverviewShot` per
///   projectile in order (position, `kind = projectileBody`, `owner`/`owner_team` copied from
///   `spawn`). One `OverviewBlast` per explosion in order (position, `radius_mm` =
///   `explosionRadius` rounded, `age_ns = toNanos(now - spawn_timestamp)`, which may be negative
///   for an explosion stamped after `now` -- kept as is, the drawer treats it as age 0; `kind =
///   weapon::projectile(source_weapon)`). One `OverviewFlag` per `source.flags` entry in order:
///   `x_mm`/`y_mm` from `position` x/y rounded to whole mm, `stand_x_mm`/ `stand_y_mm` from `stand`
///   x/y likewise, `team_id` copied, `at_home = (phase == FlagPhase::k_home)`. Each vector is
///   truncated to its cap (`k_overview_*_cap`) keeping the FIRST entries. Dead or spectating
///   players have no PlayerState in any agents vector, so they never appear -- the caller does not
///   filter. With `knowledge` non-null, an agent with `infoFor(*knowledge, agent)` = `{0, *}` is
///   left out (it gets no row and does not count towards the cap), and one with quarters 1..3 gets
///   `sparse = true`. Agents with nullopt info, flags, shots and blasts are unaffected; `sparse` is
///   false with null knowledge. Beams: first one OverviewBeam per projectile with
///   isBeamProjectile(projectileBody(p)), in order: start = beamFireOrigin(prev_position, velocity,
///   spawn_timestamp, now), end = position, age_ns = toNanos(now - spawn_timestamp); then one per
///   `ended_rounds` entry with isBeamProjectile(weapon::projectile(weapon)) whose id was not
///   emitted from a projectile, in order: start = muzzle, end = end_position, age_ns = toNanos(now)
///   - toNanos(spawn_tick). Both: x/y rounded to whole mm, `round_id`, `kind` (the body), `owner`,
///   `owner_team` copied; truncated to k_overview_beam_cap keeping the first. Beam-kind projectiles
///   also get their OverviewShot as above. Knowledge does not filter beams. The WorldState overload
///   passes no ended rounds.
[[nodiscard]] OverviewFrame buildOverviewFrame(OverviewSource const& source, GameMap const& map);

/// \brief Convenience over a whole authoritative world: `agents`/`projectiles`/`explosions` from
///   `world`, `now = world.tick`, the given viewer, no knowledge, no ended rounds. Same result as
///   the span form.
[[nodiscard]] OverviewFrame buildOverviewFrame(WorldState const& world, GameMap const& map,
                                               std::optional<std::uint64_t> viewer_agent_id);

}  // namespace unbound
