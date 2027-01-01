/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "src/unbound/config/game_config.hpp"
#include "src/unbound/input/keymap.hpp"
#include "src/unbound/overview/overview_structures.hpp"
#include "src/unbound/render/view_state.hpp"
#include "src/unbound/shell/session_datums.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/profile/profile_data.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/debug.hpp"
#include "unbound/state/flag.hpp"

// The HUD half of a frame's render input (render/view_state.hpp's HudState), factored out of
// main.cpp's render loop next to frame_scene.hpp so tools/scene_viewer builds the same
// HudState the game does from plain values. GUIDELINES "the main loop shall be only minimal
// orchestration."
namespace unbound::app {

/// \brief The `hud` domain's 64 lines, off `config` in order (`hud_element_1` at index 0 ..
///   `hud_element_64` at index 63) -- what `render::parseHudLayout` takes. Pure.
[[nodiscard]] std::array<std::string, 64> hudLinesFromConfig(GameConfig const& config);

/// \brief The spectator layout's 64 lines off `config` in order
///   (`spectator_element_1` at index 0 .. `spectator_element_64` at index 63). Pure.
[[nodiscard]] std::array<std::string, 64> spectatorHudLinesFromConfig(GameConfig const& config);

/// \brief The `file` of the first ENABLED `k_crosshair` element of `layout`, in element order;
///   "" when there is none. Pure.
[[nodiscard]] std::string crosshairNameFromLayout(render::HudLayout const& layout);

/// \brief This frame's `HudKeyLevels` off the sampled `ActionLevels`, for the `keymap` HUD
///   element -- render:api may not depend on `input`, so this is the one place the two
///   vocabularies cross.
/// \detail Lit by effect: `up` = `k_up || k_up_jump || k_up_jet || k_up_jump_jet`; `jump` = `k_jump
/// ||
///   k_up_jump || k_up_jump_jet`; `down` = `k_down || k_ski_down`; `ski` = `k_ski || k_ski_down`;
///   `jet` = `k_jet || k_up_jet || k_up_jump_jet`; `move_left/right/forward/back` = `k_move_left/
///   k_move_right/k_move_forward/k_move_back`; `fire` = `k_fire`; `reload` = `k_reload`; `mark` =
///   `k_marker_laser`; `arm` = `k_throw || k_weapon_slot_arm`. Every other action (`k_attach`,
///   melee, the numbered weapon slots, view, FOV and trajectory keys) is ignored. Pure.
[[nodiscard]] HudKeyLevels hudKeyLevelsFromActionLevels(ActionLevels const& levels);

/// \brief `HudKeyLevels` off a `PlayerInputState`, for a caller that drives the sim without the
///   key mapper (tools/scene_viewer's scripted input).
/// \detail By effect, as far as the input shows it: `up = controls.thrust_z > 0`, `jump =
///   intents.jump_pressed`, `down = controls.thrust_z < 0`, `ski = controls.ski_held`, `jet =
///   controls.jet_held`, `move_*` copy the same-named controls, `fire = controls.fire_held`,
///   `reload = intents.reload_pressed`, `mark = controls.laser_held`, `arm =
///   intents.throw_held || intents.select_slot == InventorySlot::k_arm`. `attach_held`,
///   `dash_pressed`, a `select_slot` naming any other slot and the view angles are ignored. A
///   default-constructed input yields all-false levels. Pure.
[[nodiscard]] HudKeyLevels hudKeyLevelsFromInput(PlayerInputState const& input);

/// \brief The followed agent's recorded keys in a replay, for the `keymap` element.
/// \detail nullopt when `!view.replay_playback.active`, when `followed` is null, or when no entry
///   of `*view.replay_inputs` has `agent_id == followed->spawn.agent_id`. Otherwise, for the first
///   such entry `e`: `hudKeyLevelsFromInput(e.input)` with `fire` also true when
///   `e.input.intents.fire_pressed`. Pure.
[[nodiscard]] std::optional<HudKeyLevels> followedReplayKeys(SessionView const& view,
                                                             PlayerState const* followed);

/// \brief Everything `buildHudState` needs. Pointer members are non-owning and may be null; the
///   caller keeps what they point at alive through the frame's `drawFrame`, exactly as
///   `HudState`'s own non-owning members require.
struct HudStateInput {
    /// The ego's own authoritative snapshot (stale or bodiless is fine; see `spectating`).
    PlayerState snapshot;
    /// Every agent's force breakdown of the current tick (`SessionView::agent_debug`).
    std::vector<AgentDebugSample> agent_debug;
    /// The published world tick (`LocalPlayerView::world_tick`), copied to `HudState::now`.
    TickPoint world_tick = tickFromNanos(0);
    /// True while the local player is a spectator (no body of its own, by choice or funnel).
    bool spectating = false;
    /// The agent a spectator follows this frame, or null (free-flying or not spectating).
    PlayerState const* followed = nullptr;
    /// The published presentation (`SessionView::presentation`), or null for none; non-owning.
    WorldPresentation const* presentation = nullptr;
    AppMode app_mode = AppMode::k_playing;
    suit::SuitType pending_suit_type = suit::SuitType::k_light;
    double fps = 0.0;
    double max_fps = 240.0;
    /// The session thread's live profile (`SessionView::session_profile`); copied to
    /// `HudState::session_profile`.
    std::shared_ptr<profile::LiveProfile const> session_profile;
    int projectile_count = 0;
    NetworkPing ping;
    render::HudLayout const* layout = nullptr;
    /// The crosshair set (see `HudState::crosshair`); copied through by `buildHudState` unchanged.
    render::CrosshairSet const* crosshair = nullptr;
    HudKeyLevels keys;
    /// True when `keys` came from `followedReplayKeys`; copied to `HudState::keymap_followed`.
    bool keymap_followed = false;
    HudWeaponKeyLabels weapon_keys;
    HudKeyLabels key_labels;
    bool hide_melee_slot = false;
    bool hide_arm_slot = false;
    bool show_debug_panel = true;
    OverviewFrame const* overview = nullptr;
    OverviewTerrain const* overview_terrain = nullptr;
    OverviewStructures const* overview_structures = nullptr;
    /// The map's play field (see `HudState::play_field`); copied through unchanged.
    std::optional<PlayBoundsMm> play_field;
    /// True while a modal window sits over the game this frame (the settings menu, the loadout
    /// screen, or the connecting box) -- see `HudState::modal_open` (render/view_state.hpp) for
    /// what it gates. The caller (main.cpp, tools/scene_viewer) owns deciding this from its own
    /// menu/app-mode state; `buildHudState` only carries it through unchanged.
    bool modal_open = false;
    /// The unit speed readings display in (see `HudState::speed_unit`); default km/h. Copied
    /// through by `buildHudState` unchanged.
    render::SpeedUnit speed_unit = render::SpeedUnit::k_kmh;
    /// Per-stat `bar` visibility (see `HudState::bar_stat_visible`); default all true. Copied
    /// through by `buildHudState` unchanged.
    std::array<bool, 5> bar_stat_visible{true, true, true, true, true};
    /// Count of the ego's own live placed items its arm pouch is tied to this frame (see
    /// `HudState::live_owned_placed`); the caller counts `WorldState::deployables` with
    /// `livePlacedCountForArm` (kinematics/arm_pouch.hpp). Copied through by `buildHudState`
    /// unchanged.
    std::uint8_t live_owned_placed = 0;
    /// This frame's match view (see `HudState::match`); copied through by `buildHudState`
    /// unchanged. Non-owning, may be null.
    MatchHudView const* match = nullptr;
    /// The local viewer's own team; `buildHudState` uses it unless the HUD follows an agent (see
    ///   `HudState::local_team`).
    std::uint8_t local_team = 0;
    /// This frame's flags (see `HudState::flags`); copied through unchanged. Non-owning, may be
    /// null.
    std::vector<FlagState> const* flags = nullptr;
    /// The `compass` element's FOV span in degrees (see `HudState::fov_deg`); copied through
    /// unchanged.
    double fov_deg = 90.0;
    /// This frame's `announce` feed lines (see `HudState::announcements`); copied through
    /// unchanged.
    std::vector<HudAnnouncement> announcements;
    /// This frame's `eventlog` feed lines (see `HudState::event_log`); copied through unchanged.
    std::vector<HudAnnouncement> event_log;
    /// Whether `layout` is the spectator layout (see `HudState::spectator_layout`); copied through.
    bool spectator_layout = false;
    /// The spectator player-list rows (see `HudState::spectator_rows`); copied through.
    /// Non-owning, may be null.
    std::vector<render::SpectatorRow> const* spectator_rows = nullptr;
    /// The replay's playback state (see `HudState::playback`); copied through. Non-owning, may be
    /// null.
    PlaybackView const* playback = nullptr;
    /// The followed player's name announcement (see `HudState::follow_announcement`); copied
    /// through.
    std::optional<FollowAnnouncementView> follow_announcement;
};

/// \brief Builds a frame's `HudState` from `input`.
/// \detail The one rule beyond field copies is whose state the per-player panels show:
///   `has_player_state = !input.spectating || input.followed != nullptr` and `snapshot =
///   input.followed ? *input.followed : input.snapshot` (a bodiless spectator never shows the
///   ego's stale bars: the followed agent's own state, or nothing while free-flying);
///   `snapshot_presentation` is `presentationOf(*input.presentation, snapshot's agent_id)`, a
///   default `AgentPresentation` when `input.presentation` is null. Every other
///   `HudState` field is the same-named `input` field, pointers copied as-is (null stays null).
///   `gameplay_hud`, `aim_hud`, `crosshair_hud`, `world_hud`, `slice_view` and
///   `viewer_heading_yaw_override` are left at their defaults -- each backend's `drawFrame` fills
///   them from the `FrameScene`, not the caller. `main_profile` is left null (main.cpp sets it
///   after this call); `session_profile` is copied from `input.session_profile`. `keys` and
///   `keymap_followed` are copied as-is. `modal_open` is copied straight from `input.modal_open`
///   (it is the caller's own decision, not derived from anything else here). `compass_yaw_rad =
///   has_player_state ? yawFromQuantum(snapshot.view_yaw) : nullopt` (with `snapshot` the followed
///   agent's state when following, per the rule above) -- the one derived field besides
///   `has_player_state`/ `snapshot`; `match`, `flags`, `fov_deg`, `announcements`,
///   `event_log`, `follow_announcement`, `play_field` are copied through like every other field.
///   `local_team = followed != nullptr ? followed->spawn.team_id : input.local_team`, the same
///   follow rule as `snapshot`. Pure.
[[nodiscard]] HudState buildHudState(HudStateInput const& input);

/// \brief What only the shell (main.cpp, tools/scene_viewer) knows this frame: widgets and modal
///   state the published `SessionView` has no business carrying.
/// \detail `match`/`announcements`/`event_log` are built by the caller from the very same view
///   (`view.match`'s events, joined against `view.roster`/`view.others`/`view.stats`, the loaded
///   map's zones and the shell's own `bot_suit_memory`/`now_ns` through
///   `ui::announcementsFrom`/`ui::eventLogFrom`, and `view.match` itself through the shell's own
///   banner/colour derivation) -- neither is a plain view field, so both stay shell-supplied rather
///   than computed inside `hudStateInputFrom`.
struct ShellHudInputs {
    AppMode app_mode = AppMode::k_playing;
    suit::SuitType pending_suit_type = suit::SuitType::k_light;
    double fps = 0.0;
    double max_fps = 240.0;
    render::HudLayout const* layout = nullptr;
    render::CrosshairSet const* crosshair = nullptr;
    HudKeyLevels keys;
    HudWeaponKeyLabels weapon_keys;
    HudKeyLabels key_labels;
    /// The F3 debug state (main.cpp's debug_overlay_visible); gates the Player Debug window.
    bool show_debug_panel = true;
    OverviewFrame const* overview = nullptr;
    OverviewTerrain const* overview_terrain = nullptr;
    OverviewStructures const* overview_structures = nullptr;
    /// The map's play field (see `HudState::play_field`); copied through unchanged.
    std::optional<PlayBoundsMm> play_field;
    bool modal_open = false;
    render::SpeedUnit speed_unit = render::SpeedUnit::k_kmh;
    std::array<bool, 5> bar_stat_visible{true, true, true, true, true};
    double fov_deg = 90.0;
    /// True while the local player is a spectator (no body of its own, by choice or funnel).
    bool spectating = false;
    /// The agent a spectator follows this frame, or null (free-flying or not spectating).
    PlayerState const* followed = nullptr;
    /// This frame's match HUD view (see `HudStateInput::match`); non-owning, may be null.
    MatchHudView const* match = nullptr;
    /// This frame's `announce` feed lines (see `HudStateInput::announcements`).
    std::vector<HudAnnouncement> announcements;
    /// This frame's `eventlog` feed lines (see `HudStateInput::event_log`).
    std::vector<HudAnnouncement> event_log;
    /// Whether `layout` is the spectator layout (see `HudState::spectator_layout`).
    bool spectator_layout = false;
    /// The spectator player-list rows (see `HudState::spectator_rows`); non-owning, may be null.
    std::vector<render::SpectatorRow> const* spectator_rows = nullptr;
    /// The followed player's name announcement (see `HudStateInput::follow_announcement`): the
    /// roster name and `ui::followAnnouncementAlpha` of its age; empty when none runs or its
    /// alpha is 0.
    std::optional<FollowAnnouncementView> follow_announcement;
};

/// \brief `HudStateInput` from the published `view` plus the shell-only `shell` inputs.
/// \detail `snapshot = view.local.state` (buildHudState itself picks `followed` over it, per its
///   own doc); `session_profile = view.session_profile`; `projectile_count =
///   view.projectiles->size()`; `ping = view.ping`; `flags = view.flags.get()`; `local_team =
///   view.local.server_team`; `live_owned_placed` is `livePlacedCountForArm(*view.deployables,
///   shown.agent_id, shown.arm.item, shown.spawn.arm_weapon)` (kinematics/deployable.hpp: live
///   mines for a mine arm, live marker turrets for a marker arm, else 0) for whichever agent the
///   HUD is about to show -- `shown` = `*shell.followed` when spectating one, else
///   `view.local.state` -- mirroring `buildHudState`'s own followed-wins snapshot swap, so the arm
///   row's crossed-out pips always match whichever agent's bars are on screen.
///   `hide_melee_slot`/`hide_arm_slot` are `view.tutorial.has_value() &&
///   view.tutorial->hide_melee`/ `hide_arm` (false outside the tutorial). `playback =
///   &view.replay_playback` while `view.replay_playback.active`, else null. `keys` is
///   `followedReplayKeys(view, shell.followed)` when that has a value, else `shell.keys`;
///   `keymap_followed` is true exactly in the first case. Every other field is
///   the same-named `shell` field (`play_field` among them), copied through unchanged. Pure.
[[nodiscard]] HudStateInput hudStateInputFrom(SessionView const& view, ShellHudInputs const& shell);

}  // namespace unbound::app
