/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>

#include "unbound/common/units.hpp"
#include "unbound/kinematics/hand_slot.hpp"
#include "unbound/kinematics/slot_path.hpp"
#include "unbound/kinematics/step_dip.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/world.hpp"

// The pure fold of a step's presentation samples into the per-agent and per-flag presentation that
// render, the session and replay share.
namespace unbound {

/// \brief The presentation of an agent after one step.
/// \detail Starts from `prev`. With `sample`: copies `ski_axis`, `ski_preparing`,
///   `ski_lock_assisting` and `structure_supported`; sets `last_dash_at = now` when `dashed`,
///   `last_shield_block = now` when `shield_blocked`, `last_buckler_block = now` when
///   `buckler_blocked`, `last_buckler_break = now` when `buckler_broke`, `last_damage_yaw =
///   *damage_yaw` when present. Without a sample all of those keep `prev`'s values. Then, from the
///   two states: `previous_slot = before.live.slots.current` when `after.live.slots.current`
///   differs from it, else `prev`'s; `hand_slot = handSlotOf(before.spawn.suit_type,
///   before.spawn.loadout.weapons, before.live.slots.current, prev.hand_slot)`
///   (kinematics/hand_slot.hpp) when the current slot changed, else `prev`'s; `spin_rising`: when
///   the current slot changed, `after.live.slots.spin_ns > 0` (a switch restarts the spin from 0);
///   otherwise `after.live.slots.spin_ns > before.live.slots.spin_ns` when the two differ, else
///   `prev`'s; `last_shield_block` is cleared when `after.live.vitals.last_damage` is empty (every
///   shield block stamps `last_damage`, so a life that never took damage blocked nothing: a body
///   respawned in place does not inherit the previous life's shield flash); `last_dash_at` is
///   cleared when `after.live.vitals.spawn_hold_remaining_ns > 0` (a materialising body ignores the
///   dash, so a respawn within a dash flash's window does not show the previous life's flash; a
///   body moved without a spawn hold keeps it); `last_buckler_block` and `last_buckler_break` are
///   cleared when `after.live.vitals.spawn_hold_remaining_ns > 0` (a respawned body does not show
///   the previous life's block or break). With `sample` and `sample->step_rise > 0`, and
///   `prev.step_dip_at` empty or `now > *prev.step_dip_at`: `step_dip = min(stepDipAt(prev, now) +
///   sample->step_rise, k_step_dip_cap_mm)` and `step_dip_at = now` (kinematics/step_dip.hpp); a
///   sample whose `now` is at or before `prev.step_dip_at` keeps both fields, so a re-folded tick
///   does not deepen the dip. Then `step_dip` and `step_dip_at` are cleared (0 and empty) when
///   `after.live.vitals.spawn_hold_remaining_ns > 0`, whether or not a rise came with the sample.
///   Last, `slot_paths = foldSlotPaths(prev, before, after, next)` (kinematics/slot_path.hpp),
///   `next` being the result so far: at every new switch stamp each slot's interrupted path is
///   recorded, and a state whose `switched_at` is empty has none. Pure.
/// \pre `before` and `after` are the same agent (equal `spawn.agent_id`); `sample`, when given,
///   too (`sample->agent_id`).
[[nodiscard]] inline AgentPresentation foldPresentation(AgentPresentation const& prev,
                                                        PlayerState const& before,
                                                        PlayerState const& after,
                                                        PresentationSample const* sample,
                                                        TickPoint now) {
    AgentPresentation next = prev;
    if (sample != nullptr) {
        next.ski_axis = sample->ski_axis;
        next.ski_preparing = sample->ski_preparing;
        next.ski_lock_assisting = sample->ski_lock_assisting;
        next.structure_supported = sample->structure_supported;
        if (sample->dashed) next.last_dash_at = now;
        if (sample->shield_blocked) next.last_shield_block = now;
        if (sample->buckler_blocked) next.last_buckler_block = now;
        if (sample->buckler_broke) next.last_buckler_break = now;
        if (sample->damage_yaw.has_value()) next.last_damage_yaw = *sample->damage_yaw;
        if (sample->step_rise > 0.0 * mm &&
            (!prev.step_dip_at.has_value() || now > *prev.step_dip_at)) {
            next.step_dip =
                std::min(stepDipAt(prev, now) + sample->step_rise, k_step_dip_cap_mm * mm);
            next.step_dip_at = now;
        }
    }
    if (!after.live.vitals.last_damage.has_value()) next.last_shield_block.reset();
    if (after.live.vitals.spawn_hold_remaining_ns > 0 * ns) {
        next.last_dash_at.reset();
        next.last_buckler_block.reset();
        next.last_buckler_break.reset();
        next.step_dip = 0.0 * mm;
        next.step_dip_at.reset();
    }
    bool const slot_changed = after.live.slots.current != before.live.slots.current;
    if (slot_changed) {
        next.previous_slot = before.live.slots.current;
        next.hand_slot = handSlotOf(before.spawn.suit_type, before.spawn.loadout.weapons,
                                    before.live.slots.current, prev.hand_slot);
        next.spin_rising = after.live.slots.spin_ns > 0 * ns;
    } else if (after.live.slots.spin_ns != before.live.slots.spin_ns) {
        next.spin_rising = after.live.slots.spin_ns > before.live.slots.spin_ns;
    }
    next.slot_paths = foldSlotPaths(prev, before, after, next);
    return next;
}

/// \brief The presentation of a flag after one step: with `sample` (a grab this step),
///   `grabbed_at = now` and `grabbed_from = sample->grabbed_from`; without one, `prev` unchanged.
///   Pure.
[[nodiscard]] inline FlagPresentation foldFlagPresentation(FlagPresentation const& prev,
                                                           FlagPresentationSample const* sample,
                                                           TickPoint now) {
    if (sample == nullptr) return prev;
    return FlagPresentation{now, sample->grabbed_from};
}

/// \brief The presentation of `agent_id` in `presentation`, or a default-constructed
///   `AgentPresentation` when it has no entry. Pure.
[[nodiscard]] inline AgentPresentation presentationOf(WorldPresentation const& presentation,
                                                      std::uint64_t agent_id) {
    auto const it = presentation.agents.find(agent_id);
    return it != presentation.agents.end() ? it->second : AgentPresentation{};
}

/// \brief The presentation of flag `index` in `presentation`, or a default-constructed
///   `FlagPresentation` when the index is past its flags. Pure.
[[nodiscard]] inline FlagPresentation flagPresentationOf(WorldPresentation const& presentation,
                                                         std::size_t index) {
    return index < presentation.flags.size() ? presentation.flags[index] : FlagPresentation{};
}

/// \brief The presentation of the world `after`, folded from `prev` over the change from `before`
///   to `after` with the samples of `events` (the step that produced `after`, or any events with no
///   samples when `after` was not stepped from `before`, e.g. a snapshot correction).
/// \detail One entry per agent of `after` (agents absent from `after` are dropped):
///   `foldPresentation` of `presentationOf(prev, id)`, the agent with the same `agent_id` in
///   `before` (the agent of `after` itself when `before` has none, so a new agent derives nothing
///   from the states), the first sample of `events.presentation` with that `agent_id` (none when
///   absent) and `now = after.tick`. One flag entry per flag of `after`, in order:
///   `foldFlagPresentation` of `flagPresentationOf(prev, i)` with the last sample of
///   `events.flag_presentation` whose `flag_index` is `i` (none when absent) at `after.tick`. Pure.
[[nodiscard]] inline WorldPresentation foldWorldPresentation(WorldPresentation const& prev,
                                                             WorldState const& before,
                                                             WorldState const& after,
                                                             WorldStepEvents const& events) {
    WorldPresentation next;
    for (PlayerState const& agent : after.agents) {
        std::uint64_t const id = agent.spawn.agent_id;
        PlayerState const* before_agent = &agent;
        for (PlayerState const& candidate : before.agents) {
            if (candidate.spawn.agent_id == id) {
                before_agent = &candidate;
                break;
            }
        }
        PresentationSample const* sample = nullptr;
        for (PresentationSample const& candidate : events.presentation) {
            if (candidate.agent_id == id) {
                sample = &candidate;
                break;
            }
        }
        next.agents[id] =
            foldPresentation(presentationOf(prev, id), *before_agent, agent, sample, after.tick);
    }
    next.flags.reserve(after.flags.size());
    for (std::size_t i = 0; i < after.flags.size(); ++i) {
        FlagPresentationSample const* sample = nullptr;
        for (FlagPresentationSample const& candidate : events.flag_presentation) {
            if (candidate.flag_index == i) sample = &candidate;
        }
        next.flags.push_back(foldFlagPresentation(flagPresentationOf(prev, i), sample, after.tick));
    }
    return next;
}

}  // namespace unbound
