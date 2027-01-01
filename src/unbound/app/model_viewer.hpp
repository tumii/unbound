/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <chrono>
#include <cstdint>
#include <functional>
#include <iosfwd>
#include <string>
#include <variant>
#include <vector>

#include "src/unbound/render/renderer_api.hpp"
#include "src/unbound/serve/frame_server.hpp"

// The client's `--model-view` mode: one offscreen renderer kept alive behind a loopback HTTP server
// that answers each description of a suit with a finished picture of it.
namespace unbound::app {

/// \brief The size of a live model frame, pixels.
inline constexpr int k_model_view_width_px = 1280;
inline constexpr int k_model_view_height_px = 720;

/// \brief How long the viewer stays without a request before it ends itself.
inline constexpr std::chrono::milliseconds k_model_viewer_idle_limit{300'000};

/// \brief What `--model-view` is told.
struct ModelViewerArgs {
    std::uint16_t panel_port = 0;
    std::string ready_file;
};

/// \brief Parses `--panel-port <1..65535> --ready-file <path>`, both required, in any order.
/// \detail The token after a flag is always its value. The first offending token decides:
///   "unknown flag '<f>'", "missing value for '<f>'", "duplicate flag '<f>'", "invalid panel-port
///   '<v>'" (anything but plain decimal digits in range), "invalid ready-file ''"; then
///   "--panel-port is required", "--ready-file is required". Pure.
[[nodiscard]] std::variant<ModelViewerArgs, std::string> parseModelViewerArgs(
    std::vector<std::string> const& args);

/// \brief Writes `line` and a '\n' as the whole content of `path`, so that a reader sees either the
///   old file or all of the new one (written beside it as `<path>.tmp` and renamed); creates the
///   directory.
/// \return False when it could not be written.
[[nodiscard]] bool writeReadyFile(std::string const& path, std::string const& line);

/// \brief Draws one scene and gives its pixels, null when there are none.
using ModelDraw = std::function<ScreenshotPtr(FrameScene const&)>;

/// \brief Serves POST /frame on `server` from one ModelRun until `stop` returns true or no request
///   was handed over for `idle_limit`, counted from the call and from each request.
/// \detail The body is a spec in parseModelShotText's form. 200 application/octet-stream with the
///   drawn pixels (width * height * 4 bytes, R G B A) and the headers X-Frame-Width, X-Frame-Height
///   and X-Frame-Micros "<update>,<draw>" (whole microseconds of ModelRun::update and of `draw`);
///   400 text/plain with the parser's or ModelRun::update's message and a '\n'; 500 text/plain "no
///   picture\n" when `draw` gives null; 404 text/plain "unknown endpoint\n" for any other method or
///   target. The time handed to ModelRun::update is the wall time since the last answered /frame
///   request, whatever its answer, 0 for the first; it is taken where each request is handed over,
///   so the time spent on an answer counts for the next one. `stop` is asked at least every 50 ms
///   while no request is being answered.
void serveModelFrames(FrameServer& server, ModelDraw const& draw, std::function<bool()> const& stop,
                      std::chrono::milliseconds idle_limit);

/// \brief The `--model-view` mode: boots the offscreen 3D renderer on the viewer stage, writes
///   "port <N>" to the ready file once frames can be asked for, and serves them (serveModelFrames)
///   until SDL reports a quit (SIGTERM included) or the idle limit ends it.
/// \return 0 after a normal end; 2 for bad arguments ("model-view: <message>" on `err`, no file
///   written); 3 when the renderer or the socket cannot start or the ready file cannot be written,
///   after "error no GPU: the model viewer needs a display" or "error <reason>" went to the ready
///   file where that is possible.
[[nodiscard]] int runModelViewer(std::vector<std::string> const& args, std::ostream& err);

}  // namespace unbound::app
