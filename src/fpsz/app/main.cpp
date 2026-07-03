#include <SDL3/SDL.h>
#include <imgui.h>
#include <imgui_impl_sdl3.h>
#include <imgui_impl_sdlrenderer3.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <exception>
#include <map>
#include <memory>
#include <optional>
#include <random>
#include <string>
#include <thread>
#include <vector>

#include "src/fpsz/client/game_client.hpp"
#include "src/fpsz/input/input_sampler.hpp"
#include "src/fpsz/net/loopback_link.hpp"
#include "src/fpsz/net/messages.hpp"
#include "src/fpsz/net/udp_channel.hpp"
#include "src/fpsz/physics/constants.hpp"
#include "src/fpsz/physics/explosion.hpp"
#include "src/fpsz/physics/physics_world.hpp"
#include "src/fpsz/physics/projectile.hpp"
#include "src/fpsz/physics/state.hpp"
#include "src/fpsz/physics/suit.hpp"
#include "src/fpsz/physics/weapon.hpp"
#include "src/fpsz/physics/world_state.hpp"
#include "src/fpsz/render/hud.hpp"
#include "src/fpsz/render/renderer.hpp"
#include "src/fpsz/server/game_host.hpp"
#include "src/fpsz/server/game_server.hpp"
#include "src/fpsz/sync/serialization.hpp"
#include "src/fpsz/sync/snapshot_buffer.hpp"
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

// Local playtest with simulated ping. When > 0, the render/input path runs
// through a GameClient that predicts locally and reconciles against the
// in-process authoritative GameServer over a LoopbackLink carrying this
// round-trip latency -- so you feel client-side prediction + snapshot
// correction on a single machine, no second process needed. 0 renders the
// server authoritatively (the zero-latency listen-server path). The link is an
// in-process Channel; UdpChannel is the drop-in for actual remote play.
//
// Inputs are tick-tagged (GameClient::predict stamps each with the tick it
// produces; GameServer::queueInput applies it at exactly that tick), and the
// client runs a fixed lead ahead of the server so tags arrive in time -- with
// that alignment a correct prediction reconciles as a no-op (covered by
// net_session_test). KNOWN ROUGHNESS: genuinely mispredicted corrections still
// *snap* -- render-side interpolation (slerp) is the flagged follow-up.
constexpr int k_simulated_ping_ms = 60;  // round-trip; 0 disables the client path
constexpr int k_snapshot_hz = 20;        // server -> client snapshot cadence

// Two-machine play (over UdpChannel), selected by argv:
//   main               -> local single-player (with the simulated ping above)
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

// What the render thread sees of the locally-controlled agent. `has_body`
// makes "no local agent in the world" (unspawned client, dead-and-pruned
// joiner) explicit -- previously that case published a default PlayerState
// with armor forced to 0, and the rest of the default state (origin position,
// light suit) still reached the HUD/camera as if it were a real body.
struct LocalPlayerView {
    fpsz::PlayerState state;
    bool has_body = false;
};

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

// The local agent's render position in the given world, or nullopt if it has
// no body there (unspawned/dead) -- used to measure how far a snapshot
// correction moved the predicted ego.
std::optional<fpsz::Vec3i> localAgentPositionMm(fpsz::WorldState const& world, std::uint64_t id) {
    for (fpsz::PlayerState const& agent : world.agents) {
        if (agent.agent_id == id) return toRenderVec3i(agent.position);
    }
    return std::nullopt;
}

// Render-side smoothing of prediction corrections ("slerp on the render edge",
// the 2D linear stand-in). When applySnapshot moves the predicted ego -- a
// genuine misprediction; with tick-tagged inputs a correct prediction
// reconciles as a no-op -- the render keeps showing the pre-correction
// position and decays the difference exponentially, so the fix lands over
// ~100ms instead of as a visible snap. The sim state is NEVER touched: this is
// an offset added to the published (rendered) ego position only, so it can't
// desync anything.
class CorrectionSmoother {
   public:
    // Feed the ego's render position captured before/after a reconcile.
    void onCorrection(fpsz::Vec3i const& before_mm, fpsz::Vec3i const& after_mm) {
        double const dx = static_cast<double>(before_mm.x - after_mm.x) + m_x;
        double const dy = static_cast<double>(before_mm.y - after_mm.y) + m_y;
        double const dz = static_cast<double>(before_mm.z - after_mm.z) + m_z;
        // A huge jump is a teleport (respawn/rejoin correction), not a
        // misprediction -- snap rather than sliding the ego across the map.
        if (dx * dx + dy * dy + dz * dz > k_snap_mm * k_snap_mm) {
            reset();
            return;
        }
        m_x = dx;
        m_y = dy;
        m_z = dz;
    }

