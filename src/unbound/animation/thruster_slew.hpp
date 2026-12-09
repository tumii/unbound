/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <span>
#include <unordered_map>

#include "unbound/common/vec3.hpp"
#include "unbound/modelling/suit/thruster_placement.hpp"

// How a thruster pod's drawn axis turns toward the axis the firing rule gives it: a pure step of
// bounded angle along the great circle, and the per-agent memory a renderer keeps of every pod's
// drawn axis in its bone's frame. Presentation only; no simulation code reads it. Header-only.

namespace unbound {

/// \brief How fast a pod's drawn axis turns toward its target, radians per second (900 degrees
///   per second). Engineering.
inline constexpr double k_thruster_slew_rate_rad_s = 900.0 * std::numbers::pi / 180.0;

/// \brief The longest presentation-time gap a pod's turn is continued over, ns (1 s); a longer
///   gap snaps to the target.
inline constexpr std::int64_t k_thruster_slew_snap_ns = 1'000'000'000;

/// \todo ISSUE 26-11-14-17 Thruster slew leftovers
/// \brief `from` turned toward `to` by at most `max_angle_rad`.
/// \pre `from` and `to` unit; `max_angle_rad >= 0`.
/// \detail With `g` the angle between them: `g <= max_angle_rad` returns `to` itself (bit for
///   bit). Otherwise the unit vector in the plane of `from` and `to` at `max_angle_rad` from
///   `from` and `g - max_angle_rad` from `to`. When their cross product is shorter than 1e-9
///   -- `from` and `to` opposite, or nearly equal (`g` below about 1e-9 rad but above
///   `max_angle_rad`) -- the plane is fixed by the axis `cross(from, e)`, `e` the coordinate axis
///   (x, then y, then z on ties) on which `from` has the smallest absolute component, so the turn
///   is deterministic; for nearly equal vectors it turns toward that plane, not toward `to`.
///   `max_angle_rad == 0` with `from != to` returns `from` (within 1e-12). Pure.
[[nodiscard]] inline Vec3<double> slewedAxis(Vec3<double> const& from, Vec3<double> const& to,
                                             double max_angle_rad) {
    Vec3<double> const c = cross(from, to);
    double const sin_g = magnitude(c);
    double const g = std::atan2(sin_g, dot(from, to));
    if (g <= max_angle_rad) return to;
    Vec3<double> perpendicular;
    if (sin_g < 1e-9) {
        double const ax = std::abs(from.x);
        double const ay = std::abs(from.y);
        double const az = std::abs(from.z);
        Vec3<double> e{0.0, 0.0, 1.0};
        if (ax <= ay && ax <= az) {
            e = {1.0, 0.0, 0.0};
        } else if (ay <= az) {
            e = {0.0, 1.0, 0.0};
        }
        perpendicular = normalized(cross(cross(from, e), from));
    } else {
        perpendicular = normalized(cross(c, from));
    }
    return normalized(from * std::cos(max_angle_rad) + perpendicular * std::sin(max_angle_rad));
}

/// \brief One agent's pod memory: the drawn axis of each pod in its bone's `(right, forward,
///   up)` components, how many pods it holds, the pose time it was last resolved at, and whether
///   it was resolved since the last prune.
struct ThrusterAimHoldEntry {
    std::array<Vec3<double>, k_max_thrusters> axis_in_bone{};
    std::size_t count = 0;
    std::int64_t last_ns = 0;
    bool seen = false;
    /// Whether each pod was drawn firing when the entry was last resolved: written by the renderer
    /// after `resolveThrusterAims` (render/entity_effects.hpp `slewedThrusterPodPoses`); neither
    /// read nor written by `resolveThrusterAims`. All false in a new entry.
    std::array<bool, k_max_thrusters> lit{};
};

/// \brief The presentation-only pod memory of every drawn agent, keyed by `agent_id`. Lives in a
///   renderer, never in the simulation.
using ThrusterAimHold = std::unordered_map<std::uint64_t, ThrusterAimHoldEntry>;

/// \brief One pod's resolved aim: its drawn axis in bone components, and whether that axis is
///   the target.
struct ThrusterAim {
    Vec3<double> axis_in_bone;
    bool on_target = false;
};

/// \brief Advances `agent_id`'s entry of `hold` to `pose_ns` toward `targets_in_bone` and
///   returns every pod's aim.
/// \pre every target unit; `targets_in_bone.size() <= k_max_thrusters`.
/// \detail Snap: with no entry, `entry.count != targets_in_bone.size()`, `pose_ns <
///   entry.last_ns` or `pose_ns - entry.last_ns > k_thruster_slew_snap_ns`, every remembered axis
///   becomes its target. Otherwise pod `i`'s axis becomes `slewedAxis(axis, target_i,
///   k_thruster_slew_rate_rad_s * (pose_ns - entry.last_ns) * 1e-9)`. Then `count =
///   targets_in_bone.size()`, `last_ns = pose_ns`, `seen = true`. Result `i` (for `i < count`):
///   the remembered axis and `on_target` true iff it equals `target_i` component for component;
///   entries at or past `count` are value-initialised. A second call with the same `pose_ns` and
///   the same targets changes nothing and returns the same aims; with other targets it turns no
///   pod (the reach is 0) and reports `on_target` against the new targets. Entries of different
///   agents are independent.
[[nodiscard]] inline std::array<ThrusterAim, k_max_thrusters> resolveThrusterAims(
    ThrusterAimHold& hold, std::uint64_t agent_id, std::span<Vec3<double> const> targets_in_bone,
    std::int64_t pose_ns) {
    std::size_t const count = targets_in_bone.size();
    auto const [it, inserted] = hold.try_emplace(agent_id);
    ThrusterAimHoldEntry& entry = it->second;
    bool const snap = inserted || entry.count != count || pose_ns < entry.last_ns ||
                      pose_ns - entry.last_ns > k_thruster_slew_snap_ns;
    double const reach =
        k_thruster_slew_rate_rad_s * static_cast<double>(pose_ns - entry.last_ns) * 1e-9;
    std::array<ThrusterAim, k_max_thrusters> aims{};
    for (std::size_t i = 0; i < count; ++i) {
        Vec3<double> const& target = targets_in_bone[i];
        entry.axis_in_bone[i] = snap ? target : slewedAxis(entry.axis_in_bone[i], target, reach);
        Vec3<double> const& axis = entry.axis_in_bone[i];
        aims[i] = {axis, axis.x == target.x && axis.y == target.y && axis.z == target.z};
    }
    entry.count = count;
    entry.last_ns = pose_ns;
    entry.seen = true;
    return aims;
}

/// \brief Drops every entry of `hold` not resolved since the previous call and clears the mark
///   on the rest. Call once per frame after the last suit is drawn.
inline void pruneThrusterAimHold(ThrusterAimHold& hold) {
    std::erase_if(hold, [](auto const& item) { return !item.second.seen; });
    for (auto& [agent_id, entry] : hold) entry.seen = false;
}

}  // namespace unbound
