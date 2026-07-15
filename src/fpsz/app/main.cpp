#include <SDL3/SDL.h>
#include <imgui.h>
#include <imgui_impl_sdl3.h>
#include <imgui_impl_sdlrenderer3.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <exception>
#include <filesystem>
#include <fstream>
#include <map>
#include <optional>
#include <string>
#include <thread>
#include <vector>

#include "src/fpsz/app/session.hpp"
#include "src/fpsz/audio/sound.hpp"
#include "src/fpsz/audio/sound_player.hpp"
#include "src/fpsz/config/game_config.hpp"
#include "src/fpsz/input/input_sampler.hpp"
#include "src/fpsz/physics/state.hpp"
#include "src/fpsz/render/hud.hpp"
#include "src/fpsz/render/renderer.hpp"
#include "src/fpsz/render3d/camera3d.hpp"
#include "src/fpsz/render3d/gpu_context.hpp"
#include "src/fpsz/render3d/terrain_renderer.hpp"
#include "src/fpsz/serve/config_server.hpp"
#include "src/fpsz/sync/snapshot_buffer.hpp"
#include "src/fpsz/world/map_data.hpp"

// The app shell: SDL/ImGui window, input sampling, and the render loop. The
// actual game session -- the per-net-role simulation threads and everything
// they exchange with this loop -- lives in app/session.{hpp,cpp}; the three
// roles all feed the same snapshot buffers, so this file is identical for
// every mode.

