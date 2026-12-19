/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "src/unbound/app/shell_panels.hpp"
#include "src/unbound/config/game_config.hpp"
#include "src/unbound/shell/session_datums.hpp"
#include "src/unbound/sync/snapshot_buffer.hpp"
#include "src/unbound/tutorial/app_state.hpp"
#include "src/unbound/tutorial/channels.hpp"
#include "src/unbound/tutorial/director.hpp"
#include "src/unbound/tutorial/shell_state.hpp"
#include "src/unbound/ui/tutorial_view.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/gender.hpp"

// The client's tutorial run as main.cpp sees it: one object that owns the director, its app-state
// channel, the shell-side latches, the name dialog and the config set the run writes to, called in
// frame order.
namespace unbound::app {

/// \brief One frame's facts the tutorial front end needs beside the published SessionView.
/// \detail `view`: the view the shell renders (k_side_2d in the 2D backend, else
///   side/third/first by the 3D view mode). `now_ns`: monotonic frame time, non-decreasing across
///   calls.
struct TutorialFrameFacts {
    tutorial::TutorialViewKind view = tutorial::TutorialViewKind::k_side_2d;
    ui::TutorialKeyNames key_names;
    std::int64_t now_ns = 0;
    /// \brief Whether the loadout screen is open this frame (tutorial::ShellEvents).
    bool loadout_screen_open = false;
    /// \brief The funnel's accepted loadout picks (shell::FunnelState::loadout_picks).
    std::uint32_t loadout_picks = 0;
    /// \brief The funnel's pending loadout (shell::FunnelState::pending_loadout).
    Loadout pending_loadout = defaultLoadout(suit::SuitType::k_light);
    /// \brief The third-person port on screen (1..3 while `view == k_third`, else 0;
    ///   tutorial::ShellEvents).
    std::uint8_t third_port = 0;
    /// \brief The config's enabled third-person ports (tutorial::ShellEvents).
    std::array<bool, 3> third_ports_enabled{true, true, true};
};

/// \brief What main.cpp must do after TutorialFrontEnd::update.
struct TutorialFrameResult {
    bool rebind = false;     ///< install_player_config fired: re-apply the bindings
    bool quit_game = false;  ///< the completion popup's Quit was taken: end the process
};

/// \brief `fresh` with the WELCOME dialog's answers written into its player fields.
/// \detail player_name = chosen.name; player_color_r/g/b = chosen.suit_rgb[0..2];
///   effect_color_r/g/b = chosen.effect_rgb[0..2]; player_gender = genderName(chosen.gender).
///   Every other field, player_uid included, is returned unchanged. The values are copied as
///   given (TutorialShell already sanitised the name and clamped the channels). Pure.
/// \pre `chosen.gender` is a declared enumerator.
[[nodiscard]] GameConfig withNameDialogAnswers(GameConfig fresh,
                                               tutorial::NameDialogResult const& chosen);

/// \brief The client's tutorial run: the director and its app-state channel, the shell-side
///   latches (tutorial::TutorialShell), the name dialog's buffer, and the config set the run
///   writes to. main.cpp owns at most one and calls it in frame order.
class TutorialFrontEnd {
   public:
    /// \brief Starts the run on `*map`.
    /// \detail Returns tutorial::resolveCourseMap(*map).problems. When that is empty: builds the
    ///   director (spawn hold tutorial::k_tutorial_spawn_hold_s); and when `active_player` is not
    ///   a protected config name (isProtectedConfigName), adopts it (TutorialShell::adoptPlayer
    ///   with `player_name`), makes `active_player` the run's config set, prints
    ///   "[tutorial] playing as config '<active_player>'", and the name dialog never opens.
    ///   When problems are non-empty nothing is built.
    /// \pre `map` non-null and outlives this object; called once.
    [[nodiscard]] std::vector<std::string> begin(GameMap const* map,
                                                 std::string const& active_player,
                                                 std::string const& player_name);

    /// \brief The physics thread's channels: this run's director and app-state buffer.
    /// \pre begin returned no problem.
    [[nodiscard]] tutorial::TutorialChannels channels();

    /// \brief One frame. TutorialShell::update gets `view`, `facts` and whatever the last
    ///   drawDialogs recorded (a name confirm, a popup dismiss, a popup Quit forwarded as
    ///   ShellEvents::popup_quit; each is consumed once). Then its
    ///   actions are applied:
    ///   install_player_config: freshPlayerConfig(config_dir) (default with the newcomer
    ///     loadouts) gets the name, the colours, the gender (withNameDialogAnswers) and a new
    ///     uid, and is installed under
    ///     uniqueConfigName(config_dir,
    ///     configNameFromPlayerName(name)). On success that slug becomes the run's config set
    ///     ("[tutorial] config '<slug>' is now active"); on failure "[tutorial] could not write
    ///     config '<slug>' -- this session only". Either way `*config` becomes the fresh set.
    ///   write_completion: config->tutorial_completed = true, then the player domain is saved into
    ///     the run's config set when there is one; "[tutorial] complete -- free play unlocked".
    ///     It is applied before this call returns, so a quit never skips it.
    /// \return rebind iff install_player_config fired this frame (the caller re-applies its
    ///   bindings); quit_game iff the shell's quit_game fired this frame.
    /// \pre begin returned no problem; `config` non-null.
    [[nodiscard]] TutorialFrameResult update(SessionView const& view,
                                             TutorialFrameFacts const& facts,
                                             std::string const& config_dir, GameConfig* config);

    /// \brief TutorialShell::dialogOpen of this run.
    [[nodiscard]] bool dialogOpen() const;
    /// \brief Publishes TutorialShell::appState() to the app-state buffer.
    void publishAppState();
    /// \brief Draws the name dialog while TutorialShell::nameDialogOpen(), else the current
    ///   popup if any (dismissible per popupDismissible). The modal dim goes under it when `dim`.
    ///   The first time the name dialog shows, its colours and its gender
    ///   (genderFromName(config.player_gender), k_male when invalid) are seeded from `config`.
    ///   Records a confirm, dismiss or Quit for the next update. ImGui; not unit-tested.
    void drawDialogs(GameConfig const& config, bool dim, int ui_w, int ui_h);

   private:
    std::optional<tutorial::TutorialDirector> m_director;
    SnapshotBuffer<tutorial::TutorialAppState> m_app_buffer;
    tutorial::TutorialShell m_shell;
    NameDialogState m_name_dialog;
    bool m_name_dialog_seeded = false;
    std::optional<tutorial::NameDialogResult> m_name_confirmed;
    bool m_popup_dismissed = false;
    bool m_popup_quit = false;
    /// \brief The run's config set (its name), where the key save and the completion write land;
    ///   unset until one is adopted or installed.
    std::optional<std::string> m_config_name;
};

}  // namespace unbound::app
