# PLAN-death-respawn-server: the host gives a dead player its held body in the death's tick

Status: ready
Branch: feature/death-respawn
Pair: normal
Backlog source: the developer's request of 2026-12-20, quoted in `docs/plans/PLAN-RUNWAY-death-respawn.md` (piece DR-1; decisions D2, D3, D10).
Concept sources: guidance/unbound - gameplay.csv row "respawn (k-out),there is a bind for suiciding and respawning; ..." (K stays suicide and release; nothing here changes it).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Today a dead player's next body exists only if its client asks for it after seeing the death, and every refusal on that path is silent to the client; the 2026-12-16 playtest found players stuck without a body.
After this plan the host (listen or dedicated) gives every dead human its body, held until release, in the very tick it died, at its last spawn pick and loadout; when it cannot, the player's client gets a typed `k_respawn_refused`, as it does for a refused spawn request.
This is the server half of "always a body"; the session and shell pieces build on it.

## Scope

- In: a death respawn step in `GameHost::tick` for the ego and every joiner; the new message `k_respawn_refused` (type, reason enum, encode, decode); sending it for a refused death respawn and for a refused non-reserve spawn request; a refusal counter for the host's ego (`GameHost::localRespawnRefusals`); one new server line for the round gate.
- Out: local play (piece DR-2), the session view and the client's handling of the message (DR-2), the shell (DR-3, DR-4). Bots (they do not respawn, D10). `k_shootout` (its fighter flow stays). The spectator gate's Welcome-like answer (ISSUE 26-08-04-11 (b)) stays as it is: a ladder entrant's pick while waiting for promotion is a no-op by design and must not read as a refusal. Keeping the hold on a re-placement (D8 keeps today's reset).

## Current state

- `src/unbound/server/game_host.hpp` / `.cpp`:
  - `GameHost::tick` (`game_host.cpp` around line 2340): after the server step it applies `k_up_next` promotions (`spawnPromoted`), then, in every mode but `k_shootout`, the go-live respawn `respawnForLive()` on the warmup -> live tick, then builds the tick's net events (`toNetEvents(m_server.events())`) and snapshots.
  - `respawnForLive()` (`game_host.cpp` line 382) is the model for this plan: per agent, request = the ego's `m_local_last_spawn_request` or the joiner's `Joiner::last_spawn_request`; `selectSpawn(m_server.map(), teamOf(id), zoneOwners(), hint x/y, reservationsExcept(id), m_reservation_mm, constraint plane)`; spawn marker updated (`m_local_spawn_marker` or `joiner->spawn_marker`, `m_spawn_markers_dirty`); `m_server.resetAgent(id, m_spawn_factory(loadout, x, y))`; a joiner gets one plain `k_welcome` (`encodeWelcome(id, m_server.state(), m_map_generation, joiner->reliable.epoch(), actionSeqFloor(joiner->action_seq_taken))` through `m_link->sendTo`).
  - `m_spawn_factory` stamps the session's hold: `makeSpawnState(map, x, y, loadout, spawnHoldFromDelay(respawn_delay_s))` (`session/host_session.cpp` line 133).
  - `Joiner::last_spawn_request` is recorded for every spawn request, reserve-only included (`placeSpawnRequest`); `m_local_last_spawn_request` likewise in `respawnLocal`, with `m_local_picked_once`.
  - `applySpawnRequest` (line 1517): a `spawnRefusalFor` refusal sends `spawnRefusalLine` as a server line and a Welcome; a respawn of an existing id calls `m_server.resetAgent` and ignores its result, then sends a Welcome.
  - `respawnLocal` (line 1109): a refusal delivers the line as private chat; `resetAgent`'s result is ignored.
