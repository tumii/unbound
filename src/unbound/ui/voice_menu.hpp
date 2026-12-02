/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "unbound/game/poll_state.hpp"
#include "unbound/game/voice_line.hpp"

// The voice-command menu: a constexpr tree of letters whose leaves say a VoiceCall or act on the
// poll, the pure
// steps the shell takes through it, the menu path a call is shown with in chat, and the rows
// the open menu draws.
namespace unbound::ui {

/// \brief An index into k_voice_menu.
using VoiceMenuNodeId = std::uint8_t;
/// \brief The node the voice-menu key opens.
inline constexpr VoiceMenuNodeId k_voice_menu_root = 0;

/// \brief One node of the voice-menu tree.
/// \detail `letter` ('A'..'Z') is the key that selects the node from its parent; the root's is
///   'V'. A leaf has exactly one of `call` and `action` set and child_count 0; every other node
///   has neither and at least one child. A node's children are the consecutive nodes [first_child,
///   first_child + child_count).
struct VoiceMenuNode {
    char letter = 'V';
    std::string_view label;
    std::optional<VoiceCall> call;
    /// A leaf that acts on the poll instead of saying a line; never set together with `call`.
    std::optional<PollAction> action;
    VoiceMenuNodeId first_child = 0;
    std::uint8_t child_count = 0;
};

/// \brief The tree: root 'V' "Voice" -> 'G' "Global" -> 'S' "Shazbot" {k_shazbot, k_all,
///   k_radio}; root -> 'V' "Vicinity" -> 'S' "Shazbot" {k_shazbot, k_nearby, k_positional};
///   root -> 'Y' "Vote yes" {k_vote_yes}; root -> 'N' "Vote no" {k_vote_no}; root -> 'R'
///   "Ready" {k_toggle_ready}.
/// \detail Invariants (a new row must keep them): node 0 is the root; every other node is the
///   child of exactly one node; child ranges lie inside the array; sibling letters are distinct
///   and in 'A'..'Z'; a leaf has exactly one of `call` and `action`, every other node neither;
///   no two leaves say the same VoiceCall or carry the same PollAction.
inline constexpr std::array<VoiceMenuNode, 8> k_voice_menu{{
    {'V', "Voice", std::nullopt, std::nullopt, 1, 5},
    {'G', "Global", std::nullopt, std::nullopt, 6, 1},
    {'V', "Vicinity", std::nullopt, std::nullopt, 7, 1},
    {'Y', "Vote yes", std::nullopt, PollAction::k_vote_yes, 0, 0},
    {'N', "Vote no", std::nullopt, PollAction::k_vote_no, 0, 0},
    {'R', "Ready", std::nullopt, PollAction::k_toggle_ready, 0, 0},
    {'S', "Shazbot",
     VoiceCall{VoiceLineId::k_shazbot, VoiceAudience::k_all, VoicePlacement::k_radio}, std::nullopt,
     0, 0},
    {'S', "Shazbot",
     VoiceCall{VoiceLineId::k_shazbot, VoiceAudience::k_nearby, VoicePlacement::k_positional},
     std::nullopt, 0, 0},
}};

/// \brief Which poll entries the menu offers now.
struct VoiceMenuAvailability {
    bool vote = false;       ///< Y and N exist
    bool ready = false;      ///< R exists
    bool own_ready = false;  ///< R reads "Unready"
    bool operator==(VoiceMenuAvailability const&) const = default;
};

/// \brief The availability `state` gives: vote = state.vote is set; ready = state.ready is set
///   and its own_counts; own_ready = state.ready is set and its own_ready. Pure.
[[nodiscard]] VoiceMenuAvailability voiceMenuAvailability(PollState const& state);

/// \brief What a letter does at an open node: descend to `node`.
struct VoiceMenuDescend {
    VoiceMenuNodeId node = 0;
};
/// \brief What a letter does at an open node: say `call` (the menu closes).
struct VoiceMenuSay {
    VoiceCall call;
};
/// \brief What a letter does at an open node: nothing in the menu (the menu closes, the key goes
///   on).
struct VoiceMenuMiss {};
/// \brief What a letter does at an open node: act on the poll (the menu closes).
struct VoiceMenuAct {
    PollAction action;
};
/// \brief One step through the menu.
using VoiceMenuStep = std::variant<VoiceMenuMiss, VoiceMenuDescend, VoiceMenuSay, VoiceMenuAct>;

/// \brief The step `letter` takes from the open node `at`.
/// \pre at < k_voice_menu.size() and k_voice_menu[at] is not a leaf.
/// \detail The child of `at` whose letter equals `letter` exactly (uppercase): a non-leaf child
///   gives VoiceMenuDescend{child}, a call leaf VoiceMenuSay{its call}, an action leaf
///   VoiceMenuAct{its action} when available (k_vote_yes and k_vote_no need `available.vote`,
///   k_toggle_ready needs `available.ready`) and VoiceMenuMiss when not. No such child (another
///   letter, a lowercase letter, any other char) gives VoiceMenuMiss. Pure.
[[nodiscard]] VoiceMenuStep stepVoiceMenu(VoiceMenuNodeId at, char letter,
                                          VoiceMenuAvailability available);

/// \brief The node the letters `path` reach from the root, the root letter first: "V" is the
///   root, "VG" the Global node. nullopt when `path` is empty, does not start with the root's
///   letter, misses a child on the way, or ends on a leaf (walked with every action available, so
///   "VY", "VN" and "VR" end on leaves and give nullopt). Pure.
[[nodiscard]] std::optional<VoiceMenuNodeId> voiceMenuNodeAt(std::string_view path);

/// \brief The letters from the root to the leaf that says `call`, the root letter first:
///   "VGS" for {k_shazbot, k_all, k_radio}, "VVS" for {k_shazbot, k_nearby, k_positional};
///   nullopt when no leaf says `call`. Pure.
[[nodiscard]] std::optional<std::string> voiceMenuPath(VoiceCall call);

/// \brief The chat text of a delivered `call`: "[" + voiceMenuPath(call) + "] " +
///   voiceLineDescription(call.line).text, e.g. "[VGS] Shazbot"; the text alone when
///   voiceMenuPath is nullopt. Pure.
/// \pre call.line < VoiceLineId::k_count.
[[nodiscard]] std::string voiceChatText(VoiceCall call);

/// \brief One drawn row of the open menu.
struct VoiceMenuRow {
    char letter = 'A';
    std::string label;
    bool operator==(VoiceMenuRow const&) const = default;
};
/// \brief What the open menu shows.
struct VoiceMenuView {
    std::string title;
    std::vector<VoiceMenuRow> rows;
    bool operator==(VoiceMenuView const&) const = default;
};

/// \brief The view of the open node `at`: title = the letters from the root to `at`, a space,
///   then its label ("V Voice", "VG Global"); rows = its children in tree order, each with its
///   letter and label, without the action leaves that are not available (as stepVoiceMenu);
///   the k_toggle_ready row's label is "Unready" when `available.own_ready`, else the node's
///   label.
/// \pre As stepVoiceMenu.
[[nodiscard]] VoiceMenuView voiceMenuView(VoiceMenuNodeId at, VoiceMenuAvailability available);

}  // namespace unbound::ui
