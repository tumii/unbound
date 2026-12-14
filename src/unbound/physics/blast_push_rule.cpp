/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/physics/blast_push_rule.hpp"

#include <atomic>

namespace unbound {

namespace {

/// \brief The process-wide rule storage, k_feet until set.
std::atomic<BlastPushRule>& ruleStorage() {
    static std::atomic<BlastPushRule> rule{BlastPushRule::k_feet};
    return rule;
}

}  // namespace

void setBlastPushRule(BlastPushRule rule) { ruleStorage().store(rule, std::memory_order_relaxed); }

BlastPushRule blastPushRule() { return ruleStorage().load(std::memory_order_relaxed); }

}  // namespace unbound
