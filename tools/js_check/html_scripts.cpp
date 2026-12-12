/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "tools/js_check/html_scripts.hpp"

#include <algorithm>
#include <cctype>
#include <optional>

namespace unbound::tools {
namespace {

/// \brief `s` with every ASCII letter lower-cased.
std::string lower(std::string_view s) {
    std::string out(s);
    std::transform(out.begin(), out.end(), out.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return out;
}

/// \brief The value of attribute `name` in a tag's attribute text, quoted or bare.
/// \detail `name` matches only as a whole word that is followed by `=` (spaces allowed around
///   it). An unterminated quote takes the rest of `attrs`. Returns nullopt when no such
///   attribute exists.
std::optional<std::string> attribute(std::string const& attrs, std::string const& name) {
    std::size_t pos = 0;
    while ((pos = attrs.find(name, pos)) != std::string::npos) {
        bool const starts = pos == 0 || std::isspace(static_cast<unsigned char>(attrs[pos - 1]));
        std::size_t eq = pos + name.size();
        while (eq < attrs.size() && std::isspace(static_cast<unsigned char>(attrs[eq]))) ++eq;
        if (!starts || eq >= attrs.size() || attrs[eq] != '=') {
            pos += name.size();
            continue;
        }
        std::size_t v = eq + 1;
        while (v < attrs.size() && std::isspace(static_cast<unsigned char>(attrs[v]))) ++v;
        if (v < attrs.size() && (attrs[v] == '"' || attrs[v] == '\'')) {
            char const q = attrs[v];
            std::size_t const end = attrs.find(q, v + 1);
            return attrs.substr(v + 1, end == std::string::npos ? std::string::npos : end - v - 1);
        }
        std::size_t end = v;
        while (end < attrs.size() && !std::isspace(static_cast<unsigned char>(attrs[end])) &&
               attrs[end] != '>') {
            ++end;
        }
        return attrs.substr(v, end - v);
    }
    return std::nullopt;
}

}  // namespace

std::vector<PageScript> inlineScripts(std::string_view html) {
    std::string const low = lower(html);
    std::vector<PageScript> out;
    std::size_t pos = 0;
    while ((pos = low.find("<script", pos)) != std::string::npos) {
        std::size_t const after = pos + 7;
        if (after >= low.size()) break;
        char const next = low[after];
        if (next != '>' && !std::isspace(static_cast<unsigned char>(next))) {
            pos = after;
            continue;
        }
        std::size_t const tag_end = low.find('>', after);
        if (tag_end == std::string::npos) break;
        std::string const attrs = low.substr(after, tag_end - after);
        std::size_t const body = tag_end + 1;
        std::size_t close = low.find("</script", body);
        if (close == std::string::npos) close = low.size();
        pos = close;
        if (attribute(attrs, "src")) continue;
        std::optional<std::string> const type = attribute(attrs, "type");
        ScriptKind kind = ScriptKind::k_classic;
        if (!type || type->empty() || *type == "text/javascript" ||
            *type == "application/javascript") {
            kind = ScriptKind::k_classic;
        } else if (*type == "module") {
            kind = ScriptKind::k_module;
        } else if (*type == "application/json" || *type == "importmap") {
            kind = ScriptKind::k_json;
        } else {
            continue;
        }
        std::size_t const line =
            1 + static_cast<std::size_t>(std::count(
                    html.begin(), html.begin() + static_cast<std::ptrdiff_t>(body), '\n'));
        out.push_back(PageScript{.kind = kind,
                                 .first_line = line,
                                 .text = std::string(html.substr(body, close - body))});
    }
    return out;
}

}  // namespace unbound::tools
