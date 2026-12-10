/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/entity_instances.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <numeric>
#include <set>
#include <tuple>
#include <vector>

// The opaque record order, the batch rule and the capacity rule of the entity record buffer.
namespace unbound::render3d {
namespace {

static_assert(sizeof(EntityInstance) == 304);
static_assert(offsetof(EntityInstance, frag) == 144);
static_assert(sizeof(EntityDrawParams) == 16);

using Ranges = std::vector<EntityMeshRange>;
using Order = std::vector<std::uint32_t>;
using Key = std::tuple<std::int32_t, std::uint32_t, std::uint32_t>;

Key key(EntityMeshRange const& r) { return {r.vertex_offset, r.first_index, r.num_indices}; }

Ranges permuted(Ranges const& in, Order const& order) {
    Ranges out;
    for (auto i : order) out.push_back(in[i]);
    return out;
}

bool isPermutation(Order order, std::size_t n) {
    std::ranges::sort(order);
    Order id(n);
    std::iota(id.begin(), id.end(), 0U);
    return order == id;
}

// Sorted by the documented key; equal ranges keep ascending submission index.
void expectStableKeyOrder(Ranges const& in, Order const& order) {
    ASSERT_TRUE(isPermutation(order, in.size()));
    for (std::size_t k = 1; k < order.size(); ++k) {
        auto const& a = in[order[k - 1]];
        auto const& b = in[order[k]];
        EXPECT_LE(key(a), key(b)) << "at " << k;
        if (a == b) EXPECT_LT(order[k - 1], order[k]) << "at " << k;
    }
}

void expectBatchInvariants(std::vector<EntityDrawBatch> const& batches, Ranges const& in,
                           std::uint32_t first_record) {
    std::uint32_t next = first_record;
    std::size_t sum = 0;
    for (std::size_t k = 0; k < batches.size(); ++k) {
        EXPECT_EQ(batches[k].first_record, next) << "batch " << k;
        EXPECT_GT(batches[k].record_count, 0U) << "batch " << k;
        for (std::uint32_t j = 0; j < batches[k].record_count; ++j) {
            EXPECT_EQ(in[batches[k].first_record - first_record + j], batches[k].mesh);
        }
        if (k > 0) EXPECT_FALSE(batches[k].mesh == batches[k - 1].mesh) << "batch " << k;
        next += batches[k].record_count;
        sum += batches[k].record_count;
    }
    EXPECT_EQ(sum, in.size());
}

constexpr EntityMeshRange k_a{.first_index = 0, .num_indices = 60, .vertex_offset = 100};
constexpr EntityMeshRange k_b{.first_index = 60, .num_indices = 36, .vertex_offset = 200};

// A list with repeats, ties on each key field and non-adjacent duplicates.
Ranges mixedList() {
    return {k_b,
            {.first_index = 6, .num_indices = 3, .vertex_offset = 0},
            k_a,
            {.first_index = 0, .num_indices = 3, .vertex_offset = 0},
            k_b,
            {.first_index = 6, .num_indices = 9, .vertex_offset = 0},
            {.first_index = 6, .num_indices = 3, .vertex_offset = 0},
            {.first_index = 0, .num_indices = 3, .vertex_offset = -4},
            k_a,
            k_b};
}

TEST(OpaqueRecordOrder, EmptyInputGivesEmptyOrder) { EXPECT_TRUE(opaqueRecordOrder({}).empty()); }

TEST(OpaqueRecordOrder, OneDrawGivesZero) {
    Ranges const in{k_a};
    EXPECT_EQ(opaqueRecordOrder(in), Order{0});
}

TEST(OpaqueRecordOrder, ResultIsPermutation) {
    auto const in = mixedList();
    EXPECT_TRUE(isPermutation(opaqueRecordOrder(in), in.size()));
}

TEST(OpaqueRecordOrder, AllEqualRangesGiveIdentity) {
    Ranges const in(7, k_b);
    EXPECT_EQ(opaqueRecordOrder(in), (Order{0, 1, 2, 3, 4, 5, 6}));
}

TEST(OpaqueRecordOrder, AlternatingStripeGroupsLowerKeyFirstInSubmissionOrder) {
    Ranges const in{k_a, k_b, k_a, k_b, k_a};
    EXPECT_EQ(opaqueRecordOrder(in), (Order{0, 2, 4, 1, 3}));
    Ranges const flipped{k_b, k_a, k_b, k_a, k_b};
    EXPECT_EQ(opaqueRecordOrder(flipped), (Order{1, 3, 0, 2, 4}));
}

TEST(OpaqueRecordOrder, OrdersByVertexOffsetAlone) {
    Ranges const in{{.first_index = 5, .num_indices = 3, .vertex_offset = 30},
                    {.first_index = 5, .num_indices = 3, .vertex_offset = -10},
                    {.first_index = 5, .num_indices = 3, .vertex_offset = 20}};
    EXPECT_EQ(opaqueRecordOrder(in), (Order{1, 2, 0}));
}

TEST(OpaqueRecordOrder, OrdersByFirstIndexAlone) {
    Ranges const in{{.first_index = 90, .num_indices = 3, .vertex_offset = 7},
                    {.first_index = 30, .num_indices = 3, .vertex_offset = 7},
                    {.first_index = 60, .num_indices = 3, .vertex_offset = 7}};
    EXPECT_EQ(opaqueRecordOrder(in), (Order{1, 2, 0}));
}

TEST(OpaqueRecordOrder, OrdersByNumIndicesAlone) {
    Ranges const in{{.first_index = 4, .num_indices = 12, .vertex_offset = 7},
                    {.first_index = 4, .num_indices = 6, .vertex_offset = 7},
                    {.first_index = 4, .num_indices = 9, .vertex_offset = 7}};
    EXPECT_EQ(opaqueRecordOrder(in), (Order{1, 2, 0}));
}

TEST(OpaqueRecordOrder, VertexOffsetOutranksFirstIndexOutranksNumIndices) {
    Ranges const in{{.first_index = 0, .num_indices = 99, .vertex_offset = 2},
                    {.first_index = 50, .num_indices = 1, .vertex_offset = 1},
                    {.first_index = 10, .num_indices = 1, .vertex_offset = 1},
                    {.first_index = 10, .num_indices = 0, .vertex_offset = 1}};
    EXPECT_EQ(opaqueRecordOrder(in), (Order{3, 2, 1, 0}));
}

TEST(OpaqueRecordOrder, EqualRangesStayContiguousAndInSubmissionOrder) {
    auto const in = mixedList();
    auto const order = opaqueRecordOrder(in);
    expectStableKeyOrder(in, order);
    auto const sorted = permuted(in, order);
    std::set<Key> closed;
    for (std::size_t k = 0; k < sorted.size(); ++k) {
        if (k > 0 && sorted[k] == sorted[k - 1]) continue;
        EXPECT_TRUE(closed.insert(key(sorted[k])).second) << "range reappears at " << k;
    }
}

TEST(RunBatches, EmptyInputGivesNoBatch) { EXPECT_TRUE(runBatches({}, 17).empty()); }

TEST(RunBatches, EqualRangesGiveOneBatch) {
    Ranges const in(5, k_a);
    auto const batches = runBatches(in, 3);
    ASSERT_EQ(batches.size(), 1U);
    EXPECT_EQ(batches[0].mesh, k_a);
    EXPECT_EQ(batches[0].first_record, 3U);
    EXPECT_EQ(batches[0].record_count, 5U);
}

TEST(RunBatches, NonAdjacentEqualRangesAreNotMerged) {
    Ranges const in{k_a, k_a, k_b, k_a};
    auto const batches = runBatches(in, 0);
    ASSERT_EQ(batches.size(), 3U);
    EXPECT_EQ(batches[0].mesh, k_a);
    EXPECT_EQ(batches[0].record_count, 2U);
    EXPECT_EQ(batches[1].mesh, k_b);
    EXPECT_EQ(batches[1].record_count, 1U);
    EXPECT_EQ(batches[2].mesh, k_a);
    EXPECT_EQ(batches[2].record_count, 1U);
    expectBatchInvariants(batches, in, 0);
}

TEST(RunBatches, StartsContiguousCountsSumNeighboursDiffer) {
    auto const in = mixedList();
    expectBatchInvariants(runBatches(in, 0), in, 0);
    expectBatchInvariants(runBatches(in, 41), in, 41);
}

TEST(RunBatches, LargeFirstRecordAppliesToEveryStart) {
    auto const in = mixedList();
    // first + n == UINT32_MAX, the edge of the precondition.
    std::uint32_t const first = UINT32_MAX - static_cast<std::uint32_t>(in.size());
    auto const batches = runBatches(in, first);
    ASSERT_FALSE(batches.empty());
    expectBatchInvariants(batches, in, first);
    EXPECT_EQ(batches.back().first_record + batches.back().record_count, UINT32_MAX);
}

TEST(RunBatches, OpaqueOrderGivesOneBatchPerDistinctRange) {
    auto const in = mixedList();
    auto const sorted = permuted(in, opaqueRecordOrder(in));
    auto const batches = runBatches(sorted, 0);
    std::set<Key> distinct;
    for (auto const& r : in) distinct.insert(key(r));
    EXPECT_EQ(batches.size(), distinct.size());
    expectBatchInvariants(batches, sorted, 0);
}

TEST(EntityInstanceCapacity, KeepsCurrentWhenItFits) {
    EXPECT_EQ(entityInstanceCapacity(0, 0), 0U);
    EXPECT_EQ(entityInstanceCapacity(5, 4096), 4096U);
    EXPECT_EQ(entityInstanceCapacity(4096, 4096), 4096U);
    EXPECT_EQ(entityInstanceCapacity(3, 7), 7U);
}

TEST(EntityInstanceCapacity, FirstGrowthIsTheFloor) {
    EXPECT_EQ(entityInstanceCapacity(1, 0), k_min_entity_instance_capacity);
}

TEST(EntityInstanceCapacity, FloorBoundary) {
    EXPECT_EQ(entityInstanceCapacity(k_min_entity_instance_capacity, 0),
              k_min_entity_instance_capacity);
    EXPECT_EQ(entityInstanceCapacity(k_min_entity_instance_capacity + 1, 0),
              2 * k_min_entity_instance_capacity);
}

TEST(EntityInstanceCapacity, JustAbovePowerOfTwoGivesNextPowerOfTwo) {
    for (std::uint32_t p = k_min_entity_instance_capacity; p < (1U << 31); p <<= 1) {
        EXPECT_EQ(entityInstanceCapacity(p + 1, p), 2 * p) << p;
        EXPECT_EQ(entityInstanceCapacity(p + 1, 0), 2 * p) << p;
    }
    EXPECT_EQ(entityInstanceCapacity(1U << 31, 0), 1U << 31);
}

TEST(EntityInstanceCapacity, PowerOfTwoOrCurrentAndNeverBelowNeeded) {
    std::vector<std::uint32_t> const values{0,     1,     7,        1000,           1023,
                                            1024,  1025,  3000,     4096,           5000,
                                            65535, 65537, 1U << 20, (1U << 20) + 3, 1U << 31};
    for (auto needed : values) {
        for (auto current : values) {
            auto const got = entityInstanceCapacity(needed, current);
            EXPECT_TRUE(got == current || std::has_single_bit(got)) << needed << " " << current;
            EXPECT_GE(got, needed) << needed << " " << current;
            EXPECT_GE(got, current) << needed << " " << current;
        }
    }
}

// One agent's opaque list: five rigid parts, forty primitives cycling sphere and cylinder at two
// round levels, then the first rigid part again.
TEST(EntityInstancesSmoke, OneAgentBatchesPerDistinctRange) {
    Ranges const rigid{{.first_index = 0, .num_indices = 300, .vertex_offset = 0},
                       {.first_index = 300, .num_indices = 240, .vertex_offset = 0},
                       {.first_index = 540, .num_indices = 120, .vertex_offset = 0},
                       {.first_index = 660, .num_indices = 96, .vertex_offset = 0},
                       {.first_index = 756, .num_indices = 60, .vertex_offset = 0}};
    Ranges const prims{{.first_index = 1000, .num_indices = 240, .vertex_offset = 500},
                       {.first_index = 1240, .num_indices = 96, .vertex_offset = 700},
                       {.first_index = 1336, .num_indices = 960, .vertex_offset = 800},
                       {.first_index = 2296, .num_indices = 384, .vertex_offset = 1200}};
    Ranges list = rigid;
    for (std::size_t i = 0; i < 40; ++i) list.push_back(prims[i % prims.size()]);
    list.push_back(rigid[0]);
    ASSERT_EQ(list.size(), 46U);

    auto const order = opaqueRecordOrder(list);
    expectStableKeyOrder(list, order);
    auto const sorted = permuted(list, order);
    auto const batches = runBatches(sorted, 0);
    ASSERT_EQ(batches.size(), 9U);
    expectBatchInvariants(batches, sorted, 0);
    for (auto const& b : batches) {
        bool const is_rigid = std::ranges::find(rigid, b.mesh) != rigid.end();
        bool const is_prim = std::ranges::find(prims, b.mesh) != prims.end();
        ASSERT_NE(is_rigid, is_prim);
        if (is_prim) {
            EXPECT_EQ(b.record_count, 10U);
        } else {
            EXPECT_EQ(b.record_count, b.mesh == rigid[0] ? 2U : 1U);
        }
    }
}

// Sorting small keys gives the order a stable sort of whole draws by descending depth gives, many
// ties included.
TEST(SortBackToFront, MatchesAStableSortOfTheDrawsByDescendingDepth) {
    struct FatDraw {
        double view_depth_mm = 0.0;
        std::uint32_t id = 0;
        std::array<float, 64> payload{};
    };
    std::vector<FatDraw> draws;
    for (std::uint32_t i = 0; i < 500; ++i) {
        draws.push_back(
            FatDraw{.view_depth_mm = static_cast<double>((i * 7919u) % 37) - 10.0, .id = i});
    }
    std::vector<DepthOrderKey> keys;
    for (std::uint32_t i = 0; i < draws.size(); ++i) keys.push_back({draws[i].view_depth_mm, i});
    sortBackToFront(keys);
    std::ranges::stable_sort(draws, [](FatDraw const& a, FatDraw const& b) {
        return a.view_depth_mm > b.view_depth_mm;
    });
    ASSERT_EQ(keys.size(), draws.size());
    for (std::size_t i = 0; i < keys.size(); ++i) EXPECT_EQ(keys[i].index, draws[i].id) << i;
}

}  // namespace
}  // namespace unbound::render3d
