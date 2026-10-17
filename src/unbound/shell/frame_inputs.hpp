#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "src/unbound/config/game_config.hpp"
#include "src/unbound/input/bindings.hpp"
#include "src/unbound/input/keymap.hpp"
#include "src/unbound/render/camera_pose.hpp"
#include "src/unbound/shell/keys.hpp"
#include "src/unbound/shell/session_datums.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/game/loadout.hpp"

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
///   with the cameras of the last drawn frame, nullopt when nothing is under the cursor; the app
///   resolves it once when it pumps the event.
struct MouseButtonEvent {
    MouseButton button = k_button_none;
    bool down = true;
    float x = 0.0F;
    float y = 0.0F;
    std::uint8_t clicks = 1;
    std::optional<Vec3d> world_pick;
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
    bool key_walkthrough_capturing = false;
    bool key_walkthrough_open = false;
    bool tutorial_dialog_open = false;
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
    bool spectate = false;                                  ///< the funnel panel's Spectate button
    std::optional<PanelLoadoutPick> funnel_loadout;         ///< a saved row of the funnel panel
    bool confirm_remembered_spawn = false;                  ///< the join prompt's spawn button
};

/// \brief Launch-time constants the frame logic reads, built once by the app before the frame loop.
struct ShellSession {
    bool local_play = false;              ///< the in-process local session (no network)
    bool listen_host = false;             ///< this process hosts the networked session
    bool joined_client = false;           ///< this process joined a session hosted elsewhere
    bool replay_mode = false;             ///< playing back a replay file
    bool tutorial_active = false;         ///< the tutorial course runs
    bool killcam_possible = false;        ///< a host or client session with kill_cam on
    bool host_session_unclamped = false;  ///< the served session has a free heading
    std::int64_t replay_start_ns = 0;     ///< the replay file's first recording time
    std::int64_t replay_end_ns = 0;       ///< the replay file's last recording time
    CameraPose free_camera_start_pose;    ///< where the free spectator and fly cameras start
};

/// \brief Everything one frame of the shell reads.
/// \detail `levels` and `aim_world` are not pump-time values: they depend on what this frame's
///   events change (wheel notches, the view mode, the fly camera), and app/frame_pump leaves them
///   default.
struct FrameInputs {
    std::int64_t now_ns = 0;         ///< steady clock since start
    std::vector<ShellEvent> events;  ///< this frame's events, in the order the window sent them
    ActionLevels levels{};           ///< the action levels after the events, wheel notches included
    std::vector<bool> held_keys;     ///< which keys are held at the pump, indexed by KeyCode
    std::optional<Vec3d> aim_world;  ///< the backend's aim point after the events
    float display_width = 0.0F;      ///< the ImGui display size in pixels at the pump
    float display_height = 0.0F;     ///< the ImGui display size in pixels at the pump
    bool backend_3d = false;         ///< the 3D backend draws this frame
    bool supports_mouselook = false;  ///< the backend can draw the mouselook views
    ImGuiCapture imgui;
    PanelFlags panels;
    PanelActions panel_actions;                     ///< the last frame's panel clicks
    std::shared_ptr<SessionView const> view;        ///< the session view, read once per frame
    GameConfig const* config = nullptr;             ///< app-owned, never null
    ShellBindings const* bindings = nullptr;        ///< app-owned, never null
    InputBindings const* input_bindings = nullptr;  ///< app-owned, never null
    ShellSession const* session = nullptr;          ///< app-owned, never null
};

}  // namespace unbound::shell
