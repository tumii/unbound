/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/config/fov_order.hpp"

#include <optional>
#include <string>

#include "gtest/gtest.h"

// The FOV trio's order rule: the editor push and the saved-config warning.
namespace unbound {
namespace {

struct Trio {
    int min;
    int rest;
    int max;
    bool operator==(Trio const&) const = default;
};

Trio pushed(Trio t, FovField edited) {
    pushFovNeighbours(&t.min, &t.rest, &t.max, edited);
    return t;
}

void expectOrdered(Trio const& t) {
    EXPECT_LE(t.min, t.rest);
    EXPECT_LE(t.rest, t.max);
}

TEST(PushFovNeighboursTest, InOrderTrioIsUnchangedWhicheverFieldWasEdited) {
    for (FovField const f : {FovField::k_min, FovField::k_rest, FovField::k_max}) {
        EXPECT_EQ(pushed({45, 90, 110}, f), (Trio{45, 90, 110}));
    }
}

TEST(PushFovNeighboursTest, EqualValuesAreInOrderAndUnchanged) {
    for (FovField const f : {FovField::k_min, FovField::k_rest, FovField::k_max}) {
        EXPECT_EQ(pushed({90, 90, 90}, f), (Trio{90, 90, 90}));
        EXPECT_EQ(pushed({60, 60, 110}, f), (Trio{60, 60, 110}));
        EXPECT_EQ(pushed({45, 110, 110}, f), (Trio{45, 110, 110}));
    }
}

TEST(PushFovNeighboursTest, MinEditedPastRestRaisesRestOnly) {
    EXPECT_EQ(pushed({95, 90, 110}, FovField::k_min), (Trio{95, 95, 110}));
}

TEST(PushFovNeighboursTest, MinEditedPastMaxRaisesRestThenMax) {
    EXPECT_EQ(pushed({120, 90, 110}, FovField::k_min), (Trio{120, 120, 120}));
}

TEST(PushFovNeighboursTest, MaxEditedBelowRestLowersRestOnly) {
    EXPECT_EQ(pushed({45, 90, 80}, FovField::k_max), (Trio{45, 80, 80}));
}

TEST(PushFovNeighboursTest, MaxEditedBelowMinLowersRestThenMin) {
    EXPECT_EQ(pushed({45, 90, 30}, FovField::k_max), (Trio{30, 30, 30}));
}

TEST(PushFovNeighboursTest, RestEditedBelowMinLowersMinOnly) {
    EXPECT_EQ(pushed({45, 40, 110}, FovField::k_rest), (Trio{40, 40, 110}));
}

TEST(PushFovNeighboursTest, RestEditedAboveMaxRaisesMaxOnly) {
    EXPECT_EQ(pushed({45, 120, 110}, FovField::k_rest), (Trio{45, 120, 120}));
}

// A rest value outside both neighbours at once cannot occur with min <= max; a fully reversed
// trio still ends in order around the edited rest.
TEST(PushFovNeighboursTest, RestEditedInsideAReversedPairMovesBothNeighbours) {
    EXPECT_EQ(pushed({100, 90, 80}, FovField::k_rest), (Trio{90, 90, 90}));
}

TEST(PushFovNeighboursTest, BoundsTenAndOneSeventyAreKeptAndOrdered) {
    EXPECT_EQ(pushed({170, 90, 110}, FovField::k_min), (Trio{170, 170, 170}));
    EXPECT_EQ(pushed({45, 90, 10}, FovField::k_max), (Trio{10, 10, 10}));
    EXPECT_EQ(pushed({45, 10, 110}, FovField::k_rest), (Trio{10, 10, 110}));
    EXPECT_EQ(pushed({45, 170, 110}, FovField::k_rest), (Trio{45, 170, 170}));
    EXPECT_EQ(pushed({10, 90, 170}, FovField::k_min), (Trio{10, 90, 170}));
}

// Property: over a grid of trios and every edited field, the result is ordered and the edited
// value is the one passed in.
TEST(PushFovNeighboursTest, ResultIsAlwaysOrderedAndKeepsTheEditedValue) {
    for (int a = 10; a <= 170; a += 40) {
        for (int b = 10; b <= 170; b += 40) {
            for (int c = 10; c <= 170; c += 40) {
                Trio const in{a, b, c};
                Trio const m = pushed(in, FovField::k_min);
                Trio const r = pushed(in, FovField::k_rest);
                Trio const x = pushed(in, FovField::k_max);
                expectOrdered(m);
                expectOrdered(r);
                expectOrdered(x);
                EXPECT_EQ(m.min, a);
                EXPECT_EQ(r.rest, b);
                EXPECT_EQ(x.max, c);
            }
        }
    }
}

TEST(FovOrderWarningTest, InOrderAndEqualTriosEarnNoWarning) {
    EXPECT_EQ(fovOrderWarning(45, 90, 110), std::nullopt);
    EXPECT_EQ(fovOrderWarning(90, 90, 90), std::nullopt);
    EXPECT_EQ(fovOrderWarning(90, 90, 110), std::nullopt);
    EXPECT_EQ(fovOrderWarning(45, 110, 110), std::nullopt);
}

TEST(FovOrderWarningTest, MinAboveRestWarns) {
    EXPECT_EQ(fovOrderWarning(100, 90, 110),
              "fov_min_deg <= fov_deg <= fov_max_deg does not hold (100, 90, 110): zoom runs "
              "from 90 to 110");
}

TEST(FovOrderWarningTest, RestAboveMaxWarns) {
    EXPECT_EQ(fovOrderWarning(45, 120, 110),
              "fov_min_deg <= fov_deg <= fov_max_deg does not hold (45, 120, 110): zoom runs "
              "from 45 to 120");
}

TEST(FovOrderWarningTest, MinAboveMaxWarns) {
    EXPECT_EQ(fovOrderWarning(120, 100, 90),
              "fov_min_deg <= fov_deg <= fov_max_deg does not hold (120, 100, 90): zoom runs "
              "from 90 to 120");
    EXPECT_TRUE(fovOrderWarning(120, 60, 90).has_value());
}

TEST(FovOrderWarningTest, FullyReversedWarnsWithSmallestAndLargest) {
    EXPECT_EQ(fovOrderWarning(170, 90, 10),
              "fov_min_deg <= fov_deg <= fov_max_deg does not hold (170, 90, 10): zoom runs "
              "from 10 to 170");
}

TEST(FovOrderWarningTest, NoWarningAfterAPush) {
    for (FovField const f : {FovField::k_min, FovField::k_rest, FovField::k_max}) {
        Trio const t = pushed({150, 90, 30}, f);
        EXPECT_EQ(fovOrderWarning(t.min, t.rest, t.max), std::nullopt);
    }
}

}  // namespace
}  // namespace unbound
