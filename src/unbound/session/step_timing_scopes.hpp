/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <string_view>

#include "src/unbound/physics/world_state.hpp"

namespace unbound::app {

/// \brief The scope names recordStepTiming uses, in phase order.
inline constexpr std::array<std::string_view, 9> k_step_phase_scope_names = {
    "sim.solids",     "sim.agents",      "sim.projectiles", "sim.collisions", "sim.tethers_mines",
    "sim.explosions", "sim.deployables", "sim.flags",       "sim.finish"};

/// \brief Adds `timing`'s nine phases to the calling thread's current profile as completed scopes
///   (ThreadProfile::addScope), named k_step_phase_scope_names, in phase order, laid back to back:
///   phase k starts at timing.started_ns + the sum of the phases before it. No-op when no profile
///   is installed (and, per addScope, without an open frame).
/// \detail Each scope's depth is the number of scopes open on that profile at the call (addScope).
void recordStepTiming(WorldStepTiming const& timing);

}  // namespace unbound::app