    // Once per published tick: shrink the remaining offset.
    void decay() {
        m_x *= k_decay_per_tick;
        m_y *= k_decay_per_tick;
        m_z *= k_decay_per_tick;
        if (m_x * m_x + m_y * m_y + m_z * m_z < 1.0) reset();  // < 1mm: done
    }

    void reset() { m_x = m_y = m_z = 0.0; }

    fpsz::Vec3i offsetMm() const {
        return fpsz::Vec3i{static_cast<fpsz::Millimeters>(std::llround(m_x)),
                           static_cast<fpsz::Millimeters>(std::llround(m_y)),
                           static_cast<fpsz::Millimeters>(std::llround(m_z))};
    }

   private:
    // 0.85/tick at 100 Hz ~= 60ms half-life: fast enough to stay honest to the
    // authoritative state, slow enough that a few-cm correction reads as a
    // nudge, not a pop.
    static constexpr double k_decay_per_tick = 0.85;
    static constexpr double k_snap_mm = 2000.0;  // 2m: treat as teleport
    double m_x = 0.0;
    double m_y = 0.0;
    double m_z = 0.0;
};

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
    // Demo-local agent ids: the ego is fpsz::k_ego_agent_id (0), so the bots
    // take 1..N. (Real join/leave id assignment becomes the server's job.)
    std::uint64_t next_bot_id = fpsz::k_ego_agent_id + 1;
    for (fpsz::SuitType const suit_type : suit_types) {
        double const offset = offset_dist(rng);
        double const x = slice.origin.x + slice.direction.x * offset;
        double const y = slice.origin.y + slice.direction.y * offset;
        fpsz::PlayerState bot = makeSpawnState(map, x, y, suit_type);
        bot.agent_id = next_bot_id++;
        bots.push_back(bot);
    }
    return bots;
}

// Builds a fresh world: the ego is agent 0, the uncontrolled bots follow, all
// on one shared slice. Used at startup and rebuilt on every respawn.
fpsz::WorldState makeWorld(fpsz::PlayerState const& ego, fpsz::Slice const& slice,
                           fpsz::GameMap const& map, std::mt19937& bot_rng) {
    fpsz::WorldState world;
    world.slice = slice;
    world.tick = ego.timestamp;
    world.agents.push_back(ego);  // ego keeps its default agent_id == k_ego_agent_id (0)
    for (fpsz::PlayerState const& bot : spawnBots(map, slice, bot_rng)) {
        world.agents.push_back(bot);
    }
    return world;
}

// Splits the unified WorldState back out to the render thread's existing
// per-kind buffers: agent 0 is the ego, the rest are the bots.
// Splits `world` into the locally-controlled agent (published as the "ego" the
// camera follows) and everyone else. `local_agent_id` is k_ego_agent_id (0) for
// the local/host player, whose agent is the vector's front; for a joined client
// the local agent is server-assigned and sits anywhere in the vector, so it's
// found by id rather than assumed to be front.
// `local_render_offset_mm` is the correction smoother's residual (see
// CorrectionSmoother): added to the local agent's PUBLISHED position only, so
// the render eases into a reconcile correction while the sim stays exact.
void publishWorld(fpsz::WorldState const& world, std::uint64_t local_agent_id,
                  fpsz::SnapshotBuffer<LocalPlayerView>* state_buffer,
                  fpsz::SnapshotBuffer<std::vector<fpsz::PlayerState>>* bots_buffer,
                  fpsz::SnapshotBuffer<std::vector<fpsz::ProjectileState>>* projectile_buffer,
                  fpsz::SnapshotBuffer<std::vector<fpsz::Explosion>>* explosion_buffer,
                  fpsz::Vec3i const& local_render_offset_mm = fpsz::Vec3i{}) {
    LocalPlayerView local;
    std::vector<fpsz::PlayerState> others;
    for (fpsz::PlayerState const& agent : world.agents) {
        if (!local.has_body && agent.agent_id == local_agent_id) {
            local.state = agent;
            local.has_body = true;
        } else {
            others.push_back(agent);
        }
    }
    if (local.has_body) {
        local.state.position = fpsz::Vec3Point<fpsz::ExactLength>{
            local.state.position.x + fpsz::exactLengthFromMm(local_render_offset_mm.x),
            local.state.position.y + fpsz::exactLengthFromMm(local_render_offset_mm.y),
            local.state.position.z + fpsz::exactLengthFromMm(local_render_offset_mm.z)};
    }
    // No local body (a client that is unspawned or dead): has_body=false drives
    // the app's bird's-eye respawn picker explicitly (the old scheme faked it
    // by forcing armor to 0 on an otherwise-default state). The armor zeroing
    // stays purely for DISPLAY parity -- the HUD bars should read empty, not
    // default-full, on the picker screen; no logic keys off it anymore.
    if (!local.has_body) local.state.armor = 0;
    state_buffer->publish(local);
    bots_buffer->publish(others);
    projectile_buffer->publish(world.projectiles);
    explosion_buffer->publish(world.explosions);
}

