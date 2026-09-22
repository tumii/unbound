#include "src/unbound/app/tutorial_shell.hpp"

namespace unbound::app {

TutorialShellActions TutorialShell::update(SessionView const& view, ShellEvents const& events) {
    m_view = events.view;
    m_key_names = events.key_names;

    TutorialShellActions actions;
    if (!view.tutorial.has_value()) return actions;
    ui::TutorialView const& tutorial_view = *view.tutorial;

    if (!m_name_answered && events.chat_line_sent.has_value()) {
        if (std::optional<std::string> const name =
                ui::tutorialNameFromInput(*events.chat_line_sent)) {
            m_name_answered = true;
            m_player_name = *name;
            actions.write_player_name = true;
        }
    }

    if (tutorial_view.awaiting_keys && !m_key_picker_opened) {
        m_key_picker_opened = true;
        actions.open_key_picker = true;
    }

    if (events.key_walkthrough_finished && !m_keys_configured) {
        m_keys_configured = true;
        actions.write_player_config = true;
    }

    if (tutorial_view.completed && !m_completion_written) {
        m_completion_written = true;
        actions.write_completion = true;
    }

    return actions;
}

TutorialAppState TutorialShell::appState() const {
    return TutorialAppState{m_view, m_name_answered, m_player_name, m_key_names, m_keys_configured};
}

}  // namespace unbound::app
