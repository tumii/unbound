# PLAN-loopback-harness: a listen host and N joiners in one test, through a seeded impairment relay, with a text dump of what each presents

Status: ready
Pair: normal (three new leaves in a new test package and one visibility line; no sim, wire or production change, but a relay thread, an input driver thread and two thread mains to start and stop in order)
Backlog source: `docs/plans/PLAN-RUNWAY-playtest-automation.md`, piece PA-3a ("Loopback multi-client harness"); developer decisions in the planning session (below).
Concept sources: none (test tooling; no game rule changes).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

About 85 playtest steps need two humans because they check what a joiner, or a second client, sees: team and spawn flows, chat, another player's body and item, map changes, votes, kill-cam on a remote. This plan builds the harness that lets a gtest play those roles. It runs the app's own listen-host thread main and N joining-client thread mains in one process, with a seeded relay between them that adds latency, jitter, loss and reordering per client and per direction. A test drives each player with team, spawn and chat requests and with `--do` scripted input, then asserts on a text dump of each player's published `SessionView`. The conversion passes (PA-12) then turn those steps into tests in this package.

## Decisions taken with the developer

- **Real thread mains, wall clock.** The harness runs `runHostThread` (session/host_session.hpp) and `runClientThread` (session/client_session.hpp) unchanged, over loopback UDP. It does not refactor them into tick-stepped objects: eight ready plans (wire-*, actions-in-inputs-*, timing-visibility-*, lead-shedding) are rewriting `client_session.cpp`. The price is that timing is wall-clock, so tests wait for a state with a deadline and assert bands, not exact ticks. The relay's draws are seeded per message, in the order messages reach it.
- **Shim is a UDP relay.** Neither thread main takes a `Channel`; each opens its own `UdpChannel`. The harness puts a relay in between: per client, one front `UdpChannel` that the client connects to, and one back `UdpChannel` that `connectTo`s the host. Neither thread main changes.
- **SessionView only.** PA-3a dumps the published `SessionView`. The screen and funnel step, the HUD model and injected key input come with the shell in PA-3b.

## Scope

- In:
  - `tests/loopback/` (new package, `testonly`): `ImpairRelay` (impair_relay.hpp/.cpp), `formatPresentedView` (presented_view.hpp/.cpp), `LoopbackHarness` (loopback_harness.hpp/.cpp), BUILD targets.
  - `tests/stress/BUILD.bazel`: `:link_conditioner` becomes `visibility = ["//visibility:public"]`. That is the only edit outside the new package.
- Out (follow-ups, do not add):
  - Shell, screens, funnel step, HUD model, key and mouse injection: PA-3b.
  - Soak runs and snap-back or freeze counting: PA-4. It reuses `ImpairRelay::setImpairment`.
  - A dedicated server (`runDedicatedServer`) as the host; bots driven by script; replay or kill-cam buffers wired. `LoopbackHarness` passes `nullptr` and `kill_cam = false`, as `poll_session_smoke_test.cc` does. Kill-cam on a remote is a later extension of `HostSpec`.
  - Converting any PLAYTEST step: that is the PA-12 pass after this lands.
  - `LoopbackLink` (net/loopback_link.hpp) and its ISSUE 26-10-26-04 are untouched.

## Current state

