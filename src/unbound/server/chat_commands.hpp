#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "src/unbound/server/game_server.hpp"
#include "src/unbound/world/chat.hpp"
#include "src/unbound/world/chat_command.hpp"

namespace unbound {

/// \brief The private answer to one `/`-command: the lines to show only its sender, and the map
///   to load when the command resolved one.
struct CommandReply {
    std::vector<std::string> lines;
    std::optional<std::string> map_to_load;
};

/// \brief Executes `command` against `map_names`.
/// \detail `/map` with no args lists every name in `map_names`, joined by ", " and greedily split
///   across `lines` so each is at most k_max_chat_text_bytes; a name is never split across two
///   lines UNLESS a single name (or, on the very first line, "maps: " + that name) is already
///   longer than the bound by itself, in which case that one line is truncated to it. `/map
///   <needle>` (extra args after the first are ignored) resolves `needle` through
///   matchMapNames: a unique match sets `map_to_load` to that name and replies "changing map to
///   <name>"; several matches reply "matches: a, b, c" (same greedy split, no `map_to_load`); no
///   match replies "no map matches '<needle>'". Any other (or empty) `command.name` replies
///   "unknown command /<name>". Pure.
[[nodiscard]] CommandReply runChatCommand(ChatCommand const& command,
                                          std::span<std::string const> map_names);

/// \brief The one chat entry point: routes `text` from `from_agent` either into a `/`-command
///   (never stored, never broadcast) or into `server`'s ordinary chat.
/// \detail `text` is run through `sanitizeChatText` first (control bytes dropped, truncated to
///   k_max_chat_text_bytes) -- the ONLY sanitizing a command's own reply gets, since it never
///   passes through `GameServer::postChat`'s own call to it. `isChatCommand` on the sanitized
///   text then selects `parseChatCommand` + `runChatCommand`, whose CommandReply is returned for
///   the caller to deliver privately to `from_agent` alone. Otherwise this calls
///   `server.postChat(from_agent, scope, <sanitized text>)`: a routed ChatLine is returned for
///   the caller to broadcast as before, and a rejected (whitespace-only) line yields
///   std::monostate.
[[nodiscard]] std::variant<std::monostate, ChatLine, CommandReply> handleChatOrCommand(
    GameServer& server, std::uint64_t from_agent, ChatScope scope, std::string_view text,
    std::span<std::string const> map_names);

}  // namespace unbound
