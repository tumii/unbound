#include "src/unbound/server/chat_commands.hpp"

#include <utility>

namespace unbound {

namespace {
// Greedy word-wrap of `prefix` + `names` joined by ", ": the first line carries `prefix`, every
// later line is a bare continuation of the comma-separated list, and a name is never split
// across two lines.
std::vector<std::string> joinNamesIntoLines(std::string const& prefix,
                                            std::vector<std::string> const& names) {
    std::vector<std::string> lines;
    std::string current;
    for (std::string const& name : names) {
        std::string const candidate = current.empty() ? prefix + name : current + ", " + name;
        if (!current.empty() && candidate.size() > k_max_chat_text_bytes) {
            lines.push_back(current);
            current = name;
        } else {
            current = candidate;
        }
    }
    if (!current.empty()) lines.push_back(current);
    if (lines.empty()) lines.push_back(prefix);
    return lines;
}
}  // namespace

CommandReply runChatCommand(ChatCommand const& command, std::span<std::string const> map_names) {
    if (command.name != "map") {
        return CommandReply{{"unknown command /" + command.name}, std::nullopt};
    }
    std::string const needle = command.args.empty() ? std::string{} : command.args.front();
    if (needle.empty()) {
        return CommandReply{joinNamesIntoLines("maps: ", std::vector<std::string>(map_names.begin(),
                                                                                  map_names.end())),
                            std::nullopt};
    }
    std::vector<std::string> const matches = matchMapNames(map_names, needle);
    if (matches.size() == 1) {
        return CommandReply{{"changing map to " + matches.front()}, matches.front()};
    }
    if (matches.empty()) {
        return CommandReply{{"no map matches '" + needle + "'"}, std::nullopt};
    }
    return CommandReply{joinNamesIntoLines("matches: ", matches), std::nullopt};
}

std::variant<std::monostate, ChatLine, CommandReply> handleChatOrCommand(
    GameServer& server, std::uint64_t from_agent, ChatScope scope, std::string_view text,
    std::span<std::string const> map_names) {
    if (isChatCommand(text)) {
        return runChatCommand(parseChatCommand(text), map_names);
    }
    std::optional<ChatLine> line = server.postChat(from_agent, scope, text);
    if (!line) return std::monostate{};
    return std::move(*line);
}

}  // namespace unbound
