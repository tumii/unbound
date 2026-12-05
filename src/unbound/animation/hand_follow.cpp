/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/animation/hand_follow.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>

#include "src/unbound/animation/hand_target.hpp"
#include "src/unbound/animation/human_arm_pose.hpp"
#include "src/unbound/animation/human_arm_types.hpp"
#include "src/unbound/animation/skeleton_frame.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/kinematics/buckler.hpp"
#include "unbound/kinematics/left_hand.hpp"

namespace unbound {

namespace {

/// \brief A unit quaternion `w + x i + y j + z k`.
struct Quat {
    double w = 1.0;
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
};

/// \brief The product `a b` (the rotation `b` first, then `a`).
Quat operator*(Quat const& a, Quat const& b) {
    return Quat{.w = a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z,
                .x = a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y,
                .y = a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
                .z = a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w};
}

/// \brief The rotation of rotation vector `v` (axis times angle, radians); identity for zero.
Quat fromRotationVector(Vec3<double> const& v) {
    double const angle = magnitude(v);
    if (angle == 0.0) return Quat{};
    double const s = std::sin(angle / 2.0) / angle;
    return Quat{.w = std::cos(angle / 2.0), .x = v.x * s, .y = v.y * s, .z = v.z * s};
}

/// \brief The rotation vector of `q` (angle in [0, pi], the sign of `q` chosen with `w >= 0`);
///   zero for the identity.
Vec3<double> rotationVector(Quat q) {
    if (q.w < 0.0) q = Quat{.w = -q.w, .x = -q.x, .y = -q.y, .z = -q.z};
    double const s = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z);
    if (s == 0.0) return {};
    double const angle = 2.0 * std::atan2(s, q.w);
    return Vec3<double>{q.x, q.y, q.z} * (angle / s);
}

/// \brief The rotation that maps hand `a`'s axes onto hand `b`'s: `M_b M_a^T`, `M` the matrix
///   whose columns are the axes, as a unit quaternion (Shepperd's method).
Quat turnBetween(std::array<Vec3<double>, 3> const& a, std::array<Vec3<double>, 3> const& b) {
    double m[3][3]{};
    for (std::size_t i = 0; i < 3; ++i) {
        Vec3<double> const& ba = b[i];
        Vec3<double> const& aa = a[i];
        double const bc[3] = {ba.x, ba.y, ba.z};
        double const ac[3] = {aa.x, aa.y, aa.z};
        for (std::size_t r = 0; r < 3; ++r) {
            for (std::size_t c = 0; c < 3; ++c) m[r][c] += bc[r] * ac[c];
        }
    }
    double const trace = m[0][0] + m[1][1] + m[2][2];
    Quat q{};
    if (trace >= m[0][0] && trace >= m[1][1] && trace >= m[2][2]) {
        double const r = std::sqrt(1.0 + trace);
        double const s = 0.5 / r;
        q = Quat{.w = 0.5 * r,
                 .x = (m[2][1] - m[1][2]) * s,
                 .y = (m[0][2] - m[2][0]) * s,
                 .z = (m[1][0] - m[0][1]) * s};
    } else if (m[0][0] >= m[1][1] && m[0][0] >= m[2][2]) {
        double const r = std::sqrt(1.0 + m[0][0] - m[1][1] - m[2][2]);
        double const s = 0.5 / r;
        q = Quat{.w = (m[2][1] - m[1][2]) * s,
                 .x = 0.5 * r,
                 .y = (m[0][1] + m[1][0]) * s,
                 .z = (m[0][2] + m[2][0]) * s};
    } else if (m[1][1] >= m[2][2]) {
        double const r = std::sqrt(1.0 - m[0][0] + m[1][1] - m[2][2]);
        double const s = 0.5 / r;
        q = Quat{.w = (m[0][2] - m[2][0]) * s,
                 .x = (m[0][1] + m[1][0]) * s,
                 .y = 0.5 * r,
                 .z = (m[1][2] + m[2][1]) * s};
    } else {
        double const r = std::sqrt(1.0 - m[0][0] - m[1][1] + m[2][2]);
        double const s = 0.5 / r;
        q = Quat{.w = (m[1][0] - m[0][1]) * s,
                 .x = (m[0][2] + m[2][0]) * s,
                 .y = (m[1][2] + m[2][1]) * s,
                 .z = 0.5 * r};
    }
    double const n = std::sqrt(q.w * q.w + q.x * q.x + q.y * q.y + q.z * q.z);
    return Quat{.w = q.w / n, .x = q.x / n, .y = q.y / n, .z = q.z / n};
}

/// \brief `v` scaled to length `max(|v| - by, 0)`, keeping its direction.
Vec3<double> shrunk(Vec3<double> const& v, double by) {
    double const length = magnitude(v);
    if (length <= by) return {};
    return v * ((length - by) / length);
}

/// \brief The authored hands of `arms` in the chest frame `chest`, left first, as
///   `authoredChestHands` states.
std::array<ChestHand, 2> chestHandsOf(suit::SuitType suit, HumanArmPoses const& arms,
                                      BoneFrame const& chest) {
    auto const in_chest = [&](Vec3<double> const& v) {
        return Vec3<double>{dot(v, chest.right), dot(v, chest.forward), dot(v, chest.up)};
    };
    auto const hand_of = [&](HumanArmPose const& arm) {
        Vec3<Length> const p = palmCenter(suit, arm) - chest.origin;
        return ChestHand{.palm = Vec3<double>{dot(p, chest.right).numerical_value_in(mm),
                                              dot(p, chest.forward).numerical_value_in(mm),
                                              dot(p, chest.up).numerical_value_in(mm)},
                         .axes = {in_chest(cross(arm.hand_forward, arm.hand_up)),
                                  in_chest(arm.hand_forward), in_chest(arm.hand_up)}};
    };
    return {hand_of(arms.left), hand_of(arms.right)};
}

/// \brief Takes the part of the authored step from `a` to `b` over `h` ms beyond the jump
///   thresholds out of the palm offset `palm` and the turn offset's rotation `q`
///   (`resolveHandFollow`'s step 2); `turned` is set when `q` changes.
void absorbStep(Vec3<double>& palm, Quat& q, bool& turned, ChestHand const& a, ChestHand const& b,
                double h) {
    Vec3<double> const d = b.palm - a.palm;
    double const length = magnitude(d);
    double const palm_limit = k_hand_follow_jump_mm_per_ms * h;
    if (length > palm_limit) palm = palm - d * (1.0 - palm_limit / length);
    Vec3<double> const r = rotationVector(turnBetween(a.axes, b.axes));
    double const angle = magnitude(r);
    double const turn_limit = k_hand_follow_jump_rad_per_ms * h;
    if (angle > turn_limit) {
        q = q * fromRotationVector(r * -(1.0 - turn_limit / angle));
        turned = true;
    }
}

}  // namespace

