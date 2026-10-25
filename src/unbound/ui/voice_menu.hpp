#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "unbound/game/voice_line.hpp"

// The voice-command menu: a constexpr tree of letters whose leaves say a VoiceCall, the pure
// steps the shell takes through it, the menu path a call is shown with in chat, and the rows
// the open menu draws.
namespace unbound::ui {

/// \brief An index into k_voice_menu.
using VoiceMenuNodeId = std::uint8_t;
/// \brief The node the voice-menu key opens.
inline constexpr VoiceMenuNodeId k_voice_menu_root = 0;

/// \brief One node of the voice-menu tree.
/// \detail `letter` ('A'..'Z') is the key that selects the node from its parent; the root's is
///   'V'. A leaf has `call` set and child_count 0; every other node has no call and at least one
///   child. A node's children are the consecutive nodes [first_child, first_child + child_count).
struct VoiceMenuNode {
    char letter = 'V';
    std::string_view label;
    std::optional<VoiceCall> call;
    VoiceMenuNodeId first_child = 0;
    std::uint8_t child_count = 0;
};

/// \brief The tree: root 'V' "Voice" -> 'G' "Global" -> 'S' "Shazbot" {k_shazbot, k_all,
///   k_radio}; root -> 'V' "Vicinity" -> 'S' "Shazbot" {k_shazbot, k_nearby, k_positional}.
/// \detail Invariants (a new row must keep them): node 0 is the root; every other node is the
///   child of exactly one node; child ranges lie inside the array; sibling letters are distinct
///   and in 'A'..'Z'; no two leaves say the same VoiceCall.
inline constexpr std::array<VoiceMenuNode, 5> k_voice_menu{{
    {'V', "Voice", std::nullopt, 1, 2},
    {'G', "Global", std::nullopt, 3, 1},
    {'V', "Vicinity", std::nullopt, 4, 1},
    {'S', "Shazbot",
     VoiceCall{VoiceLineId::k_shazbot, VoiceAudience::k_all, VoicePlacement::k_radio}, 0, 0},
    {'S', "Shazbot",
     VoiceCall{VoiceLineId::k_shazbot, VoiceAudience::k_nearby, VoicePlacement::k_positional}, 0,
     0},
}};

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
/// \brief One step through the menu.
using VoiceMenuStep = std::variant<VoiceMenuMiss, VoiceMenuDescend, VoiceMenuSay>;

/// \brief The step `letter` takes from the open node `at`.
/// \pre at < k_voice_menu.size() and k_voice_menu[at] is not a leaf.
/// \detail The child of `at` whose letter equals `letter` exactly (uppercase): a non-leaf child
///   gives VoiceMenuDescend{child}, a leaf VoiceMenuSay{its call}. No such child (another
///   letter, a lowercase letter, any other char) gives VoiceMenuMiss. Pure.
[[nodiscard]] VoiceMenuStep stepVoiceMenu(VoiceMenuNodeId at, char letter);

/// \brief The node the letters `path` reach from the root, the root letter first: "V" is the
///   root, "VG" the Global node. nullopt when `path` is empty, does not start with the root's
///   letter, misses a child on the way, or ends on a leaf. Pure.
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
///   letter and label.
/// \pre As stepVoiceMenu.
[[nodiscard]] VoiceMenuView voiceMenuView(VoiceMenuNodeId at);

}  // namespace unbound::ui
