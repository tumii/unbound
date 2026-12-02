/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/shell/view_policy.hpp"

#include <gtest/gtest.h>

namespace unbound::app {
namespace {

// forcesMouselook holds for exactly one of the eight input combinations: a networked,
// unclamped session whose server forbids the slice view.
TEST(ViewPolicyTest, ForcesMouselookOnlyForNetworkedUnclampedNoSliceSessions) {
    for (bool const networked : {false, true}) {
        for (bool const clamped : {false, true}) {
            for (bool const allowed : {false, true}) {
                ViewPolicyInputs const in{networked, clamped, allowed};
                bool const expected = networked && !clamped && !allowed;
                EXPECT_EQ(forcesMouselook(in), expected)
                    << "networked=" << networked << " clamped=" << clamped
                    << " allowed=" << allowed;
            }
        }
    }
}

TEST(ViewPolicyTest, SliceToggleAllowedIsTheNegationOfForcesMouselook) {
    for (bool const networked : {false, true}) {
        for (bool const clamped : {false, true}) {
            for (bool const allowed : {false, true}) {
                ViewPolicyInputs const in{networked, clamped, allowed};
                EXPECT_NE(sliceToggleAllowed(in), forcesMouselook(in))
                    << "networked=" << networked << " clamped=" << clamped
                    << " allowed=" << allowed;
            }
        }
    }
}

TEST(ViewPolicyTest, SliceViewAllowedByClampIsFalseOnlyForNoSlice) {
    EXPECT_TRUE(sliceViewAllowedByClamp("none"));
    EXPECT_TRUE(sliceViewAllowedByClamp("y0"));
    EXPECT_FALSE(sliceViewAllowedByClamp("no_slice"));
    EXPECT_TRUE(sliceViewAllowedByClamp("sometimes"));
    EXPECT_TRUE(sliceViewAllowedByClamp(""));
}

TEST(ViewPolicyTest, DefaultInputsDoNotForceMouselook) {
    EXPECT_FALSE(forcesMouselook(ViewPolicyInputs{}));
    EXPECT_TRUE(sliceToggleAllowed(ViewPolicyInputs{}));
}

}  // namespace
}  // namespace unbound::app
