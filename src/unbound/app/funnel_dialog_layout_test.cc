#include "src/unbound/app/funnel_dialog_layout.hpp"

#include <gtest/gtest.h>

namespace unbound::app {
namespace {

TEST(FunnelDialogLayoutTest, PanelShownStacksBelowItPlusGap) {
    EXPECT_FLOAT_EQ(joinPromptAnchorY(/*loadout_panel_shown=*/true,
                                      /*loadout_panel_height_px=*/200.0f,
                                      /*top_margin_px=*/16.0f, /*gap_px=*/16.0f),
                    16.0f + 200.0f + 16.0f);
}

TEST(FunnelDialogLayoutTest, PanelHiddenFallsBackToTopMargin) {
    // The panel's stale height (from a frame where it was up) must not leak
    // into the anchor once it stops drawing -- e.g. F8 mid-life, where the
    // funnel is watching but the Loadout panel's own `!playing` guard is false.
    EXPECT_FLOAT_EQ(joinPromptAnchorY(/*loadout_panel_shown=*/false,
                                      /*loadout_panel_height_px=*/999.0f,
                                      /*top_margin_px=*/12.0f, /*gap_px=*/16.0f),
                    12.0f);
}

TEST(FunnelDialogLayoutTest, ZeroHeightPanelStillLeavesTheGap) {
    EXPECT_FLOAT_EQ(joinPromptAnchorY(/*loadout_panel_shown=*/true,
                                      /*loadout_panel_height_px=*/0.0f,
                                      /*top_margin_px=*/10.0f, /*gap_px=*/5.0f),
                    15.0f);
}

}  // namespace
}  // namespace unbound::app
