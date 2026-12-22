/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/serve/request_guard.hpp"

#include <algorithm>
#include <cstddef>
#include <string_view>

namespace unbound {
namespace {

/// \brief `c` with an ASCII capital letter made small; every other byte unchanged.
char asciiLower(char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; }

/// \brief True when `a` and `b` are the same text apart from ASCII case.
bool equalsIgnoringCase(std::string_view a, std::string_view b) {
    return std::ranges::equal(a, b, {}, asciiLower, asciiLower);
}

/// \brief `text` without the spaces and tabs at both ends.
std::string_view trimmed(std::string_view text) {
    std::size_t const first = text.find_first_not_of(" \t");
    if (first == std::string_view::npos) return {};
    return text.substr(first, text.find_last_not_of(" \t") - first + 1);
}

/// \brief How often a header occurs, and the trimmed value of its last occurrence.
struct HeaderMatch {
    std::size_t count = 0;
    std::string_view value;
};

/// \brief True when a line of `headers` starts with a space or tab.
bool hasFoldedLine(std::string_view headers) {
    return headers.starts_with(' ') || headers.starts_with('\t') ||
           headers.find("\r\n ") != std::string_view::npos ||
           headers.find("\r\n\t") != std::string_view::npos;
}

/// \brief The header `name` (any case) in `headers`, lines separated by "\r\n".
/// \detail Spaces and tabs between a name and its colon are ignored, and so is a line without a
///   colon.
/// \pre No line starts with a space or tab (hasFoldedLine).
HeaderMatch findHeader(std::string_view headers, std::string_view name) {
    HeaderMatch match;
    while (!headers.empty()) {
        std::size_t const line_end = headers.find("\r\n");
        std::string_view const line = headers.substr(0, line_end);
        headers =
            line_end == std::string_view::npos ? std::string_view{} : headers.substr(line_end + 2);
        std::size_t const colon = line.find(':');
        if (colon == std::string_view::npos) continue;
        if (!equalsIgnoringCase(trimmed(line.substr(0, colon)), name)) continue;
        ++match.count;
        match.value = trimmed(line.substr(colon + 1));
    }
    return match;
}

/// \brief True when `host` is `127.0.0.1` or `localhost` (any case), alone or followed by `:` and
///   one or more digits.
bool isLoopbackHost(std::string_view host) {
    std::size_t const colon = host.find(':');
    std::string_view const name = host.substr(0, colon);
    if (name != "127.0.0.1" && !equalsIgnoringCase(name, "localhost")) return false;
    if (colon == std::string_view::npos) return true;
    std::string_view const port = host.substr(colon + 1);
    return !port.empty() && port.find_first_not_of("0123456789") == std::string_view::npos;
}

/// \brief True when `origin` is "http://" followed by `host`, compared without case.
bool isOriginOfHost(std::string_view origin, std::string_view host) {
    constexpr std::string_view k_scheme = "http://";
    return equalsIgnoringCase(origin.substr(0, k_scheme.size()), k_scheme) &&
           equalsIgnoringCase(origin.substr(k_scheme.size()), host);
}

}  // namespace

bool isOwnPanelRequest(std::string_view headers) {
    if (hasFoldedLine(headers)) return false;
    HeaderMatch const host = findHeader(headers, "host");
    if (host.count != 1 || !isLoopbackHost(host.value)) return false;
    HeaderMatch const origin = findHeader(headers, "origin");
    return origin.count == 0 || (origin.count == 1 && isOriginOfHost(origin.value, host.value));
}

}  // namespace unbound
