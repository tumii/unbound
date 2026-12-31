/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <optional>

#include "src/unbound/config/game_config.hpp"
#include "src/unbound/input/keymap.hpp"
#include "src/unbound/render/fov.hpp"
#include "src/unbound/render/renderer_api.hpp"
#include "src/unbound/render/view_state.hpp"
#include "src/unbound/shell/cameras.hpp"
#include "src/unbound/shell/debug_spectate.hpp"
#include "src/unbound/shell/frame_inputs.hpp"
#include "src/unbound/shell/hold_or_toggle.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/state/controls.hpp"

// The player's controls for one frame: the sampled action levels and the ego's context (from the
// published session view) turned into the PlayerInputState the sim receives, plus the FOV and the
// hold-or-toggle preview keys.
namespace unbound::shell {

/// \brief The controls' state carried from frame to frame.
struct ControlsState {
    KeyMapper key_mapper;                      ///< edge and latch state of the gameplay keys
    ActionLevels prev_action_levels{};         ///< the FOV keys' edge-detection frame
    bool prev_ego_has_body = false;            ///< whether the ego had a body last frame
    app::HoldOrToggle trajectory_preview_key;  ///< Left Alt: the own path tube
    app::HoldOrToggle marker_laser_key;        ///< Left Shift: the marker laser
    /// The laser key reads as up until it is released (set on a spawn or death).
    bool marker_laser_wait_release = false;
    render::FovControlState fov_state;    ///< the stepped FOV base the player dialled in
    int fov_rest_seen = 0;                ///< the config.fov_deg the base was last seeded from
    double look_fov_deg = 0.0;            ///< the FOV the last frame targeted (mouse look scaling)
    PlayerControls last_body_controls{};  ///< the controls the body received last frame
};

/// \brief The frame's shell state the controls read that the shell's other state owners keep
///   (the screen, the join funnel, the routing, the panels and the active slice), as of after this
///   frame's events, plus the values the app resolves itself. The cameras' state is passed to
///   updateControls on its own.
struct ControlsContext {
    AppMode app_mode = AppMode::k_playing;  ///< the screen the shell shows
    bool funnel_watching = false;           ///< the join funnel watches (spectator step)
    bool chat_input_open = false;           ///< the chat field is open
    PanelFlags panels;                      ///< the modal panels after this frame's events
    double side_view_yaw = 0.0;             ///< the slice direction's yaw, used in the side view
    std::optional<Vec3d> facing_normal;     ///< the lock face the attach arrow points at
    KeymapSettings keymap_settings;         ///< the key mapper's settings from the config
    /// An unbound first-person wheel notch away from the player: one FOV step in (narrower).
    bool wheel_fov_step_in = false;
    /// An unbound first-person wheel notch toward the player: one FOV step out (wider).
    bool wheel_fov_step_out = false;
    /// F5's debug spectate body route (shell::debugSpectateRoute); nullopt outside it.
    std::optional<app::BodyInputRoute> body_route;
    std::vector<KeyCode> masked_keys;  ///< keys the voice menu holds
};

/// \brief One frame's controls.
struct ControlsOutput {
    PlayerInputState input;              ///< what the app publishes to the sim
    bool input_live = false;             ///< no modal owns input and the app is playing
    ActionLevels levels{};               ///< the levels the controls used, after every mask
    double fov_target_deg = 0.0;         ///< the FOV the view eases toward
    bool trajectory_preview_on = false;  ///< the own path tube shows
};

/// \brief The controls' initial state: the FOV base, its rest and the look FOV seeded from
///   `config.fov_deg`, every key released, no body seen.
[[nodiscard]] ControlsState makeControlsState(GameConfig const& config);

/// \brief This frame's player controls from the action levels, the ego context of the published
///   view and the cameras' look state.
/// \pre `in.view`, `in.config` and `in.input_bindings` are non-null.
/// \detail In this order:
///   - A change of `in.view->local.has_body` against `prev_ego_has_body` resets the key mapper
///     (a key held across a spawn or death does not fire a second edge) and sets
///     `marker_laser_wait_release`, then the flag follows.
///   - input_live = app::simInputLive(app_mode, panels.settings_open, chat_input_open,
///     panels.loadout_screen_open || panels.match_summary_focused, panels.tutorial_dialog_open).
///     When it is false every level is dropped (all false) for everything below.
///   - With panels.large_scoreboard_open the fire, throw and melee-attack levels are dropped;
///     every other level stays.
///   - dropKeyLevels(*in.input_bindings, masked_keys, &levels) before every later use of the
///     levels (FOV, preview and laser keys, key mapper): an action bound to a key the voice menu
///     holds stays off until that key is released.
///   - FOV: app::fovCommandsFromLevels against `prev_action_levels` (then stored), the context's
///     wheel steps ORed in; a `config.fov_deg` different from `fov_rest_seen` re-seeds the base
///     to the normalised rest; render::applyFovCommands gives fov_target_deg, which
///     `look_fov_deg` takes. The wheel steps are not gated by input_live (the routing decides
///     when a notch becomes one): they apply even while input is not live.
///   - The weapon-select levels (slots 1-4, melee, arm, next, prev, last) are dropped while the
///     funnel watches.
///   - In a tutorial session (`in.session` non-null and tutorial_active) the levels pass
///     app::applyTutorialGates with the view's tutorial gates (a view without a tutorial: all
///     gates closed, not completed).
///   - The hold-or-toggle trajectory preview key (config.trajectory_preview_toggle) gives
///     trajectory_preview_on.
///   - The key mapper maps the levels with app::egoContextFrom(view, facing_normal), the
///     context's settings, the tick of `in.now_ns`, the aim point (`in.aim_world`, origin when
///     unset) and the view angles: {cameras.look_heading_yaw, cameras.look_view_pitch} in a
///     mouselook view (cameras.view_mode not k_side), {side_view_yaw, 0} in the side view.
///   - The laser key: a laser level that is up clears `marker_laser_wait_release`; while that is
///     set the level reads as up, so a laser key held across a spawn needs a fresh press. The
///     level then follows app::updateLaserKey with `guided_current` =
///     guidedCarrierAfterSelect(view.local.state, mapped intents' select_slot): a press applies
///     to the slot that is current after this frame's switch (on a guided carrier, the large
///     carrier's slot or the arm slot while the arm fires a weapon, the raw level passes,
///     whatever config.marker_laser_toggle says; on any other slot it toggles or holds the
///     hand-weapon laser). The controls' laser_held is input_live and the laser key's result.
///   - With `body_route` set, the mapped input passes app::routedBodyControls (held = the
///     last_body_controls) and app::routedBodyIntents. last_body_controls then takes the
///     controls the body receives this frame, so a held view and aim survive k_keys and k_none
///     and a return to k_full resumes from the live input of that frame (held keys are not
///     replayed as edges).
///   Pure apart from `state`.
[[nodiscard]] ControlsOutput updateControls(ControlsState& state, FrameInputs const& in,
                                            CameraState const& cameras,
                                            ControlsContext const& context);

}  // namespace unbound::shell