- `GameServer::resetAgent` (`server/game_server.hpp` line 272) returns false when a silent gate refused (spectator, elimination, shootout gate, `spawnRefusalFor`). `GameServer::events().deaths` (`WorldStepEvents`, `unbound/state/events.hpp` `DeathEvent::victim`) lists the tick's deaths; `stepWorld` has already removed each victim's body.
- `src/unbound/net/messages.hpp`: `MessageType` ends at `k_poll_state = 46`, `k_num_messages`; `decodeJoinRefused` is the model for a one-byte reason message.
- `src/unbound/rules/spawn_gate.hpp`: `SpawnRefusalKind { k_no_lives, k_suit_full }`, `spawnRefusalLine`.
- ISSUE 26-08-04-11 (`docs/issues/low-26-08-04-11-join-funnel-spawn-identity.md`) keeps both items; its code link (`game_host.cpp` line 1703) stays.

## Design

Modules: `//src/unbound/net:messages`, `//src/unbound/server:game_host` and one constant in `//src/unbound/rules` (`rules/spawn_gate.hpp`, beside `spawnRefusalLine`, so local play can use it too). No new dependency edge (`server` and `session` already use `net` and `rules`). No sim, kernel or snapshot change.

### The message

`k_respawn_refused = 47` in `MessageType`, before `k_num_messages`: server -> one client, over that client's reliable stream; never fed to the record feed. Payload one byte, a `RespawnRefusalReason`.

### The death respawn (GameHost::tick)

Runs in every mode but `k_shootout`, after the go-live respawn (so a player who died on the go-live tick still gets its held body) and before the tick's net events and snapshots. For each `DeathEvent` of `m_server.events().deaths`, in order, whose `victim` is the ego (only once `m_local_picked_once`) or the agent of a joiner, and which has no body in `m_server.state()`:

1. request = `m_local_last_spawn_request` (ego) or `joiner.last_spawn_request`; `reserve_only` and `hold_until_release` of the request are ignored. None: refused, reason `k_no_spot`.
2. point = `selectSpawn(...)` exactly as `respawnForLive` calls it, hint = the request's x/y.
3. `spawnRefusalFor(id, teamOf(id), request.loadout.suit)` has a value: refused, reason from its kind; the joiner gets `spawnRefusalLine` as a server line (`sendServerLines`), the ego as private chat (`deliverPrivateChat`), as for a refused request today.
4. spawn = `m_spawn_factory(request.loadout, point.x_mm, point.y_mm)` with `spawn.spawn.hold_until_release = true`; `resetAgent(id, spawn)` false: refused, reason `k_round`, with the new server line `k_respawn_round_line`.
5. Built: the spawn marker becomes the point with the request's direction and suit (as `respawnForLive`), `m_spawn_markers_dirty`; a joiner gets one plain `k_welcome` (as `respawnForLive`).
6. Refused: a joiner gets `encodeRespawnRefused(reason)` over `joiner.reliable`; the ego adds one to `m_local_respawn_refusals`.

A session hold of 0 (`respawn_delay_s = 0`) gives a body whose hold is 0: it is live at once and `hold_until_release` is inert (physics), as a re-spawn with a zero hold is today.

### Refused spawn requests

