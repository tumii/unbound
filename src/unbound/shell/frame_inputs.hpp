/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "src/unbound/audio/sound_types.hpp"
#include "src/unbound/config/game_config.hpp"
#include "src/unbound/input/bindings.hpp"
#include "src/unbound/input/keymap.hpp"
#include "src/unbound/overview/overview_structure_levels.hpp"
#include "src/unbound/render/camera_pose.hpp"
#include "src/unbound/render/renderer_api.hpp"
#include "src/unbound/shell/keys.hpp"
#include "src/unbound/shell/session_datums.hpp"
#include "src/unbound/shell/time_scale.hpp"
#include "src/unbound/ui/match_summary_layout.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/overview_level.hpp"
#include "src/unbound/world/spawn_zone.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/game/player_role.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/knowledge.hpp"
#include "unbound/state/round_knowledge.hpp"

// What one frame of the app shell reads: the window events of the frame as SDL-free values, the
// ImGui and panel state they were pumped under, and the session view. The app pumps SDL into these
// (app/frame_pump.hpp); tests build them by hand.
namespace unbound::shell {

/// \brief A key pressed (`down`) or released; `repeat` is the OS auto-repeat of a held key and
///   `mods` the modifier bits held with it.
struct KeyEvent {
    KeyCode key = k_key_unknown;
    bool down = true;
    bool repeat = false;
    KeyMods mods = 0;
};

/// \brief A mouse button pressed (`down`) or released at window pixel (`x`, `y`); `clicks` is 1
///   for a single click, 2 for a double click, and so on.
/// \detail `world_pick` is the point of the spawn map under (`x`, `y`) as the renderer picked it
///   with the cameras of the last drawn frame, nullopt when nothing is under the cursor;
///   `cursor_ray` is the world ray under (`x`, `y`) through the same cameras (nullopt on a backend
///   without 3D cameras). The app resolves both once when it pumps the event.
struct MouseButtonEvent {
    MouseButton button = k_button_none;
    bool down = true;
    float x = 0.0F;
    float y = 0.0F;
    std::uint8_t clicks = 1;
    std::optional<Vec3d> world_pick;
    std::optional<Ray3d> cursor_ray;
};

/// \brief The mouse moved to window pixel (`x`, `y`), by (`dx`, `dy`) pixels since the last
///   motion event (relative motion in relative mouse mode).
struct MouseMotionEvent {
    float x = 0.0F;
    float y = 0.0F;
    float dx = 0.0F;
    float dy = 0.0F;
};

/// \brief The wheel turned by `notches` (positive away from the user, the platform's flipped
///   direction already undone) with the cursor at window pixel (`x`, `y`).
struct MouseWheelEvent {
    float notches = 0.0F;
    float x = 0.0F;
    float y = 0.0F;
};

/// \brief Text was typed. The shell never reads the text (the chat field gets it through ImGui);
///   only the event's place in the frame matters.
struct TextInputEvent {};

/// \brief The window's drawable size changed to `width` x `height` pixels.
struct PixelSizeEvent {
    int width = 0;
    int height = 0;
};

/// \brief The user asked to close the window.
struct QuitEvent {};

/// \brief Any other window event: the shell reads nothing of it, but it keeps its place in the
///   frame so app-side consumers (ImGui) still see every event in order.
struct OtherEvent {};

/// \brief One window event of a frame.
using ShellEvent = std::variant<KeyEvent, MouseButtonEvent, MouseMotionEvent, MouseWheelEvent,
                                TextInputEvent, PixelSizeEvent, QuitEvent, OtherEvent>;

/// \brief What ImGui reported at the end of the last frame, read once when the frame is pumped.
/// \detail Constant over the frame's events, as ImGui recomputes these only when a frame begins.
struct ImGuiCapture {
    bool want_text_input = false;
    bool want_capture_mouse = false;
    bool popup_open = false;
};

/// \brief The app-owned modal panels' state the shell must see, as of the pump.
struct PanelFlags {
    bool settings_open = false;
    bool settings_capturing = false;
    bool loadout_screen_open = false;
    bool tutorial_dialog_open = false;
    /// The summary screen is focused (MatchSummaryScreenState::focused); the shell fills it from
    /// its own state, the app leaves it false.
    bool match_summary_focused = false;
    /// The large scoreboard is open (LargeScoreboardState::open); the shell fills it from its own
    /// state, the app leaves it false.
    bool large_scoreboard_open = false;
};

/// \brief A loadout a panel picked: its row `index` (1-9), the loadout and the row's display name
///   (the loadout screen's Select leaves `name` empty).
struct PanelLoadoutPick {
    int index = 1;
    Loadout loadout;
    std::string name;
};

/// \brief The clicks the ImGui panels reported while the last frame was drawn; the shell consumes
///   them in the next frame.
struct PanelActions {
    std::optional<PanelLoadoutPick> loadout_screen_select;  ///< the loadout screen's Select
    std::optional<std::uint8_t> pick_team;                  ///< a team button of the funnel panel
    bool auto_team = false;                                 ///< the funnel panel's Auto button
    std::optional<PlayerRole> pick_role;                    ///< a role button of the funnel panel
    bool spectate = false;                                  ///< the funnel panel's Spectate button
    std::optional<PanelLoadoutPick> funnel_loadout;         ///< a saved row of the funnel panel
    bool open_team_panel = false;                           ///< a click on the done SELECT TEAM
    /// The team button under the mouse while the last frame drew; nullopt over anything else.
    std::optional<std::uint8_t> hovered_team;
    std::optional<ui::HighlightPick> highlight_pick;  ///< a replayable award of the summary
    /// The chat field's Enter with what was typed (possibly empty): the field closes and a
    /// non-empty line is sent in the field's scope.
    std::optional<std::string> chat_send;
};

/// \brief The render backend swap the app ran at the top of this frame, as the cameras asked for
///   it (CameraState::pending_backend_swap).
struct BackendSwap {
    bool succeeded = false;  ///< the wanted backend came up
    bool to_3d = false;      ///< the swap wanted the 3D backend
};

/// \brief The loaded map and what the app derives from it once per map load.
/// \detail The pointers are app-owned, outlive the frame, and are never null in a frame the shell
///   steps.
struct ShellMap {
    GameMap const* map = nullptr;
    OverviewLevels const* overview_levels = nullptr;  ///< one overview grid per map level
    OverviewStructureLevels const* overview_structures =
        nullptr;  ///< one overview structure list per map level
    std::vector<MapObjective> const* flag_stands = nullptr;
    double max_terrain_mm = 0.0;  ///< the map's highest terrain (app::maxTerrainHeightMm)
};

struct CameraTrack;  // shell/camera_track.hpp

/// \brief The app's knowledge step for a knowledge POV agent (`knowledgePovAgent`), returning the
///   frame's knowledge or null. Type-erased because the app's knowledge worker must step between
///   the shell's camera step and its frame assembly, and the shell cannot depend on the app.
using KnowledgeFor =
    std::function<TeamKnowledge const*(std::optional<std::uint64_t> knowledge_pov)>;

/// \brief The app's round-knowledge step for the frame's agent knowledge, returning the frame's
///   round knowledge or null (no side, or any playback). Type-erased for the same reason as
///   KnowledgeFor.
using RoundKnowledgeFor = std::function<RoundKnowledge const*(TeamKnowledge const* agents)>;

/// \brief Which live game session this process runs.
enum class ShellNetMode : std::uint8_t {
    k_none,           ///< no live session (a replay or a model shot)
    k_local,          ///< the in-process local session (no network)
    k_listen_host,    ///< this process hosts the networked session
    k_joined_client,  ///< this process joined a session hosted elsewhere
};

/// \brief Launch-time constants the frame logic reads, built once by the app before the frame loop.
struct ShellSession {
    ShellNetMode net_mode = ShellNetMode::k_none;  ///< the live session this process runs
    bool replay_mode = false;                      ///< playing back a replay file
    bool tutorial_active = false;                  ///< the tutorial course runs
    bool killcam_possible = false;                 ///< a host or client session with kill_cam on
    bool host_session_unclamped = false;           ///< the served session has a free heading
    std::int64_t replay_start_ns = 0;              ///< the replay file's first recording time
    std::int64_t replay_end_ns = 0;                ///< the replay file's last recording time
    CameraPose free_camera_start_pose;  ///< where the free spectator and fly cameras start
    bool can_hot_swap = false;          ///< this build links both render backends
    std::string config_dir;             ///< the config directory (the hud and crosshair files)
    Vec3d ego_start_mm{};               ///< the placeholder body's feet before any spawn (mm)
    /// A replay's start camera follows its recorded viewer in third person instead of first.
    bool replay_follow_third = false;
    /// In a replay with active playback (`view.replay_playback.active`), the authored camera track
    /// whose shot (cameraTrackShot at displayedRecordingNs) replaces the drawn camera and FOV
    /// unless released (`ShellState::camera_track`); the follow state, HUD and listener are
    /// unchanged. Null: no track.
    std::shared_ptr<CameraTrack const> camera_track;
};

/// \brief Everything one frame of the shell reads.
/// \detail Every field is a pump-time value: the app fills it before the frame's shell logic runs.
///   `levels` are the held actions without the wheel: the frame ORs in the notches its events
///   leave to the actions (applyWheelNotches). `aim_world` is the backend's aim point for the
///   view mode, fly camera and slice the last frame left, at the pumped cursor.
///   `mouse_dx`/`mouse_dy` is the relative motion since the last read; a frame that changes the
///   relative mouse mode treats it as zero (the app drains it with the switch).
struct FrameInputs {
    std::int64_t now_ns = 0;        ///< steady clock since start
    std::int64_t epoch_now_ns = 0;  ///< the same instant on the steady clock's own epoch
    /// When set, the frame draws at this fraction of a tick (clamped to [0, 1]) instead of the one
    /// its sub-tick clock derives from `now_ns`; unset keeps the clock's fraction. An override
    /// frame neither reads nor updates the remembered sub-tick fraction, so a later unset frame
    /// continues from the last unset frame's fraction.
    std::optional<double> sub_tick_override;
    std::vector<ShellEvent> events;      ///< this frame's events, in the order the window sent them
    ActionLevels levels{};               ///< the held actions at the pump, no wheel notches
    std::vector<bool> held_keys;         ///< which keys are held at the pump, indexed by KeyCode
    std::optional<Vec3d> aim_world;      ///< the backend's aim point at the pump
    float mouse_x = 0.0F;                ///< the cursor's window pixel at the pump
    float mouse_y = 0.0F;                ///< the cursor's window pixel at the pump
    std::uint32_t mouse_buttons = 0;     ///< the held mouse buttons at the pump (buttonMask bits)
    float mouse_dx = 0.0F;               ///< relative mouse motion since the last read (px)
    float mouse_dy = 0.0F;               ///< relative mouse motion since the last read (px)
    bool window_relative_mouse = false;  ///< the window holds the mouse in relative mode
    /// The relative mouse mode the app last applied; nullopt forces the frame to re-apply it.
    std::optional<bool> applied_relative_mouse;
    int window_width = 0;        ///< the window's applied drawable width in pixels
    int window_height = 0;       ///< the window's applied drawable height in pixels
    float display_width = 0.0F;  ///< render::uiViewport(drawable size).width: the logical UI width
    float display_height =
        0.0F;                 ///< render::uiViewport(drawable size).height: the logical UI height
    float ui_scale = 1.0F;    ///< render::uiViewport(drawable size).scale: window px per logical px
    bool backend_3d = false;  ///< the 3D backend draws this frame
    double display_refresh_hz = 0.0;  ///< the window's display refresh rate, Hz; 0 when unknown
    bool supports_mouselook = false;  ///< the backend can draw the mouselook views
    double third_person_distance_scale = 1.0;  ///< the backend's wheel scale of the rig distances
    std::optional<BackendSwap> backend_swap;   ///< the swap the app ran at this frame's top
    bool map_changed = false;  ///< the app loaded the session's new map at this frame's top
    ShellMap map;              ///< the loaded map and its derived data
    /// The wall face the ego's ski lock would attach to (physics-derived; the app computes it from
    /// the view), nullopt without a body.
    std::optional<Vec3<double>> ego_lock_face;
    SoundVec3 ego_velocity{};              ///< the published ego body velocity for the listener
    KeymapSettings keymap_settings;        ///< the key mapper's settings as the app resolved them
    HudWeaponKeyLabels weapon_key_labels;  ///< the weapon keys' labels as the app resolved them
    HudKeyLabels key_labels;               ///< the keymap element's labels
    app::TimeScale time_scale;             ///< the development time scale at the pump
    /// The open loadout screen's nine rows (its working copy) at the pump; read by keys 1-9.
    std::array<Loadout, 9> loadout_screen_rows{};
    ImGuiCapture imgui;
    PanelFlags panels;
    PanelActions panel_actions;               ///< the last frame's panel clicks
    std::shared_ptr<SessionView const> view;  ///< the session view, read once per frame
    /// The local side's knowledge of its enemies this frame (app-owned, valid for the frame), or
    /// null when there is no side (spectator, replay): everything draws unrestricted. Replaced
    /// by `knowledge_for`'s result when that is set.
    TeamKnowledge const* knowledge = nullptr;
    /// When non-null, stepShell calls it once per frame after the spectator camera's step with
    /// the frame's `knowledgePovAgent` (shell/shell.hpp) and draws by the knowledge it returns
    /// (null: everything unrestricted) instead of `knowledge`. The replacement lives inside
    /// stepShell and is not written back to the caller's FrameInputs: the knowledge the frame
    /// used is the stepped frame's `scene.knowledge`. App-owned, built once by the app and valid
    /// for the stepShell call; non-owning, so neither the pump nor stepShell copies it.
    KnowledgeFor const* knowledge_for = nullptr;
    /// The frame's knowledge of enemy rounds, deployables and explosions, or null: replaced by
    /// `round_knowledge_for`'s result when that is set. The app's is non-null only with a side
    /// outside any playback. App-owned, valid for the frame.
    RoundKnowledge const* round_knowledge = nullptr;
    /// When non-null, stepShell calls it once per frame, right after `knowledge_for`, with the
    /// frame's (replaced) `knowledge`, null included, and stores the result in the frame's
    /// `round_knowledge`. The replacement lives inside stepShell and is not written back to the
    /// caller's FrameInputs. App-owned and valid for the stepShell call; non-owning.
    RoundKnowledgeFor const* round_knowledge_for = nullptr;
    GameConfig const* config = nullptr;             ///< app-owned, never null
    ShellBindings const* bindings = nullptr;        ///< app-owned, never null
    InputBindings const* input_bindings = nullptr;  ///< app-owned, never null
    ShellSession const* session = nullptr;          ///< app-owned, never null
};

}  // namespace unbound::shell
