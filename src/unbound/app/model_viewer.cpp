/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/app/model_viewer.hpp"

#include <SDL3/SDL.h>

#include <charconv>
#include <filesystem>
#include <fstream>
#include <memory>
#include <optional>
#include <ostream>
#include <stdexcept>
#include <string_view>
#include <system_error>
#include <thread>
#include <utility>

#include "src/unbound/app/model_run.hpp"
#include "src/unbound/app/offscreen_renderer.hpp"
#include "src/unbound/serve/model_shot_spec.hpp"
#include "src/unbound/world/color_palette.hpp"
#include "src/unbound/world/color_scheme.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/viewer_stage.hpp"

namespace unbound::app {

namespace {

using Clock = std::chrono::steady_clock;

constexpr int k_exit_bad_args = 2;
constexpr int k_exit_no_viewer = 3;
constexpr std::chrono::milliseconds k_idle_sleep{1};

/// \brief The whole of `text` as a port in 1..65535, nullopt for anything else.
std::optional<std::uint16_t> parsePort(std::string_view text) {
    std::uint16_t port = 0;
    char const* const text_end = text.data() + text.size();
    auto const [end, error] = std::from_chars(text.data(), text_end, port);
    if (error != std::errc{} || end != text_end || port == 0) return std::nullopt;
    return port;
}

/// \brief A text/plain answer of `text` and a '\n'.
FrameReply textReply(std::string status, std::string const& text) {
    FrameReply reply;
    reply.status = std::move(status);
    reply.body.assign(text.begin(), text.end());
    reply.body.push_back('\n');
    return reply;
}

/// \brief The whole microseconds from `from` to `to`, in decimal.
std::string microsText(Clock::time_point from, Clock::time_point to) {
    return std::to_string(std::chrono::duration_cast<std::chrono::microseconds>(to - from).count());
}

/// \brief The colours live frames are drawn with: the built-in ones, seen by a spectator.
ColorPalette viewerPalette() {
    return buildColorPalette(ColorSettings{}, ColorViewer{std::nullopt, k_spectator_team});
}

/// \brief Draws `scene` with `renderer`, without HUD and overlays; null when the frame gave no
///   picture.
ScreenshotPtr drawModelFrame(Renderer* renderer, FrameScene const& scene,
                             ColorPalette const& palette) {
    HudState hud;
    hud.show_debug_panel = false;
    hud.overlays_hidden = true;
    renderer->requestScreenshot();
    renderer->beginFrame();
    renderer->drawFrame(scene, hud, palette);
    return renderer->takeScreenshot();
}

/// \brief Takes every waiting SDL event; whether a quit was among them.
bool quitRequested() {
    bool quit = false;
    SDL_Event event;
    while (SDL_PollEvent(&event)) quit = quit || event.type == SDL_EVENT_QUIT;
    return quit;
}

}  // namespace

std::variant<ModelViewerArgs, std::string> parseModelViewerArgs(
    std::vector<std::string> const& args) {
    std::optional<std::uint16_t> panel_port;
    std::optional<std::string> ready_file;
    for (std::size_t i = 0; i < args.size(); i += 2) {
        std::string const& flag = args[i];
        bool const is_port = flag == "--panel-port";
        if (!is_port && flag != "--ready-file") return "unknown flag '" + flag + "'";
        if (i + 1 >= args.size()) return "missing value for '" + flag + "'";
        if (is_port ? panel_port.has_value() : ready_file.has_value()) {
            return "duplicate flag '" + flag + "'";
        }
        std::string const& value = args[i + 1];
        if (is_port) {
            panel_port = parsePort(value);
            if (!panel_port) return "invalid panel-port '" + value + "'";
        } else {
            if (value.empty()) return std::string("invalid ready-file ''");
            ready_file = value;
        }
    }
    if (!panel_port) return std::string("--panel-port is required");
    if (!ready_file) return std::string("--ready-file is required");
    return ModelViewerArgs{*panel_port, *ready_file};
}

bool writeReadyFile(std::string const& path, std::string const& line) {
    std::filesystem::path const target(path);
    std::filesystem::path const fresh(path + ".tmp");
    std::error_code error;
    if (target.has_parent_path()) std::filesystem::create_directories(target.parent_path(), error);
    std::ofstream out(fresh, std::ios::binary | std::ios::trunc);
    out << line << '\n';
    out.close();
    if (out) {
        std::filesystem::rename(fresh, target, error);
        if (!error) return true;
    }
    std::filesystem::remove(fresh, error);
    return false;
}

void serveModelFrames(FrameServer& server, ModelDraw const& draw, std::function<bool()> const& stop,
                      std::chrono::milliseconds idle_limit) {
    ModelRun run;
    ColorPalette const palette = viewerPalette();
    std::optional<Clock::time_point> last_frame_at;
    auto const answer = [&](FrameRequest const& request) -> FrameReply {
        if (request.method != "POST" || request.target != "/frame") {
            return textReply("404 Not Found", "unknown endpoint");
        }
        Clock::time_point const started = Clock::now();
        std::int64_t const elapsed_ns = std::chrono::duration_cast<std::chrono::nanoseconds>(
                                            started - last_frame_at.value_or(started))
                                            .count();
        last_frame_at = started;
        auto const parsed = parseModelShotText(request.body);
        if (std::string const* error = std::get_if<std::string>(&parsed)) {
            return textReply("400 Bad Request", *error);
        }
        Clock::time_point const update_from = Clock::now();
        std::string const error = run.update(std::get<ModelShotSpec>(parsed), elapsed_ns);
        Clock::time_point const update_to = Clock::now();
        if (!error.empty()) return textReply("400 Bad Request", error);
        FrameScene const scene = run.scene(palette);
        Clock::time_point const draw_from = Clock::now();
        ScreenshotPtr picture = draw(scene);
        Clock::time_point const draw_to = Clock::now();
        if (!picture) return textReply("500 Internal Server Error", "no picture");
        FrameReply reply;
        reply.content_type = "application/octet-stream";
        reply.headers = {{"X-Frame-Width", std::to_string(picture->width)},
                         {"X-Frame-Height", std::to_string(picture->height)},
                         {"X-Frame-Micros", microsText(update_from, update_to) + "," +
                                                microsText(draw_from, draw_to)}};
        reply.body = std::move(picture->data);
        return reply;
    };

    Clock::time_point last_request_at = Clock::now();
    while (!stop()) {
        if (server.poll(answer) > 0) {
            last_request_at = Clock::now();
            continue;
        }
        if (Clock::now() - last_request_at >= idle_limit) return;
        std::this_thread::sleep_for(k_idle_sleep);
    }
}

int runModelViewer(std::vector<std::string> const& args, std::ostream& err) {
    auto const parsed = parseModelViewerArgs(args);
    if (std::string const* error = std::get_if<std::string>(&parsed)) {
        err << "model-view: " << *error << '\n';
        return k_exit_bad_args;
    }
    auto const& [panel_port, ready_file] = std::get<ModelViewerArgs>(parsed);
    auto const fail = [&err, &path = ready_file](std::string const& reason) {
        err << "model-view: " << reason << '\n';
        static_cast<void>(writeReadyFile(path, "error " + reason));
        return k_exit_no_viewer;
    };

    GameMap const map = viewerStageMap();
    std::unique_ptr<OffscreenRenderer> const offscreen =
        OffscreenRenderer::create("model-view", map, k_model_view_width_px, k_model_view_height_px);
    if (!offscreen) return fail("no GPU: the model viewer needs a display");
    std::optional<FrameServer> server;
    try {
        server.emplace(panel_port);
    } catch (std::runtime_error const& error) {
        return fail(error.what());
    }
    if (!writeReadyFile(ready_file, "port " + std::to_string(server->port()))) {
        return fail("cannot write '" + ready_file + "'");
    }
    ColorPalette const palette = viewerPalette();
    serveModelFrames(
        *server,
        [&offscreen, &palette](FrameScene const& scene) {
            return drawModelFrame(&offscreen->renderer(), scene, palette);
        },
        quitRequested, k_model_viewer_idle_limit);
    return 0;
}

}  // namespace unbound::app
