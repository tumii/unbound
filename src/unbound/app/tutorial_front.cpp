/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/app/tutorial_front.hpp"

#include <cstdio>
#include <utility>

#include "src/unbound/app/config_menu.hpp"
#include "src/unbound/config/player_set.hpp"
#include "src/unbound/tutorial/course.hpp"
#include "unbound/common/gender.hpp"

namespace unbound::app {

GameConfig withNameDialogAnswers(GameConfig fresh, tutorial::NameDialogResult const& chosen) {
    fresh.player_name = chosen.name;
    fresh.player_color_r = chosen.suit_rgb[0];
    fresh.player_color_g = chosen.suit_rgb[1];
    fresh.player_color_b = chosen.suit_rgb[2];
    fresh.effect_color_r = chosen.effect_rgb[0];
    fresh.effect_color_g = chosen.effect_rgb[1];
    fresh.effect_color_b = chosen.effect_rgb[2];
    fresh.player_gender = std::string(genderName(chosen.gender));
    return fresh;
}

std::vector<std::string> TutorialFrontEnd::begin(GameMap const* map,
                                                 std::string const& active_player,
                                                 std::string const& player_name) {
    std::vector<std::string> problems = tutorial::resolveCourseMap(*map).problems;
    if (!problems.empty()) return problems;
    m_director.emplace(tutorial::k_tutorial_spawn_hold_s, map);
    if (!isProtectedConfigName(active_player)) {
        m_shell.adoptPlayer(player_name);
        m_config_name = active_player;
        m_name_dialog_seeded = true;
        std::printf("[tutorial] playing as config '%s'\n", active_player.c_str());
    }
    return problems;
}

tutorial::TutorialChannels TutorialFrontEnd::channels() {
    return tutorial::TutorialChannels{&*m_director, &m_app_buffer};
}

TutorialFrameResult TutorialFrontEnd::update(SessionView const& view,
                                             TutorialFrameFacts const& facts,
                                             std::string const& config_dir, GameConfig* config) {
    tutorial::ShellEvents const events{
        m_name_confirmed,    m_popup_dismissed,        m_popup_quit,
        facts.view,          facts.key_names,          facts.loadout_screen_open,
        facts.loadout_picks, facts.pending_loadout,    facts.now_ns,
        facts.third_port,    facts.third_ports_enabled};
    m_name_confirmed.reset();
    m_popup_dismissed = false;
    m_popup_quit = false;
    tutorial::TutorialShellActions const actions = m_shell.update(view, events);
    bool rebind = false;
    if (actions.install_player_config.has_value()) {
        tutorial::NameDialogResult const& chosen = *actions.install_player_config;
        GameConfig fresh = withNameDialogAnswers(freshPlayerConfig(config_dir), chosen);
        fresh.player_uid = generatePlayerUid();
        std::string const slug =
            uniqueConfigName(config_dir, configNameFromPlayerName(chosen.name));
        if (installPlayerConfig(config_dir, slug, fresh)) {
            m_config_name = slug;
            std::printf("[tutorial] config '%s' is now active\n", slug.c_str());
        } else {
            std::printf("[tutorial] could not write config '%s' -- this session only\n",
                        slug.c_str());
        }
        *config = fresh;
        rebind = true;
    }
    if (actions.write_completion) {
        config->tutorial_completed = true;
        if (m_config_name.has_value()) {
            saveConfigDomain(config_dir, ConfigSection::k_player, *m_config_name, *config);
        }
        std::printf("[tutorial] complete -- free play unlocked\n");
    }
    return TutorialFrameResult{rebind, actions.quit_game};
}

bool TutorialFrontEnd::dialogOpen() const { return m_shell.dialogOpen(); }

void TutorialFrontEnd::publishAppState() { m_app_buffer.publish(m_shell.appState()); }

void TutorialFrontEnd::drawDialogs(GameConfig const& config, bool dim, int ui_w, int ui_h) {
    if (m_shell.nameDialogOpen()) {
        if (!m_name_dialog_seeded) {
            m_name_dialog_seeded = true;
            m_name_dialog.suit_rgb = {static_cast<float>(config.player_color_r) / 255.0f,
                                      static_cast<float>(config.player_color_g) / 255.0f,
                                      static_cast<float>(config.player_color_b) / 255.0f};
            m_name_dialog.effect_rgb = {static_cast<float>(config.effect_color_r) / 255.0f,
                                        static_cast<float>(config.effect_color_g) / 255.0f,
                                        static_cast<float>(config.effect_color_b) / 255.0f};
            m_name_dialog.gender = genderFromName(config.player_gender).value_or(Gender::k_male);
        }
        if (dim) drawModalDim();
        if (std::optional<tutorial::NameDialogResult> result =
                drawTutorialNameDialog(&m_name_dialog, ui_w, ui_h)) {
            m_name_confirmed = std::move(result);
        }
    } else if (std::optional<ui::TutorialPopup> const popup = m_shell.currentPopup()) {
        if (dim) drawModalDim();
        TutorialPopupChoice const choice =
            drawTutorialPopup(*popup, m_shell.popupDismissible(), ui_w, ui_h);
        if (choice == TutorialPopupChoice::k_dismiss) m_popup_dismissed = true;
        if (choice == TutorialPopupChoice::k_quit) m_popup_quit = true;
    }
}

}  // namespace unbound::app
