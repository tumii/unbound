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
#include "src/fpsz/physics/explosion.hpp"
#include "src/fpsz/physics/physics_world.hpp"
#include "src/fpsz/physics/projectile.hpp"
#include "src/fpsz/physics/state.hpp"
#include "src/fpsz/physics/suit.hpp"
#include "src/fpsz/physics/weapon.hpp"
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

// Extra clearance beyond the exact tangent point when spawning a
// projectile just outside the ego's capsule (see
// capsuleSurfacePointFromCenter in collision.hpp). Without this, the
// spawn position is mathematically exact (zero gap) but gets rounded to
// the nearest integer millimeter for storage, which can tip it into a
// sub-millimeter overlap depending on the firing angle -- and that
// overlap gets caught as a hit_t~=0 collision on the projectile's very
// first tick, snapping its position back near the spawn point instead
// of letting it travel. This is about the gap between two *different*
// entities' shapes at spawn time, not an intrinsic property of either
// one, so it lives here rather than as a TestBall/suit accessor.
constexpr double k_projectile_spawn_clearance_mm = 20.0;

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
    std::uint64_t request_id = 0;
    fpsz::PlayerState initial_state;
    fpsz::Slice slice;
};

// Sent from the main thread to the physics thread on each projectile
// launch (left-click, or held for an automatic weapon, while playing) --
// same request_id dirty-check pattern as RespawnRequest. Position/
// velocity are computed on the main thread (it already has the camera/
// mouse state needed to aim), then just carried into the physics
// thread's own body list.
struct ProjectileSpawnRequest {
    std::uint64_t request_id = 0;
    fpsz::Vec3i position;
    fpsz::Vec3iVel velocity;
    fpsz::WeaponType kind = fpsz::WeaponType::k_test_ball;
};

// Visual fade window for a rendered explosion burst -- also bounds how
// long the physics thread retains a finished explosion before pruning
// it (the one-shot force has already been applied; this is purely how
// long the *visual* needs to keep being published for the render thread
// to fade it out smoothly across several frames).
constexpr std::int64_t k_explosion_visual_lifetime_ns = 350'000'000;  // 350ms

