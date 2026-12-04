/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/ui/voice_menu.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "src/unbound/ui/voice_grid.hpp"
#include "unbound/game/player_role.hpp"
#include "unbound/game/poll_state.hpp"
#include "unbound/game/voice_line.hpp"
#include "unbound/game/voice_rules.hpp"

namespace unbound::ui {
namespace {

constexpr VoiceCall k_vgs{VoiceLineId::k_shazbot, VoiceAudience::k_all, VoicePlacement::k_radio};
constexpr VoiceCall k_vvs{VoiceLineId::k_shazbot, VoiceAudience::k_nearby,
                          VoicePlacement::k_positional};
constexpr VoiceCall k_vbs{VoiceLineId::k_shazbot, VoiceAudience::k_team, VoicePlacement::k_radio};

// Every combination of the three poll flags, without a role.
std::vector<VoiceMenuAvailability> everyAvailability() {
    std::vector<VoiceMenuAvailability> all;
    for (int bits = 0; bits < 8; ++bits) {
        all.push_back({(bits & 1) != 0, (bits & 2) != 0, (bits & 4) != 0});
    }
    return all;
}

// The default grid names: each canonical letter as a string.
std::array<std::string, k_voice_grid_size> defaultGridKeys() {
    std::array<std::string, k_voice_grid_size> keys;
    for (std::size_t i = 0; i < keys.size(); ++i) keys[i] = std::string(1, k_voice_grid_letters[i]);
    return keys;
}

TEST(VoiceMenuOpenTest, TheRootAndTheCategoriesAreOpenAndLeavesAreNot) {
    for (VoiceMenuAvailability const a : everyAvailability()) {
        for (std::string_view const path : {"V", "VV", "VG", "VB", "VF", "VT", "VC"}) {
            EXPECT_TRUE(voiceMenuOpen(path, a)) << path;
        }
        for (std::string_view const path : {"", "G", "vg", "VX", "VGS", "VW", "VY", "VR"}) {
            EXPECT_FALSE(voiceMenuOpen(path, a)) << path;
        }
    }
}

TEST(StepVoiceMenuTest, ShazbotSaysItsCallOnEachBasicsPage) {
    for (VoiceMenuAvailability const a : everyAvailability()) {
        EXPECT_EQ(std::get<VoiceMenuSay>(stepVoiceMenu("VG", 'S', a)).call, k_vgs);
        EXPECT_EQ(std::get<VoiceMenuSay>(stepVoiceMenu("VV", 'S', a)).call, k_vvs);
        EXPECT_EQ(std::get<VoiceMenuSay>(stepVoiceMenu("VB", 'S', a)).call, k_vbs);
    }
}

TEST(StepVoiceMenuTest, AtTheRootWYAndNActOnlyWhenAvailable) {
    for (VoiceMenuAvailability const a : everyAvailability()) {
        VoiceMenuStep const w = stepVoiceMenu(k_voice_menu_root, 'W', a);
        EXPECT_EQ(std::holds_alternative<VoiceMenuAct>(w), a.ready);
        VoiceMenuStep const y = stepVoiceMenu(k_voice_menu_root, 'Y', a);
        EXPECT_EQ(std::holds_alternative<VoiceMenuAct>(y), a.vote);
        EXPECT_TRUE(
            std::holds_alternative<VoiceMenuMiss>(stepVoiceMenu(k_voice_menu_root, 'R', a)));
    }
}

TEST(StepVoiceMenuTest, ACapperRoutePageSaysTheTimedRoute) {
    VoiceMenuAvailability a;
    a.role = PlayerRole::k_capper;
    ASSERT_TRUE(voiceMenuOpen("VRWS", a));
    VoiceCall const expected{VoiceLineId::k_grab_route, VoiceAudience::k_team,
                             VoicePlacement::k_radio,   VoiceDirection::k_front,
                             VoiceDirection::k_back,    4};
    EXPECT_EQ(std::get<VoiceMenuSay>(stepVoiceMenu("VRWS", '4', a)).call, expected);
    EXPECT_EQ(voiceMenuPath(expected), std::optional<std::string>{"VRWS4"});
}

TEST(VoiceChatTextTest, PrefixesThePathInBrackets) {
    std::string const text{voiceLineDescription(VoiceLineId::k_shazbot).text};
    EXPECT_EQ(voiceChatText(k_vgs), "[VGS] " + text);
    EXPECT_EQ(voiceChatText(k_vvs), "[VVS] " + text);
    EXPECT_EQ(voiceChatText(
                  {VoiceLineId::k_shazbot, VoiceAudience::k_team, VoicePlacement::k_positional}),
              text);
}

// A call of `line` with the arguments its shape requires (first key front, second back).
VoiceCall argumentCall(VoiceLineId line, std::uint8_t time_step) {
    VoiceArgShape const shape = voiceLineDescription(line).shape;
    VoiceCall call{line, VoiceAudience::k_team, VoicePlacement::k_radio};
    if (shape == VoiceArgShape::k_direction || shape == VoiceArgShape::k_direction_time ||
        shape == VoiceArgShape::k_two_directions_time) {
        call.direction = VoiceDirection::k_front;
    }
    if (shape == VoiceArgShape::k_two_directions_time) call.direction2 = VoiceDirection::k_back;
    if (shape != VoiceArgShape::k_none && shape != VoiceArgShape::k_direction) {
        call.time_step = time_step;
    }
    return call;
}

TEST(VoiceChatTextTest, EveryLineIsItsPathInBracketsAndItsCallText) {
    for (std::size_t i = 0; i < static_cast<std::size_t>(VoiceLineId::k_count); ++i) {
        for (std::uint8_t step : {std::uint8_t{0}, std::uint8_t{2}}) {
            VoiceCall const call = argumentCall(static_cast<VoiceLineId>(i), step);
            std::optional<std::string> const path = voiceMenuPath(call);
            std::string const text = voiceCallText(call);
            EXPECT_EQ(voiceChatText(call), path ? "[" + *path + "] " + text : text) << i;
        }
    }
}

TEST(VoiceChatTextTest, AParametricLineWithoutAPathIsItsFilledText) {
    VoiceCall const call{VoiceLineId::k_grab_exit, VoiceAudience::k_all,   VoicePlacement::k_radio,
                         VoiceDirection::k_west,   VoiceDirection::k_none, 2};
    ASSERT_FALSE(voiceMenuPath(call).has_value());
    EXPECT_EQ(voiceChatText(call), "Grabbing, exit west, in 10s");
}

TEST(VoiceMenuViewTest, TitlesAndTheReadyRow) {
    std::array<std::string, k_voice_grid_size> const keys = defaultGridKeys();
    EXPECT_EQ(voiceMenuView("VB", {}, keys).title, "VB Basics");
    VoiceMenuView const unready = voiceMenuView(k_voice_menu_root, {false, true, true}, keys);
    ASSERT_FALSE(unready.rows.empty());
    EXPECT_EQ(unready.rows.front().label, "Unready");
    EXPECT_EQ(unready.rows.front().key, "W");
}

TEST(VoiceMenuAvailabilityTest, AnEmptyStateOffersNothing) {
    EXPECT_EQ(voiceMenuAvailability(PollState{}), VoiceMenuAvailability{});
}

TEST(VoiceMenuAvailabilityTest, AVoteOffersTheBallotsOnly) {
    PollState state;
    state.vote = VotePoll{.question = "q", .yes = 1, .eligible = 3, .needed = 2};
    EXPECT_EQ(voiceMenuAvailability(state), (VoiceMenuAvailability{true, false, false}));
}

TEST(VoiceMenuAvailabilityTest, ReadyNeedsOwnCounts) {
    PollState state;
    state.ready = ReadyPoll{.rows = {{1, 2, 0}}, .own_ready = false, .own_counts = true};
    EXPECT_EQ(voiceMenuAvailability(state), (VoiceMenuAvailability{false, true, false}));
    state.ready->own_counts = false;
    EXPECT_FALSE(voiceMenuAvailability(state).ready);
    EXPECT_FALSE(voiceMenuAvailability(state).vote);
}

TEST(VoiceMenuAvailabilityTest, OwnReadyIsCopiedFromTheReadyStanding) {
    PollState state;
    state.ready = ReadyPoll{.rows = {{1, 2, 1}}, .own_ready = true, .own_counts = true};
    EXPECT_EQ(voiceMenuAvailability(state), (VoiceMenuAvailability{false, true, true}));
    state.ready->own_ready = false;
    EXPECT_FALSE(voiceMenuAvailability(state).own_ready);
    // own_ready follows the standing even when the viewer does not count.
    state.ready = ReadyPoll{.rows = {{1, 2, 1}}, .own_ready = true, .own_counts = false};
    EXPECT_TRUE(voiceMenuAvailability(state).own_ready);
}

TEST(VoiceMenuAvailabilityTest, AVoteAndAReadyStandingOfferBoth) {
    PollState state;
    state.vote = VotePoll{.question = "q", .eligible = 2, .needed = 2};
    state.ready = ReadyPoll{.rows = {{1, 2, 1}}, .own_ready = true, .own_counts = true};
    EXPECT_EQ(voiceMenuAvailability(state), (VoiceMenuAvailability{true, true, true}));
}

}  // namespace
}  // namespace unbound::ui
