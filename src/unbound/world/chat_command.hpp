#pragma once

#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace unbound {

/// \brief One parsed `/`-command: the lower-cased name and its whitespace-separated arguments in
///   original case.
struct ChatCommand {
    std::string name;
    std::vector<std::string> args;
};

/// \brief True iff `text`, after leading whitespace, starts with '/'. Pure.
[[nodiscard]] bool isChatCommand(std::string_view text);

/// \brief Splits "/name arg1 arg2" into a lower-cased `name` and its args (original case,
///   whitespace-separated).
/// \detail Leading whitespace before the '/' is skipped; "/" alone (nothing after the slash, or
///   only whitespace after it) yields an empty `name` and no args.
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
