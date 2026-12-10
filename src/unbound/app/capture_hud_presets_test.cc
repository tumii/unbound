/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <optional>
#include <set>
#include <string>

#include "src/unbound/app/replay_capture.hpp"
#include "src/unbound/config/game_config.hpp"
#include "src/unbound/render/hud_layout.hpp"
#include "src/unbound/shell/hud_state.hpp"

// The shipped capture HUD presets (configs/{no,video,pov}.hud.cfg) load through applyCaptureHud
// and hold the spectator element types a capture of that kind shows, never the replay controls.
namespace unbound::app {
namespace {

using render::HudElementType;

render::HudLayout presetLayout(std::string const& set) {
    GameConfig config;
    std::optional<std::string> const error = applyCaptureHud("configs", set, &config);
    EXPECT_EQ(error, std::nullopt) << set;
    return render::parseHudLayout(spectatorHudLinesFromConfig(config));
}

std::multiset<HudElementType> typesOf(render::HudLayout const& layout) {
    std::multiset<HudElementType> types;
    for (render::HudElement const& e : layout.elements) types.insert(e.type);
    return types;
}

void expectNoReplayControls(std::multiset<HudElementType> const& types) {
    for (HudElementType const t : {HudElementType::k_timeline, HudElementType::k_transport,
                                   HudElementType::k_speed_dial, HudElementType::k_player_list}) {
        EXPECT_EQ(types.count(t), 0U) << static_cast<int>(t);
    }
}

TEST(CaptureHudPresetsTest, NoPresetHoldsNoSpectatorElement) {
    render::HudLayout const layout = presetLayout("no");
    EXPECT_TRUE(layout.errors.empty());
    EXPECT_TRUE(layout.elements.empty());
}

TEST(CaptureHudPresetsTest, NoPresetIsACleanPictureAndTheOthersAreNot) {
    EXPECT_FALSE(render::hasEnabledElement(presetLayout("no")));
    EXPECT_TRUE(render::hasEnabledElement(presetLayout("video")));
    EXPECT_TRUE(render::hasEnabledElement(presetLayout("pov")));
}

TEST(CaptureHudPresetsTest, VideoPresetHoldsScoreEventlogAnnounceAndTheMatchBannersOnly) {
    render::HudLayout const layout = presetLayout("video");
    EXPECT_TRUE(layout.errors.empty());
    std::multiset<HudElementType> const types = typesOf(layout);
    EXPECT_EQ(std::set<HudElementType>(types.begin(), types.end()),
              (std::set<HudElementType>{HudElementType::k_score, HudElementType::k_eventlog,
                                        HudElementType::k_announce, HudElementType::k_banner,
                                        HudElementType::k_match_strip}));
    expectNoReplayControls(types);
}

TEST(CaptureHudPresetsTest, PovPresetHoldsThePlayerHudElementsAndTheMatchBanners) {
    render::HudLayout const layout = presetLayout("pov");
    EXPECT_TRUE(layout.errors.empty());
    std::multiset<HudElementType> const types = typesOf(layout);
    EXPECT_EQ(types.size(), 17U);
    EXPECT_EQ(
        std::set<HudElementType>(types.begin(), types.end()),
        (std::set<HudElementType>{
            HudElementType::k_panel, HudElementType::k_bar, HudElementType::k_weapons,
            HudElementType::k_chat, HudElementType::k_crosshair, HudElementType::k_minimap,
            HudElementType::k_score, HudElementType::k_compass, HudElementType::k_announce,
            HudElementType::k_eventlog, HudElementType::k_banner, HudElementType::k_match_strip}));
    expectNoReplayControls(types);
}

}  // namespace
}  // namespace unbound::app
