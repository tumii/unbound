#include <SDL3/SDL.h>
#include <imgui.h>
#include <imgui_impl_sdl3.h>
#include <imgui_impl_sdlrenderer3.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <exception>
#include <map>
#include <string>
#include <thread>
#include <vector>

#include "src/fpsz/app/session.hpp"
#include "src/fpsz/input/input_sampler.hpp"
#include "src/fpsz/physics/state.hpp"
#include "src/fpsz/render/hud.hpp"
#include "src/fpsz/render/renderer.hpp"
#include "src/fpsz/sync/snapshot_buffer.hpp"
#include "src/fpsz/world/map_data.hpp"

// The app shell: SDL/ImGui window, input sampling, and the render loop. The
// actual game session -- the per-net-role simulation threads and everything
// they exchange with this loop -- lives in app/session.{hpp,cpp}; the three
// roles all feed the same snapshot buffers, so this file is identical for
// every mode.

namespace {

constexpr int k_window_width = 1280;
constexpr int k_window_height = 720;

// Render-rate cap (independent of physics, which stays fixed at 100 Hz):
// a quality-of-life limit so the render loop doesn't needlessly spin at
// however many thousand FPS the GPU/CPU allow.
constexpr double k_max_render_fps = 240.0;
constexpr std::chrono::duration<double> k_min_frame_duration{1.0 / k_max_render_fps};

// Relative to the process's working directory: run from the repo root
// (e.g. via the ./play symlink), same as the map generator's output path.
constexpr char k_map_path[] = "maps/rolling_hills_800x800.fpsmap";

// Two-machine play (over UdpChannel), selected by argv:
//   main               -> local single-player (with session.cpp's simulated ping)
//   main --host        -> listen-server: play locally AND serve one joiner
//   main --connect IP  -> join a host at IP (default port k_net_port)
// The map is loaded locally on both ends (not sent); only agent state crosses.
enum class NetMode { k_local, k_host, k_client };
constexpr std::uint16_t k_net_port = 7777;

struct NetConfig {
    NetMode mode = NetMode::k_local;
    std::string host_address = "127.0.0.1";
    std::uint16_t port = k_net_port;
};

// Render color for the uncontrolled bot capsules -- a neutral gray, so they
// read as "other agents on the field" distinct from the ego's green.
constexpr SDL_FColor k_bot_color{0.6f, 0.6f, 0.68f, 1.0f};

NetConfig parseNetConfig(int argc, char** argv) {
    NetConfig config;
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
        } else {
            std::printf("[net] ignoring unknown argument '%s'\n", arg.c_str());
        }
    }
    return config;
}

}  // namespace

