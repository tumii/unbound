/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/shell/spot_pings.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

#include "src/unbound/render/renderer_api.hpp"
#include "src/unbound/render/session_types.hpp"
#include "src/unbound/render/view_state.hpp"
#include "src/unbound/world/color_palette.hpp"
#include "src/unbound/world/color_scheme.hpp"
#include "unbound/common/color.hpp"

// spotPingsFrom: one HudSpotPing per spot line of the published chat ring, coloured with the
// spotter's sceneAgentColors(...).player.
namespace unbound::shell {
namespace {

constexpr std::int64_t k_now = 10'000'000'000;
constexpr std::uint8_t k_local_team = 1;

// The header's documented channel conversion: lround(clamp(c, 0, 1) * 255), alpha 255.
Color converted(RenderColor const& c) {
    auto channel = [](float v) {
        return static_cast<std::uint8_t>(std::lround(std::clamp(v, 0.0f, 1.0f) * 255.0f));
    };
    return Color{channel(c.r), channel(c.g), channel(c.b), 255};
}

ChatLineTag spotLine(std::uint64_t from, std::uint64_t target, std::int64_t at) {
    ChatLineTag line;
    line.from_agent = from;
    line.scope = ChatScope::k_team;
    line.text = "Spotted";
    line.received_at_ns = at;
    line.spotted_agent = target;
    return line;
}

ColorPalette defaultPalette() { return buildColorPalette(ColorSettings{}, ColorViewer{}); }

TEST(SpotPingsFromTest, EmptyRingGivesNothing) {
    EXPECT_TRUE(spotPingsFrom({}, {}, k_local_team, FrameScene{}, defaultPalette(), k_now).empty());
}

TEST(SpotPingsFromTest, NonSpotLineGivesNothing) {
    ChatLineTag typed;
    typed.from_agent = 3;
    typed.text = "hello";
    typed.received_at_ns = k_now - 1;
    EXPECT_TRUE(
        spotPingsFrom({typed}, {}, k_local_team, FrameScene{}, defaultPalette(), k_now).empty());
}

TEST(SpotPingsFromTest, SpotterInSceneAgentsTakesThatAgentsPlayerColour) {
    FrameScene scene;
    RenderAgent agent;
    agent.state.spawn.agent_id = 7;
    agent.colors.player = RenderColor{0.2f, 0.4f, 0.6f, 0.5f};
    scene.agents.push_back(agent);
    std::vector<HudSpotPing> const pings = spotPingsFrom(
        {spotLine(7, 9, k_now - 300)}, {}, k_local_team, scene, defaultPalette(), k_now);
    ASSERT_EQ(pings.size(), 1u);
    EXPECT_EQ(pings[0].spotter, 7u);
    EXPECT_EQ(pings[0].target, 9u);
    EXPECT_EQ(pings[0].age_ns, 300);
    EXPECT_EQ(pings[0].color, converted(agent.colors.player));
}

TEST(SpotPingsFromTest, EgoWithBodyTakesEgoPlayerColour) {
    FrameScene scene;
    scene.ego_has_body = true;
    scene.ego.spawn.agent_id = 0;
    scene.ego_colors.player = RenderColor{0.9f, 0.1f, 0.3f, 1.0f};
    std::vector<HudSpotPing> const pings =
        spotPingsFrom({spotLine(0, 4, k_now)}, {}, k_local_team, scene, defaultPalette(), k_now);
    ASSERT_EQ(pings.size(), 1u);
    EXPECT_EQ(pings[0].age_ns, 0);
    EXPECT_EQ(pings[0].color, converted(scene.ego_colors.player));
}

TEST(SpotPingsFromTest, SpotterAbsentFromSceneTakesItsStatsTeamColour) {
    ColorPalette const palette = defaultPalette();
    ASSERT_NE(paletteTeam(palette, 2).player, paletteTeam(palette, k_local_team).player);
    PlayerScore other;
    other.agent_id = 1;
    other.team_id = k_local_team;
    PlayerScore row;
    row.agent_id = 8;
    row.team_id = 2;
    FrameScene const scene;
    std::vector<HudSpotPing> const pings = spotPingsFrom({spotLine(8, 9, k_now - 5)}, {other, row},
                                                         k_local_team, scene, palette, k_now);
    ASSERT_EQ(pings.size(), 1u);
    EXPECT_EQ(pings[0].color, converted(renderAgentColorsOf(paletteTeam(palette, 2)).player));
}

TEST(SpotPingsFromTest, SpotterAbsentFromSceneAndStatsTakesTheLocalTeamColour) {
    ColorPalette const palette = defaultPalette();
    FrameScene const scene;
    std::vector<HudSpotPing> const pings =
        spotPingsFrom({spotLine(8, 9, k_now)}, {}, k_local_team, scene, palette, k_now);
    ASSERT_EQ(pings.size(), 1u);
    EXPECT_EQ(pings[0].color, converted(sceneAgentColors(scene, palette, 8, k_local_team).player));
}

TEST(SpotPingsFromTest, LineStampedAfterNowIsDropped) {
    EXPECT_TRUE(spotPingsFrom({spotLine(7, 9, k_now + 1)}, {}, k_local_team, FrameScene{},
                              defaultPalette(), k_now)
                    .empty());
}

TEST(SpotPingsFromTest, OldLinesAreNotCapped) {
    std::vector<HudSpotPing> const pings =
        spotPingsFrom({spotLine(7, 9, 0)}, {}, k_local_team, FrameScene{}, defaultPalette(), k_now);
    ASSERT_EQ(pings.size(), 1u);
    EXPECT_EQ(pings[0].age_ns, k_now);
}

TEST(SpotPingsFromTest, TwoSpotLinesKeepChatOrderAndSkipOthers) {
    ChatLineTag typed;
    typed.from_agent = 5;
    typed.received_at_ns = k_now - 150;
    std::vector<HudSpotPing> const pings =
        spotPingsFrom({spotLine(3, 30, k_now - 200), typed, spotLine(4, 40, k_now - 100)}, {},
                      k_local_team, FrameScene{}, defaultPalette(), k_now);
    ASSERT_EQ(pings.size(), 2u);
    EXPECT_EQ(pings[0].spotter, 3u);
    EXPECT_EQ(pings[0].target, 30u);
    EXPECT_EQ(pings[0].age_ns, 200);
    EXPECT_EQ(pings[1].spotter, 4u);
    EXPECT_EQ(pings[1].target, 40u);
    EXPECT_EQ(pings[1].age_ns, 100);
}

}  // namespace
}  // namespace unbound::shell
