#pragma once

#include <optional>
#include <string>
#include <string_view>

#include "src/unbound/app/session_view.hpp"
#include "src/unbound/app/tutorial_channels.hpp"
#include "src/unbound/ui/tutorial_view.hpp"

// PLAN-session-view: the tutorial's SHELL half, split out of main.cpp -- a pure state machine
// over the published SessionView and the shell's own one-shot events. The director (physics
// thread, app/tutorial_director.hpp) stays exactly where it is; this class only decides WHEN the
// shell must act (open the key walkthrough, write config) from what the director's TutorialView
// reports each frame.
namespace unbound::app {

/// \brief What the shell tells `TutorialShell::update` happened this frame, on top of the
///   published `SessionView`.
struct ShellEvents {
    /// The chat line the player just sent (raw typed text), if any this frame; `nullopt` when
    /// none was sent. Ignored once the name has already been answered.
    std::optional<std::string_view> chat_line_sent;
    /// True the frame the shell's own key walkthrough (app/key_picker.hpp's `KeyPickerState`)
    /// reaches `KeyPickerStage::k_done` -- `TutorialShell` does not own that state machine itself
    /// (it is SDL event-driven), only the decision of when to start/finish reacting to it.
    bool key_walkthrough_finished = false;
    /// This frame's view kind (which of side-2d/side-3d/third/first the shell is rendering),
    /// mirrored into `appState()`'s `TutorialAppState::view`.
    TutorialViewKind view = TutorialViewKind::k_side_2d;
    /// This frame's bound-key names, mirrored into `appState()`'s `TutorialAppState::key_names`.
    ui::TutorialKeyNames key_names;
};

/// \brief One-shot actions `main.cpp` must apply after a call to `TutorialShell::update`; every
///   field is false on every call that does not cross the latch it names.
struct TutorialShellActions {
    /// Write the player's name (alone) into the active player config domain -- the frame a chat
    /// line first yields a usable name.
    bool write_player_name = false;
    /// Open the key walkthrough (`app::keyPickerBegin`) -- the rising edge of the tutorial's
    /// `awaiting_keys` phase.
    bool open_key_picker = false;
    /// Mint a fresh identity and install all six config domains under a name-derived slug (then
    /// re-apply the new bindings live) -- the frame the key walkthrough finishes.
    bool write_player_config = false;
    /// Write `tutorial_completed = 1` into the active player config -- the frame the director's
    /// view first reports `completed`.
    bool write_completion = false;
};

/// \brief The tutorial's shell-side state machine: name capture from chat, the key walkthrough's
///   open/finish latch, and the completion write, each firing at most once per run. Tested
///   without SDL.
/// \detail Holds exactly the state a fresh run starts without: `name_answered`/`player_name` (set
///   once `update` sees an accepted chat line), whether the key walkthrough has already been
///   opened and whether it has already been latched configured, and whether completion has
///   already been written -- plus a mirror of the last `view`/`key_names` `update` saw, so
///   `appState()` can stay a plain accessor with no parameters of its own.
class TutorialShell {
   public:
    /// \brief Advances the state machine one frame and returns what `main.cpp` must do about it.
    /// \detail Returns a default (all-false) `TutorialShellActions` whenever `view.tutorial` is
    ///   `nullopt` (outside the tutorial, no action ever fires). Otherwise: `write_player_name`
    ///   fires once, the first call whose `events.chat_line_sent` is accepted by
    ///   `ui::tutorialNameFromInput` (name not yet answered); `open_key_picker` fires once, the
    ///   first call where `view.tutorial->awaiting_keys` is true (regardless of how the walkthrough
    ///   later finishes); `write_player_config` fires once, the first call where
    ///   `events.key_walkthrough_finished` is true; `write_completion` fires once, the first call
    ///   where `view.tutorial->completed` is true. Every one of the four latches is independent and
    ///   monotonic (never re-fires once tripped, regardless of what the view reports afterward).
    TutorialShellActions update(SessionView const& view, ShellEvents const& events);

    /// \brief The `TutorialAppState` to publish to the director this frame: this call's own
    ///   latched `name_answered`/`player_name`/`keys_configured` plus the last `update` call's
    ///   `view`/`key_names`.
    [[nodiscard]] TutorialAppState appState() const;

   private:
    bool m_name_answered = false;
    std::string m_player_name;
    bool m_key_picker_opened = false;
    bool m_keys_configured = false;
    bool m_completion_written = false;
    TutorialViewKind m_view = TutorialViewKind::k_side_2d;
    ui::TutorialKeyNames m_key_names;
};

}  // namespace unbound::app
