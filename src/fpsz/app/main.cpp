#include <SDL3/SDL.h>
#include <imgui.h>
#include <imgui_impl_sdl3.h>
#include <imgui_impl_sdlrenderer3.h>
#include <unistd.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <exception>
#include <map>
#include <numbers>
#include <optional>
#include <string>
#include <thread>
#include <vector>

#include "src/fpsz/app/binding_resolve.hpp"
#include "src/fpsz/app/config_menu.hpp"
#include "src/fpsz/app/entity_effects.hpp"
#include "src/fpsz/app/entity_visual_tuning.hpp"
#include "src/fpsz/app/hud_overlay_tuning.hpp"
#include "src/fpsz/app/hud_overlays.hpp"
#include "src/fpsz/app/net_launch.hpp"
#include "src/fpsz/app/projectile_tracer.hpp"
#include "src/fpsz/app/session.hpp"
#include "src/fpsz/app/spawn_marker.hpp"
#include "src/fpsz/app/suit_render.hpp"
#include "src/fpsz/app/view_cameras.hpp"
#include "src/fpsz/app/view_tuning.hpp"
#include "src/fpsz/audio/sound.hpp"
#include "src/fpsz/audio/sound_player.hpp"
#include "src/fpsz/config/game_config.hpp"
#include "src/fpsz/input/input_sampler.hpp"
#include "src/fpsz/physics/movement_constraint.hpp"
#include "src/fpsz/physics/state.hpp"
#include "src/fpsz/physics/suit.hpp"
#include "src/fpsz/physics/surface_contact.hpp"
#include "src/fpsz/render/hud.hpp"
#include "src/fpsz/render/renderer.hpp"
#include "src/fpsz/render/visuals.hpp"
#include "src/fpsz/render3d/camera3d.hpp"
#include "src/fpsz/render3d/entity_renderer.hpp"
#include "src/fpsz/render3d/gpu_context.hpp"
#include "src/fpsz/render3d/heightfield_pick.hpp"
#include "src/fpsz/render3d/star_renderer.hpp"
#include "src/fpsz/render3d/structure_renderer.hpp"
#include "src/fpsz/render3d/terrain_renderer.hpp"
#include "src/fpsz/serve/config_server.hpp"
#include "src/fpsz/sync/snapshot_buffer.hpp"
#include "src/fpsz/world/map_data.hpp"

// The app shell: SDL/ImGui window, input sampling, and the render loop.
// app/session.{hpp,cpp} holds the per-net-role simulation threads; all three
// feed the same snapshot buffers, so this file is identical for every mode.

using namespace fpsz::app;

