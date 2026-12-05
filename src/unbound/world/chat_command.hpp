/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace unbound {

/// \brief One parsed chat command: the lower-cased name and its whitespace-separated arguments in
///   original case.
struct ChatCommand {
    std::string name;
    std::vector<std::string> args;
};

/// \brief True iff `text`, after leading ASCII whitespace, starts with a command prefix ('/', '\\'
///   or '!') immediately followed by an ASCII letter (a-z, A-Z). Pure.
/// \detail Everything else is ordinary chat: an empty or whitespace-only text, a prefix followed
///   by whitespace, a digit, punctuation or another prefix ("/ hi", "/1", "!!!", "\\/"), a lone
///   prefix, and a letter-first line ("hi /map").
[[nodiscard]] bool isChatCommand(std::string_view text);

/// \brief Splits "<prefix>name arg1 arg2" into a lower-cased `name` and its args (original case,
///   split on ASCII whitespace, empty args never produced).
/// \detail Leading whitespace and the one prefix character are skipped; `name` is the run of
///   non-whitespace characters after the prefix, lower-cased ASCII, never empty. The three
///   prefixes parse identically: "/Map x", "\\map x" and "!MAP x" give name "map", args {"x"}.
/// \pre `isChatCommand(text)`.
[[nodiscard]] ChatCommand parseChatCommand(std::string_view text);

/// \brief The names matching `needle`: all of them for an empty needle; exactly the one equal to
///   it (ASCII case-insensitive) when such a name exists; else every name containing it
///   (ASCII case-insensitive), in input order.
/// \detail An exact case-insensitive match always wins over a broader substring match, even when
///   the exact name is itself a substring of another entry in `names`.
[[nodiscard]] std::vector<std::string> matchMapNames(std::span<std::string const> names,
                                                     std::string_view needle);

}  // namespace unbound