- `runHostThread(stop_token, LatchedInputBuffer*, SnapshotBuffer<SessionView>*, ...respawn, identity, constraint, team, suicide, chat buffers, SoundQueue*, SoundSceneQueue*, GameMap const*, PlayerState initial_state, Slice, PlayerIdentity, ServeSettings, port, MovementConstraint, ModeRules, ctf_overtime_min, respawn_delay_s, spawn_reservation_distance_m, bots, bot_team, upnp_enabled, replay_buffer, playback_commands, spawn_release_buffer, killcam_requests, kill_cam, profile, voice_buffer, poll_buffer)` is declared in `src/unbound/session/host_session.hpp:114`. It binds `UdpChannel link(port)` and sets the Hello latch filter (`host_session.cpp:104,107`).
- `runClientThread(stop_token, input, view, respawn, identity, team, suicide, chat, sounds, scenes, GameMap const*, initial_map_name, host_address, port, PlayerIdentity, replay_buffer, replay::Settings, playback_commands, spawn_release_buffer, killcam_requests, kill_cam, profile, voice_buffer, poll_buffer)` is declared in `src/unbound/session/client_session.hpp`. It opens `UdpChannel link; link.connectTo(host_address, port)` at `client_session.cpp:193`.
- Both are already driven together by `src/unbound/session/poll_session_smoke_test.cc`. That test picks a free port by binding `UdpChannel(0)` and releasing it. It publishes `TeamRequest`, then a `RespawnRequest` 50 ms later, on the host. On the joiner it publishes team and respawn, then publishes the respawn again with a new id after `connect.connected`. It waits on views with a 2 ms poll. The harness generalises exactly this.
- `UdpChannel` (net/udp_channel.hpp) fragments and reassembles: `receive()` returns whole messages, and `sendTo`/`send` take whole messages up to `k_max_message_bytes`. A server-side channel without `setLatchFilter` admits any sender as a peer and enforces no token. A `connectTo` channel learns the host's admission token from its challenge (`setAcceptChallenge` defaults to on) and attaches it to later sends. So a relay back channel gets admitted by the host on the client's next 500 ms Hello retry.
- `LinkConditioner` (tests/stress/link_conditioner.hpp, target `//tests/stress:link_conditioner`, private today, 5 rdeps):
  - Construction is `(LinkConditions{ping_ms, jitter_ms, loss_pct}, seed)` and covers one direction.
  - `push(now, message)` drops the message with `messageLossProbability(loss_pct, <fragments>)`, otherwise holds it until `now + ping_ms/2 + U[0, jitter_ms]`.
  - `release(now)` returns the due messages in release order (ties in push order), so jitter reorders.
  - It is wall-clock (`steady_clock`) and seeded with `std::mt19937`.
- `SessionView` (shell/session_datums.hpp:325) holds what the dump reads:
  - `local` (`LocalPlayerView`: `has_body`, `agent_id`, `server_team`, `forced_team_moves`, `mode_changes`, `spawn_release_ready`, `state`), `others`, `projectiles`, `explosions`, `deployables`, `flags`;
  - `roster` (`AgentIdentity`: `agent_id`, `name`), `match` (`MatchViewState`: `mode`, `phase`, `round_index`, `team_count`, `team_scores`, `events`);
  - `chat` (`ChatLineTag`: `from_agent`, `scope`, `text`), `session` (`SessionInfo::map_name`), `connect` (`ConnectProgress`: `connected`, `refusal`), `killcam.active`, `local_death.count`, `poll.state.vote`.
- `parseSceneArgs` (tools/scene_viewer/scene_script.hpp:783, target `//tools/scene_viewer:scene_script`, public, not testonly) requires `--out` (scene_script.cpp:1117). `inputForTick(script, agent_index, tick)` gives one agent's `PlayerInputState` per 100 Hz tick. Its rules: edges on their tick, levels over their range, `look`/`switch` latest-wins. `aim_at`/`aim_lead`/`aim_point` contribute nothing there.
- `//tests/...` is outside the checked dependency graph: `scripts/depgraph.py` `QUERY_EXPRESSION` selects `//src`, `//unbound`, `//tools` and `//third_party` only. So the new package needs no `dependency_rules.txt` line. `scripts/unused_deps.py --check` still applies.

### Probe