void runPhysicsThread(std::stop_token stop_token,
                      fpsz::SnapshotBuffer<fpsz::PlayerInputState>* input_buffer,
                      fpsz::SnapshotBuffer<LocalPlayerView>* state_buffer,
                      fpsz::SnapshotBuffer<std::vector<fpsz::PlayerState>>* bots_buffer,
                      fpsz::SnapshotBuffer<RespawnRequest>* respawn_buffer,
                      fpsz::SnapshotBuffer<std::vector<fpsz::ProjectileState>>* projectile_buffer,
                      fpsz::SnapshotBuffer<std::vector<fpsz::Explosion>>* explosion_buffer,
                      fpsz::SnapshotBuffer<fpsz::PhysicsTickTiming>* timing_buffer,
                      fpsz::GameMap const* map, fpsz::PlayerState initial_state,
                      fpsz::Slice initial_slice) {
    // Fixed seed so the bot layout is deterministic per session (the whole
    // sim is deterministic); re-drawn on each respawn.
    std::mt19937 bot_rng(0xB0715EEDu);
    // Listen-server: the app hosts the authoritative GameServer (the same
    // stepWorld kernel a networked server runs). The world is pre-composed with
    // the host ego (k_ego_agent_id) + bots.
    //
    // With k_simulated_ping_ms == 0 the host renders the server's authoritative
    // state directly (zero latency, no prediction). With it > 0 we instead run
    // the *remote-client* path locally: a GameClient predicts the ego forward
    // and reconciles against the server's snapshots, which travel a LoopbackLink
    // carrying the configured latency -- exactly the code a networked client
    // runs, so a single machine can playtest prediction + correction.
    constexpr std::size_t k_history_capacity = 256;
    constexpr int k_latency_ticks =
        k_simulated_ping_ms / 2 / static_cast<int>(k_tick_ns / 1'000'000);  // one-way, in ticks
    constexpr int k_snapshot_period_ticks = 100 / k_snapshot_hz;
    constexpr bool k_networked = k_simulated_ping_ms > 0;
    // The client predicts this many ticks ahead of the server, so an input
    // tagged for tick T is on the server's side before the server produces T
    // (one-way latency + one tick of margin). Ramped up over the first loops
    // (bounded predict steps below), not jumped in one burst.
    constexpr int k_client_lead_ticks = k_latency_ticks + 1;

    fpsz::GameServer server(*map, makeWorld(initial_state, initial_slice, *map, bot_rng),
                            k_history_capacity);
    std::uint64_t last_processed_request_id = 0;

    // Only constructed in networked mode; sit empty otherwise.
    std::optional<fpsz::LoopbackLink> link;
    std::optional<fpsz::GameClient> client;
    std::int64_t last_applied_snapshot_ns = -1;
    std::int64_t target_client_ns = 0;  // the predicted tick the client paces toward
    CorrectionSmoother smoother;
    auto rebuild_client = [&] {
        fpsz::LinkConditions conditions;
        conditions.latency_ticks = k_latency_ticks;
        link.emplace(conditions);
        client.emplace(*map, fpsz::k_ego_agent_id, server.state(), k_history_capacity);
        last_applied_snapshot_ns = -1;
        target_client_ns = fpsz::toNanos(server.state().tick) + k_client_lead_ticks * k_tick_ns;
        smoother.reset();
    };
    if (k_networked) rebuild_client();

    // What the render thread sees: the predicted client world when networked,
    // else the authoritative server world.
    auto rendered_world = [&]() -> fpsz::WorldState const& {
        return k_networked ? client->state() : server.state();
    };
    publishWorld(rendered_world(), fpsz::k_ego_agent_id, state_buffer, bots_buffer,
                 projectile_buffer, explosion_buffer);

    auto next_tick = std::chrono::steady_clock::now();
    auto last_warn_time = std::chrono::steady_clock::now() - std::chrono::seconds(60);
    while (!stop_token.stop_requested()) {
        RespawnRequest const respawn = respawn_buffer->read();
        if (respawn.request_id != last_processed_request_id) {
            last_processed_request_id = respawn.request_id;
            // Fresh authoritative world on respawn (clock, layout, and each
            // agent's own projectile-id counter reset); a new GameServer
            // replaces the old, dropping its history. The client + link are
            // rebuilt from the fresh server state so prediction restarts clean.
            server = fpsz::GameServer(
                *map, makeWorld(respawn.initial_state, respawn.slice, *map, bot_rng),
                k_history_capacity);
            if (k_networked) rebuild_client();
            publishWorld(rendered_world(), fpsz::k_ego_agent_id, state_buffer, bots_buffer,
                         projectile_buffer, explosion_buffer);
        }

        fpsz::PlayerInputState const ego_input = input_buffer->read();
        fpsz::WorldStepTiming step_timing;
        if (k_networked) {
            link->advance();
            // (1) Reconcile to any snapshot that has arrived, newest only -- an
            // older, reordered one must never roll the prediction backwards.
            for (std::vector<std::byte> const& datagram : link->client().receive()) {
                fpsz::WorldState snapshot = fpsz::deserializeWorldState(datagram);
                std::int64_t const snapshot_ns = fpsz::toNanos(snapshot.tick);
                if (snapshot_ns > last_applied_snapshot_ns) {
                    // Measure how far the reconcile moved the predicted ego and
                    // hand the delta to the render-side smoother.
                    auto const before = localAgentPositionMm(client->state(), fpsz::k_ego_agent_id);
                    client->applySnapshot(snapshot);
                    auto const after = localAgentPositionMm(client->state(), fpsz::k_ego_agent_id);
                    if (before && after) {
                        smoother.onCorrection(*before, *after);
                    } else {
                        smoother.reset();  // ego (dis)appeared: nothing to ease
                    }
                    last_applied_snapshot_ns = snapshot_ns;
                }
            }
            // (2) Predict the ego locally (instant feel), pacing toward the
            // configured lead over the server (up to two steps per loop while
            // the lead ramps up, then one), and ship each STAMPED input -- the
            // tick-tag names the exact tick the server must apply it at.
            target_client_ns += k_tick_ns;
            for (int steps = 0; steps < 2 && fpsz::toNanos(client->tick()) < target_client_ns;
                 ++steps) {
                fpsz::PlayerInputState const stamped = client->predict(ego_input);
                link->client().send(fpsz::serializePlayerInput(stamped));
            }
            // (3) Server buffers the tick-tagged inputs (bots stand: no input),
            // advances, and emits a snapshot on cadence.
            for (std::vector<std::byte> const& datagram : link->server().receive()) {
                server.queueInput(fpsz::k_ego_agent_id, fpsz::deserializePlayerInput(datagram));
            }
            server.tick(&step_timing);
            std::int64_t const server_tick_index = fpsz::toNanos(server.state().tick) / k_tick_ns;
            if (server_tick_index % k_snapshot_period_ticks == 0) {
                link->server().send(server.snapshot());
            }
        } else {
            // Host renders authoritative directly: no channel, no prediction.
            server.setInput(fpsz::k_ego_agent_id, ego_input);
            server.tick(&step_timing);
        }

        // Map the physics-layer timing onto the render-layer HUD struct (the
        // "ego step" slot now covers all agents, not just the ego).
        fpsz::PhysicsTickTiming timing;
        timing.ego_step_us = step_timing.agents_step_us;
        timing.projectiles_step_us = step_timing.projectiles_step_us;
        timing.collision_resolve_us = step_timing.collision_resolve_us;
        timing.total_us = step_timing.total_us;
        timing.projectile_count = step_timing.projectile_count;
        timing_buffer->publish(timing);

        // Safeguard: if a single tick is already eating more than half its
        // 10ms budget, that's worth knowing about immediately, rate-limited so
        // a sustained overrun doesn't flood stderr.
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
                timing.projectile_count, static_cast<long long>(timing.ego_step_us),
                static_cast<long long>(timing.projectiles_step_us),
                static_cast<long long>(timing.collision_resolve_us));
            last_warn_time = now;
        }

        // Projectile pruning (despawned/expired) is stepWorld's job, done at the
        // *start* of the next tick -- so an impact this tick is still published
        // (and rendered/trailed) at its true impact point first.
        smoother.decay();
        publishWorld(rendered_world(), fpsz::k_ego_agent_id, state_buffer, bots_buffer,
                     projectile_buffer, explosion_buffer, smoother.offsetMm());

        next_tick += std::chrono::nanoseconds(k_tick_ns);
        std::this_thread::sleep_until(next_tick);
    }
}

