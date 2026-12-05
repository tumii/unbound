/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/replay/ring.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <vector>

#include "src/unbound/replay/replay_format.hpp"
#include "unbound/common/units.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

// ring.hpp: the newest span of a record stream, cut only at world keys.
namespace unbound::replay {
namespace {

constexpr std::int64_t k_span = 100;

NanosecondI64 at(std::int64_t t) { return NanosecondI64{t * ns}; }

Record rec(RecordKind kind, std::int64_t t) {
    return Record{kind, at(t), {static_cast<std::byte>(t & 0xFF)}};
}

// A stream with a world key every 30 ns and deltas, messages and viewers between them.
std::vector<Record> stream(std::int64_t until) {
    std::vector<Record> out;
    for (std::int64_t t = 0; t <= until; t += 5) {
        if (t % 30 == 0) {
            out.push_back(rec(RecordKind::k_world_key, t));
            out.push_back(rec(RecordKind::k_message, t));
            out.push_back(rec(RecordKind::k_viewer, t));
        } else {
            out.push_back(rec(RecordKind::k_world_delta, t));
        }
    }
    return out;
}

void expectSuffix(std::vector<Record> const& pushed, std::deque<Record> const& held) {
    ASSERT_LE(held.size(), pushed.size());
    std::size_t const offset = pushed.size() - held.size();
    for (std::size_t i = 0; i < held.size(); ++i) {
        EXPECT_EQ(held[i].kind, pushed[offset + i].kind) << i;
        EXPECT_QUANTITY_EQ(held[i].time, pushed[offset + i].time);
        EXPECT_EQ(held[i].payload, pushed[offset + i].payload) << i;
    }
}

TEST(RingTest, NothingIsDroppedWhileNoKeyIsOlderThanTheSpan) {
    Ring ring(at(k_span));
    std::vector<Record> const records = stream(k_span - 5);
    ring.push(records);
    EXPECT_EQ(ring.records().size(), records.size());
    expectSuffix(records, ring.records());
}

TEST(RingTest, TheHeldRecordsStartAtTheLastKeyOlderThanTheSpan) {
    Ring ring(at(k_span));
    std::vector<Record> const all = stream(400);
    std::vector<Record> pushed;
    // Pushed a few records at a time, as the session does per tick.
    for (std::size_t i = 0; i < all.size(); i += 3) {
        std::vector<Record> batch(
            all.begin() + static_cast<std::ptrdiff_t>(i),
            all.begin() + static_cast<std::ptrdiff_t>(std::min(i + 3, all.size())));
        pushed.insert(pushed.end(), batch.begin(), batch.end());
        ring.push(batch);
        expectSuffix(pushed, ring.records());

        std::int64_t const newest = toNanos(pushed.back().time);
        bool any_old_key = false;
        for (Record const& r : pushed) {
            any_old_key |= r.kind == RecordKind::k_world_key && toNanos(r.time) <= newest - k_span;
        }
        if (!any_old_key) {
            EXPECT_EQ(ring.records().size(), pushed.size());
            continue;
        }
        std::deque<Record> const& held = ring.records();
        ASSERT_FALSE(held.empty());
        EXPECT_EQ(held.front().kind, RecordKind::k_world_key);
        EXPECT_LE(toNanos(held.front().time), newest - k_span);
        for (std::size_t j = 1; j < held.size(); ++j) {
            if (held[j].kind == RecordKind::k_world_key) {
                EXPECT_GT(toNanos(held[j].time), newest - k_span) << "a later key was old enough";
            }
        }
    }
}

TEST(RingTest, AnEmptyPushChangesNothing) {
    Ring ring(at(k_span));
    ring.push(stream(300));
    std::size_t const before = ring.records().size();
    ring.push({});
    EXPECT_EQ(ring.records().size(), before);
}

TEST(RingTest, ClearEmptiesIt) {
    Ring ring(at(k_span));
    ring.push(stream(300));
    ASSERT_FALSE(ring.records().empty());
    ring.clear();
    EXPECT_TRUE(ring.records().empty());
}

}  // namespace
}  // namespace unbound::replay
