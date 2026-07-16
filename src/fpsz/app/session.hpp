#pragma once

#include <cstdint>
#include <stop_token>
#include <string>
#include <vector>

#include "src/fpsz/audio/sound.hpp"
#include "src/fpsz/core/types.hpp"
#include "src/fpsz/core/units.hpp"
#include "src/fpsz/physics/explosion.hpp"
#include "src/fpsz/physics/movement_constraint.hpp"
#include "src/fpsz/physics/projectile.hpp"
#include "src/fpsz/physics/state.hpp"
#include "src/fpsz/physics/suit.hpp"
#include "src/fpsz/render/hud.hpp"  // PhysicsTickTiming (the header is SDL-free)
#include "src/fpsz/sync/latched_input_buffer.hpp"
#include "src/fpsz/sync/snapshot_buffer.hpp"
#include "src/fpsz/world/map_data.hpp"

namespace fpsz {

// The session layer: the three per-net-role simulation thread mains that used
// to live inline in main.cpp, plus the tiny types they exchange with the
// render thread. main.cpp keeps only the app shell (SDL/ImGui window, input
// sampling, the render loop); everything here is SDL-free, so a session can
// eventually be driven headlessly. Session tuning constants
// (k_simulated_ping_ms, k_snapshot_hz, client lead, ...) live at the top of
// session.cpp until Phase 5 moves them into GameConfig.

// Sent from the main thread to the physics thread to reset its state and
// reorient the playable slice. request_id is bumped on every new request
// so the physics thread can tell "a new respawn happened" apart from
// "the buffer still holds the last one" (SnapshotBuffer::read() always
// returns *something*).
struct RespawnRequest {
    std::uint64_t request_id = 0;
    PlayerState initial_state;
    Slice slice;
};

// Sent from the main thread to the physics thread to switch the session's
// movement mode -- clamped (fixed slice) <-> free heading -- live, mid-life
// (docs/PLAN-first-person.md, Phase 2: the view toggle's sim-side half).
// Same request_id pattern as RespawnRequest (SnapshotBuffer::read() always
// returns *something*; the id tells "a new switch" apart from "the buffer
// still holds the last one"; 0 = never requested). Applied at the physics
// loop's top, so the constraint only ever changes at a tick boundary. When
// the constraint carries a plane, that plane becomes the world's slice (the
// app's re-clamp through the ego's current position). LOCAL play only this
// phase -- the host/client threads don't take this channel; networked
// sessions stay clamped until Phase 4's server-announced clamp.
struct ConstraintRequest {
    std::uint64_t request_id = 0;
    MovementConstraint constraint;
};

// What the render thread sees of the locally-controlled agent. `has_body`
// makes "no local agent in the world" (unspawned client, dead-and-pruned
// agent) explicit -- death/respawn UI keys on it, never on a faked armor
// value (armor is still zeroed without a body, but purely for HUD display).
struct LocalPlayerView {
    PlayerState state;
    bool has_body = false;
};

// The locally-controlled player's display identity, from GameConfig -- join
// metadata, never sim state. In networked play the client announces it to the
// host (k_player_info) and the host broadcasts the known set (k_roster), so
// every screen shows the same names/colors.
struct PlayerIdentity {
    std::string name;
    int color_r = 0;
    int color_g = 0;
    int color_b = 0;
};

// One known player's display identity, published to the render thread (the
// roster buffer). Agents WITHOUT an entry are bots; the render derives
// "bot_<suit>" for them locally on every machine.
struct PlayerTag {
    std::uint64_t agent_id = 0;
    std::string name;
    int color_r = 0;
    int color_g = 0;
    int color_b = 0;
};

// One agent's scoreboard row, published to the render thread. Server-
// authoritative (from GameServer stats); the render joins it with the roster
// by agent_id for names/colors. Bots have rows too (named bot_<suit>).
struct PlayerScore {
    std::uint64_t agent_id = 0;
    std::int64_t kills = 0;
    std::int64_t deaths = 0;
    std::int64_t damage_dealt = 0;
    std::int64_t damage_taken = 0;
    std::int32_t top_speed_mm_s = 0;
};

// Render/trail boundary: the typed authoritative position (affine point,
// mm int64) down to the render layer's raw-mm Vec3i, the spatial analogue
// of toNanos for the trail timestamps. Render-side coords are deliberately
// untyped (out of the physics-migration's scope), crossed here. Shared by
// the session threads (correction measuring) and main.cpp (trails).
inline Vec3i toRenderVec3i(Vec3Point<ExactLength> const& p) {
    return Vec3i{toMillimeters(p.x), toMillimeters(p.y), toMillimeters(p.z)};
}

// What a serving session advertises to server browsers (the Play tab's query;
// answered out-of-band at the transport, see UdpChannel::setQueryResponder).
struct ServeSettings {
    std::string server_name;
    std::string map_name;
    int max_players = 8;
};

// Builds a fresh spawn PlayerState for the suit at (x, y) mm: ground height
// resolved from the map, flying-start height above it, full energy/armor.
// Used by the local respawn flow (main thread), the session threads' world
// composition, and the host's server-side spawn factory.
PlayerState makeSpawnState(GameMap const& map, double spawn_x, double spawn_y, SuitType suit_type);

// The dedicated headless server -- the `--serve` runnable and the config
// panel's Serve tab: the PURE authoritative side (no ego, no window; bots +
// one joiner slot served over UDP -- the first step toward full client/server
// separation). Blocks forever; terminate the process to stop.
void runDedicatedServer(GameMap const* map, ServeSettings serve_settings, std::uint16_t port);

// Local single-player (with the simulated-ping client path, see session.cpp):
// hosts the authoritative GameServer in-process and renders either it (ping 0)
// or a predicting GameClient reconciling over a LoopbackLink.
// `constraint_buffer` is the movement-mode switch channel (ConstraintRequest
// above) -- local play only; the host/client threads don't have one.
void runPhysicsThread(std::stop_token stop_token, LatchedInputBuffer* input_buffer,
                      SnapshotBuffer<LocalPlayerView>* state_buffer,
                      SnapshotBuffer<std::vector<PlayerState>>* bots_buffer,
                      SnapshotBuffer<RespawnRequest>* respawn_buffer,
                      SnapshotBuffer<ConstraintRequest>* constraint_buffer,
                      SnapshotBuffer<std::vector<ProjectileState>>* projectile_buffer,
                      SnapshotBuffer<std::vector<Explosion>>* explosion_buffer,
                      SnapshotBuffer<PhysicsTickTiming>* timing_buffer,
                      SnapshotBuffer<std::vector<PlayerTag>>* roster_buffer,
                      SnapshotBuffer<std::vector<PlayerScore>>* stats_buffer,
                      SoundQueue* sound_queue, GameMap const* map, PlayerState initial_state,
                      Slice initial_slice, PlayerIdentity local_identity);

// Listen-server host: play locally (ego = k_ego_agent_id) AND serve one joiner
// over UDP; renders the authoritative world directly (zero self-latency).
void runHostThread(std::stop_token stop_token, LatchedInputBuffer* input_buffer,
                   SnapshotBuffer<LocalPlayerView>* state_buffer,
                   SnapshotBuffer<std::vector<PlayerState>>* bots_buffer,
                   SnapshotBuffer<RespawnRequest>* respawn_buffer,
                   SnapshotBuffer<std::vector<ProjectileState>>* projectile_buffer,
                   SnapshotBuffer<std::vector<Explosion>>* explosion_buffer,
                   SnapshotBuffer<PhysicsTickTiming>* timing_buffer,
                   SnapshotBuffer<std::vector<PlayerTag>>* roster_buffer,
                   SnapshotBuffer<std::vector<PlayerScore>>* stats_buffer, SoundQueue* sound_queue,
                   GameMap const* map, PlayerState initial_state, Slice initial_slice,
                   PlayerIdentity local_identity, ServeSettings serve_settings, std::uint16_t port);

// Remote client: join a host over UDP, spawn via the bird's-eye picker
// (server-authoritative), then predict locally + reconcile against snapshots.
void runClientThread(std::stop_token stop_token, LatchedInputBuffer* input_buffer,
                     SnapshotBuffer<LocalPlayerView>* state_buffer,
                     SnapshotBuffer<std::vector<PlayerState>>* bots_buffer,
                     SnapshotBuffer<RespawnRequest>* respawn_buffer,
                     SnapshotBuffer<std::vector<ProjectileState>>* projectile_buffer,
                     SnapshotBuffer<std::vector<Explosion>>* explosion_buffer,
                     SnapshotBuffer<std::vector<PlayerTag>>* roster_buffer,
                     SnapshotBuffer<std::vector<PlayerScore>>* stats_buffer,
                     SoundQueue* sound_queue, GameMap const* map, std::string host_address,
                     std::uint16_t port, PlayerIdentity local_identity);

}  // namespace fpsz
