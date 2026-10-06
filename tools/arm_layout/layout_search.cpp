#include "tools/arm_layout/layout_search.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <optional>
#include <span>
#include <string>
#include <thread>
#include <tuple>
#include <vector>

#include "src/unbound/animation/arm_layout.hpp"
#include "src/unbound/animation/thruster_firing.hpp"
#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/suit/thruster.hpp"

namespace unbound::tools {
namespace {

using Firing = std::array<FrameOffsetMm, static_cast<std::size_t>(FiringMount::k_count)>;

/// \brief The thruster flame length the heavy pack's widening is checked with (PLAN-thruster-layout
///   B2).
constexpr MilliMeterF64 k_pack_check_flame_mm = 3000.0 * mm;

/// \brief The hang grid's engineering cap on evaluated candidates (2000 in the plan, raised by
///   orchestrator decision D16 so every arm-clear candidate is scanned).
constexpr std::size_t k_hang_candidate_cap = 200000;

/// \brief `v` in whole mm.
I64 mmOf(MilliMeterI32 v) { return v.numerical_value_in(mm); }

/// \brief `|v|` in whole mm.
I64 magnitudeOf(MilliMeterI32 v) { return std::abs(mmOf(v)); }

/// \brief The lower-case name of `type` for the progress lines.
char const* suitName(suit::SuitType type) {
    switch (type) {
        case suit::SuitType::k_light:
            return "light";
        case suit::SuitType::k_medium:
            return "medium";
        default:
            break;
    }
    return "heavy";
}

/// \brief The suit searched before `type` (light before medium before heavy), if any.
std::optional<suit::SuitType> previousSuit(suit::SuitType type) {
    if (type == suit::SuitType::k_medium) return suit::SuitType::k_light;
    if (type == suit::SuitType::k_heavy) return suit::SuitType::k_medium;
    return std::nullopt;
}

/// \brief Whether `value`'s magnitude is at least `floor`'s on every component.
bool grows(FrameOffsetMm value, std::optional<FrameOffsetMm> floor) {
    if (!floor.has_value()) return true;
    return magnitudeOf(value.right) >= magnitudeOf(floor->right) &&
           magnitudeOf(value.forward) >= magnitudeOf(floor->forward) &&
           magnitudeOf(value.up) >= magnitudeOf(floor->up);
}

/// \brief `value` with each component's magnitude raised to `floor`'s where it is below it (the
///   sign kept).
FrameOffsetMm raisedTo(FrameOffsetMm value, std::optional<FrameOffsetMm> floor) {
    if (!floor.has_value()) return value;
    auto const raise = [](MilliMeterI32 v, MilliMeterI32 f) -> MilliMeterI32 {
        if (magnitudeOf(v) >= magnitudeOf(f)) return v;
        MilliMeterI32 const size = f < 0 * mm ? -f : f;
        return v < 0 * mm ? -size : size;
    };
    return {.right = raise(value.right, floor->right),
            .forward = raise(value.forward, floor->forward),
            .up = raise(value.up, floor->up)};
}

/// \brief The L1 distance between `a` and `b`, whole mm.
I64 l1(FrameOffsetMm a, FrameOffsetMm b) {
    return std::abs(mmOf(a.right - b.right)) + std::abs(mmOf(a.forward - b.forward)) +
           std::abs(mmOf(a.up - b.up));
}

/// \brief The component moves of Design §5: each of right, forward, up by -5, +5, -10, +10, -20,
///   +20, -40, +40 mm.
std::vector<FrameOffsetMm> offsetMoves(FrameOffsetMm o) {
    std::vector<FrameOffsetMm> moves;
    for (int component = 0; component < 3; ++component) {
        for (int const step : {5, 10, 20, 40}) {
            for (int const sign : {-1, 1}) {
                FrameOffsetMm m = o;
                MilliMeterI32 const d = (sign * step) * mm;
                if (component == 0) m.right += d;
                if (component == 1) m.forward += d;
                if (component == 2) m.up += d;
                moves.push_back(m);
            }
        }
    }
    return moves;
}

/// \brief The firing descent's state.
struct FiringState {
    MilliMeterI32 l;
    FrameOffsetMm right_shoulder;
    ArmFireHint hint;
};

/// \brief One evaluated state: violation count and score.
struct Evaluation {
    std::size_t count;
    I64 score;
    bool operator<(Evaluation const& other) const {
        return std::tie(count, score) < std::tie(other.count, other.score);
    }
};

/// \brief `layout` with the firing descent state `s` (`l`, right shoulder, hint) in place.
ArmLayout withState(ArmLayout layout, FiringState const& s) {
    layout.segment_length = s.l;
    layout.right_shoulder = s.right_shoulder;
    layout.fire_hint = s.hint;
    return layout;
}

/// \brief The firing descent of Design §5 from the four starts on `base` (its body and root).
FiringState firingDescent(suit::SuitType type, ArmLayout const& base,
                          std::optional<FrameOffsetMm> floor) {
    BodyProportions const& p = base.body;
    FrameOffsetMm const row = rightShoulderAnchor(type);
    MilliMeterI32 const radius = suit::describe(type).radius;
    auto const admissible = [&](FiringState const& s) {
        I64 const l = mmOf(s.l);
        FrameOffsetMm const o = s.right_shoulder;
        I32 const polar = s.hint.polar.numerical_value_in(deg);
        I32 const azimuth = s.hint.azimuth.numerical_value_in(deg);
        return l >= 150 && l <= 450 && o.up > 0 * mm && o.forward > 0 * mm &&
               magnitudeOf(o.right) < mmOf(radius) &&
               std::abs(mmOf(o.right - row.right)) <= k_firing_window_mm &&
               std::abs(mmOf(o.forward - row.forward)) <= k_firing_window_mm &&
               std::abs(mmOf(o.up - row.up)) <= k_firing_window_mm && grows(o, floor) &&
               polar >= 0 && polar <= 180 && azimuth >= -180 && azimuth <= 180;
    };
    auto const evaluate = [&](FiringState const& s) {
        ArmLayout const layout = withState(base, s);
        return Evaluation{armFiringViolations(layout, type).size(), firingScore(type, layout)};
    };
    MilliMeterI32 const l0 = ((p.upper_arm_length + p.forearm_length + 10 * mm) / 20) * 10;
    std::array<ArmFireHint, 4> const starts = {ArmFireHint{.polar = 45 * deg, .azimuth = 90 * deg},
                                               ArmFireHint{.polar = 0 * deg, .azimuth = 0 * deg},
                                               ArmFireHint{.polar = 90 * deg, .azimuth = 90 * deg},
                                               ArmFireHint{.polar = 45 * deg, .azimuth = 0 * deg}};
    std::optional<std::pair<Evaluation, FiringState>> best;
    for (std::size_t start = 0; start < starts.size(); ++start) {
        FiringState state{.l = l0, .right_shoulder = raisedTo(row, floor), .hint = starts[start]};
        Evaluation current = evaluate(state);
        for (;;) {
            std::vector<FiringState> moves;
            for (int const step : {10, 20, 40}) {
                for (int const sign : {-1, 1}) {
                    FiringState m = state;
                    m.l += (sign * step) * mm;
                    moves.push_back(m);
                }
            }
            for (FrameOffsetMm const& o : offsetMoves(state.right_shoulder)) {
                FiringState m = state;
                m.right_shoulder = o;
                moves.push_back(m);
            }
            for (int angle = 0; angle < 2; ++angle) {
                for (int const step : {5, 15}) {
                    for (int const sign : {-1, 1}) {
                        FiringState m = state;
                        DegreeI32 const d = (sign * step) * deg;
                        if (angle == 0) m.hint.polar += d;
                        if (angle == 1) m.hint.azimuth += d;
                        moves.push_back(m);
                    }
                }
            }
            std::optional<std::pair<Evaluation, FiringState>> step_best;
            for (FiringState const& m : moves) {
                if (!admissible(m)) continue;
                Evaluation const e = evaluate(m);
                if (!step_best.has_value() || e < step_best->first) step_best = {e, m};
            }
            if (!step_best.has_value() || !(step_best->first < current)) break;
            current = step_best->first;
            state = step_best->second;
        }
        std::fprintf(stderr,
                     "[arm_layout] %s start %zu: l %lld, hint (%d, %d), right shoulder (%lld, "
                     "%lld, %lld): %zu violations, score %lld\n",
                     suitName(type), start + 1, static_cast<long long>(mmOf(state.l)),
                     state.hint.polar.numerical_value_in(deg),
                     state.hint.azimuth.numerical_value_in(deg),
                     static_cast<long long>(mmOf(state.right_shoulder.right)),
                     static_cast<long long>(mmOf(state.right_shoulder.forward)),
                     static_cast<long long>(mmOf(state.right_shoulder.up)), current.count,
                     static_cast<long long>(current.score));
        if (!best.has_value() || current < best->first) best = {current, state};
    }
    return best->second;
}

/// \brief Whether `kind` is one of the hang grid's arm-alone kinds (`k_arm_body`, `k_arm_orb`,
///   `k_arm_stow`).
bool isArmKind(ArmViolationKind kind) {
    return kind == ArmViolationKind::k_arm_body || kind == ArmViolationKind::k_arm_orb ||
           kind == ArmViolationKind::k_arm_stow;
}

/// \brief The hang grid of Design §5 on `base` (its `l` fixed).
ArmHang hangGrid(suit::SuitType type, ArmLayout const& base) {
    struct Candidate {
        I64 score;
        I32 a1;
        I32 a2;
        I32 drop;
    };
    std::vector<Candidate> candidates;
    for (I32 a1 = 0; a1 <= 180; a1 += 5) {
        for (I32 a2 = 0; a2 <= 180; a2 += 5) {
            ArmLayout layout = base;
            layout.hang =
                ArmHang{.segment1_back = a1 * deg, .segment2_back = a2 * deg, .rear_drop = 0 * mm};
            std::vector<ArmViolation> const violations = armHangViolations(layout, type);
            if (std::any_of(violations.begin(), violations.end(),
                            [](ArmViolation const& v) { return isArmKind(v.kind); })) {
                continue;
            }
            for (I32 drop = -200; drop <= 1000; drop += 10) {
                layout.hang.rear_drop = drop * mm;
                candidates.push_back({hangScore(type, layout), a1, a2, drop});
            }
        }
    }
    std::sort(candidates.begin(), candidates.end(), [](Candidate const& a, Candidate const& b) {
        return std::tie(a.score, a.a1, a.a2, a.drop) < std::tie(b.score, b.a1, b.a2, b.drop);
    });
    std::optional<std::pair<std::size_t, ArmHang>> fewest;
    std::size_t const limit = std::min(candidates.size(), k_hang_candidate_cap);
    for (std::size_t i = 0; i < limit; ++i) {
        ArmHang const hang{.segment1_back = candidates[i].a1 * deg,
                           .segment2_back = candidates[i].a2 * deg,
                           .rear_drop = candidates[i].drop * mm};
        ArmLayout layout = base;
        layout.hang = hang;
        std::size_t const count = armHangViolations(layout, type).size();
        if (count == 0) return hang;
        if (!fewest.has_value() || count < fewest->first) fewest = {count, hang};
    }
    std::fprintf(stderr, "[arm_layout] %s: no clear hang among %zu candidates (%zu arm-clear)\n",
                 suitName(type), limit, candidates.size());
    return fewest.has_value() ? fewest->second : base.hang;
}

/// \brief The smallest idle tilt of Design §5 for `base`.
DegreeI32 idleTilt(suit::SuitType type, ArmLayout base) {
    std::optional<std::pair<std::size_t, DegreeI32>> fewest;
    for (I32 tilt = 0; tilt <= 45; tilt += 5) {
        base.idle_tilt_back = tilt * deg;
        std::size_t const count = idleTiltViolations(base, type).size();
        if (count == 0) return tilt * deg;
        if (!fewest.has_value() || count < fewest->first) fewest = {count, tilt * deg};
    }
    return fewest->second;
}

/// \brief One searched arm (no hand mounts yet) with its counts and scores.
struct ArmCandidate {
    ArmLayout layout;
    std::size_t violations;
    I64 cost;
};

/// \brief The firing descent, hang grid and idle tilt of Design §5 on `base`, with the violation
///   total and the cost `score_f + score_h + root_cost`.
ArmCandidate searchArm(suit::SuitType type, ArmLayout base, std::optional<FrameOffsetMm> floor,
                       I64 root_cost) {
    FiringState const firing = firingDescent(type, base, floor);
    ArmLayout layout = withState(base, firing);
    layout.hang = hangGrid(type, layout);
    layout.idle_tilt_back = idleTilt(type, layout);
    std::size_t const violations = armFiringViolations(layout, type).size() +
                                   armHangViolations(layout, type).size() +
                                   idleTiltViolations(layout, type).size();
    return {layout, violations, firingScore(type, layout) + hangScore(type, layout) + root_cost};
}

/// \brief The hand-mount descent of Design §5.
std::pair<FrameOffsetMm, FrameOffsetMm> handMounts(suit::SuitType type, BodyProportions const& body,
                                                   std::optional<Firing> const& previous) {
    FrameOffsetMm const row_hand = firingOffset(type, FiringMount::k_hand);
    FrameOffsetMm const row_sidearm = firingOffset(type, FiringMount::k_sidearm);
    I64 const radius = mmOf(suit::describe(type).radius);
    std::optional<FrameOffsetMm> const hand_floor =
        previous.has_value() ? std::optional{(*previous)[toUnderlying(FiringMount::k_hand)]}
                             : std::nullopt;
    std::optional<FrameOffsetMm> const sidearm_floor =
        previous.has_value() ? std::optional{(*previous)[toUnderlying(FiringMount::k_sidearm)]}
                             : std::nullopt;
    auto const admissible = [&](FrameOffsetMm hand, FrameOffsetMm sidearm) {
        return hand.right > 0 * mm && hand.up < 0 * mm && hand.forward > 0 * mm &&
               magnitudeOf(hand.right) < radius && sidearm.right > 0 * mm && sidearm.up < 0 * mm &&
               sidearm.forward > hand.forward && magnitudeOf(sidearm.right) < radius &&
               grows(hand, hand_floor) && grows(sidearm, sidearm_floor);
    };
    auto const evaluate = [&](FrameOffsetMm hand, FrameOffsetMm sidearm) {
        return Evaluation{handMountViolations(type, body, hand, sidearm).size(),
                          l1(hand, row_hand) + l1(sidearm, row_sidearm)};
    };
    FrameOffsetMm hand = row_hand;
    FrameOffsetMm sidearm = row_sidearm;
    Evaluation current = evaluate(hand, sidearm);
    if (current.count == 0) return {hand, sidearm};
    for (int which = 0; which < 2; ++which) {
        for (;;) {
            std::optional<std::pair<Evaluation, FrameOffsetMm>> step_best;
            for (FrameOffsetMm const& o : offsetMoves(which == 0 ? hand : sidearm)) {
                FrameOffsetMm const h = which == 0 ? o : hand;
                FrameOffsetMm const s = which == 0 ? sidearm : o;
                if (!admissible(h, s)) continue;
                Evaluation const e = evaluate(h, s);
                if (!step_best.has_value() || e < step_best->first) step_best = {e, o};
            }
            if (!step_best.has_value() || !(step_best->first < current)) break;
            current = step_best->first;
            (which == 0 ? hand : sidearm) = step_best->second;
        }
    }
    std::fprintf(stderr, "[arm_layout] %s hand mounts: %zu violations\n", suitName(type),
                 current.count);
    return {hand, sidearm};
}

}  // namespace

I64 firingScore(suit::SuitType type, ArmLayout const& layout) {
    I64 const reach = mmOf(layout.body.upper_arm_length + layout.body.forearm_length);
    return (4 * std::abs((2 * mmOf(layout.segment_length)) - reach)) +
           (2 * l1(layout.right_shoulder, rightShoulderAnchor(type)));
}

I64 hangScore(suit::SuitType type, ArmLayout const& layout) {
    BodyLandmarks const land = bodyLandmarks(layout.body);
    double const pack_top = static_cast<double>(mmOf(land.backpack_top));
    double const pack_bottom = static_cast<double>(mmOf(land.backpack_bottom));
    double const pack_rear = static_cast<double>(mmOf(land.backpack_rear));
    double const height = static_cast<double>(mmOf(suit::describe(type).height));
    double total = 0.0;
    for (double const side : {1.0, -1.0}) {
        for (weapon::WeaponType const w : armGunSet(type, side)) {
            WeaponBoxPose const box = armLayoutHang(layout, type, w, side).gun;
            double top = -1e300;
            double bottom = 1e300;
            double rearmost = 1e300;
            for (double const sx : {-1.0, 1.0}) {
                for (double const sy : {-1.0, 1.0}) {
                    for (double const sz : {-1.0, 1.0}) {
                        Vec3<Length> const corner = box.center +
                                                    box.right * (box.half_extents.x * sx) +
                                                    box.up * (box.half_extents.y * sy) +
                                                    box.forward * (box.half_extents.z * sz);
                        double const up = corner.z.numerical_value_in(mm);
                        top = std::max(top, up);
                        bottom = std::min(bottom, up);
                        rearmost = std::min(rearmost, corner.y.numerical_value_in(mm));
                    }
                }
            }
            total += std::max(0.0, top - pack_top) + (2.0 * std::max(0.0, top - height)) +
                     std::max(0.0, pack_bottom - bottom) + (pack_rear - rearmost);
        }
    }
    return std::llround(total);
}

I64 readyScore(suit::SuitType type, ArmLayout const& layout) {
    I64 total = 0;
    for (double const side : {1.0, -1.0}) {
        for (weapon::WeaponType const w : armGunSet(type, side)) {
            for (I32 const pitch : k_arm_ready_pitches) {
                double centre_mm = 0.0;
                double effector_mm = 0.0;
                ArmReadyPose previous = armLayoutReady(layout, type, w, side, pitch, 0.0);
                for (int k = 1; k <= 100; ++k) {
                    ArmReadyPose const pose = armLayoutReady(layout, type, w, side, pitch,
                                                             static_cast<double>(k) / 100.0);
                    centre_mm +=
                        magnitude(pose.gun.center - previous.gun.center).numerical_value_in(mm);
                    effector_mm +=
                        magnitude(pose.joint[2] - previous.joint[2]).numerical_value_in(mm);
                    previous = pose;
                }
                total += std::llround(centre_mm) + std::llround(effector_mm);
            }
        }
    }
    return total;
}

namespace {

/// \brief `v` rounded to the nearest multiple of 10 mm, half away from zero.
MilliMeterI32 roundedTen(double v_mm) {
    return static_cast<I32>(std::round(v_mm / 10.0) * 10.0) * mm;
}

/// \brief The six components of a ready via in descent order.
std::array<MilliMeterI32*, 6> readyComponents(ArmReadyPath& ready) {
    return {&ready.via_level.right, &ready.via_level.forward, &ready.via_level.up,
            &ready.via_pitch.right, &ready.via_pitch.forward, &ready.via_pitch.up};
}

/// \brief Whether `ready` keeps `ArmReadyPath`'s ranges.
bool readyAdmissible(ArmReadyPath const& ready) {
    auto const within = [](MilliMeterI32 v) {
        return std::abs(mmOf(v)) <= k_arm_ready_via_limit_mm;
    };
    auto const angle_within = [](DegreeI32 v, I64 low, I64 high) {
        I64 const value = v.numerical_value_in(deg);
        return low <= value && value <= high;
    };
    I64 const up = mmOf(ready.via_level.up);
    return within(ready.via_level.right) && within(ready.via_level.forward) && up >= 0 &&
           up <= k_arm_ready_via_height_limit_mm && within(ready.via_pitch.right) &&
           within(ready.via_pitch.forward) && within(ready.via_pitch.up) &&
           angle_within(ready.via_hint.polar, 0, 180) &&
           angle_within(ready.via_hint.azimuth, -180, 180) &&
           angle_within(ready.large_via_hint.polar, 0, 180) &&
           angle_within(ready.large_via_hint.azimuth, -180, 180);
}

/// \brief The via hint angles of `ready` in descent order: `via_hint` polar and azimuth, then
///   `large_via_hint` polar and azimuth.
std::array<DegreeI32*, 4> readyHintComponents(ArmReadyPath& ready) {
    return {&ready.via_hint.polar, &ready.via_hint.azimuth, &ready.large_via_hint.polar,
            &ready.large_via_hint.azimuth};
}

/// \brief The ready descent of Design §4 from `start` on `base`.
ArmReadySearchResult readyDescent(suit::SuitType type, ArmLayout const& base,
                                  ArmReadyPath const& start, std::size_t start_index) {
    ArmLayout layout = base;
    layout.ready = start;
    Evaluation current{armReadyViolations(layout, type).size(), readyScore(type, layout)};
    std::fprintf(stderr, "[arm_layout] %s ready start s%zu: %zu violations, score %lld\n",
                 suitName(type), start_index + 1, current.count,
                 static_cast<long long>(current.score));
    while (true) {
        std::vector<ArmReadyPath> candidates;
        for (std::size_t component = 0; component < 6; ++component) {
            for (int const step : {10, 20, 40, 80}) {
                for (int const sign : {-1, 1}) {
                    ArmReadyPath candidate = layout.ready;
                    *readyComponents(candidate)[component] += (sign * step) * mm;
                    if (readyAdmissible(candidate)) candidates.push_back(candidate);
                }
            }
        }
        std::size_t const hint_components = suit::describe(type).capacity.large > 0 ? 4 : 2;
        for (std::size_t component = 0; component < hint_components; ++component) {
            for (int const step : {5, 15}) {
                for (int const sign : {-1, 1}) {
                    ArmReadyPath candidate = layout.ready;
                    *readyHintComponents(candidate)[component] += (sign * step) * deg;
                    if (readyAdmissible(candidate)) candidates.push_back(candidate);
                }
            }
        }
        std::vector<std::optional<Evaluation>> evaluations(candidates.size());
        std::atomic<std::size_t> next{0};
        auto const work = [&] {
            for (std::size_t i = next++; i < candidates.size(); i = next++) {
                ArmLayout trial = layout;
                trial.ready = candidates[i];
                std::size_t const count = armReadyViolationCount(trial, type, current.count);
                if (count > current.count) continue;
                evaluations[i] = Evaluation{count, readyScore(type, trial)};
            }
        };
        std::vector<std::thread> workers;
        unsigned const threads = std::max(1U, std::thread::hardware_concurrency());
        for (unsigned t = 0; t < threads; ++t) workers.emplace_back(work);
        for (std::thread& worker : workers) worker.join();
        std::optional<std::pair<Evaluation, ArmReadyPath>> best;
        for (std::size_t i = 0; i < candidates.size(); ++i) {
            if (!evaluations[i].has_value()) continue;
            if (!best.has_value() || *evaluations[i] < best->first) {
                best = std::pair{*evaluations[i], candidates[i]};
            }
        }
        if (!best.has_value() || !(best->first < current)) break;
        current = best->first;
        layout.ready = best->second;
        std::fprintf(
            stderr,
            "[arm_layout] %s ready s%zu: level (%lld, %lld, %lld) pitch (%lld, %lld, "
            "%lld) hint (%lld, %lld) large hint (%lld, %lld): %zu violations, score "
            "%lld\n",
            suitName(type), start_index + 1,
            static_cast<long long>(mmOf(layout.ready.via_level.right)),
            static_cast<long long>(mmOf(layout.ready.via_level.forward)),
            static_cast<long long>(mmOf(layout.ready.via_level.up)),
            static_cast<long long>(mmOf(layout.ready.via_pitch.right)),
            static_cast<long long>(mmOf(layout.ready.via_pitch.forward)),
            static_cast<long long>(mmOf(layout.ready.via_pitch.up)),
            static_cast<long long>(layout.ready.via_hint.polar.numerical_value_in(deg)),
            static_cast<long long>(layout.ready.via_hint.azimuth.numerical_value_in(deg)),
            static_cast<long long>(layout.ready.large_via_hint.polar.numerical_value_in(deg)),
            static_cast<long long>(layout.ready.large_via_hint.azimuth.numerical_value_in(deg)),
            current.count, static_cast<long long>(current.score));
    }
    return ArmReadySearchResult{
        .ready = layout.ready, .violations = current.count, .score_r = current.score};
}

}  // namespace

ArmReadySearchResult searchArmReady(suit::SuitType type) {
    ArmLayout const base = suitArmLayout(type);
    double const height_mm = static_cast<double>(mmOf(suit::describe(type).height));
    weapon::WeaponType const first = armGunSet(type, 1.0).front();
    ArmReadyPose const hang = armLayoutReady(base, type, first, 1.0, 0.0, 0.0);
    ArmReadyPose const drawn = armLayoutReady(base, type, first, 1.0, 0.0, 1.0);
    WeaponPart const rail = *weaponRail(first, weapon::WeaponCategoryType::k_arm);
    Vec3<Length> const middle =
        (hang.joint[2] + railClawAnchor(drawn.gun, rail, drawn.slide)) * 0.5;
    FrameOffsetMm const shoulder = firingOffset(type, FiringMount::k_right_shoulder);
    double const shoulder_right = static_cast<double>(mmOf(shoulder.right));
    double const root_right = static_cast<double>(mmOf(base.root.right));
    double const root_forward = static_cast<double>(mmOf(base.root.forward));
    ArmFireHint const fire_hint = suitGeometry(type).arm.fire_hint;
    ArmFireHint const outward{.polar = 90 * deg, .azimuth = 90 * deg};
    auto const level = [](double right, double forward, double up, ArmFireHint hint) {
        return ArmReadyPath{.via_level = {.right = roundedTen(right),
                                          .forward = roundedTen(forward),
                                          .up = roundedTen(up)},
                            .via_pitch = {},
                            .via_hint = hint,
                            .large_via_hint = hint};
    };
    std::vector<ArmReadyPath> starts;
    for (ArmFireHint const hint : {fire_hint, outward}) {
        starts.push_back(level(middle.x.numerical_value_in(mm), middle.y.numerical_value_in(mm),
                               height_mm, hint));
        starts.push_back(level(shoulder_right, root_forward, height_mm + 100.0, hint));
        starts.push_back(level(root_right, root_forward, height_mm + 200.0, hint));
        starts.push_back(level(shoulder_right, 0.0, height_mm, hint));
    }
    std::optional<ArmReadySearchResult> best;
    for (std::size_t i = 0; i < starts.size(); ++i) {
        ArmReadySearchResult const result = readyDescent(type, base, starts[i], i);
        if (!best.has_value() || std::tie(result.violations, result.score_r) <
                                     std::tie(best->violations, best->score_r)) {
            best = result;
        }
    }
    return *best;
}

ArmSearchResult searchArmLayout(suit::SuitType type) {
    std::optional<Firing> previous;
    if (std::optional<suit::SuitType> const before = previousSuit(type)) {
        previous = searchArmLayout(*before).firing;
    }
    std::optional<FrameOffsetMm> const floor =
        previous.has_value()
            ? std::optional{(*previous)[toUnderlying(FiringMount::k_right_shoulder)]}
            : std::nullopt;
    ArmLayout row = suitArmLayout(type);
    row.body.backpack_top_half_right = k_reference_backpack_top_half_right[toUnderlying(type)];
    row.root = derivedArmRoot(row.body, 0 * mm);
    std::optional<ArmCandidate> best;
    if (suit::describe(type).capacity.large > 0) {
        std::span<ThrusterGeometry const> const orbs = suitThrusters(type);
        MilliMeterI32 shoulder_right{};
        for (ThrusterGeometry const& orb : orbs) {
            if (orb.role == ThrusterRole::k_shoulder && orb.side == ThrusterSide::k_right) {
                shoulder_right = orb.center.right;
            }
        }
        I64 const g0 = ((mmOf(shoulder_right) + 5) / 10) * 5;
        for (I64 const offset : {0, -10, 10, -20, 20, -40, 40}) {
            I64 const g = g0 + offset;
            ArmLayout base = row;
            MilliMeterI32 const root_right = static_cast<I32>(g) * mm;
            base.body.backpack_top_half_right = std::max(row.body.backpack_top_half_right,
                                                         root_right + k_utility_arm_segment_radius);
            std::size_t const fields =
                thrusterFieldViolations(buildBody(base.body), orbs, k_pack_check_flame_mm).size();
            std::fprintf(stderr, "[arm_layout] %s root %lld mm, pack top %lld mm: %zu fields\n",
                         suitName(type), static_cast<long long>(g),
                         static_cast<long long>(mmOf(base.body.backpack_top_half_right)), fields);
            if (fields != 0) continue;
            base.root = derivedArmRoot(base.body, root_right);
            ArmCandidate const candidate = searchArm(type, base, floor, 2 * std::abs(g - g0));
            std::fprintf(stderr, "[arm_layout] %s root %lld mm: %zu violations, cost %lld\n",
                         suitName(type), static_cast<long long>(g), candidate.violations,
                         static_cast<long long>(candidate.cost));
            if (!best.has_value() || std::tie(candidate.violations, candidate.cost) <
                                         std::tie(best->violations, best->cost)) {
                best = candidate;
            }
        }
        if (!best.has_value()) {
            std::fprintf(stderr, "[arm_layout] %s: no admissible root candidate\n", suitName(type));
            best = searchArm(type, row, floor, 0);
        }
    } else {
        best = searchArm(type, row, floor, 0);
    }
    ArmLayout const& layout = best->layout;
    auto const [hand, sidearm] = handMounts(type, layout.body, previous);
    ArmSearchResult result{};
    result.layout = layout;
    result.firing = suitGeometry(type).firing;
    result.firing[toUnderlying(FiringMount::k_throw)] = FrameOffsetMm{};
    result.firing[toUnderlying(FiringMount::k_hand)] = hand;
    result.firing[toUnderlying(FiringMount::k_sidearm)] = sidearm;
    result.firing[toUnderlying(FiringMount::k_right_shoulder)] = layout.right_shoulder;
    if (suit::describe(type).capacity.large > 0) {
        result.firing[toUnderlying(FiringMount::k_left_shoulder)] =
            mirroredAcrossRight(layout.right_shoulder);
    }
    result.firing_violations = armFiringViolations(layout, type).size();
    result.hang_violations = armHangViolations(layout, type).size();
    result.idle_violations = idleTiltViolations(layout, type).size();
    result.hand_violations = handMountViolations(type, layout.body, hand, sidearm).size();
    result.score_f = firingScore(type, layout);
    result.score_h = hangScore(type, layout);
    return result;
}

}  // namespace unbound::tools
