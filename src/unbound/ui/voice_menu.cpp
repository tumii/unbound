#include "src/unbound/ui/voice_menu.hpp"

#include <algorithm>
#include <cstddef>

namespace unbound::ui {

namespace {

/// \brief The parent of `node`; nullopt for the root.
/// \pre node < k_voice_menu.size().
std::optional<VoiceMenuNodeId> parentOf(VoiceMenuNodeId node) {
    for (std::size_t i = 0; i < k_voice_menu.size(); ++i) {
        VoiceMenuNode const& candidate = k_voice_menu[i];
        if (node >= candidate.first_child && node < candidate.first_child + candidate.child_count &&
            candidate.child_count > 0) {
            return static_cast<VoiceMenuNodeId>(i);
        }
    }
    return std::nullopt;
}

/// \brief The letters from the root to `node`, the root letter first.
/// \pre node < k_voice_menu.size().
std::string lettersTo(VoiceMenuNodeId node) {
    std::string letters;
    std::optional<VoiceMenuNodeId> at = node;
    while (at.has_value()) {
        letters.push_back(k_voice_menu[*at].letter);
        at = parentOf(*at);
    }
    std::ranges::reverse(letters);
    return letters;
}

}  // namespace

VoiceMenuStep stepVoiceMenu(VoiceMenuNodeId at, char letter) {
    VoiceMenuNode const& node = k_voice_menu[at];
    for (std::size_t i = node.first_child; i < node.first_child + node.child_count; ++i) {
        VoiceMenuNode const& child = k_voice_menu[i];
        if (child.letter != letter) continue;
        if (child.call.has_value()) return VoiceMenuSay{*child.call};
        return VoiceMenuDescend{static_cast<VoiceMenuNodeId>(i)};
    }
    return VoiceMenuMiss{};
}

std::optional<VoiceMenuNodeId> voiceMenuNodeAt(std::string_view path) {
    if (path.empty() || path.front() != k_voice_menu[k_voice_menu_root].letter) {
        return std::nullopt;
    }
    VoiceMenuNodeId at = k_voice_menu_root;
    for (char const letter : path.substr(1)) {
        VoiceMenuStep const step = stepVoiceMenu(at, letter);
        auto const* descend = std::get_if<VoiceMenuDescend>(&step);
        if (descend == nullptr) return std::nullopt;
        at = descend->node;
    }
    return at;
}

std::optional<std::string> voiceMenuPath(VoiceCall call) {
    for (std::size_t i = 0; i < k_voice_menu.size(); ++i) {
        if (k_voice_menu[i].call == call) return lettersTo(static_cast<VoiceMenuNodeId>(i));
    }
    return std::nullopt;
}

std::string voiceChatText(VoiceCall call) {
    std::string const text{voiceLineDescription(call.line).text};
    std::optional<std::string> const path = voiceMenuPath(call);
    if (!path.has_value()) return text;
    return "[" + *path + "] " + text;
}

VoiceMenuView voiceMenuView(VoiceMenuNodeId at) {
    VoiceMenuNode const& node = k_voice_menu[at];
    VoiceMenuView view;
    view.title = lettersTo(at) + " " + std::string{node.label};
    for (std::size_t i = node.first_child; i < node.first_child + node.child_count; ++i) {
        view.rows.push_back({k_voice_menu[i].letter, std::string{k_voice_menu[i].label}});
    }
    return view;
}

}  // namespace unbound::ui
