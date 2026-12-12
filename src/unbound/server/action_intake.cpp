/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/server/action_intake.hpp"

#include <algorithm>

namespace unbound {

bool takeIfFresh(std::span<AgentAction const> run, std::uint64_t& taken_seq) {
    if (run.empty()) return false;
    auto const [lowest, highest] = std::ranges::minmax_element(run, {}, &AgentAction::seq);
    if (lowest->seq <= taken_seq) return false;
    taken_seq = highest->seq;
    return true;
}

}  // namespace unbound
