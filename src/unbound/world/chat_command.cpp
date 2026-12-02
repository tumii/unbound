/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/world/chat_command.hpp"

#include <algorithm>
#include <cctype>

namespace unbound {

namespace {
char toLowerAscii(char c) { return static_cast<char>(std::tolower(static_cast<unsigned char>(c))); }

bool equalsIgnoreCase(std::string_view a, std::string_view b) {
    if (a.size() != b.size()) return false;
    return std::equal(a.begin(), a.end(), b.begin(),
                      [](char x, char y) { return toLowerAscii(x) == toLowerAscii(y); });
}

bool containsIgnoreCase(std::string_view haystack, std::string_view needle) {
    if (needle.empty()) return true;
    if (needle.size() > haystack.size()) return false;
    for (std::size_t i = 0; i + needle.size() <= haystack.size(); ++i) {
        if (equalsIgnoreCase(haystack.substr(i, needle.size()), needle)) return true;
    }
    return false;
}

bool isSpace(char c) { return std::isspace(static_cast<unsigned char>(c)) != 0; }
}  // namespace

bool isChatCommand(std::string_view text) {
    std::size_t i = 0;
    while (i < text.size() && isSpace(text[i])) ++i;
    if (i + 1 >= text.size()) return false;
    char const prefix = text[i];
    if (prefix != '/' && prefix != '\\' && prefix != '!') return false;
    return std::isalpha(static_cast<unsigned char>(text[i + 1])) != 0;
}

ChatCommand parseChatCommand(std::string_view text) {
    std::size_t i = 0;
    while (i < text.size() && isSpace(text[i])) ++i;
    ++i;
    ChatCommand command;
    std::size_t name_begin = i;
    while (i < text.size() && !isSpace(text[i])) ++i;
    command.name.reserve(i - name_begin);
    for (std::size_t k = name_begin; k < i; ++k) command.name.push_back(toLowerAscii(text[k]));
    while (i < text.size()) {
        while (i < text.size() && isSpace(text[i])) ++i;
        if (i >= text.size()) break;
        std::size_t const arg_begin = i;
        while (i < text.size() && !isSpace(text[i])) ++i;
        command.args.emplace_back(text.substr(arg_begin, i - arg_begin));
    }
    return command;
}

std::vector<std::string> matchMapNames(std::span<std::string const> names,
                                       std::string_view needle) {
    if (needle.empty()) return std::vector<std::string>(names.begin(), names.end());
    for (std::string const& name : names) {
        if (equalsIgnoreCase(name, needle)) return {name};
    }
    std::vector<std::string> matches;
    for (std::string const& name : names) {
        if (containsIgnoreCase(name, needle)) matches.push_back(name);
    }
    return matches;
}

}  // namespace unbound
