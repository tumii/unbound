/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// Tab completion in the chat field: the candidates the command grammar offers for the last word
// of the line, and the Tab cycle through several matches. Pure.
namespace unbound::ui {

/// \brief The values completion offers per argument kind.
struct CompletionLists {
    std::span<std::string const> maps;     ///< the client's listed maps
    std::span<std::string const> modes;    ///< commandModeNames()
    std::span<std::string const> players;  ///< the roster's names, each once
};

/// \brief A running Tab cycle through several matches.
struct CompletionCycle {
    std::string left;                  ///< the line the last Tab produced
    std::string before;                ///< the line up to the completed word (prefix char included)
    std::string typed;                 ///< the word as typed before the first Tab
    std::vector<std::string> matches;  ///< in candidate order, at least two
    std::size_t shown = 0;             ///< the match `left` shows; matches.size() = `typed` shown
};

/// \brief The candidates for the last word of `line`, by the command grammar.
/// \detail Words are split on ASCII whitespace; the last word is the text after the last
///   whitespace character (empty when `line` is empty or ends in whitespace). When
///   isChatCommand(line):
///   - the last word is the first word: every k_command_words name with `listed`, in table
///     order, then every k_rule_settings key in table order, then k_command_preambles;
///   - the first word (prefix character dropped, lower-cased) is "vote" or "force" and the last
///     word is the second: every listed row that is votable (after vote) or forcible (after
///     force), in table order, then every k_rule_settings key in table order;
///   - otherwise let W be the command word (the first word, or the second after a preamble),
///     R = findCommandWord(W lower-cased) and i the index of the last word among W's arguments
///     (0 for the word right after W). No R (so also a k_rule_settings key as W): none. The kind is
///     R's preamble_args[i] after a preamble, else bare_args[i] (i >= 2: k_none), except that once
///     an argument of kind k_player has begun, every later word is k_player too. k_map: lists.maps;
///     k_mode: lists.modes; k_player: lists.players; k_list_name: k_command_lists; k_list_filter:
///     when matchMapNames(k_command_lists, previous word) has exactly one entry, that list's items
///     (commands: the listed row names; maps: lists.maps; modes: lists.modes; players:
///     lists.players; preambles: k_command_preambles; settings: the k_rule_settings keys in
///     table order), else none; k_none: none.
///   A line that is not a command (also a lone prefix such as "/"): lists.players. Pure.
[[nodiscard]] std::vector<std::string> completionCandidates(std::string_view line,
                                                            CompletionLists const& lists);

/// \brief One Tab on `line`: the line the field shows next.
/// \detail When `cycle` is set and cycle->left equals `line`, the cycle advances: shown + 1
///   modulo matches.size() + 1; the result is before + matches[shown], or before + typed when
///   shown == matches.size(); `left` becomes the result. Otherwise any cycle is cleared and the
///   last word W is completed (for the first word of a command line, W without its prefix
///   character, which the result keeps): with M = matchMapNames(completionCandidates(line,
///   lists), W): W empty or M empty: `line` unchanged. M of one: W replaced by M[0], no cycle.
///   M of several: W replaced by M[0] and `cycle` = {result, the line up to W, W, M, 0}. A
///   result longer than k_max_chat_text_bytes is never returned: `line` comes back unchanged and
///   `cycle` is cleared. Pure apart from `cycle`.
[[nodiscard]] std::string completeChatLine(std::string_view line, CompletionLists const& lists,
                                           std::optional<CompletionCycle>& cycle);

}  // namespace unbound::ui