namespace {

// User configuration, next to the binary's working directory (run from the
// repo root, like the map path). Seeded with defaults on first run so the
// available knobs are discoverable.
constexpr char k_config_path[] = "fpsz.cfg";

// Modes, selected by argv:
//   main               -> local single-player (with session.cpp's simulated ping)
//   main --host        -> listen-server: play locally AND serve one joiner
//   main --connect IP  -> join a host at IP (default port from fpsz.cfg)
//   main --serve       -> dedicated headless server (no window, no local player)
//   main --configure   -> browser config panel first; its start action decides
// The map is loaded locally on both ends (not sent); only agent state crosses.
enum class NetMode { k_local, k_host, k_client, k_serve };

struct NetConfig {
    NetMode mode = NetMode::k_local;
    std::string host_address = "127.0.0.1";
    std::uint16_t port = 7777;
    bool configure_first = false;
};

// Render color for the uncontrolled bot capsules -- a neutral gray, so they
// read as "other agents on the field" distinct from the player's color.
constexpr SDL_FColor k_bot_color{0.6f, 0.6f, 0.68f, 1.0f};

// Debug fly-camera tuning (docs/PLAN-3d-render.md, item 1c). Hand-edited knobs
// for the free-fly debug camera in the 3D path -- not gameplay balance. World
// units are millimetres; the rolling-hills map is ~800 m across.
constexpr double k_fly_speed_mm_per_s = 120'000.0;  // 120 m/s base glide
constexpr double k_fly_boost = 4.0;                 // Left Shift multiplier
constexpr double k_fly_mouse_sensitivity = 0.0025;  // radians per pixel of look
constexpr double k_fly_pitch_limit = 1.5533;        // ~89 deg, avoids gimbal flip

NetConfig parseNetConfig(int argc, char** argv, std::uint16_t default_port) {
    NetConfig config;
    config.port = default_port;
    for (int i = 1; i < argc; ++i) {
        std::string const arg = argv[i];
        if (arg == "--host") {
            config.mode = NetMode::k_host;
        } else if (arg == "--connect") {
            config.mode = NetMode::k_client;
            if (i + 1 < argc) config.host_address = argv[++i];
        } else if (arg == "--port") {
            if (i + 1 < argc) {
                config.port = static_cast<std::uint16_t>(std::atoi(argv[++i]));
            }
        } else if (arg == "--serve") {
            config.mode = NetMode::k_serve;
        } else if (arg == "--configure") {
            config.configure_first = true;
        } else {
            std::printf("[net] ignoring unknown argument '%s'\n", arg.c_str());
        }
    }
    return config;
}

// GameConfig stores scancode NAMES (SDL-free, browser-UI-friendly); the app
// edge owns SDL, so the resolution to real scancodes happens here. An unknown
// name warns and leaves the slot unbound rather than failing the launch.
SDL_Scancode resolveScancode(std::string const& name) {
    if (name.empty()) return SDL_SCANCODE_UNKNOWN;
    SDL_Scancode const code = SDL_GetScancodeFromName(name.c_str());
    if (code == SDL_SCANCODE_UNKNOWN) {
        std::printf("[config] unknown key name '%s' -- left unbound\n", name.c_str());
    }
    return code;
}

void resolveBinding(fpsz::GameConfig::Binding const& binding, SDL_Scancode (&out)[2]) {
    out[0] = resolveScancode(binding.primary);
    out[1] = resolveScancode(binding.secondary);
}

// "Mouse ..." names bind mouse buttons (movement actions only; weapon slots
// are key-down-edge driven and stay keyboard-only). Anything else is an SDL
// scancode name.
SDL_MouseButtonFlags mouseMaskForName(std::string const& name) {
    if (name == "Mouse Left") return SDL_BUTTON_LMASK;
    if (name == "Mouse Middle") return SDL_BUTTON_MMASK;
    if (name == "Mouse Right") return SDL_BUTTON_RMASK;
    if (name == "Mouse X1") return SDL_BUTTON_X1MASK;
    if (name == "Mouse X2") return SDL_BUTTON_X2MASK;
    return 0;
}

void resolveAction(fpsz::GameConfig::Binding const& binding, fpsz::InputBindings::Action* out) {
    out->keys[0] = SDL_SCANCODE_UNKNOWN;
    out->keys[1] = SDL_SCANCODE_UNKNOWN;
    out->mouse_mask = 0;
    int key_slot = 0;
    for (std::string const* name : {&binding.primary, &binding.secondary}) {
        if (name->empty()) continue;
        SDL_MouseButtonFlags const mask = mouseMaskForName(*name);
        if (mask != 0) {
            out->mouse_mask |= mask;
        } else {
            out->keys[key_slot++] = resolveScancode(*name);
        }
    }
}

// True when this key event matches either slot of a resolved binding (a real
// key event can carry SDL_SCANCODE_UNKNOWN for exotic keys -- never match an
// unbound slot on it).
bool matchesBinding(SDL_Scancode pressed, SDL_Scancode const (&slots)[2]) {
    if (pressed == SDL_SCANCODE_UNKNOWN) return false;
    return pressed == slots[0] || pressed == slots[1];
}

// The panel is a LAUNCHER: each start action spawns an independent game/server
// process (this same binary with the right flags), so one browser window can
// run a dedicated server and then join it any number of times. Returns a
// one-line status for the browser.
std::string launchGameProcess(std::string const& self_path, fpsz::StartAction const& action) {
    std::vector<std::string> args{self_path};
    switch (action.mode) {
        case fpsz::StartAction::Mode::k_local:
            break;  // no flags = local single-player
        case fpsz::StartAction::Mode::k_host:
            args.push_back("--host");
            break;
        case fpsz::StartAction::Mode::k_serve:
            args.push_back("--serve");
            break;
        case fpsz::StartAction::Mode::k_connect: {
            std::string const& address = action.address;
            std::size_t const colon = address.rfind(':');
            args.push_back("--connect");
            args.push_back(colon == std::string::npos ? address : address.substr(0, colon));
            if (colon != std::string::npos) {
                args.push_back("--port");
                args.push_back(address.substr(colon + 1));
            }
            break;
        }
    }
    std::vector<char*> argv;
    argv.reserve(args.size() + 1);
    for (std::string& arg : args) argv.push_back(arg.data());
    argv.push_back(nullptr);

    pid_t pid = 0;
    // SIGCHLD is ignored in main() so finished children are auto-reaped (no
    // zombies) -- the launcher never waits on them.
    if (::posix_spawn(&pid, self_path.c_str(), nullptr, nullptr, argv.data(), environ) != 0) {
        return "launch failed";
    }
    std::string label = "launched";
    for (std::size_t i = 1; i < args.size(); ++i) label += " " + args[i];
    return label + " (pid " + std::to_string(pid) + ")";
}

// Nameplate for an agent with no roster entry -- an uncontrolled bot, named
// identically on every machine without any transmission.
char const* botName(fpsz::SuitType suit_type) {
    switch (suit_type) {
        case fpsz::SuitType::k_light:
            return "bot_light";
        case fpsz::SuitType::k_medium:
            return "bot_medium";
        case fpsz::SuitType::k_heavy:
            return "bot_heavy";
    }
    return "bot";
}

// Tab-held scoreboard overlay: the authoritative server stats joined with the
// roster for names (bots named locally). ImGui table, sorted by kills.
void drawScoreboard(std::vector<fpsz::PlayerScore> const& scores,
                    std::vector<fpsz::PlayerTag> const& roster,
                    std::vector<fpsz::PlayerState> const& bots, int window_width,
                    int window_height) {
    auto const name_for = [&](std::uint64_t id) -> std::string {
        for (fpsz::PlayerTag const& t : roster) {
            if (t.agent_id == id) return t.name;
        }
        for (fpsz::PlayerState const& b : bots) {
            if (b.agent_id == id) return botName(b.suit_type);
        }
        return "agent " + std::to_string(id);
    };
    std::vector<fpsz::PlayerScore> rows = scores;
    std::sort(rows.begin(), rows.end(), [](fpsz::PlayerScore const& a, fpsz::PlayerScore const& b) {
        return a.kills != b.kills ? a.kills > b.kills : a.damage_dealt > b.damage_dealt;
    });

    ImGui::SetNextWindowPos(ImVec2(window_width * 0.5f, window_height * 0.12f), ImGuiCond_Always,
                            ImVec2(0.5f, 0.0f));
    ImGui::Begin("Scoreboard", nullptr,
                 ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse |
                     ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings);
    if (ImGui::BeginTable("scores", 6, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg)) {
        for (char const* header : {"player", "K", "D", "dmg", "recv", "top m/s"}) {
            ImGui::TableSetupColumn(header);
        }
        ImGui::TableHeadersRow();
        for (fpsz::PlayerScore const& s : rows) {
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(name_for(s.agent_id).c_str());
            ImGui::TableNextColumn();
            ImGui::Text("%lld", static_cast<long long>(s.kills));
            ImGui::TableNextColumn();
            ImGui::Text("%lld", static_cast<long long>(s.deaths));
            ImGui::TableNextColumn();
            ImGui::Text("%lld", static_cast<long long>(s.damage_dealt));
            ImGui::TableNextColumn();
            ImGui::Text("%lld", static_cast<long long>(s.damage_taken));
            ImGui::TableNextColumn();
            ImGui::Text("%.1f", static_cast<double>(s.top_speed_mm_s) / 1000.0);
        }
        ImGui::EndTable();
    }
    ImGui::End();
}

}  // namespace

