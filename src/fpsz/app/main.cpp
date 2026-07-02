#include <SDL3/SDL.h>
#include <imgui.h>
#include <imgui_impl_sdl3.h>
#include <imgui_impl_sdlrenderer3.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <exception>
#include <map>
#include <random>
#include <thread>
#include <vector>

#include "src/fpsz/input/input_sampler.hpp"
#include "src/fpsz/physics/constants.hpp"
#include "src/fpsz/physics/explosion.hpp"
#include "src/fpsz/physics/physics_world.hpp"
#include "src/fpsz/physics/projectile.hpp"
#include "src/fpsz/physics/state.hpp"
#include "src/fpsz/physics/suit.hpp"
#include "src/fpsz/physics/weapon.hpp"
#include "src/fpsz/render/hud.hpp"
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

// Visual fade window for a rendered explosion burst -- also bounds how
// long the physics thread retains a finished explosion before pruning
// it (the one-shot force has already been applied; this is purely how
// long the *visual* needs to keep being published for the render thread
// to fade it out smoothly across several frames).
constexpr std::int64_t k_explosion_visual_lifetime_ns = 350'000'000;  // 350ms

// Safety margin below the real 10ms (100Hz) tick period: warn once this
// much of the budget is used, so there's still headroom for scheduling
// jitter before a tick actually overruns and the physics thread falls
// behind.
constexpr double k_tick_budget_warn_fraction = 0.5;
constexpr std::int64_t k_tick_budget_warn_us =
    static_cast<std::int64_t>(fpsz::k_physics_tick.numerical_value_in(mp_units::si::second) *
                              1'000'000.0 * k_tick_budget_warn_fraction);
// Rate-limits the warning print itself -- a sustained overrun should
// still be visible, just not flooding stderr once per tick (100/s).
constexpr std::int64_t k_tick_budget_warn_interval_ns = 1'000'000'000;  // 1s

// Bridges a runtime fpsz::SuitType (all this app ever has -- a player's
// suit choice -- the compile-time-templated physics module never carries
// one across this boundary) to each suit's own static accessors. Kept here
// rather than in suit.hpp: that header only needs to support code already
// templated on a concrete suit type (movement.hpp, physics_world.hpp), and
// this dispatch is purely an application-layer concern of main.cpp's own
// (the same small switch is duplicated once more in renderer.cpp/hud.cpp,
// which have the identical need but are separate translation units).
std::int32_t energyMaxForSuitType(fpsz::SuitType suit_type) {
    switch (suit_type) {
        case fpsz::SuitType::k_light:
            return fpsz::LightSuit::energyMax();
        case fpsz::SuitType::k_medium:
            return fpsz::MediumSuit::energyMax();
        case fpsz::SuitType::k_heavy:
            return fpsz::HeavySuit::energyMax();
    }
    return fpsz::LightSuit::energyMax();
}

std::int32_t armorMaxForSuitType(fpsz::SuitType suit_type) {
    switch (suit_type) {
        case fpsz::SuitType::k_light:
            return fpsz::LightSuit::armorMax();
        case fpsz::SuitType::k_medium:
            return fpsz::MediumSuit::armorMax();
        case fpsz::SuitType::k_heavy:
            return fpsz::HeavySuit::armorMax();
    }
    return fpsz::LightSuit::armorMax();
}

// Render/trail boundary: the typed authoritative position (affine point,
// mm int64) down to the render layer's raw-mm Vec3i, the spatial analogue
// of toNanos for the trail timestamps. Render-side coords are deliberately
// untyped (out of the physics-migration's scope), crossed here.
fpsz::Vec3i toRenderVec3i(fpsz::Vec3Point<fpsz::ExactLength> const& p) {
    return fpsz::Vec3i{fpsz::toMillimeters(p.x), fpsz::toMillimeters(p.y),
                       fpsz::toMillimeters(p.z)};
}

