/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <memory>
#include <optional>
#include <vector>

#include "src/unbound/world/map_data.hpp"
#include "unbound/state/world.hpp"

namespace unbound {

/// \brief How often a delayed server keeps an overview frame, in ticks.
inline constexpr std::int64_t k_overview_log_period_ticks = 10;

/// \brief Answers a server's out-of-band overview queries, live or as the match was a while ago.
/// \detail Ages are counted in tick() calls, never in wall time or world ticks, so a map change
///   (which restarts the world) does not disturb them. Anyone can ask for an overview without
///   joining, which is why a delayed answer takes nothing from the live world but `map`, and only
///   while no kept frame is old enough.
class OverviewLog {
   public:
    /// \brief An empty log for a delay of `delay_s` seconds; with 0 it never records.
    /// \detail The delay in ticks is `delay_s` seconds of k_physics_tick_ns ticks.
    /// \pre delay_s >= 0.
    explicit OverviewLog(int delay_s);

    /// \brief Notes one host tick; every k_overview_log_period_ticks-th call, the first included,
    ///   keeps buildOverviewFrame(world, map, nullopt) and the map's terrain. Frames that no later
    ///   query can need are dropped. Nothing with a delay of 0.
    /// \detail A frame is kept encoded (encodeOverview). Of the kept frames at least the delay old
    ///   only the newest stays, so the log holds about the delay's worth of frames and no more.
    /// \pre `map` is the map `world` is played on, and `map_generation` changes whenever `map`
    ///   does.
    void tick(WorldState const& world, GameMap const& map, std::uint32_t map_generation);

    /// \brief The k_overview datagram to answer with.
    /// \detail Not `delayed`: the frame of `world` now, buildOverviewFrame(world, map, nullopt).
    ///   `delayed`: the newest kept frame that is at least the delay old (counted in tick() calls:
    ///   a frame kept by the c-th call is due from the (c + delay ticks)-th on); when none is, a
    ///   frame with `map`'s size, tick 0 and no agents, shots, blasts, flags or beams. With a
    ///   delay of 0 nothing is ever kept, so `delayed` then gives that empty frame.
    [[nodiscard]] std::vector<std::byte> overview(bool delayed, WorldState const& world,
                                                  GameMap const& map) const;

    /// \brief The k_overview_terrain datagram to answer with: the terrain of the frame overview()
    ///   answers with; `map`'s when that is the live or the empty one. Built once per map
    ///   generation.
    /// \detail The terrain is encodeOverviewTerrain of buildOverviewTerrain at
    ///   k_overview_terrain_cells squared. A kept frame keeps its own map's terrain, so after a map
    ///   change a delayed answer gives the old map's until a new map's frame is due.
    /// \pre As buildOverviewTerrain for `map`; `map_generation` changes whenever `map` does.
    [[nodiscard]] std::vector<std::byte> terrain(bool delayed, GameMap const& map,
                                                 std::uint32_t map_generation);

   private:
    /// \brief One kept moment of the match.
    struct Kept {
        std::int64_t call = 0;         ///< which tick() call kept it, counted from 1
        std::vector<std::byte> frame;  ///< the k_overview datagram
        /// The k_overview_terrain datagram of the map the frame was played on; never null.
        std::shared_ptr<std::vector<std::byte> const> terrain;
    };

    /// \brief The frame a delayed answer gives now, or null when none is old enough.
    [[nodiscard]] Kept const* due() const;

    /// \brief The encoded terrain of `map`, built when `map_generation` differs from the one built
    ///   last.
    [[nodiscard]] std::shared_ptr<std::vector<std::byte> const> mapTerrain(
        GameMap const& map, std::uint32_t map_generation);

    std::int64_t m_delay_ticks = 0;
    std::int64_t m_calls = 0;   ///< tick() calls so far; stays 0 with a delay of 0
    std::deque<Kept> m_frames;  ///< oldest first; only the front may be due
    std::optional<std::uint32_t> m_terrain_generation;
    std::shared_ptr<std::vector<std::byte> const> m_terrain;
};

}  // namespace unbound
