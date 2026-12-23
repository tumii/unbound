# PLAN-net-beam-counter: count beam shots that client and server judge differently

Status: ready
Branch: feature/netcode-review
Pair: normal
Backlog source: none. Runway `PLAN-RUNWAY-netcode-review.md`, piece NR-11 and decision 1; "Server rewind" in `/ai/unbound/docs/reports/2026-12-22-netcode-review.md`.
Concept sources: none (a measurement; no design row is touched).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The host counts, per ping range, how often a joiner's beam shot hit an agent on the joiner's screen and missed on the server, and the reverse.
After a playtest the developer reads one line in the host's log. It answers whether beams need a narrow rewind for shooters above about 150 ms.
Nothing in the game changes.

## Scope

In:
- A joined client tells the host the id of each own beam round that its prediction ended on an agent.
- The host compares that with its own result and counts per ping range.
- The host prints the running totals as one line.

Out, do not add:
- Any rewind, any change to how a shot is judged, any change to the hit marker or its sounds.
- Shots of the listen host's own player, of bots, and in local play: they have no prediction that differs from the server.
- Other weapons. Only beam bodies count (`isBeamProjectile`), today the railgun's slug alone.
- Names, ids, positions or per-player rows in the output. A file, a config key, a console command, a HUD element.

## Current state

Read at `a079d1267`. Names may move with the earlier pieces of the series; where they differ, follow the merged code.

