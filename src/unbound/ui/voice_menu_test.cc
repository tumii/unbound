/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/ui/voice_menu.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "unbound/game/poll_state.hpp"
#include "unbound/game/voice_line.hpp"
#include "unbound/game/voice_rules.hpp"

namespace unbound::ui {
namespace {

constexpr VoiceCall k_vgs{VoiceLineId::k_shazbot, VoiceAudience::k_all, VoicePlacement::k_radio};
constexpr VoiceCall k_vvs{VoiceLineId::k_shazbot, VoiceAudience::k_nearby,
                          VoicePlacement::k_positional};

bool isLeaf(VoiceMenuNode const& n) { return n.call.has_value() || n.action.has_value(); }

constexpr VoiceMenuAvailability k_all_available{true, true, false};

TEST(VoiceMenuTreeTest, KeepsItsStructuralInvariants) {
    ASSERT_FALSE(k_voice_menu.empty());
    EXPECT_EQ(k_voice_menu[k_voice_menu_root].letter, 'V');
    EXPECT_FALSE(k_voice_menu[k_voice_menu_root].call.has_value());
    std::vector<int> parents(k_voice_menu.size(), 0);
    std::vector<VoiceCall> leaf_calls;
    std::vector<PollAction> leaf_actions;
    for (std::size_t i = 0; i < k_voice_menu.size(); ++i) {
        VoiceMenuNode const& n = k_voice_menu[i];
        if (isLeaf(n)) {
            EXPECT_EQ(n.child_count, 0) << i;
            EXPECT_NE(n.call.has_value(), n.action.has_value()) << i;
            if (n.action.has_value()) {
                for (PollAction const a : leaf_actions) EXPECT_NE(a, *n.action) << i;
                leaf_actions.push_back(*n.action);
            }
            if (!n.call.has_value()) continue;
            for (VoiceCall const& c : leaf_calls) EXPECT_FALSE(c == *n.call) << i;
            leaf_calls.push_back(*n.call);
            continue;
        }
        EXPECT_FALSE(n.call.has_value()) << i;
        EXPECT_FALSE(n.action.has_value()) << i;
        EXPECT_GE(n.child_count, 1) << i;
        ASSERT_LE(std::size_t{n.first_child} + n.child_count, k_voice_menu.size()) << i;
        for (std::size_t c = n.first_child; c < std::size_t{n.first_child} + n.child_count; ++c) {
            ++parents[c];
            EXPECT_GE(k_voice_menu[c].letter, 'A');
            EXPECT_LE(k_voice_menu[c].letter, 'Z');
            for (std::size_t d = c + 1; d < std::size_t{n.first_child} + n.child_count; ++d) {
                EXPECT_NE(k_voice_menu[c].letter, k_voice_menu[d].letter) << c << " " << d;
            }
        }
    }
    EXPECT_EQ(parents[k_voice_menu_root], 0);
    for (std::size_t i = 1; i < k_voice_menu.size(); ++i) EXPECT_EQ(parents[i], 1) << i;
}

TEST(StepVoiceMenuTest, EveryChildLetterDescendsOrSays) {
    for (std::size_t at = 0; at < k_voice_menu.size(); ++at) {
        VoiceMenuNode const& n = k_voice_menu[at];
        if (isLeaf(n)) continue;
        for (std::size_t c = n.first_child; c < std::size_t{n.first_child} + n.child_count; ++c) {
            VoiceMenuStep const step = stepVoiceMenu(static_cast<VoiceMenuNodeId>(at),
                                                     k_voice_menu[c].letter, k_all_available);
            if (k_voice_menu[c].action.has_value()) {
                ASSERT_TRUE(std::holds_alternative<VoiceMenuAct>(step)) << at << "->" << c;
                EXPECT_EQ(std::get<VoiceMenuAct>(step).action, *k_voice_menu[c].action);
            } else if (isLeaf(k_voice_menu[c])) {
                ASSERT_TRUE(std::holds_alternative<VoiceMenuSay>(step)) << at << "->" << c;
                EXPECT_EQ(std::get<VoiceMenuSay>(step).call, *k_voice_menu[c].call);
            } else {
                ASSERT_TRUE(std::holds_alternative<VoiceMenuDescend>(step)) << at << "->" << c;
                EXPECT_EQ(std::get<VoiceMenuDescend>(step).node, c);
            }
        }
    }
}

TEST(StepVoiceMenuTest, OtherLettersLowercaseAndNulMiss) {
    for (std::size_t at = 0; at < k_voice_menu.size(); ++at) {
        VoiceMenuNode const& n = k_voice_menu[at];
        if (isLeaf(n)) continue;
        auto const id = static_cast<VoiceMenuNodeId>(at);
        for (char letter = 'A'; letter <= 'Z'; ++letter) {
            bool is_child = false;
            for (std::size_t c = n.first_child; c < std::size_t{n.first_child} + n.child_count;
                 ++c) {
                is_child = is_child || k_voice_menu[c].letter == letter;
            }
            VoiceMenuStep const step = stepVoiceMenu(id, letter, {});
            if (!is_child) EXPECT_TRUE(std::holds_alternative<VoiceMenuMiss>(step)) << letter;
            // Lowercase never matches.
            EXPECT_TRUE(std::holds_alternative<VoiceMenuMiss>(
                stepVoiceMenu(id, static_cast<char>(letter - 'A' + 'a'), {})))
                << letter;
        }
        EXPECT_TRUE(std::holds_alternative<VoiceMenuMiss>(stepVoiceMenu(id, '\0', {})));
        EXPECT_TRUE(std::holds_alternative<VoiceMenuMiss>(stepVoiceMenu(id, '1', {})));
    }
}

TEST(StepVoiceMenuTest, TheDocumentedPathsSayTheirCalls) {
    VoiceMenuStep const g = stepVoiceMenu(k_voice_menu_root, 'G', {});
    ASSERT_TRUE(std::holds_alternative<VoiceMenuDescend>(g));
    VoiceMenuStep const gs = stepVoiceMenu(std::get<VoiceMenuDescend>(g).node, 'S', {});
    ASSERT_TRUE(std::holds_alternative<VoiceMenuSay>(gs));
    EXPECT_EQ(std::get<VoiceMenuSay>(gs).call, k_vgs);

    VoiceMenuStep const v = stepVoiceMenu(k_voice_menu_root, 'V', {});
    ASSERT_TRUE(std::holds_alternative<VoiceMenuDescend>(v));
    VoiceMenuStep const vs = stepVoiceMenu(std::get<VoiceMenuDescend>(v).node, 'S', {});
    ASSERT_TRUE(std::holds_alternative<VoiceMenuSay>(vs));
    EXPECT_EQ(std::get<VoiceMenuSay>(vs).call, k_vvs);
}

TEST(VoiceMenuNodeAtTest, FindsTheRootAndTheGlobalNode) {
    EXPECT_EQ(voiceMenuNodeAt("V"), std::optional<VoiceMenuNodeId>{k_voice_menu_root});
    std::optional<VoiceMenuNodeId> const vg = voiceMenuNodeAt("VG");
    ASSERT_TRUE(vg.has_value());
    VoiceMenuStep const s = stepVoiceMenu(*vg, 'S', {});
    ASSERT_TRUE(std::holds_alternative<VoiceMenuSay>(s));
    EXPECT_EQ(std::get<VoiceMenuSay>(s).call, k_vgs);
}

TEST(VoiceMenuNodeAtTest, RejectsEmptyWrongStartMissesLeavesAndLowercase) {
    EXPECT_FALSE(voiceMenuNodeAt("").has_value());
    EXPECT_FALSE(voiceMenuNodeAt("G").has_value());
    EXPECT_FALSE(voiceMenuNodeAt("VX").has_value());
    EXPECT_FALSE(voiceMenuNodeAt("VGS").has_value());
    EXPECT_FALSE(voiceMenuNodeAt("vg").has_value());
}

TEST(VoiceMenuPathTest, DocumentedCallsHaveTheirPaths) {
    EXPECT_EQ(voiceMenuPath(k_vgs), std::optional<std::string>{"VGS"});
    EXPECT_EQ(voiceMenuPath(k_vvs), std::optional<std::string>{"VVS"});
    EXPECT_FALSE(
        voiceMenuPath({VoiceLineId::k_shazbot, VoiceAudience::k_team, VoicePlacement::k_radio})
            .has_value());
}

TEST(VoiceMenuPathTest, EveryLeafPathRoundTripsThroughNodeAtAndStep) {
    for (VoiceMenuNode const& n : k_voice_menu) {
        if (!n.call.has_value()) continue;
        std::optional<std::string> const path = voiceMenuPath(*n.call);
        ASSERT_TRUE(path.has_value());
        ASSERT_GE(path->size(), 2U);
        std::optional<VoiceMenuNodeId> const parent =
            voiceMenuNodeAt(std::string_view{*path}.substr(0, path->size() - 1));
        ASSERT_TRUE(parent.has_value()) << *path;
        VoiceMenuStep const step = stepVoiceMenu(*parent, path->back(), {});
        ASSERT_TRUE(std::holds_alternative<VoiceMenuSay>(step)) << *path;
        EXPECT_EQ(std::get<VoiceMenuSay>(step).call, *n.call);
    }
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
    VoiceCall const call{VoiceLineId::k_grab_exit, VoiceAudience::k_team,  VoicePlacement::k_radio,
                         VoiceDirection::k_west,   VoiceDirection::k_none, 2};
    ASSERT_FALSE(voiceMenuPath(call).has_value());
    EXPECT_EQ(voiceChatText(call), "Grabbing, exit west, in 10s");
}

TEST(VoiceMenuViewTest, RowsAreTheChildrenInOrderAndTitleStartsWithThePath) {
    for (std::string const path : {"V", "VG", "VV"}) {
        std::optional<VoiceMenuNodeId> const at = voiceMenuNodeAt(path);
        ASSERT_TRUE(at.has_value()) << path;
        VoiceMenuNode const& n = k_voice_menu[*at];
        VoiceMenuView const view = voiceMenuView(*at, k_all_available);
        EXPECT_TRUE(view.title.starts_with(path + " ")) << view.title;
        ASSERT_EQ(view.rows.size(), n.child_count);
        for (std::size_t r = 0; r < view.rows.size(); ++r) {
            VoiceMenuNode const& child = k_voice_menu[n.first_child + r];
            EXPECT_EQ(view.rows[r].letter, child.letter);
            EXPECT_EQ(view.rows[r].label, child.label);
        }
    }
}

// --- the poll entries ---------------------------------------------------------------------------

// Every combination of the three flags.
std::vector<VoiceMenuAvailability> everyAvailability() {
    std::vector<VoiceMenuAvailability> all;
    for (int bits = 0; bits < 8; ++bits) {
        all.push_back({(bits & 1) != 0, (bits & 2) != 0, (bits & 4) != 0});
    }
    return all;
}

// The child of `at` with `letter`, found through the tree, not by index.
std::optional<VoiceMenuNodeId> childWithLetter(VoiceMenuNodeId at, char letter) {
    VoiceMenuNode const& n = k_voice_menu[at];
    for (std::size_t c = n.first_child; c < std::size_t{n.first_child} + n.child_count; ++c) {
        if (k_voice_menu[c].letter == letter) return static_cast<VoiceMenuNodeId>(c);
    }
    return std::nullopt;
}

bool actionAvailable(PollAction action, VoiceMenuAvailability available) {
    return action == PollAction::k_toggle_ready ? available.ready : available.vote;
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

TEST(StepVoiceMenuTest, AtTheRootGAndVDescendUnderEveryAvailability) {
    for (VoiceMenuAvailability const a : everyAvailability()) {
        for (char const letter : {'G', 'V'}) {
            VoiceMenuStep const step = stepVoiceMenu(k_voice_menu_root, letter, a);
            ASSERT_TRUE(std::holds_alternative<VoiceMenuDescend>(step)) << letter;
            EXPECT_EQ(std::get<VoiceMenuDescend>(step).node,
                      childWithLetter(k_voice_menu_root, letter));
        }
    }
}

TEST(StepVoiceMenuTest, AtTheRootYNAndRActOnlyWhenAvailable) {
    struct Entry {
        char letter;
        PollAction action;
    };
    for (VoiceMenuAvailability const a : everyAvailability()) {
        for (Entry const e : {Entry{'Y', PollAction::k_vote_yes}, Entry{'N', PollAction::k_vote_no},
                              Entry{'R', PollAction::k_toggle_ready}}) {
            VoiceMenuStep const step = stepVoiceMenu(k_voice_menu_root, e.letter, a);
            if (actionAvailable(e.action, a)) {
                ASSERT_TRUE(std::holds_alternative<VoiceMenuAct>(step))
                    << e.letter << " vote=" << a.vote << " ready=" << a.ready;
                EXPECT_EQ(std::get<VoiceMenuAct>(step).action, e.action);
            } else {
                EXPECT_TRUE(std::holds_alternative<VoiceMenuMiss>(step))
                    << e.letter << " vote=" << a.vote << " ready=" << a.ready;
            }
        }
    }
}

TEST(StepVoiceMenuTest, AtTheRootUnknownAndLowercaseLettersMissUnderEveryAvailability) {
    for (VoiceMenuAvailability const a : everyAvailability()) {
        for (char const letter : {'X', 'y', 'n', 'r', 'g'}) {
            EXPECT_TRUE(
                std::holds_alternative<VoiceMenuMiss>(stepVoiceMenu(k_voice_menu_root, letter, a)))
                << letter;
        }
    }
}

TEST(StepVoiceMenuTest, ShazbotSaysItsCallUnderEveryAvailability) {
    std::optional<VoiceMenuNodeId> const vg = voiceMenuNodeAt("VG");
    std::optional<VoiceMenuNodeId> const vv = voiceMenuNodeAt("VV");
    ASSERT_TRUE(vg.has_value());
    ASSERT_TRUE(vv.has_value());
    for (VoiceMenuAvailability const a : everyAvailability()) {
        VoiceMenuStep const g = stepVoiceMenu(*vg, 'S', a);
        ASSERT_TRUE(std::holds_alternative<VoiceMenuSay>(g));
        EXPECT_EQ(std::get<VoiceMenuSay>(g).call, k_vgs);
        VoiceMenuStep const v = stepVoiceMenu(*vv, 'S', a);
        ASSERT_TRUE(std::holds_alternative<VoiceMenuSay>(v));
        EXPECT_EQ(std::get<VoiceMenuSay>(v).call, k_vvs);
    }
}

std::string rowLetters(VoiceMenuView const& view) {
    std::string letters;
    for (VoiceMenuRow const& r : view.rows) letters += r.letter;
    return letters;
}

TEST(VoiceMenuViewTest, RootRowsFollowTheAvailabilityInTreeOrder) {
    VoiceMenuNode const& root = k_voice_menu[k_voice_menu_root];
    for (VoiceMenuAvailability const a : everyAvailability()) {
        std::string expected;
        for (std::size_t c = root.first_child; c < std::size_t{root.first_child} + root.child_count;
             ++c) {
            VoiceMenuNode const& child = k_voice_menu[c];
            if (child.action.has_value() && !actionAvailable(*child.action, a)) continue;
            expected += child.letter;
        }
        EXPECT_EQ(rowLetters(voiceMenuView(k_voice_menu_root, a)), expected)
            << "vote=" << a.vote << " ready=" << a.ready;
    }
}

TEST(VoiceMenuViewTest, WithNothingAvailableTheRootListsGlobalAndVicinityOnly) {
    VoiceMenuView const view = voiceMenuView(k_voice_menu_root, {});
    ASSERT_EQ(view.rows.size(), 2U);
    EXPECT_EQ(view.rows[0].label, "Global");
    EXPECT_EQ(view.rows[1].label, "Vicinity");
}

TEST(VoiceMenuViewTest, TheReadyRowReadsUnreadyWhenOwnReady) {
    std::optional<VoiceMenuNodeId> const r = childWithLetter(k_voice_menu_root, 'R');
    ASSERT_TRUE(r.has_value());
    auto const ready_label = [](VoiceMenuView const& view) -> std::optional<std::string> {
        for (VoiceMenuRow const& row : view.rows) {
            if (row.letter == 'R') return row.label;
        }
        return std::nullopt;
    };
    EXPECT_EQ(ready_label(voiceMenuView(k_voice_menu_root, {false, true, false})),
              std::optional<std::string>{std::string{k_voice_menu[*r].label}});
    EXPECT_EQ(ready_label(voiceMenuView(k_voice_menu_root, {false, true, true})),
              std::optional<std::string>{"Unready"});
}

TEST(VoiceMenuViewTest, TitlesDoNotDependOnTheAvailability) {
    for (VoiceMenuAvailability const a : everyAvailability()) {
        EXPECT_EQ(voiceMenuView(k_voice_menu_root, a).title, "V Voice");
        EXPECT_EQ(voiceMenuView(*voiceMenuNodeAt("VG"), a).title, "VG Global");
    }
}

TEST(VoiceMenuNodeAtTest, VicinityIsANodeAndThePollLeavesAreNot) {
    std::optional<VoiceMenuNodeId> const vv = voiceMenuNodeAt("VV");
    ASSERT_TRUE(vv.has_value());
    EXPECT_EQ(vv, childWithLetter(k_voice_menu_root, 'V'));
    for (std::string_view const path : {"VY", "VN", "VR"}) {
        EXPECT_FALSE(voiceMenuNodeAt(path).has_value()) << path;
    }
}

}  // namespace
}  // namespace unbound::ui