int main(int argc, char** argv) {
    // Config first: resolution, map, bindings, identity and the default net
    // port all flow from it. First run seeds the file with the defaults so
    // every knob is discoverable; a broken value never blocks the launch
    // (warn + default, see game_config.hpp).
    if (!std::filesystem::exists(k_config_path)) {
        std::ofstream(k_config_path) << fpsz::serializeGameConfig(fpsz::GameConfig{});
        std::printf("[config] wrote default %s -- edit it to taste\n", k_config_path);
    }
    // --configure: run the browser panel as a LAUNCHER and nothing else. It
    // edits the same fpsz.cfg text a hand edit would, and each start action
    // spawns an independent game/server child (this binary with flags), so one
    // window can run a server and join it repeatedly. Returns when the panel
    // is quit.
    if (parseNetConfig(argc, argv, 0).configure_first) {
        std::signal(SIGCHLD, SIG_IGN);  // auto-reap the launched children
        std::string self_path(4096, '\0');
        ssize_t const n = ::readlink("/proc/self/exe", self_path.data(), self_path.size() - 1);
        self_path.resize(n > 0 ? static_cast<std::size_t>(n) : 0);
        if (self_path.empty()) self_path = argv[0];
        fpsz::ConfigServer config_server(0);
        std::string const url = "http://127.0.0.1:" + std::to_string(config_server.port()) + "/";
        std::printf("[config] launcher at %s\n", url.c_str());
        (void)std::system(("xdg-open " + url + " >/dev/null 2>&1 &").c_str());
        config_server.servePanel(k_config_path, [&self_path](fpsz::StartAction const& action) {
            return launchGameProcess(self_path, action);
        });
        return 0;
    }
    std::vector<std::string> config_warnings;
    fpsz::GameConfig const config = fpsz::loadGameConfig(k_config_path, &config_warnings);
    for (std::string const& warning : config_warnings) {
        std::printf("[config] %s\n", warning.c_str());
    }
    std::printf("[config] playing as '%s'\n", config.player_name.c_str());
    int const window_width = config.window_width;
    int const window_height = config.window_height;
    std::chrono::duration<double> const min_frame_duration{1.0 / config.max_render_fps};
    // Resolve the config's scancode names into live bindings (movement is
    // sampled per frame; weapon selects are key-down edges in the event loop).
    fpsz::InputBindings bindings;
    resolveAction(config.bind_move_left, &bindings.move_left);
    resolveAction(config.bind_move_right, &bindings.move_right);
    resolveAction(config.bind_jump, &bindings.jump);
    resolveAction(config.bind_ski, &bindings.ski);
    resolveAction(config.bind_jet, &bindings.jet);
    SDL_Scancode weapon_keys[5][2];
    resolveBinding(config.bind_weapon_1, weapon_keys[0]);
    resolveBinding(config.bind_weapon_2, weapon_keys[1]);
    resolveBinding(config.bind_weapon_3, weapon_keys[2]);
    resolveBinding(config.bind_weapon_4, weapon_keys[3]);
    resolveBinding(config.bind_weapon_5, weapon_keys[4]);
    constexpr fpsz::WeaponType k_weapon_slots[5] = {
        fpsz::WeaponType::k_melee, fpsz::WeaponType::k_chaingun, fpsz::WeaponType::k_disc_launcher,
        fpsz::WeaponType::k_grenade_launcher, fpsz::WeaponType::k_mortar};
    SDL_FColor const player_color{static_cast<float>(config.player_color_r) / 255.0f,
                                  static_cast<float>(config.player_color_g) / 255.0f,
                                  static_cast<float>(config.player_color_b) / 255.0f, 1.0f};

    bool const render3d = config.render_mode == "3d";
    NetConfig const net = parseNetConfig(argc, argv, static_cast<std::uint16_t>(config.net_port));
    fpsz::GameMap map;
    try {
        map = fpsz::loadMap(config.map_path);
    } catch (std::exception const& e) {
        std::printf("Failed to load map '%s': %s\n", config.map_path.c_str(), e.what());
        std::printf("Run ./bazel-bin/src/fpsz/world/gen_rolling_hills from the repo root first.\n");
        return 1;
    }

    // Dedicated server: headless, no SDL, no window -- the pure authoritative
    // side. Runs until the process is terminated.
    if (net.mode == NetMode::k_serve) {
        fpsz::runDedicatedServer(
            &map, fpsz::ServeSettings{config.server_name, config.map_path, config.max_players},
            net.port);
        return 0;  // unreachable
    }

    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO)) {
        std::printf("SDL_Init failed: %s\n", SDL_GetError());
        return 1;
    }

    // The 3D path (render_mode = 3d) opens a plain window and drives it with
    // the SDL_GPU device; the 2D path keeps the SDL_Renderer slice view. Only
    // the window/backend setup and the present differ -- input, sim stepping,
    // sound and the HUD are shared below.
    SDL_Window* window = nullptr;
    SDL_Renderer* renderer = nullptr;
    if (render3d) {
        window = SDL_CreateWindow("fpsz poc", window_width, window_height, 0);
        if (window == nullptr) {
            std::printf("SDL_CreateWindow failed: %s\n", SDL_GetError());
            SDL_Quit();
            return 1;
        }
    } else {
        if (!SDL_CreateWindowAndRenderer("fpsz poc", window_width, window_height, 0, &window,
                                         &renderer)) {
            std::printf("SDL_CreateWindowAndRenderer failed: %s\n", SDL_GetError());
            SDL_Quit();
            return 1;
        }
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);  // needed for the fading trail
    }

    fpsz::Camera camera = fpsz::makeDefaultCamera(window_width, window_height);
    fpsz::BirdsEyeCamera const birds_eye_camera =
        fpsz::makeBirdsEyeCamera(map, window_width, window_height);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGui::StyleColorsDark();
    // The GPU context (3D path) owns its ImGui SDLGPU3 backend init/shutdown.
    // The 2D path keeps the SDL_Renderer ImGui backend, unchanged.
    std::optional<fpsz::render3d::GpuContext> gpu;
    // The terrain draw pass (item 1c): built once from the map after the GPU
    // device exists, matching the swapchain color format + the context's depth
    // format. 3D path only.
    std::optional<fpsz::render3d::TerrainRenderer> terrain_renderer;
    if (render3d) {
        try {
            gpu.emplace(window);
            terrain_renderer.emplace(gpu->device(), gpu->colorTargetFormat(),
                                     fpsz::render3d::k_depth_format, map);
        } catch (std::exception const& e) {
            std::printf("GPU init failed: %s\n", e.what());
            ImGui::DestroyContext();
            SDL_DestroyWindow(window);
            SDL_Quit();
            return 1;
        }
    } else {
        ImGui_ImplSDL3_InitForSDLRenderer(window, renderer);
        ImGui_ImplSDLRenderer3_Init(renderer);
    }

    fpsz::Slice active_slice;  // origin (0,0), direction +x: the original default
    // Recomputed on every respawn (below): the zoomed-out-fully scale
    // depends on the slice's actual in-map segment, which changes with
    // the slice's origin/angle.
    double min_pixels_per_mm = fpsz::minPixelsPerMm(map, active_slice, window_width);
    fpsz::PlayerState const initial_state =
        fpsz::makeSpawnState(map, 0.0, 0.0, fpsz::SuitType::k_light);

    fpsz::LatchedInputBuffer input_buffer;
    fpsz::SnapshotBuffer<fpsz::LocalPlayerView> state_buffer;
    fpsz::SnapshotBuffer<std::vector<fpsz::PlayerState>> bots_buffer;
    fpsz::SnapshotBuffer<fpsz::RespawnRequest> respawn_buffer;
    fpsz::SnapshotBuffer<std::vector<fpsz::ProjectileState>> projectile_buffer;
    fpsz::SnapshotBuffer<std::vector<fpsz::Explosion>> explosion_buffer;
    fpsz::SnapshotBuffer<fpsz::PhysicsTickTiming> timing_buffer;
    // Who agent ids ARE (name + color): published by the session threads,
    // rendered as nameplates/capsule tints. Agents without an entry are bots.
    fpsz::SnapshotBuffer<std::vector<fpsz::PlayerTag>> roster_buffer;
    fpsz::SnapshotBuffer<std::vector<fpsz::PlayerScore>> stats_buffer;
    // Sounds are "rendered" on their own thread (like visuals): the session
    // threads push SoundEvents, this thread plays them. Started here, stopped
    // with the physics thread below.
    fpsz::SoundQueue sound_queue;
    std::jthread sound_thread(fpsz::runSoundThread, &sound_queue);
    fpsz::PlayerIdentity const local_identity{config.player_name, config.player_color_r,
                                              config.player_color_g, config.player_color_b};
    // The physics thread depends on the net role: local single-player, listen-
    // server host, or a client joining a remote host. All three feed the same
    // render buffers, so the main loop below is identical for every mode.
    std::jthread physics_thread;
    switch (net.mode) {
        case NetMode::k_local:
            physics_thread = std::jthread(
                fpsz::runPhysicsThread, &input_buffer, &state_buffer, &bots_buffer, &respawn_buffer,
                &projectile_buffer, &explosion_buffer, &timing_buffer, &roster_buffer,
                &stats_buffer, &sound_queue, &map, initial_state, active_slice, local_identity);
            break;
        case NetMode::k_host:
            physics_thread = std::jthread(
                fpsz::runHostThread, &input_buffer, &state_buffer, &bots_buffer, &respawn_buffer,
                &projectile_buffer, &explosion_buffer, &timing_buffer, &roster_buffer,
                &stats_buffer, &sound_queue, &map, initial_state, active_slice, local_identity,
                fpsz::ServeSettings{config.server_name, config.map_path, config.max_players},
                net.port);
            break;
        case NetMode::k_client:
            physics_thread = std::jthread(
                fpsz::runClientThread, &input_buffer, &state_buffer, &bots_buffer, &respawn_buffer,
                &projectile_buffer, &explosion_buffer, &roster_buffer, &stats_buffer, &sound_queue,
                &map, net.host_address, net.port, local_identity);
            break;
        case NetMode::k_serve:
            break;  // handled above (headless path never reaches here)
    }

    int frame_count = 0;
    double fps = 0.0;
    auto fps_window_start = std::chrono::steady_clock::now();
    auto const start_time = std::chrono::steady_clock::now();

    // Deques, not vectors: entries expire strictly oldest-first, so pruning is
    // pop_front -- a vector's erase(begin()) shuffled the whole tail each tick.
    std::deque<fpsz::TrailEntry> trail;
    std::int64_t last_trail_tick_ns = -1;
    constexpr std::int64_t k_trail_lifetime_ns = 1'000'000'000;  // 1 second

    // One trail per live projectile, keyed by ProjectileState::id so
    // entries accumulate correctly across frames even as other
    // projectiles spawn/expire and shift the snapshot vector's indices.
    // A trail is only erased once it has no entries left of its own
    // (i.e. it's allowed to fade out for up to kTraillifetime even
    // after its ball has despawned), not the instant the ball is gone.
    std::map<std::uint64_t, std::deque<fpsz::TrailEntry>> projectile_trails;
    std::int64_t last_projectile_trail_tick_ns = -1;

    fpsz::AppMode app_mode = fpsz::AppMode::k_playing;
    fpsz::Vec3d pending_spawn_point{0.0, 0.0, 0.0};
    // Persists across respawns (only changed by pressing 1/2/3), not
    // reset every time the bird's-eye flow is entered.
    fpsz::SuitType pending_suit_type = fpsz::SuitType::k_light;
    // Unlike pending_suit_type, takes effect immediately -- there's no
    // "next respawn" commit point for a weapon swap, since switching
    // mid-air is fine. This is only a *request*: step() (physics thread)
    // is what actually owns PlayerState::current_weapon, validating the
    // switch against the equipped suit's slots every tick -- see
    // weapon.hpp's weaponAvailableForSuit.
    fpsz::WeaponType desired_weapon = fpsz::WeaponType::k_melee;
    std::uint64_t next_respawn_request_id = 1;
    // Death is a *level* check (no body, or armor <= 0, while playing), gated
    // by this latch rather than a falling edge. A falling-edge check
    // (was-alive-now-isn't) could *miss* the transition -- if the dead state
    // first reads in a frame where the previous state was already dead (e.g.
    // it died during the bird's-eye/stale-respawn window), no edge ever
    // fires and the ego is stuck dead-but-unkillable. Instead: fire
    // whenever playing and dead and not already awaiting an in-flight
    // respawn. `awaiting_respawn` is set the moment a respawn is published
    // (app_mode flips to k_playing synchronously, but state_buffer can
    // still return the stale pre-respawn dead snapshot for a frame or two)
    // and cleared by the first genuinely-alive snapshot, so the
    // stale window is skipped without ever masking a real death.
    bool awaiting_respawn = false;

    // Debug free-fly camera (item 1c), 3D path only. Controls (while active):
    //   F5           toggle fly mode (grabs the mouse via relative mode)
    //   mouse        look (yaw/pitch)
    //   W/A/S/D      forward / left / back / right, relative to yaw
    //   Space / E    up;  C / Q  down
    //   Left Shift   speed boost
    // Item 3a replaces this with the gameplay chase camera. NOTE: the sim still
    // samples WASD every tick, so the ego keeps moving while you fly -- accepted
    // for this debug stage.
    fpsz::render3d::Camera3D fly_camera;
    fly_camera.position = {0.0, -200'000.0, 300'000.0};  // south of + above center
    fly_camera.yaw = 1.5707963267948966;                 // +pi/2: face +y (map center)
    fly_camera.pitch = -0.6;                             // tilt down so terrain fills view
    fly_camera.far_mm = 3'000'000.0;  // 3 km: see across the 800 m map through the fog
    bool fly_active = false;
    std::int64_t last_fly_ns = -1;

    bool running = true;
    while (running) {
        auto const frame_start = std::chrono::steady_clock::now();
        std::int64_t const now_ns =
            std::chrono::duration_cast<std::chrono::nanoseconds>(frame_start - start_time).count();

        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            ImGui_ImplSDL3_ProcessEvent(&event);
            if (event.type == SDL_EVENT_QUIT) {
                running = false;
            }
            if (event.type == SDL_EVENT_KEY_DOWN && event.key.scancode == SDL_SCANCODE_ESCAPE) {
                running = false;
            }
            if (event.type == SDL_EVENT_KEY_DOWN && event.key.scancode == SDL_SCANCODE_K) {
                app_mode = fpsz::AppMode::k_birds_eye_select_spawn;
            }
            // F5 toggles the debug fly camera (3D path only); relative mouse
            // mode grabs the cursor for look while active.
            if (render3d && event.type == SDL_EVENT_KEY_DOWN &&
                event.key.scancode == SDL_SCANCODE_F5) {
                fly_active = !fly_active;
                SDL_SetWindowRelativeMouseMode(window, fly_active);
                // Drain any accumulated relative motion so entering fly mode
                // doesn't snap the view by the delta built up while inactive.
                SDL_GetRelativeMouseState(nullptr, nullptr);
            }
            if (event.type == SDL_EVENT_KEY_DOWN && app_mode != fpsz::AppMode::k_playing) {
                if (event.key.scancode == SDL_SCANCODE_1) {
                    pending_suit_type = fpsz::SuitType::k_light;
                } else if (event.key.scancode == SDL_SCANCODE_2) {
                    pending_suit_type = fpsz::SuitType::k_medium;
                } else if (event.key.scancode == SDL_SCANCODE_3) {
                    pending_suit_type = fpsz::SuitType::k_heavy;
                }
            }
            // Gated to k_playing -- the exact opposite condition from
            // the suit picker above, so the two bindings never collide
            // even though the defaults reuse 1/2/3 (the modes are mutually
            // exclusive by construction). Weapon slot keys come from
            // fpsz.cfg (bind_weapon_1..5, two keys per slot); a request
            // for a slot the equipped suit doesn't have is simply ignored
            // by step().
            if (event.type == SDL_EVENT_KEY_DOWN && app_mode == fpsz::AppMode::k_playing) {
                for (int slot = 0; slot < 5; ++slot) {
                    if (matchesBinding(event.key.scancode, weapon_keys[slot])) {
                        desired_weapon = k_weapon_slots[slot];
                    }
                }
            }
            if (event.type == SDL_EVENT_MOUSE_WHEEL) {
                float const wheel_y = event.wheel.direction == SDL_MOUSEWHEEL_FLIPPED
                                          ? -event.wheel.y
                                          : event.wheel.y;
                fpsz::applyZoom(&camera, wheel_y, min_pixels_per_mm);
            }
            if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
                if (event.button.button == SDL_BUTTON_RIGHT &&
                    app_mode != fpsz::AppMode::k_playing) {
                    app_mode = fpsz::AppMode::k_playing;  // cancel the bird's-eye selection
                } else if (event.button.button == SDL_BUTTON_LEFT) {
                    if (app_mode == fpsz::AppMode::k_birds_eye_select_spawn) {
                        pending_spawn_point = fpsz::birdsEyeScreenToWorld(
                            birds_eye_camera, event.button.x, event.button.y);
                        // Networked play shares ONE fixed slice so all agents
                        // interact on the same plane; snap the pick onto it
                        // (temporary testing simplification -- a single y=0 slice).
                        if (net.mode != NetMode::k_local) pending_spawn_point.y = 0.0;
                        app_mode = fpsz::AppMode::k_birds_eye_select_direction;
                    } else if (app_mode == fpsz::AppMode::k_birds_eye_select_direction) {
                        fpsz::Vec3d const second_point = fpsz::birdsEyeScreenToWorld(
                            birds_eye_camera, event.button.x, event.button.y);
                        fpsz::Vec3d direction = second_point - pending_spawn_point;
                        direction.z = 0.0;
                        double const dir_len = std::sqrt(fpsz::dot(direction, direction));
                        direction = dir_len > 1e-6 ? direction * (1.0 / dir_len)
                                                   : fpsz::Vec3d{1.0, 0.0, 0.0};

                        // Local play: the slice is player-chosen. Networked: keep
                        // the shared fixed slice (the host owns the world slice;
                        // the client inherits it from snapshots).
                        if (net.mode == NetMode::k_local) {
                            active_slice = fpsz::Slice{pending_spawn_point, direction};
                        }
                        min_pixels_per_mm = fpsz::minPixelsPerMm(map, active_slice, window_width);
                        camera.pixels_per_mm =
                            std::min(camera.pixels_per_mm, fpsz::k_max_pixels_per_mm);
                        camera.pixels_per_mm = std::max(camera.pixels_per_mm, min_pixels_per_mm);

                        fpsz::RespawnRequest respawn;
                        respawn.request_id = next_respawn_request_id++;
                        respawn.initial_state = fpsz::makeSpawnState(
                            map, pending_spawn_point.x, pending_spawn_point.y, pending_suit_type);
                        respawn.slice = active_slice;
                        respawn_buffer.publish(respawn);
                        // Suppress the death re-trigger until this respawn's
                        // fresh (alive) snapshot actually arrives -- see
                        // awaiting_respawn's declaration.
                        awaiting_respawn = true;

                        trail.clear();
                        last_trail_tick_ns = -1;
                        projectile_trails.clear();
                        last_projectile_trail_tick_ns = -1;
                        app_mode = fpsz::AppMode::k_playing;
                    }
                    // Firing itself (app_mode == k_playing) needs no
                    // handling here anymore -- step() (physics thread)
                    // reads PlayerInputState::fire_held every tick and
                    // owns the entire cooldown-gated fire decision, so
                    // render-thread lag can never affect how firing
                    // feels. See sampleInput below for fire_held/
                    // aim_world_position.
                }
            }
        }

        // Aiming: a pure screen/camera projection (see renderer.hpp's
        // screenToWorld) computed here, where the camera/active slice
        // live -- the *only* piece of "targeting determined on screen"
        // data handed to physics is this plain world-space point.
        // step()/spawnFiredProjectile derive the actual aim direction
        // themselves from this point minus the ego's own position, so
        // the physics thread never touches camera/screen state, and a
        // lagging render thread can't desync where a shot actually goes.
        float mouse_x = 0.0f;
        float mouse_y = 0.0f;
        SDL_GetMouseState(&mouse_x, &mouse_y);
        fpsz::Vec3d const aim_world_position =
            fpsz::screenToWorld(camera, active_slice, mouse_x, mouse_y);

        fpsz::PlayerInputState const input = fpsz::sampleInput(
            fpsz::tickFromNanos(now_ns), aim_world_position, desired_weapon, bindings);
        input_buffer.publish(input);

        fpsz::LocalPlayerView const local_view = state_buffer.read();
        fpsz::PlayerState const& snapshot = local_view.state;
        // Zero-copy reads for the vector-valued buffers: readShared hands out
        // the physics thread's immutable snapshot; only the pointer crosses
        // the lock (the physics thread publishes a fresh one each tick).
        auto const bots_shared = bots_buffer.readShared();
        auto const projectiles_shared = projectile_buffer.readShared();
        auto const explosions_shared = explosion_buffer.readShared();
        std::vector<fpsz::PlayerState> const& bots = *bots_shared;
        std::vector<fpsz::ProjectileState> const& projectiles = *projectiles_shared;
        std::vector<fpsz::Explosion> const& explosions = *explosions_shared;
        fpsz::PhysicsTickTiming const timing = timing_buffer.read();
        // Unwrapped once for the render/trail bookkeeping below, which is
        // kept in raw int64 nanoseconds (render-side timing is out of the
        // physics-units migration's scope -- see core/units.hpp).
        std::int64_t const snapshot_ns = fpsz::toNanos(snapshot.timestamp);

        // Dead or bodiless -- "triggers the respawn screen": reuses the
        // same bird's-eye picker the K key opens manually, rather than a
        // separate death screen, since the dead ego simply isn't worth
        // rendering until a fresh respawn picks a new spawn point/suit.
        // "No body" (unspawned client / any pruned dead agent, the host ego
        // included) is explicit via has_body.
        // A genuinely-alive snapshot clears the respawn latch; otherwise, if
        // we're playing and dead and not mid-respawn, the ego died -> send
        // it to the same bird's-eye picker. Level check + latch, not a
        // falling edge -- see awaiting_respawn's declaration for why.
        if (local_view.has_body && snapshot.armor > 0) {
            awaiting_respawn = false;
        } else if (app_mode == fpsz::AppMode::k_playing && !awaiting_respawn) {
            app_mode = fpsz::AppMode::k_birds_eye_select_spawn;
        }
        double const slice_coord = fpsz::sliceCoordinate(
            active_slice, static_cast<double>(fpsz::toMillimeters(snapshot.position.x)),
            static_cast<double>(fpsz::toMillimeters(snapshot.position.y)));
        fpsz::followCamera(&camera, slice_coord,
                           static_cast<double>(fpsz::toMillimeters(snapshot.position.z)), map,
                           active_slice, window_width, window_height);

        if (snapshot_ns != last_trail_tick_ns) {
            trail.push_back(fpsz::TrailEntry{snapshot_ns, fpsz::toRenderVec3i(snapshot.position)});
            last_trail_tick_ns = snapshot_ns;
        }
        while (!trail.empty() && snapshot_ns - trail.front().timestamp_ns >= k_trail_lifetime_ns) {
            trail.pop_front();
        }

        if (snapshot_ns != last_projectile_trail_tick_ns) {
            for (fpsz::ProjectileState const& projectile : projectiles) {
                projectile_trails[projectile.id].push_back(fpsz::TrailEntry{
                    snapshot_ns, fpsz::toRenderVec3i(projectile.position), projectile.kind});
            }
            last_projectile_trail_tick_ns = snapshot_ns;
        }
        for (auto it = projectile_trails.begin(); it != projectile_trails.end();) {
            std::deque<fpsz::TrailEntry>& entries = it->second;
            while (!entries.empty() &&
                   snapshot_ns - entries.front().timestamp_ns >= k_trail_lifetime_ns) {
                entries.pop_front();
            }
            if (entries.empty()) {
                it = projectile_trails.erase(it);
            } else {
                ++it;
            }
        }

        ++frame_count;
        auto const now = std::chrono::steady_clock::now();
        double const elapsed = std::chrono::duration<double>(now - fps_window_start).count();
        if (elapsed >= 1.0) {
            fps = frame_count / elapsed;
            frame_count = 0;
            fps_window_start = now;
        }

        // Debug fly-camera integration (3D path). Pure presentation: it never
        // touches the sim -- see the control comment at fly_camera's declaration.
        if (render3d && fly_active) {
            double dt = 0.0;
            if (last_fly_ns >= 0)
                dt = std::min(0.1, static_cast<double>(now_ns - last_fly_ns) / 1e9);
            last_fly_ns = now_ns;

            float rel_dx = 0.0f;
            float rel_dy = 0.0f;
            SDL_GetRelativeMouseState(&rel_dx, &rel_dy);
            fly_camera.yaw -= rel_dx * k_fly_mouse_sensitivity;    // drag right -> look right
            fly_camera.pitch -= rel_dy * k_fly_mouse_sensitivity;  // drag up -> look up
            fly_camera.pitch = std::clamp(fly_camera.pitch, -k_fly_pitch_limit, k_fly_pitch_limit);

            bool const* keys = SDL_GetKeyboardState(nullptr);
            bool const boost = keys[SDL_SCANCODE_LSHIFT];
            double const speed = k_fly_speed_mm_per_s * dt * (boost ? k_fly_boost : 1.0);
            double const cy = std::cos(fly_camera.yaw);
            double const sy = std::sin(fly_camera.yaw);
            fpsz::render3d::Vec3 const fwd{cy, sy, 0.0};     // horizontal forward
            fpsz::render3d::Vec3 const right{sy, -cy, 0.0};  // matches camera right basis
            if (keys[SDL_SCANCODE_W]) fly_camera.position = fly_camera.position + fwd * speed;
            if (keys[SDL_SCANCODE_S]) fly_camera.position = fly_camera.position - fwd * speed;
            if (keys[SDL_SCANCODE_D]) fly_camera.position = fly_camera.position + right * speed;
            if (keys[SDL_SCANCODE_A]) fly_camera.position = fly_camera.position - right * speed;
            if (keys[SDL_SCANCODE_SPACE] || keys[SDL_SCANCODE_E]) fly_camera.position.z += speed;
            if (keys[SDL_SCANCODE_C] || keys[SDL_SCANCODE_Q]) fly_camera.position.z -= speed;
        } else {
            last_fly_ns = now_ns;
        }

        if (render3d) {
            gpu->newFrame();
        } else {
            ImGui_ImplSDLRenderer3_NewFrame();
        }
        ImGui_ImplSDL3_NewFrame();
        ImGui::NewFrame();

        fpsz::HudState hud_state;
        hud_state.snapshot = snapshot;
        hud_state.app_mode = app_mode;
        hud_state.pending_suit_type = pending_suit_type;
        hud_state.fps = fps;
        hud_state.timing = timing;
        hud_state.projectile_count = static_cast<int>(projectiles.size());
        fpsz::drawPlayerDebugPanel(hud_state);
        fpsz::drawStatusBars(hud_state, window_width, window_height);
        fpsz::drawSpeedGauge(hud_state, window_width, window_height);
        fpsz::drawWeaponHud(hud_state, window_width, window_height);

        // Scoreboard while Tab is held -- authoritative server stats joined
        // with the roster for names.
        if (SDL_GetKeyboardState(nullptr)[SDL_SCANCODE_TAB]) {
            drawScoreboard(*stats_buffer.readShared(), *roster_buffer.readShared(), bots,
                           window_width, window_height);
        }

        // Debug force arrows use the 2D camera projection; the 3D path renders
        // only the HUD for now (ported in a later plan item, 3c).
        if (!render3d && app_mode == fpsz::AppMode::k_playing) {
            fpsz::drawDebugVectors(camera, active_slice, snapshot);
        }

        ImGui::Render();

        if (render3d) {
            // Terrain under the HUD, over the fog/clear color (20,20,30). MVP is
            // projection * view (model = identity: terrain verts are already in
            // world millimetres); narrow the double math to float32 at upload,
            // column-major order preserved (camera3d.hpp).
            double const aspect =
                static_cast<double>(window_width) / static_cast<double>(window_height);
            fpsz::render3d::Mat4 const view = fpsz::render3d::viewMatrix(fly_camera);
            fpsz::render3d::Mat4 const proj = fpsz::render3d::projectionMatrix(fly_camera, aspect);
            fpsz::render3d::Mat4 const mvp = proj * view;
            float mvp_f[16];
            for (int i = 0; i < 16; ++i) mvp_f[i] = static_cast<float>(mvp.data[i]);
            float const cam_x = static_cast<float>(fly_camera.position.x);
            float const cam_y = static_cast<float>(fly_camera.position.y);
            float const cam_z = static_cast<float>(fly_camera.position.z);
            gpu->renderFrame(SDL_FColor{20.0f / 255.0f, 20.0f / 255.0f, 30.0f / 255.0f, 1.0f},
                             [&](SDL_GPUCommandBuffer* cmd, SDL_GPURenderPass* pass) {
                                 terrain_renderer->render(cmd, pass, mvp_f, cam_x, cam_y, cam_z);
                             });
        } else {
            SDL_SetRenderDrawColor(renderer, 20, 20, 30, 255);
            SDL_RenderClear(renderer);

            if (app_mode == fpsz::AppMode::k_playing) {
                fpsz::drawGround(renderer, camera, map, active_slice, window_width, window_height);
                fpsz::drawTrail(renderer, camera, active_slice, trail, snapshot_ns,
                                snapshot.suit_type);
                // Other agents on the slice, drawn before (under) the ego so the
                // player's own capsule stays on top where they overlap. Agents
                // with a roster entry are real players (their announced name +
                // color); the rest are bots (derived name, neutral gray).
                auto const roster_shared = roster_buffer.readShared();
                for (fpsz::PlayerState const& other : bots) {
                    fpsz::PlayerTag const* tag = nullptr;
                    for (fpsz::PlayerTag const& candidate : *roster_shared) {
                        if (candidate.agent_id == other.agent_id) {
                            tag = &candidate;
                            break;
                        }
                    }
                    SDL_FColor const color =
                        tag != nullptr ? SDL_FColor{static_cast<float>(tag->color_r) / 255.0f,
                                                    static_cast<float>(tag->color_g) / 255.0f,
                                                    static_cast<float>(tag->color_b) / 255.0f, 1.0f}
                                       : k_bot_color;
                    char const* name =
                        tag != nullptr ? tag->name.c_str() : botName(other.suit_type);
                    fpsz::drawPlayer(renderer, camera, active_slice, other, color, name);
                }
                fpsz::drawPlayer(renderer, camera, active_slice, snapshot, player_color,
                                 config.player_name.c_str());
                for (auto const& [id, entries] : projectile_trails) {
                    fpsz::drawProjectileTrail(renderer, camera, active_slice, entries, snapshot_ns);
                }
                fpsz::drawProjectiles(renderer, camera, active_slice, projectiles);
                fpsz::drawExplosions(renderer, camera, active_slice, explosions, snapshot_ns);
            } else {
                fpsz::Vec3d const* spawn_marker =
                    app_mode == fpsz::AppMode::k_birds_eye_select_direction ? &pending_spawn_point
                                                                            : nullptr;
                fpsz::drawBirdsEyeView(renderer, birds_eye_camera, map, spawn_marker, mouse_x,
                                       mouse_y);
            }

            ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), renderer);
            SDL_RenderPresent(renderer);
        }

        auto const frame_elapsed = std::chrono::steady_clock::now() - frame_start;
        if (frame_elapsed < min_frame_duration) {
            std::this_thread::sleep_for(min_frame_duration - frame_elapsed);
        }
    }

    physics_thread.request_stop();
    physics_thread.join();
    sound_thread.request_stop();
    sound_thread.join();

    // The GPU context (3D path) shuts down its own ImGui backends and releases
    // the device in its destructor; the 2D path shuts down the SDL_Renderer
    // backend explicitly. Either way the ImGui context is destroyed last.
    if (render3d) {
        gpu.reset();
    } else {
        ImGui_ImplSDLRenderer3_Shutdown();
        ImGui_ImplSDL3_Shutdown();
    }
    ImGui::DestroyContext();

    if (renderer != nullptr) SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}