- **The beam.** `unbound/common/weapon/weapons.hpp`, `k_railgun`: slug `k_rail_slug`, 5,000 m/s, lifetime 100 ms, cooldown 1.5 s. So a shot is not decided in its fire tick: it flies 50 m per tick, for up to 10 ticks. It is the only body with `.beam = true`.
- **How many shots there are.** The railgun sits in the arm slot and fires from a pouch: 3, 4 or 5 shots (light, medium, heavy; `armCapacity`). Each takes 30 s to refill (`k_railgun_reload_ns`, `unbound/game/arm.hpp`). Over a match that is about 2 shots a minute per player.
- **Whose contact ended it.** `ProjectileScratch::struck_agent` (`unbound/state/projectile.hpp`) holds the agent whose capsule ended the round in this step. It is set whether or not damage was done. The round stays in the stepped world, despawning, until the next step. Late rounds judged against past frames keep it too (`physics/world_step.cpp`, "judged ends"). It is never serialized.
- **An expired slug leaves no trace.** `stepWorld` drops a round that outlives its lifetime without an event (`DespawnEvent`'s Doxygen).
- **Client.** `GameClient::predict` steps one tick; `state()` then holds the despawning round. `client_session.cpp` calls it in the loop "Predict toward the lead target". `PredictedTick::local_hit` drives the predicted hit marker. It is one flag for all weapons, and only for damage above 0.
- **Confirm.** `k_hit_confirm` carries the target and a midair flag. It has no round id and no tick, and there is at most one per tick for all weapons. So a client cannot tell which shot a confirm belongs to.
- **Host.** `GameHost::tick` steps the server, then reads `m_server.events()` and `m_server.state()`. `joinerRtts()` shows that each joiner's `reliable.rttEstimate()` holds the smoothed round trip in host ticks.
- **Uplink.** One-shots such as `k_poll_action` go through the client's `reliable.send(...)` and arrive in `GameHost::handleDatagram`. They are resent until acked.
- **Round ids.** `GameServer::resetAgent` keeps an agent's round ids unique across its bodies; only `resetWorld` (a map change) and `removeAgent` start them again. A joiner keeps its agent id through death and map change.
- **Release.** A joiner that is silent for `k_client_timeout_ticks` (500) is released.
- No issue file covers this.

## Design

### Decisions

1. **The host compares, not the client.** The host knows its own result for certain and at once. The client only adds what the host cannot know: that its prediction hit. This needs no matching of confirms, and one log holds the data of all clients. Nobody has to collect files from players.
2. **`k_hit_confirm` plays no part.** So a lost or late confirm cannot look like a miss.
3. **The client reports hits only.** A shot without a report counts as a miss on the client. The report is a reliable message, and the host waits 6 s before it judges a shot. That is longer than the 5 s after which it releases a silent joiner. A joiner that leaves or restarts its stream within these 6 s takes its open shots with it: they are not counted.
4. **"Hit" means the slug ended on an agent's capsule**, on both sides, by one shared function. Damage is not asked: a blocked hit, a teammate, or a spawn-held target are contacts too, and the question is about positions. Which agent was hit is not compared.
5. **What the player saw counts.** The client reports from forward predicted steps only, the same steps that show the predicted hit marker. A slug that a replay after a snapshot ends is not reported. This can happen only when a snapshot arrives in the at most 10 ticks of flight and moves the target into or out of the line. It makes the client-hit counts slightly too low; accepted.
6. **Ping is the host's smoothed round trip at the tick the server fires the shot.** It is measured in whole ticks and includes the client's loop, so it reads up to about 20 ms above the ping on the client's screen.
7. **A reported hit whose shot the server never fired** (the action was refused, or it was too late) is counted apart as `refused`. It is not a miss of the beam.
8. **Printed by `GameHost`, not by the sessions.** It prints other one-line notes already ("[host] peer ... left"), and both hosting sessions get the line without a change.
9. **The totals run from the start of the host process and are never reset.** The last line in a log is the result of that run.

### Modules and files

| File | Change |
|---|---|
| `src/unbound/net/messages.hpp` | one enum value, `k_beam_hit`, the next free number before `k_num_messages` |
| `src/unbound/net/beam_hit.{hpp,cpp}` (new), `net/BUILD.bazel` | the message and `isBeamHit` |
| `src/unbound/server/beam_shots.{hpp,cpp}` (new), `server/BUILD.bazel` | `BeamShotLedger`, `BeamTally`, `beamTallyLine` |
| `src/unbound/server/game_host.{hpp,cpp}` | takes the message, feeds the ledger, prints |
| `src/unbound/session/client_session.{hpp,cpp}`, `session/BUILD.bazel` | sends the message |

Targets: `net:beam_hit` with deps `:messages`, `//unbound/common:weapon`, `//unbound/state:projectile`. `server:beam_shots` without first-party deps. `server:game_host` gains both, `session:client_session` gains `net:beam_hit`.
`isBeamHit` reads the body with `weapon::projectile(round.spawn.weapon)`, not `projectileBody`: `net` may not depend on `kinematics`.
All package edges exist (`net -> state`, `server -> net`, `session -> net`). No new thread, no config key, no key binding.

### Client

In the predict loop, right after `client->predict(...)`: for every round in `client->state().projectiles` with `spawn.owner == joiner_link.local_id` and `isBeamHit(round)`, call `reliable.send(encodeBeamHit(round.spawn.id))`.
No state is kept. If a snapshot revives a slug and it ends again, the second report has the same id and changes nothing.

### Host

`GameHost` gets a member `BeamShotLedger`.

- `handleDatagram`, `k_beam_hit`: a joiner with an agent id: `clientHit(*joiner->agent_id, id, now)`. Without one: ignored.
- `tick()`, once after the server step and after `m_ticks_since_start` was raised, in one private function:
  1. For each `FireEvent` of a beam weapon whose owner is a joiner's agent: `fired(owner, id, ping, now)`, `ping` = `srtt_ticks` times the tick length in ms, or empty without an estimate.
  2. For each round of `m_server.state().projectiles` with `isBeamHit`: `serverHit(owner, id)`.
  3. `settle(now)`.
  4. When `tally()` differs from the last printed one and at least `k_beam_print_interval_ticks` have passed since the last line: print `"[host] " + beamTallyLine(tally())`.
- Wherever a joiner is released (`releaseJoiner`) or a known joiner's reliable stream is restarted (`onHello`): `forget(agent id)`.
- `changeMap`: `clearOpen()`. Round counters start again on the new map. A report still on its way at the change adds one to `refused` at worst; accepted.

The client leads the server, so a report usually arrives before the server fires the shot. The ledger takes both orders.

### Numbers

| Constant | Value | Where | Source |
|---|---|---|---|
| `k_beam_settle_ticks` | 600 (6 s) | `server/beam_shots.hpp` | `k_client_timeout_ticks` (500) plus 1 s for the last copy's way |
| `k_beam_unfired_reports_per_owner` | 8 | same | 6 s hold at most 5 shots: the largest pouch, 1.5 s apart; the rest is room. Bounds what a hostile client can store |
| `k_beam_ping_edges_ms` | 50, 100, 150, 200 | same | the report's question is at 150 ms; its table has 50 ms steps |
| `k_beam_print_interval_ticks` | 1000 (10 s) | `server/game_host.hpp` | the window of the dedicated server's other lines |

### Public API sketch

`src/unbound/net/beam_hit.hpp`:

```cpp
/// \brief Whether `round`, as a stepWorld result holds it, is a beam round that this step ended on
///   an agent: its body is a beam (isBeamProjectile(weapon::projectile(round.spawn.weapon))) and
///   `round.scratch.struck_agent` is set.
/// \detail The one rule for client and host. Damage plays no part: a blocked hit and a hit on a
///   teammate count. False for a beam that ended on a surface or is still flying, and for every
///   other body. `scratch` is never serialized, so a round from a snapshot gives false. Pure.
[[nodiscard]] bool isBeamHit(ProjectileState const& round);

/// \brief A k_beam_hit datagram (client -> server, reliable): the type byte, then `projectile_id` as
///   u64 little-endian.
/// \detail A joined client's prediction ended its own beam round `projectile_id` on an agent. For
///   the host's statistics only (server/beam_shots.hpp); it changes nothing in the match.
[[nodiscard]] std::vector<std::byte> encodeBeamHit(std::uint64_t projectile_id);

/// \brief The id a k_beam_hit names. Bytes after it are ignored.
/// \throws std::runtime_error on another message type or a datagram shorter than 1 + 8 bytes.
[[nodiscard]] std::uint64_t decodeBeamHit(std::vector<std::byte> const& datagram);
```

`src/unbound/server/beam_shots.hpp`:

```cpp
/// \brief Upper limits, in ms, of the ping ranges but the last. A range includes its lower limit
///   and excludes its upper one.
inline constexpr std::array<double, 4> k_beam_ping_edges_ms{50.0, 100.0, 150.0, 200.0};
/// \brief How long after its fire tick a shot is judged, in host ticks.
inline constexpr std::int64_t k_beam_settle_ticks = 600;
/// \brief The most reports without a fired shot kept per owner.
inline constexpr std::size_t k_beam_unfired_reports_per_owner = 8;

/// \brief Judged beam shots of one ping range, by who saw a hit on an agent.
struct BeamBin {
    std::uint64_t both = 0;
    std::uint64_t client_only = 0;
    std::uint64_t server_only = 0;
    std::uint64_t neither = 0;
    bool operator==(BeamBin const&) const = default;
};

/// \brief All judged beam shots: one bin per ping range in ascending order, and the client hits
///   whose shot the server never fired.
struct BeamTally {
    std::array<BeamBin, k_beam_ping_edges_ms.size() + 1> bins{};
    std::uint64_t refused = 0;
    bool operator==(BeamTally const&) const = default;
};

/// \brief One line: "beam shots by ping, both/client only/server only/neither: <50ms a/b/c/d,
///   50-99ms a/b/c/d, 100-149ms a/b/c/d, 150-199ms a/b/c/d, >=200ms a/b/c/d; refused r". Pure.
[[nodiscard]] std::string beamTallyLine(BeamTally const& tally);

/// \brief Pairs each joiner's beam shot on the server with what its client's prediction said.
/// \detail A shot is named by its owner's agent id and its projectile id. It is open from the first
///   fired() or clientHit() until settle() judges it. clientHit() and fired() may come in either
///   order. Not thread-safe.
class BeamShotLedger {
   public:
    /// \brief The server fired this shot at host tick `now`.
    /// \param ping_ms The owner's round trip now; empty when unknown: the shot is then dropped at
    ///   settle() without being counted.
    void fired(std::uint64_t owner, std::uint64_t projectile_id, std::optional<double> ping_ms,
               std::int64_t now);

    /// \brief The server's shot ended on an agent. Ignored for a shot fired() did not name.
    void serverHit(std::uint64_t owner, std::uint64_t projectile_id);

    /// \brief The owner's client reported a hit; `now` is the host tick. A repeat changes nothing.
    /// \detail A report for a shot not fired yet is kept, at most
    ///   k_beam_unfired_reports_per_owner per owner; a further one is dropped.
    void clientHit(std::uint64_t owner, std::uint64_t projectile_id, std::int64_t now);

    /// \brief Judges every shot that was fired k_beam_settle_ticks or more before `now`, and drops
    ///   it: one count in the bin of its ping. A report whose shot was not fired within
    ///   k_beam_settle_ticks after it adds one to `refused`.
    /// \pre `now` never decreases over the calls of one ledger.
    void settle(std::int64_t now);

    /// \brief Drops the open shots and reports of `owner` without counting them.
    void forget(std::uint64_t owner);

    /// \brief Drops every open shot and report without counting them. tally() stays.
    void clearOpen();

    /// \brief The counts since construction.
    [[nodiscard]] BeamTally const& tally() const;
};
```

`GameHost`:

```cpp
/// \brief The shortest time between two beam lines of the host, in host ticks.
inline constexpr std::int64_t k_beam_print_interval_ticks = 1000;

    /// \brief The joiners' beam shots since construction, judged by the host and by the shooter's
    ///   prediction (BeamShotLedger). Counts no shot of the host's own ego or of a bot.
    [[nodiscard]] BeamTally const& beamTally() const;
```

Class Doxygen of `GameHost`, one new entry:

```cpp
///   - Beam count: a joiner's beam shot (isBeamProjectile of its weapon's body) is counted in
///     beamTally() by the first tick() at least k_beam_settle_ticks after the tick() that fired it.
///     The server's verdict is isBeamHit in state(). The client's is "hit" when a k_beam_hit with
///     the shot's projectile id came from that joiner before, else "miss". The ping is the joiner's
///     joinerRtts() value at the firing tick(); a shot fired while joinerRtts() has no entry for
///     the joiner is not counted. A joiner's release, a Hello that restarts its stream and a map
///     change drop open shots uncounted. While the counts change, tick() prints
///     them as "[host] " + beamTallyLine, at most once per k_beam_print_interval_ticks. A
///     k_beam_hit from a joiner without an agent id is ignored. Nothing here changes the match.
```

`client_session.hpp`, class Doxygen of `runClientThread`: one sentence that every own round for which `isBeamHit` holds after a predicted step is sent as a reliable `k_beam_hit`.

### How the developer collects it

One place, the host's terminal output. Each run of the host starts at 0.

```sh
stdbuf -oL ./play --serve | tee serve.log       # or ./play --host
grep -h "beam shots by ping" serve.log | tail -n 1
```

Up to 16 s before the host stops may be missing from the last line (6 s until a shot is judged, 10 s between lines). Several runs: add their last lines by hand.

How to read it. `client_only / (both + client_only)` is the share of hits on the screen that the server did not give.
- Fewer than 50 client hits at 150 ms and above: no answer yet. At 50 hits the share is known to about 14 percentage points either way. At 2 shots a minute, and if one shot in three hits, 50 hits take about 75 minutes of play, summed over the slow players. So plan for several matches and add their last lines.
- Suggested bar for drafting a rewind plan: the share at 150 ms and above is at least 25 %, and at least twice the share below 100 ms.
- `server_only` about as large as `client_only`: the prediction scatters both ways, and a rewind would mostly move the luck.

The bar is a suggestion of this plan, not a rule in the code. The decision stays with the developer (runway decision 1).

### Blast radius

`bazel query` was not allowed while this plan was written. The coder runs `bazel query 'rdeps(//..., <target>)' | wc -l` for `net:messages` and `server:game_host` first and puts the numbers into the first commit message. Counts by `grep` at `a079d1267`:

| Header | Files that include it | BUILD lines naming its target |
|---|---|---|
| `net/messages.hpp` | 142 | 111 |
| `server/game_host.hpp` | 70 | 69 |

`net/messages.hpp` changes by one enum value, in a step of its own.
Size: 5 source files changed, 4 new, 3 BUILD files; modules `net`, `server`, `session`; about 60 turns.

### Derived data

A new message type changes the wire. The game version is cut once, at the branch end.
Snapshot version, kernel hashes, replay format, hold tables and maps are untouched: the message only goes up and is never recorded.

## Acceptance criteria

1. No file under `src/unbound/physics`, `unbound/` or `src/unbound/sync` changes.
2. `isBeamHit` is the only place that decides "beam hit"; host and client both call it.
3. The client sends one `k_beam_hit` per predicted step in which an own beam round ended on an agent, through its reliable stream, and nothing for any other round.
4. A shot is counted once, in one bin, no matter in which order report and fire arrive or how often the report repeats.
5. Shots of the ego and of bots are never counted.
6. The printed line has no name, agent id, address or position.
7. With no joiner beam shot the host prints no beam line.
8. A report never changes a world, an event, a score or another message.

## Test contract

`isBeamHit`: a railgun round with `struck_agent` set, id 0 included: true. Not set: false. A disc with it set: false.

`encodeBeamHit` / `decodeBeamHit`: round trip for 0, a normal id and the largest u64. A wrong type and every shorter datagram throw. Extra bytes are ignored.

`BeamShotLedger`:
- the four verdicts, each with report before fire and, where there is a report, after it;
- bin limits: 49 and 50 ms, 99 and 100, 149 and 150, 199 and 200 fall on the two sides; 0 and a very large ping fall in the first and last bin;
- not judged at `k_beam_settle_ticks - 1` after the fire tick, judged at `k_beam_settle_ticks`; the time counts from the fire, not from an earlier report;
- a report without a fire adds to `refused` and to no bin; a repeated report changes nothing;
- `serverHit` without a fire: nothing; an empty ping: nothing is counted;
- the same projectile id under two owners: two shots;
- more than `k_beam_unfired_reports_per_owner` reports: that many `refused`; another owner's reports are unaffected;
- `forget` and `clearOpen` drop open shots, keep `tally()`, and `forget` leaves other owners alone.

`beamTallyLine`: every number of a tally with 21 different values shows up at its place in the documented format.

`GameHost` over a `LoopbackLink`, with a joiner that owns a railgun. Drive the joiner with a `GameClient`, as `server/action_outbox_smoke_test.cc` does, because a joiner's shot is an action its client authored. Nothing is counted unless two conditions hold. The joiner has acked a snapshot before it fires, else it has no ping. It goes on sending, and acking its reliable stream, until the shot is judged; else it is released after `k_client_timeout_ticks`, which is less than `k_beam_settle_ticks`.
- a shot that hits on the server, with and without a report: `both`, `server_only`;
- a shot into the open, with and without a report that names the id of its `k_fire` event: `client_only`, `neither`;
- a joiner that leaves before the shot is judged, and a map change before it: nothing is counted;
- the ego's beam shot: nothing is counted; a `k_beam_hit` from a joiner without an agent id, and a cut-off one: no change, and the host goes on;
- with a report and without one, the worlds and events of the host are equal tick by tick.

Smoke scenario, in `session/client_session_test.cc`, whose joiner cases already run `runClientThread` against a real `GameHost`. It is the only check that the session sends the message. The host's spawn factory gives the joiner the railgun in the arm slot. The host is paced at one tick per 10 ms, and its ego stands still in the line of fire. The joiner selects the arm slot and fires once at the ego, and the host runs on until the shot is judged (about 8 s in all). `beamTally()` then holds exactly one shot, and it is `both`.

Must not be tested: 600, 8 and 1000 as numbers, stdout, private helpers of `GameHost`.

## Playtest steps

- P-NET-61 Beam count (needs people: bots do not count). Host: `stdbuf -oL ./play --serve | tee serve.log`, `game_mode = tdm`, map `ubd_drop`. Joiners take a loadout with `arm_item = weapon` and `arm_weapon = railgun` (shipped loadout 2, "MD") and shoot at moving players with it whenever it is loaded, for a whole match or more. At least one joiner has 150 ms ping or more; on Linux it can be made with `sudo tc qdisc add dev <iface> root netem delay 150ms` on that joiner's machine, `sudo tc qdisc del dev <iface> root` afterwards. Send the last line of `grep "beam shots by ping" serve.log`.
  - Correct: a line starting with `[host] beam shots by ping` appears within about 20 s of the first shots, its numbers only grow, and shots of the slow joiner are in the `150-199ms` or the `>=200ms` range.
  - Wrong: no such line although joiners fired the railgun; all shots in `server only` and `neither` although the thin white hit marker was seen; most shots in `refused`.

Superseded: none.

## Sequencing

Each step builds and leaves the tree green.

1. `net/messages.hpp`: the enum value. In the same commit `case MessageType::k_beam_hit:` in every `switch` over `MessageType` without a default; at `a079d1267` that is `game_host.cpp`, `handleDatagram` alone. For now it joins the ignored types.
2. `net/beam_hit.{hpp,cpp}` and its target.
3. `server/beam_shots.{hpp,cpp}` and its target.
4. `game_host.{hpp,cpp}`: member, message, the private function in `tick()`, the three places that drop open shots, the line, documentation.
5. `client_session.{hpp,cpp}`: the send and its sentence in the Doxygen.

Runs after NR-5b, so that both do not add an enum value at once. It touches `game_host.cpp` and `client_session.cpp`, so it cannot run beside another piece of this series.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] No geometric, manoeuvre or search premise; no probe needed. Derived data is listed.
- [x] The playtest step holds only what needs people, in absolute terms; it supersedes none.
- [x] P-NET-61 is free (57 is the last in `PLAYTEST.md`, 58 to 60 belong to earlier pieces); no "with tests" in coder steps.
- [x] No new dependency edge, no include cycle.
- [x] Blast radius from `grep`; the `rdeps` count is the coder's first action. The shared header is a step of its own.
- [x] Simulation invariants hold: the simulation is not touched.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
