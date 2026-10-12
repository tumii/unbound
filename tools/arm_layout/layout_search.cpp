#include "tools/arm_layout/layout_search.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <map>
#include <mutex>
#include <optional>
#include <span>
#include <thread>
#include <tuple>
#include <utility>
#include <vector>

#include "src/unbound/animation/arm_layout.hpp"
#include "src/unbound/animation/body_pose.hpp"
#include "src/unbound/animation/held_arm_model.hpp"
#include "src/unbound/animation/human_arm_pose.hpp"
#include "src/unbound/animation/joint_limits.hpp"
#include "src/unbound/animation/skeleton_frame.hpp"
#include "src/unbound/animation/thruster_layout_check.hpp"
#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"

namespace unbound::tools {
namespace {

using Firing = std::array<FrameOffsetMm, static_cast<std::size_t>(FiringMount::k_count)>;

/// \brief The hang grid's engineering cap on scanned candidates.
constexpr std::size_t k_hang_candidate_cap = 200000;

/// \brief How far (mm) behind the neck's back the root start is sought at most (engineering bound
///   of the start grid; the yoke's back face lies well within it on every row).
constexpr I32 k_root_start_depth_mm = 400;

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

/// \brief The suit before `type` (light before medium before heavy), if any.
std::optional<suit::SuitType> previousSuit(suit::SuitType type) {
    if (type == suit::SuitType::k_medium) return suit::SuitType::k_light;
    if (type == suit::SuitType::k_heavy) return suit::SuitType::k_medium;
    return std::nullopt;
}

/// \brief The previous suit's row's firing offset at `mount`, if `type` has a previous suit.
std::optional<FrameOffsetMm> previousRowOffset(suit::SuitType type, FiringMount mount) {
    std::optional<suit::SuitType> const before = previousSuit(type);
    if (!before.has_value()) return std::nullopt;
    return firingOffset(*before, mount);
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

/// \brief `f(i)` for every `i` in `[0, n)`, evaluated in parallel threads, in index order.
template <typename T, typename F>
std::vector<T> parallelMap(std::size_t n, F const& f) {
    std::vector<T> results(n);
    std::atomic<std::size_t> next{0};
    auto const work = [&] {
        for (std::size_t i = next++; i < n; i = next++) results[i] = f(i);
    };
    unsigned const threads = std::max(1U, std::thread::hardware_concurrency());
    std::vector<std::thread> workers;
    for (unsigned t = 0; t < threads; ++t) workers.emplace_back(work);
    for (std::thread& worker : workers) worker.join();
    return results;
}

/// \brief The number of entries of `violations` with `armViolationAsserted`.
std::size_t assertedCount(std::vector<ArmViolation> const& violations) {
    return static_cast<std::size_t>(
        std::count_if(violations.begin(), violations.end(), armViolationAsserted));
}

/// \brief The number of entries of `violations` of `armReadyViolations(·, type)` with
///   `armReadyViolationAsserted`.
std::size_t readyAssertedCount(suit::SuitType type, std::vector<ArmViolation> const& violations) {
    return static_cast<std::size_t>(std::count_if(
        violations.begin(), violations.end(),
        [type](ArmViolation const& v) { return armReadyViolationAsserted(type, v); }));
}

/// \brief The component moves: each of right, forward, up by -5, +5, -10, +10, -20, +20, -40, +40
///   mm (the steps of `steps`).
std::vector<FrameOffsetMm> offsetMoves(FrameOffsetMm o, std::initializer_list<int> steps,
                                       int components) {
    std::vector<FrameOffsetMm> moves;
    for (int component = 0; component < components; ++component) {
        for (int const step : steps) {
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

/// \brief The root moves of the firing descent: forward, up, then (with a large carrier) right,
///   each by -5, +5, -10, +10, -20, +20 mm.
std::vector<FrameOffsetMm> rootMoves(FrameOffsetMm o, bool large) {
    std::vector<FrameOffsetMm> moves;
    for (int component = 0; component < (large ? 3 : 2); ++component) {
        for (int const step : {5, 10, 20}) {
            for (int const sign : {-1, 1}) {
                FrameOffsetMm m = o;
                MilliMeterI32 const d = (sign * step) * mm;
                if (component == 0) m.forward += d;
                if (component == 1) m.up += d;
                if (component == 2) m.right += d;
                moves.push_back(m);
            }
        }
    }
    return moves;
}

/// \brief The firing descent's state.
struct FiringState {
    FrameOffsetMm root;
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

/// \brief `layout` with the firing descent state `s` (root, right shoulder, hint) in place.
ArmLayout withState(ArmLayout layout, FiringState const& s) {
    layout.root = s.root;
    layout.right_shoulder = s.right_shoulder;
    layout.fire_hint = s.hint;
    return layout;
}

/// \brief The admissible roots of the firing descent of `type`, memoised (the flame check is the
///   expensive part).
class RootAdmissibility {
   public:
    /// \brief For suit `type`.
    explicit RootAdmissibility(suit::SuitType type) : m_type(type) {}

    /// \brief Whether `root` is admissible: `armRootStartAdmissible` and no socket flame hit.
    bool operator()(FrameOffsetMm root) {
        auto const key = std::tuple{mmOf(root.right), mmOf(root.forward), mmOf(root.up)};
        auto const found = m_known.find(key);
        if (found != m_known.end()) return found->second;
        bool const admissible =
            armRootStartAdmissible(m_type, root) && armSocketFlameHits(m_type, root) == 0;
        m_known.emplace(key, admissible);
        return admissible;
    }

   private:
    suit::SuitType m_type;
    std::map<std::tuple<I64, I64, I64>, bool> m_known;
};

/// \brief Stage 1: the root and firing descent from the four starts on `base`.
FiringState firingDescent(suit::SuitType type, ArmLayout const& base) {
    FrameOffsetMm const anchor = rightShoulderAnchor(type);
    std::optional<FrameOffsetMm> const floor =
        previousRowOffset(type, FiringMount::k_right_shoulder);
    I64 const radius = mmOf(suit::describe(type).radius);
    bool const large = suit::describe(type).capacity.large > 0;
    RootAdmissibility root_ok(type);
    auto const shoulder_ok = [&](FiringState const& s) {
        FrameOffsetMm const o = s.right_shoulder;
        I32 const polar = s.hint.polar.numerical_value_in(deg);
        I32 const azimuth = s.hint.azimuth.numerical_value_in(deg);
        return o.up > 0 * mm && o.forward > 0 * mm && magnitudeOf(o.right) < radius &&
               std::abs(mmOf(o.right - anchor.right)) <= k_firing_window_mm &&
               std::abs(mmOf(o.forward - anchor.forward)) <= k_firing_window_mm &&
               std::abs(mmOf(o.up - anchor.up)) <= k_firing_window_mm && grows(o, floor) &&
               polar >= 0 && polar <= 180 && azimuth >= -180 && azimuth <= 180;
    };
    auto const evaluate = [&](FiringState const& s) {
        ArmLayout const layout = withState(base, s);
        return Evaluation{assertedCount(armFiringViolations(layout, type)),
                          firingScore(type, layout)};
    };
    std::vector<ArmFireHint> starts = {ArmFireHint{.polar = 45 * deg, .azimuth = 90 * deg},
                                       ArmFireHint{.polar = 0 * deg, .azimuth = 0 * deg},
                                       ArmFireHint{.polar = 90 * deg, .azimuth = 90 * deg},
                                       ArmFireHint{.polar = 45 * deg, .azimuth = 0 * deg}};
    for (I32 polar = 0; polar <= 180; polar += k_hint_start_grid_deg) {
        for (I32 azimuth = -180; azimuth < 180; azimuth += k_hint_start_grid_deg) {
            starts.push_back(ArmFireHint{.polar = polar * deg, .azimuth = azimuth * deg});
        }
    }
    std::optional<std::pair<Evaluation, FiringState>> best;
    for (std::size_t start = 0; start < starts.size(); ++start) {
        FiringState state{.root = armRootStart(type),
                          .right_shoulder = raisedTo(anchor, floor),
                          .hint = starts[start]};
        Evaluation current = evaluate(state);
        for (;;) {
            std::vector<FiringState> moves;
            for (FrameOffsetMm const& r : rootMoves(state.root, large)) {
                FiringState m = state;
                m.root = r;
                moves.push_back(m);
            }
            for (FrameOffsetMm const& o : offsetMoves(state.right_shoulder, {5, 10, 20, 40}, 3)) {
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
            std::vector<FiringState> admissible;
            for (FiringState const& m : moves) {
                if (shoulder_ok(m) && root_ok(m.root)) admissible.push_back(m);
            }
            std::vector<Evaluation> const evaluations = parallelMap<Evaluation>(
                admissible.size(), [&](std::size_t i) { return evaluate(admissible[i]); });
            std::optional<std::size_t> step_best;
            for (std::size_t i = 0; i < admissible.size(); ++i) {
                if (!step_best.has_value() || evaluations[i] < evaluations[*step_best]) {
                    step_best = i;
                }
            }
            if (!step_best.has_value() || !(evaluations[*step_best] < current)) break;
            current = evaluations[*step_best];
            state = admissible[*step_best];
        }
        std::fprintf(stderr,
                     "[arm_layout] %s l %lld start %zu: root (%lld, %lld, %lld), hint (%d, %d), "
                     "right shoulder (%lld, %lld, %lld): %zu asserted, score %lld\n",
                     suitName(type), static_cast<long long>(mmOf(base.segment_length)), start + 1,
                     static_cast<long long>(mmOf(state.root.right)),
                     static_cast<long long>(mmOf(state.root.forward)),
                     static_cast<long long>(mmOf(state.root.up)),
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

/// \brief Whether `kind` with `obstacle` is one of the hang grid's arm-alone kinds.
bool isArmAlone(ArmViolationKind kind, std::size_t obstacle) {
    return kind == ArmViolationKind::k_arm_body || kind == ArmViolationKind::k_arm_head ||
           kind == ArmViolationKind::k_arm_orb || kind == ArmViolationKind::k_arm_stow ||
           kind == ArmViolationKind::k_silhouette ||
           (kind == ArmViolationKind::k_view && obstacle == 0);
}

/// \brief Stage 2: the first `k_hang_ready_tries` clear hangs on `base` (its `l` fixed).
std::vector<ArmHang> hangGrid(suit::SuitType type, ArmLayout const& base) {
    std::vector<std::pair<I32, I32>> pairs;
    for (I32 a1 = 0; a1 <= 180; a1 += 5) {
        for (I32 a2 = 0; a2 <= 180; a2 += 5) pairs.emplace_back(a1, a2);
    }
    std::vector<char> const clear = parallelMap<char>(pairs.size(), [&](std::size_t i) {
        ArmLayout layout = base;
        layout.hang = ArmHang{.segment1_back = pairs[i].first * deg,
                              .segment2_back = pairs[i].second * deg,
                              .rear_drop = 0 * mm};
        std::vector<ArmViolation> const violations = armHangViolations(layout, type);
        return static_cast<char>(
            std::none_of(violations.begin(), violations.end(),
                         [](ArmViolation const& v) { return isArmAlone(v.kind, v.obstacle); }));
    });
    struct Candidate {
        I64 score;
        I32 a1;
        I32 a2;
        I32 drop;
    };
    std::vector<std::pair<I32, I32>> clear_pairs;
    for (std::size_t i = 0; i < pairs.size(); ++i) {
        if (clear[i] != 0) clear_pairs.push_back(pairs[i]);
    }
    std::vector<std::vector<Candidate>> const per_pair =
        parallelMap<std::vector<Candidate>>(clear_pairs.size(), [&](std::size_t i) {
            std::vector<Candidate> out;
            ArmLayout layout = base;
            for (I32 drop = -200; drop <= 1000; drop += 10) {
                layout.hang = ArmHang{.segment1_back = clear_pairs[i].first * deg,
                                      .segment2_back = clear_pairs[i].second * deg,
                                      .rear_drop = drop * mm};
                out.push_back(
                    {hangScore(type, layout), clear_pairs[i].first, clear_pairs[i].second, drop});
            }
            return out;
        });
    std::vector<Candidate> candidates;
    for (std::vector<Candidate> const& c : per_pair) {
        candidates.insert(candidates.end(), c.begin(), c.end());
    }
    std::sort(candidates.begin(), candidates.end(), [](Candidate const& a, Candidate const& b) {
        return std::tie(a.score, a.a1, a.a2, a.drop) < std::tie(b.score, b.a1, b.a2, b.drop);
    });
    std::size_t const limit = std::min(candidates.size(), k_hang_candidate_cap);
    std::size_t const chunk = 4 * std::max(1U, std::thread::hardware_concurrency());
    std::vector<ArmHang> kept;
    for (std::size_t begin = 0; begin < limit && kept.size() < k_hang_ready_tries; begin += chunk) {
        std::size_t const end = std::min(limit, begin + chunk);
        std::vector<char> const ok = parallelMap<char>(end - begin, [&](std::size_t i) {
            Candidate const& c = candidates[begin + i];
            ArmLayout layout = base;
            layout.hang = ArmHang{
                .segment1_back = c.a1 * deg, .segment2_back = c.a2 * deg, .rear_drop = c.drop * mm};
            return static_cast<char>(armHangViolations(layout, type).empty());
        });
        for (std::size_t i = 0; i < ok.size() && kept.size() < k_hang_ready_tries; ++i) {
            if (ok[i] == 0) continue;
            Candidate const& c = candidates[begin + i];
            kept.push_back(ArmHang{.segment1_back = c.a1 * deg,
                                   .segment2_back = c.a2 * deg,
                                   .rear_drop = c.drop * mm});
        }
    }
    std::fprintf(stderr,
                 "[arm_layout] %s l %lld hang: %zu arm-clear pairs, %zu candidates, %zu kept\n",
                 suitName(type), static_cast<long long>(mmOf(base.segment_length)),
                 clear_pairs.size(), candidates.size(), kept.size());
    return kept;
}

/// \brief Stage 3: the smallest multiple of 5 in [0, 90] with no idle violation on `base`, if any.
std::optional<DegreeI32> idleTilt(suit::SuitType type, ArmLayout base) {
    for (I32 tilt = 0; tilt <= 90; tilt += 5) {
        base.idle_tilt_back = tilt * deg;
        if (idleTiltViolations(base, type).empty()) return tilt * deg;
    }
    return std::nullopt;
}

/// \brief The hand-mount descent.
std::pair<FrameOffsetMm, FrameOffsetMm> handMounts(suit::SuitType type) {
    BodyProportions const& body = suitGeometry(type).body_proportions;
    FrameOffsetMm const row_hand = firingOffset(type, FiringMount::k_hand);
    FrameOffsetMm const row_sidearm = firingOffset(type, FiringMount::k_sidearm);
    I64 const radius = mmOf(suit::describe(type).radius);
    std::optional<FrameOffsetMm> const hand_floor = previousRowOffset(type, FiringMount::k_hand);
    std::optional<FrameOffsetMm> const sidearm_floor =
        previousRowOffset(type, FiringMount::k_sidearm);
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
            for (FrameOffsetMm const& o :
                 offsetMoves(which == 0 ? hand : sidearm, {5, 10, 20, 40}, 3)) {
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

/// \brief The ready descent from `start` on `base`.
ArmReadySearchResult readyDescent(suit::SuitType type, ArmLayout const& base,
                                  ArmReadyPath const& start, std::size_t start_index) {
    ArmLayout layout = base;
    layout.ready = start;
    Evaluation current{readyAssertedCount(type, armReadyViolations(layout, type)),
                       readyScore(type, layout)};
    std::fprintf(stderr, "[arm_layout] %s ready start s%zu: %zu asserted, score %lld\n",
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
        std::vector<std::optional<Evaluation>> const evaluations =
            parallelMap<std::optional<Evaluation>>(
                candidates.size(), [&](std::size_t i) -> std::optional<Evaluation> {
                    ArmLayout trial = layout;
                    trial.ready = candidates[i];
                    std::size_t const count = armReadyViolationCount(trial, type, current.count);
                    if (count > current.count) return std::nullopt;
                    return Evaluation{count, readyScore(type, trial)};
                });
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
    }
    std::fprintf(
        stderr,
        "[arm_layout] %s ready s%zu: level (%lld, %lld, %lld) pitch (%lld, %lld, %lld) hint "
        "(%lld, %lld) large hint (%lld, %lld): %zu asserted, score %lld\n",
        suitName(type), start_index + 1, static_cast<long long>(mmOf(layout.ready.via_level.right)),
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
    return ArmReadySearchResult{
        .ready = layout.ready, .violations = current.count, .score_r = current.score};
}

/// \brief The result of `layout` for `type`: the firing offsets with the hand mounts `hand`,
///   `sidearm`, `found`, the recounts and the scores.
ArmSearchResult resultOf(suit::SuitType type, ArmLayout const& layout, bool found,
                         FrameOffsetMm hand, FrameOffsetMm sidearm) {
    ArmSearchResult result{};
    result.layout = layout;
    result.found = found;
    result.firing = suitGeometry(type).firing;
    result.firing[toUnderlying(FiringMount::k_throw)] = FrameOffsetMm{};
    result.firing[toUnderlying(FiringMount::k_hand)] = hand;
    result.firing[toUnderlying(FiringMount::k_sidearm)] = sidearm;
    result.firing[toUnderlying(FiringMount::k_right_shoulder)] = layout.right_shoulder;
    if (suit::describe(type).capacity.large > 0) {
        result.firing[toUnderlying(FiringMount::k_left_shoulder)] =
            mirroredAcrossRight(layout.right_shoulder);
    }
    std::vector<ArmViolation> const firing = armFiringViolations(layout, type);
    std::vector<ArmViolation> const ready = armReadyViolations(layout, type);
    result.firing_asserted = assertedCount(firing);
    result.firing_total = firing.size();
    result.hang_violations = armHangViolations(layout, type).size();
    result.idle_violations = idleTiltViolations(layout, type).size();
    result.ready_asserted = readyAssertedCount(type, ready);
    result.ready_total = ready.size();
    result.hand_violations =
        handMountViolations(type, suitGeometry(type).body_proportions, hand, sidearm).size();
    result.score_f = firingScore(type, layout);
    result.score_h = hangScore(type, layout);
    result.score_r = readyScore(type, layout);
    return result;
}

/// \brief `v` rounded down to a multiple of 5.
I64 floorFive(I64 v) { return v >= 0 ? (v / 5) * 5 : -(((-v) + 4) / 5) * 5; }

/// \brief The first root `armRootStart` tries at `right`: the largest `up` and `forward` the
///   constexpr root rules allow, rounded down to multiples of 5 mm.
FrameOffsetMm firstRootCandidate(suit::SuitType type, I64 right) {
    BodyProportions const& p = suitGeometry(type).body_proportions;
    I64 const r = mmOf(k_utility_arm_segment_radius);
    I64 const top = mmOf(p.yoke_bottom_up + (2 * p.yoke_half.up) + (p.inflation / 2)) + r;
    I64 const behind = -mmOf(p.neck_radius + (p.inflation / 2)) - r;
    return {.right = static_cast<I32>(right) * mm,
            .forward = static_cast<I32>(floorFive(behind)) * mm,
            .up = static_cast<I32>(floorFive(top)) * mm};
}

/// \brief The admissible start root of `type` with the largest `up`, then the largest `forward`,
///   at `right`, if any.
std::optional<FrameOffsetMm> startAt(suit::SuitType type, I64 right) {
    FrameOffsetMm const first = firstRootCandidate(type, right);
    I64 const shoulder = mmOf(suitGeometry(type).body_proportions.shoulder_up);
    for (I64 up = mmOf(first.up); up >= shoulder; up -= 5) {
        for (I64 forward = mmOf(first.forward);
             forward >= mmOf(first.forward) - k_root_start_depth_mm; forward -= 5) {
            FrameOffsetMm const root{.right = first.right,
                                     .forward = static_cast<I32>(forward) * mm,
                                     .up = static_cast<I32>(up) * mm};
            if (armRootStartAdmissible(type, root)) return root;
        }
    }
    return std::nullopt;
}

/// \brief `armRootStart(type)`, computed.
FrameOffsetMm computeRootStart(suit::SuitType type) {
    if (suit::describe(type).capacity.large == 0) {
        if (std::optional<FrameOffsetMm> const root = startAt(type, 0)) return *root;
        std::fprintf(stderr, "[arm_layout] %s: no admissible root\n", suitName(type));
        return firstRootCandidate(type, 0);
    }
    I64 const start = k_heavy_root_right_start_mm;
    I64 const radius = mmOf(suit::describe(type).radius);
    for (I64 offset = 0; start - offset > 0 || start + offset <= radius; offset += 5) {
        std::vector<I64> const rights = offset == 0
                                            ? std::vector<I64>{start}
                                            : std::vector<I64>{start - offset, start + offset};
        for (I64 const right : rights) {
            if (right <= 0 || right > radius) continue;
            if (std::optional<FrameOffsetMm> const root = startAt(type, right)) return *root;
        }
    }
    std::fprintf(stderr, "[arm_layout] %s: no admissible root\n", suitName(type));
    return firstRootCandidate(type, start);
}

}  // namespace

bool armRootStartAdmissible(suit::SuitType type, FrameOffsetMm root) {
    if (!armRootRelationsHold(suitGeometry(type).body_proportions, suit::describe(type).capacity,
                              root)) {
        return false;
    }
    ArmLayout layout = suitArmLayout(type);
    layout.root = root;
    if (!armRootViolations(layout, type).empty()) return false;
    double const keep = static_cast<double>(k_utility_arm_segment_radius.numerical_value_in(mm)) +
                        k_arm_head_margin_mm;
    bool const large = suit::describe(type).capacity.large > 0;
    BodyLandmarks const land = bodyLandmarks(suitGeometry(type).body_proportions);
    double const head_sphere = static_cast<double>(land.head_reach.numerical_value_in(mm)) + keep;
    for (I32 const pitch : k_arm_layout_pitches) {
        PlayerState const state = armLayoutState(type, pitch);
        SkeletonPose const torso = armLayoutTorso(type, pitch);
        BodyPartPoses const poses = bodyPartPosesOn(state, torso);
        Vec3<Length> const head_center = restPointOn(type, torso, Bone::k_head, land.head_center);
        for (double const side : {1.0, -1.0}) {
            if (side < 0.0 && !large) continue;
            Vec3<Length> const at = restPointOn(type, torso, Bone::k_chest,
                                                side > 0.0 ? root : mirroredAcrossRight(root));
            if (magnitude(at - head_center).numerical_value_in(mm) < head_sphere) return false;
            for (std::size_t i = 0; i < poses.count; ++i) {
                BodyPartKind const kind = poses.parts[i].kind;
                if (kind != BodyPartKind::k_head && kind != BodyPartKind::k_jaw) continue;
                if (posedBodyPartOutsideMm(state, BodyLayer::k_drawn, poses.parts[i], at) < keep) {
                    return false;
                }
            }
        }
    }
    return true;
}

FrameOffsetMm armRootStart(suit::SuitType type) {
    static std::array<std::once_flag, 3> once;
    static std::array<FrameOffsetMm, 3> starts{};
    std::size_t const s = toUnderlying(type);
    std::call_once(once[s], [type, s] { starts[s] = computeRootStart(type); });
    return starts[s];
}

I64 firingScore(suit::SuitType type, ArmLayout const& layout) {
    return (2 * l1(layout.right_shoulder, rightShoulderAnchor(type))) +
           l1(layout.root, armRootStart(type));
}

I64 hangScore(suit::SuitType type, ArmLayout const& layout) {
    BodyLandmarks const land = bodyLandmarks(suitGeometry(type).body_proportions);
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

ArmReadySearchResult searchArmReady(suit::SuitType type, ArmLayout const& base) {
    double const height_mm = static_cast<double>(mmOf(suit::describe(type).height));
    weapon::WeaponType const first = armGunSet(type, 1.0).front();
    ArmReadyPose const hang = armLayoutReady(base, type, first, 1.0, 0.0, 0.0);
    ArmReadyPose const drawn = armLayoutReady(base, type, first, 1.0, 0.0, 1.0);
    WeaponPart const rail = *weaponRail(first, weapon::WeaponCategoryType::k_arm);
    Vec3<Length> const middle =
        (hang.joint[2] + railClawAnchor(drawn.gun, rail, drawn.slide)) * 0.5;
    double const shoulder_right = static_cast<double>(mmOf(base.right_shoulder.right));
    double const root_right = static_cast<double>(mmOf(base.root.right));
    double const root_forward = static_cast<double>(mmOf(base.root.forward));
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
    for (ArmFireHint const hint : {base.fire_hint, outward}) {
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

ArmSearchResult searchArmLayoutAt(suit::SuitType type, MilliMeterI32 l) {
    ArmLayout layout = suitArmLayout(type);
    layout.segment_length = l;
    layout.root = armRootStart(type);
    layout.right_shoulder = rightShoulderAnchor(type);
    auto const finish = [&](bool found) {
        auto const [hand, sidearm] = handMounts(type);
        return resultOf(type, layout, found, hand, sidearm);
    };
    FiringState const firing = firingDescent(type, layout);
    layout = withState(layout, firing);
    if (assertedCount(armFiringViolations(layout, type)) != 0) return finish(false);
    std::vector<ArmHang> const hangs = hangGrid(type, layout);
    if (hangs.empty()) return finish(false);
    std::vector<ArmLayout> tilted;
    for (ArmHang const& hang : hangs) {
        ArmLayout candidate = layout;
        candidate.hang = hang;
        if (std::optional<DegreeI32> const tilt = idleTilt(type, candidate)) {
            candidate.idle_tilt_back = *tilt;
            tilted.push_back(candidate);
        }
    }
    std::fprintf(stderr, "[arm_layout] %s l %lld idle: %zu of %zu hangs keep a tilt\n",
                 suitName(type), static_cast<long long>(mmOf(l)), tilted.size(), hangs.size());
    if (tilted.empty()) {
        layout.hang = hangs.front();
        return finish(false);
    }
    std::optional<std::pair<std::size_t, ArmLayout>> best;
    for (ArmLayout const& candidate : tilted) {
        ArmReadySearchResult const ready = searchArmReady(type, candidate);
        ArmLayout readied = candidate;
        readied.ready = ready.ready;
        std::fprintf(stderr, "[arm_layout] %s l %lld ready: %zu asserted\n", suitName(type),
                     static_cast<long long>(mmOf(l)), ready.violations);
        if (!best.has_value() || ready.violations < best->first) best = {ready.violations, readied};
        if (ready.violations == 0) break;
    }
    layout = best->second;
    return finish(best->first == 0);
}

ArmSearchResult searchArmLayout(suit::SuitType type) {
    std::optional<ArmSearchResult> best;
    for (I32 l = k_segment_length_min_mm; l <= k_segment_length_max_mm;
         l += k_segment_length_step_mm) {
        ArmSearchResult const result = searchArmLayoutAt(type, l * mm);
        std::size_t const total = result.firing_asserted + result.hang_violations +
                                  result.idle_violations + result.ready_asserted;
        std::fprintf(stderr,
                     "[arm_layout] %s l %d: found %d, firing %zu, hang %zu, idle %zu, ready %zu\n",
                     suitName(type), l, result.found ? 1 : 0, result.firing_asserted,
                     result.hang_violations, result.idle_violations, result.ready_asserted);
        if (result.found) return result;
        if (!best.has_value() || total < best->firing_asserted + best->hang_violations +
                                             best->idle_violations + best->ready_asserted) {
            best = result;
        }
    }
    return *best;
}

std::size_t rightHandViolations(JointLimitTable const& table, suit::SuitType type,
                                FrameOffsetMm hand, FrameOffsetMm sidearm) {
    HeldArmReport const report =
        heldArmReportFor(table, type, HeldCaseSet::k_full, hand, sidearm,
                         std::span<SteadyPitchEntry const>{}, std::span<GripPitchEntry const>{});
    return static_cast<std::size_t>(
        std::count_if(report.violations.begin(), report.violations.end(),
                      [](HeldArmViolation const& v) { return v.arm == BodySide::k_right; }));
}

HeldMountSearchResult searchHeldMounts(suit::SuitType type, JointLimitTable const& table,
                                       MountGrowth growth) {
    BodyProportions const& body = suitGeometry(type).body_proportions;
    FrameOffsetMm const row_hand = firingOffset(type, FiringMount::k_hand);
    FrameOffsetMm const row_sidearm = firingOffset(type, FiringMount::k_sidearm);
    I64 const radius = mmOf(suit::describe(type).radius);
    bool const kept = growth == MountGrowth::k_kept;
    std::optional<FrameOffsetMm> const hand_floor =
        kept ? previousRowOffset(type, FiringMount::k_hand) : std::nullopt;
    std::optional<FrameOffsetMm> const sidearm_floor =
        kept ? previousRowOffset(type, FiringMount::k_sidearm) : std::nullopt;
    auto const admissible = [&](FrameOffsetMm hand, FrameOffsetMm sidearm) {
        return hand.right > 0 * mm && hand.up < 0 * mm && hand.forward > 0 * mm &&
               magnitudeOf(hand.right) < radius && sidearm.right > 0 * mm && sidearm.up < 0 * mm &&
               sidearm.forward > hand.forward && magnitudeOf(sidearm.right) < radius &&
               hand.right <= row_hand.right && sidearm.right <= row_sidearm.right &&
               grows(hand, hand_floor) && grows(sidearm, sidearm_floor);
    };
    auto const distance = [&](FrameOffsetMm hand, FrameOffsetMm sidearm) {
        return l1(hand, row_hand) + l1(sidearm, row_sidearm);
    };
    struct Objective {
        std::size_t count;
        I64 right;
        I64 distance;
        bool operator<(Objective const& other) const {
            return std::tie(count, right, distance) <
                   std::tie(other.count, other.right, other.distance);
        }
    };
    auto const evaluate = [&](FrameOffsetMm hand, FrameOffsetMm sidearm) {
        std::size_t const count = handMountViolations(type, body, hand, sidearm).size() +
                                  rightHandViolations(table, type, hand, sidearm);
        return Objective{count, mmOf(hand.right) + mmOf(sidearm.right), distance(hand, sidearm)};
    };
    FrameOffsetMm hand = row_hand;
    FrameOffsetMm sidearm = row_sidearm;
    Objective current = evaluate(hand, sidearm);
    std::fprintf(stderr, "[arm_layout] %s held mounts: start %zu right-hand violations\n",
                 suitName(type), current.count);
    for (bool moved = true; moved;) {
        moved = false;
        for (int which = 0; which < 2; ++which) {
            for (;;) {
                std::optional<std::pair<Objective, FrameOffsetMm>> step_best;
                for (FrameOffsetMm const& o :
                     offsetMoves(which == 0 ? hand : sidearm, {5, 10, 20, 40}, 3)) {
                    FrameOffsetMm const h = which == 0 ? o : hand;
                    FrameOffsetMm const s = which == 0 ? sidearm : o;
                    if (!admissible(h, s)) continue;
                    Objective const e = evaluate(h, s);
                    if (!step_best.has_value() || e < step_best->first) step_best = {e, o};
                }
                if (!step_best.has_value() || !(step_best->first < current)) break;
                current = step_best->first;
                (which == 0 ? hand : sidearm) = step_best->second;
                moved = true;
                std::fprintf(stderr,
                             "[arm_layout] %s held mounts: %s (%d, %d, %d), %zu violations, "
                             "right %lld, distance %lld\n",
                             suitName(type), which == 0 ? "hand" : "sidearm",
                             static_cast<int>(mmOf(step_best->second.right)),
                             static_cast<int>(mmOf(step_best->second.forward)),
                             static_cast<int>(mmOf(step_best->second.up)), current.count,
                             static_cast<long long>(current.right),
                             static_cast<long long>(current.distance));
            }
        }
    }
    return HeldMountSearchResult{
        .hand = hand,
        .sidearm = sidearm,
        .mount_violations = handMountViolations(type, body, hand, sidearm).size(),
        .held_violations = rightHandViolations(table, type, hand, sidearm),
        .distance = distance(hand, sidearm)};
}

std::vector<GripPitchEntry> searchGripTops(suit::SuitType type, JointLimitTable const& table) {
    FrameOffsetMm const hand = firingOffset(type, FiringMount::k_hand);
    FrameOffsetMm const sidearm = firingOffset(type, FiringMount::k_sidearm);
    std::vector<weapon::WeaponType> guns;
    for (HeldArmCase const& c : heldCases(type, HeldCaseSet::k_full)) {
        if (std::find(guns.begin(), guns.end(), c.weapon) == guns.end()) guns.push_back(c.weapon);
    }
    std::sort(guns.begin(), guns.end());
    std::vector<GripPitchEntry> entries;
    for (weapon::WeaponType const w : guns) {
        entries.push_back({.suit = type, .weapon = w, .top_deg = k_grip_everywhere_deg});
    }
    auto const right_violations = [&](std::vector<GripPitchEntry> const& grip) {
        HeldArmReport const report =
            heldArmReportFor(table, type, HeldCaseSet::k_full, hand, sidearm,
                             std::span<SteadyPitchEntry const>{}, grip);
        std::vector<HeldArmViolation> right;
        for (HeldArmViolation const& v : report.violations) {
            if (v.arm == BodySide::k_right) right.push_back(v);
        }
        return right;
    };
    auto const below = [](double p) {
        auto const it = std::find_if(k_arm_layout_pitches.rbegin(), k_arm_layout_pitches.rend(),
                                     [&](I32 g) { return g < p; });
        return it == k_arm_layout_pitches.rend() ? std::int16_t{-90}
                                                 : static_cast<std::int16_t>(*it);
    };
    for (HeldArmViolation const& v : right_violations(entries)) {
        for (GripPitchEntry& entry : entries) {
            if (entry.weapon != v.where.weapon) continue;
            entry.top_deg = std::min(entry.top_deg, below(v.where.driven.pitch_deg));
        }
    }
    for (;;) {
        std::vector<HeldArmViolation> const right = right_violations(entries);
        bool changed = false;
        for (HeldArmViolation const& v : right) {
            for (GripPitchEntry& entry : entries) {
                if (entry.weapon != v.where.weapon) continue;
                bool const exempt = v.kind == HeldArmViolationKind::k_reach &&
                                    v.where.driven.pitch_deg > entry.top_deg;
                if (exempt) continue;
                std::int16_t const lowered =
                    below(std::min<double>(entry.top_deg, v.where.driven.pitch_deg));
                if (lowered < entry.top_deg) {
                    entry.top_deg = lowered;
                    changed = true;
                }
            }
        }
        std::fprintf(stderr, "[arm_layout] %s grip: %zu right-arm entries\n", suitName(type),
                     right.size());
        if (!changed) break;
    }
    return entries;
}

std::vector<SteadyPitchEntry> searchSteadyIntervals(suit::SuitType type,
                                                    JointLimitTable const& table) {
    FrameOffsetMm const hand = firingOffset(type, FiringMount::k_hand);
    FrameOffsetMm const sidearm = firingOffset(type, FiringMount::k_sidearm);
    std::vector<weapon::WeaponType> guns;
    for (HeldArmCase const& c : heldCases(type, HeldCaseSet::k_full)) {
        if (c.carrier == weapon::WeaponCategoryType::k_side_arm) continue;
        if (std::find(guns.begin(), guns.end(), c.weapon) == guns.end()) guns.push_back(c.weapon);
    }
    std::sort(guns.begin(), guns.end());
    auto const steadying_violations = [&](std::vector<SteadyPitchEntry> const& steady) {
        HeldArmReport const report =
            heldArmReportFor(table, type, HeldCaseSet::k_full, hand, sidearm, steady);
        std::vector<HeldArmViolation> left;
        for (HeldArmViolation const& v : report.violations) {
            if (v.arm == BodySide::k_left && !v.where.laser) left.push_back(v);
        }
        return left;
    };
    constexpr SteadyPitchInterval k_everywhere{.min_deg = -1000, .max_deg = 1000};
    std::vector<SteadyPitchEntry> entries;
    for (weapon::WeaponType const w : guns) {
        entries.push_back({.suit = type, .weapon = w, .interval = k_everywhere});
    }
    std::vector<HeldArmViolation> const full = steadying_violations(entries);
    for (SteadyPitchEntry& entry : entries) {
        std::vector<bool> clean(k_arm_layout_pitches.size(), true);
        for (HeldArmViolation const& v : full) {
            if (v.where.weapon != entry.weapon) continue;
            for (std::size_t i = 0; i < k_arm_layout_pitches.size(); ++i) {
                if (std::abs(k_arm_layout_pitches[i] - v.where.driven.pitch_deg) < 1e-9) {
                    clean[i] = false;
                }
            }
        }
        std::optional<std::pair<std::size_t, std::size_t>> best;
        for (std::size_t i = 0; i < clean.size();) {
            if (!clean[i]) {
                ++i;
                continue;
            }
            std::size_t j = i;
            while (j + 1 < clean.size() && clean[j + 1]) ++j;
            if (k_arm_layout_pitches[i] <= 0 && k_arm_layout_pitches[j] >= 0) best = {i, j};
            i = j + 1;
        }
        entry.interval = best.has_value()
                             ? SteadyPitchInterval{.min_deg = static_cast<std::int16_t>(
                                                       k_arm_layout_pitches[best->first]),
                                                   .max_deg = static_cast<std::int16_t>(
                                                       k_arm_layout_pitches[best->second])}
                             : k_no_steady_pitch;
    }
    for (;;) {
        std::vector<HeldArmViolation> const left = steadying_violations(entries);
        bool changed = false;
        for (SteadyPitchEntry& entry : entries) {
            SteadyPitchInterval& in = entry.interval;
            for (HeldArmViolation const& v : left) {
                if (v.where.weapon != entry.weapon || in.min_deg > in.max_deg) continue;
                double const p = v.where.driven.pitch_deg;
                if (p < in.min_deg || p > in.max_deg) continue;
                if (p - in.min_deg <= in.max_deg - p) {
                    auto const above =
                        std::find_if(k_arm_layout_pitches.begin(), k_arm_layout_pitches.end(),
                                     [&](I32 g) { return g > p; });
                    in.min_deg = above == k_arm_layout_pitches.end()
                                     ? std::int16_t{1000}
                                     : static_cast<std::int16_t>(*above);
                } else {
                    auto const below =
                        std::find_if(k_arm_layout_pitches.rbegin(), k_arm_layout_pitches.rend(),
                                     [&](I32 g) { return g < p; });
                    in.max_deg = below == k_arm_layout_pitches.rend()
                                     ? std::int16_t{-1000}
                                     : static_cast<std::int16_t>(*below);
                }
                if (in.min_deg > in.max_deg) in = k_no_steady_pitch;
                changed = true;
            }
            if (in.min_deg <= in.max_deg && steadyPitchWeight(in, 0.0) < 1.0) {
                in = k_no_steady_pitch;
                changed = true;
            }
        }
        std::fprintf(stderr, "[arm_layout] %s steady: %zu left violations in the intervals\n",
                     suitName(type), left.size());
        if (!changed) break;
    }
    return entries;
}

}  // namespace unbound::tools