// Shared HUD-timing publish for the networked physics threads (mirrors the
// mapping runPhysicsThread does inline).
void publishTiming(fpsz::WorldStepTiming const& step_timing,
                   fpsz::SnapshotBuffer<fpsz::PhysicsTickTiming>* timing_buffer) {
    fpsz::PhysicsTickTiming timing;
    timing.ego_step_us = step_timing.agents_step_us;
    timing.projectiles_step_us = step_timing.projectiles_step_us;
    timing.collision_resolve_us = step_timing.collision_resolve_us;
    timing.total_us = step_timing.total_us;
    timing.projectile_count = step_timing.projectile_count;
    timing_buffer->publish(timing);
}

// Listen-server host: play locally (ego = k_ego_agent_id) AND serve one joiner
// over UDP. Renders the authoritative world directly (the host has zero latency
// to its own server), so -- unlike a remote client -- it needs no prediction.
// Spawns are server-authoritative (the GameHost spawn factory resolves ground
// height); the joiner picks a spot via the bird's-eye picker and SpawnRequests
// it. The host's own respawn resets its ego in place, keeping the world (bots,
// joiner) intact so the joiner isn't disturbed.
void runHostThread(std::stop_token stop_token,
                   fpsz::SnapshotBuffer<fpsz::PlayerInputState>* input_buffer,
                   fpsz::SnapshotBuffer<LocalPlayerView>* state_buffer,
                   fpsz::SnapshotBuffer<std::vector<fpsz::PlayerState>>* bots_buffer,
                   fpsz::SnapshotBuffer<RespawnRequest>* respawn_buffer,
                   fpsz::SnapshotBuffer<std::vector<fpsz::ProjectileState>>* projectile_buffer,
                   fpsz::SnapshotBuffer<std::vector<fpsz::Explosion>>* explosion_buffer,
                   fpsz::SnapshotBuffer<fpsz::PhysicsTickTiming>* timing_buffer,
                   fpsz::GameMap const* map, fpsz::PlayerState initial_state,
                   fpsz::Slice initial_slice, std::uint16_t port) {
    fpsz::UdpChannel link(port);
    // Open port on all interfaces: only a Hello may (re)latch the served peer;
    // every other stranger datagram is dropped at the transport.
    link.setLatchFilter(static_cast<std::uint8_t>(fpsz::MessageType::k_hello));
    std::printf("[net] hosting on udp/%u -- waiting for a joiner to --connect\n", port);

    std::mt19937 bot_rng(0xB0715EEDu);
    constexpr std::size_t k_history_capacity = 256;
    constexpr int k_snapshot_period_ticks = 100 / k_snapshot_hz;

    // Server owns spawn placement: resolve the ground height for the requested
    // suit/position (the same makeSpawnState the local game uses).
    auto spawn_factory = [map](fpsz::SuitType suit, double x, double y) {
        return makeSpawnState(*map, x, y, suit);
    };

    fpsz::GameHost host(*map, makeWorld(initial_state, initial_slice, *map, bot_rng), &link,
                        spawn_factory, k_history_capacity, k_snapshot_period_ticks);
    std::uint64_t last_processed_request_id = 0;
    publishWorld(host.state(), fpsz::k_ego_agent_id, state_buffer, bots_buffer, projectile_buffer,
                 explosion_buffer);

    auto next_tick = std::chrono::steady_clock::now();
    while (!stop_token.stop_requested()) {
        RespawnRequest const respawn = respawn_buffer->read();
        if (respawn.request_id != last_processed_request_id) {
            last_processed_request_id = respawn.request_id;
            // Reset the host's own ego in place (respawn.initial_state is already
            // a proper makeSpawnState); the world/bots/joiner stay put.
            host.respawnLocal(respawn.initial_state);
        }

        host.setLocalInput(input_buffer->read());
        host.poll();  // accept a joiner / ingest its spawn + inputs
        fpsz::WorldStepTiming step_timing;
        host.tick(&step_timing);
        publishTiming(step_timing, timing_buffer);
        publishWorld(host.state(), fpsz::k_ego_agent_id, state_buffer, bots_buffer,
                     projectile_buffer, explosion_buffer);

        next_tick += std::chrono::nanoseconds(k_tick_ns);
        std::this_thread::sleep_until(next_tick);
    }
}