std::array<ChestHand, 2> authoredChestHands(PlayerState const& state, WeaponAim const& aim,
                                            TickPoint now, BodyMotion const& motion,
                                            AgentPresentation const& presentation) {
    BodyMotion authored = motion;
    authored.hand_follow.reset();
    SkeletonPose const torso = torsoSkeletonPose(state, aim.frame, authored);
    return chestHandsOf(state.spawn.suit_type,
                        humanArmPoses(state, aim, now, authored, presentation),
                        torso.bones[toUnderlying(Bone::k_chest)]);
}

std::optional<HandOffsets> resolveHandFollow(HandFollowHold& hold, PlayerState const& state,
                                             WeaponAim const& aim, TickPoint now,
                                             BodyMotion const& motion,
                                             AgentPresentation const& presentation,
                                             std::int64_t pose_ns) {
    BodyMotion authored = motion;
    authored.hand_follow.reset();
    auto const found = hold.find(state.spawn.agent_id);
    bool const had_entry = found != hold.end();
    HandFollowHoldEntry& entry = hold[state.spawn.agent_id];
    bool const continued = had_entry && entry.valid && pose_ns >= entry.last_ns &&
                           pose_ns - entry.last_ns <= k_hand_follow_snap_ns;
    std::int64_t const elapsed_ns = pose_ns - entry.last_ns;
    entry.last_ns = pose_ns;
    entry.seen = true;

    suit::SuitType const suit = state.spawn.suit_type;
    BoneFrame const chest =
        torsoSkeletonPose(state, aim.frame, authored).bones[toUnderlying(Bone::k_chest)];
    auto const authored_at = [&](TickPoint t) {
        return chestHandsOf(suit, humanArmPoses(state, aim, t, authored, presentation), chest);
    };
    HumanArmPoses const arms = humanArmPoses(state, aim, now, authored, presentation);
    if (speedLanceOut(state) || bucklerUp(state) || arms.left.hold == HandHold::k_melee) {
        entry.valid = false;
        return std::nullopt;
    }
    std::array<ChestHand, 2> const target = chestHandsOf(suit, arms, chest);
    std::optional<TickPoint> const stamp = state.live.slots.switched_at;
    entry.valid = true;
    if (!continued) {
        entry.offsets = {};
        entry.authored = target;
        entry.switched_at = stamp;
        return std::nullopt;
    }
    bool const changed = stamp.has_value() && stamp != entry.switched_at;
    bool const stale = changed && toNanos(now - *stamp) > k_hand_follow_window_ns;
    bool const new_stamp = changed && !stale;
    if (entry.offsets == HandOffsets{} && (stamp == entry.switched_at || stale) &&
        (!stamp.has_value() || toNanos(now - *stamp) > k_hand_follow_window_ns)) {
        entry.authored = target;
        entry.switched_at = stamp;
        return std::nullopt;
    }

    std::array<HandOffset*, 2> const offsets{&entry.offsets.left, &entry.offsets.right};
    std::array<Quat, 2> turns{fromRotationVector(entry.offsets.left.turn),
                              fromRotationVector(entry.offsets.right.turn)};
    std::array<bool, 2> turned{false, false};
    TickPoint t = stale ? now : now - elapsed_ns * ns;
    std::array<ChestHand, 2> from{};
    if (new_stamp) {
        t = *stamp;
        from = t == now ? target : authored_at(t);
        for (std::size_t i = 0; i < 2; ++i) {
            ChestHand const& p = entry.authored[i];
            offsets[i]->palm = offsets[i]->palm + (p.palm - from[i].palm);
            turns[i] = turns[i] * turnBetween(from[i].axes, p.axes);
            turned[i] = true;
        }
    } else if (t < now) {
        from = authored_at(t);
    }
    while (t < now) {
        TickPoint const next =
            toNanos(now - t) > k_hand_follow_substep_ns ? t + k_hand_follow_substep_ns * ns : now;
        double const h = static_cast<double>(toNanos(next - t)) * 1e-6;
        std::array<ChestHand, 2> const to = next == now ? target : authored_at(next);
        for (std::size_t i = 0; i < 2; ++i) {
            absorbStep(offsets[i]->palm, turns[i], turned[i], from[i], to[i], h);
        }
        from = to;
        t = next;
    }
    double const dt = static_cast<double>(elapsed_ns) * 1e-6;
    for (std::size_t i = 0; i < 2; ++i) {
        offsets[i]->palm = shrunk(offsets[i]->palm, k_hand_follow_floor_mm_per_ms * dt);
        if (turned[i]) offsets[i]->turn = rotationVector(turns[i]);
        offsets[i]->turn = shrunk(offsets[i]->turn, k_hand_follow_floor_rad_per_ms * dt);
    }
    entry.authored = target;
    entry.switched_at = stamp;
    if (entry.offsets == HandOffsets{}) return std::nullopt;
    return entry.offsets;
}

std::optional<HandOffsets> heldHandFollow(HandFollowHold const& hold, std::uint64_t agent_id) {
    auto const it = hold.find(agent_id);
    if (it == hold.end() || !it->second.valid || it->second.offsets == HandOffsets{}) {
        return std::nullopt;
    }
    return it->second.offsets;
}

void pruneHandFollowHold(HandFollowHold& hold) {
    std::erase_if(hold, [](auto const& item) { return !item.second.seen; });
    for (auto& [agent_id, entry] : hold) entry.seen = false;
}

}  // namespace unbound
