/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "unbound/state/round_knowledge.hpp"

#include <gtest/gtest.h>

#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/state/knowledge.hpp"

namespace unbound {
namespace {

ObjectKnowledge sample() {
    return ObjectKnowledge{.id = 10,
                           .owner = 3,
                           .team_id = 2,
                           .subject = true,
                           .known = true,
                           .last_position = Vec3Point<ExactLength>{1 * mm, 2 * mm, 3 * mm},
                           .last_seen = tickFromNanos(5'000)};
}

TEST(ObjectKnowledgeTest, EntriesWithTheSameFieldsAreEqual) {
    EXPECT_EQ(sample(), sample());
    EXPECT_EQ(ObjectKnowledge{}, ObjectKnowledge{});
}

TEST(ObjectKnowledgeTest, ADifferenceInAnyOneFieldMakesThemUnequal) {
    ObjectKnowledge e = sample();
    e.id = 11;
    EXPECT_NE(e, sample()) << "id";
    e = sample();
    e.owner = 4;
    EXPECT_NE(e, sample()) << "owner";
    e = sample();
    e.team_id = 1;
    EXPECT_NE(e, sample()) << "team_id";
    e = sample();
    e.subject = false;
    EXPECT_NE(e, sample()) << "subject";
    e = sample();
    e.known = false;
    EXPECT_NE(e, sample()) << "known";
    e = sample();
    e.last_seen = tickFromNanos(6'000);
    EXPECT_NE(e, sample()) << "last_seen";
}

TEST(ObjectKnowledgeTest, EachComponentOfTheLastPositionCounts) {
    ObjectKnowledge e = sample();
    e.last_position = Vec3Point<ExactLength>{9 * mm, 2 * mm, 3 * mm};
    EXPECT_NE(e, sample()) << "x";
    e.last_position = Vec3Point<ExactLength>{1 * mm, 9 * mm, 3 * mm};
    EXPECT_NE(e, sample()) << "y";
    e.last_position = Vec3Point<ExactLength>{1 * mm, 2 * mm, 9 * mm};
    EXPECT_NE(e, sample()) << "z";
}

TEST(RoundKnowledgeTest, EqualityComparesSideTickAndEveryVector) {
    RoundKnowledge a{.side = KnowledgeSide{1, 0}, .updated_at = tickFromNanos(7)};
    a.rounds = {sample()};
    RoundKnowledge b = a;
    EXPECT_EQ(a, b);
    b.rounds[0].known = false;
    EXPECT_NE(a, b) << "an entry differs";
    b = a;
    b.deployables = {sample()};
    EXPECT_NE(a, b) << "deployables";
    b = a;
    b.explosions = {sample()};
    EXPECT_NE(a, b) << "explosions";
    b = a;
    b.side = KnowledgeSide{2, 0};
    EXPECT_NE(a, b) << "side";
    b = a;
    b.updated_at = tickFromNanos(8);
    EXPECT_NE(a, b) << "updated_at";
}

}  // namespace
}  // namespace unbound
