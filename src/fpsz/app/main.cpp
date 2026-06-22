#include <SDL3/SDL.h>
#include <imgui.h>
#include <imgui_impl_sdl3.h>
#include <imgui_impl_sdlrenderer3.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <exception>
#include <thread>
#include <vector>

#include "src/fpsz/input/input_sampler.hpp"
#include "src/fpsz/physics/constants.hpp"
#include "src/fpsz/physics/physics_world.hpp"
#include "src/fpsz/physics/state.hpp"
#include "src/fpsz/render/renderer.hpp"
#include "src/fpsz/sync/snapshot_buffer.hpp"
#include "src/fpsz/world/map_data.hpp"

namespace {

constexpr int kWindowWidth = 1280;
constexpr int kWindowHeight = 720;
constexpr std::int64_t kTickNs = 10'000'000;  // 100 Hz

// Render-rate cap (independent of physics, which stays fixed at 100 Hz):
// a quality-of-life limit so the render loop doesn't needlessly spin at
// however many thousand FPS the GPU/CPU allow.
constexpr double kMaxRenderFps = 240.0;
constexpr std::chrono::duration<double> kMinFrameDuration{1.0 / kMaxRenderFps};

// Flying-start spawn height above whatever the ground is at the chosen
// point, both at startup and on every respawn.
constexpr double kSpawnHeightAboveGroundMm = 10000.0;  // 10m

// Relative to the process's working directory: run from the repo root
// (e.g. via the ./play symlink), same as the map generator's output path.
constexpr char kMapPath[] = "maps/rolling_hills_800x800.fpsmap";

enum class AppMode {
    kPlaying,
    kBirdsEyeSelectSpawn,     // bird's-eye view shown, waiting for the first click
    kBirdsEyeSelectDirection,  // spawn point chosen, waiting for the second click
};

// Sent from the main thread to the physics thread to reset its state and
// reorient the playable slice. request_id is bumped on every new request
// so the physics thread can tell "a new respawn happened" apart from
// "the buffer still holds the last one" (SnapshotBuffer::read() always
// returns *something*).
struct RespawnRequest {
    std::uint64_t request_id = 0;
    fpsz::PlayerState initial_state;
    fpsz::Slice slice;
};

fpsz::PlayerState MakeSpawnState(const fpsz::GameMap& map, double spawn_x, double spawn_y) {
    const fpsz::GroundSample ground = fpsz::SampleGround(map, spawn_x, spawn_y);
    fpsz::PlayerState state;
    state.position = fpsz::Vec3i{
        static_cast<fpsz::Millimeters>(std::llround(spawn_x)),
        static_cast<fpsz::Millimeters>(std::llround(spawn_y)),
        static_cast<fpsz::Millimeters>(std::llround(ground.height_mm + kSpawnHeightAboveGroundMm))};
    return state;
}

void RunPhysicsThread(std::stop_token stop_token,
                       fpsz::SnapshotBuffer<fpsz::PlayerInputState>* input_buffer,
                       fpsz::SnapshotBuffer<fpsz::PlayerState>* state_buffer,
                       fpsz::SnapshotBuffer<RespawnRequest>* respawn_buffer,
                       const fpsz::GameMap* map, fpsz::PlayerState initial_state,
                       fpsz::Slice initial_slice) {
    fpsz::PlayerState state = initial_state;
    fpsz::Slice slice = initial_slice;
    std::uint64_t last_processed_request_id = 0;
    state_buffer->publish(state);

    auto next_tick = std::chrono::steady_clock::now();
    while (!stop_token.stop_requested()) {
        const RespawnRequest respawn = respawn_buffer->read();
        if (respawn.request_id != last_processed_request_id) {
            state = respawn.initial_state;
            slice = respawn.slice;
            last_processed_request_id = respawn.request_id;
            state_buffer->publish(state);
        }

        const fpsz::PlayerInputState input = input_buffer->read();
        state = fpsz::step(state, input, *map, slice);
        state_buffer->publish(state);

        next_tick += std::chrono::nanoseconds(kTickNs);
        std::this_thread::sleep_until(next_tick);
    }
}

}  // namespace

