/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <cstdint>

#include "src/unbound/render/hud_common.hpp"
#include "src/unbound/render/hud_overlay_tuning.hpp"
#include "src/unbound/render/session_types.hpp"
#include "src/unbound/session/session_sounds.hpp"
#include "src/unbound/session/session_view.hpp"
#include "src/unbound/sync/snapshot_buffer.hpp"
#include "unbound/state/events.hpp"

// Hit-marker stages end to end: a builder filled the way the joined client and the authoritative
// paths fill it, published, read back the way the render thread reads it, and judged by
// hitMarkersShown.
namespace unbound {
namespace {

constexpr std::int64_t k_t = 5'000'000'000;
constexpr std::int64_t k_d = render::k_hitmarker_duration_ns;
constexpr std::int64_t k_ms = 1'000'000;

render::HitMarkersShown shownAt(SessionViewBuilder& builder, std::int64_t now_ns) {
    SnapshotBuffer<SessionView> buffer;
    builder.publish(&buffer);
    return render::hitMarkersShown(buffer.read().hit, now_ns);
}

TEST(HitMarkerStagesSmokeTest, AJoinedClientShowsPredictedThenBothThenConfirmed) {
    SessionViewBuilder builder;
    builder.setPredictedHit(k_t);
    render::HitMarkersShown const predicted_only = shownAt(builder, k_t + 50 * k_ms);
    EXPECT_TRUE(predicted_only.predicted);
    EXPECT_FALSE(predicted_only.confirmed);

    builder.setConfirmedHit(k_t + 100 * k_ms, false);
    render::HitMarkersShown const both = shownAt(builder, k_t + 150 * k_ms);
    EXPECT_TRUE(both.predicted);
    EXPECT_TRUE(both.confirmed);

    render::HitMarkersShown const confirmed_only = shownAt(builder, k_t + k_d + 50 * k_ms);
    EXPECT_FALSE(confirmed_only.predicted);
    EXPECT_TRUE(confirmed_only.confirmed);
}

TEST(HitMarkerStagesSmokeTest, TheAuthoritativePathShowsOnlyTheConfirmedStage) {
    SessionViewBuilder builder;
    WorldStepEvents events;
    DamageEvent hit;
    hit.source_owner = 0;
    hit.target_agent = 5;
    hit.amount = 10;
    events.damage.push_back(hit);
    publishHitConfirmation(events, /*local_agent_id=*/0, k_t, &builder);
    render::HitMarkersShown const shown = shownAt(builder, k_t + 50 * k_ms);
    EXPECT_FALSE(shown.predicted);
    EXPECT_TRUE(shown.confirmed);
}

}  // namespace
}  // namespace unbound
