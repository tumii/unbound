/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/ui/chat_completion.hpp"

#include <algorithm>
#include <array>
#include <utility>

#include "src/unbound/world/chat.hpp"
#include "src/unbound/world/chat_command.hpp"
#include "src/unbound/world/command_grammar.hpp"
#include "unbound/game/rule_settings.hpp"

namespace unbound::ui {

namespace {

/// \brief True for the ASCII whitespace characters the chat command line splits on.
bool isSpace(char c) {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f' || c == '\v';
}

/// \brief `text` with ASCII upper-case letters lowered.
std::string lowered(std::string_view text) {
    std::string out{text};
    std::ranges::transform(out, out.begin(), [](char c) {
        return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
    });
    return out;
}

/// \brief The non-empty whitespace-separated words of `text`, in order.
std::vector<std::string_view> splitWords(std::string_view text) {
    std::vector<std::string_view> words;
    std::size_t i = 0;
    while (i < text.size()) {
        while (i < text.size() && isSpace(text[i])) {
            ++i;
        }
        std::size_t const start = i;
        while (i < text.size() && !isSpace(text[i])) {
            ++i;
        }
        if (i > start) {
            words.push_back(text.substr(start, i - start));
        }
    }
    return words;
}

/// \brief Where the last word of `line` begins: one past the last whitespace character, 0 if none.
std::size_t lastWordStart(std::string_view line) {
    for (std::size_t i = line.size(); i > 0; --i) {
        if (isSpace(line[i - 1])) {
            return i;
        }
    }
    return 0;
}

/// \brief Every `listed` row name of k_command_words for which `keep` holds, in table order.
template <typename Keep>
std::vector<std::string> listedNames(Keep keep) {
    std::vector<std::string> out;
    for (CommandWord const& row : k_command_words) {
        if (row.listed && keep(row)) {
            out.emplace_back(row.name);
        }
    }
    return out;
}

/// \brief Every k_rule_settings key, in table order.
std::vector<std::string> settingKeys() {
    std::vector<std::string> out;
    for (RuleSetting const& setting : k_rule_settings) {
        out.emplace_back(setting.key);
    }
    return out;
}

/// \brief `values` copied into owned strings.
template <typename Range>
std::vector<std::string> copied(Range const& values) {
    std::vector<std::string> out;
    for (auto const& value : values) {
        out.emplace_back(value);
    }
    return out;
}

/// \brief The items of the /list list `name` (one of k_command_lists).
std::vector<std::string> listItems(std::string_view name, CompletionLists const& lists) {
    if (name == "commands") {
        return listedNames([](CommandWord const&) { return true; });
    }
    if (name == "maps") {
        return copied(lists.maps);
    }
    if (name == "modes") {
        return copied(lists.modes);
    }
    if (name == "players") {
        return copied(lists.players);
    }
    if (name == "settings") {
        return settingKeys();
    }
    return copied(k_command_preambles);
}

/// \brief The candidates for argument kind `kind`; `previous` is the word before the completed one.
std::vector<std::string> argCandidates(CommandArg kind, std::string_view previous,
                                       CompletionLists const& lists) {
    switch (kind) {
        case CommandArg::k_map:
            return copied(lists.maps);
        case CommandArg::k_mode:
            return copied(lists.modes);
        case CommandArg::k_player:
            return copied(lists.players);
        case CommandArg::k_list_name:
            return copied(k_command_lists);
        case CommandArg::k_list_filter: {
            std::vector<std::string> const names = copied(k_command_lists);
            std::vector<std::string> const match = matchMapNames(names, previous);
            if (match.size() != 1) {
                return {};
            }
            return listItems(match.front(), lists);
        }
        case CommandArg::k_none:
            return {};
    }
    return {};
}

}  // namespace

std::vector<std::string> completionCandidates(std::string_view line, CompletionLists const& lists) {
    if (!isChatCommand(line)) {
        return copied(lists.players);
    }
    std::size_t const start = lastWordStart(line);
    std::vector<std::string_view> const words = splitWords(line);
    std::size_t const index = splitWords(line.substr(0, start)).size();
    if (index == 0) {
        std::vector<std::string> out = listedNames([](CommandWord const&) { return true; });
        for (std::string& key : settingKeys()) {
            out.push_back(std::move(key));
        }
        for (std::string_view const preamble : k_command_preambles) {
            out.emplace_back(preamble);
        }
        return out;
    }
    std::string const first = lowered(words.front().substr(1));
    bool const preamble = first == "vote" || first == "force";
    if (preamble && index == 1) {
        bool const vote = first == "vote";
        std::vector<std::string> out = listedNames(
            [vote](CommandWord const& row) { return vote ? row.votable : row.forcible; });
        for (std::string& key : settingKeys()) {
            out.push_back(std::move(key));
        }
        return out;
    }
    std::size_t const word_index = preamble ? 1 : 0;
    CommandWord const* row =
        findCommandWord(lowered(word_index == 0 ? std::string_view{first} : words[word_index]));
    if (row == nullptr) {
        return {};
    }
    std::array<CommandArg, 2> const& args = preamble ? row->preamble_args : row->bare_args;
    std::size_t const arg = index - word_index - 1;
    CommandArg kind = arg < args.size() ? args[arg] : CommandArg::k_none;
    for (std::size_t j = 0; j < arg && j < args.size(); ++j) {
        if (args[j] == CommandArg::k_player) {
            kind = CommandArg::k_player;
        }
    }
    return argCandidates(kind, words[index - 1], lists);
}

std::string completeChatLine(std::string_view line, CompletionLists const& lists,
                             std::optional<CompletionCycle>& cycle) {
    std::string result;
    if (cycle && cycle->left == line) {
        cycle->shown = (cycle->shown + 1) % (cycle->matches.size() + 1);
        result =
            cycle->before +
            (cycle->shown == cycle->matches.size() ? cycle->typed : cycle->matches[cycle->shown]);
        if (result.size() > k_max_chat_text_bytes) {
            cycle.reset();
            return std::string{line};
        }
        cycle->left = result;
        return result;
    }
    cycle.reset();
    std::size_t start = lastWordStart(line);
    if (isChatCommand(line) && splitWords(line.substr(0, start)).empty()) {
        ++start;
    }
    std::string_view const typed = line.substr(start);
    if (typed.empty()) {
        return std::string{line};
    }
    std::vector<std::string> const candidates = completionCandidates(line, lists);
    std::vector<std::string> matches = matchMapNames(candidates, typed);
    if (matches.empty()) {
        return std::string{line};
    }
    std::string before{line.substr(0, start)};
    result = before + matches.front();
    if (result.size() > k_max_chat_text_bytes) {
        return std::string{line};
    }
    if (matches.size() > 1) {
        cycle =
            CompletionCycle{result, std::move(before), std::string{typed}, std::move(matches), 0};
    }
    return result;
}

}  // namespace unbound::ui
