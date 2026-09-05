#include "src/unbound/ui/tutorial_view.hpp"

#include <optional>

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
    if (token == "slot2") return names.slot2;
    if (token == "slot3") return names.slot3;
    if (token == "respawn") return names.respawn;
    if (token == "side_view") return names.side_view;
    if (token == "toggle_view") return names.toggle_view;
    return std::nullopt;
}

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

std::string_view capKeyName(TutorialCap cap, TutorialKeyNames const& names) {
    switch (cap) {
        case TutorialCap::k_left:
            return names.left;
        case TutorialCap::k_right:
            return names.right;
        case TutorialCap::k_up:
            return names.up;
        case TutorialCap::k_down:
            return names.down;
        case TutorialCap::k_jet:
            return names.jet;
        case TutorialCap::k_fire:
            return names.fire;
        case TutorialCap::k_slot_2:
            return names.slot2;
        case TutorialCap::k_slot_3:
            return names.slot3;
        case TutorialCap::k_respawn:
            return names.respawn;
        case TutorialCap::k_side_view:
            return names.side_view;
        case TutorialCap::k_toggle_view:
            return names.toggle_view;
    }
    return {};
}

}  // namespace unbound::ui
