/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstdint>
#include <numbers>
#include <optional>
#include <unordered_map>

#include "src/unbound/animation/body_motion.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"

// The drawn hands' continuity: a per-agent, presentation-only memory that draws each human hand at
// its authored target (humanArmPoses) plus an offset in the chest frame. The offset absorbs every
// jump of the authored hand and then runs out at a bounded rate, so a hand moves to a new hold
// instead of jumping there; while nothing jumps the hand is exactly where the animation puts it.
// Lives in a renderer, never in the simulation.
namespace unbound {

/// \brief The authored palm movement per millisecond above which a sub-step counts as a jump
///   (mm): above every plain switch of the layout loadouts (chainguns S on the tube carriers).
///   Engineering.
/// \todo ISSUE 26-11-17-13 Light suit's chaingun M hands jump in plain switches
inline constexpr double k_hand_follow_jump_mm_per_ms = 60.0;
/// \brief The authored hand turn per millisecond above which a sub-step counts as a jump
///   (radians; 20 degrees): above every plain switch of the layout loadouts (chainguns S on the
///   tube carriers). Engineering.
/// \todo ISSUE 26-11-17-13 Light suit's chaingun M hands jump in plain switches
inline constexpr double k_hand_follow_jump_rad_per_ms = 20.0 * std::numbers::pi / 180.0;
/// \brief How fast a palm offset runs out (mm per ms). Engineering.
inline constexpr double k_hand_follow_floor_mm_per_ms = 8.0;
/// \brief How fast a turn offset runs out (radians per ms; 4 degrees). Engineering.
inline constexpr double k_hand_follow_floor_rad_per_ms = 4.0 * std::numbers::pi / 180.0;
/// \brief The longest sub-step the authored hands are compared over, ns (1 ms).
inline constexpr std::int64_t k_hand_follow_substep_ns = 1'000'000;
/// \brief How long after a switch stamp the authored hands are sub-stepped, ns (600 ms).
inline constexpr std::int64_t k_hand_follow_window_ns = 600'000'000;
/// \brief The longest pose-time gap the hands are continued over, ns (1 s); a longer gap snaps
///   to the authored hands.
inline constexpr std::int64_t k_hand_follow_snap_ns = 1'000'000'000;

/// \brief One authored hand in the chest frame: palm centre (mm) and axes (right, forward, up),
///   each as components along the chest bone's `right`, `forward`, `up`.
struct ChestHand {
    Vec3<double> palm{};
    std::array<Vec3<double>, 3> axes{};
};

/// \brief Both hands of `humanArmPoses(state, aim, now, m0, presentation)` in the chest frame `C`
///   of `torsoSkeletonPose(state, aim.frame, m0)`, `m0 = motion` with `hand_follow` cleared, left
///   first: palm `palmCenter(suit, arm) - C.origin` as components along `C.right`, `C.forward`,
///   `C.up` (mm); axes `cross(hand_forward, hand_up)`, `hand_forward`, `hand_up` as components in
///   `C`. So `C.origin + C.right p.x + C.forward p.y + C.up p.z` (mm) is the palm centre again,
///   and the result does not depend on `motion.hand_follow`. Pure.
/// \pre as `humanArmPoses`.
[[nodiscard]] std::array<ChestHand, 2> authoredChestHands(PlayerState const& state,
                                                          WeaponAim const& aim, TickPoint now,
                                                          BodyMotion const& motion,
                                                          AgentPresentation const& presentation);

/// \brief One agent's hand memory: the hands' offsets, the authored chest hands of the last
///   resolve (left first), the switch stamp it saw, its pose time, whether the hands were followed
///   then (`valid`), and whether it was resolved since the last prune.
struct HandFollowHoldEntry {
    HandOffsets offsets{};
    std::array<ChestHand, 2> authored{};
    std::optional<TickPoint> switched_at{};
    std::int64_t last_ns = 0;
    bool valid = false;
    bool seen = false;
};

/// \brief The presentation-only hand memory of every drawn agent, keyed by `agent_id`. Lives in
///   a renderer, never in the simulation.
using HandFollowHold = std::unordered_map<std::uint64_t, HandFollowHoldEntry>;

/// \brief Advances `state.spawn.agent_id`'s entry of `hold` to `pose_ns` and returns the drawn
///   hands' offsets: nullopt while both hands are on their authored targets or not followed.
/// \pre as `humanArmPoses`; `now` is the tick of `pose_ns`.
/// \detail `motion.hand_follow` is ignored (treated as unset). With `A(t) =
///   authoredChestHands(state, aim, t, motion, presentation)` and `H` the `humanArmPoses` result
///   `A(now)` is read from (with `hand_follow` unset); a hand's "rotation" is the one its `turn`
///   vector gives (axis `turn / |turn|`, angle `|turn|`, in chest components), and for two hands
///   `a`, `b` the turn from `a` to `b` is the rotation `R = M_b M_a^T` (`M` the matrix whose
///   columns are the hand's `axes`), of angle `w` in [0, pi]:
///   - Not followed: `speedLanceOut(state)`, `bucklerUp(state)`, or `H.left.hold` is `k_melee`
///     (a melee swing in flight or a put-back running). The entry becomes invalid; nullopt.
///   - Snap: no entry, an invalid entry, `pose_ns < last_ns` or `pose_ns - last_ns >
///     k_hand_follow_snap_ns`: both offsets zero, `authored = A(now)`, `switched_at` the
///     state's; nullopt.
///   - A stale stamp: `state.live.slots.switched_at` set, differing from the entry's and older
///     than the window (`now - *switched_at > k_hand_follow_window_ns`; its switch is over, as
///     after a mispredicted switch reconciled back to an old stamp or a remote agent's snapshot
///     after an outage): it is carried across at `now` and nothing is sub-stepped: the last case
///     with step 1 taken at `S = A(now)` (`t_0 = now`) and no sub-steps, so right after the
///     carry the drawn hand is where the last resolve drew it, and then step 3 decays the offset.
///   - Idle: both offsets zero (component for component), `state.live.slots.switched_at` equal
///     to the entry's (both unset included), and no stamp or `now - *switched_at >
///     k_hand_follow_window_ns`: `authored = A(now)`, `switched_at` the state's; nullopt. One
///     `humanArmPoses` evaluation.
///   - Otherwise, per hand, with `dt = (pose_ns - last_ns) * 1e-6` ms and `t_0 = now - (pose_ns
///     - last_ns)`:
///     1. when `state.live.slots.switched_at` is set and differs from the entry's (a new stamp
///        `s`; for a stale one read `now` for `s` below): with `S = A(s)` and `P` the
///        entry's `authored` hand, `palm += P.palm - S.palm` and the rotation becomes `Q M_P M_S^T`
///        (`Q` the rotation of the entry's `turn`); `t_0 = s`, the hand compared from is `S`. Else
///        the hand compared from is `A(t_0)`. So across a stamp the drawn hand is where the last
///        resolve drew it;
///     2. over consecutive sub-steps from `t_0` to `now`, each `k_hand_follow_substep_ns` long
///        but the last (shorter, none when `t_0 == now` or the stamp is stale), of `h` ms, from
///        hand `a` (the hand compared from, then each sub-step's end) to hand `b = A(end of the
///        sub-step)`: with `d = b.palm - a.palm`, when `|d| > k_hand_follow_jump_mm_per_ms h`,
///        `palm -= d (1 - k_hand_follow_jump_mm_per_ms h / |d|)`; with `R` the turn from `a` to `b`
///        of angle `w`, when `w > k_hand_follow_jump_rad_per_ms h`, the rotation `Q` becomes `Q
///        R^(-(1 - k_hand_follow_jump_rad_per_ms h / w))` (`R^x` the turn about `R`'s axis by `x
///        w`). So only the part of a sub-step beyond the jump threshold is taken out of the drawn
///        hand's movement; a sub-step exactly at a threshold takes nothing;
///     3. `|palm|` shrinks by `k_hand_follow_floor_mm_per_ms dt` and the rotation's angle by
///        `k_hand_follow_floor_rad_per_ms dt`, each to zero at most, keeping direction and axis
///        (`turn` is stored as the rotation vector of angle in [0, pi]).
///     `authored = A(now)`, `switched_at` the state's. The result is the offsets, nullopt when
///     both hands' are zero.
///   In every case `last_ns = pose_ns`, `seen = true`; `valid` is false only when not followed.
///   Consequences: while the authored hands move less than the jump thresholds per millisecond
///   and no stamp arrives, zero offsets stay zero (the result is nullopt at any frame rate,
///   whatever the view or the body does); between two resolves without a new stamp a drawn palm
///   (authored palm plus offset, chest frame) moves by at most the sum over the sub-steps of
///   `min(|d|, k_hand_follow_jump_mm_per_ms h)` plus `k_hand_follow_floor_mm_per_ms dt`; across a
///   new stamp `s` the same bound holds from the drawn palm of the last resolve, with the sub-steps
///   from `s`; likewise the drawn hand's axes (`Q` times the authored axes) turn between two
///   resolves by at most the sum over the sub-steps of `min(w, k_hand_follow_jump_rad_per_ms h)`
///   plus `k_hand_follow_floor_rad_per_ms dt` (radians), and across a new stamp from the drawn
///   axes of the last resolve; across a stale stamp the drawn palm moves by at most
///   `k_hand_follow_floor_mm_per_ms dt` from the last resolve's (the axes by
///   `k_hand_follow_floor_rad_per_ms dt`); with the authored hand free of jumps from some time on,
///   the offset is zero after at most `|palm| / k_hand_follow_floor_mm_per_ms` ms (the turn
///   likewise with `k_hand_follow_floor_rad_per_ms`); a second call with the same `pose_ns` and
///   arguments changes nothing and returns the same value. Entries of different agents are
///   independent. Cost: one `humanArmPoses` evaluation, plus one per sub-step and one for the hand
///   compared from; the sub-steps span at most `k_hand_follow_window_ns` after a new stamp and
///   `pose_ns - last_ns <= k_hand_follow_snap_ns` otherwise, whatever the stamp's age.
/// \todo ISSUE 26-11-17-14 Hand follower leftovers: unset stamp, out-of-reach
[[nodiscard]] std::optional<HandOffsets> resolveHandFollow(
    HandFollowHold& hold, PlayerState const& state, WeaponAim const& aim, TickPoint now,
    BodyMotion const& motion, AgentPresentation const& presentation, std::int64_t pose_ns);

/// \brief `agent_id`'s offsets in `hold`: its entry's when it is valid and not both zero, else
///   nullopt. Changes nothing.
[[nodiscard]] std::optional<HandOffsets> heldHandFollow(HandFollowHold const& hold,
                                                        std::uint64_t agent_id);

/// \brief Drops every entry of `hold` not resolved since the previous call and clears the mark
///   on the rest. Call once per frame after the last suit is drawn.
void pruneHandFollowHold(HandFollowHold& hold);

}  // namespace unbound