int main(int argc, char** argv) {
    NetConfig const net = parseNetConfig(argc, argv);
    fpsz::GameMap map;
    try {
        map = fpsz::loadMap(k_map_path);
    } catch (std::exception const& e) {
        std::printf("Failed to load map '%s': %s\n", k_map_path, e.what());
        std::printf("Run ./bazel-bin/src/fpsz/world/gen_rolling_hills from the repo root first.\n");
        return 1;
    }

    if (!SDL_Init(SDL_INIT_VIDEO)) {
        std::printf("SDL_Init failed: %s\n", SDL_GetError());
        return 1;
    }

    SDL_Window* window = nullptr;
    SDL_Renderer* renderer = nullptr;
    if (!SDL_CreateWindowAndRenderer("fpsz poc", k_window_width, k_window_height, 0, &window,
                                     &renderer)) {
        std::printf("SDL_CreateWindowAndRenderer failed: %s\n", SDL_GetError());
        SDL_Quit();
        return 1;
    }
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);  // needed for the fading trail

    fpsz::Camera camera = fpsz::makeDefaultCamera(k_window_width, k_window_height);
    fpsz::BirdsEyeCamera const birds_eye_camera =
        fpsz::makeBirdsEyeCamera(map, k_window_width, k_window_height);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGui::StyleColorsDark();
    ImGui_ImplSDL3_InitForSDLRenderer(window, renderer);
    ImGui_ImplSDLRenderer3_Init(renderer);

    fpsz::Slice active_slice;  // origin (0,0), direction +x: the original default
    // Recomputed on every respawn (below): the zoomed-out-fully scale
    // depends on the slice's actual in-map segment, which changes with
    // the slice's origin/angle.
    double min_pixels_per_mm = fpsz::minPixelsPerMm(map, active_slice, k_window_width);
    fpsz::PlayerState const initial_state =
        fpsz::makeSpawnState(map, 0.0, 0.0, fpsz::SuitType::k_light);

    fpsz::LatchedInputBuffer input_buffer;
    fpsz::SnapshotBuffer<fpsz::LocalPlayerView> state_buffer;
    fpsz::SnapshotBuffer<std::vector<fpsz::PlayerState>> bots_buffer;
    fpsz::SnapshotBuffer<fpsz::RespawnRequest> respawn_buffer;
    fpsz::SnapshotBuffer<std::vector<fpsz::ProjectileState>> projectile_buffer;
    fpsz::SnapshotBuffer<std::vector<fpsz::Explosion>> explosion_buffer;
    fpsz::SnapshotBuffer<fpsz::PhysicsTickTiming> timing_buffer;
    // The physics thread depends on the net role: local single-player, listen-
    // server host, or a client joining a remote host. All three feed the same
    // render buffers, so the main loop below is identical for every mode.
    std::jthread physics_thread;
    switch (net.mode) {
        case NetMode::k_local:
            physics_thread =
                std::jthread(fpsz::runPhysicsThread, &input_buffer, &state_buffer, &bots_buffer,
                             &respawn_buffer, &projectile_buffer, &explosion_buffer, &timing_buffer,
                             &map, initial_state, active_slice);
            break;
        case NetMode::k_host:
            physics_thread =
                std::jthread(fpsz::runHostThread, &input_buffer, &state_buffer, &bots_buffer,
                             &respawn_buffer, &projectile_buffer, &explosion_buffer, &timing_buffer,
                             &map, initial_state, active_slice, net.port);
            break;
        case NetMode::k_client:
            physics_thread = std::jthread(fpsz::runClientThread, &input_buffer, &state_buffer,
                                          &bots_buffer, &respawn_buffer, &projectile_buffer,
                                          &explosion_buffer, &map, net.host_address, net.port);
            break;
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
            // even though they reuse 1/2/3 (the modes are mutually
            // exclusive by construction). Slot order (melee/sidearm/
            // small/medium/large) maps to keys 1-5; Del/End/PgDn/Insert/
            // Home are wired redundantly alongside, continuing the
            // existing keypad-cluster pairing. A request for a slot the
            // equipped suit doesn't have is simply ignored by step().
            if (event.type == SDL_EVENT_KEY_DOWN && app_mode == fpsz::AppMode::k_playing) {
                if (event.key.scancode == SDL_SCANCODE_1 ||
                    event.key.scancode == SDL_SCANCODE_DELETE) {
                    desired_weapon = fpsz::WeaponType::k_melee;
                } else if (event.key.scancode == SDL_SCANCODE_2 ||
                           event.key.scancode == SDL_SCANCODE_END) {
                    desired_weapon = fpsz::WeaponType::k_chaingun;
                } else if (event.key.scancode == SDL_SCANCODE_3 ||
                           event.key.scancode == SDL_SCANCODE_PAGEDOWN) {
                    desired_weapon = fpsz::WeaponType::k_disc_launcher;
                } else if (event.key.scancode == SDL_SCANCODE_4 ||
                           event.key.scancode == SDL_SCANCODE_INSERT) {
                    desired_weapon = fpsz::WeaponType::k_grenade_launcher;
                } else if (event.key.scancode == SDL_SCANCODE_5 ||
                           event.key.scancode == SDL_SCANCODE_HOME) {
                    desired_weapon = fpsz::WeaponType::k_mortar;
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
                        min_pixels_per_mm = fpsz::minPixelsPerMm(map, active_slice, k_window_width);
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

        fpsz::PlayerInputState const input =
            fpsz::sampleInput(fpsz::tickFromNanos(now_ns), aim_world_position, desired_weapon);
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
                           active_slice, k_window_width, k_window_height);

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

        ImGui_ImplSDLRenderer3_NewFrame();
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
        fpsz::drawStatusBars(hud_state, k_window_width, k_window_height);
        fpsz::drawSpeedGauge(hud_state, k_window_width, k_window_height);
        fpsz::drawWeaponHud(hud_state, k_window_width, k_window_height);

        if (app_mode == fpsz::AppMode::k_playing) {
            fpsz::drawDebugVectors(camera, active_slice, snapshot);
        }

        ImGui::Render();

        SDL_SetRenderDrawColor(renderer, 20, 20, 30, 255);
        SDL_RenderClear(renderer);

        if (app_mode == fpsz::AppMode::k_playing) {
            fpsz::drawGround(renderer, camera, map, active_slice, k_window_width, k_window_height);
            fpsz::drawTrail(renderer, camera, active_slice, trail, snapshot_ns, snapshot.suit_type);
            // Uncontrolled bot agents on the slice, drawn before (under) the
            // ego so the player's own capsule stays on top where they overlap.
            for (fpsz::PlayerState const& bot : bots) {
                fpsz::drawPlayer(renderer, camera, active_slice, bot, k_bot_color);
            }
            fpsz::drawPlayer(renderer, camera, active_slice, snapshot);
            for (auto const& [id, entries] : projectile_trails) {
                fpsz::drawProjectileTrail(renderer, camera, active_slice, entries, snapshot_ns);
            }
            fpsz::drawProjectiles(renderer, camera, active_slice, projectiles);
            fpsz::drawExplosions(renderer, camera, active_slice, explosions, snapshot_ns);
        } else {
            fpsz::Vec3d const* spawn_marker =
                app_mode == fpsz::AppMode::k_birds_eye_select_direction ? &pending_spawn_point
                                                                        : nullptr;
            fpsz::drawBirdsEyeView(renderer, birds_eye_camera, map, spawn_marker, mouse_x, mouse_y);
        }

        ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), renderer);
        SDL_RenderPresent(renderer);

        auto const frame_elapsed = std::chrono::steady_clock::now() - frame_start;
        if (frame_elapsed < k_min_frame_duration) {
            std::this_thread::sleep_for(k_min_frame_duration - frame_elapsed);
        }
    }

    physics_thread.request_stop();
    physics_thread.join();

    ImGui_ImplSDLRenderer3_Shutdown();
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext();

    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}