fpsz::PlayerState makeSpawnState(fpsz::GameMap const& map, double spawn_x, double spawn_y,
                                 fpsz::SuitType suit_type) {
    fpsz::GroundSample const ground = fpsz::sampleGround(map, spawn_x, spawn_y);
    fpsz::PlayerState state;
    state.position = fpsz::Vec3Point<fpsz::ExactLength>{
        fpsz::exactLengthFromMm(std::llround(spawn_x)),
        fpsz::exactLengthFromMm(std::llround(spawn_y)),
        fpsz::exactLengthFromMm(std::llround(ground.height_mm + k_spawn_height_above_ground_mm))};
    state.suit_type = suit_type;
    state.energy = energyMaxForSuitType(suit_type);
    state.armor = armorMaxForSuitType(suit_type);
    return state;
}

// Render color for the uncontrolled bot capsules -- a neutral gray, so they
// read as "other agents on the field" distinct from the ego's green.
constexpr SDL_FColor k_bot_color{0.6f, 0.6f, 0.68f, 1.0f};

// Runtime-SuitType dispatch to the right monomorphic step<Suit>: the ego's
// tick loop has this inline (with timing), but the bots reuse it. Not
// virtual dispatch (no vtable) -- picks the already-compiled instantiation
// for the runtime suit, per the CRTP PhysicsEntity convention.
fpsz::PlayerState stepAnySuit(fpsz::PlayerState const& state, fpsz::PlayerInputState const& input,
                              fpsz::GameMap const& map, fpsz::Slice const& slice) {
    switch (state.suit_type) {
        case fpsz::SuitType::k_light:
            return fpsz::step(state, input, map, fpsz::LightSuit{}, slice);
        case fpsz::SuitType::k_medium:
            return fpsz::step(state, input, map, fpsz::MediumSuit{}, slice);
        case fpsz::SuitType::k_heavy:
            return fpsz::step(state, input, map, fpsz::HeavySuit{}, slice);
    }
    return fpsz::step(state, input, map, fpsz::LightSuit{}, slice);
}

// One uncontrolled bot capsule of each suit class (light/medium/heavy) at
// random positions along the ego's slice -- a first step toward a
// multi-agent field. They run the exact same step() physics as the ego
// (settling under gravity onto the slice), just with no input, so they land
// and stand where they fall. Respawned alongside the ego.
std::vector<fpsz::PlayerState> spawnBots(fpsz::GameMap const& map, fpsz::Slice const& slice,
                                         std::mt19937& rng) {
    // Random signed distances along the slice from its origin (the ego's own
    // spawn point), kept modest so they land near the action and stay in-map.
    std::uniform_real_distribution<double> offset_dist(-40000.0, 40000.0);  // +-40m along the slice
    std::array<fpsz::SuitType, 3> const suit_types = {
        fpsz::SuitType::k_light, fpsz::SuitType::k_medium, fpsz::SuitType::k_heavy};
    std::vector<fpsz::PlayerState> bots;
    bots.reserve(suit_types.size());
    for (fpsz::SuitType const suit_type : suit_types) {
        double const offset = offset_dist(rng);
        double const x = slice.origin.x + slice.direction.x * offset;
        double const y = slice.origin.y + slice.direction.y * offset;
        bots.push_back(makeSpawnState(map, x, y, suit_type));
    }
    return bots;
}

