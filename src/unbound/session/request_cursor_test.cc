/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/session/request_cursor.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <optional>

#include "src/unbound/shell/session_datums.hpp"
#include "src/unbound/sync/snapshot_buffer.hpp"

namespace unbound {
namespace {

struct FakeRequest {
    std::uint64_t request_id = 0;
    int payload = 0;
};

FakeRequest req(std::uint64_t id, int payload = 0) {
    return FakeRequest{.request_id = id, .payload = payload};
}

TEST(RequestCursor, FreshCursorHasTakenNothing) {
    RequestCursor const cursor;
    EXPECT_EQ(cursor.lastId(), 0U);
}

TEST(RequestCursor, NullBufferGivesNulloptAndKeepsLastIdZero) {
    RequestCursor cursor;
    SnapshotBuffer<FakeRequest> const* none = nullptr;
    EXPECT_FALSE(cursor.take(none).has_value());
    EXPECT_EQ(cursor.lastId(), 0U);
}

TEST(RequestCursor, NullBufferAfterARealTakeLeavesLastIdUnchanged) {
    RequestCursor cursor;
    SnapshotBuffer<FakeRequest> buffer;
    buffer.publish(req(4));
    ASSERT_TRUE(cursor.take(&buffer).has_value());
    SnapshotBuffer<FakeRequest> const* none = nullptr;
    EXPECT_FALSE(cursor.take(none).has_value());
    EXPECT_EQ(cursor.lastId(), 4U);
}

TEST(RequestCursor, FreshBufferHoldsIdZeroAndGivesNullopt) {
    RequestCursor cursor;
    SnapshotBuffer<FakeRequest> const buffer;
    EXPECT_FALSE(cursor.take(&buffer).has_value());
    EXPECT_EQ(cursor.lastId(), 0U);
}

TEST(RequestCursor, FirstRequestIsReturnedIntactAndRecorded) {
    RequestCursor cursor;
    SnapshotBuffer<FakeRequest> buffer;
    buffer.publish(req(1, 42));
    auto const taken = cursor.take(&buffer);
    ASSERT_TRUE(taken.has_value());
    EXPECT_EQ(taken->request_id, 1U);
    EXPECT_EQ(taken->payload, 42);
    EXPECT_EQ(cursor.lastId(), 1U);
}

TEST(RequestCursor, RepeatedIdWithoutNewPublishGivesNullopt) {
    RequestCursor cursor;
    SnapshotBuffer<FakeRequest> buffer;
    buffer.publish(req(1));
    ASSERT_TRUE(cursor.take(&buffer).has_value());
    EXPECT_FALSE(cursor.take(&buffer).has_value());
    EXPECT_EQ(cursor.lastId(), 1U);
}

TEST(RequestCursor, RepublishedSameIdIsNotNew) {
    RequestCursor cursor;
    SnapshotBuffer<FakeRequest> buffer;
    buffer.publish(req(2, 1));
    ASSERT_TRUE(cursor.take(&buffer).has_value());
    buffer.publish(req(2, 9));
    EXPECT_FALSE(cursor.take(&buffer).has_value());
    EXPECT_EQ(cursor.lastId(), 2U);
}

TEST(RequestCursor, LatestWinsBetweenTwoTakes) {
    RequestCursor cursor;
    SnapshotBuffer<FakeRequest> buffer;
    buffer.publish(req(1, 10));
    buffer.publish(req(2, 20));
    buffer.publish(req(3, 30));
    auto const taken = cursor.take(&buffer);
    ASSERT_TRUE(taken.has_value());
    EXPECT_EQ(taken->request_id, 3U);
    EXPECT_EQ(taken->payload, 30);
    EXPECT_EQ(cursor.lastId(), 3U);
    EXPECT_FALSE(cursor.take(&buffer).has_value());
}

TEST(RequestCursor, LowerNonZeroIdCountsAsNew) {
    RequestCursor cursor;
    SnapshotBuffer<FakeRequest> buffer;
    buffer.publish(req(3));
    ASSERT_TRUE(cursor.take(&buffer).has_value());
    buffer.publish(req(2, 7));
    auto const taken = cursor.take(&buffer);
    ASSERT_TRUE(taken.has_value());
    EXPECT_EQ(taken->request_id, 2U);
    EXPECT_EQ(taken->payload, 7);
    EXPECT_EQ(cursor.lastId(), 2U);
}

TEST(RequestCursor, IdZeroAfterARequestGivesNulloptAndKeepsLastId) {
    RequestCursor cursor;
    SnapshotBuffer<FakeRequest> buffer;
    buffer.publish(req(5));
    ASSERT_TRUE(cursor.take(&buffer).has_value());
    buffer.publish(req(0, 3));
    EXPECT_FALSE(cursor.take(&buffer).has_value());
    EXPECT_EQ(cursor.lastId(), 5U);
}

TEST(RequestCursor, TwoCursorsOnOneBufferEachTakeTheRequestOnce) {
    RequestCursor first;
    RequestCursor second;
    SnapshotBuffer<FakeRequest> buffer;
    buffer.publish(req(6, 1));
    auto const a = first.take(&buffer);
    auto const b = second.take(&buffer);
    ASSERT_TRUE(a.has_value());
    ASSERT_TRUE(b.has_value());
    EXPECT_EQ(a->request_id, 6U);
    EXPECT_EQ(b->request_id, 6U);
    EXPECT_FALSE(first.take(&buffer).has_value());
    EXPECT_FALSE(second.take(&buffer).has_value());
}

TEST(RequestCursor, TakesATeamRequestThroughAConstChannelPointer) {
    RequestCursor cursor;
    SnapshotBuffer<TeamRequest> buffer;
    buffer.publish(
        TeamRequest{.request_id = 1, .team_id = 2, .spectate = false, .auto_pick = false});
    SnapshotBuffer<TeamRequest> const* channel = &buffer;
    auto const taken = cursor.take(channel);
    ASSERT_TRUE(taken.has_value());
    EXPECT_EQ(taken->request_id, 1U);
    EXPECT_EQ(taken->team_id, 2);
    EXPECT_EQ(cursor.lastId(), 1U);
    EXPECT_FALSE(cursor.take(channel).has_value());
}

}  // namespace
}  // namespace unbound