// Per-tick wall-clock cost of each phase of the physics tick, published
// for the HUD. The current ball-vs-ball/ball-vs-ego collision check is a
// brute-force O(n^2)-ish sweep over every pair (see collision.hpp's doc
// comment on the lack of a broad phase yet) -- fine at the handful of
// projectiles this PoC has been tested with, but watch
// collision_resolve_us specifically as that count grows; see also
// CollisionPerformanceTest (collision_performance_test.cc) for a direct
// measurement at a stated future scale (64 capsules, 1024 projectiles).
struct PhysicsTickTiming {
    std::int64_t ego_step_us = 0;
    std::int64_t projectiles_step_us = 0;
    std::int64_t collision_resolve_us = 0;
    std::int64_t total_us = 0;
    int projectile_count = 0;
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

fpsz::PlayerState makeSpawnState(fpsz::GameMap const& map, double spawn_x, double spawn_y,
                                 fpsz::SuitType suit_type) {
    fpsz::GroundSample const ground = fpsz::sampleGround(map, spawn_x, spawn_y);
    fpsz::PlayerState state;
    state.position = fpsz::Vec3i{static_cast<fpsz::Millimeters>(std::llround(spawn_x)),
                                 static_cast<fpsz::Millimeters>(std::llround(spawn_y)),
                                 static_cast<fpsz::Millimeters>(std::llround(
                                     ground.height_mm + k_spawn_height_above_ground_mm))};
    state.suit_type = suit_type;
    state.energy = fpsz::energyMaxForSuit(suit_type);
    return state;
}

void runPhysicsThread(std::stop_token stop_token,
                      fpsz::SnapshotBuffer<fpsz::PlayerInputState>* input_buffer,
                      fpsz::SnapshotBuffer<fpsz::PlayerState>* state_buffer,
                      fpsz::SnapshotBuffer<RespawnRequest>* respawn_buffer,
                      fpsz::SnapshotBuffer<ProjectileSpawnRequest>* projectile_spawn_buffer,
                      fpsz::SnapshotBuffer<std::vector<fpsz::ProjectileState>>* projectile_buffer,
                      fpsz::SnapshotBuffer<std::vector<fpsz::Explosion>>* explosion_buffer,
                      fpsz::SnapshotBuffer<PhysicsTickTiming>* timing_buffer,
                      fpsz::GameMap const* map, fpsz::PlayerState initial_state,
                      fpsz::Slice initial_slice) {
    fpsz::PlayerState state = initial_state;
    fpsz::Slice slice = initial_slice;
    fpsz::SuitType current_suit_type = initial_state.suit_type;
    std::uint64_t last_processed_request_id = 0;
    std::uint64_t last_processed_projectile_request_id = 0;
    std::vector<fpsz::ProjectileState> projectiles;
    std::vector<fpsz::Explosion> explosions;
    state_buffer->publish(state);

    auto next_tick = std::chrono::steady_clock::now();
    auto last_warn_time = std::chrono::steady_clock::now() - std::chrono::seconds(60);
    while (!stop_token.stop_requested()) {
        RespawnRequest const respawn = respawn_buffer->read();
        if (respawn.request_id != last_processed_request_id) {
            state = respawn.initial_state;
            slice = respawn.slice;
            current_suit_type = state.suit_type;
            last_processed_request_id = respawn.request_id;
            projectiles.clear();
            explosions.clear();
            state_buffer->publish(state);
        }

        ProjectileSpawnRequest const spawn = projectile_spawn_buffer->read();
        if (spawn.request_id != last_processed_projectile_request_id) {
            fpsz::ProjectileState projectile;
            projectile.id = spawn.request_id;
            projectile.spawn_timestamp_ns = state.timestamp_ns;
            projectile.position = spawn.position;
            projectile.velocity = spawn.velocity;
            projectile.kind = spawn.kind;
            projectiles.push_back(projectile);
            last_processed_projectile_request_id = spawn.request_id;
        }

        fpsz::PlayerState const state_prev = state;

        fpsz::Stopwatch tick_timer;
        fpsz::Stopwatch phase_timer;

        // Value-based dispatch to the right monomorphic step<Suit>
        // instantiation for the runtime-chosen suit -- not virtual
        // dispatch (no vtable), per this project's CRTP PhysicsEntity
        // convention (entity.hpp/suit.hpp).
        fpsz::PlayerInputState const input = input_buffer->read();
        switch (current_suit_type) {
            case fpsz::SuitType::k_light:
                state = fpsz::step(state, input, *map, fpsz::LightSuit{}, slice);
                break;
            case fpsz::SuitType::k_medium:
                state = fpsz::step(state, input, *map, fpsz::MediumSuit{}, slice);
                break;
            case fpsz::SuitType::k_heavy:
                state = fpsz::step(state, input, *map, fpsz::HeavySuit{}, slice);
                break;
        }
        std::int64_t const ego_step_us = phase_timer.elapsedMicros();

        phase_timer.start();
        // Not templated on a Projectile type (unlike step()'s Suit) --
        // projectile.kind selects the right weapon.hpp entity's
        // properties via a runtime switch internally, since this vector
        // can hold a live mix of every WeaponType at once. See
        // projectile.hpp's doc comment.
        for (fpsz::ProjectileState& projectile : projectiles) {
            projectile = fpsz::stepProjectile(projectile, *map, state.timestamp_ns, slice);
        }
        std::int64_t const projectiles_step_us = phase_timer.elapsedMicros();

        phase_timer.start();
        switch (current_suit_type) {
            case fpsz::SuitType::k_light:
                fpsz::resolveProjectileCollisions(&state, state_prev, fpsz::LightSuit{},
                                                  state.timestamp_ns, &projectiles);
                break;
            case fpsz::SuitType::k_medium:
                fpsz::resolveProjectileCollisions(&state, state_prev, fpsz::MediumSuit{},
                                                  state.timestamp_ns, &projectiles);
                break;
            case fpsz::SuitType::k_heavy:
                fpsz::resolveProjectileCollisions(&state, state_prev, fpsz::HeavySuit{},
                                                  state.timestamp_ns, &projectiles);
                break;
        }
        std::int64_t const collision_resolve_us = phase_timer.elapsedMicros();

        // Any projectile flagged for despawn this tick (an impact a
        // non-bouncing weapon doesn't survive, or a grenade's hard
        // fuse/proximity trigger) -- spawn its Explosion (if its kind
        // has one) and apply the one-shot blast force before erasing it.
        for (fpsz::ProjectileState const& p : projectiles) {
            if (!p.should_despawn) continue;
            fpsz::WeaponExplosionProperties const explosion_props =
                fpsz::explosionPropertiesForWeapon(p.kind);
            if (!explosion_props.has_explosion) continue;

            fpsz::Explosion explosion;
            explosion.position = p.position;
            explosion.radius_mm = explosion_props.explosion_radius_mm;
            explosion.source_weapon = p.kind;
            explosion.spawn_timestamp_ns = state.timestamp_ns;

            switch (current_suit_type) {
                case fpsz::SuitType::k_light:
                    fpsz::applyExplosionForce(explosion, explosion_props.explosion_peak_impulse,
                                              &state, fpsz::LightSuit{}, &projectiles);
                    break;
                case fpsz::SuitType::k_medium:
                    fpsz::applyExplosionForce(explosion, explosion_props.explosion_peak_impulse,
                                              &state, fpsz::MediumSuit{}, &projectiles);
                    break;
                case fpsz::SuitType::k_heavy:
                    fpsz::applyExplosionForce(explosion, explosion_props.explosion_peak_impulse,
                                              &state, fpsz::HeavySuit{}, &projectiles);
                    break;
            }
            explosions.push_back(explosion);
        }
        std::erase_if(explosions, [&](fpsz::Explosion const& e) {
            return state.timestamp_ns - e.spawn_timestamp_ns >= k_explosion_visual_lifetime_ns;
        });

        std::erase_if(projectiles, [&](fpsz::ProjectileState const& p) {
            return p.should_despawn || fpsz::isProjectileExpired(p, state.timestamp_ns);
        });

        PhysicsTickTiming timing;
        timing.ego_step_us = ego_step_us;
        timing.projectiles_step_us = projectiles_step_us;
        timing.collision_resolve_us = collision_resolve_us;
        timing.total_us = tick_timer.elapsedMicros();
        timing.projectile_count = static_cast<int>(projectiles.size());
        timing_buffer->publish(timing);

        // Safeguard: this is the literal "would we run into trouble"
        // check -- if a single tick is already eating more than half
        // its 10ms budget, that's worth knowing about immediately,
        // rate-limited so a sustained overrun doesn't flood stderr.
        auto const now = std::chrono::steady_clock::now();
        if (timing.total_us > k_tick_budget_warn_us &&
            now - last_warn_time >= std::chrono::nanoseconds(k_tick_budget_warn_interval_ns)) {
            std::fprintf(stderr,
                         "[physics] tick took %lldus (budget warning at %lldus of %lldus/tick) "
                         "with %d projectiles -- step=%lldus projectiles=%lldus "
                         "collisions=%lldus\n",
                         static_cast<long long>(timing.total_us),
                         static_cast<long long>(k_tick_budget_warn_us),
                         static_cast<long long>(fpsz::k_physics_tick_seconds * 1'000'000.0),
                         timing.projectile_count, static_cast<long long>(ego_step_us),
                         static_cast<long long>(projectiles_step_us),
                         static_cast<long long>(collision_resolve_us));
            last_warn_time = now;
        }

        state_buffer->publish(state);
        projectile_buffer->publish(projectiles);
        explosion_buffer->publish(explosions);

        next_tick += std::chrono::nanoseconds(k_tick_ns);
        std::this_thread::sleep_until(next_tick);
    }
}

}  // namespace

