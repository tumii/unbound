/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/animation/arm_follow.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <numbers>

#include "src/unbound/animation/arm_chain.hpp"
#include "src/unbound/animation/arm_pose.hpp"
#include "src/unbound/animation/arm_reach.hpp"
#include "src/unbound/animation/arm_rig.hpp"
#include "src/unbound/animation/body_pose.hpp"
#include "src/unbound/animation/thruster_slew.hpp"
#include "src/unbound/animation/tube_switch.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/arm_item.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"

namespace unbound {

namespace {

/// \brief `pi` over `duration_ns` in seconds: the fastest turn of a slerp between fixed ends that
///   runs over that duration.
double halfTurnRate(double duration_ns) { return std::numbers::pi / (duration_ns * 1e-9); }

/// \brief The duration of `d` in ns, as a double.
double nanosOf(NanosecondI64 d) { return static_cast<double>(toNanos(d)); }

/// \brief Whether body part kind `kind` is sampled by the sweep test: every part but the
///   backpack and the human arm (`k_shoulder_joint` .. `k_hand`).
bool sweepChecks(BodyPartKind kind) {
    if (kind == BodyPartKind::k_backpack) return false;
    return toUnderlying(kind) < toUnderlying(BodyPartKind::k_shoulder_joint) ||
           toUnderlying(kind) > toUnderlying(BodyPartKind::k_hand);
}

/// \brief How far past the segment radius a part's lower bound must clear a segment before the
///   depth skips that part for it (mm): keeps rounding in the bound from ever mattering.
constexpr double k_sweep_skip_margin_mm = 1.0;

/// \brief The depth of the arm at chest-frame directions `directions` into `parts`, as documented
///   on `armSweepBlocked`, where it is positive; a part's terms for a segment are skipped when they
///   cannot be positive, so a depth at or below 0 is only some value at or below 0.
/// \detail Every shape's `posedBodyPartOutsideMm` is 1-Lipschitz in the point (an exact signed
///   distance, or the ellipsoid's `(|rel / h| - 1) min(h)`, under an orthonormal frame). So with
///   `m` a segment's midpoint and `l` its half length, every point of the segment lies at least
///   `outside(m) - l` outside the part; when that is at least `segment_radius_mm +
///   k_sweep_skip_margin_mm` none of the segment's 21 terms for the part is positive, and the part
///   is skipped for that segment. Every caller reads only `max(depth, 0)` and `depth > limit` with
///   `limit >= k_arm_follow_block_mm`, so the skip changes no result.
double armDepthMm(PlayerState const& state, BodyPartPoses const& parts, Vec3<Length> const& root,
                  BoneFrame const& chest, std::array<Length, 3> const& lengths,
                  double segment_radius_mm, std::array<Vec3<double>, 3> const& directions) {
    constexpr int k_points = 21;
    std::array<Vec3<Length>, 4> const joints =
        armForward(root, chest, ArmDirections{directions}, lengths, 3);
    double depth = -std::numeric_limits<double>::infinity();
    for (std::size_t s = 0; s < 3; ++s) {
        Vec3<Length> const mid = joints[s] + (joints[s + 1] - joints[s]) * 0.5;
        double const half_mm =
            0.5 * static_cast<double>(magnitude(joints[s + 1] - joints[s]).numerical_value_in(mm));
        for (std::size_t i = 0; i < parts.count; ++i) {
            BodyPartPose const& part = parts.parts[i];
            if (!sweepChecks(part.kind)) continue;
            if (posedBodyPartOutsideMm(state, BodyLayer::k_drawn, part, mid) - half_mm >=
                segment_radius_mm + k_sweep_skip_margin_mm) {
                continue;
            }
            for (int k = 0; k < k_points; ++k) {
                double const u = static_cast<double>(k) / static_cast<double>(k_points - 1);
                Vec3<Length> const p = joints[s] + (joints[s + 1] - joints[s]) * u;
                depth =
                    std::max(depth, segment_radius_mm -
                                        posedBodyPartOutsideMm(state, BodyLayer::k_drawn, part, p));
            }
        }
    }
    return depth;
}

/// \brief Whether `a` and `b` are equal component for component.
bool sameDirections(std::array<Vec3<double>, 3> const& a, std::array<Vec3<double>, 3> const& b) {
    for (std::size_t i = 0; i < 3; ++i) {
        if (a[i].x != b[i].x || a[i].y != b[i].y || a[i].z != b[i].z) return false;
    }
    return true;
}

/// \brief The sweep test of one agent's arm on one torso, with what every test shares built once
///   (root, chest, segment lengths, radius, the posed parts) and the depth of each sweep end kept,
///   so repeated tests over shared ends compute each end's depth once. `blocked` equals
///   `armSweepBlocked(state, torso, from, to)`.
class ArmSweep {
   public:
    /// \brief The sweep of `state`'s arm on `torso`.
    /// \pre as `armSweepBlocked`; `state` and `torso` outlive the object.
    ArmSweep(PlayerState const& state, SkeletonPose const& torso)
        : m_state(state),
          m_chest(torso.bones[toUnderlying(Bone::k_chest)]),
          m_root(restPointOn(state.spawn.suit_type, torso, Bone::k_chest,
                             suitGeometry(state.spawn.suit_type).arm.root)),
          m_lengths(detail::armSegmentLengths(state.spawn.suit_type)),
          m_radius_mm(static_cast<double>(
              suitGeometry(state.spawn.suit_type).arm.segment_radius.numerical_value_in(mm))),
          m_parts(bodyPartPosesOn(state, torso, BodyLayer::k_drawn)) {}

