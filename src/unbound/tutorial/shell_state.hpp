/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string>

#include "src/unbound/shell/session_datums.hpp"
#include "src/unbound/tutorial/app_state.hpp"
#include "src/unbound/ui/tutorial_view.hpp"
#include "unbound/common/gender.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/game/loadout.hpp"

// The tutorial's shell half: a pure state machine over the published SessionView and the shell's
// own one-shot events. The director (physics thread, tutorial/director.hpp) changes the world; this
// class only decides WHEN the shell must act (install the config set, show a popup, write
// config) from what the director's TutorialView reports each frame.
namespace unbound::tutorial {

/// \brief What the name dialog returned: the typed name, two colours (each channel 0..255) and
///   the picked gender (`k_male` when not set).
struct NameDialogResult {
    std::string name;
    std::array<int, 3> suit_rgb{};
    std::array<int, 3> effect_rgb{};
    Gender gender = Gender::k_male;
};

/// \brief What the shell tells `TutorialShell::update` happened this frame, on top of the
///   published `SessionView`.
struct ShellEvents {
    /// The name dialog's confirm this frame, if any. Ignored unless the view is awaiting a name,
    /// no confirm was accepted yet and tutorialNameFromInput(name) has a value; channels are
    /// clamped to 0..255.
    std::optional<NameDialogResult> name_confirmed;
    /// The player pressed Enter or "Got it" on the popup this frame.
    bool popup_dismissed = false;
    /// The player pressed "Quit" on the popup this frame. Taken only while the current popup's
    /// kind offers quit (ui::tutorialPopupOffersQuit) and popupDismissible(); otherwise ignored.
    bool popup_quit = false;
    /// This frame's view kind (which of side-2d/side-3d/third/first the shell is rendering),
    /// mirrored into `appState()`'s `TutorialAppState::view`.
    TutorialViewKind view = TutorialViewKind::k_side_2d;
    /// This frame's bound-key names, mirrored into `appState()`'s `TutorialAppState::key_names`.
    ui::TutorialKeyNames key_names;
    /// Whether the loadout screen is open this frame; its first close after an open, both with
    /// the tutorial's loadout gate open, latches `TutorialAppState::loadout_screen_visited`.
    bool loadout_screen_open = false;
    /// The funnel's accepted-pick count this frame, mirrored into `appState()`'s
    /// `TutorialAppState::loadout_picks`.
    std::uint32_t loadout_picks = 0;
    /// The funnel's pending loadout this frame, mirrored into `appState()`'s
    /// `TutorialAppState::pending_loadout`.
    Loadout pending_loadout = defaultLoadout(suit::SuitType::k_light);
    /// Monotonic frame time, ns (any epoch, non-decreasing across calls).
    std::int64_t now_ns = 0;
    /// The third-person port on screen this frame (1..3 while `view == k_third`, else 0),
    /// mirrored into `appState()`'s `TutorialAppState::third_port`.
    std::uint8_t third_port = 0;
    /// The config's enabled third-person ports this frame, mirrored into `appState()`'s
    /// `TutorialAppState::third_ports_enabled`.
    std::array<bool, 3> third_ports_enabled{true, true, true};
};

/// \brief One-shot actions `main.cpp` must apply after a call to `TutorialShell::update`; every
///   field is empty/false on every call that does not cross the latch it names.
struct TutorialShellActions {
    /// Set on the one frame an accepted name_confirmed arrives: the sanitized name
    /// (tutorialNameFromInput), the clamped colours and the confirmed gender, unchanged, to
    /// install as a fresh config set.
    std::optional<NameDialogResult> install_player_config;
    /// Write `tutorial_completed = true` into the tutorial's config set -- the frame the director's
    /// view first reports `completed`, once.
    bool write_completion = false;
    /// Set on the one call a popup_quit is taken: main.cpp ends the process. The popup's kind
    /// counts as dismissed from that call on.
    bool quit_game = false;
};

/// \brief The tutorial's shell-side state machine: the name dialog, the teaching popups and the
///   completion write, each action firing at most once
///   per run. Tested without SDL.
/// \detail Outside the tutorial (`view.tutorial` nullopt) every action is empty/false and no
///   dialog is open. Popups: the view's popup becomes the current popup unless a popup of the
///   same kind was already dismissed this run; it is first seen at the `now_ns` of the first
///   update that reports it, and a `popup_dismissed` is taken only when that update's `now_ns` is
///   at least `ui::k_tutorial_popup_min_open_ns` past first sight (an earlier dismiss is ignored
///   and the popup stays). A dismissed kind never returns, even if the view keeps reporting it.
///   popups_dismissed (appState): true for every kind whose popup_dismissed was taken this run.
class TutorialShell {
   public:
    /// \brief Advances the state machine one frame and returns what `main.cpp` must do about it.
    /// \detail Outside the tutorial: all actions empty/false, nothing latched. Inside:
    ///   `install_player_config` fires on the first accepted `name_confirmed` (the view awaits a
    ///   name, none accepted yet, the name sanitizes to a value) and latches `name_answered`;
    ///   `write_completion` fires once, the first call where `view.tutorial->completed` is true.
    ///   `loadout_screen_visited` latches on the first call with `events.loadout_screen_open` false
    ///   after a call with it true, both inside the tutorial with the loadout gate open
    ///   (`view.tutorial->gates.loadout_screen` or `view.tutorial->completed`); an open seen while
    ///   the gate is closed never counts, and a call with the gate closed forgets an earlier open.
    ///   Once set it stays set. `popup_dismissed` is handled per the class detail, against this
    ///   call's `now_ns` and the popup this call's view reports. A taken `popup_quit` marks the
    ///   current popup's kind dismissed (as a taken popup_dismissed does) and sets quit_game; when
    ///   popup_quit and popup_dismissed arrive in the same call and the quit is taken, the quit is
    ///   what happens (quit_game set, kind dismissed once). An ignored popup_quit (no popup, a kind
    ///   that does not offer quit, before the min-open time, outside the tutorial) changes
    ///   nothing. write_completion is decided in the same call as quit_game, so a call that fires
    ///   both reports both. write_completion fires on the first view with `completed`; that view
    ///   reports the k_complete popup unless an earlier popup is still queued, in which case
    ///   k_complete is reported later, so write_completion always fires no later than the first
    ///   update that reports that popup.
    TutorialShellActions update(SessionView const& view, ShellEvents const& events);

