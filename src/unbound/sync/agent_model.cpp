/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/sync/agent_model.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>

namespace unbound {

namespace {

/// \brief Whether entry i of k_agent_contexts holds the enumerator of value i.
constexpr bool familiesInOrder() {
    for (std::size_t i = 0; i < k_agent_context_count; ++i)
        if (static_cast<std::size_t>(k_agent_contexts[i].context) != i) return false;
    return true;
}
static_assert(familiesInOrder());

constexpr AgentModel k_shipped = {.p0 = {{
#include "src/unbound/sync/agent_model_data.inc"
                                  }}};

/// \brief Whether `model` keeps AgentModel's invariant.
constexpr bool withinBounds(AgentModel const& model) {
    std::uint16_t const same = model.p0[agentNode(AgentContext::k_same)];
    return same >= k_agent_same_p0_min && same <= k_agent_same_p0_max &&
           std::ranges::all_of(model.p0, [](std::uint16_t p0) {
               return p0 >= k_agent_p0_min && p0 <= k_agent_p0_max;
           });
}
static_assert(withinBounds(k_shipped), "agent_model_data.inc has a missing or a bad value");

}  // namespace

AgentModel const& shippedAgentModel() { return k_shipped; }

}  // namespace unbound
