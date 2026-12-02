/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/ui/tutorial_view.hpp"

namespace unbound::ui {

namespace {

std::optional<std::string_view> placeholderValue(std::string_view token,
                                                 TutorialKeyNames const& names) {
    if (token == "left") return names.left;
    if (token == "right") return names.right;
    if (token == "up") return names.up;
    if (token == "down") return names.down;
    if (token == "jet") return names.jet;
    if (token == "fire") return names.fire;
    if (token == "slot1") return names.slot1;
    if (token == "slot2") return names.slot2;
    if (token == "respawn") return names.respawn;
    if (token == "side_view") return names.side_view;
    if (token == "toggle_view") return names.toggle_view;
    if (token == "chat") return names.chat;
    if (token == "throw") return names.throw_grenade;
    if (token == "melee") return names.melee;
    if (token == "map") return names.map;
    if (token == "loadout") return names.loadout;
    if (token == "forward") return names.forward;
    if (token == "laser") return names.marker_laser;
    return std::nullopt;
}

bool isAsciiSpaceOrTab(char c) { return c == ' ' || c == '\t'; }

}  // namespace

std::string substituteKeyNames(std::string_view text, TutorialKeyNames const& names) {
    std::string out;
    out.reserve(text.size());
    std::size_t i = 0;
    while (i < text.size()) {
        if (text[i] != '{') {
            out.push_back(text[i]);
            ++i;
            continue;
        }
        std::size_t const close = text.find('}', i);
        if (close == std::string_view::npos) {
            out.append(text.substr(i));
            break;
        }
        std::string_view const token = text.substr(i + 1, close - i - 1);
        std::optional<std::string_view> const value = placeholderValue(token, names);
        if (!value) {
            out.append(text.substr(i, close - i + 1));
        } else if (value->empty()) {
            out.append("(unbound)");
        } else {
            out.append(*value);
        }
        i = close + 1;
    }
    return out;
}

std::optional<std::string> tutorialNameFromInput(std::string_view typed) {
    std::string filtered;
    filtered.reserve(typed.size());
    for (char c : typed) {
        auto const byte = static_cast<unsigned char>(c);
        if (byte < 0x20 || byte == 0x7F) continue;
        filtered.push_back(c);
    }
    std::size_t begin = 0;
    std::size_t end = filtered.size();
    while (begin < end && isAsciiSpaceOrTab(filtered[begin])) ++begin;
    while (end > begin && isAsciiSpaceOrTab(filtered[end - 1])) --end;
    std::string trimmed = filtered.substr(begin, end - begin);
    if (trimmed.size() > k_tutorial_name_max_bytes) trimmed.resize(k_tutorial_name_max_bytes);
    std::size_t trailing_end = trimmed.size();
    while (trailing_end > 0 && isAsciiSpaceOrTab(trimmed[trailing_end - 1])) --trailing_end;
    trimmed.resize(trailing_end);
    if (trimmed.empty()) return std::nullopt;
    return trimmed;
}

}  // namespace unbound::ui