// Remote client: join a host, choose a spawn via the bird's-eye picker (spawns
// are server-authoritative), then predict locally + reconcile against the host's
// snapshots. Renders the predicted world; the local agent is the server-assigned
// id (found by id in publishWorld, since it isn't the vector's front). While
// unspawned (before the first spawn, or after death) the local id is the
// unspawned sentinel, so publishWorld reports "no body" and the app shows the
// bird's-eye picker.
void runClientThread(std::stop_token stop_token,
                     fpsz::SnapshotBuffer<fpsz::PlayerInputState>* input_buffer,
                     fpsz::SnapshotBuffer<LocalPlayerView>* state_buffer,
                     fpsz::SnapshotBuffer<std::vector<fpsz::PlayerState>>* bots_buffer,
                     fpsz::SnapshotBuffer<RespawnRequest>* respawn_buffer,
                     fpsz::SnapshotBuffer<std::vector<fpsz::ProjectileState>>* projectile_buffer,
                     fpsz::SnapshotBuffer<std::vector<fpsz::Explosion>>* explosion_buffer,
                     fpsz::GameMap const* map, std::string host_address, std::uint16_t port) {
    fpsz::UdpChannel link;
    link.connectTo(host_address, port);
    std::printf("[net] connecting to udp/%s:%u ...\n", host_address.c_str(), port);

    constexpr std::size_t k_input_log_capacity = 256;

    // Handshake: Hello until any Welcome arrives (connected). The first Welcome
    // is the unspawned sentinel -- we still build a client so we can render the
    // world in the bird's-eye picker while the player chooses a spawn.
    std::optional<fpsz::GameClient> client;
    std::uint64_t local_id = fpsz::k_unspawned_agent_id;
    link.send(fpsz::encodeHello());
    auto const deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    while (!client && !stop_token.stop_requested() && std::chrono::steady_clock::now() < deadline) {
        for (std::vector<std::byte> const& datagram : link.receive()) {
            try {
                if (fpsz::messageType(datagram) == fpsz::MessageType::k_welcome) {
                    local_id = fpsz::decodeWelcomeAgentId(datagram);
                    client.emplace(*map, local_id, fpsz::decodeWelcomeWorld(datagram),
                                   k_input_log_capacity);
                }
            } catch (std::exception const&) {
                // Stray/garbage datagram on an open UDP port: ignore it.
            }
        }
        if (!client) {
            link.send(fpsz::encodeHello());
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }
    }
    if (!client) {
        std::printf("[net] no response from %s:%u -- is the --host running?\n",
                    host_address.c_str(), port);
        return;
    }
    std::printf("[net] connected -- choose a spawn\n");
    publishWorld(client->state(), local_id, state_buffer, bots_buffer, projectile_buffer,
                 explosion_buffer);

    std::uint64_t last_processed_request_id = 0;
    std::int64_t last_applied_snapshot_ns = -1;
    std::int64_t last_welcome_ns = fpsz::toNanos(client->state().tick);
    // Client lead over the server, in ticks: an input tagged for tick T must be
    // on the server BEFORE it produces T, so the client predicts ahead by the
    // assumed one-way latency + jitter margin. Fixed for now (adaptive lead
    // from a measured RTT is a flagged follow-up); resynced against every
    // snapshot below, which also bounds clock drift between the two machines.
    constexpr std::int64_t k_client_lead_ticks = 6;  // 60ms assumed one-way + margin
    constexpr std::int64_t k_max_lead_ticks = 30;    // runaway clamp (stall/drift)
    constexpr int k_max_predict_steps_per_loop = 4;  // catch-up burst bound
    std::int64_t target_ns = fpsz::toNanos(client->tick()) + k_client_lead_ticks * k_tick_ns;
    // Projectiles are REMOTE entities: rendered straight from the authoritative
    // snapshot, not from the predicted world. The client predicts ~RTT ahead, so
    // stepping the host's projectiles forward through that window fast-forwards
    // them into their impact/despawn -- they vanish (while the explosion they
    // spawn survives, since it's static). Snapshotting them keeps them visible at
    // their true positions. (Own-shot prediction + interpolation is a later
    // refinement; for now remote entities update at the snapshot rate.)
    std::vector<fpsz::ProjectileState> authoritative_projectiles;
    std::vector<fpsz::Explosion> authoritative_explosions;
    // Redundant input buffer: we send the last N *stamped* inputs every packet
    // so the server can reconstruct every one despite loss/reorder (tick-tags
    // dedupe re-sends). Without this, a single-tick event -- a disc click's
    // fire edge -- is routinely dropped, while a held signal (chaingun)
    // survives.
    constexpr std::size_t k_input_redundancy = 8;
    std::deque<fpsz::PlayerInputState> input_history;
    CorrectionSmoother smoother;
    auto next_tick = std::chrono::steady_clock::now();
    while (!stop_token.stop_requested()) {
        for (std::vector<std::byte> const& datagram : link.receive()) {
            try {
                switch (fpsz::messageType(datagram)) {
                    case fpsz::MessageType::k_welcome: {
                        // (Re)spawn confirmed: adopt our (possibly new) id + world
                        // -- but only a Welcome NEWER than the last adopted one.
                        // UDP duplicates/reorders; re-adopting a stale Welcome
                        // mid-session would reset prediction to an old world.
                        fpsz::WorldState world = fpsz::decodeWelcomeWorld(datagram);
                        std::int64_t const world_ns = fpsz::toNanos(world.tick);
                        if (world_ns <= last_welcome_ns) break;
                        last_welcome_ns = world_ns;
                        local_id = fpsz::decodeWelcomeAgentId(datagram);
                        client.emplace(*map, local_id, std::move(world), k_input_log_capacity);
                        last_applied_snapshot_ns = -1;
                        authoritative_projectiles.clear();
                        authoritative_explosions.clear();
                        input_history.clear();
                        smoother.reset();  // a (re)spawn is a teleport, not a correction
                        target_ns = world_ns + k_client_lead_ticks * k_tick_ns;
                        if (local_id != fpsz::k_unspawned_agent_id) {
                            std::printf("[net] spawned as agent %llu\n",
                                        static_cast<unsigned long long>(local_id));
                        }
                        break;
                    }
                    case fpsz::MessageType::k_snapshot: {
                        fpsz::WorldState snapshot = fpsz::decodeSnapshot(datagram);
                        std::int64_t const snapshot_ns = fpsz::toNanos(snapshot.tick);
                        if (snapshot_ns > last_applied_snapshot_ns) {
                            // Remote entities (projectiles + explosions) render
                            // from the authoritative snapshot, not the predicted
                            // world: prediction fast-forwards projectiles into
                            // despawn, and predicted explosions spawn at age~0
                            // (invisible).
                            authoritative_projectiles = snapshot.projectiles;
                            authoritative_explosions = snapshot.explosions;
                            // Measure how far the reconcile moved the predicted
                            // ego; the render-side smoother eases that delta out.
                            auto const before = localAgentPositionMm(client->state(), local_id);
                            client->applySnapshot(snapshot);
                            auto const after = localAgentPositionMm(client->state(), local_id);
                            if (before && after) {
                                smoother.onCorrection(*before, *after);
                            } else {
                                smoother.reset();  // ego (dis)appeared: nothing to ease
                            }
                            last_applied_snapshot_ns = snapshot_ns;
                            // Lead resync: keep the predicted tick k_client_lead
                            // ahead of the freshest authoritative tick, clamped
                            // so a stall or clock drift can't run it away.
                            target_ns =
                                std::clamp(target_ns, snapshot_ns + k_client_lead_ticks * k_tick_ns,
                                           snapshot_ns + k_max_lead_ticks * k_tick_ns);
                        }
                        break;
                    }
                    default:
                        break;  // client never receives hello/input/spawn_request
                }
            } catch (std::exception const&) {
                // Stray/garbage datagram on an open UDP port: ignore it.
            }
        }

        // A bird's-eye spawn pick (main thread) -> ask the server to spawn us.
        RespawnRequest const respawn = respawn_buffer->read();
        if (respawn.request_id != last_processed_request_id) {
            last_processed_request_id = respawn.request_id;
            fpsz::SpawnRequestData request;
            request.suit = respawn.initial_state.suit_type;
            request.x_mm = fpsz::toMillimeters(respawn.initial_state.position.x);
            request.y_mm = 0;  // uniform shared plane (temporary: single slice at y=0)
            link.send(fpsz::encodeSpawnRequest(request));
        }

        // Predict toward the lead target: normally one step per loop, a bounded
        // burst when catching up (post-Welcome ramp / after a stall), zero when
        // ahead (server slowed / clock drift) -- the resync above re-anchors the
        // target to the authoritative tick either way. Each step logs + ships
        // the STAMPED input; the tick-tag is what the server applies it at.
        fpsz::PlayerInputState const input = input_buffer->read();
        target_ns += k_tick_ns;
        for (int steps = 0;
             steps < k_max_predict_steps_per_loop && fpsz::toNanos(client->tick()) < target_ns;
             ++steps) {
            fpsz::PlayerInputState const stamped = client->predict(input);
            input_history.push_back(stamped);
            while (input_history.size() > k_input_redundancy) input_history.pop_front();
        }
        // Ship the last N stamped inputs (redundant) so the server never misses
        // one; duplicate tags collapse server-side.
        if (!input_history.empty()) {
            link.send(fpsz::encodeInputs(
                std::vector<fpsz::PlayerInputState>(input_history.begin(), input_history.end())));
        }

        // Render predicted agents (smooth local ego) but authoritative remote
        // entities (projectiles + explosions from the snapshot, see above).
        fpsz::WorldState render_world = client->state();
        render_world.projectiles = authoritative_projectiles;
        render_world.explosions = authoritative_explosions;
        smoother.decay();
        publishWorld(render_world, local_id, state_buffer, bots_buffer, projectile_buffer,
                     explosion_buffer, smoother.offsetMm());

        next_tick += std::chrono::nanoseconds(k_tick_ns);
        std::this_thread::sleep_until(next_tick);
    }
}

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
    fpsz::PlayerState const initial_state = makeSpawnState(map, 0.0, 0.0, fpsz::SuitType::k_light);

    fpsz::SnapshotBuffer<fpsz::PlayerInputState> input_buffer;
    fpsz::SnapshotBuffer<LocalPlayerView> state_buffer;
    fpsz::SnapshotBuffer<std::vector<fpsz::PlayerState>> bots_buffer;
    fpsz::SnapshotBuffer<RespawnRequest> respawn_buffer;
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
                std::jthread(runPhysicsThread, &input_buffer, &state_buffer, &bots_buffer,
                             &respawn_buffer, &projectile_buffer, &explosion_buffer, &timing_buffer,
                             &map, initial_state, active_slice);
            break;
        case NetMode::k_host:
            physics_thread =
                std::jthread(runHostThread, &input_buffer, &state_buffer, &bots_buffer,
                             &respawn_buffer, &projectile_buffer, &explosion_buffer, &timing_buffer,
                             &map, initial_state, active_slice, net.port);
            break;
        case NetMode::k_client:
            physics_thread = std::jthread(runClientThread, &input_buffer, &state_buffer,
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

        LocalPlayerView const local_view = state_buffer.read();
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
        // "No body" (unspawned client / pruned dead joiner) is explicit via
        // has_body now, no longer inferred from a forced armor 0.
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
            trail.push_back(fpsz::TrailEntry{snapshot_ns, toRenderVec3i(snapshot.position)});
            last_trail_tick_ns = snapshot_ns;
        }
        while (!trail.empty() && snapshot_ns - trail.front().timestamp_ns >= k_trail_lifetime_ns) {
            trail.pop_front();
        }

        if (snapshot_ns != last_projectile_trail_tick_ns) {
            for (fpsz::ProjectileState const& projectile : projectiles) {
                projectile_trails[projectile.id].push_back(fpsz::TrailEntry{
                    snapshot_ns, toRenderVec3i(projectile.position), projectile.kind});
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