void runPhysicsThread(std::stop_token stop_token,
                      fpsz::SnapshotBuffer<fpsz::PlayerInputState>* input_buffer,
                      fpsz::SnapshotBuffer<fpsz::PlayerState>* state_buffer,
                      fpsz::SnapshotBuffer<std::vector<fpsz::PlayerState>>* bots_buffer,
                      fpsz::SnapshotBuffer<RespawnRequest>* respawn_buffer,
                      fpsz::SnapshotBuffer<std::vector<fpsz::ProjectileState>>* projectile_buffer,
                      fpsz::SnapshotBuffer<std::vector<fpsz::Explosion>>* explosion_buffer,
                      fpsz::SnapshotBuffer<fpsz::PhysicsTickTiming>* timing_buffer,
                      fpsz::GameMap const* map, fpsz::PlayerState initial_state,
                      fpsz::Slice initial_slice) {
    fpsz::PlayerState state = initial_state;
    fpsz::Slice slice = initial_slice;
    fpsz::SuitType current_suit_type = initial_state.suit_type;
    std::uint64_t last_processed_request_id = 0;
    // Stable per-projectile id, minted here (not by spawnFiredProjectile,
    // which is otherwise a pure function) since this is the one place
    // that owns the projectiles vector and can guarantee never reusing
    // one.
    std::uint64_t next_projectile_id = 1;
    std::vector<fpsz::ProjectileState> projectiles;
    std::vector<fpsz::Explosion> explosions;
    // Uncontrolled bot agents: same physics as the ego, no input. Fixed
    // seed so their layout is deterministic per session (the whole sim is
    // deterministic); re-drawn on each respawn.
    std::mt19937 bot_rng(0xB0715EEDu);
    fpsz::PlayerInputState const bot_input;  // no keys held -- bots just settle and stand
    std::vector<fpsz::PlayerState> bots = spawnBots(*map, slice, bot_rng);
    state_buffer->publish(state);
    bots_buffer->publish(bots);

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
            bots = spawnBots(*map, slice, bot_rng);
            state_buffer->publish(state);
            bots_buffer->publish(bots);
        }

        fpsz::Stopwatch tick_timer;
        fpsz::Stopwatch phase_timer;

        // Value-based dispatch to the right monomorphic step<Suit>
        // instantiation for the runtime-chosen suit -- not virtual
        // dispatch (no vtable), per this project's CRTP PhysicsEntity
        // convention (entity.hpp/suit.hpp). step() itself now owns
        // weapon switching, cooldown decay, and the fire decision (see
        // PlayerState::fire_requested_this_tick) -- deterministic and
        // independent of render frame rate, so the game behaves
        // identically whether rendering is keeping up or not.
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

        // Append this tick's fired shot (if any) before stepping the
        // projectiles vector below, so it gets its own first
        // stepProjectile call on the same tick it's created -- same
        // ordering as when this used to be a cross-thread
        // ProjectileSpawnRequest processed just above the step() call.
        if (state.fire_requested_this_tick) {
            fpsz::ProjectileState fired;
            switch (current_suit_type) {
                case fpsz::SuitType::k_light:
                    fired = fpsz::spawnFiredProjectile(state, input, fpsz::LightSuit{}, slice);
                    break;
                case fpsz::SuitType::k_medium:
                    fired = fpsz::spawnFiredProjectile(state, input, fpsz::MediumSuit{}, slice);
                    break;
                case fpsz::SuitType::k_heavy:
                    fired = fpsz::spawnFiredProjectile(state, input, fpsz::HeavySuit{}, slice);
                    break;
            }
            fired.id = next_projectile_id++;
            fired.owner = 0;  // the ego is agent 0 (see the agents list below)
            projectiles.push_back(fired);
        }

        phase_timer.start();
        // Not templated on a Projectile type (unlike step()'s Suit) --
        // projectile.kind selects the right weapon.hpp entity's
        // properties via a runtime switch internally, since this vector
        // can hold a live mix of every ProjectileKind at once. See
        // projectile.hpp's doc comment.
        for (fpsz::ProjectileState& projectile : projectiles) {
            projectile = fpsz::stepProjectile(projectile, *map, state.timestamp, slice);
        }
        std::int64_t const projectiles_step_us = phase_timer.elapsedMicros();

        // Step the uncontrolled bots (the exact same step() physics as the
        // ego, just with no input) so their capsules are current *before*
        // collision resolution below -- that's what makes them real
        // projectile targets, not just scenery.
        for (fpsz::PlayerState& bot : bots) {
            bot = stepAnySuit(bot, bot_input, *map, slice);
        }

        phase_timer.start();
        // Resolve every agent (ego at index 0, then the bots) against the
        // projectiles in one pass -- a projectile's `owner` is an index into
        // this list, so the self-collision grace applies to the firer only.
        std::vector<fpsz::PlayerState> agents;
        agents.reserve(1 + bots.size());
        agents.push_back(state);
        for (fpsz::PlayerState const& bot : bots) {
            agents.push_back(bot);
        }
        fpsz::resolveProjectileCollisions(&agents, state.timestamp, &projectiles);
        // Agents (ego + bots) also collide with each other -- capsules push
        // apart instead of passing through. Same `agents` list, so it rides
        // the same collision-timing window.
        fpsz::resolveAgentCollisions(&agents);
        std::int64_t const collision_resolve_us = phase_timer.elapsedMicros();

        // Any projectile flagged for despawn this tick (an impact a
        // non-bouncing weapon doesn't survive, or a grenade/mortar's hard
        // fuse/proximity trigger) -- spawn its Explosion (if its kind
        // has one) and apply the one-shot blast force to every agent before
        // erasing it.
        for (fpsz::ProjectileState const& p : projectiles) {
            if (!p.should_despawn) continue;
            fpsz::ProjectileYieldProperties const yield_props =
                fpsz::yieldPropertiesForProjectile(p.kind);
            if (!yield_props.has_explosion) continue;

            fpsz::Explosion explosion;
            explosion.position = p.position;
            explosion.radius_mm = yield_props.explosion_radius_mm;
            explosion.source_projectile_kind = p.kind;
            explosion.spawn_timestamp = state.timestamp;

            fpsz::applyExplosionForce(explosion, yield_props.explosion_peak_impulse,
                                      yield_props.explosion_peak_damage, &agents, &projectiles);
            explosions.push_back(explosion);
        }

        // Split the mutated agents back out (both collision and the blasts
        // above wrote through `agents`). The ego is agent 0; the bots follow.
        state = agents[0];
        for (std::size_t i = 0; i < bots.size(); ++i) {
            bots[i] = agents[i + 1];
        }
        // A bot whose armor has been drained to 0 (by direct hits and/or
        // explosion splash) is dead -- despawn its capsule. Bots never fire
        // (empty input), so no in-flight projectile carries a bot owner index
        // that this reindexing would invalidate; only the ego (owner 0, never
        // removed here) does. Dead bots stay gone until the next ego respawn
        // re-runs spawnBots.
        std::erase_if(bots, [](fpsz::PlayerState const& bot) { return bot.armor <= 0; });
        std::erase_if(explosions, [&](fpsz::Explosion const& e) {
            return fpsz::toNanos(state.timestamp - e.spawn_timestamp) >=
                   k_explosion_visual_lifetime_ns;
        });

        fpsz::PhysicsTickTiming timing;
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
            std::fprintf(
                stderr,
                "[physics] tick took %lldus (budget warning at %lldus of %lldus/tick) "
                "with %d projectiles -- step=%lldus projectiles=%lldus "
                "collisions=%lldus\n",
                static_cast<long long>(timing.total_us),
                static_cast<long long>(k_tick_budget_warn_us),
                static_cast<long long>(
                    fpsz::k_physics_tick.numerical_value_in(mp_units::si::second) * 1'000'000.0),
                timing.projectile_count, static_cast<long long>(ego_step_us),
                static_cast<long long>(projectiles_step_us),
                static_cast<long long>(collision_resolve_us));
            last_warn_time = now;
        }

        state_buffer->publish(state);
        bots_buffer->publish(bots);
        projectile_buffer->publish(projectiles);
        explosion_buffer->publish(explosions);

        // Erase despawned/expired projectiles only *after* publishing, so a
        // projectile that hit something this tick is still rendered (and
        // trailed) at its actual impact point for that frame -- otherwise a
        // fast round vanishes a tick early and its trail ends short of the
        // capsule it hit, well before the impact.
        std::erase_if(projectiles, [&](fpsz::ProjectileState const& p) {
            return p.should_despawn || fpsz::isProjectileExpired(p, state.timestamp);
        });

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
    fpsz::SnapshotBuffer<std::vector<fpsz::PlayerState>> bots_buffer;
    fpsz::SnapshotBuffer<RespawnRequest> respawn_buffer;
    fpsz::SnapshotBuffer<std::vector<fpsz::ProjectileState>> projectile_buffer;
    fpsz::SnapshotBuffer<std::vector<fpsz::Explosion>> explosion_buffer;
    fpsz::SnapshotBuffer<fpsz::PhysicsTickTiming> timing_buffer;
    std::jthread physics_thread(runPhysicsThread, &input_buffer, &state_buffer, &bots_buffer,
                                &respawn_buffer, &projectile_buffer, &explosion_buffer,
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
    // (i.e. it's allowed to fade out for up to kTraillifetime even
    // after its ball has despawned), not the instant the ball is gone.
    std::map<std::uint64_t, std::vector<fpsz::TrailEntry>> projectile_trails;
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
    // Death is a *level* check (armor <= 0 while playing), gated by this
    // latch rather than a falling edge. A falling-edge check
    // (was-alive-now-isn't) could *miss* the transition -- if armor first
    // reads <= 0 in a frame where the previous armor was already <= 0 (e.g.
    // it hit 0 during the bird's-eye/stale-respawn window), no edge ever
    // fires and the ego is stuck alive-at-0-but-unkillable. Instead: fire
    // whenever playing and dead and not already awaiting an in-flight
    // respawn. `awaiting_respawn` is set the moment a respawn is published
    // (app_mode flips to k_playing synchronously, but state_buffer can
    // still return the stale pre-respawn dead snapshot for a frame or two)
    // and cleared by the first genuinely-alive (armor > 0) snapshot, so the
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
                        app_mode = fpsz::AppMode::k_birds_eye_select_direction;
                    } else if (app_mode == fpsz::AppMode::k_birds_eye_select_direction) {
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

        fpsz::PlayerState const snapshot = state_buffer.read();
        std::vector<fpsz::PlayerState> const bots = bots_buffer.read();
        std::vector<fpsz::ProjectileState> const projectiles = projectile_buffer.read();
        std::vector<fpsz::Explosion> const explosions = explosion_buffer.read();
        fpsz::PhysicsTickTiming const timing = timing_buffer.read();
        // Unwrapped once for the render/trail bookkeeping below, which is
        // kept in raw int64 nanoseconds (render-side timing is out of the
        // physics-units migration's scope -- see core/units.hpp).
        std::int64_t const snapshot_ns = fpsz::toNanos(snapshot.timestamp);

        // Armor depleted -- "triggers the respawn screen": reuses the
        // same bird's-eye picker the K key opens manually, rather than a
        // separate death screen, since the dead ego simply isn't worth
        // rendering until a fresh respawn picks a new spawn point/suit.
        // A genuinely-alive snapshot clears the respawn latch; otherwise, if
        // we're playing and dead and not mid-respawn, the ego died -> send
        // it to the same bird's-eye picker. Level check + latch, not a
        // falling edge -- see awaiting_respawn's declaration for why.
        if (snapshot.armor > 0) {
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
            trail.push_back(fpsz::TrailEntry{snapshot_ns, toRenderVec3i(snapshot.position)});
            last_trail_tick_ns = snapshot_ns;
        }
        while (!trail.empty() && snapshot_ns - trail.front().timestamp_ns >= k_trail_lifetime_ns) {
            trail.erase(trail.begin());
        }

        if (snapshot_ns != last_projectile_trail_tick_ns) {
            for (fpsz::ProjectileState const& projectile : projectiles) {
                projectile_trails[projectile.id].push_back(fpsz::TrailEntry{
                    snapshot_ns, toRenderVec3i(projectile.position), projectile.kind});
            }
            last_projectile_trail_tick_ns = snapshot_ns;
        }
        for (auto it = projectile_trails.begin(); it != projectile_trails.end();) {
            std::vector<fpsz::TrailEntry>& entries = it->second;
            while (!entries.empty() &&
                   snapshot_ns - entries.front().timestamp_ns >= k_trail_lifetime_ns) {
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
