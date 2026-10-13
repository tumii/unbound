#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <optional>
#include <thread>
#include <tuple>
#include <utility>
#include <vector>

#include "src/unbound/animation/carrier_layout.hpp"
#include "src/unbound/animation/joint_limits.hpp"
#include "tools/arm_layout/layout_search.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"

namespace unbound::tools {
namespace {

/// \brief The key's admissible ranges and the pair layouts' (mm), Design of the pair search.
constexpr I32 k_lead_min_mm = 0;
constexpr I32 k_lead_max_mm = 200;
constexpr I32 k_rise_min_mm = -100;
constexpr I32 k_rise_max_mm = 200;
constexpr I32 k_key_start_lead_mm = 50;
constexpr I32 k_pair_length_min_mm = 60;
constexpr I32 k_pair_length_max_mm = 300;
constexpr I32 k_pair_length_step_mm = 10;

/// \brief The key descent's move magnitudes (mm).
constexpr std::array<I32, 3> k_key_moves{10, 20, 40};

/// \brief The root descent's move magnitudes (mm).
constexpr std::array<I32, 4> k_root_moves{10, 20, 40, 80};

/// \brief `v` in whole mm.
I32 mmOf(MilliMeterI32 v) { return v.numerical_value_in(mm); }

/// \brief The lower-case name of `type` for the progress lines.
char const* suitLabel(suit::SuitType type) {
    switch (type) {
        case suit::SuitType::k_light:
            return "light";
        case suit::SuitType::k_medium:
            return "medium";
        default:
            return "heavy";
    }
}

/// \brief Runs `job(i)` for every `i` below `count` on the machine's cores; each job writes only
///   its own output slot.
template <typename Job>
void parallelFor(std::size_t count, Job const& job) {
    std::size_t const workers = std::clamp<std::size_t>(std::thread::hardware_concurrency(), 1,
                                                        std::max<std::size_t>(count, 1));
    std::vector<std::jthread> threads;
    for (std::size_t w = 0; w < workers; ++w) {
        threads.emplace_back([&, w] {
            for (std::size_t i = w; i < count; i += workers) job(i);
        });
    }
}

/// \brief The moves of a two-coordinate descent with magnitudes `magnitudes`: per magnitude the
///   first coordinate before the second, minus before plus.
template <std::size_t N>
std::vector<std::pair<I32, I32>> movesOf(std::array<I32, N> const& magnitudes) {
    std::vector<std::pair<I32, I32>> moves;
    for (I32 const m : magnitudes) {
        moves.emplace_back(-m, 0);
        moves.emplace_back(m, 0);
        moves.emplace_back(0, -m);
        moves.emplace_back(0, m);
    }
    return moves;
}

/// \brief The key score: `|lead - 50| + |rise|` (mm).
I64 keyScore(HandoverKey key) {
    return std::abs(mmOf(key.lead) - k_key_start_lead_mm) + std::abs(mmOf(key.rise));
}

/// \brief Stage K: the key descent.
HandoverKey searchKey(suit::SuitType type, JointLimitTable const& table) {
    HandoverKey key{.lead = k_key_start_lead_mm * mm, .rise = 0 * mm};
    auto const objective = [&](HandoverKey k) {
        return std::pair<std::size_t, I64>{keyViolations(table, k, type).size(), keyScore(k)};
    };
    std::pair<std::size_t, I64> current = objective(key);
    std::fprintf(stderr, "pairs %s key start (%d, %d): %zu violations\n", suitLabel(type),
                 mmOf(key.lead), mmOf(key.rise), current.first);
    std::vector<std::pair<I32, I32>> const moves = movesOf(k_key_moves);
    while (true) {
        std::optional<std::pair<HandoverKey, std::pair<std::size_t, I64>>> best;
        for (auto const& [d_lead, d_rise] : moves) {
            I32 const lead = mmOf(key.lead) + d_lead;
            I32 const rise = mmOf(key.rise) + d_rise;
            if (lead < k_lead_min_mm || lead > k_lead_max_mm || rise < k_rise_min_mm ||
                rise > k_rise_max_mm) {
                continue;
            }
            HandoverKey const candidate{.lead = lead * mm, .rise = rise * mm};
            std::pair<std::size_t, I64> const value = objective(candidate);
            if (!best.has_value() || value < best->second) best = {candidate, value};
        }
        if (!best.has_value() || !(best->second < current)) break;
        key = best->first;
        current = best->second;
        std::fprintf(stderr, "pairs %s key (%d, %d): %zu violations, score %lld\n", suitLabel(type),
                     mmOf(key.lead), mmOf(key.rise), current.first,
                     static_cast<long long>(current.second));
    }
    return key;
}

/// \brief A violation count split for the objective: the `k_unreached` entries, ranked first, and
///   every other entry.
struct Count {
    std::size_t unreached = 0;
    std::size_t other = 0;
    auto operator<=>(Count const&) const = default;
};

/// \brief `a + b`, fieldwise.
Count operator+(Count const& a, Count const& b) {
    return Count{.unreached = a.unreached + b.unreached, .other = a.other + b.other};
}

/// \brief `violations` split into a `Count`.
Count countOf(std::vector<CarrierViolation> const& violations) {
    Count c;
    for (CarrierViolation const& v : violations) {
        if (v.kind == CarrierViolationKind::k_unreached) {
            ++c.unreached;
        } else {
            ++c.other;
        }
    }
    return c;
}

/// \brief One evaluated pair point: its layout (stand-offs chosen) and objective.
struct PairPoint {
    CarrierPairLayout layout;
    Count violations;
    I64 score;
};

/// \brief The objective of `p`: (unreached, other violations, score).
auto objectiveOf(PairPoint const& p) {
    return std::make_tuple(p.violations.unreached, p.violations.other, p.score);
}

/// \brief `layout` with `pair`'s layout replaced by `pair_layout`.
CarrierLayout withPair(CarrierLayout layout, CarrierPairId pair, CarrierPairLayout pair_layout) {
    if (pair == CarrierPairId::k_small) {
        layout.small = pair_layout;
    } else {
        layout.medium = pair_layout;
    }
    return layout;
}

/// \brief The pair stage's context: the suit, the pair, the fixed rest of the layout, the start
///   root and whether the other pair counts.
struct PairStage {
    suit::SuitType type;
    CarrierPairId pair;
    CarrierLayout base;
    CarrierPairLayout start;
    bool with_other_pair;
};

/// \brief The `family` violations of `stage`'s pair with `pair_layout`, plus, with the other pair
///   counted, the other pair's own `family` violations against it.
Count familyCount(PairStage const& stage, CarrierPairLayout pair_layout,
                  CarrierStateFamily family) {
    CarrierLayout const layout = withPair(stage.base, stage.pair, pair_layout);
    Count count = countOf(
        carrierPairFamilyViolations(layout, stage.type, stage.pair, family, stage.with_other_pair));
    if (stage.with_other_pair) {
        CarrierPairId const other =
            stage.pair == CarrierPairId::k_small ? CarrierPairId::k_medium : CarrierPairId::k_small;
        count =
            count + countOf(carrierPairFamilyViolations(layout, stage.type, other, family, true));
    }
    return count;
}

/// \brief The first stand-off index whose `family` count is the smallest, with every other field
///   of `pair_layout` kept; `set` writes the index into a candidate.
template <typename Set>
std::pair<std::size_t, Count> bestStandoff(PairStage const& stage,
                                           CarrierPairLayout const& pair_layout,
                                           CarrierStateFamily family, Set const& set) {
    std::array<Count, k_carrier_standoff_count> counts{};
    parallelFor(k_carrier_standoff_count, [&](std::size_t s) {
        CarrierPairLayout candidate = pair_layout;
        set(candidate, static_cast<U8>(s));
        counts[s] = familyCount(stage, candidate, family);
    });
    auto const best = std::min_element(counts.begin(), counts.end());
    return {static_cast<std::size_t>(best - counts.begin()), *best};
}

/// \brief The point of `stage` at `pair_layout` and its objective: the rest stand-off first (the
///   `k_rest` count, with the key stand-off 0), then the key stand-off with that rest stand-off
///   (the `k_key` count), then the `k_folded` count with both.
PairPoint evaluatePoint(PairStage const& stage, CarrierPairLayout pair_layout) {
    pair_layout.rest_standoff = 0;
    pair_layout.key_standoff = 0;
    auto const [rest_best, rest] =
        bestStandoff(stage, pair_layout, CarrierStateFamily::k_rest,
                     [](CarrierPairLayout& c, U8 s) { c.rest_standoff = s; });
    pair_layout.rest_standoff = static_cast<U8>(rest_best);
    auto const [key_best, key] =
        bestStandoff(stage, pair_layout, CarrierStateFamily::k_key,
                     [](CarrierPairLayout& c, U8 s) { c.key_standoff = s; });
    pair_layout.key_standoff = static_cast<U8>(key_best);
    Count const folded = familyCount(stage, pair_layout, CarrierStateFamily::k_folded);
    I64 const score =
        (static_cast<I64>(pair_layout.segment_count - 1) * mmOf(pair_layout.segment_length)) +
        (2 * (std::abs(mmOf(pair_layout.root_up) - mmOf(stage.start.root_up)) +
              std::abs(mmOf(pair_layout.root_forward) - mmOf(stage.start.root_forward))));
    return PairPoint{.layout = pair_layout, .violations = rest + key + folded, .score = score};
}

/// \brief Whether `root_up`, `root_forward` are admissible for `stage`'s pair with links of
///   `length` mm (the fold included, `pairFoldWithinPack`).
bool rootAdmissible(PairStage const& stage, I32 root_up, I32 root_forward, I32 length) {
    BodyProportions const& p = suitGeometry(stage.type).body_proportions;
    BodyLandmarks const land = bodyLandmarks(p);
    if (root_up % 10 != 0 || root_forward % 10 != 0) return false;
    if (!pairFoldWithinPack(p, root_up * mm, length * mm)) return false;
    if (root_up < mmOf(land.backpack_bottom) || root_up > mmOf(land.backpack_top) ||
        root_forward < mmOf(land.backpack_rear) || root_forward > mmOf(land.backpack_forward)) {
        return false;
    }
    if (stage.pair == CarrierPairId::k_medium && suit::describe(stage.type).capacity.small > 0 &&
        root_up <= mmOf(stage.base.small.root_up)) {
        return false;
    }
    return true;
}

/// \brief The root descent of `stage` at `n` links of `length` mm, from the start root.
/// \pre the start root is admissible at `length`.
PairPoint descendRoot(PairStage const& stage, U8 n, I32 length) {
    CarrierPairLayout layout = stage.start;
    layout.segment_count = n;
    layout.segment_length = length * mm;
    PairPoint current = evaluatePoint(stage, layout);
    std::vector<std::pair<I32, I32>> const moves = movesOf(k_root_moves);
    while (true) {
        std::optional<PairPoint> best;
        for (auto const& [d_up, d_forward] : moves) {
            I32 const up = mmOf(current.layout.root_up) + d_up;
            I32 const forward = mmOf(current.layout.root_forward) + d_forward;
            if (!rootAdmissible(stage, up, forward, length)) continue;
            CarrierPairLayout candidate = current.layout;
            candidate.root_up = up * mm;
            candidate.root_forward = forward * mm;
            PairPoint const point = evaluatePoint(stage, candidate);
            if (!best.has_value() || objectiveOf(point) < objectiveOf(*best)) best = point;
        }
        if (!best.has_value() || !(objectiveOf(*best) < objectiveOf(current))) break;
        current = *best;
    }
    std::fprintf(stderr,
                 "pairs %s %s n %d L %d: root (%d, %d) stand-offs %d/%d, %zu unreached, %zu "
                 "other, score %lld\n",
                 suitLabel(stage.type), stage.pair == CarrierPairId::k_small ? "small" : "medium",
                 n, length, mmOf(current.layout.root_up), mmOf(current.layout.root_forward),
                 current.layout.rest_standoff, current.layout.key_standoff,
                 current.violations.unreached, current.violations.other,
                 static_cast<long long>(current.score));
    return current;
}

/// \brief The smallest multiple of 10 mm strictly greater than `v` mm.
I32 tenAbove(I32 v) { return ((v / k_pair_length_step_mm) + 1) * k_pair_length_step_mm; }

/// \brief The largest multiple of 10 mm at or below `v` mm.
I32 tenAtOrBelow(I32 v) {
    I32 const q = v / k_pair_length_step_mm;
    I32 const floor = (v < 0 && q * k_pair_length_step_mm != v) ? q - 1 : q;
    return floor * k_pair_length_step_mm;
}

/// \brief Stage S or M: the best point of `stage` over `n` and `L`.
PairPoint searchPair(PairStage const& stage, I32 length_floor) {
    BodyProportions const& p = suitGeometry(stage.type).body_proportions;
    LinkSection const link =
        stage.pair == CarrierPairId::k_small ? k_small_pair_link : k_medium_pair_link;
    I32 const first = std::max(
        {k_pair_length_min_mm, length_floor, tenAbove(mmOf(p.backpack_half_forward + link.width))});
    std::optional<PairPoint> best;
    for (U8 n = 3; n <= k_carrier_pair_max_segments; ++n) {
        for (I32 length = first; length <= k_pair_length_max_mm; length += k_pair_length_step_mm) {
            if (!rootAdmissible(stage, mmOf(stage.start.root_up), mmOf(stage.start.root_forward),
                                length)) {
                continue;
            }
            PairPoint const point = descendRoot(stage, n, length);
            auto const key = [](PairPoint const& q) {
                return std::tuple_cat(
                    objectiveOf(q),
                    std::make_tuple(q.layout.segment_count, mmOf(q.layout.segment_length)));
            };
            if (!best.has_value() || key(point) < key(*best)) best = point;
            if (point.violations == Count{}) break;
        }
    }
    return *best;
}

/// \brief The fixed start of `pair`'s descent on `type` (`searchCarrierPairs`).
CarrierPairLayout startOf(suit::SuitType type, CarrierPairId pair) {
    SuitGeometry const& g = suitGeometry(type);
    BodyLandmarks const land = bodyLandmarks(g.body_proportions);
    MilliMeterI32 const up = pair == CarrierPairId::k_small ? g.stow_floor_up : land.backpack_top;
    return CarrierPairLayout{.root_up = tenAtOrBelow(mmOf(up)) * mm,
                             .root_forward = tenAtOrBelow(mmOf(land.backpack_forward)) * mm,
                             .segment_count = 0,
                             .segment_length = 0 * mm,
                             .rest_standoff = 0,
                             .key_standoff = 0};
}

}  // namespace

CarrierPairLayout carrierSearchStart(suit::SuitType type, CarrierPairId pair) {
    return startOf(type, pair);
}

CarrierSearchResult searchCarrierPairs(suit::SuitType type, JointLimitTable const& table,
                                       std::optional<HandoverKey> fixed_key) {
    suit::WeaponCapacity const& capacity = suit::describe(type).capacity;
    CarrierLayout layout{.small = {}, .medium = {}, .key = fixed_key.value_or(HandoverKey{})};
    if (!fixed_key.has_value()) layout.key = searchKey(type, table);
    I64 score = keyScore(layout.key);
    if (capacity.small > 0) {
        PairStage const stage{.type = type,
                              .pair = CarrierPairId::k_small,
                              .base = layout,
                              .start = startOf(type, CarrierPairId::k_small),
                              .with_other_pair = false};
        PairPoint const small = searchPair(stage, 0);
        layout.small = small.layout;
        score += small.score;
    }
    if (capacity.medium > 0) {
        PairStage const stage{.type = type,
                              .pair = CarrierPairId::k_medium,
                              .base = layout,
                              .start = startOf(type, CarrierPairId::k_medium),
                              .with_other_pair = true};
        PairPoint const medium = searchPair(stage, mmOf(layout.small.segment_length));
        layout.medium = medium.layout;
        score += medium.score;
    }
    return CarrierSearchResult{.layout = layout,
                               .key_violations = keyViolations(table, layout.key, type).size(),
                               .pair_violations = carrierPairViolations(table, layout, type).size(),
                               .score = score};
}

}  // namespace unbound::tools