`probes/pa3a-relay-1/` (BASE `e92f942`):
- Setup: real `runHostThread` (TDM, flat 2 km map) and two real `runClientThread`s, three repetitions per case.
- Direct, sanity: connect 521–523 ms, spawn 18–20 ms, mutual sight 0 ms, chat to the other joiner and the host 18–20 ms. This reproduces `poll_session_smoke_test`'s flow; connect is one 500 ms Hello retry, the token round.
- Through the relay, no impairment: identical (connect 521–523, spawn 18–20, chat 20).
- Through the relay at 50 ms ±10 ms jitter, 5 % loss, both directions: connect 622–1144 ms (one lost Hello costs 500 ms), spawn 130–140 ms, sight ≤ 88 ms, chat ≤ 150 ms.
- Every stage succeeded in every repetition; the whole test took 10.5 s.
- So the default budget below is 3 s. The prober's report omitted its fix list; its `probe.patch` matches the brief (no size change, no code change beyond the brief).

## Design

New package `tests/loopback/`, namespace `unbound::loopback`. All targets `testonly = True`; tests carry `tags = ["requires-network"]`, `size = "large"` for the harness test (runway: functional tests in the normal suite, tagged large).

### Threads and ownership

`LoopbackHarness` owns, in this order of construction:
1. the map;
2. the host's buffers and the host `std::jthread`;
3. the `ImpairRelay` (its own pump thread);
4. per client, its buffers and its `std::jthread`;
5. one input-driver `std::jthread`.

Destruction is the reverse: the driver first, then the clients in reverse order (each `jthread` requests stop and joins), then the relay, then the host. Buffers are `std::unique_ptr`-held per player so their addresses stay fixed while threads hold them. Every public method is called from the test thread only; the driver and relay threads share state with it under one `std::mutex` each.

### Relay (`impair_relay.hpp`)

- Per route: one front `UdpChannel(0)` (server side, no latch filter) and one back `UdpChannel(0)` with `connectTo("127.0.0.1", host_port)`. It also holds one up and one down `LinkConditioner`, and the client's front `PeerId` (the `from` of the last datagram the front received).
- `Impairment{delay_ms, jitter_ms, loss_pct}` maps to `LinkConditions{2 * delay_ms, jitter_ms, loss_pct}`, because `LinkConditioner` adds `ping_ms / 2` per direction.
- Seeds come from `seed * 4 + 2 * route + 0` (up) and `seed * 4 + 2 * route + 1` (down).
- The pump thread loops every 500 µs. For each route, in route order, it does four things:
  - front `receive()`, then `up.push(now, ...)`;
  - `up.release(now)`, then back `send`;
  - back `receive()`, then `down.push(now, ...)`;
  - `down.release(now)`, then front `sendTo(client_peer, ...)`, only once a client peer is known (dropped before).
- `setImpairment(route, up, down)` replaces both conditioners for messages pushed after the call. Messages the old conditioners hold are still released on their old schedule: a retired conditioner stays in the route until it holds nothing. Its releases go out before the new conditioner's in the same pump pass.

### Dump (`presented_view.hpp`)

A pure function of one `SessionView`; its exact line grammar is in the Doxygen below (the tester pins it).

### Harness (`loopback_harness.hpp`)

- Players are numbered: 0 is the host's own player, 1..N the clients in `addClient` order.
- Every request method publishes on that player's buffer with a fresh request id, counted per player and per kind from 1.
- Map: `HostSpec::map_path` empty means the flat 2 km map of `poll_session_smoke_test.cc` (`makeFlatMap`, copied into loopback_harness.cpp). Otherwise it is `loadMap(map_path)`, with the path relative to the runfiles root, e.g. `maps/ubd_cave.map.ubd`; the test lists the map in `data`. Every client gets the same `GameMap const*` and `initial_map_name` = `HostSpec::map_name`.
- Port: bind `UdpChannel(0)`, read `localPort()`, release it, pass it to `runHostThread`. This is the probe's and poll test's method.
- Host arguments:
  - `ServeSettings{.server_name = "loopback", .map_name = spec.map_name, .max_players = 32, .admin_password = spec.admin_password}`, `MovementConstraint{}`, `rulesFor(spec.mode)`;
  - `ctf_overtime_min = 0`, `spec.respawn_delay_s`, `spawn_reservation_distance_m = 5.0`, `spec.bots`, `spec.bot_team`, `upnp_enabled = false`;
  - replay, playback, spawn-release and kill-cam all `nullptr`, `kill_cam = false`, `profile = nullptr`, `voice_buffer = nullptr`, `poll_buffer` = the host's poll buffer.
  - The host's initial state is `makeSpawnState(map, 0, 0, defaultLoadout(k_medium), 0 ns)`, as in the probe. The host has no body until `spawn(0, ...)`.
