/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>

namespace unbound {

/// \brief Which rule applyExplosionForce uses for an agent's blast falloff and push direction.
enum class BlastPushRule : std::uint8_t {
    k_feet,     ///< falloff and direction measured at the feet (live.body.position)
    k_tribes2,  ///< falloff at the capsule surface (agentBlastDistanceMm), push toward the
                ///< capsule centre (bucklerCentreMm)
};

/// \brief Sets the process-wide agent blast push rule. A development toggle: the rule is not part
///   of the world state, so every process of one match must set the same value.
///   It is the one input of `stepWorld` outside (prev, input, map): two processes with different
///   rules diverge on the same inputs.
/// \todo ISSUE 26-12-14-05 The blast push rule is process state, not a stepWorld input
/// \detail Thread-safe (atomic). Meant to be called once at startup, before any session runs;
///   a change while a session runs takes effect at the next blast. Default before any call:
///   k_feet.
void setBlastPushRule(BlastPushRule rule);

/// \brief The process-wide agent blast push rule last set by setBlastPushRule (k_feet before any
///   call). Thread-safe.
[[nodiscard]] BlastPushRule blastPushRule();

}  // namespace unbound
