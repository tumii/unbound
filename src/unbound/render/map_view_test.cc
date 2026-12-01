/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/map_view.hpp"

#include <gtest/gtest.h>

#include <cmath>

#include "src/unbound/render/view_tuning.hpp"

// MapViewState's zoom/pan contract: zoomMapView clamps to [1, k_map_zoom_max] and snaps the centre
// back to (0, 0) on reaching zoom 1; panMapView converts a screen delta to a world delta at the
// current zoom and clamps the centre inside the fit extent.
namespace unbound::render {
namespace {

TEST(ZoomMapViewTest, ZeroNotchesIsANoOp) {
    MapViewState state;
    state.zoom = 2.0;
    state.center_x_mm = 100.0;
    zoomMapView(&state, 0.0);
    EXPECT_DOUBLE_EQ(state.zoom, 2.0);
    EXPECT_DOUBLE_EQ(state.center_x_mm, 100.0);
}

TEST(ZoomMapViewTest, OneNotchMultipliesByTheStep) {
    MapViewState state;
    zoomMapView(&state, 1.0);
    EXPECT_DOUBLE_EQ(state.zoom, k_map_zoom_step);
}

TEST(ZoomMapViewTest, ClampsAtTheMaxAfterManyNotches) {
    MapViewState state;
    zoomMapView(&state, 100.0);
    EXPECT_DOUBLE_EQ(state.zoom, k_map_zoom_max);
}

TEST(ZoomMapViewTest, ZoomingOutFromOneStaysAtOneAndSnapsTheCentre) {
    MapViewState state;
    state.zoom = 1.0;
    state.center_x_mm = 50.0;
    state.center_y_mm = -20.0;
    zoomMapView(&state, -1.0);
    EXPECT_DOUBLE_EQ(state.zoom, 1.0);
    EXPECT_DOUBLE_EQ(state.center_x_mm, 0.0);
    EXPECT_DOUBLE_EQ(state.center_y_mm, 0.0);
}

TEST(ZoomMapViewTest, FractionalNotchIsHonoured) {
    MapViewState state;
    zoomMapView(&state, 0.5);
    EXPECT_NEAR(state.zoom, std::pow(k_map_zoom_step, 0.5), 1e-9);
}

TEST(PanMapViewTest, AtZoomOneCentreStaysAtOriginForAnyDelta) {
    MapViewState state;
    state.zoom = 1.0;
    panMapView(&state, 500.0, -500.0, 1.0, 1000.0, 1000.0);
    EXPECT_DOUBLE_EQ(state.center_x_mm, 0.0);
    EXPECT_DOUBLE_EQ(state.center_y_mm, 0.0);
}

TEST(PanMapViewTest, ZoomTwoConvertsScreenDeltaAtHalfTheFitScale) {
    MapViewState state;
    state.zoom = 2.0;
    panMapView(&state, 10.0, 0.0, 1.0, 1000.0, 1000.0);
    EXPECT_DOUBLE_EQ(state.center_x_mm, -5.0);

    MapViewState state_y;
    state_y.zoom = 2.0;
    panMapView(&state_y, 0.0, 10.0, 1.0, 1000.0, 1000.0);
    EXPECT_DOUBLE_EQ(state_y.center_y_mm, 5.0);
}

TEST(PanMapViewTest, ClampsToHalfExtentTimesOneMinusOneOverZoomOnBothSigns) {
    MapViewState state;
    state.zoom = 2.0;
    panMapView(&state, 1'000'000.0, 0.0, 1.0, 1000.0, 1000.0);
    EXPECT_DOUBLE_EQ(state.center_x_mm, -1000.0 * (1.0 - 1.0 / 2.0));

    MapViewState state2;
    state2.zoom = 2.0;
    panMapView(&state2, -1'000'000.0, 0.0, 1.0, 1000.0, 1000.0);
    EXPECT_DOUBLE_EQ(state2.center_x_mm, 1000.0 * (1.0 - 1.0 / 2.0));
}

TEST(MapViewConstantsTest, ZoomStepMatchesTheChaseDollyStep) {
    EXPECT_DOUBLE_EQ(k_map_zoom_step, k_chase_dolly_step);
}

}  // namespace
}  // namespace unbound::render
