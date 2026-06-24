#include <SDL3/SDL.h>
#include <imgui.h>
#include <imgui_impl_sdl3.h>
#include <imgui_impl_sdlrenderer3.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <exception>
#include <map>
#include <thread>
#include <vector>

#include "src/fpsz/input/input_sampler.hpp"
#include "src/fpsz/physics/collision.hpp"
#include "src/fpsz/physics/constants.hpp"
#include "src/fpsz/physics/physics_world.hpp"
#include "src/fpsz/physics/projectile.hpp"
#include "src/fpsz/physics/state.hpp"
#include "src/fpsz/render/renderer.hpp"
#include "src/fpsz/sync/snapshot_buffer.hpp"
#include "src/fpsz/util/stopwatch.hpp"
#include "src/fpsz/world/map_data.hpp"

namespace {

constexpr int k_window_width = 1280;
constexpr int k_window_height = 720;
constexpr std::int64_t k_tick_ns = 10'000'000;  // 100 Hz

// Render-rate cap (independent of physics, which stays fixed at 100 Hz):
// a quality-of-life limit so the render loop doesn't needlessly spin at
// however many thousand FPS the GPU/CPU allow.
constexpr double k_max_render_fps = 240.0;
constexpr std::chrono::duration<double> k_min_frame_duration{1.0 / k_max_render_fps};

// Flying-start spawn height above whatever the ground is at the chosen
// point, both at startup and on every respawn.
constexpr double k_spawn_height_above_ground_mm = 10000.0;  // 10m

// Relative to the process's working directory: run from the repo root
// (e.g. via the ./play symlink), same as the map generator's output path.
constexpr char k_map_path[] = "maps/rolling_hills_800x800.fpsmap";

enum class AppMode {
    k_playing,
    k_birds_eye_select_spawn,      // bird's-eye view shown, waiting for the first click
    k_birds_eye_select_direction,  // spawn point chosen, waiting for the second click
};

// Sent from the main thread to the physics thread to reset its state and
// reorient the playable slice. request_id is bumped on every new request
// so the physics thread can tell "a new respawn happened" apart from
// "the buffer still holds the last one" (SnapshotBuffer::read() always
// returns *something*).
struct RespawnRequest {
    std::uint64_t m_request_id = 0;
    fpsz::PlayerState m_initial_state;
    fpsz::Slice m_slice;
};

// Sent from the main thread to the physics thread on each projectile
// launch (left-click while playing) -- same request_id dirty-check
// pattern as RespawnRequest. Position/velocity are computed on the main
// thread (it already has the camera/mouse state needed to aim), then
// just carried into the physics thread's own body list.
struct ProjectileSpawnRequest {
    std::uint64_t m_request_id = 0;
    fpsz::Vec3i m_position;
    fpsz::Vec3iVel m_velocity;
};

// Per-tick wall-clock cost of each phase of the physics tick, published
// for the HUD. The current ball-vs-ball/ball-vs-ego collision check is a
// brute-force O(n^2)-ish sweep over every pair (see collision.hpp's doc
// comment on the lack of a broad phase yet) -- fine at the handful of
// projectiles this PoC has been tested with, but watch
// m_collision_resolve_us specifically as that count grows; see also
// CollisionPerformanceTest (collision_performance_test.cc) for a direct
// measurement at a stated future scale (64 capsules, 1024 projectiles).
struct PhysicsTickTiming {
    std::int64_t m_ego_step_us = 0;
    std::int64_t m_projectiles_step_us = 0;
    std::int64_t m_collision_resolve_us = 0;
    std::int64_t m_total_us = 0;
    int m_projectile_count = 0;
};

// Safety margin below the real 10ms (100Hz) tick period: warn once this
// much of the budget is used, so there's still headroom for scheduling
// jitter before a tick actually overruns and the physics thread falls
// behind.
constexpr double k_tick_budget_warn_fraction = 0.5;
constexpr std::int64_t k_tick_budget_warn_us = static_cast<std::int64_t>(
    fpsz::k_physics_tick_seconds * 1'000'000.0 * k_tick_budget_warn_fraction);
// Rate-limits the warning print itself -- a sustained overrun should
// still be visible, just not flooding stderr once per tick (100/s).
constexpr std::int64_t k_tick_budget_warn_interval_ns = 1'000'000'000;  // 1s

fpsz::PlayerState makeSpawnState(const fpsz::GameMap& map, double spawn_x, double spawn_y) {
    const fpsz::GroundSample ground = fpsz::sampleGround(map, spawn_x, spawn_y);
    fpsz::PlayerState state;
    state.m_position = fpsz::Vec3i{static_cast<fpsz::Millimeters>(std::llround(spawn_x)),
                                   static_cast<fpsz::Millimeters>(std::llround(spawn_y)),
                                   static_cast<fpsz::Millimeters>(std::llround(
                                       ground.m_height_mm + k_spawn_height_above_ground_mm))};
    return state;
}

void runPhysicsThread(std::stop_token stop_token,
                      fpsz::SnapshotBuffer<fpsz::PlayerInputState>* input_buffer,
                      fpsz::SnapshotBuffer<fpsz::PlayerState>* state_buffer,
                      fpsz::SnapshotBuffer<RespawnRequest>* respawn_buffer,
                      fpsz::SnapshotBuffer<ProjectileSpawnRequest>* projectile_spawn_buffer,
                      fpsz::SnapshotBuffer<std::vector<fpsz::ProjectileState>>* projectile_buffer,
                      fpsz::SnapshotBuffer<PhysicsTickTiming>* timing_buffer,
                      const fpsz::GameMap* map, fpsz::PlayerState initial_state,
                      fpsz::Slice initial_slice) {
    fpsz::PlayerState state = initial_state;
    fpsz::Slice slice = initial_slice;
    std::uint64_t last_processed_request_id = 0;
    std::uint64_t last_processed_projectile_request_id = 0;
    std::vector<fpsz::ProjectileState> projectiles;
    state_buffer->publish(state);

    auto next_tick = std::chrono::steady_clock::now();
    auto last_warn_time = std::chrono::steady_clock::now() - std::chrono::seconds(60);
    while (!stop_token.stop_requested()) {
        const RespawnRequest respawn = respawn_buffer->read();
        if (respawn.m_request_id != last_processed_request_id) {
            state = respawn.m_initial_state;
            slice = respawn.m_slice;
            last_processed_request_id = respawn.m_request_id;
            projectiles.clear();
            state_buffer->publish(state);
        }

        const ProjectileSpawnRequest spawn = projectile_spawn_buffer->read();
        if (spawn.m_request_id != last_processed_projectile_request_id) {
            fpsz::ProjectileState projectile;
            projectile.m_id = spawn.m_request_id;
            projectile.m_spawn_timestamp_ns = state.m_timestamp_ns;
            projectile.m_position = spawn.m_position;
            projectile.m_velocity = spawn.m_velocity;
            projectiles.push_back(projectile);
            last_processed_projectile_request_id = spawn.m_request_id;
        }

        const fpsz::PlayerState state_prev = state;

        fpsz::Stopwatch tick_timer;
        fpsz::Stopwatch phase_timer;

        const fpsz::PlayerInputState input = input_buffer->read();
        state = fpsz::step(state, input, *map, slice);
        const std::int64_t ego_step_us = phase_timer.elapsedMicros();

        phase_timer.start();
        for (fpsz::ProjectileState& projectile : projectiles) {
            projectile = fpsz::stepProjectile(projectile, *map, slice);
        }
        const std::int64_t projectiles_step_us = phase_timer.elapsedMicros();

        phase_timer.start();
        fpsz::resolveProjectileCollisions(&state, state_prev, &projectiles);
        const std::int64_t collision_resolve_us = phase_timer.elapsedMicros();

        std::erase_if(projectiles, [&](const fpsz::ProjectileState& p) {
            return fpsz::isProjectileExpired(p, state.m_timestamp_ns);
        });

        PhysicsTickTiming timing;
        timing.m_ego_step_us = ego_step_us;
        timing.m_projectiles_step_us = projectiles_step_us;
        timing.m_collision_resolve_us = collision_resolve_us;
        timing.m_total_us = tick_timer.elapsedMicros();
        timing.m_projectile_count = static_cast<int>(projectiles.size());
        timing_buffer->publish(timing);

        // Safeguard: this is the literal "would we run into trouble"
        // check -- if a single tick is already eating more than half
        // its 10ms budget, that's worth knowing about immediately,
        // rate-limited so a sustained overrun doesn't flood stderr.
        const auto now = std::chrono::steady_clock::now();
        if (timing.m_total_us > k_tick_budget_warn_us &&
            now - last_warn_time >= std::chrono::nanoseconds(k_tick_budget_warn_interval_ns)) {
            std::fprintf(stderr,
                         "[physics] tick took %lldus (budget warning at %lldus of %lldus/tick) "
                         "with %d projectiles -- step=%lldus projectiles=%lldus "
                         "collisions=%lldus\n",
                         static_cast<long long>(timing.m_total_us),
                         static_cast<long long>(k_tick_budget_warn_us),
                         static_cast<long long>(fpsz::k_physics_tick_seconds * 1'000'000.0),
                         timing.m_projectile_count, static_cast<long long>(ego_step_us),
                         static_cast<long long>(projectiles_step_us),
                         static_cast<long long>(collision_resolve_us));
            last_warn_time = now;
        }

        state_buffer->publish(state);
        projectile_buffer->publish(projectiles);

        next_tick += std::chrono::nanoseconds(k_tick_ns);
        std::this_thread::sleep_until(next_tick);
    }
}

}  // namespace

