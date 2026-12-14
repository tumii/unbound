/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "src/unbound/ui/voice_grid.hpp"
#include "unbound/game/player_role.hpp"
#include "unbound/game/poll_state.hpp"
#include "unbound/game/voice_line.hpp"

// The voice-command menu: a tree of pages addressed by the canonical keys from the root (the
// path, root 'V' first), whose leaves say a VoiceCall or act on the poll; the pure steps the
// shell takes through it, the path a call is shown with in chat, and the rows an open page
// draws.
//
// The tree (canonical keys; grid letters Q W E R T A S D F G Z X C V B, then Y, N, digits):
//   "V" Voice: W Ready/Unready (k_toggle_ready, when ready), R the role page (when the role has
//     one), T Taunt, F Flag, G Global, C Compliment, V Vicinity, B Basics, Y Vote yes and N Vote
//     no (k_vote_yes, k_vote_no, when vote).
//   "VV" Vicinity {k_nearby, k_positional}, "VG" Global {k_all, k_radio}, "VB" Basics {k_team,
//     k_radio}: Q quiet, W wait, E move, R oops, T thanks, A anytime, S shazbot, D don't know,
//     F woohoo, G hi, Z yes, X no, C sorry, V help, B bye.
//   "VF" Flag {k_team, k_radio}: D defend our flag, F have flag, G give flag, R retrieve flag,
//     S flag secure, T take flag.
//   "VT" Taunt {k_all, k_radio}: A too bad, B best you can, G greatest, T graceful, W when learn.
//   "VC" Compliment {k_all, k_radio}: A awesome, G good game, C nice move, S great shot,
//     R you rock.
//   "VR" the speaker's role page, every line {k_team, k_radio}; direction keys Q west, W front,
//     E east, A left, S back, D right; digits '0'..'9' are time steps:
//     capper: a direction key opens "VR<to>"; R will capture, F clear enemy stand, C cover me;
//       a digit says k_grab_time {digit}.
//       "VR<to>": every other direction key opens "VR<to><from>"; a digit says k_grab_exit
//       {to, digit}. "VR<to><from>": a digit says k_grab_route {to, from, digit}.
//     offense: a direction says k_attack_via; R will attack, F grab time query, C enemy stand
//       clear.
//     defense: a direction says k_roaming, a digit k_capper_incoming; R will defend, F spot
//       capper, C our stand clear.
//     on flag: a direction says k_incoming_from, a digit k_capper_incoming; R will stay on flag,
//       F spot capper, C our stand clear.
namespace unbound::ui {

/// \brief What the menu offers now: the poll entries and the speaker's role.
/// \detail `role` is what GameServer::agentRole would say: nullopt when the mode has no roles
///   (or in the tutorial), k_flex without a pick. The shell fills it from its join funnel.
struct VoiceMenuAvailability {
    bool vote = false;               ///< Y and N exist
    bool ready = false;              ///< W (Ready) exists
    bool own_ready = false;          ///< W reads "Unready"
    std::optional<PlayerRole> role;  ///< the speaker's role; picks the "VR" page
    bool operator==(VoiceMenuAvailability const&) const = default;
};

/// \brief The availability `state` gives: vote = state.vote is set; ready = state.ready is set
///   and its own_counts; own_ready = state.ready is set and its own_ready; role nullopt. Pure.
[[nodiscard]] VoiceMenuAvailability voiceMenuAvailability(PollState const& state);

/// \brief The path the voice-menu key opens: "V".
inline constexpr std::string_view k_voice_menu_root = "V";

/// \brief What a key does on an open page: descend to the page `path` (the old path plus the
///   key).
struct VoiceMenuDescend {
    std::string path;
};
/// \brief What a key does on an open page: say `call` (the menu closes).
struct VoiceMenuSay {
    VoiceCall call;
};
/// \brief What a key does on an open page: nothing in the menu (the menu closes, the key goes
///   on).
struct VoiceMenuMiss {};
/// \brief What a key does on an open page: act on the poll (the menu closes).
struct VoiceMenuAct {
    PollAction action;
};
/// \brief One step through the menu.
using VoiceMenuStep = std::variant<VoiceMenuMiss, VoiceMenuDescend, VoiceMenuSay, VoiceMenuAct>;

/// \brief Whether `path` is an open page under `available`: "V", or a path every one of whose
///   letters after the first was a VoiceMenuDescend step from the page before. Pure.
/// \detail False for "", a path not starting with 'V', a path through a missing or unavailable
///   entry (for example "VR" with role nullopt or k_flex, "VRW" for any role but capper), and a
///   path that ends on a leaf ("VGS", "VW", "VY").
[[nodiscard]] bool voiceMenuOpen(std::string_view path, VoiceMenuAvailability const& available);

/// \brief The step canonical key `key` takes from the page `path`. Pure.
/// \detail A `path` that is not voiceMenuOpen under `available` (a stale page after a role or
///   poll change, or any other path) gives VoiceMenuMiss for every key. `key` is a voiceMenuKeyOf
///   result: 'A'..'Z' or '0'..'9'. Per the tree above: a page child gives VoiceMenuDescend{path +
///   key}; a line leaf gives VoiceMenuSay with the leaf's full call (line, audience, placement,
///   direction, direction2, time_step); an action leaf gives VoiceMenuAct when available (W needs
///   `available.ready`, Y and N `available.vote`); any key with no available entry on this page
///   (another letter, a digit on a page without a digit row, a lowercase letter, any other char,
///   the "to" direction on a "VR<to>" page, R at the root without a role page) gives VoiceMenuMiss.
///   Every Say call is voiceCallAllowed(call, available.role), and a page entry exists only when
///   its sub-tree holds at least one such leaf: the role page exists exactly for k_capper,
///   k_offense, k_defense and k_on_flag.
[[nodiscard]] VoiceMenuStep stepVoiceMenu(std::string_view path, char key,
                                          VoiceMenuAvailability const& available);

/// \brief The canonical keys from the root to the leaf that says `call`, root first. Pure.
/// \detail "VGS" {k_shazbot, k_all, k_radio}; "VVS" {k_shazbot, k_nearby, k_positional};
///   "VBS" {k_shazbot, k_team, k_radio}; "VFD" {k_defend_our_flag, team, radio};
///   "VRWS4" {k_grab_route, team, radio, front, back, 4}; "VRQ0" {k_grab_exit, team, radio,
///   west, -, 0}; "VRE" {k_attack_via, team, radio, east}; "VR7" {k_capper_incoming, team,
///   radio, -, -, 7}; "VR4" {k_grab_time, team, radio, -, -, 4}; "VRR" for each role's R leaf.
///   Independent of role and poll. nullopt when no leaf says `call` (a malformed call, or a line
///   with an audience or placement its page does not use, for example a flag line to k_all or
///   Shazbot {k_nearby, k_radio}).
[[nodiscard]] std::optional<std::string> voiceMenuPath(VoiceCall call);

/// \brief The chat text of a delivered `call`: "[" + voiceMenuPath(call) + "] " +
///   voiceCallText(call), e.g. "[VBS] Shazbot", "[VRWS4] Grabbing, back to front, in 20s"; the
///   text alone when voiceMenuPath is nullopt. Pure.
/// \pre voiceCallWellFormed(call).
[[nodiscard]] std::string voiceChatText(VoiceCall call);

/// \brief The label a voice-menu cell shows for a leaf saying `call`. Pure.
/// \pre voiceCallWellFormed(call).
/// \detail A short label for seven lines, independent of the call's arguments, audience and
///   placement: k_too_bad "Too bad!", k_best_you_can "Is that your best?", k_will_capture
///   "I'll capture!", k_clear_enemy_stand "Clear their stand!", k_grab_time_query "Grab time?",
///   k_enemy_stand_clear "Enemy stand clear", k_spot_capper "Spot the capper!". For every other
///   call: voiceCallText(call). Chat (voiceChatText) always uses voiceCallText, never this.
[[nodiscard]] std::string voiceMenuLabel(VoiceCall call);

/// \brief One drawn row of an open page.
/// \detail `letter` is the canonical key ('0' for the digit row); `key` is what the player
///   presses (the bound key's name); `label` is the row text.
struct VoiceMenuRow {
    char letter = 'A';
    std::string key;
    std::string label;
    bool operator==(VoiceMenuRow const&) const = default;
};
/// \brief What an open page shows.
struct VoiceMenuView {
    std::string title;
    std::vector<VoiceMenuRow> rows;
    bool operator==(VoiceMenuView const&) const = default;
};

/// \brief The view of the page `path`. Pure.
/// \detail A `path` that is not voiceMenuOpen under `available` gives an empty VoiceMenuView
///   (empty title, no rows). Otherwise: title = path + " " + the page label: "Voice", "Vicinity",
///   "Global", "Basics", "Flag", "Taunt", "Compliment", playerRoleName(role) for "VR", "To <word>"
///   for "VR<to>",
///   "<from word, first letter upper> to <to word>" for "VR<to><from>" (e.g. "VRWS Back to
///   front"). rows = exactly the keys stepVoiceMenu does not miss on this page, one row each
///   except the digit row (one row, letter '0', for '0'..'9'), in the order grid letters by
///   k_voice_grid_letters index, then Y, then N, then the digit row. Row key: grid_keys[index]
///   for a grid letter ("-" when that string is empty), "Y", "N", "0-9" for the digit row. Row
///   label: a line leaf's voiceMenuLabel of its call; a page's label as in the title, except
///   "From <word>" for a "VR<to><from>" row; W "Unready" when own_ready, else "Ready"; Y "Vote
///   yes", N "Vote no"; the digit row voiceMenuLabel of its step-0 leaf + " [1-9: 5-45 s]"
///   (built from k_voice_time_steps and k_voice_time_step_s).
[[nodiscard]] VoiceMenuView voiceMenuView(
    std::string_view path, VoiceMenuAvailability const& available,
    std::array<std::string, k_voice_grid_size> const& grid_keys);

}  // namespace unbound::ui
