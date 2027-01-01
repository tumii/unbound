/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#ifndef UNBOUND_APP_CLI_ARGS_HPP
#define UNBOUND_APP_CLI_ARGS_HPP

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// Argv parsing, shared by BOTH binaries: the client reads every mode, the
// dedicated server reads the port and config selection off the same parse.
// Dependency-free on purpose -- nothing here touches the OS or the config
// files, so it is portable and directly unit-testable.
namespace unbound::app {

// Modes, selected by argv:
//   unbound-client               -> local single-player (with session/local_session.cpp's simulated
//   ping) unbound-client --host        -> listen-server: play locally AND serve joiners
//   unbound-client --connect IP  -> join a host at IP (default port from the config)
//   unbound-client --serve       -> dedicated headless server (no window, no local player)
//   unbound-client --configure   -> browser config panel first; its start action decides
//   unbound-client --map-editor  -> the same panel, opened on its map editor page
//   unbound-client --play        -> local single-player, explicitly (what the config panel's
//                                    "local" start action spawns, so a portable launch's marker
//                                    does not re-open the panel in the child)
//   unbound-client --replay FILE -> watch a recorded replay file
//   unbound-client --model-shot FLAGS... -> render one model shot to a PNG and exit (the
//                                    configure page's model viewer runs this as a child)
//   unbound-client --model-view FLAGS... -> serve live model frames over loopback HTTP from one
//                                    hidden renderer until nobody asks for them
// `unbound-server` is that same --serve role as its own SDL-free binary, and
// ignores the modes it cannot play.
// The map is loaded locally on both ends (not sent); only agent state crosses.
enum class NetMode { k_local, k_host, k_client, k_serve, k_replay, k_model_shot, k_model_view };

struct NetConfig {
    NetMode mode = NetMode::k_local;
    std::string host_address = "127.0.0.1";
    std::uint16_t port = 7777;
    bool configure_first = false;
    /// --map-editor: open the configure panel on its map editor page. Implies configure_first.
    bool map_editor = false;
    // --tutorial: force the 2D tutorial course this launch, regardless of the player config's
    // `tutorial_completed`. Parsed unconditionally (true whenever the flag is present, even
    // alongside --host/--connect/--serve); main.cpp is what restricts it to local play.
    bool tutorial = false;
    // --config-dir override; empty means "unset" (caller falls back to
    // UNBOUND_CONFIG_DIR, then the resolved "configs" default).
    std::string config_dir;
    // --config override: one saved-config name for all nine domains.
    std::optional<std::string> config_name;
    /// --replay: the replay file to play (k_replay); empty otherwise.
    std::string replay_path;
    /// --model-shot: every argv entry after the flag, verbatim (the shot's own flags, parsed by
    /// parseModelShotArgs); empty otherwise.
    std::vector<std::string> model_shot_args;
    /// --model-view: every argv entry after the flag, verbatim (the viewer's own flags, parsed by
    /// parseModelViewerArgs); empty otherwise.
    std::vector<std::string> model_view_args;
    /// --capture and every --capture-* flag (offline replay capture), each followed by the argv
    /// entry after it when there is one, verbatim and in argv order; parsed by
    /// parseCaptureOptions (app/replay_capture.hpp). Empty when no such flag was given.
    std::vector<std::string> capture_args;
    /// --camera-track: the .track.ubd file a --replay session previews live; nullopt when absent,
    /// "" for a trailing flag with no value.
    std::optional<std::string> camera_track_path;
    /// --ui-script: the script a run plays (app/ui_script_input.hpp); nullopt when absent, "" for a
    /// trailing flag with no value.
    std::optional<std::string> ui_script_path;
    /// --ui-capture: where a --ui-script run is recorded (app/live_capture.hpp); nullopt when
    /// absent, "" for a trailing flag with no value.
    std::optional<std::string> ui_capture_dir;
    /// --profile-out: the capture directory (written at exit); empty = no capture.
    std::string profile_out;
    /// --profile-seconds: quit after this many seconds of frames; nullopt = run until closed.
    std::optional<int> profile_seconds;
    /// True when argv named what to do: --host, --connect, --serve, --configure, --map-editor,
    /// --tutorial, --play, --replay, --model-shot or --model-view. False for a bare launch (and for
    /// option-only launches such as --port 7788).
    bool explicit_mode = false;
};

/// \brief Parses argv into a NetConfig, starting from \p default_port and the k_local
///   defaults.
/// \detail Scans argv[1..argc) left to right: `--host`/`--serve` set the mode outright;
///   `--connect`, `--port`, `--config-dir` and `--config` each also consume the following
///   argv entry as their value (a trailing flag with no following entry leaves that field at
///   its default); `--replay` sets mode k_replay and consumes the following entry as
///   replay_path (a trailing `--replay` still sets the mode and leaves replay_path empty);
///   `--configure` sets configure_first; `--map-editor` sets map_editor, configure_first and
///   explicit_mode; `--tutorial` sets tutorial (unconditionally, even
///   alongside an incompatible mode flag); `--play` selects nothing beyond the k_local default --
///   it only sets explicit_mode. `--model-shot` sets mode k_model_shot and explicit_mode and ends
///   the scan: every later argv entry is copied verbatim into model_shot_args (none of them is
///   read as a flag of this parser, none is warned about); `--model-view` does the same with mode
///   k_model_view and model_view_args. Any of --host/--connect/--serve/--configure/--map-editor/
///   --tutorial/--play/--replay/--model-shot/--model-view appearing in the scanned argv sets
///   explicit_mode true; --port, --config-dir and
///   --config alone do not. `--profile-out DIR` consumes the next entry into profile_out; a
///   trailing `--profile-out` leaves profile_out empty and warns. `--profile-seconds N` consumes
///   the next entry and accepts a decimal integer 1..86400 into profile_seconds; anything else
///   (0, negative, "1.5", "abc", a value out of range, a missing value) leaves profile_seconds
///   nullopt and warns. Neither profile flag sets explicit_mode. `--capture` and every token that
///   starts with `--capture-` are appended to capture_args together with the following argv
///   entry, whatever it is (a trailing flag is appended alone). They set no other field, do not
///   set explicit_mode and are not warned about. `--camera-track` consumes the following argv
///   entry into camera_track_path (a trailing flag stores ""); it sets no other field, does not
///   set explicit_mode and is not warned about. `--ui-script` consumes the following argv entry
///   into ui_script_path (a trailing flag stores ""); it sets no other field and does not set
///   explicit_mode. `--ui-capture` consumes the following argv entry into ui_capture_dir (a
///   trailing flag stores ""); it sets no other field and does not set explicit_mode. Any other
///   token is ignored and
///   warned to stdout. Later flags win over earlier ones for the same field (an invalid or
///   trailing later profile flag resets its field to empty or nullopt).
[[nodiscard]] NetConfig parseNetConfig(int argc, char** argv, std::uint16_t default_port);

/// \brief The launch a portable folder gets: a bare start opens the browser panel first.
/// \detail Returns \p parsed unchanged when !portable_marker or parsed.explicit_mode.
///   Otherwise returns a copy with configure_first = true (mode stays k_local). Pure.
[[nodiscard]] NetConfig applyPortableDefaults(NetConfig parsed, bool portable_marker);

/// \brief The launch a config dir without a player gets: a bare start opens the browser panel
///   (the first-start wizard) first.
/// \detail Returns `parsed` with `configure_first = true` when `setup_needed &&
///   !parsed.explicit_mode`; otherwise returns `parsed` unchanged. An explicit mode flag
///   (--host, --connect, --serve, --play, --tutorial, --replay, --configure, --map-editor,
///   --model-shot, --model-view) always wins.
///   Composes with applyPortableDefaults in either order. Pure.
[[nodiscard]] NetConfig applyFirstStartGuard(NetConfig parsed, bool setup_needed);

/// \brief `program` followed by argv[1..argc), each preceded by one space: the command line a
///   profile capture's summary names. argv[0] is not read. Pure.
[[nodiscard]] std::string commandLineText(std::string_view program, int argc, char** argv);

}  // namespace unbound::app

#endif  // UNBOUND_APP_CLI_ARGS_HPP
