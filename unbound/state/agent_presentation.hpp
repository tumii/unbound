/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstdint>
#include <map>
#include <optional>
#include <vector>

#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/game/loadout.hpp"

// What only presentation reads of an agent or a flag, as pure data: never part of the sim state,
// though a network snapshot carries it in its `k_presentation` section (sync/serialization.hpp).
// A step reports it as samples (WorldStepEvents::presentation); whoever steps and shows the world
// folds them (kinematics/presentation_fold.hpp) and publishes the result.
namespace unbound {

/// \brief Which switch path of a slot a `SlotPath` is on: none, the draw (stow to hands) or the
///   stow (hands to stow).
enum class SlotPathKind : std::uint8_t { k_none, k_draw, k_stow };

/// \brief Where one slot's gun was on a switch path at the agent's latest switch stamp
///   (`AgentSlots::switched_at`), and which way it runs from there.
/// \detail `kind == k_none`: the gun rested at that stamp, or a hand-carry rule poses it; the
///   other fields are then unread. Else it was `at` into its `kind` path (path time, 0 the
///   path's start) and runs toward the path's end (`reversed` false) or back toward its start
///   (`reversed` true), one nanosecond of path per nanosecond. Read through `slotPathAt`
///   (kinematics/slot_path.hpp).
struct SlotPath {
    SlotPathKind kind = SlotPathKind::k_none;
    bool reversed = false;
    NanosecondI64 at{};
    constexpr bool operator==(SlotPath const&) const = default;
};

/// \brief Per-agent values only presentation reads; never in the sim state; a snapshot's
///   `k_presentation` section carries it, `slot_paths` included (fields listed in
///   sync/serialization.hpp).
/// \detail `ski_axis`: the ski heading while skiing with a directional command, zero otherwise
///   (quantized like `AgentBody::ski_normal`). `ski_preparing`: the body is about to land on
///   skis. `ski_lock_assisting`: the lock assist's automatic jets added speed.
///   `structure_supported`: the body stands on a walkable structure top.
///   `last_dash_at`/`last_shield_block`: the tick of the latest dash / shield block (empty until
///   the first one). `last_buckler_block`: the tick of the latest buckler block (a
///   `BucklerBlockEvent` on this agent); empty until the first, and cleared while the agent is
///   spawn-held. `last_buckler_break`: the tick of the latest block that broke the buckler (a
///   `BucklerBlockEvent` on this agent with `dropped`); empty until the first, and cleared while
///   the agent is spawn-held. `last_damage_yaw`: the world yaw (common/angle.hpp quantum) from
///   the agent toward the source of the latest damage whose source had a horizontal offset.
///   `previous_slot`: the slot equipped before the latest slot change (the swap animation's
///   outgoing slot). `hand_slot`: the slot the hands held just before the latest slot change (empty
///   until the first change); read through `heldHandSlot` (kinematics/hand_slot.hpp), which ignores
///   a record that is not an in-hand slot of the loadout as it is now. `spin_rising`: the current
///   weapon's spin is growing or held at full (barrels turn forward), false while it winds down.
///   `slot_paths[s]`: slot `s`'s interrupted switch path (`SlotPath`); all `k_none` until a switch
///   interrupts another. `step_dip`: how far below its simulated height the body reads at
///   `step_dip_at` after its latest step-up, mm, in [0, k_step_dip_cap_mm]
///   (kinematics/step_dip.hpp); 0 and `step_dip_at` empty until the first step-up, and both
///   cleared while the agent is spawn-held.
struct AgentPresentation {
    Vec3<double> ski_axis{};
    bool ski_preparing = false;
    bool ski_lock_assisting = false;
    bool structure_supported = false;
    std::optional<TickPoint> last_dash_at;
    std::optional<TickPoint> last_shield_block;
    std::uint16_t last_damage_yaw = 0;
    std::uint8_t previous_slot = 0;
    std::optional<std::uint8_t> hand_slot;
    bool spin_rising = false;
    std::optional<TickPoint> last_buckler_block;
    std::optional<TickPoint> last_buckler_break;
    std::array<SlotPath, k_inventory_slot_count> slot_paths{};
    MilliMeterF64 step_dip{};
    std::optional<TickPoint> step_dip_at;
};

/// \brief What one step reports for one agent's presentation (`WorldStepEvents::presentation`).
/// \detail `ski_axis`, `ski_preparing`, `ski_lock_assisting` and `structure_supported` are this
///   step's values. `dashed` is true on the step a dash impulse was applied, `shield_blocked` on
///   the step the agent's shield absorbed > 0 hitpoints, and `damage_yaw` holds the direction
///   toward the source of this step's last damage that had a horizontal offset of at least 1 mm
///   (empty otherwise). `buckler_blocked` is true on the step the agent's raised buckler absorbed
///   > 0 hitpoints (any `BucklerBlockEvent` with this `target_agent`).
///   `buckler_broke` is true on the step a `BucklerBlockEvent` with this `target_agent` and
///   `dropped` set lands (so `buckler_blocked` is true too). `step_rise`: the total upward lift
///   this step's step contacts gave the body (physics/body_contacts.hpp
///   BodyContacts::step_lift), >= 0; 0 on a step without one.
struct PresentationSample {
    std::uint64_t agent_id = 0;
    Vec3<double> ski_axis{};
    bool ski_preparing = false;
    bool ski_lock_assisting = false;
    bool structure_supported = false;
    bool dashed = false;
    bool shield_blocked = false;
    std::optional<std::uint16_t> damage_yaw;
    bool buckler_blocked = false;
    bool buckler_broke = false;
    MilliMeterF64 step_rise{};
};

/// \brief Per-flag values only presentation reads (the utility arm's pull-in of a grabbed flag).
/// \detail `grabbed_at`: the tick of the flag's latest grab, empty until the first. `grabbed_from`:
///   where the flag stood or lay when it was grabbed; meaningful only while `grabbed_at` is set.
struct FlagPresentation {
    std::optional<TickPoint> grabbed_at;
    Vec3Point<ExactLength> grabbed_from{};
};

/// \brief What one step reports for a flag's presentation (`WorldStepEvents::flag_presentation`):
///   the flag at index `flag_index` of `WorldState::flags` was grabbed this step from
///   `grabbed_from` (its position before the grab).
struct FlagPresentationSample {
    std::uint32_t flag_index = 0;
    Vec3Point<ExactLength> grabbed_from{};
};

/// \brief The folded presentation of a whole world: per agent by `AgentSpawn::agent_id`, per flag
///   in `WorldState::flags` order.
struct WorldPresentation {
    std::map<std::uint64_t, AgentPresentation> agents;
    std::vector<FlagPresentation> flags;
};

}  // namespace unbound
