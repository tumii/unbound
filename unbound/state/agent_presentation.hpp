#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <vector>

#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"

// What only presentation reads of an agent or a flag, as pure data: never part of the sim state or
// a network snapshot. A step reports it as samples (WorldStepEvents::presentation); whoever steps
// and shows the world folds them (kinematics/presentation_fold.hpp) and publishes the result.
namespace unbound {

/// \brief The post-cast look of a grapple cord that did not attach: `k_none` -- no such cord
///   (attached, never cast, or the cord's timer `AgentLive::grapple.remaining_ns` ran out).
///   `k_flying_off` -- a `k_miss` cast; the whole cord flies off along the cast direction and
///   fades out. `k_retracting` -- a `k_ground` cast; the hook end runs back to the hand.
enum class GrappleMissKind : std::uint8_t { k_none, k_flying_off, k_retracting };

/// \brief Number of `GrappleMissKind` values -- the decode range check rejects any raw byte
///   at/past this.
inline constexpr std::size_t k_grapple_miss_kind_count = 3;

/// \brief Per-agent values only presentation reads; never in the sim state or a network snapshot.
/// \detail `ski_axis`: the ski heading while skiing with a directional command, zero otherwise
///   (quantized like `AgentBody::ski_normal`). `ski_preparing`: the body is about to land on
///   skis. `ski_lock_assisting`: the lock assist's automatic jets added speed.
///   `structure_supported`: the body stands on a walkable structure top.
///   `last_dash_at`/`last_shield_block`: the tick of the latest dash / shield block (empty until
///   the first one). `last_damage_yaw`: the world yaw (core/angle.hpp quantum) from the agent
///   toward the source of the latest damage whose source had a horizontal offset. `previous_slot`:
///   the slot equipped before the latest slot change (the swap animation's outgoing slot).
///   `spin_rising`: the current weapon's spin is growing or held at full (barrels turn forward),
///   false while it winds down. `grapple_miss`/`grapple_cast_origin`: the post-cast cord look and
///   the cast's start point, the fixed end a `k_flying_off` cord flies away from.
struct AgentPresentation {
    Vec3<double> ski_axis{};
    bool ski_preparing = false;
    bool ski_lock_assisting = false;
    bool structure_supported = false;
    std::optional<TickPoint> last_dash_at;
    std::optional<TickPoint> last_shield_block;
    std::uint16_t last_damage_yaw = 0;
    std::uint8_t previous_slot = 0;
    bool spin_rising = false;
    GrappleMissKind grapple_miss = GrappleMissKind::k_none;
    Vec3Point<ExactLength> grapple_cast_origin{};
};

/// \brief What one step reports for one agent's presentation (`WorldStepEvents::presentation`).
/// \detail `ski_axis`, `ski_preparing`, `ski_lock_assisting` and `structure_supported` are this
///   step's values. `dashed` is true on the step a dash impulse was applied, `shield_blocked` on
///   the step the agent's shield absorbed > 0 hitpoints, and `damage_yaw` holds the direction
///   toward the source of this step's last damage that had a horizontal offset of at least 1 mm
///   (empty otherwise). `grapple_miss` is the result of a grapple cast made this step that did
///   not attach (`k_flying_off` for a miss, `k_retracting` for a ground cast) and `k_none` on
///   every other step; `grapple_cast_origin` is that cast's start point, meaningful only while
///   `grapple_miss != k_none`.
struct PresentationSample {
    std::uint64_t agent_id = 0;
    Vec3<double> ski_axis{};
    bool ski_preparing = false;
    bool ski_lock_assisting = false;
    bool structure_supported = false;
    bool dashed = false;
    bool shield_blocked = false;
    std::optional<std::uint16_t> damage_yaw;
    GrappleMissKind grapple_miss = GrappleMissKind::k_none;
    Vec3Point<ExactLength> grapple_cast_origin{};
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