    /// \brief `armSweepBlocked(state, torso, from, to)`.
    [[nodiscard]] bool blocked(std::array<Vec3<double>, 3> const& from,
                               std::array<Vec3<double>, 3> const& to) {
        if (sameDirections(from, to)) return false;
        double const limit = std::max({endDepth(from), endDepth(to), 0.0}) + k_arm_follow_block_mm;
        Vec3<double> const axis{1.0, 0.0, 0.0};
        for (double const t : {0.25, 0.5, 0.75}) {
            std::array<Vec3<double>, 3> sample{};
            for (std::size_t i = 0; i < 3; ++i) sample[i] = slerpUnit(from[i], to[i], t, axis);
            if (depth(sample) > limit) return true;
        }
        return false;
    }

   private:
    /// \brief The most sweep ends one resolve tests: the held directions, the target and the two
    ///   waypoints.
    static constexpr std::size_t k_max_ends = 4;

    /// \brief One sweep end and its depth.
    struct End {
        std::array<Vec3<double>, 3> directions{};
        double depth_mm = 0.0;
    };

    /// \brief `armDepthMm` of the arm at `directions`.
    [[nodiscard]] double depth(std::array<Vec3<double>, 3> const& directions) const {
        return armDepthMm(m_state, m_parts, m_root, m_chest, m_lengths, m_radius_mm, directions);
    }

    /// \brief `depth(directions)`, computed once per distinct end while the memo has room.
    [[nodiscard]] double endDepth(std::array<Vec3<double>, 3> const& directions) {
        for (std::size_t i = 0; i < m_end_count; ++i) {
            if (sameDirections(m_ends[i].directions, directions)) return m_ends[i].depth_mm;
        }
        double const value = depth(directions);
        if (m_end_count < k_max_ends) m_ends[m_end_count++] = End{directions, value};
        return value;
    }

