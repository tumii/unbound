#pragma once

#include <cstdint>
#include <span>

#include "src/unbound/core/types.hpp"
#include "unbound/state/debug.hpp"

namespace unbound {

/// \brief The debug info of `agent_id` among `samples` (the first match), or a
///   default-constructed `PlayerDebugInfo` when no sample names it.
[[nodiscard]] inline PlayerDebugInfo agentDebugOf(std::span<AgentDebugSample const> samples,
                                                  std::uint64_t agent_id) {
    for (AgentDebugSample const& sample : samples) {
        if (sample.agent_id == agent_id) return sample.info;
    }
    return PlayerDebugInfo{};
}

}  // namespace unbound
