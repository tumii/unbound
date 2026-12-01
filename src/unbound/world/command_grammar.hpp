/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace unbound {

/// \brief Who may type a command word without a preamble.
enum class BareUse : std::uint8_t {
    k_anyone,  ///< every sender
    k_host,    ///< only a sender with CommandRights::k_host (local play, the listen host)
};

/// \brief What one argument position of a command takes; drives /list and tab completion.
enum class CommandArg : std::uint8_t {
    k_none,
    k_map,
    k_mode,
    k_player,
    k_list_name,
    k_list_filter
};

/// \brief One command word of the chat command line.
/// \detail `bare_args` are the arguments of the bare form, `preamble_args` those after `/vote` or
///   `/force` (they differ only for `admin`: a password bare, a player after `/force`). A
///   `k_player` argument takes every remaining word.
struct CommandWord {
    std::string_view name;
    BareUse bare = BareUse::k_anyone;
    bool forcible = false;  ///< valid after /force
    bool votable = false;   ///< valid after /vote
    bool listed = true;     ///< shown by /list commands and offered by tab completion
    std::array<CommandArg, 2> bare_args{CommandArg::k_none, CommandArg::k_none};
    std::array<CommandArg, 2> preamble_args{CommandArg::k_none, CommandArg::k_none};
};

namespace command_grammar_detail {
inline constexpr std::array<CommandArg, 2> k_no_args{CommandArg::k_none, CommandArg::k_none};
inline constexpr std::array<CommandArg, 2> k_map_mode{CommandArg::k_map, CommandArg::k_mode};
inline constexpr std::array<CommandArg, 2> k_mode_map{CommandArg::k_mode, CommandArg::k_map};
inline constexpr std::array<CommandArg, 2> k_player{CommandArg::k_player, CommandArg::k_none};
inline constexpr std::array<CommandArg, 2> k_map_only{CommandArg::k_map, CommandArg::k_none};
inline constexpr std::array<CommandArg, 2> k_list{CommandArg::k_list_name,
                                                  CommandArg::k_list_filter};
}  // namespace command_grammar_detail

/// \brief Every command word, in the order /list commands shows them: help, list, map, mode,
///   restart, kick, kickban, spec, merc, core, deep, mute, unmute, bot, admin, ready, forfeit,
///   record, y, yes, n, no, dev_test_map (unlisted).
/// \detail Bare use k_host, forcible and votable: map (map, mode), mode (mode, map), restart (no
///   args), kick, kickban, spec, merc, core, deep, mute, unmute (player). Bare use k_host and
///   forcible only: bot (no args), dev_test_map (map; the only unlisted row). Bare use k_anyone:
///   help (no args), list (list name, list filter), admin (a password bare, which is no argument
///   kind; a player after /force; forcible), ready (forcible), forfeit, record, y, yes, n, no (no
///   args, no preamble).
///   Invariant: no k_rule_settings key equals a row name here or a k_command_preambles word, so
///   a setting key is a command word of its own (reached only when no row has its name).
inline constexpr std::array<CommandWord, 23> k_command_words{{
    {"help", BareUse::k_anyone, false, false, true, command_grammar_detail::k_no_args,
     command_grammar_detail::k_no_args},
    {"list", BareUse::k_anyone, false, false, true, command_grammar_detail::k_list,
     command_grammar_detail::k_no_args},
    {"map", BareUse::k_host, true, true, true, command_grammar_detail::k_map_mode,
     command_grammar_detail::k_map_mode},
    {"mode", BareUse::k_host, true, true, true, command_grammar_detail::k_mode_map,
     command_grammar_detail::k_mode_map},
    {"restart", BareUse::k_host, true, true, true, command_grammar_detail::k_no_args,
     command_grammar_detail::k_no_args},
    {"kick", BareUse::k_host, true, true, true, command_grammar_detail::k_player,
     command_grammar_detail::k_player},
    {"kickban", BareUse::k_host, true, true, true, command_grammar_detail::k_player,
     command_grammar_detail::k_player},
    {"spec", BareUse::k_host, true, true, true, command_grammar_detail::k_player,
     command_grammar_detail::k_player},
    {"merc", BareUse::k_host, true, true, true, command_grammar_detail::k_player,
     command_grammar_detail::k_player},
    {"core", BareUse::k_host, true, true, true, command_grammar_detail::k_player,
     command_grammar_detail::k_player},
    {"deep", BareUse::k_host, true, true, true, command_grammar_detail::k_player,
     command_grammar_detail::k_player},
    {"mute", BareUse::k_host, true, true, true, command_grammar_detail::k_player,
     command_grammar_detail::k_player},
    {"unmute", BareUse::k_host, true, true, true, command_grammar_detail::k_player,
     command_grammar_detail::k_player},
    {"bot", BareUse::k_host, true, false, true, command_grammar_detail::k_no_args,
     command_grammar_detail::k_no_args},
    {"admin", BareUse::k_anyone, true, false, true, command_grammar_detail::k_no_args,
     command_grammar_detail::k_player},
    {"ready", BareUse::k_anyone, true, false, true, command_grammar_detail::k_no_args,
     command_grammar_detail::k_no_args},
    {"forfeit", BareUse::k_anyone, false, false, true, command_grammar_detail::k_no_args,
     command_grammar_detail::k_no_args},
    {"record", BareUse::k_anyone, false, false, true, command_grammar_detail::k_no_args,
     command_grammar_detail::k_no_args},
    {"y", BareUse::k_anyone, false, false, true, command_grammar_detail::k_no_args,
     command_grammar_detail::k_no_args},
    {"yes", BareUse::k_anyone, false, false, true, command_grammar_detail::k_no_args,
     command_grammar_detail::k_no_args},
    {"n", BareUse::k_anyone, false, false, true, command_grammar_detail::k_no_args,
     command_grammar_detail::k_no_args},
    {"no", BareUse::k_anyone, false, false, true, command_grammar_detail::k_no_args,
     command_grammar_detail::k_no_args},
    {"dev_test_map", BareUse::k_host, true, false, false, command_grammar_detail::k_map_only,
     command_grammar_detail::k_map_only},
}};

/// \brief The preamble words, in /list preambles order: "vote", "force".
inline constexpr std::array<std::string_view, 2> k_command_preambles{"vote", "force"};

/// \brief The list names /list takes, in order: "commands", "maps", "modes", "players",
///   "preambles", "settings".
inline constexpr std::array<std::string_view, 6> k_command_lists{
    "commands", "maps", "modes", "players", "preambles", "settings"};

/// \brief The row of k_command_words whose name equals `name` byte for byte, or nullptr (so for
///   "vote", "force", "", a different case such as "MAP" and a part of a name such as "ma").
[[nodiscard]] CommandWord const* findCommandWord(std::string_view name);

/// \brief The mode names a command matches and lists: modeName(kind) for every kind in
///   k_all_mode_kinds order for which isOfferedMode(kind) holds, then the name of every
///   k_mode_presets row whose kind isOfferedMode, in table order. A hidden mode, and a preset of
///   a hidden mode, is absent.
[[nodiscard]] std::vector<std::string> commandModeNames();

}  // namespace unbound
