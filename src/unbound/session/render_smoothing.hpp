/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <map>

#include "unbound/common/vec3.hpp"

/// \file
/// \brief Render-only displacements a session applies to the world it publishes: data only,
///   produced by CorrectionSmoother, OwnRoundOffsets,
///   RemoteCorrections and RemoteLookSmoother, applied by SessionViewBuilder::setWorld.
namespace unbound {

/// \brief A render-only displacement of one published body or round, in whole mm: what
///   SessionViewBuilder::setWorld adds to the published copy's `position` and `prev_position`.
/// \detail Two values because the shell draws a body at lerp(prev_position, position, frac):
///   `prev_position_mm` is the offset the previous drawn frame ended on (after any correction
///   folded in this tick), `position_mm` the offset after this tick's decay. A default
///   RenderOffset displaces nothing.
struct RenderOffset {
    Vec3i position_mm{};
    Vec3i prev_position_mm{};
};

/// \brief A view direction in AgentLook's quanta (yaw: 65536 per turn; pitch: clamped to
///   ±16384, + up), as SessionViewBuilder::setWorld writes it into a published agent's
///   `live.look`.
struct LookQuanta {
    std::uint16_t yaw = 0;
    std::int16_t pitch = 0;
};

/// \brief Every render-only displacement SessionViewBuilder::setWorld applies to the world it
///   publishes. A default RenderSmoothing publishes the world's positions unchanged.
struct RenderSmoothing {
    /// The local agent's body and what it carries (see SessionViewBuilder::setWorld).
    RenderOffset ego;
    /// Rounds by ProjectileSpawn::id (the local agent's own rounds, OwnRoundOffsets).
    std::map<std::uint64_t, RenderOffset> rounds;
    /// Other agents' bodies and what they carry, by AgentSpawn::agent_id (RemoteCorrections).
    std::map<std::uint64_t, RenderOffset> agents;
    /// Other agents' drawn view, by AgentSpawn::agent_id (RemoteLookSmoother).
    std::map<std::uint64_t, LookQuanta> looks;
};

}  // namespace unbound
