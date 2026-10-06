#pragma once

#include <array>
#include <cstddef>
#include <span>

#include "unbound/common/fundamental_types.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/suit/thruster.hpp"

// Data leaf (PLAN-compact-pods): how each thruster orb is mounted in mesh mode -- a strut from the
// pack's side edge with a rotating Y-yoke, or a pan with a boss --, the engineering sizes of those
// mounts, and the pan sizes `tools/thruster_layout` finds per suit. The mount model over this data
// (axes, anchors, solids) is animation/thruster_mount.hpp.
namespace unbound {
inline namespace modelling {

/// \brief How an orb is mounted in mesh mode: `k_yoked` (a strut from the pack's side edge and a
///   rotating Y-yoke, no pan) or `k_pan_only` (a pan when its row entry is non-zero, and a boss
///   where the pan does not reach its host; always a boss without a pan).
enum class ThrusterMountKind : U8 { k_yoked, k_pan_only };

/// \brief `k_yoked` for `k_shoulder` and `k_hip`; `k_pan_only` for every other role (the four
///   mains and both ankle roles). Pure.
[[nodiscard]] constexpr ThrusterMountKind thrusterMountKind(ThrusterRole role) {
    switch (role) {
        case ThrusterRole::k_shoulder:
        case ThrusterRole::k_hip:
            return ThrusterMountKind::k_yoked;
        case ThrusterRole::k_main_lower:
        case ThrusterRole::k_main_upper:
        case ThrusterRole::k_main_lower_outer:
        case ThrusterRole::k_main_upper_outer:
        case ThrusterRole::k_ankle_outer:
        case ThrusterRole::k_ankle_inner:
            break;
    }
    return ThrusterMountKind::k_pan_only;
}

/// \brief The range of a pan's angular radius (whole degrees) the pan growth covers (planner): a
///   pan is either absent (0) or in `[k_pan_min_deg, k_pan_max_deg]`.
inline constexpr U8 k_pan_min_deg = 30;
inline constexpr U8 k_pan_max_deg = 90;

/// \brief The gap (mm) between an orb and its fork tube (`g1`), the fork tube's radius (`w_f`) and
///   the gap between the fork tube and a pan (`g2`) of a `k_yoked` mount (engineering knobs, each
///   within [2, 6]).
inline constexpr double k_mount_orb_gap_mm = 3.0;
inline constexpr double k_mount_fork_tube_mm = 3.0;
inline constexpr double k_mount_pan_gap_mm = 3.0;

/// \brief The gap (mm) between a `k_pan_only` orb and its pan's inner sphere (engineering knob,
///   within [3, 10]).
inline constexpr double k_mount_pan_only_gap_mm = 6.0;

/// \brief A `k_yoked` strut's radius as a share of the orb radius (`w_s`, within [1/4, 1/2]) and
///   a `k_pan_only` boss's (`w_b`, within [1/3, 2/3]).
inline constexpr double k_mount_strut_share = 2.0 / 5.0;
inline constexpr double k_mount_boss_share = 1.0 / 2.0;

/// \brief The fillet depth between the chest undersuit and the integrated pack as a share of the
///   chest's `drawnInflation` (engineering knob, within [1/2, 1]).
inline constexpr double k_pack_blend_share = 1.0;

/// \brief The arm socket's profile under an arm root, as shares of the arm's joint radius `j`:
///   circle `k` lies `k_socket_depth_share[k] * j` below the root with radius
///   `k_socket_radius_share[k] * j + k_socket_radius_extra_mm[k]` (bottom first).
inline constexpr std::array<double, 3> k_socket_depth_share{1.1, 0.65, 0.3};
inline constexpr std::array<double, 3> k_socket_radius_share{0.6, 0.85, 0.954};
inline constexpr std::array<double, 3> k_socket_radius_extra_mm{0.0, 0.0, 3.0};

/// \brief The steepest a shoulder strut may run down from horizontal inward, in the body's back
///   view (developer 2026-10-06: down and inward at about 45 degrees, raised toward horizontal
///   inward until no fired shoulder flame meets it).
inline constexpr U8 k_shoulder_strut_max_deg = 45;

/// \brief How far (mm) an arm socket's axis lies forward of its arm root, into the pack
/// (engineering
///   knob): the root sits on the pack's rear face, so the cup's bottom lies this far inside the
///   integrated pack.
inline constexpr double k_socket_sink_mm = 2.0;

/// \brief A suit's mount sizes, pasted from `tools/thruster_layout`: `pan_deg[q]` the angular
///   radius (whole degrees) of right-twin pair `q`'s pan and its mirror's (0: no pan);
///   `strut_deg[q]` for a `k_shoulder` pair the strut's angle below horizontal inward in the back
///   view (whole degrees, animation/thruster_mount.hpp `thrusterMounts`), 0 for every other pair.
struct ThrusterMountRow {
    std::array<U8, k_max_thruster_pairs> pan_deg{};
    std::array<U8, k_max_thruster_pairs> strut_deg{};
    constexpr bool operator==(ThrusterMountRow const&) const = default;
};

/// \brief The pasted rows, indexed by `SuitType` (`tools/thruster_layout` output): each row's
///   `strut_deg` equals `thrusterShoulderStrutRow` (animation/thruster_layout_check.hpp) of the
///   suit's own candidate, as the search sets it.
inline constexpr std::array<ThrusterMountRow, static_cast<std::size_t>(suit::SuitType::k_count)>
    k_thruster_mount_rows{{
        {.pan_deg = {38, 0, 0, 0, 0, 0, 0, 0}, .strut_deg = {0, 26, 0, 0, 0, 0, 0, 0}},
        {.pan_deg = {40, 52, 0, 46, 0, 0, 0, 0}, .strut_deg = {0, 0, 26, 0, 0, 0, 0, 0}},
        {.pan_deg = {37, 0, 0, 38, 0, 0, 40, 38}, .strut_deg = {0, 0, 0, 0, 27, 0, 0, 0}},
    }};

/// \brief True iff for each pair `q < pair_count` of `suit` (the role of `suitThrusters(suit)[2 q +
///   1]`): `pan_deg[q] == 0` when the pair is `k_yoked`, and `pan_deg[q] == 0` or in
///   `[k_pan_min_deg, k_pan_max_deg]` when `k_pan_only`; `strut_deg[q] <= k_shoulder_strut_max_deg`
///   for a `k_shoulder` pair and 0 for every other; and every entry of both arrays from
///   `pair_count` on is 0 (`pair_count = suitThrusters(suit).size() / 2`). Static_asserted per
///   suit. Pure.
/// \pre `suit` valid.
[[nodiscard]] constexpr bool thrusterMountRowHolds(ThrusterMountRow const& row,
                                                   suit::SuitType suit) {
    std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
    std::size_t const pairs = pods.size() / 2;
    for (std::size_t q = 0; q < row.pan_deg.size(); ++q) {
        U8 const deg = row.pan_deg[q];
        U8 const strut = row.strut_deg[q];
        if (q >= pairs) {
            if (deg != 0 || strut != 0) return false;
            continue;
        }
        ThrusterRole const role = pods[(2 * q) + 1].role;
        if (role == ThrusterRole::k_shoulder ? strut > k_shoulder_strut_max_deg : strut != 0) {
            return false;
        }
        if (thrusterMountKind(role) == ThrusterMountKind::k_yoked) {
            if (deg != 0) return false;
            continue;
        }
        if (deg != 0 && (deg < k_pan_min_deg || deg > k_pan_max_deg)) return false;
    }
    return true;
}

static_assert(thrusterMountRowHolds(k_thruster_mount_rows[0], suit::SuitType::k_light));
static_assert(thrusterMountRowHolds(k_thruster_mount_rows[1], suit::SuitType::k_medium));
static_assert(thrusterMountRowHolds(k_thruster_mount_rows[2], suit::SuitType::k_heavy));

}  // namespace modelling
}  // namespace unbound
