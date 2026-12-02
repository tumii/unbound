/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/session/step_timing_scopes.hpp"

#include <cstddef>
#include <cstdint>

#include "unbound/profile/thread_profile.hpp"

namespace unbound::app {

void recordStepTiming(WorldStepTiming const& timing) {
    profile::ThreadProfile* const recorder = profile::current();
    if (recorder == nullptr) {
        return;
    }
    std::array<std::int64_t, 9> const phases_ns = {
        timing.solids_ns,      timing.agents_ns,        timing.projectiles_ns,
        timing.collisions_ns,  timing.tethers_mines_ns, timing.explosions_ns,
        timing.deployables_ns, timing.flags_ns,         timing.finish_ns};
    std::int64_t start_ns = timing.started_ns;
    for (std::size_t phase = 0; phase < phases_ns.size(); ++phase) {
        recorder->addScope(k_step_phase_scope_names[phase], start_ns, phases_ns[phase]);
        start_ns += phases_ns[phase];
    }
}

}  // namespace unbound::app