int main() {
    fpsz::GameMap map;
    try {
        map = fpsz::loadMap(k_map_path);
    } catch (const std::exception& e) {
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
    const fpsz::BirdsEyeCamera birds_eye_camera =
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
    const fpsz::PlayerState initial_state = makeSpawnState(map, 0.0, 0.0);

    fpsz::SnapshotBuffer<fpsz::PlayerInputState> input_buffer;
    fpsz::SnapshotBuffer<fpsz::PlayerState> state_buffer;
    fpsz::SnapshotBuffer<RespawnRequest> respawn_buffer;
    fpsz::SnapshotBuffer<ProjectileSpawnRequest> projectile_spawn_buffer;
    fpsz::SnapshotBuffer<std::vector<fpsz::ProjectileState>> projectile_buffer;
    fpsz::SnapshotBuffer<PhysicsTickTiming> timing_buffer;
    std::jthread physics_thread(runPhysicsThread, &input_buffer, &state_buffer, &respawn_buffer,
                                &projectile_spawn_buffer, &projectile_buffer, &timing_buffer, &map,
                                initial_state, active_slice);

    int frame_count = 0;
    double fps = 0.0;
    auto fps_window_start = std::chrono::steady_clock::now();
    const auto start_time = std::chrono::steady_clock::now();

    std::vector<fpsz::TrailEntry> trail;
    std::int64_t last_trail_tick_ns = -1;
    constexpr std::int64_t k_trail_lifetime_ns = 1'000'000'000;  // 1 second

    // One trail per live projectile, keyed by ProjectileState::id so
    // entries accumulate correctly across frames even as other
    // projectiles spawn/expire and shift the snapshot vector's indices.
    // A trail is only erased once it has no entries left of its own
    // (i.e. it's allowed to fade out for up to kTrailLifetimeNs even
    // after its ball has despawned), not the instant the ball is gone.
    std::map<std::uint64_t, std::vector<fpsz::TrailEntry>> projectile_trails;
    std::int64_t last_projectile_trail_tick_ns = -1;

    AppMode app_mode = AppMode::k_playing;
    fpsz::Vec3d pending_spawn_point{0.0, 0.0, 0.0};
    std::uint64_t next_respawn_request_id = 1;
    std::uint64_t next_projectile_spawn_request_id = 1;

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
                app_mode = AppMode::k_birds_eye_select_spawn;
            }
            if (event.type == SDL_EVENT_MOUSE_WHEEL) {
                const float wheel_y = event.wheel.direction == SDL_MOUSEWHEEL_FLIPPED
                                          ? -event.wheel.y
                                          : event.wheel.y;
                fpsz::applyZoom(&camera, wheel_y, min_pixels_per_mm);
            }
            if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
                if (event.button.button == SDL_BUTTON_RIGHT && app_mode != AppMode::k_playing) {
                    app_mode = AppMode::k_playing;  // cancel the bird's-eye selection
                } else if (event.button.button == SDL_BUTTON_LEFT) {
                    if (app_mode == AppMode::k_birds_eye_select_spawn) {
                        pending_spawn_point = fpsz::birdsEyeScreenToWorld(
                            birds_eye_camera, event.button.x, event.button.y);
                        app_mode = AppMode::k_birds_eye_select_direction;
                    } else if (app_mode == AppMode::k_birds_eye_select_direction) {
                        const fpsz::Vec3d second_point = fpsz::birdsEyeScreenToWorld(
                            birds_eye_camera, event.button.x, event.button.y);
                        fpsz::Vec3d direction = second_point - pending_spawn_point;
                        direction.m_z = 0.0;
                        const double dir_len = std::sqrt(fpsz::dot(direction, direction));
                        direction = dir_len > 1e-6 ? direction * (1.0 / dir_len)
                                                   : fpsz::Vec3d{1.0, 0.0, 0.0};

                        active_slice = fpsz::Slice{pending_spawn_point, direction};
                        min_pixels_per_mm = fpsz::minPixelsPerMm(map, active_slice, k_window_width);
                        camera.m_pixels_per_mm =
                            std::min(camera.m_pixels_per_mm, fpsz::k_max_pixels_per_mm);
                        camera.m_pixels_per_mm =
                            std::max(camera.m_pixels_per_mm, min_pixels_per_mm);

                        RespawnRequest respawn;
                        respawn.m_request_id = next_respawn_request_id++;
                        respawn.m_initial_state =
                            makeSpawnState(map, pending_spawn_point.m_x, pending_spawn_point.m_y);
                        respawn.m_slice = active_slice;
                        respawn_buffer.publish(respawn);

                        trail.clear();
                        last_trail_tick_ns = -1;
                        projectile_trails.clear();
                        last_projectile_trail_tick_ns = -1;
                        app_mode = AppMode::k_playing;
                    } else if (app_mode == AppMode::k_playing) {
                        const fpsz::PlayerState ego = state_buffer.read();
                        const fpsz::Vec3d ego_position{static_cast<double>(ego.m_position.m_x),
                                                       static_cast<double>(ego.m_position.m_y),
                                                       static_cast<double>(ego.m_position.m_z)};
                        const fpsz::Vec3d ego_capsule_center =
                            ego_position + fpsz::Vec3d{0.0, 0.0, fpsz::k_ego_height_mm * 0.5};
                        // The capsule's central axis endpoints (inset from
                        // the visual top/bottom by the radius -- matches
                        // capsuleBottom/capsuleTop in projectile.cpp and
                        // DrawCapsule's geometry).
                        const fpsz::Vec3d ego_capsule_bottom =
                            ego_position + fpsz::Vec3d{0.0, 0.0, fpsz::k_ego_radius_mm};
                        const fpsz::Vec3d ego_capsule_top =
                            ego_position +
                            fpsz::Vec3d{0.0, 0.0, fpsz::k_ego_height_mm - fpsz::k_ego_radius_mm};
                        const fpsz::Vec3d mouse_world = fpsz::screenToWorld(
                            camera, active_slice, event.button.x, event.button.y);
                        fpsz::Vec3d direction = mouse_world - ego_capsule_center;
                        const double dir_len = std::sqrt(fpsz::dot(direction, direction));
                        direction =
                            dir_len > 1e-6 ? direction * (1.0 / dir_len) : active_slice.m_direction;
                        const fpsz::Vec3d launch_velocity =
                            fpsz::Vec3d{static_cast<double>(ego.m_velocity.m_x),
                                        static_cast<double>(ego.m_velocity.m_y),
                                        static_cast<double>(ego.m_velocity.m_z)} +
                            direction * fpsz::k_projectile_launch_speed_mm_per_second;
                        // Spawn just clear of the capsule's own surface in
                        // the firing direction, not at its center -- so the
                        // ball doesn't start out already overlapping (and
                        // immediately self-colliding with) the ego. The
                        // capsule's surface isn't a fixed radius from its
                        // center (unlike a sphere), so this has to account
                        // for the cylindrical body vs. the rounded caps,
                        // particularly when firing steeply up/down. The
                        // combined radius (ego + ball + clearance margin) is
                        // passed straight into the ray cast rather than
                        // pushed out afterward along `direction` -- near the
                        // caps, `direction` generally isn't the true local
                        // surface normal, so pushing further along it can
                        // undershoot the intended clearance (verified by the
                        // SpawnClearanceSurvivesIntegerRoundingForAnyDirection
                        // regression test in collision_test.cc); baking it
                        // into the radius keeps the result exactly that
                        // distance from the capsule's axis, by construction.
                        const fpsz::Vec3d spawn_position = fpsz::capsuleSurfacePointFromCenter(
                            ego_capsule_bottom, ego_capsule_top,
                            fpsz::k_ego_radius_mm + fpsz::k_projectile_radius_mm +
                                fpsz::k_projectile_spawn_clearance_mm,
                            direction);

                        ProjectileSpawnRequest spawn;
                        spawn.m_request_id = next_projectile_spawn_request_id++;
                        spawn.m_position = fpsz::Vec3i{
                            static_cast<fpsz::Millimeters>(std::llround(spawn_position.m_x)),
                            static_cast<fpsz::Millimeters>(std::llround(spawn_position.m_y)),
                            static_cast<fpsz::Millimeters>(std::llround(spawn_position.m_z))};
                        spawn.m_velocity = fpsz::Vec3iVel{static_cast<fpsz::MillimetersPerSecond>(
                                                              std::llround(launch_velocity.m_x)),
                                                          static_cast<fpsz::MillimetersPerSecond>(
                                                              std::llround(launch_velocity.m_y)),
                                                          static_cast<fpsz::MillimetersPerSecond>(
                                                              std::llround(launch_velocity.m_z))};
                        projectile_spawn_buffer.publish(spawn);
                    }
                }
            }
        }

        const std::int64_t now_ns = std::chrono::duration_cast<std::chrono::nanoseconds>(
                                        std::chrono::steady_clock::now() - start_time)
                                        .count();
        const fpsz::PlayerInputState input = fpsz::sampleInput(now_ns);
        input_buffer.publish(input);

        const fpsz::PlayerState snapshot = state_buffer.read();
        const std::vector<fpsz::ProjectileState> projectiles = projectile_buffer.read();
        const PhysicsTickTiming timing = timing_buffer.read();
        const double slice_coord =
            fpsz::sliceCoordinate(active_slice, static_cast<double>(snapshot.m_position.m_x),
                                  static_cast<double>(snapshot.m_position.m_y));
        fpsz::followCamera(&camera, slice_coord, static_cast<double>(snapshot.m_position.m_z), map,
                           active_slice, k_window_width, k_window_height);

        if (snapshot.m_timestamp_ns != last_trail_tick_ns) {
            trail.push_back(fpsz::TrailEntry{snapshot.m_timestamp_ns, snapshot.m_position});
            last_trail_tick_ns = snapshot.m_timestamp_ns;
        }
        while (!trail.empty() &&
               snapshot.m_timestamp_ns - trail.front().m_timestamp_ns >= k_trail_lifetime_ns) {
            trail.erase(trail.begin());
        }

        if (snapshot.m_timestamp_ns != last_projectile_trail_tick_ns) {
            for (const fpsz::ProjectileState& projectile : projectiles) {
                projectile_trails[projectile.m_id].push_back(
                    fpsz::TrailEntry{snapshot.m_timestamp_ns, projectile.m_position});
            }
            last_projectile_trail_tick_ns = snapshot.m_timestamp_ns;
        }
        for (auto it = projectile_trails.begin(); it != projectile_trails.end();) {
            std::vector<fpsz::TrailEntry>& entries = it->second;
            while (!entries.empty() && snapshot.m_timestamp_ns - entries.front().m_timestamp_ns >=
                                           k_trail_lifetime_ns) {
                entries.erase(entries.begin());
            }
            if (entries.empty()) {
                it = projectile_trails.erase(it);
            } else {
                ++it;
            }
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

        const double speed_m_s =
            std::sqrt(static_cast<double>(snapshot.m_velocity.m_x) * snapshot.m_velocity.m_x +
                      static_cast<double>(snapshot.m_velocity.m_y) * snapshot.m_velocity.m_y +
                      static_cast<double>(snapshot.m_velocity.m_z) * snapshot.m_velocity.m_z) /
            1000.0;

        ImGui::Begin("Player Debug", nullptr, ImGuiWindowFlags_AlwaysAutoResize);
        if (ImGui::BeginTabBar("PlayerDebugTabs")) {
            if (ImGui::BeginTabItem("Player")) {
                // "position: " and "velocity: " are both 10 characters,
                // and each value field is a fixed width -- with the
                // default (monospace) ImGui font, this keeps the x/y/z
                // columns lined up between the two rows.
                ImGui::Text("position: x=%7lld y=%7lld z=%7lld mm",
                            static_cast<long long>(snapshot.m_position.m_x),
                            static_cast<long long>(snapshot.m_position.m_y),
                            static_cast<long long>(snapshot.m_position.m_z));
                ImGui::Text("velocity: x=%7lld y=%7lld z=%7lld mm/s",
                            static_cast<long long>(snapshot.m_velocity.m_x),
                            static_cast<long long>(snapshot.m_velocity.m_y),
                            static_cast<long long>(snapshot.m_velocity.m_z));
                ImGui::Text("grounded=%d jetting=%d", snapshot.m_grounded, snapshot.m_jetting);
                if (app_mode == AppMode::k_birds_eye_select_spawn) {
                    ImGui::TextColored(ImVec4(1, 1, 0, 1), "Click a spawn point on the map.");
                } else if (app_mode == AppMode::k_birds_eye_select_direction) {
                    ImGui::TextColored(ImVec4(1, 1, 0, 1), "Click to set the slice direction.");
                }
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Timing")) {
                ImGui::Text("render fps: %.1f (physics fixed at 100 Hz)", fps);
                ImGui::Text("projectiles: %d", static_cast<int>(projectiles.size()));
                // Fixed-width label + fixed-width right-justified value:
                // the "us" suffix stays at the same column regardless of
                // how many digits the value grows to (up to 6 -- 999999us
                // is far beyond any tick time worth still aligning for).
                ImGui::Text("%-18s%6lld us",
                            "ego step:", static_cast<long long>(timing.m_ego_step_us));
                ImGui::Text("%-18s%6lld us", "projectiles step:",
                            static_cast<long long>(timing.m_projectiles_step_us));
                ImGui::Text("%-18s%6lld us",
                            "collisions:", static_cast<long long>(timing.m_collision_resolve_us));
                ImGui::Text("%-18s%6lld us", "total:", static_cast<long long>(timing.m_total_us));
                if (timing.m_total_us > k_tick_budget_warn_us) {
                    ImGui::TextColored(ImVec4(1, 0.4f, 0.2f, 1),
                                       "warning: over %.0f%% of the 10ms tick budget",
                                       k_tick_budget_warn_fraction * 100.0);
                }
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Controls")) {
                ImGui::Text(
                    "A/D move, Ctrl jump, Space ski, W/RMB jet (dir + 2x tap = dash), wheel "
                    "zoom");
                ImGui::Text(
                    "K: respawn (bird's-eye click spawn, click direction; right-click "
                    "cancels)");
                ImGui::Text("LMB: fire a projectile toward the mouse cursor");
                ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
        }
        ImGui::End();

        // Hosts simple status bars/readouts as a group -- currently just
        // energy, more to follow (e.g. HP) as they're added.
        ImGui::Begin("HUD");
        ImGui::Text("%d / %d", snapshot.m_energy, fpsz::k_energy_max);
        ImGui::ProgressBar(static_cast<float>(snapshot.m_energy) / fpsz::k_energy_max,
                           ImVec2(-1, 0));
        ImGui::End();

        // A fixed-position overlay gauge (not a free-floating debug
        // window): pinned to the right edge, vertically centered, no
        // title bar/border/resize/move, so it reads as part of the HUD
        // rather than another draggable panel.
        constexpr float k_speed_bar_width = 28.0f;
        constexpr float k_speed_bar_height = 200.0f;
        constexpr float k_speed_bar_margin_right = 24.0f;
        const float speed_window_padding = ImGui::GetStyle().WindowPadding.x;
        const float speed_content_height =
            ImGui::GetTextLineHeightWithSpacing() + k_speed_bar_height;
        ImGui::SetNextWindowPos(
            ImVec2(static_cast<float>(k_window_width) - k_speed_bar_margin_right -
                       k_speed_bar_width - speed_window_padding,
                   static_cast<float>(k_window_height) * 0.5f - speed_content_height * 0.5f -
                       speed_window_padding),
            ImGuiCond_Always);
        ImGui::SetNextWindowBgAlpha(0.35f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
        ImGui::Begin("Speed", nullptr,
                     ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                         ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse |
                         ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollbar);
        ImGui::Text("%.2f m/s", speed_m_s);
        // The bar's fill fraction is scaled in kph (max 360) -- a unit
        // switch for the bar's visual scale only; the text above stays
        // in m/s.
        constexpr double k_speed_bar_max_kph = 360.0;
        const double speed_kph = speed_m_s * 3.6;
        const float speed_fraction =
            static_cast<float>(std::clamp(speed_kph / k_speed_bar_max_kph, 0.0, 1.0));
        const ImVec2 bar_origin = ImGui::GetCursorScreenPos();
        const ImVec2 bar_end{bar_origin.x + k_speed_bar_width, bar_origin.y + k_speed_bar_height};
        ImDrawList* speed_draw_list = ImGui::GetWindowDrawList();
        speed_draw_list->AddRectFilled(bar_origin, bar_end, IM_COL32(40, 40, 40, 200));
        const float fill_height = k_speed_bar_height * speed_fraction;
        speed_draw_list->AddRectFilled(ImVec2(bar_origin.x, bar_end.y - fill_height), bar_end,
                                       IM_COL32(80, 180, 255, 255));
        speed_draw_list->AddRect(bar_origin, bar_end, IM_COL32(200, 200, 200, 255));
        ImGui::Dummy(ImVec2(k_speed_bar_width, k_speed_bar_height));
        ImGui::End();
        ImGui::PopStyleVar();

        if (app_mode == AppMode::k_playing) {
            fpsz::drawDebugVectors(camera, active_slice, snapshot);
        }

        ImGui::Render();

        SDL_SetRenderDrawColor(renderer, 20, 20, 30, 255);
        SDL_RenderClear(renderer);

        if (app_mode == AppMode::k_playing) {
            fpsz::drawGround(renderer, camera, map, active_slice, k_window_width, k_window_height);
            fpsz::drawTrail(renderer, camera, active_slice, trail, snapshot.m_timestamp_ns);
            fpsz::drawPlayer(renderer, camera, active_slice, snapshot);
            for (const auto& [id, entries] : projectile_trails) {
                fpsz::drawProjectileTrail(renderer, camera, active_slice, entries,
                                          snapshot.m_timestamp_ns);
            }
            fpsz::drawProjectiles(renderer, camera, active_slice, projectiles);
        } else {
            float mouse_x = 0.0f;
            float mouse_y = 0.0f;
            SDL_GetMouseState(&mouse_x, &mouse_y);
            const fpsz::Vec3d* spawn_marker =
                app_mode == AppMode::k_birds_eye_select_direction ? &pending_spawn_point : nullptr;
            fpsz::drawBirdsEyeView(renderer, birds_eye_camera, map, spawn_marker, mouse_x, mouse_y);
        }

        ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), renderer);
        SDL_RenderPresent(renderer);

        const auto frame_elapsed = std::chrono::steady_clock::now() - frame_start;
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