int main() {
    fpsz::GameMap map;
    try {
        map = fpsz::LoadMap(kMapPath);
    } catch (const std::exception& e) {
        std::printf("Failed to load map '%s': %s\n", kMapPath, e.what());
        std::printf("Run ./bazel-bin/src/fpsz/world/gen_rolling_hills from the repo root first.\n");
        return 1;
    }

    if (!SDL_Init(SDL_INIT_VIDEO)) {
        std::printf("SDL_Init failed: %s\n", SDL_GetError());
        return 1;
    }

    SDL_Window* window = nullptr;
    SDL_Renderer* renderer = nullptr;
    if (!SDL_CreateWindowAndRenderer("fpsz poc", kWindowWidth, kWindowHeight, 0, &window,
                                      &renderer)) {
        std::printf("SDL_CreateWindowAndRenderer failed: %s\n", SDL_GetError());
        SDL_Quit();
        return 1;
    }
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);  // needed for the fading trail

    fpsz::Camera camera = fpsz::MakeDefaultCamera(kWindowWidth, kWindowHeight);
    const fpsz::BirdsEyeCamera birds_eye_camera =
        fpsz::MakeBirdsEyeCamera(map, kWindowWidth, kWindowHeight);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGui::StyleColorsDark();
    ImGui_ImplSDL3_InitForSDLRenderer(window, renderer);
    ImGui_ImplSDLRenderer3_Init(renderer);

    fpsz::Slice active_slice;  // origin (0,0), direction +x: the original default
    // Recomputed on every respawn (below): the zoomed-out-fully scale
    // depends on the slice's actual in-map segment, which changes with
    // the slice's origin/angle.
    double min_pixels_per_mm = fpsz::MinPixelsPerMm(map, active_slice, kWindowWidth);
    const fpsz::PlayerState initial_state = MakeSpawnState(map, 0.0, 0.0);

    fpsz::SnapshotBuffer<fpsz::PlayerInputState> input_buffer;
    fpsz::SnapshotBuffer<fpsz::PlayerState> state_buffer;
    fpsz::SnapshotBuffer<RespawnRequest> respawn_buffer;
    std::jthread physics_thread(RunPhysicsThread, &input_buffer, &state_buffer, &respawn_buffer,
                                 &map, initial_state, active_slice);

    int frame_count = 0;
    double fps = 0.0;
    auto fps_window_start = std::chrono::steady_clock::now();
    const auto start_time = std::chrono::steady_clock::now();

    std::vector<fpsz::TrailEntry> trail;
    std::int64_t last_trail_tick_ns = -1;
    constexpr std::int64_t kTrailLifetimeNs = 1'000'000'000;  // 1 second

    AppMode app_mode = AppMode::kPlaying;
    fpsz::Vec3d pending_spawn_point{0.0, 0.0, 0.0};
    std::uint64_t next_respawn_request_id = 1;

    bool running = true;
    while (running) {
        const auto frame_start = std::chrono::steady_clock::now();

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
                app_mode = AppMode::kBirdsEyeSelectSpawn;
            }
            if (event.type == SDL_EVENT_MOUSE_WHEEL) {
                const float wheel_y = event.wheel.direction == SDL_MOUSEWHEEL_FLIPPED
                                           ? -event.wheel.y
                                           : event.wheel.y;
                fpsz::ApplyZoom(&camera, wheel_y, min_pixels_per_mm);
            }
            if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
                if (event.button.button == SDL_BUTTON_RIGHT && app_mode != AppMode::kPlaying) {
                    app_mode = AppMode::kPlaying;  // cancel the bird's-eye selection
                } else if (event.button.button == SDL_BUTTON_LEFT) {
                    if (app_mode == AppMode::kBirdsEyeSelectSpawn) {
                        pending_spawn_point =
                            fpsz::BirdsEyeScreenToWorld(birds_eye_camera, event.button.x,
                                                         event.button.y);
                        app_mode = AppMode::kBirdsEyeSelectDirection;
                    } else if (app_mode == AppMode::kBirdsEyeSelectDirection) {
                        const fpsz::Vec3d second_point =
                            fpsz::BirdsEyeScreenToWorld(birds_eye_camera, event.button.x,
                                                         event.button.y);
                        fpsz::Vec3d direction = second_point - pending_spawn_point;
                        direction.z = 0.0;
                        const double dir_len = std::sqrt(fpsz::Dot(direction, direction));
                        direction = dir_len > 1e-6 ? direction * (1.0 / dir_len)
                                                    : fpsz::Vec3d{1.0, 0.0, 0.0};

                        active_slice = fpsz::Slice{pending_spawn_point, direction};
                        min_pixels_per_mm = fpsz::MinPixelsPerMm(map, active_slice, kWindowWidth);
                        camera.pixels_per_mm =
                            std::min(camera.pixels_per_mm, fpsz::kMaxPixelsPerMm);
                        camera.pixels_per_mm = std::max(camera.pixels_per_mm, min_pixels_per_mm);

                        RespawnRequest respawn;
                        respawn.request_id = next_respawn_request_id++;
                        respawn.initial_state =
                            MakeSpawnState(map, pending_spawn_point.x, pending_spawn_point.y);
                        respawn.slice = active_slice;
                        respawn_buffer.publish(respawn);

                        trail.clear();
                        last_trail_tick_ns = -1;
                        app_mode = AppMode::kPlaying;
                    }
                }
            }
        }

        const std::int64_t now_ns = std::chrono::duration_cast<std::chrono::nanoseconds>(
                                         std::chrono::steady_clock::now() - start_time)
                                         .count();
        const fpsz::PlayerInputState input = fpsz::SampleInput(now_ns);
        input_buffer.publish(input);

        const fpsz::PlayerState snapshot = state_buffer.read();
        const double slice_coord = fpsz::SliceCoordinate(
            active_slice, static_cast<double>(snapshot.position.x),
            static_cast<double>(snapshot.position.y));
        fpsz::FollowCamera(&camera, slice_coord, static_cast<double>(snapshot.position.z), map,
                            active_slice, kWindowWidth, kWindowHeight);

        if (snapshot.timestamp_ns != last_trail_tick_ns) {
            trail.push_back(fpsz::TrailEntry{snapshot.timestamp_ns, snapshot.position});
            last_trail_tick_ns = snapshot.timestamp_ns;
        }
        while (!trail.empty() &&
               snapshot.timestamp_ns - trail.front().timestamp_ns >= kTrailLifetimeNs) {
            trail.erase(trail.begin());
        }

        ++frame_count;
        const auto now = std::chrono::steady_clock::now();
        const double elapsed = std::chrono::duration<double>(now - fps_window_start).count();
        if (elapsed >= 1.0) {
            fps = frame_count / elapsed;
            frame_count = 0;
            fps_window_start = now;
        }

        ImGui_ImplSDLRenderer3_NewFrame();
        ImGui_ImplSDL3_NewFrame();
        ImGui::NewFrame();

        ImGui::Begin("Player Debug", nullptr, ImGuiWindowFlags_AlwaysAutoResize);
        ImGui::Text("controls: A/D move, Ctrl jump, Space ski, W/RMB jet (dir + 2x tap = dash), wheel zoom");
        ImGui::Text("K: respawn (bird's-eye click spawn, click direction; right-click cancels)");
        ImGui::Text("render fps: %.1f (physics fixed at 100 Hz)", fps);
        ImGui::Text("position: x=%lld y=%lld z=%lld mm",
                    static_cast<long long>(snapshot.position.x),
                    static_cast<long long>(snapshot.position.y),
                    static_cast<long long>(snapshot.position.z));
        ImGui::Text("velocity: x=%lld y=%lld z=%lld mm/s",
                    static_cast<long long>(snapshot.velocity.x),
                    static_cast<long long>(snapshot.velocity.y),
                    static_cast<long long>(snapshot.velocity.z));
        const double speed_m_s =
            std::sqrt(static_cast<double>(snapshot.velocity.x) * snapshot.velocity.x +
                      static_cast<double>(snapshot.velocity.y) * snapshot.velocity.y +
                      static_cast<double>(snapshot.velocity.z) * snapshot.velocity.z) /
            1000.0;
        ImGui::Text("speed: %.2f m/s", speed_m_s);
        ImGui::Text("energy: %d / %d", snapshot.energy, fpsz::kEnergyMax);
        ImGui::ProgressBar(static_cast<float>(snapshot.energy) / fpsz::kEnergyMax, ImVec2(-1, 0));
        ImGui::Text("grounded=%d jetting=%d", snapshot.grounded, snapshot.jetting);
        if (app_mode == AppMode::kBirdsEyeSelectSpawn) {
            ImGui::TextColored(ImVec4(1, 1, 0, 1), "Click a spawn point on the map.");
        } else if (app_mode == AppMode::kBirdsEyeSelectDirection) {
            ImGui::TextColored(ImVec4(1, 1, 0, 1), "Click to set the slice direction.");
        }
        ImGui::End();

        if (app_mode == AppMode::kPlaying) {
            fpsz::DrawDebugVectors(camera, active_slice, snapshot);
        }

        ImGui::Render();

        SDL_SetRenderDrawColor(renderer, 20, 20, 30, 255);
        SDL_RenderClear(renderer);

        if (app_mode == AppMode::kPlaying) {
            fpsz::DrawGround(renderer, camera, map, active_slice, kWindowWidth, kWindowHeight);
            fpsz::DrawTrail(renderer, camera, active_slice, trail, snapshot.timestamp_ns);
            fpsz::DrawPlayer(renderer, camera, active_slice, snapshot);
        } else {
            float mouse_x = 0.0f;
            float mouse_y = 0.0f;
            SDL_GetMouseState(&mouse_x, &mouse_y);
            const fpsz::Vec3d* spawn_marker =
                app_mode == AppMode::kBirdsEyeSelectDirection ? &pending_spawn_point : nullptr;
            fpsz::DrawBirdsEyeView(renderer, birds_eye_camera, map, spawn_marker, mouse_x, mouse_y);
        }

        ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), renderer);
        SDL_RenderPresent(renderer);

        const auto frame_elapsed = std::chrono::steady_clock::now() - frame_start;
        if (frame_elapsed < kMinFrameDuration) {
            std::this_thread::sleep_for(kMinFrameDuration - frame_elapsed);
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