- `applySpawnRequest`: a `spawnRefusalFor` refusal of a non-reserve request also sends `k_respawn_refused` (its reason) over the joiner's reliable stream, after the line and before the Welcome (both kept). A non-reserve request for an existing id whose `resetAgent` returns false while `teamOf(id) != k_spectator_team` sends `k_respawn_refused(k_round)` and the round line; the Welcome is kept. A spectator's request stays as it is (no refusal: a ladder entrant's pick is replayed on promotion).
- `respawnLocal` (ego, not reserve-only): a `spawnRefusalFor` refusal, or `resetAgent` false while the ego is not on `k_spectator_team`, adds one to `m_local_respawn_refusals` (the existing private chat line stays; the round case also delivers `k_respawn_round_line`).

### Numbers

`k_respawn_round_line` = "you are out until the next round" (engineering: plain wording, matches the lowercase server lines in `spawnRefusalLine`). No timing constant: the body is built in the death's tick, its hold is the session's (`respawn_delay_s`, default 3.0 s, `config/game_config.hpp`).

### Public API sketch

`src/unbound/net/messages.hpp`:

```cpp
    k_respawn_refused = 47,  ///< server -> one client: no body for its spawn request or death (reliable)

/// \brief Why the server gave a player no body for a non-reserve spawn request or after a death.
enum class RespawnRefusalReason : std::uint8_t {
    k_no_spot = 0,    ///< a death with no spawn request on record to respawn at
    k_no_lives = 1,   ///< SpawnRefusalKind::k_no_lives: the team is out of lives
    k_suit_full = 2,  ///< SpawnRefusalKind::k_suit_full: the team's cap for the suit is reached
    k_round = 3,      ///< GameServer::resetAgent refused off the spectator team (out of the round)
};

/// \brief A k_respawn_refused datagram: the type byte, then the reason byte.
/// \detail Send it through net/reliable_stream to the refused player only.
std::vector<std::byte> encodeRespawnRefused(RespawnRefusalReason reason);

/// \brief Decodes a k_respawn_refused datagram; the inverse of encodeRespawnRefused.
/// \detail Throws std::runtime_error on a wrong type tag, a datagram without a reason byte ("net
///   message: truncated respawn refusal"), or a reason byte above 3 ("net message: unknown
///   respawn refusal reason"). Bytes after the reason byte are not read.
RespawnRefusalReason decodeRespawnRefused(std::vector<std::byte> const& datagram);
```

`src/unbound/rules/spawn_gate.hpp`:

```cpp
/// \brief The server line a player gets when a spawn request or a death respawn is refused
///   because it is out of the current round.
inline constexpr std::string_view k_respawn_round_line = "you are out until the next round";
```

`src/unbound/server/game_host.hpp` (also add the "Death respawn" paragraph to `tick()`'s Doxygen, the refusal sentences to the k_spawn_request list in the class Doxygen and to `respawnLocal`'s):

```cpp
    /// \detail Death respawn: in every mode but k_shootout, after the go-live respawn and before
    ///   the tick's game events and snapshots, every DeathEvent of the tick whose victim is the
    ///   ego (once it has picked a spawn: respawnLocal ran) or a joiner's agent, and that has no
    ///   body after the step, is answered in this tick: with the victim's last spawn request
    ///   (the ego's last respawnLocal, a joiner's last k_spawn_request, reserve-only ones
    ///   included; its reserve_only and hold_until_release ignored) the victim gets the spawn
    ///   factory's body for that request's loadout at selectSpawn(map, its team, zone owners,
    ///   the request's x/y, reservationsExcept(it), reservation distance, constraint plane), with
    ///   spawn.hold_until_release set, through GameServer::resetAgent; its spawn marker becomes
    ///   that point and a joiner is sent one plain k_welcome, as the go-live respawn does. It is
    ///   refused, and nothing changes in the world, when there is no request (k_no_spot),
    ///   spawnRefusalFor refuses the request's suit (k_no_lives or k_suit_full; the refusal line
    ///   goes to the victim as for a refused request) or resetAgent returns false (k_round; the
    ///   victim gets k_respawn_round_line). A refused joiner is sent one k_respawn_refused with
    ///   the reason over its reliable stream; a refused ego adds one to localRespawnRefusals().
    ///   Bots are never answered. Never fed to the record feed.

    /// \brief How many times the ego got no body since construction: a non-reserve respawnLocal
    ///   refused by spawnRefusalFor, or by resetAgent while the ego is not a spectator, and every
    ///   refused death respawn of the ego (see tick()). Never decreases.
    [[nodiscard]] std::uint32_t localRespawnRefusals() const;
```

### Blast radius

- `//src/unbound/net:messages` (253 dependents): one enum value, one enum, two functions. Its own step (step 1), built alone before anything uses it.
- `//src/unbound/server:game_host` (88 dependents): the tick step, the two refusal paths, the counter. Step 2.
- `rules/spawn_gate.hpp`: one constant, in step 1.
- Changed files: `net/messages.hpp`, `net/messages.cpp`, `rules/spawn_gate.hpp`, `server/game_host.hpp`, `server/game_host.cpp`. Three modules (one of them a single constant), about 40 coder turns.

### Derived data

None: no snapshot, kernel, map or hold-table change. The wire gains a message type; the game version is cut at the branch's merge into `main` (runway). Old client recordings never contain the type.

## Acceptance criteria

- A joiner whose agent dies (killed, suicide through `k_suicide_request`, crater) in ctf or ffa has, in the first snapshot after the death tick, a body with its id at its last pick (as `selectSpawn` places it), with the last request's suit, `spawn.hold_until_release` true and `spawn_hold_remaining_ns` equal to the factory's hold minus the ticks stepped since; the joiner received exactly one `k_welcome` for that body and no `k_respawn_refused`.
- The same holds for the listen host's ego (no Welcome; `localRespawnRefusals()` unchanged).
- A bot that dies gets no body. In `k_shootout` no death respawn runs.
- A joiner whose team is out of lives (k_lives scoring) gets no body after its death, one `k_respawn_refused(k_no_lives)` and the refusal line; the ego in the same case adds one to `localRespawnRefusals()`.
- A joiner's non-reserve spawn request refused by `spawnRefusalFor` sends `k_respawn_refused` with the matching reason (the line and Welcome still go out). A reserve-only request never sends one. A spectator's request never sends one.
- `encodeRespawnRefused` / `decodeRespawnRefused` round-trip every reason; the decoder throws as documented.
- `k_respawn_refused` never reaches the record feed.

## Test contract

- `decodeRespawnRefused`: each of the four reasons round-trips; wrong type tag, empty payload and byte 4 throw `std::runtime_error`; trailing bytes are ignored.
- `GameHost` (loopback link, a joiner and the ego; `game_host_test.cc` style), classes:
  1. joiner killed in ffa -> held body in the same tick at the last request's spot and loadout, hold_until_release, one Welcome;
  2. joiner whose last request was reserve-only (an M re-pick while alive) -> the held body at that newer spot and loadout;
  3. ego killed after a respawnLocal -> held body, counter unchanged; ego killed without ever picking (`m_local_picked_once` false) -> no body, nothing counted;
  4. k_lives team at 0 -> no body, one k_respawn_refused(k_no_lives) to the joiner, the ego's counter +1;
  5. suit cap: the request's suit is at the team's cap (a teammate's body holds the slot) -> k_suit_full;
  6. a bot's death -> no body, nothing sent;
  7. k_shootout -> no death respawn;
  8. warmup -> live go-live tick with a death in it -> the dead player ends the tick with the held body (go-live first, then the death respawn);
  9. a released held body (`k_spawn_release`) becomes live as today.
- Smoke (`//:smoke` style, loopback host and one joined client through the real client thread is DR-2's; here a `GameHost` with a real `LoopbackLink` joiner driven by encoded datagrams): spawn, kill the joiner, assert the held body and the Welcome, send `k_spawn_release`, assert live within two ticks after the hold ran out.
- Do not test: the line's wording, the factory's hold value beyond "the factory's".

## Playtest steps

None in this piece: the client still shows the old death flow until DR-3. DR-3 carries the steps.

## Sequencing

1. `net/messages.{hpp,cpp}`: enum value, reason enum, encode, decode; `rules/spawn_gate.hpp`: `k_respawn_round_line`. `bazel build --config=quiet //src/unbound/net/... //src/unbound/rules/...`.
2. `server/game_host.{hpp,cpp}`: the counter and its accessor, a file-local reason mapping from `SpawnRefusal`, the death respawn (a private member function called from `tick()` after `respawnForLive`), the refusal sends in `applySpawnRequest` and the counter in `respawnLocal`. `bazel build --config=quiet //...`.

Runs alone on the branch (DR-2 reads its API).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] Current state cited from code read at `50a713fc4`.
- [x] No probe needed: no geometry or search premise; the flow copies `respawnForLive`.
- [x] No playtest step in this piece.
- [x] Issue IDs exist; no issue is closed.
- [x] No new dependency edge.
- [x] Blast radius filled in; `net:messages` edit is its own step.
- [x] Simulation invariants untouched (resetAgent between ticks, as respawnForLive).
- [x] Criteria and test contract cover every In line.
- [x] Open questions empty.