int main() {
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
    fpsz::PlayerState const initial_state = makeSpawnState(map, 0.0, 0.0, fpsz::SuitType::k_light);

    fpsz::SnapshotBuffer<fpsz::PlayerInputState> input_buffer;
    fpsz::SnapshotBuffer<fpsz::PlayerState> state_buffer;
    fpsz::SnapshotBuffer<RespawnRequest> respawn_buffer;
    fpsz::SnapshotBuffer<ProjectileSpawnRequest> projectile_spawn_buffer;
    fpsz::SnapshotBuffer<std::vector<fpsz::ProjectileState>> projectile_buffer;
    fpsz::SnapshotBuffer<std::vector<fpsz::Explosion>> explosion_buffer;
    fpsz::SnapshotBuffer<PhysicsTickTiming> timing_buffer;
    std::jthread physics_thread(runPhysicsThread, &input_buffer, &state_buffer, &respawn_buffer,
                                &projectile_spawn_buffer, &projectile_buffer, &explosion_buffer,
                                &timing_buffer, &map, initial_state, active_slice);

    int frame_count = 0;
    double fps = 0.0;
    auto fps_window_start = std::chrono::steady_clock::now();
    auto const start_time = std::chrono::steady_clock::now();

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
    // Persists across respawns (only changed by pressing 1/2/3), not
    // reset every time the bird's-eye flow is entered.
    fpsz::SuitType pending_suit_type = fpsz::SuitType::k_light;
    // Unlike pending_suit_type, takes effect immediately -- there's no
    // "next respawn" commit point for a weapon swap, since switching
    // mid-air is fine. Defaults to the first of the 3 real weapons
    // (k_test_ball is kept constructible/testable but isn't part of the
    // default playable loadout).
    fpsz::WeaponType current_weapon_type = fpsz::WeaponType::k_chaingun;
    std::int64_t last_fire_ns = -1;  // shared cooldown clock, updated by whichever path (click
                                     // or held-check) actually fires -- see the firing block below
    std::uint64_t next_respawn_request_id = 1;
    std::uint64_t next_projectile_spawn_request_id = 1;

    // Spawns one projectile of `weapon_type`, aimed at the given screen
    // position -- shared by the click-fire handler and the chaingun's
    // hold-to-fire check below, generalizing what used to be a single
    // TestBall-only block.
    auto const fire_projectile = [&](fpsz::WeaponType weapon_type, float screen_x, float screen_y) {
        fpsz::PlayerState const ego = state_buffer.read();
        fpsz::Vec3d const ego_position{static_cast<double>(ego.position.x),
                                       static_cast<double>(ego.position.y),
                                       static_cast<double>(ego.position.z)};
        fpsz::CollisionVolume const ego_volume = fpsz::collisionVolumeForSuit(ego.suit_type);
        double const ego_height_mm = ego_volume.segment_length_mm + 2.0 * ego_volume.radius_mm;
        fpsz::Vec3d const ego_capsule_center =
            ego_position + fpsz::Vec3d{0.0, 0.0, ego_height_mm * 0.5};
        // The capsule's central axis endpoints (inset from the visual
        // top/bottom by the radius -- matches DrawCapsule's geometry).
        fpsz::Vec3d ego_capsule_bottom{};
        fpsz::Vec3d ego_capsule_top{};
        fpsz::capsuleAxisEndpoints(ego_capsule_center, ego_volume, &ego_capsule_bottom,
                                   &ego_capsule_top);
        fpsz::Vec3d const mouse_world =
            fpsz::screenToWorld(camera, active_slice, screen_x, screen_y);
        fpsz::Vec3d direction = mouse_world - ego_capsule_center;
        double const dir_len = std::sqrt(fpsz::dot(direction, direction));
        direction = dir_len > 1e-6 ? direction * (1.0 / dir_len) : active_slice.direction;

        fpsz::WeaponFiringProperties const firing = fpsz::firingPropertiesForWeapon(weapon_type);
        fpsz::ProjectilePhysicsProperties const physics =
            fpsz::physicsPropertiesForWeapon(weapon_type);
        fpsz::Vec3d const launch_velocity =
            fpsz::Vec3d{static_cast<double>(ego.velocity.x), static_cast<double>(ego.velocity.y),
                        static_cast<double>(ego.velocity.z)} +
            direction * firing.launch_speed_mm_per_second;
        // Spawn just clear of the capsule's own surface in the firing
        // direction, not at its center -- so the projectile doesn't
        // start out already overlapping (and immediately self-
        // colliding with) the ego. The capsule's surface isn't a fixed
        // radius from its center (unlike a sphere), so this has to
        // account for the cylindrical body vs. the rounded caps,
        // particularly when firing steeply up/down. The combined radius
        // (ego + projectile + clearance margin) is passed straight into
        // the ray cast rather than pushed out afterward along
        // `direction` -- near the caps, `direction` generally isn't the
        // true local surface normal, so pushing further along it can
        // undershoot the intended clearance (verified by the
        // SpawnClearanceSurvivesIntegerRoundingForAnyDirection
        // regression test in collision_test.cc); baking it into the
        // radius keeps the result exactly that distance from the
        // capsule's axis, by construction.
        fpsz::Vec3d const spawn_position = fpsz::capsuleSurfacePointFromCenter(
            ego_capsule_bottom, ego_capsule_top,
            ego_volume.radius_mm + physics.radius_mm + k_projectile_spawn_clearance_mm, direction);

        ProjectileSpawnRequest spawn;
        spawn.request_id = next_projectile_spawn_request_id++;
        spawn.position =
            fpsz::Vec3i{static_cast<fpsz::Millimeters>(std::llround(spawn_position.x)),
                        static_cast<fpsz::Millimeters>(std::llround(spawn_position.y)),
                        static_cast<fpsz::Millimeters>(std::llround(spawn_position.z))};
        spawn.velocity = fpsz::Vec3iVel{
            static_cast<fpsz::MillimetersPerSecond>(std::llround(launch_velocity.x)),
            static_cast<fpsz::MillimetersPerSecond>(std::llround(launch_velocity.y)),
            static_cast<fpsz::MillimetersPerSecond>(std::llround(launch_velocity.z))};
        spawn.kind = weapon_type;
        projectile_spawn_buffer.publish(spawn);
    };

    bool running = true;
    while (running) {
        auto const frame_start = std::chrono::steady_clock::now();
        // Computed early (rather than after the event loop, as before)
        // so the click-fire handler below can use it for cooldown
        // gating too.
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
                app_mode = AppMode::k_birds_eye_select_spawn;
            }
            if (event.type == SDL_EVENT_KEY_DOWN && app_mode != AppMode::k_playing) {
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
            // exclusive by construction). Del/End/PgDn are wired
            // redundantly alongside 1/2/3 per the requested defaults.
            if (event.type == SDL_EVENT_KEY_DOWN && app_mode == AppMode::k_playing) {
                if (event.key.scancode == SDL_SCANCODE_1 ||
                    event.key.scancode == SDL_SCANCODE_DELETE) {
                    current_weapon_type = fpsz::WeaponType::k_chaingun;
                } else if (event.key.scancode == SDL_SCANCODE_2 ||
                           event.key.scancode == SDL_SCANCODE_END) {
                    current_weapon_type = fpsz::WeaponType::k_disc_launcher;
                } else if (event.key.scancode == SDL_SCANCODE_3 ||
                           event.key.scancode == SDL_SCANCODE_PAGEDOWN) {
                    current_weapon_type = fpsz::WeaponType::k_grenade_launcher;
                }
            }
            if (event.type == SDL_EVENT_MOUSE_WHEEL) {
                float const wheel_y = event.wheel.direction == SDL_MOUSEWHEEL_FLIPPED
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
                        fpsz::Vec3d const second_point = fpsz::birdsEyeScreenToWorld(
                            birds_eye_camera, event.button.x, event.button.y);
                        fpsz::Vec3d direction = second_point - pending_spawn_point;
                        direction.z = 0.0;
                        double const dir_len = std::sqrt(fpsz::dot(direction, direction));
                        direction = dir_len > 1e-6 ? direction * (1.0 / dir_len)
                                                   : fpsz::Vec3d{1.0, 0.0, 0.0};

                        active_slice = fpsz::Slice{pending_spawn_point, direction};
                        min_pixels_per_mm = fpsz::minPixelsPerMm(map, active_slice, k_window_width);
                        camera.pixels_per_mm =
                            std::min(camera.pixels_per_mm, fpsz::k_max_pixels_per_mm);
                        camera.pixels_per_mm = std::max(camera.pixels_per_mm, min_pixels_per_mm);

                        RespawnRequest respawn;
                        respawn.request_id = next_respawn_request_id++;
                        respawn.initial_state = makeSpawnState(
                            map, pending_spawn_point.x, pending_spawn_point.y, pending_suit_type);
                        respawn.slice = active_slice;
                        respawn_buffer.publish(respawn);

                        trail.clear();
                        last_trail_tick_ns = -1;
                        projectile_trails.clear();
                        last_projectile_trail_tick_ns = -1;
                        app_mode = AppMode::k_playing;
                    } else if (app_mode == AppMode::k_playing) {
                        // Cooldown-gated for every weapon, not just the
                        // chaingun's held path -- disc/grenade have real
                        // (if slower) cooldowns from their own "medium"
                        // rof too, and rapid double-clicking shouldn't
                        // bypass it. One shared clock (last_fire_ns),
                        // updated by whichever path actually fires.
                        fpsz::WeaponFiringProperties const firing =
                            fpsz::firingPropertiesForWeapon(current_weapon_type);
                        if (now_ns - last_fire_ns >= firing.fire_cooldown_ns) {
                            fire_projectile(current_weapon_type, event.button.x, event.button.y);
                            last_fire_ns = now_ns;
                        }
                    }
                }
            }
        }

        fpsz::PlayerInputState const input = fpsz::sampleInput(now_ns);
        input_buffer.publish(input);

        // Hold-to-fire: SDL_EVENT_MOUSE_BUTTON_DOWN (handled in the
        // click branch below) is edge-triggered and fires once per
        // press, so an automatic weapon needs a separate per-frame
        // "still held" check instead, the same way sampleInput already
        // polls keyboard state every frame rather than relying on key-
        // down events for movement. Gated by the same cooldown clock the
        // click path uses (last_fire_ns), so releasing and immediately
        // re-pressing doesn't bypass it by switching paths.
        if (app_mode == AppMode::k_playing && current_weapon_type == fpsz::WeaponType::k_chaingun) {
            float mouse_x = 0.0f;
            float mouse_y = 0.0f;
            SDL_MouseButtonFlags const buttons = SDL_GetMouseState(&mouse_x, &mouse_y);
            fpsz::WeaponFiringProperties const firing =
                fpsz::firingPropertiesForWeapon(current_weapon_type);
            if ((buttons & SDL_BUTTON_LMASK) != 0 &&
                now_ns - last_fire_ns >= firing.fire_cooldown_ns) {
                fire_projectile(current_weapon_type, mouse_x, mouse_y);
                last_fire_ns = now_ns;
            }
        }

        fpsz::PlayerState const snapshot = state_buffer.read();
        std::vector<fpsz::ProjectileState> const projectiles = projectile_buffer.read();
        std::vector<fpsz::Explosion> const explosions = explosion_buffer.read();
        PhysicsTickTiming const timing = timing_buffer.read();
        double const slice_coord =
            fpsz::sliceCoordinate(active_slice, static_cast<double>(snapshot.position.x),
                                  static_cast<double>(snapshot.position.y));
        fpsz::followCamera(&camera, slice_coord, static_cast<double>(snapshot.position.z), map,
                           active_slice, k_window_width, k_window_height);

        if (snapshot.timestamp_ns != last_trail_tick_ns) {
            trail.push_back(fpsz::TrailEntry{snapshot.timestamp_ns, snapshot.position});
            last_trail_tick_ns = snapshot.timestamp_ns;
        }
        while (!trail.empty() &&
               snapshot.timestamp_ns - trail.front().timestamp_ns >= k_trail_lifetime_ns) {
            trail.erase(trail.begin());
        }

        if (snapshot.timestamp_ns != last_projectile_trail_tick_ns) {
            for (fpsz::ProjectileState const& projectile : projectiles) {
                projectile_trails[projectile.id].push_back(
                    fpsz::TrailEntry{snapshot.timestamp_ns, projectile.position, projectile.kind});
            }
            last_projectile_trail_tick_ns = snapshot.timestamp_ns;
        }
        for (auto it = projectile_trails.begin(); it != projectile_trails.end();) {
            std::vector<fpsz::TrailEntry>& entries = it->second;
            while (!entries.empty() &&
                   snapshot.timestamp_ns - entries.front().timestamp_ns >= k_trail_lifetime_ns) {
                entries.erase(entries.begin());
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

        double const speed_m_s =
            std::sqrt(static_cast<double>(snapshot.velocity.x) * snapshot.velocity.x +
                      static_cast<double>(snapshot.velocity.y) * snapshot.velocity.y +
                      static_cast<double>(snapshot.velocity.z) * snapshot.velocity.z) /
            1000.0;

        ImGui::Begin("Player Debug", nullptr, ImGuiWindowFlags_AlwaysAutoResize);
        if (ImGui::BeginTabBar("PlayerDebugTabs")) {
            if (ImGui::BeginTabItem("Player")) {
                // "position: " and "velocity: " are both 10 characters,
                // and each value field is a fixed width -- with the
                // default (monospace) ImGui font, this keeps the x/y/z
                // columns lined up between the two rows.
                ImGui::Text("position: x=%7lld y=%7lld z=%7lld mm",
                            static_cast<long long>(snapshot.position.x),
                            static_cast<long long>(snapshot.position.y),
                            static_cast<long long>(snapshot.position.z));
                ImGui::Text("velocity: x=%7lld y=%7lld z=%7lld mm/s",
                            static_cast<long long>(snapshot.velocity.x),
                            static_cast<long long>(snapshot.velocity.y),
                            static_cast<long long>(snapshot.velocity.z));
                ImGui::Text("grounded=%d jetting=%d", snapshot.grounded, snapshot.jetting);
                ImGui::Text("weapon: %s", fpsz::weaponName(current_weapon_type));
                if (app_mode == AppMode::k_birds_eye_select_spawn) {
                    ImGui::TextColored(ImVec4(1, 1, 0, 1), "Click a spawn point on the map.");
                } else if (app_mode == AppMode::k_birds_eye_select_direction) {
                    ImGui::TextColored(ImVec4(1, 1, 0, 1), "Click to set the slice direction.");
                }
                if (app_mode != AppMode::k_playing) {
                    ImGui::TextColored(ImVec4(1, 1, 0, 1),
                                       "Press 1/2/3 for Light/Medium/Heavy suit (current: %s)",
                                       fpsz::suitName(pending_suit_type));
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
                            "ego step:", static_cast<long long>(timing.ego_step_us));
                ImGui::Text("%-18s%6lld us", "projectiles step:",
                            static_cast<long long>(timing.projectiles_step_us));
                ImGui::Text("%-18s%6lld us",
                            "collisions:", static_cast<long long>(timing.collision_resolve_us));
                ImGui::Text("%-18s%6lld us", "total:", static_cast<long long>(timing.total_us));
                if (timing.total_us > k_tick_budget_warn_us) {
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
                ImGui::Text(
                    "LMB: fire the current weapon toward the mouse cursor (hold for the "
                    "chaingun)");
                ImGui::Text("1/Del: chaingun, 2/End: disc launcher, 3/PgDn: grenade launcher");
                ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
        }
        ImGui::End();

        // Hosts simple status bars/readouts as a group -- currently just
        // energy, more to follow (e.g. HP) as they're added.
        ImGui::Begin("HUD");
        std::int32_t const energy_max = fpsz::energyMaxForSuit(snapshot.suit_type);
        ImGui::Text("%d / %d", snapshot.energy, energy_max);
        ImGui::ProgressBar(static_cast<float>(snapshot.energy) / static_cast<float>(energy_max),
                           ImVec2(-1, 0));
        ImGui::End();

        // A fixed-position overlay gauge (not a free-floating debug
        // window): pinned to the right edge, vertically centered, no
        // title bar/border/resize/move, so it reads as part of the HUD
        // rather than another draggable panel.
        constexpr float k_speed_bar_width = 28.0f;
        constexpr float k_speed_bar_height = 200.0f;
        constexpr float k_speed_bar_margin_right = 24.0f;
        float const speed_window_padding = ImGui::GetStyle().WindowPadding.x;
        float const speed_content_height =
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
        double const speed_kph = speed_m_s * 3.6;
        float const speed_fraction =
            static_cast<float>(std::clamp(speed_kph / k_speed_bar_max_kph, 0.0, 1.0));
        ImVec2 const bar_origin = ImGui::GetCursorScreenPos();
        ImVec2 const bar_end{bar_origin.x + k_speed_bar_width, bar_origin.y + k_speed_bar_height};
        ImDrawList* speed_draw_list = ImGui::GetWindowDrawList();
        speed_draw_list->AddRectFilled(bar_origin, bar_end, IM_COL32(40, 40, 40, 200));
        float const fill_height = k_speed_bar_height * speed_fraction;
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
            fpsz::drawTrail(renderer, camera, active_slice, trail, snapshot.timestamp_ns,
                            snapshot.suit_type);
            fpsz::drawPlayer(renderer, camera, active_slice, snapshot);
            for (auto const& [id, entries] : projectile_trails) {
                fpsz::drawProjectileTrail(renderer, camera, active_slice, entries,
                                          snapshot.timestamp_ns);
            }
            fpsz::drawProjectiles(renderer, camera, active_slice, projectiles);
            fpsz::drawExplosions(renderer, camera, active_slice, explosions, snapshot.timestamp_ns);
        } else {
            float mouse_x = 0.0f;
            float mouse_y = 0.0f;
            SDL_GetMouseState(&mouse_x, &mouse_y);
            fpsz::Vec3d const* spawn_marker =
                app_mode == AppMode::k_birds_eye_select_direction ? &pending_spawn_point : nullptr;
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