    /// \brief Takes an existing player set's name as the tutorial's answered name, so the name
    ///   dialog never opens.
    /// \detail Latches name_answered with player_name = `player_name` (taken verbatim, no
    ///   sanitizing). From then on, nameDialogOpen() is false and install_player_config never
    ///   fires in this run (a later name_confirmed is ignored); appState() reports name_answered
    ///   and the name. Every other action (write_completion, popups)
    ///   is unaffected. Calling it after a confirm was already accepted, or a second time,
    ///   changes nothing. May be called before the first update.
    void adoptPlayer(std::string player_name);

    /// \brief TutorialAppState for the director: name_answered/player_name latched from the
    ///   accepted confirm or adoptPlayer;
    ///   loadout_screen_visited latched from the loadout screen's first open-then-close with the
    ///   loadout gate open;
    ///   view/key_names/loadout_picks/pending_loadout/third_port/third_ports_enabled from the
    ///   last update (inside or outside
    ///   the tutorial); popups_dismissed true for every kind whose popup_dismissed was taken this
    ///   run.
    [[nodiscard]] TutorialAppState appState() const;

    /// \brief True while the last update's view (inside the tutorial) awaited a name and no
    ///   confirm was accepted yet.
    [[nodiscard]] bool nameDialogOpen() const;

    /// \brief The last update's view popup, unless one of that kind was already dismissed this
    ///   run (nullopt outside the tutorial).
    [[nodiscard]] std::optional<ui::TutorialPopup> currentPopup() const;

    /// \brief Whether a popup_dismissed now would be taken: the current popup has been shown
    ///   (first seen by update) for at least ui::k_tutorial_popup_min_open_ns as of the last
    ///   update's now_ns. False when there is no current popup.
    [[nodiscard]] bool popupDismissible() const;

    /// \brief nameDialogOpen() || currentPopup().has_value() -- the sim input gate's operand.
    [[nodiscard]] bool dialogOpen() const;

   private:
    bool m_in_tutorial = false;
    bool m_awaiting_name = false;
    bool m_name_answered = false;
    std::string m_player_name;
    bool m_completion_written = false;
    bool m_loadout_screen_was_open = false;
    bool m_loadout_screen_visited = false;
    std::uint32_t m_loadout_picks = 0;
    Loadout m_pending_loadout = defaultLoadout(suit::SuitType::k_light);
    std::optional<ui::TutorialPopup> m_view_popup;
    std::optional<std::int64_t> m_popup_first_seen_ns;
    std::array<bool, ui::k_tutorial_popup_kind_count> m_popup_dismissed{};
    std::int64_t m_now_ns = 0;
    TutorialViewKind m_view = TutorialViewKind::k_side_2d;
    ui::TutorialKeyNames m_key_names;
    std::uint8_t m_third_port = 0;
    std::array<bool, 3> m_third_ports_enabled{true, true, true};
};

}  // namespace unbound::tutorial
