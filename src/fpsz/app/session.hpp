#pragma once

#include <cstdint>
#include <stop_token>
#include <string>
#include <unordered_set>
#include <vector>

#include "src/fpsz/audio/sound.hpp"
#include "src/fpsz/core/types.hpp"
#include "src/fpsz/core/units.hpp"
#include "src/fpsz/physics/explosion.hpp"
#include "src/fpsz/physics/movement_constraint.hpp"
#include "src/fpsz/physics/projectile.hpp"
#include "src/fpsz/physics/state.hpp"
#include "src/fpsz/physics/suit.hpp"
#include "src/fpsz/physics/world_state.hpp"
#include "src/fpsz/render_api/view_state.hpp"  // PhysicsTickTiming (SDL-free view contract)
#include "src/fpsz/sync/latched_input_buffer.hpp"
#include "src/fpsz/sync/snapshot_buffer.hpp"
#include "src/fpsz/world/map_data.hpp"

namespace fpsz {

// The session layer: the three per-net-role simulation thread mains, plus the
// tiny types they exchange with the render thread. main.cpp keeps only the
// app shell (SDL/ImGui window, input sampling, the render loop); everything
// here is SDL-free, so a session can eventually be driven headlessly. Session
// tuning constants (k_simulated_ping_ms, k_snapshot_hz, client lead, ...) live
// at the top of session.cpp; folding them into GameConfig is tracked in
// ISSUES.md.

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

// Sent from the main thread to the session thread when the local player
// confirms a spawn, so the session can announce it to the server (k_spawn_marker
// -> broadcast as k_spawn_markers). Join-metadata-like, NEVER sim state: it
// only drives other clients' spawn-marker overlays. Same request_id dedup
// pattern as RespawnRequest (0 = never requested). Direction is a horizontal
// unit vector; the session rounds it to the wire's milli-units.
struct SpawnMarkerRequest {
    std::uint64_t request_id = 0;
    Vec3d origin;
    Vec3d direction{1.0, 0.0, 0.0};
    SuitType suit = SuitType::k_light;
    bool spawning = false;  // true only while this player's respawn countdown runs
};

// One other player's chosen spawn, published to the render thread (the
// spawn-markers buffer) so the map-select overlay can draw everyone's markers.
// The LOCAL player's own marker is drawn from its remembered spawn, not this --
// the session filters the local agent out before publishing.
struct SpawnMarkerTag {
    std::uint64_t agent_id = 0;
    Vec3d origin;
    Vec3d direction{1.0, 0.0, 0.0};
    SuitType suit = SuitType::k_light;
    bool spawning = false;  // render a "spawning in" ghost sphere while true
};

// Sent from the main thread to the physics thread to switch the session's
// movement mode -- clamped (fixed slice) <-> free heading -- live, mid-life:
// the view toggle's sim-side half. Same request_id pattern as RespawnRequest
// (SnapshotBuffer::read() always returns *something*; the id tells "a new
// switch" apart from "the buffer still holds the last one"; 0 = never
// requested). Applied at the physics loop's top, so the constraint only ever
// changes at a tick boundary. When the constraint carries a plane, that plane
// becomes the world's slice (the app's re-clamp through the ego's current
// position). LOCAL play and the listen-HOST both own their clamp through this
// channel (the host announces the change to its joiner via SessionInfo); a
// pure CLIENT does not -- its clamp is fixed by the server's announcement.
struct ConstraintRequest {
    std::uint64_t request_id = 0;
    MovementConstraint constraint;
};

// What a networked client learns about the session's movement mode, published
// from the session thread to the app so it can gate the view toggles: an
// unclamped session lets the client's view drive a free heading (third/first),
// a clamped one locks the heading regardless of view. The server announces
// this (k_session_info); local play never uses it (the app owns its clamp).
struct SessionInfo {
    bool unclamped = false;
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
    int effect_r = 0;
    int effect_g = 0;
    int effect_b = 0;
};

// Sent from the main thread to the session thread when the player edits their
// name/color/effect_color in the config menu -- lets identity apply live
// instead of waiting for a restart. Same request_id pattern as RespawnRequest/
// ConstraintRequest above (0 = never requested).
struct IdentityRequest {
    std::uint64_t request_id = 0;
    PlayerIdentity identity;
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
    int effect_r = 0;
    int effect_g = 0;
    int effect_b = 0;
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

// The local player's last CONFIRMED hit -- their own shot damaged another
// agent, per a tick's WorldStepEvents.damage -- published by the
// authoritative session paths (local play, listen host) for the render
// thread's hit-marker overlay. `hit_at_ns` follows nowNs()'s steady_clock
// convention (session.cpp); `available` distinguishes "never yet" from an
// honest 0ns sample, same as NetworkPing. A networked CLIENT has no per-hit
// damage events (not sent over the wire) so this buffer never publishes there.
struct HitConfirmation {
    bool available = false;
    std::int64_t hit_at_ns = 0;
};

// Whether `event` confirms the LOCAL player's own shot landed on someone else
// -- source is `local_agent_id` and it isn't self-damage (source_owner ==
// target_agent, e.g. a disc jump catching its own blast). Pure; the session
// loops call it once per tick's damage events to decide whether to publish a
// HitConfirmation.
bool isLocalConfirmedHit(DamageEvent const& event, std::uint64_t local_agent_id);

// One explosion the look-ahead sound lead predicts within its window: the
// detonating projectile's stable id and how many ticks past "now" it lands, so
// the caller can stamp the sound at the true future wall-clock time. Carries
// the kind + blast position too, so the pre-scheduled sound has the same timbre
// and placement the authoritative detonation would.
struct PredictedExplosion {
    std::uint64_t projectile_id = 0;
    int ticks_ahead = 0;
    ProjectileKind kind = ProjectileKind::k_test_ball;
    Vec3Point<ExactLength> position;
};

// Steps a COPY of an authoritative world forward `lookahead_ticks` with held
// input and returns the explosions it predicts, each tagged with the detonating
// projectile and how far ahead it lands. `already_scheduled` dedups across ticks
// and against the authoritative play: an id already present is skipped, a newly
// predicted one is inserted. The copy is discarded -- authoritative state is
// never mutated. Empty when no projectiles are aloft. Pure (no clock/IO); the
// session wiring turns each ticks_ahead into a play_at_ns and queues the sound.
std::vector<PredictedExplosion> lookAheadExplosions(
    WorldState world, WorldInput const& held_input, GameMap const& map, int lookahead_ticks,
    std::unordered_set<std::uint64_t>* already_scheduled);

// Builds a fresh spawn PlayerState for the suit at (x, y) mm: ground height
// resolved from the map, flying-start height above it, full energy/armor.
// Used by the local respawn flow (main thread), the session threads' world
// composition, and the host's server-side spawn factory.
PlayerState makeSpawnState(GameMap const& map, double spawn_x, double spawn_y, SuitType suit_type);

// The dedicated headless server -- the `--serve` runnable and the config
// panel's Serve tab: the PURE authoritative side (no ego, no window; bots +
// one joiner slot served over UDP -- the first step toward full client/server
// separation). `session_constraint` is the served session's clamp (default
// free heading), applied to the world and announced to joiners. Blocks
// forever; terminate the process to stop.
void runDedicatedServer(GameMap const* map, ServeSettings serve_settings, std::uint16_t port,
                        MovementConstraint session_constraint);

// Local single-player (with the simulated-ping client path, see session.cpp):
// hosts the authoritative GameServer in-process and renders either it (ping 0)
// or a predicting GameClient reconciling over a LoopbackLink.
// `constraint_buffer` is the movement-mode switch channel (ConstraintRequest
// above) -- local play only; the host/client threads don't have one.
// `hit_buffer` is the hit-marker seam (HitConfirmation above). `identity_buffer`
// is the live name/color update channel (IdentityRequest above).
void runPhysicsThread(std::stop_token stop_token, LatchedInputBuffer* input_buffer,
                      SnapshotBuffer<LocalPlayerView>* state_buffer,
                      SnapshotBuffer<std::vector<PlayerState>>* bots_buffer,
                      SnapshotBuffer<RespawnRequest>* respawn_buffer,
                      SnapshotBuffer<IdentityRequest>* identity_buffer,
                      SnapshotBuffer<ConstraintRequest>* constraint_buffer,
                      SnapshotBuffer<std::vector<ProjectileState>>* projectile_buffer,
                      SnapshotBuffer<std::vector<Explosion>>* explosion_buffer,
                      SnapshotBuffer<PhysicsTickTiming>* timing_buffer,
                      SnapshotBuffer<std::vector<PlayerTag>>* roster_buffer,
                      SnapshotBuffer<std::vector<PlayerScore>>* stats_buffer,
                      SnapshotBuffer<NetworkPing>* ping_buffer,
                      SnapshotBuffer<HitConfirmation>* hit_buffer, SoundQueue* sound_queue,
                      LoopQueue* loop_queue, GameMap const* map, PlayerState initial_state,
                      Slice initial_slice, PlayerIdentity local_identity);

// Listen-server host: play locally (ego = k_ego_agent_id) AND serve one joiner
// over UDP; renders the authoritative world directly (zero self-latency).
// `constraint_buffer` is the live movement-mode switch (the host owns its
// clamp, exactly like local play); the change is announced to the joiner.
// `hit_buffer` is the hit-marker seam (HitConfirmation above). `identity_buffer`
// is the live name/color update channel (IdentityRequest above): re-applied via
// GameHost::setLocalIdentity, which re-broadcasts the roster to the joiner.
void runHostThread(std::stop_token stop_token, LatchedInputBuffer* input_buffer,
                   SnapshotBuffer<LocalPlayerView>* state_buffer,
                   SnapshotBuffer<std::vector<PlayerState>>* bots_buffer,
                   SnapshotBuffer<RespawnRequest>* respawn_buffer,
                   SnapshotBuffer<IdentityRequest>* identity_buffer,
                   SnapshotBuffer<ConstraintRequest>* constraint_buffer,
                   SnapshotBuffer<std::vector<ProjectileState>>* projectile_buffer,
                   SnapshotBuffer<std::vector<Explosion>>* explosion_buffer,
                   SnapshotBuffer<PhysicsTickTiming>* timing_buffer,
                   SnapshotBuffer<std::vector<PlayerTag>>* roster_buffer,
                   SnapshotBuffer<std::vector<PlayerScore>>* stats_buffer,
                   SnapshotBuffer<SpawnMarkerRequest>* spawn_marker_buffer,
                   SnapshotBuffer<std::vector<SpawnMarkerTag>>* spawn_markers_buffer,
                   SnapshotBuffer<HitConfirmation>* hit_buffer, SoundQueue* sound_queue,
                   LoopQueue* loop_queue, GameMap const* map, PlayerState initial_state,
                   Slice initial_slice, PlayerIdentity local_identity, ServeSettings serve_settings,
                   std::uint16_t port, MovementConstraint session_constraint);

// Remote client: join a host over UDP, spawn via the bird's-eye picker
// (server-authoritative), then predict locally + reconcile against snapshots.
// `hit_buffer` is the hit-marker seam: a client has no per-hit damage events of
// its own, so the host sends a k_hit_confirm one-shot when the client's shot
// lands (published as a HitConfirmation on receipt). `identity_buffer` is the
// live name/color update channel (IdentityRequest above): a change re-sends
// k_player_info to the host, which re-broadcasts the roster.
void runClientThread(std::stop_token stop_token, LatchedInputBuffer* input_buffer,
                     SnapshotBuffer<LocalPlayerView>* state_buffer,
                     SnapshotBuffer<std::vector<PlayerState>>* bots_buffer,
                     SnapshotBuffer<RespawnRequest>* respawn_buffer,
                     SnapshotBuffer<IdentityRequest>* identity_buffer,
                     SnapshotBuffer<std::vector<ProjectileState>>* projectile_buffer,
                     SnapshotBuffer<std::vector<Explosion>>* explosion_buffer,
                     SnapshotBuffer<std::vector<PlayerTag>>* roster_buffer,
                     SnapshotBuffer<std::vector<PlayerScore>>* stats_buffer,
                     SnapshotBuffer<SpawnMarkerRequest>* spawn_marker_buffer,
                     SnapshotBuffer<std::vector<SpawnMarkerTag>>* spawn_markers_buffer,
                     SnapshotBuffer<SessionInfo>* session_info_buffer,
                     SnapshotBuffer<NetworkPing>* ping_buffer,
                     SnapshotBuffer<HitConfirmation>* hit_buffer, SoundQueue* sound_queue,
                     LoopQueue* loop_queue, GameMap const* map, std::string host_address,
                     std::uint16_t port, PlayerIdentity local_identity);

}  // namespace fpsz