int main(int argc, char** argv) {
    // A bootstrap parse just for the flags needed before the config loads
    // (config dir/set, --configure): the real net-role parse (below) needs
    // config.net_port as its default, so parseNetConfig runs again once the
    // config is loaded.
    NetConfig const early_net = parseNetConfig(argc, argv, 0);
    // Config dir resolution: --config-dir > FPSZ_CONFIG_DIR > "configs".
    std::string config_dir = early_net.config_dir;
    if (config_dir.empty()) {
        char const* env_dir = std::getenv("FPSZ_CONFIG_DIR");
        config_dir = (env_dir != nullptr && env_dir[0] != '\0') ? env_dir : "configs";
    }
    // Config dir first: resolution, map, bindings, identity and the default
    // net port all flow from it. First run seeds the six domain defaults (or
    // migrates a legacy fpsz.cfg) so every knob is discoverable; a broken
    // value never blocks the launch (warn + default, see game_config.hpp).
    std::string const config_dir_note = fpsz::ensureConfigDir(config_dir, "fpsz.cfg");
    if (!config_dir_note.empty()) std::printf("[config] %s\n", config_dir_note.c_str());

    // --configure: run the browser panel as a LAUNCHER and nothing else. It
    // edits the same per-domain config text a hand edit would, and each start
    // action spawns an independent game/server child (this binary with
    // flags), so one window can run a server and join it repeatedly. Returns
    // when the panel is quit.
    if (early_net.configure_first) {
        std::signal(SIGCHLD, SIG_IGN);  // auto-reap the launched children
        std::string self_path(4096, '\0');
        ssize_t const n = ::readlink("/proc/self/exe", self_path.data(), self_path.size() - 1);
        self_path.resize(n > 0 ? static_cast<std::size_t>(n) : 0);
        if (self_path.empty()) self_path = argv[0];
        fpsz::ConfigServer config_server(0);
        std::string const url = "http://127.0.0.1:" + std::to_string(config_server.port()) + "/";
        std::printf("[config] launcher at %s\n", url.c_str());
        (void)std::system(("xdg-open " + url + " >/dev/null 2>&1 &").c_str());
        config_server.servePanel(config_dir, [&self_path](fpsz::StartAction const& action) {
            return launchGameProcess(self_path, action);
        });
        return 0;
    }
    std::vector<std::string> config_warnings;
    // Mutable: the in-game settings menu (config_menu.hpp) edits this
    // directly via the descriptor table's member pointers. Most fields are
    // launch constants regardless (read into local variables below and never
    // re-read); only key bindings re-apply live -- see apply_bindings.
    fpsz::GameConfig config =
        fpsz::loadGameConfigFromDomains(config_dir, early_net.config_set, &config_warnings);
    for (std::string const& warning : config_warnings) {
        std::printf("[config] %s\n", warning.c_str());
    }
    std::printf("[config] playing as '%s'\n", config.player_name.c_str());
    int const window_width = config.window_width;
    int const window_height = config.window_height;
    std::chrono::duration<double> const min_frame_duration{1.0 / config.max_render_fps};
    // Resolve the config's scancode names into live bindings (movement is
    // sampled per frame; weapon selects/toggles are key-down edges in the
    // event loop). Re-run whenever the config menu edits a keybind (either a
    // capture-widget rebind or a `keys` domain load), so a rebind takes
    // effect without a restart.
    fpsz::InputBindings bindings;
    SDL_Scancode toggle_view_keys[2];
    SDL_Scancode toggle_slice_view_keys[2];
    SDL_Scancode weapon_keys[5][2];
    SDL_Scancode open_menu_keys[2];
    SDL_Scancode respawn_keys[2];
    SDL_Scancode map_keys[2];
    auto const apply_bindings = [&] {
        resolveAction(config.bind_move_left, &bindings.move_left);
        resolveAction(config.bind_move_right, &bindings.move_right);
        resolveAction(config.bind_move_forward, &bindings.move_forward);
        resolveAction(config.bind_move_back, &bindings.move_back);
        resolveAction(config.bind_jump, &bindings.jump);
        resolveAction(config.bind_ski, &bindings.ski);
        resolveAction(config.bind_jet, &bindings.jet);
        // View toggle: key-down-edge driven like the weapon slots, so
        // keyboard-only via resolveBinding.
        resolveBinding(config.bind_toggle_view, toggle_view_keys);
        resolveBinding(config.bind_toggle_slice_view, toggle_slice_view_keys);
        resolveBinding(config.bind_weapon_1, weapon_keys[0]);
        resolveBinding(config.bind_weapon_2, weapon_keys[1]);
        resolveBinding(config.bind_weapon_3, weapon_keys[2]);
        resolveBinding(config.bind_weapon_4, weapon_keys[3]);
        resolveBinding(config.bind_weapon_5, weapon_keys[4]);
        resolveBinding(config.bind_open_menu, open_menu_keys);
        resolveBinding(config.bind_respawn, respawn_keys);
        resolveBinding(config.bind_map, map_keys);
    };
    apply_bindings();
    constexpr fpsz::WeaponType k_weapon_slots[5] = {
        fpsz::WeaponType::k_melee, fpsz::WeaponType::k_chaingun, fpsz::WeaponType::k_disc_launcher,
        fpsz::WeaponType::k_grenade_launcher, fpsz::WeaponType::k_mortar};
    // Mutable: refreshed on a config-menu identity edit (see the
    // local_identity diff, right after drawConfigMenu below) so the ego's own
    // capsule/trail tint updates live, with no restart.
    SDL_FColor player_color{static_cast<float>(config.player_color_r) / 255.0f,
                            static_cast<float>(config.player_color_g) / 255.0f,
                            static_cast<float>(config.player_color_b) / 255.0f, 1.0f};
    // Skiing-glow / jet-trail tint (see render/visuals.hpp), from the same
    // config the roster carries to remote machines.
    SDL_FColor player_effect_color{static_cast<float>(config.effect_color_r) / 255.0f,
                                   static_cast<float>(config.effect_color_g) / 255.0f,
                                   static_cast<float>(config.effect_color_b) / 255.0f, 1.0f};

    // Runtime state, not a launch constant: the X/Z view keys hot-swap the
    // render backend (SDL_Renderer <-> SDL_GPU) on the live window. render_mode
    // in fpsz.cfg is only the launch default; a swap never writes it back.
    bool render3d = config.render_mode == "3d";
    NetConfig const net = parseNetConfig(argc, argv, static_cast<std::uint16_t>(config.net_port));
    fpsz::GameMap map;
    try {
        map = fpsz::loadMap(config.map_path);
    } catch (std::exception const& e) {
        std::printf("Failed to load map '%s': %s\n", config.map_path.c_str(), e.what());
        std::printf("Run ./bazel-bin/src/fpsz/world/gen_rolling_hills from the repo root first.\n");
        return 1;
    }

    // The served session's clamp: "y0" reproduces the old shared y=0 slice,
    // anything else (default "none") runs the session unclamped so each client's
    // view drives its heading. Announced to joiners; owned by the serving side.
    fpsz::MovementConstraint server_constraint =
        config.server_clamp == "y0" ? fpsz::clampedTo(fpsz::Slice{}) : fpsz::freeHeading();
    // A listen-host rendering the 2D slice view cannot follow an unclamped
    // session (slope forces drift every agent off the visual plane, reading
    // as "falling through the map"), so 2D hosting always clamps to the
    // classic y=0 slice. 3D hosting keeps the configured value.
    if (net.mode == NetMode::k_host && config.render_mode == "2d" && !server_constraint.clamped()) {
        std::printf("[session] 2D render can't host unclamped -- clamping to the y=0 slice\n");
        server_constraint = fpsz::clampedTo(fpsz::Slice{});
    }

    // Dedicated server: headless, no SDL, no window -- the pure authoritative
    // side. Runs until the process is terminated.
    if (net.mode == NetMode::k_serve) {
        fpsz::runDedicatedServer(
            &map, fpsz::ServeSettings{config.server_name, config.map_path, config.max_players},
            net.port, server_constraint);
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
    // Config menu's numeric fields (config_menu.cpp's DragInt/DragFloat):
    // click-release without dragging turns the widget into a text box, so a
    // value can be typed exactly instead of only dragged.
    ImGui::GetIO().ConfigDragClickToInputText = true;
    // The GPU context (3D path) owns its ImGui SDLGPU3 backend init/shutdown.
    // The 2D path keeps the SDL_Renderer ImGui backend, unchanged.
    std::optional<fpsz::render3d::GpuContext> gpu;
    // The terrain draw pass: built once from the map after the GPU device
    // exists, matching the swapchain color format + the context's depth
    // format. 3D path only.
    std::optional<fpsz::render3d::TerrainRenderer> terrain_renderer;
    // The structure draw pass: boxes/wedges/pipes from the map's structure
    // list, drawn after terrain. Inert scenery this phase. 3D path only.
    std::optional<fpsz::render3d::StructureRenderer> structure_renderer;
    // The entity draw pass: capsules/spheres for players, projectiles,
    // explosions and trails. Its canonical per-suit capsule meshes are sized
    // from the suit table here at the boundary (order must match
    // suitMeshIndex above). 3D path only.
    std::optional<fpsz::render3d::EntityRenderer> entity_renderer;
    // Fixed background star field, drawn first each frame (before terrain)
    // as a relative-speed cue. 3D path only.
    std::optional<fpsz::render3d::StarRenderer> star_renderer;
    // Brings up the whole 3D backend on the shared window: the GPU context
    // (which claims the window and inits the ImGui SDLGPU3 backend) plus the
    // three scene renderers. Shared by the launch path and the runtime swap;
    // any emplace can throw, and the caller owns the cleanup/fallback. The
    // capsule mesh order must match suitMeshIndex (light, medium, heavy).
    auto const init_3d_renderers = [&] {
        gpu.emplace(window);
        terrain_renderer.emplace(gpu->device(), gpu->colorTargetFormat(),
                                 fpsz::render3d::k_depth_format, map);
        structure_renderer.emplace(gpu->device(), gpu->colorTargetFormat(),
                                   fpsz::render3d::k_depth_format, map);
        entity_renderer.emplace(gpu->device(), gpu->colorTargetFormat(),
                                fpsz::render3d::k_depth_format,
                                std::array<fpsz::render3d::EntityRenderer::CapsuleDims,
                                           fpsz::render3d::EntityRenderer::k_suit_mesh_count>{
                                    capsuleDimsForSuit(fpsz::SuitType::k_light),
                                    capsuleDimsForSuit(fpsz::SuitType::k_medium),
                                    capsuleDimsForSuit(fpsz::SuitType::k_heavy)});
        star_renderer.emplace(gpu->device(), gpu->colorTargetFormat(),
                              fpsz::render3d::k_depth_format);
    };
    // Tears down every 3D renderer + the GPU context (its destructor waits for
    // GPU idle, shuts down the ImGui SDLGPU3 + platform backends, and releases
    // the window). Safe on partially-constructed state (reset on an empty
    // optional is a no-op), so it doubles as the swap-failure cleanup.
    auto const teardown_3d_renderers = [&] {
        star_renderer.reset();
        entity_renderer.reset();
        structure_renderer.reset();
        terrain_renderer.reset();
        gpu.reset();
    };
    // Brings up the 2D backend on the already-created window: a fresh
    // SDL_Renderer (blend mode on for the fading trail) plus the ImGui
    // SDLRenderer3 backend. Mirrors the launch 2D path; used by the runtime
    // swap (the launch path itself uses SDL_CreateWindowAndRenderer above).
    auto const init_2d_backend = [&] {
        renderer = SDL_CreateRenderer(window, nullptr);
        if (renderer == nullptr) {
            throw std::runtime_error(std::string("SDL_CreateRenderer failed: ") + SDL_GetError());
        }
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
        ImGui_ImplSDL3_InitForSDLRenderer(window, renderer);
        ImGui_ImplSDLRenderer3_Init(renderer);
    };
    if (render3d) {
        try {
            init_3d_renderers();
        } catch (std::exception const& e) {
            std::printf("GPU init failed: %s\n", e.what());
            teardown_3d_renderers();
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
    // Live identity update channel: the config menu publishes here on a
    // player_name/player_color/effect_color edit so the running session picks
    // it up with no restart (see IdentityRequest in session.hpp).
    fpsz::SnapshotBuffer<fpsz::IdentityRequest> identity_buffer;
    // Movement-mode switch channel: the view toggle's sim-side half. Local play
    // and the listen-host both read it at their loop top and own their clamp; a
    // pure client has no such channel -- its clamp is fixed by the server's
    // announced session_constraint (SessionInfo).
    fpsz::SnapshotBuffer<fpsz::ConstraintRequest> constraint_buffer;
    fpsz::SnapshotBuffer<std::vector<fpsz::ProjectileState>> projectile_buffer;
    fpsz::SnapshotBuffer<std::vector<fpsz::Explosion>> explosion_buffer;
    fpsz::SnapshotBuffer<fpsz::PhysicsTickTiming> timing_buffer;
    // Who agent ids ARE (name + color): published by the session threads,
    // rendered as nameplates/capsule tints. Agents without an entry are bots.
    fpsz::SnapshotBuffer<std::vector<fpsz::PlayerTag>> roster_buffer;
    fpsz::SnapshotBuffer<std::vector<fpsz::PlayerScore>> stats_buffer;
    // Spawn markers (join-metadata, never sim state): the main thread announces
    // the local player's confirmed spawn here; the session thread broadcasts it
    // and republishes every OTHER player's spawn back for the map-select
    // overlay. Local play leaves the inbound buffer empty (no remote peers).
    fpsz::SnapshotBuffer<fpsz::SpawnMarkerRequest> spawn_marker_buffer;
    fpsz::SnapshotBuffer<std::vector<fpsz::SpawnMarkerTag>> spawn_markers_buffer;
    // The server-announced session clamp (networked client only): the client
    // thread publishes it here, the render loop reads it to gate the view
    // toggles. Defaults to clamped until the first announcement arrives.
    fpsz::SnapshotBuffer<fpsz::SessionInfo> session_info_buffer;
    // Measured/simulated round-trip for the HUD's ping readout (session.cpp);
    // stays default (unavailable) for the listen-server host, which renders
    // its own server with zero latency -- the HUD shows "local" for it.
    fpsz::SnapshotBuffer<fpsz::NetworkPing> ping_buffer;
    // Hit-marker seam: the local player's last confirmed hit (session.hpp's
    // HitConfirmation). Authoritative paths publish it from their damage events;
    // a networked client gets it from the host's k_hit_confirm one-shot.
    fpsz::SnapshotBuffer<fpsz::HitConfirmation> hit_buffer;
    // Sounds are "rendered" on their own thread (like visuals): the session
    // threads push SoundEvents, this thread plays them. Started here, stopped
    // with the physics thread below.
    fpsz::SoundQueue sound_queue;
    // 3D placement inputs to the sound thread: the ego's pose (published each
    // frame below, so panning/attenuation track the listener) and the current
    // continuous-loop set (jet/attach, published by the session threads).
    fpsz::SnapshotBuffer<fpsz::ListenerPose> listener_buffer;
    fpsz::LoopQueue loop_queue;
    std::jthread sound_thread(fpsz::runSoundThread, &sound_queue, &listener_buffer, &loop_queue,
                              static_cast<float>(config.master_volume));
    // Mutable: tracks the last identity PUBLISHED to the session thread (see
    // identity_buffer below), so the render loop can detect a config-menu edit
    // by diffing it against the live `config` fields every frame.
    fpsz::PlayerIdentity local_identity{
        config.player_name,    config.player_color_r, config.player_color_g, config.player_color_b,
        config.effect_color_r, config.effect_color_g, config.effect_color_b};
    // The physics thread depends on the net role: local single-player, listen-
    // server host, or a client joining a remote host. All three feed the same
    // render buffers, so the main loop below is identical for every mode.
    std::jthread physics_thread;
    switch (net.mode) {
        case NetMode::k_local:
            physics_thread = std::jthread(
                fpsz::runPhysicsThread, &input_buffer, &state_buffer, &bots_buffer, &respawn_buffer,
                &identity_buffer, &constraint_buffer, &projectile_buffer, &explosion_buffer,
                &timing_buffer, &roster_buffer, &stats_buffer, &ping_buffer, &hit_buffer,
                &sound_queue, &loop_queue, &map, initial_state, active_slice, local_identity);
            break;
        case NetMode::k_host:
            physics_thread = std::jthread(
                fpsz::runHostThread, &input_buffer, &state_buffer, &bots_buffer, &respawn_buffer,
                &identity_buffer, &constraint_buffer, &projectile_buffer, &explosion_buffer,
                &timing_buffer, &roster_buffer, &stats_buffer, &spawn_marker_buffer,
                &spawn_markers_buffer, &hit_buffer, &sound_queue, &loop_queue, &map, initial_state,
                active_slice, local_identity,
                fpsz::ServeSettings{config.server_name, config.map_path, config.max_players},
                net.port, server_constraint);
            break;
        case NetMode::k_client:
            // The host confirms the client's own hits via k_hit_confirm (a client
            // has no per-hit damage events of its own), published to hit_buffer.
            physics_thread = std::jthread(
                fpsz::runClientThread, &input_buffer, &state_buffer, &bots_buffer, &respawn_buffer,
                &identity_buffer, &projectile_buffer, &explosion_buffer, &roster_buffer,
                &stats_buffer, &spawn_marker_buffer, &spawn_markers_buffer, &session_info_buffer,
                &ping_buffer, &hit_buffer, &sound_queue, &loop_queue, &map, net.host_address,
                net.port, local_identity);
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
    // Retained/pruned by fpsz::k_trail_history_retention_ns (render/visuals.hpp,
    // shared with renderer.cpp); per-kind draw windows clip within it.

    // One trail per live projectile, keyed by ProjectileState::id so
    // entries accumulate correctly across frames even as other
    // projectiles spawn/expire and shift the snapshot vector's indices.
    // A trail is only erased once it has no entries left of its own
    // (i.e. it's allowed to fade out for up to k_trail_history_retention_ns
    // even after its ball has despawned), not the instant the ball is gone.
    std::map<std::uint64_t, std::deque<fpsz::TrailEntry>> projectile_trails;
    std::int64_t last_projectile_trail_tick_ns = -1;
    // Wall-clock (steady, via now_ns) at which the currently-displayed snapshot
    // arrived, plus the tick it names: together they drive the sub-tick
    // interpolation fraction that glides the projectile head between ticks.
    std::int64_t snapshot_arrival_ns = -1;
    std::int64_t last_snapshot_ns = -1;

    fpsz::AppMode app_mode = fpsz::AppMode::k_playing;
    // The in-game settings menu (bind_open_menu, default Escape): modal --
    // gameplay input and mouselook capture are suppressed while open (see
    // apply_mouse_mode and the input-sampling block below).
    fpsz::app::ConfigMenuState config_menu;
    fpsz::Vec3d pending_spawn_point{0.0, 0.0, 0.0};
    // The last CONFIRMED spawn point + facing (client intent, not sim state --
    // the sim only ever sees the RespawnRequest a confirm publishes). Persists
    // across deaths/respawns for the whole session: the map screen shows it as
    // a marker and a confirm with no click reuses it, so a click is only
    // needed to pick a genuinely NEW spot. Unset until the first respawn ever
    // confirms one.
    std::optional<fpsz::Slice> remembered_spawn;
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
    std::uint64_t next_identity_request_id = 1;
    std::uint64_t next_spawn_marker_request_id = 1;
    // Respawn countdown (config.respawn_delay_s): a confirm remembers the spawn,
    // announces its marker, and arms this fire time (loop-relative ns, via
    // respawnFireNs); do_respawn commits when now_ns reaches it. This previewed
    // instant is the client/server resync point -- the RespawnRequest (and the
    // client's first post-spawn command) land exactly there. -1 => no countdown.
    std::int64_t respawn_fire_at_ns = -1;
    fpsz::Vec3d pending_respawn_point{0.0, 0.0, 0.0};
    fpsz::Vec3d pending_respawn_direction{1.0, 0.0, 0.0};
    // During the countdown (3D path) the view is a third-person camera anchored
    // at the chosen spawn, and a secondary-colored translucent sphere marks the
    // spot. Both are built by confirm_respawn and cleared when do_respawn fires.
    fpsz::render3d::Camera3D spawn_preview_camera;
    fpsz::render3d::Vec3 spawn_preview_sphere_pos{};
    // The map-select screen was opened via bind_map (default M) while alive:
    // confirming there re-picks the NEXT spawn/loadout non-destructively (no
    // RespawnRequest, no countdown), leaving the current ego untouched. False
    // for the death/bind_respawn path, which respawns.
    bool map_edit_mode = false;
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

    // Debug free-fly camera, 3D path only. Controls (while active):
    //   F5           toggle fly mode (grabs the mouse via relative mode)
    //   F3           toggle the 3D debug overlay (force widget + ground normal)
    //   mouse        look (yaw/pitch)
    //   W/A/S/D      forward / left / back / right, relative to yaw
    //   Space / E    up;  C / Q  down
    //   Left Shift   speed boost
    // NOTE: the sim still samples WASD every tick, so the ego keeps moving
    // while you fly -- accepted for this debug stage.
    fpsz::render3d::Camera3D fly_camera;
    fly_camera.position = {0.0, -200'000.0, 300'000.0};  // south of + above center
    fly_camera.yaw = 1.5707963267948966;                 // +pi/2: face +y (map center)
    fly_camera.pitch = -0.6;                             // tilt down so terrain fills view
    fly_camera.far_mm = 3'000'000.0;  // 3 km: see across the 800 m map through the fog
    bool fly_active = false;
    std::int64_t last_fly_ns = -1;
    // F3-toggled 3D debug overlay: the corner force widget + at-ego
    // ground-normal line. Default ON.
    bool debug3d_visible = true;

    // Gameplay chase camera, 3D path only. Follows the ego along the slice
    // each frame; the mouse wheel dollies its perpendicular distance in/out
    // (replacing the 2D applyZoom in play mode). It is the active view while
    // playing; F5's fly camera overrides it while active (a debug mode). The
    // cursor stays a normal visible aim pointer in chase mode -- relative mouse
    // mode is fly-cam-only.
    fpsz::render3d::Camera3D chase_camera;
    double chase_distance_mm = k_chase_distance_default_mm;
    updateChaseCamera(&chase_camera, toRenderVec3(initial_state.position), active_slice,
                      chase_distance_mm);
    // Last valid 3D aim point, held when a picking ray misses the slice plane
    // (parallel/behind) so aiming never jumps -- seeded from the ego so the
    // first frames aim sanely.
    fpsz::Vec3d last_aim_world_position{
        static_cast<double>(fpsz::toMillimeters(initial_state.position.x)),
        static_cast<double>(fpsz::toMillimeters(initial_state.position.y)),
        static_cast<double>(fpsz::toMillimeters(initial_state.position.z))};

    // Static map-select camera, 3D path only: the top-down respawn view,
    // replacing the 2D birds-eye camera. Never moves, so it is built once.
    fpsz::render3d::Camera3D const map_camera = makeMapSelectCamera(map);
    // Screen pixel -> world point on the terrain via the map camera, the 3D
    // counterpart of birdsEyeScreenToWorld. Returns nullopt when the ray misses
    // the terrain (e.g. a click on empty sky past the map edge), in which case
    // the caller ignores the click -- matching the 2D flow, which never
    // advances on a point it can't resolve.
    auto const pick_map_world = [&](float px, float py) {
        return fpsz::app::pickMapWorld(map_camera, map, px, py, window_width, window_height);
    };
    // Clamp a picked world point to the map's half-extents (grids centre on
    // world (0,0)), so what the marker shows is exactly where the spawn lands --
    // no silent server-side remap of an off-map pick.
    auto const clamp_to_map = [&](fpsz::Vec3d p) {
        double const half_w = map.width_m * 1000.0 / 2.0;
        double const half_d = map.depth_m * 1000.0 / 2.0;
        p.x = std::clamp(p.x, -half_w, half_w);
        p.y = std::clamp(p.y, -half_d, half_d);
        return p;
    };
    // Unified spawn pick (3D map camera or 2D birds-eye), clamped to the map.
    // Always resolves: a click past the map edge clamps to the nearest edge
    // rather than being rejected -- for the 3D path a missed terrain raymarch
    // falls back to the top-down ortho ray's world x/y (height is irrelevant;
    // makeSpawnState resolves the ground itself).
    auto const pick_world = [&](float px, float py) -> std::optional<fpsz::Vec3d> {
        fpsz::Vec3d point;
        if (render3d) {
            if (std::optional<fpsz::Vec3d> const hit = pick_map_world(px, py)) {
                point = *hit;
            } else {
                fpsz::render3d::Ray const ray =
                    fpsz::render3d::screenRay(map_camera, px, py, static_cast<double>(window_width),
                                              static_cast<double>(window_height));
                point = fpsz::Vec3d{ray.origin.x, ray.origin.y, 0.0};
            }
        } else {
            point = fpsz::birdsEyeScreenToWorld(birds_eye_camera, px, py);
        }
        return clamp_to_map(point);
    };

    // --- Mouselook view state (third/first person) --------------------------
    // Mouselook views need 3D + a free-heading session: local play is always
    // free-heading and publishes its own constraint (constraint_buffer); a
    // host/client gets mouselook only when the served session is unclamped
    // (server_clamp = none). The 2D backend has no mouselook camera. Either
    // gate failing prints why the toggle was ignored. While active, the sim
    // runs UNCLAMPED and relative mouse mode steers the heading; leaving for
    // `side` re-clamps to the vertical plane through the ego's current
    // position along its current heading (the natural continuation of the
    // free flight), which becomes the new active_slice for every existing
    // consumer (2D camera math, aim plane, respawn flow).
    bool const local_play = net.mode == NetMode::k_local;
    // Presentation view state. `side` is the slice chase view (or the 2D
    // backend); `third` and `first` are the mouselook views (free heading,
    // relative mouse). Z flips third <-> first and enters the last-used of the
    // two from side; X flips side <-> that last-used mouselook view. Both
    // mouselook views share the heading/pitch below, so switching never snaps.
    enum class ViewMode { k_side, k_third, k_first };
    ViewMode view_mode = ViewMode::k_side;
    ViewMode last_mouselook = ViewMode::k_third;  // which of third/first side re-enters
    double look_heading_yaw = 0.0;                // radians; seeded from the slice on entry
    double look_view_pitch = 0.0;                 // radians, clamped to +/-k_third_pitch_limit
    double third_distance_mm =
        k_third_distance_default_mm;  // third-person wheel dolly (none in first)
    std::uint64_t next_constraint_request_id = 1;
    fpsz::render3d::Camera3D third_camera;
    updateThirdPersonCamera(&third_camera, toRenderVec3(initial_state.position), look_heading_yaw,
                            look_view_pitch, third_distance_mm);
    fpsz::render3d::Camera3D first_camera;
    updateFirstPersonCamera(&first_camera, toRenderVec3(initial_state.position),
                            firstPersonEyeHeightMm(initial_state.suit_type), look_heading_yaw,
                            look_view_pitch);
    // The ego's last known live position (render mm): what the re-clamp plane
    // anchors to. The toggle handler runs before this frame's snapshot read,
    // so it sees last frame's position -- one frame of drift is
    // presentation-level noise on a plane that passes through the ego anyway.
    fpsz::Vec3d last_ego_pos_mm{static_cast<double>(fpsz::toMillimeters(initial_state.position.x)),
                                static_cast<double>(fpsz::toMillimeters(initial_state.position.y)),
                                static_cast<double>(fpsz::toMillimeters(initial_state.position.z))};

    // Whether the current session lets the client's view drive a free heading.
    // LOCAL play always may (the toggle publishes the constraint itself). A
    // listen-HOST knows its own served mode from config. A joining CLIENT learns
    // it from the server's announcement (session_info_buffer, tracked below).
    bool const host_session_unclamped = !server_constraint.clamped();
    bool client_session_unclamped = false;  // updated each frame from the buffer
    auto const session_free_heading = [&] {
        if (local_play) return true;
        if (net.mode == NetMode::k_host) return host_session_unclamped;
        return client_session_unclamped;
    };

    auto const publish_constraint = [&](fpsz::MovementConstraint const& constraint) {
        // Local play and the listen-host own the clamp: the host re-clamps the
        // whole served session (announced to its joiner). A pure client never
        // publishes -- the server owns the session clamp there.
        if (!local_play && net.mode != NetMode::k_host) return;
        constraint_buffer.publish(
            fpsz::ConstraintRequest{next_constraint_request_id++, constraint});
    };
    // One owner for SDL relative mouse mode: mouselook (third person, while
    // actually playing -- map-select/respawn release the cursor back into a
    // pointer) or the debug fly camera. Called at every transition that
    // changes an input; the drain keeps deltas accumulated while unowned from
    // snapping the view on entry.
    auto const apply_mouse_mode = [&] {
        // The config menu is one more owner of "release the mouse": modal,
        // so it always wins over fly/mouselook while open (restored on
        // close via the call sites below).
        bool const want_relative =
            !config_menu.open && respawn_fire_at_ns < 0 &&
            (fly_active || (view_mode != ViewMode::k_side && app_mode == fpsz::AppMode::k_playing));
        SDL_SetWindowRelativeMouseMode(window, want_relative);
        SDL_GetRelativeMouseState(nullptr, nullptr);
    };
    // Enter a mouselook view (third/first) from side: seed the heading from the
    // slice so the free-heading sim starts moving exactly the way the clamped
    // one was, and hand the sim free heading. `target` becomes the remembered
    // mouselook view.
    auto const enter_mouselook = [&](ViewMode target) {
        view_mode = target;
        last_mouselook = target;
        look_heading_yaw = std::atan2(active_slice.direction.y, active_slice.direction.x);
        look_view_pitch = 0.0;
        publish_constraint(fpsz::freeHeading());
        apply_mouse_mode();
    };
    // Third <-> first: same constraint, same shared look state, so this only
    // swaps which camera shows -- deliberately no re-seed and no snap.
    auto const switch_mouselook = [&](ViewMode target) {
        view_mode = target;
        last_mouselook = target;
    };
    auto const leave_mouselook = [&] {
        view_mode = ViewMode::k_side;
        if (app_mode == fpsz::AppMode::k_playing && !awaiting_respawn) {
            // Re-clamp to the vertical plane through the ego's current
            // position along its current heading. A dead/respawning ego keeps
            // the old slice instead (mid-respawn, active_slice already IS the
            // freshly picked one) -- last_ego_pos_mm would be the stale
            // pre-death position.
            active_slice = fpsz::Slice{
                last_ego_pos_mm,
                fpsz::Vec3d{std::cos(look_heading_yaw), std::sin(look_heading_yaw), 0.0}};
            min_pixels_per_mm = fpsz::minPixelsPerMm(map, active_slice, window_width);
        }
        publish_constraint(fpsz::clampedTo(active_slice));
        apply_mouse_mode();
    };
    // Entering a mouselook view needs a free-heading session (a clamped one
    // locks the heading, so mouselook has nothing to steer). The render backend
    // is NOT part of this gate anymore: Z from the 2D backend swaps to 3D on the
    // way into mouselook (see pending_backend_swap below). Reports why a press
    // was ignored and returns true when the gate blocks it.
    auto const mouselook_blocked = [&] {
        if (!session_free_heading()) {
            std::printf(
                "[view] this session is clamped -- movement heading is locked, mouselook toggle "
                "ignored\n");
            return true;
        }
        return false;
    };

    // Suit display name for the loadout picker below: reads the game's own
    // suit tables (physics/suit.hpp), never a duplicated string.
    auto const suit_display_name = [](fpsz::SuitType suit_type) -> std::string_view {
        switch (suit_type) {
            case fpsz::SuitType::k_light:
                return fpsz::LightSuit::name();
            case fpsz::SuitType::k_medium:
                return fpsz::MediumSuit::name();
            case fpsz::SuitType::k_heavy:
                return fpsz::HeavySuit::name();
        }
        return fpsz::LightSuit::name();
    };

    // Announce the chosen spawn so every other client can draw its marker
    // (name/colors ride the roster). `spawning` is true only during the
    // countdown -- others render a ghost sphere then, cleared on commit.
    // Join-metadata, not sim state.
    auto const announce_spawn_marker = [&](fpsz::Vec3d const& point, fpsz::Vec3d const& direction,
                                           bool spawning) {
        spawn_marker_buffer.publish(fpsz::SpawnMarkerRequest{
            next_spawn_marker_request_id++, point, direction, pending_suit_type, spawning});
    };

    // Commits a respawn at `point` facing `direction`: publishes the
    // RespawnRequest and returns to play. Split from confirm_respawn so the
    // countdown can delay it -- do_respawn is what fires at the previewed
    // spawn instant (immediately when respawn_delay_s is 0).
    auto const do_respawn = [&](fpsz::Vec3d const& point, fpsz::Vec3d const& direction) {
        // Local play: the slice is player-chosen. Networked: keep the shared
        // fixed slice (the host owns the world slice; the client inherits it
        // from snapshots).
        if (net.mode == NetMode::k_local) {
            active_slice = fpsz::Slice{point, direction};
        }
        min_pixels_per_mm = fpsz::minPixelsPerMm(map, active_slice, window_width);
        camera.pixels_per_mm = std::min(camera.pixels_per_mm, fpsz::k_max_pixels_per_mm);
        camera.pixels_per_mm = std::max(camera.pixels_per_mm, min_pixels_per_mm);

        fpsz::RespawnRequest respawn;
        respawn.request_id = next_respawn_request_id++;
        respawn.initial_state = fpsz::makeSpawnState(map, point.x, point.y, pending_suit_type);
        respawn.slice = active_slice;
        respawn_buffer.publish(respawn);
        // Suppress the death re-trigger until this respawn's fresh (alive)
        // snapshot actually arrives -- see awaiting_respawn's declaration.
        awaiting_respawn = true;

        // Clear the "spawning" ghost sphere on other clients: the player is
        // actually spawning now.
        announce_spawn_marker(point, direction, /*spawning=*/false);

        trail.clear();
        last_trail_tick_ns = -1;
        projectile_trails.clear();
        last_projectile_trail_tick_ns = -1;
        app_mode = fpsz::AppMode::k_playing;
        if (view_mode != ViewMode::k_side) {
            // Fresh life in a mouselook view: re-seed the mouselook heading
            // from the direction just confirmed so the first frames face the
            // way the player picked/remembered.
            look_heading_yaw = std::atan2(direction.y, direction.x);
            look_view_pitch = 0.0;
        }
        apply_mouse_mode();  // playing again: mouselook may re-grab
    };

    // Confirms a spawn at `point` facing `direction`: shared tail of the
    // two-click bird's-eye flow and the no-click "reuse the remembered spawn"
    // confirm. Remembers the spawn and announces its marker. In map-edit mode
    // (bind_map, alive) that's ALL it does -- it returns to play without
    // respawning. Otherwise it arms the countdown; do_respawn commits when it
    // elapses (or right now when respawn_delay_s is 0).
    auto const confirm_respawn = [&](fpsz::Vec3d const& point, fpsz::Vec3d const& direction) {
        if (respawn_fire_at_ns >= 0) return;  // already committed this life
        remembered_spawn = fpsz::Slice{point, direction};

        if (map_edit_mode) {
            // Non-destructive: update NEXT spawn/loadout only, ego untouched
            // (no RespawnRequest, no countdown). Re-broadcast the new marker
            // (not spawning) so peers see the moved spot.
            announce_spawn_marker(point, direction, /*spawning=*/false);
            map_edit_mode = false;
            app_mode = fpsz::AppMode::k_playing;
            apply_mouse_mode();
            return;
        }

        if (config.respawn_delay_s <= 0.0) {
            announce_spawn_marker(point, direction, /*spawning=*/false);
            do_respawn(point, direction);
            return;
        }

        // Arm the countdown and set up the 3D spawn preview (camera anchored at
        // the spawn looking along the pick, plus the ghost-sphere position).
        announce_spawn_marker(point, direction, /*spawning=*/true);
        pending_respawn_point = point;
        pending_respawn_direction = direction;
        fpsz::PlayerState const preview =
            fpsz::makeSpawnState(map, point.x, point.y, pending_suit_type);
        spawn_preview_sphere_pos = toRenderVec3(preview.position);
        double const preview_yaw = std::atan2(direction.y, direction.x);
        updateThirdPersonCamera(&spawn_preview_camera, spawn_preview_sphere_pos, preview_yaw, 0.0,
                                third_distance_mm);
        if (render3d) {
            // Gameplay-style render owns the frame during the 3D countdown; the
            // death check is gated off while respawn_fire_at_ns is armed.
            app_mode = fpsz::AppMode::k_playing;
            apply_mouse_mode();
        }
        std::int64_t const now_local_ns = std::chrono::duration_cast<std::chrono::nanoseconds>(
                                              std::chrono::steady_clock::now() - start_time)
                                              .count();
        respawn_fire_at_ns = fpsz::app::respawnFireNs(now_local_ns, config.respawn_delay_s);
    };
    // Set by the X/Z handlers, consumed at the TOP of the frame loop (never
    // mid-frame): a request to swap the render backend on the live window. The
    // swap reads the current render3d to know the direction.
    bool pending_backend_swap = false;
    // view_mode = third/first at launch, validated at the same gates as the
    // live toggles. A joining client may not know the session's clamp yet (the
    // announcement arrives shortly after connecting); it stays in side view and
    // the player presses the toggle once connected.
    if (config.view_mode == "third" || config.view_mode == "first") {
        ViewMode const target = config.view_mode == "first" ? ViewMode::k_first : ViewMode::k_third;
        if (!render3d) {
            std::printf("[view] view_mode = %s needs render_mode = 3d -- staying in side view\n",
                        config.view_mode.c_str());
        } else if (!session_free_heading()) {
            std::printf(
                "[view] view_mode = %s needs a free-heading session -- staying in side view\n",
                config.view_mode.c_str());
        } else {
            enter_mouselook(target);
        }
    }

    bool running = true;
    while (running) {
        auto const frame_start = std::chrono::steady_clock::now();
        std::int64_t const now_ns =
            std::chrono::duration_cast<std::chrono::nanoseconds>(frame_start - start_time).count();

        // Respawn countdown fires at its previewed instant: commit the spawn
        // exactly when the on-screen timer hits zero, the shared client/server
        // resync point. Runs before the frame's app_mode-driven logic so the
        // fresh life renders this same frame.
        if (respawn_fire_at_ns >= 0 && now_ns >= respawn_fire_at_ns) {
            respawn_fire_at_ns = -1;
            do_respawn(pending_respawn_point, pending_respawn_direction);
        }

        // Render-backend hot swap (requested last frame by X/Z). Runs HERE, at
        // the top of the frame before any ImGui NewFrame -- the ImGui platform/
        // renderer backends cycle while the shared ImGui context survives, so
        // it must never happen mid-frame. Presentation only: the sim threads and
        // every render buffer are untouched, so bots keep moving through a swap.
        if (pending_backend_swap) {
            pending_backend_swap = false;
            if (render3d) {
                // 3D -> 2D: drop the scene renderers + GPU context (its
                // destructor waits for GPU idle and cycles the ImGui backends),
                // stand up the SDL_Renderer path, then force the side view --
                // 2D has no mouselook camera. leave_mouselook re-clamps the
                // local sim onto the slice so 2D never renders an off-plane ego.
                teardown_3d_renderers();
                init_2d_backend();
                render3d = false;
                fly_active = false;  // the debug fly cam is 3D-only
                leave_mouselook();
                std::printf("[render] swapped to 2D backend\n");
            } else {
                // 2D -> 3D: cycle the ImGui SDLRenderer3 backend + destroy the
                // renderer, then bring up the GPU path. On failure (device
                // loss etc.) fall back to the 2D backend and the side view
                // rather than crashing.
                ImGui_ImplSDLRenderer3_Shutdown();
                ImGui_ImplSDL3_Shutdown();
                SDL_DestroyRenderer(renderer);
                renderer = nullptr;
                try {
                    init_3d_renderers();
                    render3d = true;
                    apply_mouse_mode();  // grab the mouse if we entered mouselook
                    std::printf("[render] swapped to 3D backend\n");
                } catch (std::exception const& e) {
                    std::printf("[render] 3D init failed on swap: %s -- staying in 2D\n", e.what());
                    teardown_3d_renderers();  // release any partial GPU state
                    init_2d_backend();
                    render3d = false;
                    leave_mouselook();  // undo the pending mouselook entry
                }
            }
        }

        // Latest server-announced session clamp (networked client). The view
        // gate reads it below; a clamped session keeps the toggles blocked.
        client_session_unclamped = session_info_buffer.read().unclamped;

        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            ImGui_ImplSDL3_ProcessEvent(&event);
            if (event.type == SDL_EVENT_QUIT) {
                running = false;
            }
            // An in-progress keybind capture (config menu) eats the very next
            // key/mouse-button press instead of it reaching gameplay/menu
            // toggling -- Escape cancels the capture rather than closing the
            // menu (see feedConfigMenuEvent).
            if (config_menu.capturing.has_value() &&
                (event.type == SDL_EVENT_KEY_DOWN || event.type == SDL_EVENT_MOUSE_BUTTON_DOWN)) {
                if (fpsz::app::feedConfigMenuEvent(&config_menu, &config, event)) apply_bindings();
                continue;
            }
            // bind_open_menu (default Escape): toggles the modal settings
            // menu. Opening seeds it from disk; closing (here or via the
            // window's X) restores mouselook capture below.
            if (event.type == SDL_EVENT_KEY_DOWN &&
                matchesBinding(event.key.scancode, open_menu_keys)) {
                config_menu.open = !config_menu.open;
                if (config_menu.open) {
                    fpsz::app::openConfigMenu(&config_menu, config_dir);
                }
                apply_mouse_mode();
            }
            // bind_respawn (default K): opens the map-select screen while
            // playing, exactly like it always has. Pressed AGAIN once there
            // (already k_birds_eye_select_spawn) with a remembered spawn set,
            // it confirms that spawn instead -- "K, K" quick-respawns with no
            // mouse. Mid-pick (k_birds_eye_select_direction) it does nothing;
            // the second click is what commits a freshly-picked point there.
            if (!config_menu.open && event.type == SDL_EVENT_KEY_DOWN &&
                matchesBinding(event.key.scancode, respawn_keys)) {
                if (app_mode == fpsz::AppMode::k_playing) {
                    map_edit_mode = false;  // K is the respawn path
                    app_mode = fpsz::AppMode::k_birds_eye_select_spawn;
                    apply_mouse_mode();  // map select is cursor-driven: release mouselook
                } else if (app_mode == fpsz::AppMode::k_birds_eye_select_spawn &&
                           remembered_spawn) {
                    confirm_respawn(remembered_spawn->origin, remembered_spawn->direction);
                }
            }
            // bind_map (default M): open the SAME map-select screen while alive
            // and playing to change the NEXT spawn/loadout without killing the
            // ego (map_edit_mode gates confirm to be non-destructive). Pressed
            // again there with a remembered spawn, it commits the (unchanged or
            // re-picked) selection and returns to play -- "M, M" re-broadcasts
            // your marker without respawning.
            if (!config_menu.open && event.type == SDL_EVENT_KEY_DOWN &&
                matchesBinding(event.key.scancode, map_keys)) {
                if (app_mode == fpsz::AppMode::k_playing) {
                    map_edit_mode = true;
                    app_mode = fpsz::AppMode::k_birds_eye_select_spawn;
                    apply_mouse_mode();
                } else if (map_edit_mode && app_mode == fpsz::AppMode::k_birds_eye_select_spawn &&
                           remembered_spawn) {
                    confirm_respawn(remembered_spawn->origin, remembered_spawn->direction);
                }
            }
            // F5 toggles the debug fly camera (3D path only); relative mouse
            // mode grabs the cursor for look while active (owned by
            // apply_mouse_mode, which also drains accumulated deltas so
            // entering doesn't snap the view). Fly overrides third-person
            // mouselook while active.
            if (!config_menu.open && render3d && event.type == SDL_EVENT_KEY_DOWN &&
                event.key.scancode == SDL_SCANCODE_F5) {
                fly_active = !fly_active;
                apply_mouse_mode();
            }
            // bind_toggle_view (default Z): flips first <-> third live, mid-
            // life, no respawn. From side it enters the last-used mouselook view
            // (default third); pressing it in the 2D backend additionally swaps
            // the backend to 3D on the way in (2D has no mouselook camera).
            // Entering mouselook is gated on a free-heading session.
            if (!config_menu.open && event.type == SDL_EVENT_KEY_DOWN &&
                matchesBinding(event.key.scancode, toggle_view_keys)) {
                switch (view_mode) {
                    case ViewMode::k_side:
                        if (!mouselook_blocked()) {
                            if (!render3d) pending_backend_swap = true;  // 2D -> 3D on entry
                            enter_mouselook(last_mouselook);
                        }
                        break;
                    case ViewMode::k_third:
                        switch_mouselook(ViewMode::k_first);
                        break;
                    case ViewMode::k_first:
                        switch_mouselook(ViewMode::k_third);
                        break;
                }
            }
            // bind_toggle_slice_view (default X): the side-view key. From a
            // mouselook view it drops to the side view (staying on the 3D
            // backend). Pressed again while already in side view it toggles the
            // render BACKEND 2D <-> 3D (side view in both). So X cycles
            // mouselook -> side-3D -> side-2D -> side-3D. The backend toggle
            // needs no free-heading gate (side view works clamped or not).
            if (!config_menu.open && event.type == SDL_EVENT_KEY_DOWN &&
                matchesBinding(event.key.scancode, toggle_slice_view_keys)) {
                if (view_mode == ViewMode::k_side) {
                    pending_backend_swap = true;
                } else {
                    leave_mouselook();
                }
            }
            // F3 toggles the 3D debug overlay (force widget + at-ego ground
            // normal), 3D path only.
            if (!config_menu.open && render3d && event.type == SDL_EVENT_KEY_DOWN &&
                event.key.scancode == SDL_SCANCODE_F3) {
                debug3d_visible = !debug3d_visible;
            }
            if (!config_menu.open && event.type == SDL_EVENT_KEY_DOWN &&
                app_mode != fpsz::AppMode::k_playing) {
                if (event.key.scancode == SDL_SCANCODE_1) {
                    pending_suit_type = fpsz::SuitType::k_light;
                } else if (event.key.scancode == SDL_SCANCODE_2) {
                    pending_suit_type = fpsz::SuitType::k_medium;
                } else if (event.key.scancode == SDL_SCANCODE_3) {
                    pending_suit_type = fpsz::SuitType::k_heavy;
                }
            }
            // Confirm-without-clicking: reuse the remembered spawn instead of
            // picking a new one. Only live at the very start of the picker
            // (before this session's first click) -- once a NEW point is
            // mid-pick (k_birds_eye_select_direction) Enter has no meaning,
            // the second click is what commits it.
            if (!config_menu.open && event.type == SDL_EVENT_KEY_DOWN &&
                event.key.scancode == SDL_SCANCODE_RETURN &&
                app_mode == fpsz::AppMode::k_birds_eye_select_spawn && remembered_spawn) {
                confirm_respawn(remembered_spawn->origin, remembered_spawn->direction);
            }
            // Gated to k_playing -- the exact opposite condition from
            // the suit picker above, so the two bindings never collide
            // even though the defaults reuse 1/2/3 (the modes are mutually
            // exclusive by construction). Weapon slot keys come from
            // fpsz.cfg (bind_weapon_1..5, two keys per slot); a request
            // for a slot the equipped suit doesn't have is simply ignored
            // by step().
            if (!config_menu.open && event.type == SDL_EVENT_KEY_DOWN &&
                app_mode == fpsz::AppMode::k_playing) {
                for (int slot = 0; slot < 5; ++slot) {
                    if (matchesBinding(event.key.scancode, weapon_keys[slot])) {
                        desired_weapon = k_weapon_slots[slot];
                    }
                }
            }
            if (!config_menu.open && event.type == SDL_EVENT_MOUSE_WHEEL) {
                float const wheel_y = event.wheel.direction == SDL_MOUSEWHEEL_FLIPPED
                                          ? -event.wheel.y
                                          : event.wheel.y;
                if (render3d && view_mode != ViewMode::k_first) {
                    // Dolly the active gameplay camera in/out (wheel up = zoom
                    // in = smaller distance), replacing 2D applyZoom. Chase
                    // and third-person keep separate distances (each mode
                    // remembers its own zoom) but share the step/clamps. First
                    // person is a fixed eye-height view -- the wheel does nothing.
                    double& dolly_mm =
                        view_mode == ViewMode::k_third ? third_distance_mm : chase_distance_mm;
                    dolly_mm *= std::pow(k_chase_dolly_step, -wheel_y);
                    dolly_mm =
                        std::clamp(dolly_mm, k_chase_distance_min_mm, k_chase_distance_max_mm);
                } else if (!render3d) {
                    fpsz::applyZoom(&camera, wheel_y, min_pixels_per_mm);
                }
            }
            if (!config_menu.open && event.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
                if (event.button.button == SDL_BUTTON_RIGHT &&
                    app_mode != fpsz::AppMode::k_playing) {
                    // Cancel the map selection. Map-edit (alive) cancels back to
                    // play harmlessly; a real respawn pick simply reopens on the
                    // next death check if the ego is still dead.
                    map_edit_mode = false;
                    app_mode = fpsz::AppMode::k_playing;  // cancel the bird's-eye selection
                    apply_mouse_mode();                   // back to playing: mouselook may re-grab
                } else if (event.button.button == SDL_BUTTON_LEFT) {
                    // Screen pixel -> world spawn point. The 3D path raymarches
                    // the map camera against the terrain; the 2D path uses the
                    // birds-eye inverse transform. Both feed the EXACT
                    // same downstream spawn/slice variables below -- only the
                    // pixel->world step differs. A 3D pick can miss the terrain
                    // (click past the map edge): pickMapWorld returns nullopt and
                    // the click is ignored, so the mode never advances on an
                    // unresolved point. The 2D transform always resolves.
                    if (app_mode == fpsz::AppMode::k_birds_eye_select_spawn) {
                        std::optional<fpsz::Vec3d> const picked =
                            pick_world(event.button.x, event.button.y);
                        if (picked) {
                            pending_spawn_point = *picked;
                            // A CLAMPED networked session shares ONE fixed y=0
                            // slice, so snap the pick onto it. An unclamped
                            // session (and local play) keeps the picked point --
                            // the direction click becomes the initial heading.
                            if (net.mode != NetMode::k_local && !session_free_heading()) {
                                pending_spawn_point.y = 0.0;
                            }
                            app_mode = fpsz::AppMode::k_birds_eye_select_direction;
                        }
                    } else if (app_mode == fpsz::AppMode::k_birds_eye_select_direction) {
                        std::optional<fpsz::Vec3d> const picked =
                            pick_world(event.button.x, event.button.y);
                        if (picked) {
                            fpsz::Vec3d const second_point = *picked;
                            fpsz::Vec3d direction = second_point - pending_spawn_point;
                            direction.z = 0.0;
                            double const dir_len = std::sqrt(fpsz::dot(direction, direction));
                            direction = dir_len > 1e-6 ? direction * (1.0 / dir_len)
                                                       : fpsz::Vec3d{1.0, 0.0, 0.0};
                            confirm_respawn(pending_spawn_point, direction);
                        }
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

        // Third-person mouselook: consume the relative mouse deltas into the
        // heading + camera pitch. Skipped while the fly camera is active (F5
        // overrides -- the fly block below consumes the deltas instead),
        // outside play (map select releases the cursor), and while the config
        // menu is open -- apply_mouse_mode already released the OS capture
        // then, but without this gate the camera kept spinning under the menu
        // as the cursor moved to click its widgets (the accumulated delta is
        // drained by apply_mouse_mode on close instead, so no snap on
        // re-entry). Same sign convention and per-pixel scale family as the
        // fly camera. Pitch is view/aim only -- the sim never consumes it
        // (movement stays horizontal).
        if (render3d && view_mode != ViewMode::k_side && !fly_active && !config_menu.open &&
            app_mode == fpsz::AppMode::k_playing) {
            float rel_dx = 0.0f;
            float rel_dy = 0.0f;
            SDL_GetRelativeMouseState(&rel_dx, &rel_dy);
            look_heading_yaw -= rel_dx * k_third_mouse_sensitivity;  // drag right -> turn right
            look_view_pitch -= rel_dy * k_third_mouse_sensitivity;   // drag up -> look up
            look_view_pitch =
                std::clamp(look_view_pitch, -k_third_pitch_limit, k_third_pitch_limit);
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
        fpsz::Vec3d aim_world_position;
        if (render3d && view_mode != ViewMode::k_side) {
            // Third/first person aim down the CENTER crosshair ray (the cursor
            // is captured; drawCrosshair marks the spot): screen-center ray ->
            // first terrain hit, else a far point along the ray -- aim stays a
            // plain world point, the sim's semantics don't change. In first
            // person the ray leaves the eye camera, in third the orbit camera.
            // Uses last frame's camera like the chase path below (one-frame lag).
            fpsz::render3d::Camera3D const& look_camera =
                view_mode == ViewMode::k_first ? first_camera : third_camera;
            fpsz::render3d::Ray const ray = fpsz::render3d::screenRay(
                look_camera, static_cast<double>(window_width) * 0.5,
                static_cast<double>(window_height) * 0.5, static_cast<double>(window_width),
                static_cast<double>(window_height));
            fpsz::render3d::HeightfieldHit const hit = fpsz::render3d::intersectRayWithHeightfield(
                ray, map, k_third_aim_max_distance_mm, k_third_aim_step_mm);
            fpsz::render3d::Vec3 const aim_point =
                hit.hit ? hit.point : ray.origin + ray.direction * k_third_aim_max_distance_mm;
            last_aim_world_position = fpsz::Vec3d{aim_point.x, aim_point.y, aim_point.z};
            aim_world_position = last_aim_world_position;
        } else if (render3d) {
            // 3D aiming parity: the mouse pixel -> a picking ray through the
            // active view camera -> the world point where that ray crosses the
            // vertical slice plane. This is EXACTLY the world point the 2D
            // screenToWorld returns for the equivalent screen pixel, so the sim
            // (which derives launch direction from aim - ego position) never
            // notices the camera changed. The active view camera is last frame's
            // (updated after followCamera below), matching the 2D path's one-
            // frame camera lag. In fly mode the cursor is grabbed, so the ray is
            // meaningless -- we still feed it (debug mode; the sim keeps aiming).
            fpsz::render3d::Camera3D const& aim_camera = fly_active ? fly_camera : chase_camera;
            fpsz::render3d::Ray const ray = fpsz::render3d::screenRay(
                aim_camera, mouse_x, mouse_y, static_cast<double>(window_width),
                static_cast<double>(window_height));
            fpsz::render3d::PlaneHit const hit = fpsz::render3d::intersectRayWithVerticalPlane(
                ray, {active_slice.origin.x, active_slice.origin.y, active_slice.origin.z},
                {active_slice.direction.x, active_slice.direction.y, active_slice.direction.z});
            if (hit.hit) {
                last_aim_world_position = fpsz::Vec3d{hit.point.x, hit.point.y, hit.point.z};
            }
            // Ray missed the plane (parallel/behind): keep the previous aim
            // point rather than snapping.
            aim_world_position = last_aim_world_position;
        } else {
            aim_world_position = fpsz::screenToWorld(camera, active_slice, mouse_x, mouse_y);
        }

        // In a mouselook view (third/first), view_yaw/view_pitch come from the
        // shared mouselook heading and camera pitch (quantized inside
        // sampleInput) -- the unclamped sim steers by the yaw. In side/2D, no
        // override: the slice-direction placeholder fill stays byte-identical.
        std::optional<fpsz::MouseLookAngles> const mouselook =
            view_mode != ViewMode::k_side
                ? std::optional<fpsz::MouseLookAngles>(
                      fpsz::MouseLookAngles{look_heading_yaw, look_view_pitch})
                : std::nullopt;
        fpsz::PlayerInputState input =
            fpsz::sampleInput(fpsz::tickFromNanos(now_ns), aim_world_position, desired_weapon,
                              bindings, active_slice, mouselook);
        if (config_menu.open) {
            // Modal gate: the menu owns keyboard/mouse focus, so none of the
            // live-polled device state reaches the sim while it's open (the
            // sim itself keeps running -- bots, projectiles, respawn timers).
            input.move_left = false;
            input.move_right = false;
            input.move_forward = false;
            input.move_back = false;
            input.jump_key_held = false;
            input.ski_key_held = false;
            input.jet_modifier_held = false;
            input.fire_held = false;
        }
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
        // same bird's-eye picker bind_respawn (default K) opens manually,
        // rather than a separate death screen, since the dead ego simply isn't worth
        // rendering until a fresh respawn picks a new spawn point/suit.
        // "No body" (unspawned client / any pruned dead agent, the host ego
        // included) is explicit via has_body.
        // A genuinely-alive snapshot clears the respawn latch; otherwise, if
        // we're playing and dead and not mid-respawn, the ego died -> send
        // it to the same bird's-eye picker. Level check + latch, not a
        // falling edge -- see awaiting_respawn's declaration for why.
        if (local_view.has_body && snapshot.armor > 0) {
            awaiting_respawn = false;
        } else if (app_mode == fpsz::AppMode::k_playing && !awaiting_respawn &&
                   respawn_fire_at_ns < 0) {
            // Not during a spawn countdown (app_mode is k_playing then, but the
            // 3D spawn-preview owns the frame -- see respawn_fire_at_ns).
            map_edit_mode = false;
            app_mode = fpsz::AppMode::k_birds_eye_select_spawn;
            apply_mouse_mode();  // died: the respawn picker needs the cursor back
        }
        // Track the ego's last live position -- the anchor for the re-clamp
        // plane when leaving a mouselook view for side (see leave_mouselook).
        if (local_view.has_body) {
            last_ego_pos_mm =
                fpsz::Vec3d{static_cast<double>(fpsz::toMillimeters(snapshot.position.x)),
                            static_cast<double>(fpsz::toMillimeters(snapshot.position.y)),
                            static_cast<double>(fpsz::toMillimeters(snapshot.position.z))};
        }
        // Publish the listener pose for the sound thread's 3D placement: the
        // ego's world position + the heading it faces (the mouselook yaw, or the
        // slice direction in side view). Panning/attenuation track this.
        {
            double const facing_yaw =
                view_mode != ViewMode::k_side
                    ? look_heading_yaw
                    : std::atan2(active_slice.direction.y, active_slice.direction.x);
            listener_buffer.publish(fpsz::ListenerPose{
                fpsz::SoundVec3{last_ego_pos_mm.x, last_ego_pos_mm.y, last_ego_pos_mm.z},
                facing_yaw});
        }
        double const slice_coord = fpsz::sliceCoordinate(
            active_slice, static_cast<double>(fpsz::toMillimeters(snapshot.position.x)),
            static_cast<double>(fpsz::toMillimeters(snapshot.position.y)));
        fpsz::followCamera(&camera, slice_coord,
                           static_cast<double>(fpsz::toMillimeters(snapshot.position.z)), map,
                           active_slice, window_width, window_height);
        // Gameplay chase camera follows the ego every frame (3D path). Direct,
        // un-smoothed track: it always matches the ego exactly, so respawns need
        // no snap. Used next frame for aiming and this frame for the view.
        if (render3d) {
            updateChaseCamera(&chase_camera, toRenderVec3(snapshot.position), active_slice,
                              chase_distance_mm);
            // The mouselook cameras track every frame too (cheap, and it keeps
            // every toggle snap-free); only the active one shows.
            updateThirdPersonCamera(&third_camera, toRenderVec3(snapshot.position),
                                    look_heading_yaw, look_view_pitch, third_distance_mm);
            updateFirstPersonCamera(&first_camera, toRenderVec3(snapshot.position),
                                    firstPersonEyeHeightMm(snapshot.suit_type), look_heading_yaw,
                                    look_view_pitch);
        }

        // Stamp when this snapshot's tick first showed up (steady now_ns), so
        // the render below can glide the projectile head across the tick.
        if (snapshot_ns != last_snapshot_ns) {
            snapshot_arrival_ns = now_ns;
            last_snapshot_ns = snapshot_ns;
        }

        if (snapshot_ns != last_trail_tick_ns) {
            trail.push_back(fpsz::TrailEntry{snapshot_ns, fpsz::toRenderVec3i(snapshot.position)});
            last_trail_tick_ns = snapshot_ns;
        }
        while (!trail.empty() &&
               snapshot_ns - trail.front().timestamp_ns >= fpsz::k_trail_history_retention_ns) {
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
            while (!entries.empty() && snapshot_ns - entries.front().timestamp_ns >=
                                           fpsz::k_trail_history_retention_ns) {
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
        // Gated on !config_menu.open too: F5 can't ENTER fly mode while the menu
        // is open (see the keydown handler above), but flying INTO the menu must
        // still stop consuming mouse/WASD, or the view keeps flying under it.
        if (render3d && fly_active && !config_menu.open) {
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

        // The 3D view this frame: while dead/respawning (any non-playing mode)
        // the static top-down map-select camera frames the whole terrain for
        // spawn picking; otherwise the gameplay camera for the current view
        // mode -- first/third-person mouselook or the side chase view -- with
        // the debug fly camera overriding while F5 has it active. The terrain,
        // entity and nameplate passes all consume whichever is active.
        // During a respawn countdown (3D path) the view is anchored at the
        // chosen spawn (spawn_preview_camera), NOT the dead ego's stale chase
        // position -- app_mode is k_playing then, so gate on the fire timer.
        bool const spawn_preview = respawn_fire_at_ns >= 0 && render3d;
        bool const map_select = app_mode != fpsz::AppMode::k_playing;
        fpsz::render3d::Camera3D const& active_view_camera =
            spawn_preview                    ? spawn_preview_camera
            : map_select                     ? map_camera
            : fly_active                     ? fly_camera
            : view_mode == ViewMode::k_first ? first_camera
            : view_mode == ViewMode::k_third ? third_camera
                                             : chase_camera;

        if (render3d) {
            gpu->newFrame();
        } else {
            ImGui_ImplSDLRenderer3_NewFrame();
        }
        ImGui_ImplSDL3_NewFrame();
        ImGui::NewFrame();

        // The modal settings menu, drawn before the HUD so it always sits on
        // top. A domain LOAD that touches `keys` re-applies bindings
        // immediately, same as a capture-widget rebind above; closing via
        // the window's X (menu_was_open flips false here, not via the
        // bind_open_menu handler) still needs apply_mouse_mode to restore
        // mouselook capture.
        bool const menu_was_open = config_menu.open;
        if (fpsz::app::drawConfigMenu(&config_menu, &config)) apply_bindings();
        if (menu_was_open && !config_menu.open) apply_mouse_mode();

        // Map-select loadout picker: a clickable alternative to the 1/2/3
        // keys (both stay live -- the key handler above sets the same
        // pending_suit_type this does). Suit names come from the suit
        // tables (physics/suit.hpp) via suit_display_name, not a duplicated
        // string literal. Anchored by its top-right corner to the viewport's
        // top-right (pivot (1,0)); play mode's own top-right HUD widget never
        // shows at the same time as this (map_select only), so there's no
        // collision.
        if (!config_menu.open && app_mode != fpsz::AppMode::k_playing) {
            ImGui::SetNextWindowPos(
                ImVec2(static_cast<float>(window_width) - k_loadout_panel_margin_px,
                       k_loadout_panel_margin_px),
                ImGuiCond_Always, ImVec2(1.0f, 0.0f));
            ImGui::Begin("Loadout", nullptr, ImGuiWindowFlags_AlwaysAutoResize);
            ImGui::TextUnformatted("Suit (1/2/3):");
            fpsz::SuitType const choices[] = {fpsz::SuitType::k_light, fpsz::SuitType::k_medium,
                                              fpsz::SuitType::k_heavy};
            for (int i = 0; i < 3; ++i) {
                bool const selected = pending_suit_type == choices[i];
                if (selected) {
                    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.20f, 0.55f, 0.90f, 1.0f));
                }
                std::string const label =
                    std::to_string(i + 1) + ": " + std::string(suit_display_name(choices[i]));
                ImGui::PushID(i);
                // One per row (no SameLine): stacked vertically.
                if (ImGui::Button(label.c_str(), ImVec2(120.0f, 0.0f))) {
                    pending_suit_type = choices[i];
                }
                ImGui::PopID();
                if (selected) ImGui::PopStyleColor();
            }
            ImGui::End();
        }

        // Mouse-only "Spawn Here" confirm: the current selection is whatever
        // a click/Enter/bind_respawn would confirm right now -- the point +
        // cursor-hover direction if a NEW spot is mid-pick
        // (k_birds_eye_select_direction), else the remembered spawn (same
        // rule as Enter/bind_respawn's second press). Disabled with nothing
        // to confirm (fresh install, never spawned yet, and nothing picked).
        if (!config_menu.open && app_mode != fpsz::AppMode::k_playing && respawn_fire_at_ns < 0) {
            std::optional<fpsz::Slice> current_selection;
            if (app_mode == fpsz::AppMode::k_birds_eye_select_direction) {
                std::optional<fpsz::Vec3d> const cursor_world = pick_world(mouse_x, mouse_y);
                if (cursor_world) {
                    fpsz::Vec3d direction = *cursor_world - pending_spawn_point;
                    direction.z = 0.0;
                    double const dir_len = std::sqrt(fpsz::dot(direction, direction));
                    direction =
                        dir_len > 1e-6 ? direction * (1.0 / dir_len) : fpsz::Vec3d{1.0, 0.0, 0.0};
                    current_selection = fpsz::Slice{pending_spawn_point, direction};
                }
            } else {
                current_selection = remembered_spawn;
            }

            ImGui::SetNextWindowPos(
                ImVec2(static_cast<float>(window_width) * 0.5f,
                       static_cast<float>(window_height) - k_loadout_panel_margin_px),
                ImGuiCond_Always, ImVec2(0.5f, 1.0f));
            ImGui::Begin("Respawn", nullptr,
                         ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoTitleBar);
            // Map-edit (alive) commits the NEXT spawn without respawning, so
            // label it differently from the death/respawn confirm.
            char const* confirm_label = map_edit_mode ? "Set Spawn" : "Spawn Here";
            ImGui::BeginDisabled(!current_selection.has_value());
            if (ImGui::Button(confirm_label, ImVec2(160.0f, 0.0f)) && current_selection) {
                confirm_respawn(current_selection->origin, current_selection->direction);
            }
            ImGui::EndDisabled();
            ImGui::End();
        }

        // Respawn countdown indicator: shown whenever the countdown is armed,
        // regardless of backend/app_mode (the 3D preview keeps app_mode ==
        // k_playing). Centered near the bottom, where the confirm button sat.
        if (!config_menu.open && respawn_fire_at_ns >= 0) {
            double const remaining_s =
                std::max(0.0, static_cast<double>(respawn_fire_at_ns - now_ns) / 1e9);
            ImGui::SetNextWindowPos(
                ImVec2(static_cast<float>(window_width) * 0.5f,
                       static_cast<float>(window_height) - k_loadout_panel_margin_px),
                ImGuiCond_Always, ImVec2(0.5f, 1.0f));
            ImGui::Begin("SpawnCountdown", nullptr,
                         ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoTitleBar |
                             ImGuiWindowFlags_NoInputs);
            ImGui::Text("Spawning in %.1f s", remaining_s);
            ImGui::End();
        }

        // Live identity: a menu edit to name/color/effect_color (or a `player`
        // domain load) diffs against the last-published local_identity, so it
        // takes effect immediately -- the ego's own capsule/trail tint here,
        // and (via identity_buffer) the running session's roster, so remote
        // peers and the scoreboard see it too. No restart needed.
        if (config.player_name != local_identity.name ||
            config.player_color_r != local_identity.color_r ||
            config.player_color_g != local_identity.color_g ||
            config.player_color_b != local_identity.color_b ||
            config.effect_color_r != local_identity.effect_r ||
            config.effect_color_g != local_identity.effect_g ||
            config.effect_color_b != local_identity.effect_b) {
            local_identity = fpsz::PlayerIdentity{config.player_name,    config.player_color_r,
                                                  config.player_color_g, config.player_color_b,
                                                  config.effect_color_r, config.effect_color_g,
                                                  config.effect_color_b};
            player_color = SDL_FColor{static_cast<float>(config.player_color_r) / 255.0f,
                                      static_cast<float>(config.player_color_g) / 255.0f,
                                      static_cast<float>(config.player_color_b) / 255.0f, 1.0f};
            player_effect_color =
                SDL_FColor{static_cast<float>(config.effect_color_r) / 255.0f,
                           static_cast<float>(config.effect_color_g) / 255.0f,
                           static_cast<float>(config.effect_color_b) / 255.0f, 1.0f};
            identity_buffer.publish(
                fpsz::IdentityRequest{next_identity_request_id++, local_identity});
        }

        fpsz::HudState hud_state;
        hud_state.snapshot = snapshot;
        hud_state.app_mode = app_mode;
        hud_state.pending_suit_type = pending_suit_type;
        hud_state.fps = fps;
        hud_state.max_fps = config.max_render_fps;
        hud_state.timing = timing;
        hud_state.projectile_count = static_cast<int>(projectiles.size());
        hud_state.ping = ping_buffer.read();
        fpsz::drawPlayerDebugPanel(hud_state);
        fpsz::drawPingOverlay(hud_state);
        fpsz::drawFpsOverlay(hud_state);
        fpsz::drawStatusBars(hud_state, window_width, window_height);
        fpsz::drawSpeedGauge(hud_state, window_width, window_height);
        fpsz::drawWeaponHud(hud_state, window_width, window_height);

        // Center crosshair -- the mouselook aim reticle (third/first person;
        // the cursor is captured by relative mouse mode, so there is no pointer
        // to aim with). Hidden while the fly camera holds the view: the
        // crosshair ray comes from the mouselook camera, not the fly camera.
        if (render3d && view_mode != ViewMode::k_side && app_mode == fpsz::AppMode::k_playing &&
            !fly_active && !spawn_preview) {
            drawCrosshair(window_width, window_height);
            drawAttachIndicator3d(active_view_camera, window_width, window_height, snapshot, map);
        }

        // Hit-confirmation marker: drawn at the aim point (screen center in
        // third/first person, else the mouse cursor) for k_hitmarker_duration_ns
        // after a confirmed hit. hit_at_ns is a steady_clock epoch timestamp
        // (session.cpp's nowNs() convention) -- compared against frame_start's
        // own epoch time, not the loop's start_time-relative now_ns above.
        fpsz::HitConfirmation const hit_confirmation = hit_buffer.read();
        std::int64_t const frame_start_ns =
            std::chrono::duration_cast<std::chrono::nanoseconds>(frame_start.time_since_epoch())
                .count();
        if (app_mode == fpsz::AppMode::k_playing && hit_confirmation.available &&
            frame_start_ns - hit_confirmation.hit_at_ns < k_hitmarker_duration_ns) {
            if (view_mode == ViewMode::k_side) {
                drawHitMarker(mouse_x, mouse_y);
            } else {
                drawHitMarker(static_cast<float>(window_width) * 0.5f,
                              static_cast<float>(window_height) * 0.5f);
            }
        }

        // Scoreboard while Tab is held -- authoritative server stats joined
        // with the roster for names.
        if (SDL_GetKeyboardState(nullptr)[SDL_SCANCODE_TAB]) {
            drawScoreboard(*stats_buffer.readShared(), *roster_buffer.readShared(), bots,
                           window_width, window_height);
        }

        // Debug force arrows: 2D uses the slice camera's affine projection;
        // 3D uses worldToScreen via active_view_camera -- same gate, same
        // ego-only scope as the 2D call.
        if (!render3d && app_mode == fpsz::AppMode::k_playing) {
            fpsz::drawDebugVectors(camera, active_slice, snapshot);
        }
        if (render3d && app_mode == fpsz::AppMode::k_playing && debug3d_visible && !spawn_preview) {
            drawDebugVectors3d(active_view_camera, window_width, window_height, snapshot);
        }

        // Nameplates + health bars, 3D path only -- bots then the ego,
        // mirroring the 2D branch's drawPlayer call order below (2D draws the
        // ego's own plate too, via its call on `snapshot`, so this mirrors
        // that rather than skipping the ego).
        if (render3d && app_mode == fpsz::AppMode::k_playing) {
            auto const roster_shared = roster_buffer.readShared();
            for (fpsz::PlayerState const& other : bots) {
                fpsz::PlayerTag const* tag = nullptr;
                for (fpsz::PlayerTag const& candidate : *roster_shared) {
                    if (candidate.agent_id == other.agent_id) {
                        tag = &candidate;
                        break;
                    }
                }
                char const* name = tag != nullptr ? tag->name.c_str() : botName(other.suit_type);
                drawNameplate3d(active_view_camera, window_width, window_height, other, name);
            }
            // First person hides the ego's own nameplate along with its body
            // (below) -- you never see yourself; the HUD bars carry your health/
            // shield. The countdown preview also hides it (no body yet).
            if (view_mode != ViewMode::k_first && !spawn_preview) {
                drawNameplate3d(active_view_camera, window_width, window_height, snapshot,
                                config.player_name.c_str());
            }
        }

        // Spawn-selection markers over the map-select screen: the local player's
        // own remembered spawn plus every other player's server-synced spawn,
        // each a screen-space min-width ring (PRIMARY fill / SECONDARY ring)
        // with the name above -- in BOTH the 3D map view and the 2D birds-eye
        // view. Drawn before ImGui::Render so it rides the nameplates' draw data.
        if (app_mode != fpsz::AppMode::k_playing) {
            auto const ground_lift = [&](fpsz::Vec3d const& p) {
                double const ground_mm = fpsz::toMillimetersF64(
                    fpsz::sampleGround(map, fpsz::milliMetersF64(p.x), fpsz::milliMetersF64(p.y))
                        .height_mm);
                return fpsz::render3d::Vec3{p.x, p.y, ground_mm + k_map_preview_z_offset_mm};
            };
            auto const draw_spawn_marker = [&](fpsz::Vec3d const& origin,
                                               fpsz::Vec3d const& direction, SDL_Color fill,
                                               SDL_Color ring, char const* name) {
                if (render3d) {
                    fpsz::app::drawSpawnMarker3d(
                        active_view_camera, window_width, window_height, ground_lift(origin),
                        fpsz::render3d::Vec3{direction.x, direction.y, direction.z},
                        k_map_marker_radius_mm, fill, ring, name);
                } else {
                    float const cx = static_cast<float>(birds_eye_camera.origin_screen_x +
                                                        origin.x * birds_eye_camera.pixels_per_mm);
                    float const cy = static_cast<float>(birds_eye_camera.origin_screen_y +
                                                        origin.y * birds_eye_camera.pixels_per_mm);
                    // Birds-eye is top-down: world (x, y) maps straight to screen.
                    fpsz::app::drawSpawnMarkerScreen(
                        cx, cy,
                        static_cast<float>(k_map_marker_radius_mm * birds_eye_camera.pixels_per_mm),
                        fill, ring, name, static_cast<float>(direction.x),
                        static_cast<float>(direction.y));
                }
            };
            // Other players' server-synced spawns first (all-visible), own on top.
            auto const spawn_markers = spawn_markers_buffer.readShared();
            auto const spawn_roster = roster_buffer.readShared();
            for (fpsz::SpawnMarkerTag const& m : *spawn_markers) {
                fpsz::PlayerTag const* tag = nullptr;
                for (fpsz::PlayerTag const& candidate : *spawn_roster) {
                    if (candidate.agent_id == m.agent_id) {
                        tag = &candidate;
                        break;
                    }
                }
                SDL_Color const fill = tag != nullptr
                                           ? SDL_Color{static_cast<Uint8>(tag->color_r),
                                                       static_cast<Uint8>(tag->color_g),
                                                       static_cast<Uint8>(tag->color_b), 255}
                                           : SDL_Color{160, 160, 160, 255};
                SDL_Color const ring = tag != nullptr
                                           ? SDL_Color{static_cast<Uint8>(tag->effect_r),
                                                       static_cast<Uint8>(tag->effect_g),
                                                       static_cast<Uint8>(tag->effect_b), 255}
                                           : SDL_Color{230, 230, 230, 255};
                char const* name = tag != nullptr ? tag->name.c_str() : "player";
                draw_spawn_marker(m.origin, m.direction, fill, ring, name);
            }
            if (remembered_spawn) {
                SDL_Color const own_fill{static_cast<Uint8>(config.player_color_r),
                                         static_cast<Uint8>(config.player_color_g),
                                         static_cast<Uint8>(config.player_color_b), 255};
                SDL_Color const own_ring{static_cast<Uint8>(config.effect_color_r),
                                         static_cast<Uint8>(config.effect_color_g),
                                         static_cast<Uint8>(config.effect_color_b), 255};
                draw_spawn_marker(remembered_spawn->origin, remembered_spawn->direction, own_fill,
                                  own_ring, config.player_name.c_str());
            }
        }

        ImGui::Render();

        if (render3d) {
            // Terrain + entities under the HUD, over the fog/clear color
            // (20,20,30). MVP is projection * view (model = identity: terrain
            // verts are already in world millimetres); narrow the double math
            // to float32 at upload, column-major order preserved (camera3d.hpp).
            double const aspect =
                static_cast<double>(window_width) / static_cast<double>(window_height);
            fpsz::render3d::Mat4 const view = fpsz::render3d::viewMatrix(active_view_camera);
            fpsz::render3d::Mat4 const proj =
                fpsz::render3d::projectionMatrix(active_view_camera, aspect);
            fpsz::render3d::Mat4 const mvp = proj * view;
            float mvp_f[16];
            for (int i = 0; i < 16; ++i) mvp_f[i] = static_cast<float>(mvp.data[i]);
            float const cam_x = static_cast<float>(active_view_camera.position.x);
            float const cam_y = static_cast<float>(active_view_camera.position.y);
            float const cam_z = static_cast<float>(active_view_camera.position.z);

            // Entity draws, submitted CPU-side here and recorded into the
            // pass after the terrain below. Consumes exactly the same
            // snapshot state, in the same order, gated to k_playing
            // exactly like the 2D entity block (dead ego / respawn flow flips
            // app_mode before this point, so dead players are skipped the
            // same way).
            entity_renderer->begin(mvp, active_view_camera.position,
                                   fpsz::render3d::cameraBasis(active_view_camera).forward);
            if (app_mode == fpsz::AppMode::k_playing) {
                // Other agents first, then the ego -- roster color for real
                // players, k_bot_color for bots, mirroring the 2D branch
                // (order is cosmetic here: depth testing settles overlap).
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
                    SDL_FColor const effect =
                        tag != nullptr
                            ? SDL_FColor{static_cast<float>(tag->effect_r) / 255.0f,
                                         static_cast<float>(tag->effect_g) / 255.0f,
                                         static_cast<float>(tag->effect_b) / 255.0f, 1.0f}
                            : fpsz::k_bot_effect_color;
                    entity_renderer->addCapsule(suitMeshIndex(other.suit_type),
                                                toRenderVec3(other.position), color);
                    // Shield shell: mirrors 2D's per-capsule blue border,
                    // drawn for every capsule via drawPlayer.
                    if (shieldDrawBorder(other)) {
                        entity_renderer->addTranslucentCapsule(
                            suitMeshIndex(other.suit_type), toRenderVec3(other.position),
                            k_shield_shell_inflate_scale, k_shield_shell_color);
                    }
                    addSkiingGlow(*entity_renderer, other, effect);
                    addThrusterPlume(*entity_renderer, other, effect);
                }
                // First person hides the ego's own body, shield shell and plume
                // (the eye sits inside the capsule; drawing it would fill the
                // screen and clip the near plane). Bots and their shells stay.
                // The countdown preview also hides the ego (it has no body yet --
                // the ghost sphere below marks where it will appear).
                if (view_mode != ViewMode::k_first && !spawn_preview) {
                    entity_renderer->addCapsule(suitMeshIndex(snapshot.suit_type),
                                                toRenderVec3(snapshot.position), player_color);
                    if (shieldDrawBorder(snapshot)) {
                        entity_renderer->addTranslucentCapsule(
                            suitMeshIndex(snapshot.suit_type), toRenderVec3(snapshot.position),
                            k_shield_shell_inflate_scale, k_shield_shell_color);
                    }
                    addSkiingGlow(*entity_renderer, snapshot, player_effect_color);
                    addThrusterPlume(*entity_renderer, snapshot, player_effect_color);
                }

                // Spawn "spawning in" ghost spheres: the local ego's during its
                // own countdown, plus every OTHER player mid-countdown (their
                // broadcast spawning flag) -- a translucent sphere in that
                // player's SECONDARY/effect color at the spawn point.
                if (spawn_preview) {
                    SDL_FColor ghost = player_effect_color;
                    ghost.a = k_spawn_ghost_sphere_alpha;
                    fpsz::render3d::Vec3 const center{
                        spawn_preview_sphere_pos.x, spawn_preview_sphere_pos.y,
                        spawn_preview_sphere_pos.z + k_spawn_ghost_sphere_center_up_mm};
                    entity_renderer->addTranslucentSphere(center, k_spawn_ghost_sphere_radius_mm,
                                                          ghost);
                }
                for (fpsz::SpawnMarkerTag const& m : *spawn_markers_buffer.readShared()) {
                    if (!m.spawning) continue;
                    fpsz::PlayerTag const* tag = nullptr;
                    for (fpsz::PlayerTag const& candidate : *roster_shared) {
                        if (candidate.agent_id == m.agent_id) {
                            tag = &candidate;
                            break;
                        }
                    }
                    SDL_FColor ghost =
                        tag != nullptr
                            ? SDL_FColor{static_cast<float>(tag->effect_r) / 255.0f,
                                         static_cast<float>(tag->effect_g) / 255.0f,
                                         static_cast<float>(tag->effect_b) / 255.0f, 1.0f}
                            : fpsz::k_bot_effect_color;
                    ghost.a = k_spawn_ghost_sphere_alpha;
                    fpsz::render3d::Vec3 ghost_pos = toRenderVec3(
                        fpsz::makeSpawnState(map, m.origin.x, m.origin.y, m.suit).position);
                    ghost_pos.z += k_spawn_ghost_sphere_center_up_mm;  // feet -> body center
                    entity_renderer->addTranslucentSphere(ghost_pos, k_spawn_ghost_sphere_radius_mm,
                                                          ghost);
                }

                // Projectiles: a crisp opaque head sphere at the sub-tick-
                // interpolated position, trailed by one continuous translucent
                // comet streak. `frac` glides the head from prev_position to
                // position across the tick the current snapshot spans; clamped
                // so it never overshoots `position`. Size/color per kind from
                // the same tables the 2D path reads.
                double const frac =
                    snapshot_arrival_ns < 0
                        ? 1.0
                        : std::clamp(static_cast<double>(now_ns - snapshot_arrival_ns) /
                                         static_cast<double>(fpsz::k_physics_tick_ns),
                                     0.0, 1.0);
                // Sim-time "now" for the streak fade: the current tick plus the
                // sub-tick fraction the head has glided into it, so age lines up
                // with the entries' snapshot_ns timestamps.
                std::int64_t const sim_now_ns =
                    snapshot_ns + static_cast<std::int64_t>(frac * fpsz::k_physics_tick_ns);
                for (fpsz::ProjectileState const& p : projectiles) {
                    double const radius_mm =
                        fpsz::physicsPropertiesForProjectile(p.kind).radius_mm.numerical_value_in(
                            fpsz::mm);
                    SDL_FColor const color = fpsz::colorForProjectileKind(p.kind);
                    fpsz::render3d::Vec3 const head = fpsz::app::lerpVec3(
                        toRenderVec3(p.prev_position), toRenderVec3(p.position), frac);

                    // Streak path, head then newest->oldest: this id's tick
                    // history minus its last entry (that is `position`, which
                    // sits ahead of the sub-tick head), so nothing leads it.
                    std::vector<fpsz::app::TracerPathPoint> path;
                    path.push_back({head, sim_now_ns});
                    if (auto const it = projectile_trails.find(p.id);
                        it != projectile_trails.end()) {
                        std::deque<fpsz::TrailEntry> const& entries = it->second;
                        for (std::size_t n = entries.size(); n > 1; --n) {
                            path.push_back({toRenderVec3(entries[n - 2].position),
                                            entries[n - 2].timestamp_ns});
                        }
                    }

                    fpsz::app::TracerParams const params{
                        radius_mm, radius_mm * k_tracer_fill_step_radius_factor,
                        k_tracer_max_fill_per_segment, k_tracer_head_alpha,
                        k_tracer_tail_radius_scale};
                    for (fpsz::app::TracerSample const& s : fpsz::app::buildTracerStreak(
                             path, params, fpsz::trailWindowNsForProjectile(p.kind), sim_now_ns)) {
                        SDL_FColor streak_color = color;
                        streak_color.a = s.alpha;
                        entity_renderer->addTranslucentSphere(s.center, s.radius_mm, streak_color);
                    }
                    entity_renderer->addSphere(head, radius_mm, color);
                }

                // Explosions: expanding, fading translucent spheres -- the
                // physics radius scaled by age fraction, alpha 1 -> 0 over
                // 350 ms, exactly drawExplosions' curve.
                for (fpsz::Explosion const& explosion : explosions) {
                    std::int64_t const age_ns =
                        snapshot_ns - fpsz::toNanos(explosion.spawn_timestamp);
                    if (age_ns < 0 || age_ns >= fpsz::k_explosion_visual_lifetime_ns) continue;
                    float const age_fraction =
                        static_cast<float>(age_ns) /
                        static_cast<float>(fpsz::k_explosion_visual_lifetime_ns);
                    SDL_FColor color =
                        fpsz::colorForProjectileKind(explosion.source_projectile_kind);
                    color.a = 1.0f - age_fraction;
                    entity_renderer->addTranslucentSphere(
                        toRenderVec3(explosion.position),
                        explosion.radius_mm.numerical_value_in(fpsz::mm) *
                            static_cast<double>(age_fraction),
                        color);
                }
            } else {
                // Map-select respawn preview, mirroring the 2D birds-eye
                // view's spawn dot + slice-direction line "in spirit". Each
                // marker rides the ground via sampleGround, so it hugs the
                // hills instead of floating/burying.
                auto lift_to_ground = [&](double x_mm, double y_mm) {
                    double const ground_mm =
                        fpsz::toMillimetersF64(fpsz::sampleGround(map, fpsz::milliMetersF64(x_mm),
                                                                  fpsz::milliMetersF64(y_mm))
                                                   .height_mm);
                    return fpsz::render3d::Vec3{x_mm, y_mm, ground_mm + k_map_preview_z_offset_mm};
                };
                if (app_mode == fpsz::AppMode::k_birds_eye_select_direction) {
                    // A spawn point is chosen this session: the opaque marker
                    // plus a translucent-sphere polyline running from it to
                    // the current mouse position on the terrain.
                    entity_renderer->addSphere(
                        lift_to_ground(pending_spawn_point.x, pending_spawn_point.y),
                        k_map_marker_radius_mm, k_map_spawn_marker_color);

                    std::optional<fpsz::Vec3d> const cursor = pick_world(mouse_x, mouse_y);
                    if (cursor) {
                        for (int i = 1; i <= k_map_dir_dot_count; ++i) {
                            double const t = static_cast<double>(i) / k_map_dir_dot_count;
                            double const x =
                                pending_spawn_point.x + (cursor->x - pending_spawn_point.x) * t;
                            double const y =
                                pending_spawn_point.y + (cursor->y - pending_spawn_point.y) * t;
                            entity_renderer->addTranslucentSphere(lift_to_ground(x, y),
                                                                  k_map_dir_dot_radius_mm,
                                                                  k_map_dir_line_color);
                        }
                    }
                }
                // The remembered/selected spawn marker is drawn by the
                // screen-space overlay above (drawSpawnMarker3d) so it keeps a
                // min pixel ring width and its name; only the live in-progress
                // pick's yellow dot + direction dots live here.
            }

            gpu->renderFrame(
                SDL_FColor{20.0f / 255.0f, 20.0f / 255.0f, 30.0f / 255.0f, 1.0f},
                [&](SDL_GPUCommandBuffer* cmd, SDL_GPURenderPass* pass) {
                    // Stars first: depth test still culls them
                    // behind terrain/entities drawn after, so
                    // draw order here only matters for the (nil)
                    // depth-write cost, not correctness.
                    star_renderer->render(cmd, pass, mvp_f, cam_x, cam_y, cam_z);
                    terrain_renderer->render(cmd, pass, mvp_f, cam_x, cam_y, cam_z, map_select);
                    structure_renderer->render(cmd, pass, mvp_f, cam_x, cam_y, cam_z, map_select);
                    entity_renderer->render(cmd, pass);
                });
        } else {
            SDL_SetRenderDrawColor(renderer, 20, 20, 30, 255);
            SDL_RenderClear(renderer);

            if (app_mode == fpsz::AppMode::k_playing) {
                fpsz::drawGround(renderer, camera, map, active_slice, window_width, window_height);
                fpsz::drawStructureSlices(renderer, camera, map, active_slice);
                fpsz::drawTrail(renderer, camera, active_slice, trail, snapshot_ns,
                                snapshot.suit_type, player_effect_color);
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
                    SDL_FColor const effect =
                        tag != nullptr
                            ? SDL_FColor{static_cast<float>(tag->effect_r) / 255.0f,
                                         static_cast<float>(tag->effect_g) / 255.0f,
                                         static_cast<float>(tag->effect_b) / 255.0f, 1.0f}
                            : fpsz::k_bot_effect_color;
                    char const* name =
                        tag != nullptr ? tag->name.c_str() : botName(other.suit_type);
                    fpsz::drawPlayer(renderer, camera, active_slice, other, color, name, effect);
                }
                fpsz::drawPlayer(renderer, camera, active_slice, snapshot, player_color,
                                 config.player_name.c_str(), player_effect_color);
                for (auto const& [id, entries] : projectile_trails) {
                    fpsz::drawProjectileTrail(renderer, camera, active_slice, entries, snapshot_ns);
                }
                fpsz::drawProjectiles(renderer, camera, active_slice, projectiles);
                fpsz::drawExplosions(renderer, camera, active_slice, explosions, snapshot_ns);
            } else {
                // Only the live in-progress pick's yellow crosshair + preview
                // line lives here; the remembered/selected spawn marker (and
                // other players') is drawn by the screen-space overlay above,
                // which keeps a min pixel ring width and a name at any zoom.
                fpsz::Vec3d const* live_pick =
                    app_mode == fpsz::AppMode::k_birds_eye_select_direction ? &pending_spawn_point
                                                                            : nullptr;
                fpsz::drawBirdsEyeView(renderer, birds_eye_camera, map, live_pick, mouse_x,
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
