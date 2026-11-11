#include "src/unbound/ui/voice_menu.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "unbound/game/voice_line.hpp"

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
    for (std::size_t i = 0; i < k_voice_menu.size(); ++i) {
        VoiceMenuNode const& n = k_voice_menu[i];
        if (isLeaf(n)) {
            EXPECT_EQ(n.child_count, 0) << i;
            EXPECT_NE(n.call.has_value(), n.action.has_value()) << i;
            if (!n.call.has_value()) continue;
            for (VoiceCall const& c : leaf_calls) EXPECT_FALSE(c == *n.call) << i;
            leaf_calls.push_back(*n.call);
            continue;
        }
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

}  // namespace
}  // namespace unbound::ui
