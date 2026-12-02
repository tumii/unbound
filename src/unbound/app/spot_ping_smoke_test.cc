/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <deque>
#include <vector>

#include "src/unbound/render/minimap_layout.hpp"
#include "src/unbound/render/renderer_api.hpp"
#include "src/unbound/render/session_types.hpp"
#include "src/unbound/render/view_state.hpp"
#include "src/unbound/session/session_feed.hpp"
#include "src/unbound/session/session_view.hpp"
#include "src/unbound/shell/spot_pings.hpp"
#include "src/unbound/world/chat.hpp"
#include "src/unbound/world/color_palette.hpp"
#include "src/unbound/world/color_scheme.hpp"
#include "unbound/common/color.hpp"

// A spot callout published the way the session threads publish chat, read back the way the app
// builds HudState::spot_pings, and timed by the minimap's spot-ping functions.
namespace unbound {
namespace {

constexpr std::uint64_t k_spotter = 7;
constexpr std::uint64_t k_target = 42;
constexpr std::uint8_t k_team = 1;
constexpr std::int64_t k_published_at = 5'000'000'000;
// A quarter of the duration: the start of an on-phase (4 on-phases per duration).
constexpr std::int64_t k_early_age_ns = render::k_spot_ping_duration_ns / 4;

// spot_pings.hpp's documented channel conversion: lround(clamp(c, 0, 1) * 255), alpha 255.
Color converted(RenderColor const& c) {
    auto channel = [](float v) {
        return static_cast<std::uint8_t>(std::lround(std::clamp(v, 0.0f, 1.0f) * 255.0f));
    };
    return Color{channel(c.r), channel(c.g), channel(c.b), 255};
}

class SpotPingSmokeTest : public ::testing::Test {
   protected:
    void SetUp() override {
        ChatLine line{k_spotter, ChatScope::k_team, "Spotted enemy"};
        line.spotted_agent = k_target;
        publishChatLine(line, k_published_at, &m_ring, &m_builder);
        RenderAgent spotter;
        spotter.state.spawn.agent_id = k_spotter;
        spotter.colors.player = RenderColor{0.25f, 0.75f, 0.5f, 1.0f};
        m_scene.agents.push_back(spotter);
    }

    std::vector<HudSpotPing> pingsAt(std::int64_t now_ns) const {
        return shell::spotPingsFrom(*m_builder.current().chat, {}, k_team, m_scene, m_palette,
                                    now_ns);
    }

    std::deque<ChatLineTag> m_ring;
    SessionViewBuilder m_builder;
    FrameScene m_scene;
    ColorPalette m_palette = buildColorPalette(ColorSettings{}, ColorViewer{});
};

TEST_F(SpotPingSmokeTest, EarlyInTheDurationThePingRunsAndPulses) {
    std::vector<HudSpotPing> const pings = pingsAt(k_published_at + k_early_age_ns);
    ASSERT_EQ(pings.size(), 1u);
    HudSpotPing const& ping = pings[0];
    EXPECT_EQ(ping.spotter, k_spotter);
    EXPECT_EQ(ping.target, k_target);
    EXPECT_EQ(ping.age_ns, k_early_age_ns);
    EXPECT_EQ(ping.color, converted(m_scene.agents[0].colors.player));
    EXPECT_TRUE(render::spotPingActive(ping.age_ns));
    EXPECT_TRUE(render::spotPingPulseOn(ping.age_ns));
    double const ppm = 0.002;
    float const symbol = 4.0f;
    float const start = static_cast<float>(render::k_spot_ping_radius_mm * ppm);
    ASSERT_GT(start, symbol);
    float const radius = render::spotPingRadiusPx(ping.age_ns, ppm, symbol);
    EXPECT_GT(radius, symbol);
    EXPECT_LT(radius, start);
}

TEST_F(SpotPingSmokeTest, OneDurationAfterTheCalloutThePingIsReturnedButNoLongerRuns) {
    std::vector<HudSpotPing> const pings =
        pingsAt(k_published_at + render::k_spot_ping_duration_ns);
    ASSERT_EQ(pings.size(), 1u);
    EXPECT_EQ(pings[0].age_ns, render::k_spot_ping_duration_ns);
    EXPECT_FALSE(render::spotPingActive(pings[0].age_ns));
}

}  // namespace
}  // namespace unbound
