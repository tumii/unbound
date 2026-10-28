#include "src/unbound/tutorial/shell_state.hpp"

#include <algorithm>

namespace unbound::tutorial {

namespace {

/// \brief The index of `kind` in TutorialShell's per-kind dismissed flags.
std::size_t popupIndex(ui::TutorialPopupKind kind) { return static_cast<std::size_t>(kind); }

/// \brief `rgb` with every channel clamped to 0..255.
std::array<int, 3> clampedRgb(std::array<int, 3> rgb) {
    for (int& channel : rgb) channel = std::clamp(channel, 0, 255);
    return rgb;
}

}  // namespace

TutorialShellActions TutorialShell::update(SessionView const& view, ShellEvents const& events) {
    m_view = events.view;
    m_key_names = events.key_names;
    m_now_ns = events.now_ns;
    m_loadout_picks = events.loadout_picks;
    m_pending_loadout = events.pending_loadout;
    m_third_port = events.third_port;
    m_third_ports_enabled = events.third_ports_enabled;

    TutorialShellActions actions;
    m_in_tutorial = view.tutorial.has_value();
    if (!m_in_tutorial) {
        m_awaiting_name = false;
        m_view_popup.reset();
        m_popup_first_seen_ns.reset();
        return actions;
    }
    ui::TutorialView const& tutorial_view = *view.tutorial;
    m_awaiting_name = tutorial_view.awaiting_name;

    if (m_awaiting_name && !m_name_answered && events.name_confirmed.has_value()) {
        if (std::optional<std::string> const name =
                ui::tutorialNameFromInput(events.name_confirmed->name)) {
            m_name_answered = true;
            m_player_name = *name;
            actions.install_player_config =
                NameDialogResult{*name, clampedRgb(events.name_confirmed->suit_rgb),
                                 clampedRgb(events.name_confirmed->effect_rgb)};
        }
    }

    std::optional<ui::TutorialPopup> const previous = currentPopup();
    m_view_popup = tutorial_view.popup;
    std::optional<ui::TutorialPopup> const current = currentPopup();
    if (!current.has_value()) {
        m_popup_first_seen_ns.reset();
    } else if (!previous.has_value() || previous->kind != current->kind ||
               !m_popup_first_seen_ns.has_value()) {
        m_popup_first_seen_ns = m_now_ns;
    }
    if (events.popup_dismissed && popupDismissible()) {
        m_popup_dismissed[popupIndex(current->kind)] = true;
        m_popup_first_seen_ns.reset();
    }

    if (tutorial_view.awaiting_keys && !m_key_picker_opened) {
        m_key_picker_opened = true;
        actions.open_key_picker = true;
    }

    if (events.key_walkthrough_finished && !m_keys_configured) {
        m_keys_configured = true;
        actions.save_keys = true;
    }

    // ISSUE 26-10-27-04 Tutorial loadout step: leftovers from review
    bool const loadout_gate_open = tutorial_view.gates.loadout_screen || tutorial_view.completed;
    if (!loadout_gate_open) {
        m_loadout_screen_was_open = false;
    } else if (events.loadout_screen_open) {
        m_loadout_screen_was_open = true;
    } else if (m_loadout_screen_was_open) {
        m_loadout_screen_visited = true;
    }

    if (tutorial_view.completed && !m_completion_written) {
        m_completion_written = true;
        actions.write_completion = true;
    }

    return actions;
}

void TutorialShell::adoptPlayer(std::string player_name) {
    if (m_name_answered) return;
    m_name_answered = true;
    m_player_name = std::move(player_name);
}

TutorialAppState TutorialShell::appState() const {
    return TutorialAppState{m_view,
                            m_name_answered,
                            m_player_name,
                            m_key_names,
                            m_keys_configured,
                            m_loadout_screen_visited,
                            m_loadout_picks,
                            m_pending_loadout,
                            m_third_port,
                            m_third_ports_enabled,
                            m_popup_dismissed};
}

bool TutorialShell::nameDialogOpen() const {
    return m_in_tutorial && m_awaiting_name && !m_name_answered;
}

std::optional<ui::TutorialPopup> TutorialShell::currentPopup() const {
    if (!m_in_tutorial || !m_view_popup.has_value()) return std::nullopt;
    if (m_popup_dismissed[popupIndex(m_view_popup->kind)]) return std::nullopt;
    return m_view_popup;
}

bool TutorialShell::popupDismissible() const {
    if (!currentPopup().has_value() || !m_popup_first_seen_ns.has_value()) return false;
    return m_now_ns - *m_popup_first_seen_ns >= ui::k_tutorial_popup_min_open_ns;
}

bool TutorialShell::dialogOpen() const { return nameDialogOpen() || currentPopup().has_value(); }

}  // namespace unbound::tutorial