- Client arguments: `host_address = "127.0.0.1"` and port = the route's front port. Identity name as given; `replay::Settings{}`; the same `nullptr`/`false` as the host; `poll_buffer` = the client's poll buffer.
- Scripted input: `play(who, actions)` parses `{"--out", "/dev/null", "--do", actions}` with `parseSceneArgs`.
  - It refuses a script holding a `k_aim_at`, `k_aim_lead` or `k_aim_point` action (they need the scene runner's world). The script's agent 0 drives player `who`.
  - From the call on, the driver thread (period 10 ms) publishes `inputForTick(script, 0, t)` into that player's `LatchedInputBuffer` for every tick index `t` from the last published + 1 up to `floor(elapsed_ms / 10)`, in order. A late wake-up therefore publishes every skipped tick, so no edge is lost (the buffer latches presses until consumed).
  - `stop(who)` ends it; the last published input stays in the buffer, as a held key would.

### Numbers

| Constant | Value | Source |
|---|---|---|
| `k_default_budget` | 3 s | probe pa3a-relay-1: worst stage 1144 ms at 50 ms/±10/5 % |
| relay pump period | 500 µs | engineering: well under one 10 ms tick, as in the probe |
| driver period | 10 ms | one sim tick (`inputForTick`'s 100 Hz) |
| wait poll period | 2 ms | `poll_session_smoke_test.cc` `waitFor` |
| host team-then-spawn gap | none: `spawn` waits for the team instead | see `spawn` |

### Public API sketch

`tests/loopback/impair_relay.hpp`:

```cpp
namespace unbound::loopback {

/// \brief One direction's impairment: every message is delayed by delay_ms plus a uniform whole
///   number of ms in [0, jitter_ms], and lost with loss_pct percent per wire datagram
///   (LinkConditioner, tests/stress/link_conditioner.hpp). Jitter reorders.
struct Impairment {
    int delay_ms = 0;
    int jitter_ms = 0;
    double loss_pct = 0.0;
};

/// \brief A seeded UDP relay between N clients and one host port, one route per client.
/// \detail Per route: a front socket a client connects to (127.0.0.1:frontPort(route)) and a back
///   socket that sends to the host as one peer, so the host sees each route as its own client.
///   Whole messages are relayed unchanged (UdpChannel reassembles and re-fragments). Up
///   (client to host) and down (host to client) are impaired independently; the drops and delays
///   are drawn from `seed` and the route index, in the order messages reach the relay. Down
///   messages before the route's first up message are dropped (no client address yet). A pump
///   thread runs every 500 µs from construction to destruction.
class ImpairRelay {
   public:
    /// \pre `host_port` is a bound UDP port on 127.0.0.1. Throws std::runtime_error when a socket
    ///   cannot be opened.
    ImpairRelay(std::uint16_t host_port, std::uint64_t seed);
    /// \brief Stops and joins the pump thread; held messages are discarded.
    ~ImpairRelay();

    /// \brief Adds a route with the given up and down impairment; returns its index (0, 1, ...).
    std::size_t addRoute(Impairment up, Impairment down);
    /// \brief The port a client of `route` connects to.
    /// \pre route < routeCount().
    [[nodiscard]] std::uint16_t frontPort(std::size_t route) const;
    [[nodiscard]] std::size_t routeCount() const;
    /// \brief New impairment for messages of `route` that reach the relay after this call.
    /// \detail Messages already held keep their release time and are still delivered; nothing
    ///   is dropped by the change itself. `loss_pct = 100` cuts the direction (an outage).
    /// \pre route < routeCount(); delay_ms >= 0, jitter_ms >= 0, 0 <= loss_pct <= 100.
    void setImpairment(std::size_t route, Impairment up, Impairment down);
};

}  // namespace unbound::loopback
```

`tests/loopback/presented_view.hpp`:

```cpp
namespace unbound::loopback {

/// \brief What one player's published view presents, as text, one fact per line, each line
///   ended by '\n', in this order:
///   1. `session map=<session.map_name> connected=<0|1> refusal=<int(connect.refusal)>`
///   2. `match mode=<modeName(match.mode)> phase=<warmup|live|intermission> round=<round_index>
///      teams=<match.team_count> scores=<s1>,...,<sN>` (one line) where N = match.team_count and
///      s_i = match.team_scores[i]; `scores=-` when team_count is 0.
///   3. `local agent=<id|-> body=<0|1> team=<local.server_team> forced=<forced_team_moves>
///      modes=<mode_changes> deaths=<local_death.count> killcam=<0|1>
///      spawn_ready=<0|1>` (one line); `-` when local.agent_id is empty.
///   4. only with local.has_body: `self pos_mm=<x>,<y>,<z> armor=<a> energy=<e> slot=<s>` from
///      local.state (position as toMillimeters of each axis, live.vitals.armor/energy,
///      live.slots.current).
///   5. per roster entry, ascending agent_id: `roster <agent_id> <name>`.
///   6. per `others` entry, ascending spawn.agent_id: `agent <id> team=<spawn.team_id>
///      suit=<suit::name> pos_mm=<x>,<y>,<z> armor=<a> slot=<s>`.
///   7. `counts projectiles=<n> explosions=<n> deployables=<n> flags=<n>` (sizes of those lists).
///   8. per chat line, in view order (oldest first): `chat <from_agent> <all|team> <text>`.
///   9. per match.events entry, in view order: `event kind=<int(kind)> subject=<subject_agent>
///      other=<other_agent> team=<winner_team> value=<value>`.
///   10. `poll vote=<0|1>` (poll.state.vote engaged), plus ` yes=<y> no=<n> own=<int(own)>` when
///      engaged.
///   Integers in decimal; booleans 0/1; text fields verbatim (a name or chat text may hold
///   spaces; it is always the line's last field).
/// \detail Pure. A default-constructed SessionView gives exactly lines 1, 2, 3, 7 and 10 (no
///   self, roster, agent, chat or event line).
[[nodiscard]] std::string formatPresentedView(SessionView const& view);

}  // namespace unbound::loopback
```

`tests/loopback/loopback_harness.hpp`:

```cpp
namespace unbound::loopback {

/// \brief The wait every blocking harness call allows by default.
inline constexpr std::chrono::milliseconds k_default_budget{3000};

/// \brief The listen host a harness runs.
struct HostSpec {
    /// Map file relative to the runfiles root (the test lists it in `data`); empty = a flat
    ///   2 km test map at z = 0.
    std::string map_path;
    /// The served map's name as clients learn it (SessionInfo::map_name).
    std::string map_name = "test";
    ModeKind mode = ModeKind::k_tdm;
    double respawn_delay_s = 1.0;
    int bots = 0;
    int bot_team = 0;
    std::string host_name = "host";
    /// ServeSettings::admin_password; empty = generated.
    std::string admin_password;
    /// Seeds the relay.
    std::uint64_t seed = 1;
};

/// \brief A listen host (player 0, runHostThread) and joining clients (players 1..N,
///   runClientThread) in one process, each client behind its own ImpairRelay route.
/// \detail Wall clock: the threads pace themselves at the sim tick; a test waits for a state
///   with waitFor and asserts bands, never exact ticks. Every method is called from one thread
///   (the test's). The destructor stops the input driver, the clients (last added first), the
///   relay, then the host. Network failures to open a socket throw std::runtime_error from the
///   constructor or addClient (a test GTEST_SKIPs on it).
class LoopbackHarness {
   public:
    /// \brief Starts the host thread and the relay. The host's player has no team and no body.
    explicit LoopbackHarness(HostSpec spec);
    ~LoopbackHarness();

    /// \brief Starts a client thread named `name` behind a new relay route and waits until its
    ///   view shows connect.connected; returns its player index (1, 2, ...).
    /// \detail Returns std::nullopt when the budget ends first (the client keeps running).
    std::optional<std::size_t> addClient(std::string name, Impairment up = {},
                                         Impairment down = {},
                                         std::chrono::milliseconds budget = k_default_budget);
    /// \brief ImpairRelay::setImpairment on client `who`'s route.
    /// \pre 1 <= who <= clientCount().
    void setImpairment(std::size_t who, Impairment up, Impairment down);
    [[nodiscard]] std::size_t clientCount() const;

    /// \brief Publishes a TeamRequest for `team` and waits until the view shows
    ///   local.server_team == team; false when the budget ends first.
    /// \pre who <= clientCount().
    bool pickTeam(std::size_t who, std::uint8_t team,
                  std::chrono::milliseconds budget = k_default_budget);
    /// \brief Publishes a spectate TeamRequest; returns at once.
    void spectate(std::size_t who);
    /// \brief Publishes a RespawnRequest at (x_m, y_m) on the map's surface with `loadout`
    ///   (initial_state = makeSpawnState(map, x_m, y_m, loadout, 0 ns), direction +x, not
    ///   reserve-only) and waits until the view shows local.has_body; false when the budget
    ///   ends first.
    /// \pre who <= clientCount(); in a mode with teams, pickTeam(who, ...) returned true before
    ///   (the host builds no body before a team: a spawn request sent earlier is not replayed).
    bool spawn(std::size_t who, double x_m, double y_m, Loadout const& loadout,
               std::chrono::milliseconds budget = k_default_budget);
    /// \brief Publishes a ChatRequest; a line starting with '/' is a command, as typed in the
    ///   chat field. Returns at once.
    void say(std::size_t who, std::string text, ChatScope scope = ChatScope::k_all);
    /// \brief Publishes a SuicideRequest. Returns at once.
    void suicide(std::size_t who);
    /// \brief Publishes a PollActionRequest. Returns at once.
    void pollAction(std::size_t who, PollAction action);

    /// \brief From now on, player `who` is driven by the `--do` actions `actions` (the
    ///   scene_script grammar, agent 0 = this player, t = 0 at this call), one input per
    ///   10 ms tick; replaces any earlier play of `who`.
    /// \detail Every tick index from the last published one up to the elapsed time is published
    ///   in order, so an edge (fire@500, jump@0) is never skipped by a late wake-up. Returns the
    ///   parse error (parseSceneArgs's text) instead of starting, or "aim_at, aim_lead and
    ///   aim_point need the scene runner" for a script holding one of those.
    [[nodiscard]] std::optional<std::string> play(std::size_t who, std::string_view actions);
    /// \brief Stops driving `who`; the last published input stays in effect.
    void stop(std::size_t who);

    /// \brief The latest view player `who` published.
    [[nodiscard]] SessionView view(std::size_t who) const;
    /// \brief formatPresentedView(view(who)).
    [[nodiscard]] std::string dump(std::size_t who) const;
    /// \brief Polls view(who) every 2 ms until `done` holds; false when the budget ends first.
    bool waitFor(std::size_t who, std::function<bool(SessionView const&)> const& done,
                 std::chrono::milliseconds budget = k_default_budget) const;
};

}  // namespace unbound::loopback
```

(`who` out of range is a precondition violation: undefined; the coder may assert.)

### BUILD (`tests/loopback/BUILD.bazel`)

- `cc_library :impair_relay` (testonly), deps `//src/unbound/net` (UdpChannel), `//tests/stress:link_conditioner`.
- `cc_library :presented_view` (testonly), deps `//src/unbound/shell:session_datums` plus the leaves it names (`//unbound/game:game_mode`, `//unbound/game:match_phase`, `//unbound/common:suit`, `//unbound/common:units`, `//src/unbound/world:chat`, `//unbound/state:agent`, ...). Exact labels come from the includes; `unused_deps.py --check` must pass.
- `cc_library :loopback_harness` (testonly), deps `:impair_relay`, `:presented_view`, `//src/unbound/session:host_session`, `:client_session`, `:hosting`, `//tools/scene_viewer:scene_script`, `//src/unbound/rules:spawn_state`, `//src/unbound/world:map_data`, `//src/unbound/sync:latched_input_buffer`, `//src/unbound/sync`, `//src/unbound/audio:sound_queue`, and the leaves it names.
- Tests (the tester's): `presented_view_test` (small), `impair_relay_test` (`requires-network`), `loopback_harness_test` (`requires-network`, `size = "large"`, `data = ["//maps:ubd_cave"]` if the smoke uses it).

### Blast radius

- `//tests/stress:link_conditioner`: visibility only, no header change; rdeps 5 (`bazel query 'rdeps(//..., //tests/stress:link_conditioner)'`), none rebuilt by a visibility change.
- No production header changes; the new package has no dependents.
- Size: 7 new files, 1 edited BUILD line, 1 package; about 60–90 coder turns.

### Derived data

None. No snapshot version, wire format, kernel hash, map, layout or hold table changes. Independent of PLAN-wire-* and the other client_session plans: the relay forwards whole messages without reading them, so a wire change on main cannot break it.

## Acceptance criteria

1. `tests/stress/BUILD.bazel` differs from main only by the `visibility` line of `:link_conditioner`.
2. `tests/loopback/` holds `impair_relay.{hpp,cpp}`, `presented_view.{hpp,cpp}`, `loopback_harness.{hpp,cpp}` and `BUILD.bazel` with the three libraries above, all `testonly`.
3. No file under `src/`, `unbound/` or `tools/` changes.
4. The headers carry the Doxygen of the API sketch; `formatPresentedView`'s line grammar is in its `\brief`.
5. `bazel build //tests/loopback/...`, `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check` and `scripts/dependency-graph.sh --check` pass.
6. The destructor order is driver, clients (reverse), relay, host. A test that constructs a harness with two clients and lets it go out of scope returns, with no hang and no sanitizer or `std::terminate` finding (in the tester's suite).

## Test contract

`formatPresentedView` (pure, `presented_view_test`, small):
- A default `SessionView` gives exactly the lines 1, 2, 3, 7, 10 of the grammar, in order, each ending in `\n`; `agent=-`, `body=0`, `scores=-`, `vote=0`.
- `local.has_body` true adds the `self` line after `local`; false omits it even if `local.state` is set.
- `team_count` 2 gives `scores=<s1>,<s2>` from `team_scores[1]`, `[2]`, not `[0]`.
- Roster and others are sorted by agent id whatever their order in the view (give them in descending order).
- A chat text with spaces is the last field verbatim; `ChatScope::k_team` prints `team`.
- Each `MatchPhase` prints its name; `modeName` for the mode.
- A poll with an engaged vote prints `vote=1 yes=.. no=.. own=..`.
- Do not test: field order beyond the grammar, specific map names or tuning values.

`ImpairRelay` (`impair_relay_test`, requires-network). It runs over real loopback sockets: a host-side `UdpChannel(0)` (no latch filter) as the host, and a client `UdpChannel` that `connectTo`s `frontPort(r)`.
- No impairment: 100 messages sent client to host arrive whole, in order, from one host-side peer. A reply from that peer to each reaches the client (down direction).
- Two routes: the host sees two distinct peers.
- `delay_ms = 40` up: no message is received by the host earlier than 40 ms after it was sent. Every message is received within 40 + 200 ms (loose wall-clock bound).
- `loss_pct = 100` up: nothing reaches the host within 300 ms. After `setImpairment` back to `{}`, the next message arrives.
- Determinism: two relays with the same seed, each fed the same 500 numbered messages one per ms at `loss_pct = 30`, deliver the same set of message numbers. A different seed delivers a different set; the probability of an equal set is negligible.
- Jitter reorders: with `jitter_ms = 30`, 200 messages sent 1 ms apart arrive in a different order than sent (not a sorted sequence).
- `setImpairment` keeps held messages: send 10 messages at `delay_ms = 200`, set `{}` at once, and all 10 still arrive.
- Precondition violations (bad route index, negative delay) are undefined; do not test them.

`LoopbackHarness` (`loopback_harness_test`, requires-network, large):
- `addClient` returns 1 then 2; `clientCount() == 2`.
- `pickTeam` then `spawn` returns true for the host and each client on the flat map in TDM. `view(i).local.has_body`. The dump of each holds a `self` line, and exactly one `agent` line for each other player's agent id.
- `say(1, "hello there")`: within the budget, `dump(2)` and `dump(0)` each hold a line `chat <agent of 1> all hello there`.
- `play(1, "move:f:1000@0")`: within 2 s client 1's `self` x has grown by at least 1 m (any suit walks faster than 1 m/s). Client 2's `agent` line for client 1 shows the moved x (eventually, within the budget).
- `play` with `aim_at:0@0` returns the aim error text and does not start. A malformed action returns parseSceneArgs's error text.
- Impaired smoke: a client added with `Impairment{50, 10, 5.0}` both ways connects, picks a team, spawns and receives the other client's chat, each within the default budget. This is the probe's case C.
- Outage: `setImpairment(1, {0,0,100}, {0,0,100})` for 1 s, then back to `{}`. Client 1 still receives a chat line said by player 2 after the restore, within the budget. The client re-Hellos; see client_session.hpp's reconnect rule.
- A host command through `say(0, "/mode ffa")` reaches client 1: its dump's `match` line shows `mode=ffa` within the budget.
- Do not test: exact connect or spawn times, ping values, tick numbers, positions beyond the stated relation.

Smoke scenario (the impaired smoke above): host plus two clients, one impaired, team, spawn, chat, and sight of each other, all through the entry points the app uses (`runHostThread`, `runClientThread`).

## Playtest steps

None. The harness is test tooling; no human-visible behaviour changes. No step is superseded by this plan: the PA-12 pass after it converts steps.

## Sequencing

1. `tests/stress/BUILD.bazel` visibility line; `tests/loopback/BUILD.bazel` with `:impair_relay`; `impair_relay.{hpp,cpp}`. Builds alone.
2. `presented_view.{hpp,cpp}` and its target. Builds alone.
3. `loopback_harness.{hpp,cpp}` and its target: constructor, `addClient`, the requests, `view`/`dump`/`waitFor`, the destructor order.
4. `play`/`stop` and the input driver thread.

Each step leaves a green tree. Disjoint from every other ready plan's files (wire-*, actions-in-inputs-*, timing-visibility-*, lead-shedding touch `src/`, this plan does not), so it runs in parallel with any of them and with the PA-12 MOV pass (`tools/scene_viewer/scenes/`, `tools/scene_viewer/BUILD.bazel`).

## Out of scope / follow-ups

- PA-3b: run `stepShell` per player on its view and dump the screen, funnel step and HUD model; inject key and mouse input.
- PA-4: soak runs on this harness (snap-backs, freezes, resends) with `setImpairment`.
- `LinkConditions` exists twice in `namespace unbound` (`net/loopback_link.hpp` and `tests/stress/link_conditioner.hpp`). A TU that includes both does not compile. The harness includes only the stress one. Renaming one is a debt item for the developer.
- Kill-cam, replay and voice buffers in `HostSpec`/`addClient` when a conversion pass needs them.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] The relay premise carries a probe result (`probes/pa3a-relay-1/`, BASE `e92f942`) with a passed sanity line; derived data: none.
- [x] Playtest steps: none; none superseded.
- [x] No playtest or issue IDs introduced; no scene shot times; no "with tests" in coder steps.
- [x] No new dependency edge in the checked graph (`//tests` is outside it); no include cycle.
- [x] Blast radius filled in; no shared header edited; fits the size limit.
- [x] Simulation invariants untouched (no sim code).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