    PlayerState const& m_state;
    BoneFrame m_chest;
    Vec3<Length> m_root;
    std::array<Length, 3> m_lengths;
    double m_radius_mm;
    BodyPartPoses m_parts;
    std::array<End, k_max_ends> m_ends{};
    std::size_t m_end_count = 0;
};

}  // namespace

double armAuthoredRate(PlayerState const& state, TickPoint now, std::span<FlagState const> flags,
                       std::span<FlagPresentation const> flag_presentation) {
    ArmItem const item = state.live.arm.item;
    if (item == ArmItem::k_weapon || item == ArmItem::k_grapple) return 0.0;
    ArmMotion const motion = armMotion(state);
    bool const placing = armPlaces(item, state.spawn.arm_weapon);
    double const return_ns = nanosOf(k_arm_throw_return_ns);
    switch (motion.phase) {
        case ArmPhase::k_windup:
            return placing ? halfTurnRate(nanosOf(k_arm_spinup_ns) / 2.0)
                           : halfTurnRate(nanosOf(k_arm_spinup_ns));
        case ArmPhase::k_throw:
            return placing ? 0.0 : halfTurnRate(nanosOf(k_arm_throw_swing_ns));
        case ArmPhase::k_return: {
            if (placing) return halfTurnRate(return_ns / 2.0);
            double const a = k_arm_release_hold_share;
            double const b = k_arm_return_fling_share;
            if (motion.progress <= a) return 0.0;
            if (motion.progress < b) return halfTurnRate((b - a) * return_ns);
            return halfTurnRate((1.0 - b) * return_ns);
        }
        case ArmPhase::k_idle:
            break;
    }
    if (item == ArmItem::k_flag) {
        FlagState const* const carried = detail::carriedFlag(state, flags);
        if (carried == nullptr) return 0.0;
        auto const index = static_cast<std::size_t>(carried - flags.data());
        FlagPresentation const presentation =
            index < flag_presentation.size() ? flag_presentation[index] : FlagPresentation{};
        if (!presentation.grabbed_at.has_value()) return 0.0;
        if (toNanos(now - *presentation.grabbed_at) >= toNanos(k_flag_pull_in_ns)) return 0.0;
        return halfTurnRate(nanosOf(k_flag_pull_in_ns));
    }
    if (!armCanHandleFlag(item)) return 0.0;
    std::optional<detail::FlagReach> const reach = detail::flagReach(state, flags);
    if (!reach.has_value() || reach->weight <= 0.0) return 0.0;
    double const speed_mm_s =
        std::hypot(static_cast<double>(state.live.body.velocity.x.numerical_value_in(mm / s)),
                   static_cast<double>(state.live.body.velocity.y.numerical_value_in(mm / s)));
    return 2.0 * std::numbers::pi * speed_mm_s / k_flag_reach_lead_mm.numerical_value_in(mm);
}

bool armSweepBlocked(PlayerState const& state, SkeletonPose const& torso,
                     std::array<Vec3<double>, 3> const& from,
                     std::array<Vec3<double>, 3> const& to) {
    if (sameDirections(from, to)) return false;
    return ArmSweep(state, torso).blocked(from, to);
}

std::optional<std::array<Vec3<double>, 3>> resolveArmFollow(
    ArmFollowHold& hold, PlayerState const& state, WeaponAim const& aim, TickPoint now,
    std::span<FlagState const> flags, BodyMotion const& motion,
    AgentPresentation const& presentation, std::span<FlagPresentation const> flag_presentation,
    std::int64_t pose_ns) {
    BodyMotion authored = motion;
    authored.utility_arm.reset();
    double const rate = armAuthoredRate(state, now, flags, flag_presentation);
    auto const found = hold.find(state.spawn.agent_id);
    bool const had_entry = found != hold.end();
    ArmFollowHoldEntry& entry = hold[state.spawn.agent_id];
    bool const continued = had_entry && entry.valid && pose_ns >= entry.last_ns &&
                           pose_ns - entry.last_ns <= k_arm_follow_snap_ns;
    double const previous_rate = entry.rate_rad_s;
    std::int64_t const elapsed_ns = pose_ns - entry.last_ns;
    entry.rate_rad_s = rate;
    entry.last_ns = pose_ns;
    entry.seen = true;

    ArmPose const pose = armPose(state, aim, now, flags, authored, presentation, flag_presentation);
    if (pose.segment_count != 3) {
        entry.valid = false;
        entry.on_target = true;
        return std::nullopt;
    }
    SkeletonPose const torso = torsoSkeletonPose(state, aim.frame, authored);
    BoneFrame const& chest = torso.bones[toUnderlying(Bone::k_chest)];
    std::array<Vec3<double>, 3> target{};
    for (std::size_t i = 0; i < 3; ++i) {
        Vec3<double> const world = normalized(pose.joint[i + 1] - pose.joint[i]);
        target[i] =
            Vec3<double>{dot(world, chest.right), dot(world, chest.forward), dot(world, chest.up)};
    }
    entry.valid = true;
    if (!continued) {
        entry.directions = target;
        entry.on_target = true;
        return std::nullopt;
    }
    bool const lifting = tubeLiftWeight(state, now, presentation) > 0.0;
    double const allowed = static_cast<double>(elapsed_ns) * 1e-9 *
                           std::max(std::max(previous_rate, rate) + k_arm_follow_floor_rad_s,
                                    lifting ? k_switch_lift_turn_rad_s : 0.0);
    bool on_target = true;
    for (std::size_t i = 0; i < 3; ++i) {
        Vec3<double> const turned = slewedAxis(entry.directions[i], target[i], allowed);
        if (turned.x != target[i].x || turned.y != target[i].y || turned.z != target[i].z) {
            on_target = false;
        }
    }
    if (on_target || elapsed_ns == 0) {
        if (!on_target) {
            entry.on_target = false;
            return entry.directions;
        }
        entry.directions = target;
        entry.on_target = true;
        return std::nullopt;
    }
    std::array<Vec3<double>, 3> goal = target;
    ArmSweep sweep(state, torso);
    if (sweep.blocked(entry.directions, target)) {
        for (ArmKeyframe const keyframe : {ArmKeyframe::k_flag_carry, ArmKeyframe::k_fling_ready}) {
            std::array<Vec3<double>, 3> const waypoint =
                armKeyframeDirections(keyframe, state.spawn.suit_type, 1.0).segment;
            if (!sweep.blocked(entry.directions, waypoint) && !sweep.blocked(waypoint, target)) {
                goal = waypoint;
                break;
            }
        }
    }
    for (std::size_t i = 0; i < 3; ++i) {
        entry.directions[i] = slewedAxis(entry.directions[i], goal[i], allowed);
    }
    entry.on_target = false;
    return entry.directions;
}

std::optional<std::array<Vec3<double>, 3>> heldArmFollow(ArmFollowHold const& hold,
                                                         std::uint64_t agent_id) {
    auto const it = hold.find(agent_id);
    if (it == hold.end() || !it->second.valid || it->second.on_target) return std::nullopt;
    return it->second.directions;
}

void pruneArmFollowHold(ArmFollowHold& hold) {
    std::erase_if(hold, [](auto const& item) { return !item.second.seen; });
    for (auto& [agent_id, entry] : hold) entry.seen = false;
}

}  // namespace unbound
