# PLAN-correction-blending-a: ego corrections blend instead of popping, and own rounds leave the drawn gun

Status: ready
Pair: normal
Backlog source: docs/reports/2026-12-10-netcode-16v16-audit.md (section D "Remote presentation and prediction at ping": N52 smoother) plus the netcode feels-local work (items NEW-D, NEW-b, NEW-L of the verified analysis). Developer rule: "local feel must be ping independent: shots fired fire exactly when and where I press them; late external forces are fine and may be blended toward the truth. Anything fixable losslessly is auto-go."
Concept sources: guidance/unbound - netcode.csv rows "(user),local filter gets updated continuously with local input and as often as possible by server data" and "movement,no instantanious movement (warping) possible due to approach". No guidance/deviation-*.md touches them.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

This is part a of two. Part b (`PLAN-correction-blending-b.md`: remote nudges and remote look) builds on the types and the `setWorld` parameter this part adds, and starts after this part is merged.

## Goal

At ping, an unpredicted knock on the own body (a remote disc, a turret round) shows as a fast slide of the body and camera toward the server's truth, not as a pop. Between ticks the drawn ego no longer saw-tooths by the correction offset. A shot fired while the body is still sliding leaves the drawn gun and merges onto its true path. All of this is render-only. Prediction, recordings, sounds and what the server judges stay exactly as today, so "shots fire exactly when and where I press them" keeps holding (TARGET.md: zero-ping feel by user-authoritative shot placement and local forward simulation).

## Scope

- In:
  - NEW-D: `CorrectionSmoother::k_snap_mm` goes from 2 m to 12 m. `k_decay_per_tick` stays 0.85. Its doc gives the true half-life (about 43 ms). `k_action_origin_tolerance_mm`'s doc (physics/action_gate.hpp) no longer calls itself the smoother's teleport threshold. A spawn-held ego is never eased: `localAgentPositionMm` gives nullopt for it, so the existing `reset()` branch runs.
  - NEW-b: the ego's correction offset reaches `prev_position` too. `CorrectionSmoother::advanceTick()` (replaces `decay()`) returns the offset before this tick's decay, for `prev_position`, and the offset after it, for `position`. Both sessions pass both values to `setWorld`. The sub-tick lerp then runs on from the last frame instead of jumping by the offset.
  - NEW-L: own rounds first published while the ego offset is non-zero carry their own render offset while they fly free (`k_free`). It starts at the ego's offset and decays by the same factor (`OwnRoundOffsets`).
  - Things the ego carries move with the ego's offset: rounds attached to it (`k_attached`), the flag it carries, and ropes hooked onto it (another agent's `k_attached` grapple with `target == k_agent` naming the ego).
  - `SessionViewBuilder::setWorld` takes a `RenderSmoothing` (new leaf data header `session/render_smoothing.hpp`) in place of `Vec3i offset_mm`. Every caller is updated.
  - Wired in `runClientThread` (session/client_session.cpp) and in local play's simulated-ping path (session/local_session.cpp).
- Out (non-goals and follow-ups):
  - Remote agents, remote look and things remotes carry: part b.
  - Ego relocations below 12 m that come with no Welcome, no (dis)appearance and no spawn hold now slide instead of snapping. The known source is a non-reserve spawn request from a living body (audit timing item 17, its own fix): with the default 1 s respawn delay (`GameHost::m_respawn_delay_s`, src/unbound/server/game_host.hpp:1367) the re-placed body is spawn-held and resets; only a server run with `respawn_delay_s = 0` slides. Accepted.
  - The ego's flying grapple hook (`k_flying` anchor) is not moved by the ego offset (unchanged). Its flight does not follow a later correction of the body, so moving it with the body's offset would make it jump by every correction that arrives while it flies. The rope is drawn from the drawn body to the simulated hook.
  - A thrown flag (`FlagState` `k_flying`) is drawn from its `FlagState`, which is never displaced; an own flag projectile's `rounds` entry has no visible effect.
  - Shots refused because the server's ego is more than 2 m from the predicted one (NEW-C, `k_action_origin_tolerance_mm` stays 2 m): another plan.
  - A bounded-time ease for large offsets (a speed cap): not done. Exponential decay reaches 95 % in 184 ms at every size.
  - The ego's `look.aim_target` is not moved by the offset (unchanged). `spawn.origin` of a round is never moved. A `rounds` entry applies only while the round flies free (`live.motion == k_free`): a round that sticks, attaches or settles is drawn at its simulated spot from that tick, a jump of at most its remaining offset (by then decayed by the ticks it flew). The trail the renderer merges from the ledger's `EndedRound` uses simulated positions, so an own round that ends while its offset is still non-zero can show a kink of at most that offset at its last tick. Accepted.
  - Multi-step catch-up bursts (`k_max_predict_steps_per_loop`) and loops with no predict step leave a small sub-tick residual. Accepted.
  - No change to prediction (`GameClient`), `replay.clientWorld`, sound inputs, wire, snapshot or kernel.

## Current state

- `CorrectionSmoother` (src/unbound/session/correction_smoother.hpp:21-56, .cpp:19-47):
  - `k_decay_per_tick = 0.85` (:33). Its doc (:30-32) says "about a 60 ms half-life"; 0.85 per 10 ms tick is really 42.7 ms.
  - `k_snap_mm = 2000.0` (:36), documented as "a teleport (respawn, rejoin)".
  - `onCorrection` adds `before - after` and resets to zero when the summed length passes `k_snap_mm` (.cpp:19-32).
  - `decay()` multiplies by the factor and zeroes below 1 mm (.cpp:34-39). `offsetMm()` rounds each axis with `std::llround`.
- `localAgentPositionMm` (.hpp:16-19, .cpp:12-17) gives the first agent's render position by id, or nullopt when the agent is absent.
- `SessionViewBuilder::setWorld(world, local_agent_id, Vec3i offset_mm, bodiless_kind, server_team)` (src/unbound/session/session_view.hpp:39-53, .cpp:47-93) adds `offset_mm` to the published local `live.body.position` only (.cpp:67-72). `prev_position`, carried things and rounds are copied unchanged.
- The shell draws every agent at `lerpPoint(prev_position, position, agent_frac)` (src/unbound/shell/frame_scene.cpp:62-83, ego at :94). So with an offset on `position` alone, each frame within a tick runs from the un-offset `prev_position` to `position + offset`: a saw-tooth the size of the offset at the tick rate.
- Joined client (src/unbound/session/client_session.cpp):
  - one `CorrectionSmoother smoother` (:489);
  - `apply_authoritative` measures the ego before and after `client->applySnapshot` (:564-571) and resets when the ego (dis)appeared;
  - every Welcome resets it (:740);
  - the publish block copies `render_world = client->state()` (:1237), collects `own_shots` (owner == local id, :1238-1241), calls `smoother.decay()` (:1284), then `replay.clientWorld(render_world, ...)` (:1285), then `session_view.setWorld(render_world, local_id, smoother.offsetMm(), ...)` (:1287-1293);
  - after that, `render_world` feeds `observeAgentPositions` and `collectSoundScene` (:1312-1315). So the published copy is the only place a render offset may land;
  - other `setWorld` calls: :311 and :416, both with `Vec3i{}`.
- Local play (src/unbound/session/local_session.cpp):
  - one `smoother` (:259), reset in `rebuild_client` (:289);
  - networked reconcile measures around `applySnapshot` (:569-578);
  - `smoother.decay()` and `setWorld(rendered_world(), k_ego_agent_id, smoother.offsetMm(), ...)` at :700-702;
  - `setWorld(..., Vec3i{}, ...)` at :303 and :321;
  - `rendered_world()` is `client->state()` when networked, else `server.state()` (:295-298).
- Other `setWorld` callers, all passing a zero `Vec3i`:
  - src/unbound/session/host_session.cpp:258, :494;
  - src/unbound/session/session_feed.cpp:343, documented in session_feed.hpp:147 and replay_thread.hpp:40 as `{0,0,0}`;
  - tests: rebuild_recording_smoke_test.cc:88, live_spool_test.cc:84/:88, killcam_smoke_test.cc:177, session_view_test.cc (13 calls; :339 is the offset test);
  - tools/scene_viewer/scene_viewer.cpp:853.
- Own rounds are drawn from the predicted world (client_session.cpp:1237-1283). The 3D renderer seeds a first-seen round's trail at `live.prev_position` and appends `live.position` per tick (src/unbound/render/renderer3d_impl.cpp:1227-1237, `seedTrail` :1258-1294). So a round leaves from wherever its published `prev_position` is.
- Carried things:
  - a `k_attached` round rides `live.attached_agent` (unbound/state/projectile.hpp:112-121);
  - a `k_carried` flag has `live.holder` and `live.position` = holder position (unbound/state/flag.hpp:16-49). The renderers pose a carried flag from its holder (renderer3d_impl.cpp:1828-1833), but other readers use `live.position`;
  - `AgentGrapple::anchor` is the flying hook's centre (`k_flying`) or the hooked agent's capsule centre (`k_attached`, `target == k_agent`, `target_id` = agent id) (unbound/state/agent.hpp:262-295).
- `k_action_origin_tolerance_mm = 2000 mm` (src/unbound/physics/action_gate.hpp:32-34) is documented as "the client correction smoother's teleport threshold".
- STATUS: docs/status/network.md does not describe the smoother. MAP.md lists `correction_smoother.hpp` under session (MAP.md:257).
- No issue file covers these items.

## Design

Module: session (plus one doc line in physics and one call in tools/scene_viewer). No new dependency edge between modules (session -> state is allowed, scripts/dependency_rules.txt:672). Inside session, `:session_view` gains a dep on the new leaf `:render_smoothing`, and `:correction_smoother` gains a dep on `:render_smoothing`. Every `//unbound/state` header a changed .cpp now includes directly (`projectile.hpp` in correction_smoother.cpp; `projectile.hpp`, `flag.hpp`, `agent.hpp` in session_view.cpp) gets its own target (`//unbound/state:projectile`, `:flag`, `:agent`) in that library's deps, so `scripts/unused_deps.py --check` and layering stay clean.

Data/algorithm split:
- `src/unbound/session/render_smoothing.hpp` (new, header-only, target `//src/unbound/session:render_smoothing`, deps `//unbound/common:vec3` only): `RenderOffset`, `RenderSmoothing`. Part b adds two fields to `RenderSmoothing` without touching any caller.
- `correction_smoother.hpp` (algorithm): `CorrectionSmoother` (changed), `localAgentPositionMm` (changed), `OwnRoundOffsets` (new).
- `session_view.cpp` applies a `RenderSmoothing` to the copies it already makes (`others`, `projectiles`, `flags`, the local `PlayerState`). No extra world copy. The caller's `WorldState` is never changed, so `replay.clientWorld` and the sound scene keep the predicted world.

Threads: all on the session thread that owns the builder (client loop, or local physics thread). Nothing shared.

Numbers:
- `k_snap_mm = 12000.0` (engineering choice, developer-approved). Above the largest knock a correction can carry: about 40 m/s velocity change times the largest lead of 30 ticks (`k_max_lead_ticks`, client_session.cpp:457) = 12 m. A light suit hit by a disc at 200 ms RTT gets about 6.6 m, which now eases. Lives in correction_smoother.hpp.
- `k_decay_per_tick = 0.85` (unchanged): half-life ln 0.5 / ln 0.85 = 4.27 ticks = 42.7 ms. 95 % gone after 18.4 ticks = 184 ms. A 12 m offset reaches zero (under 1 mm) after 58 ticks, a 5 m one after 53.
- Own round offsets use `CorrectionSmoother::k_decay_per_tick` (same factor, so a round and the body it left converge together) and the same 1 mm zeroing.
- Bound (the own-shot promise): an own round's drawn position differs from its simulated one by at most the ego's offset at the tick it was first published (≤ 12 m, typically ≤ 0.5 m). The difference shrinks by 0.85 per tick. Simulation, collisions, predicted hits and the server's judgement use the undisplaced round. Rounds fired while the ego offset is zero are drawn exactly where they are simulated. Where a shot lands does not change: a round flies from the simulated muzzle toward the input's `aim_target`, the crosshair point (`fireLaunchBasis`, src/unbound/physics/action_gate.hpp:111-134), so a straight round still crosses the crosshair point; only where the drawn round starts changes (from the drawn gun). The tick a shot fires on does not change either (the predict loop is untouched).

Session wiring (both sessions, networked path only in local play):
1. Reconcile: unchanged code (`before`/`after` via `localAgentPositionMm`, `onCorrection` or `reset`). A spawn-held ego now lands in the `reset()` branch through the helper.
2. Publish: `RenderOffset const ego_offset = smoother.advanceTick();` in place of `smoother.decay()`, then `own_round_offsets.advanceTick(client->state(), local_id, ego_offset);`. Then `replay.clientWorld(...)` as today. Then `setWorld(render_world, local_id, RenderSmoothing{.ego = ego_offset, .rounds = own_round_offsets.offsets()}, ...)`.
3. Every place that calls `smoother.reset()` also calls `own_round_offsets.reset()`: client_session.cpp:740 and local_session.cpp:289. Not :570/:577: a vanished ego does not cancel the offsets of rounds already in flight.
4. Local play not networked: `setWorld(server.state(), ..., RenderSmoothing{}, ...)`, and `own_round_offsets` is not advanced.

### Public API sketch

`src/unbound/session/render_smoothing.hpp` (new):

```cpp
/// \brief A render-only displacement of one published body or round, in whole mm: what
///   SessionViewBuilder::setWorld adds to the published copy's `position` and `prev_position`.
/// \detail Two values because the shell draws a body at lerp(prev_position, position, frac):
///   `prev_position_mm` is the offset the previous drawn frame ended on (after any correction
///   folded in this tick), `position_mm` the offset after this tick's decay. A default
///   RenderOffset displaces nothing.
struct RenderOffset {
    Vec3i position_mm{};
    Vec3i prev_position_mm{};
};

/// \brief Every render-only displacement SessionViewBuilder::setWorld applies to the world it
///   publishes. A default RenderSmoothing publishes the world's positions unchanged.
struct RenderSmoothing {
    /// The local agent's body and what it carries (see setWorld).
    RenderOffset ego;
    /// Rounds by ProjectileSpawn::id (the local agent's own rounds, OwnRoundOffsets).
    std::map<std::uint64_t, RenderOffset> rounds;
};
```

`src/unbound/session/correction_smoother.hpp` (changed and new):

```cpp
/// \brief The render position (toRenderVec3i) of the agent `id` in `world`, or nullopt when it
///   has no body there (unspawned or dead) or its body is spawn-held
///   (`live.vitals.spawn_hold_remaining_ns > 0`): a held body is placed, never eased.
/// \detail The first agent of `world.agents` whose `spawn.agent_id` is `id` is taken; when that
///   one is spawn-held the result is nullopt even if a later agent with the same id is not.
[[nodiscard]] std::optional<Vec3i> localAgentPositionMm(WorldState const& world, std::uint64_t id);

class CorrectionSmoother {
   public:
    /// \brief Per-tick factor the remaining offset shrinks by: a half-life of about 43 ms
    ///   (4.3 ticks at 100 Hz), 95 % gone after about 184 ms.
    static constexpr double k_decay_per_tick = 0.85;
    /// \brief A summed offset longer than this (mm, 12 m) is reset to zero instead of eased: above
    ///   the largest knock a correction carries (about 40 m/s times the 30-tick lead cap). Real
    ///   teleports (respawn, rejoin, spawn re-placement) are reset by the caller, not by this.
    static constexpr double k_snap_mm = 12000.0;

    /// \brief Adds `before_mm - after_mm` to the offset. When the summed offset is longer than
    ///   k_snap_mm, the offset becomes zero instead.
    void onCorrection(Vec3i const& before_mm, Vec3i const& after_mm);
    /// \brief Once per published tick: returns {position_mm, prev_position_mm} where
    ///   `prev_position_mm` is offsetMm() before and `position_mm` is offsetMm() after multiplying
    ///   the offset by k_decay_per_tick (an offset shorter than 1 mm after the multiply becomes
    ///   zero).
    /// \detail Corrections folded in since the previous call are part of `prev_position_mm`, so
    ///   for every correction under k_snap_mm the returned `prev_position_mm` equals the previous
    ///   call's `position_mm` plus `before_mm - after_mm` within 1 mm per axis (exactly, unless an
    ///   axis of the decayed offset lies on a half mm). A zero offset returns {0, 0}.
    [[nodiscard]] RenderOffset advanceTick();
    /// \brief Sets the offset to zero.
    void reset();
    /// \brief The offset, each axis rounded to the nearest mm (std::llround, half away from zero).
    [[nodiscard]] Vec3i offsetMm() const;
    // (private doubles unchanged; decay() is removed, advanceTick replaces it)
};

/// \brief Render-only offsets of one owner's rounds, so a round first published while that
///   owner's body is drawn displaced (CorrectionSmoother) leaves the drawn gun and merges onto
///   its simulated path. The simulation never sees them.
class OwnRoundOffsets {
   public:
    /// \brief Once per published tick, after the owner's CorrectionSmoother::advanceTick (whose
    ///   result is `ego`): updates one entry per round of `world.projectiles` whose
    ///   `spawn.owner == owner`, and drops every other entry.
    /// \detail Per round of `owner`, by `spawn.id`:
    ///   - not tracked yet: tracked with entry `ego` (both fields as given), also when `ego` is
    ///     zero, so a round fired with no ego offset stays at zero for its whole flight. Its
    ///     unrounded offset (a double per axis) starts at `ego.position_mm`;
    ///   - tracked: the unrounded offset is multiplied by CorrectionSmoother::k_decay_per_tick
    ///     (and becomes exactly zero when its length is then under 1 mm); `prev_position_mm`
    ///     becomes the previous call's `position_mm`, and `position_mm` the unrounded offset
    ///     rounded per axis with std::llround. Decaying the unrounded value (never the rounded
    ///     one) is what lets every offset reach zero. Later ego corrections never change a
    ///     tracked round.
    ///   Rounds of other owners are ignored. A tracked id absent from `world.projectiles` (or no
    ///   longer of `owner`) is dropped; were it to come back it counts as not tracked yet.
    void advanceTick(WorldState const& world, std::uint64_t owner, RenderOffset const& ego);
    /// \brief Drops every entry (Welcome, client rebuild).
    void reset();
    /// \brief One entry per tracked round, zero offsets included.
    [[nodiscard]] std::map<std::uint64_t, RenderOffset> const& offsets() const;
};
```

`src/unbound/session/session_view.hpp` (changed signature, `Vec3i const& offset_mm` replaced in place):

```cpp
/// \brief Splits `world` into the locally-controlled agent (`local_agent_id`, matched by id,
///   never the vector's front) and everyone else, republishes the world-derived vectors
///   (`others`/`projectiles`/`explosions`/`deployables`/`flags`) as fresh shared_ptrs with
///   `smoothing` applied to the published copies, and sets `SessionView::constraint` to
///   `effectiveConstraint(world)`.
/// \detail `smoothing` displaces published copies only. Positions are whole mm, added with
///   exactLengthFromMm per axis.
///   - Local agent, when `world` holds it (`local.has_body`): `smoothing.ego.position_mm` is added
///     to `live.body.position` and `smoothing.ego.prev_position_mm` to `live.body.prev_position`.
///     Its `look.aim_target` is not moved.
///   - What the local agent carries, with the same ego offset and only while it has a body:
///     every projectile with `live.motion == k_attached` and `live.attached_agent ==
///     local_agent_id` (`live.position` by `position_mm`, `live.prev_position` by
///     `prev_position_mm`); every flag with `live.phase == k_carried` and `live.holder ==
///     local_agent_id` (`live.position` by `position_mm`); and the `live.grapple.anchor` of
///     every other published agent whose grapple phase is `k_attached` with `target == k_agent`
///     and `target_id == local_agent_id` (by `position_mm`). The local agent's own grapple
///     anchor is never moved, in any phase.
///   - Every other published projectile whose `spawn.id` has an entry in `smoothing.rounds`
///     and whose `live.motion == k_free`: `live.position` by the entry's `position_mm`,
///     `live.prev_position` by its `prev_position_mm`. A round in any other motion
///     (`k_stuck`, `k_attached`, `k_hover`) ignores its `rounds` entry; one attached to the
///     local agent takes the ego offset as above. `spawn.origin` is never moved. Entries naming
///     no published projectile are ignored.
///   - Without a local body, `smoothing.ego` is ignored. `smoothing = {}` publishes every position
///     exactly as in `world`.
///   `bodiless_kind`, `server_team`, `local.agent_id`, armor zeroing, `spawn_hold_left` and
///   `spawn_release_ready` behave exactly as before (keep the existing sentences).
void setWorld(WorldState const& world, std::uint64_t local_agent_id,
              RenderSmoothing const& smoothing, ui::BodilessKind bodiless_kind,
              std::uint8_t server_team);
```

Call sites with no smoothing pass `{}` (no include of render_smoothing.hpp needed there). The class-level `\detail` of `SessionViewBuilder` (session_view.hpp:32-36, "render offset added to the published local position only") becomes "render-only displacements from a RenderSmoothing applied to the published copies". session_feed.hpp:147 and replay_thread.hpp:40 write `{}` in place of `{0,0,0}`.

`src/unbound/physics/action_gate.hpp:32-33`, doc only: "How far an authored spawn's `basis.origin` may lie from the origin the server derives from its own stepped author state (a tuning value; independent of the client's render-side correction smoothing)." The value stays 2000 mm.

### Blast radius

Measured with `bazel query 'rdeps(//..., <target>)' | wc -l` on current main:

| Header | Target | rdeps |
|---|---|---|
| physics/action_gate.hpp (doc only) | //src/unbound/physics:sim | 360 |
| session/session_view.hpp | //src/unbound/session:session_view | 50 |
| session/correction_smoother.hpp | //src/unbound/session:correction_smoother | 13 |
| session/render_smoothing.hpp (new) | //src/unbound/session:render_smoothing | new; about 53: `rdeps(//..., :session_view + :correction_smoother)` is 52 today, plus the new target itself |
| session/client_session.cpp | //src/unbound/session:client_session | 9 |
| session/local_session.cpp | //src/unbound/session:local_session | 8 |
| session/host_session.cpp (one argument) | //src/unbound/session:host_session | 9 |

`:sim` is in nearly the whole tree. Its one-line doc edit is a commit of its own (step 1), so it rebuilds once. The `setWorld` signature change and its mechanical call sites are one commit (step 4).

Size: 19 files.
- 8 carry logic: render_smoothing.hpp (new), correction_smoother.hpp/.cpp, session_view.hpp/.cpp, client_session.cpp, local_session.cpp, session/BUILD.bazel.
- 11 are one-token or doc edits: action_gate.hpp, host_session.cpp, session_feed.cpp, session_feed.hpp, replay_thread.hpp, rebuild_recording_smoke_test.cc, live_spool_test.cc, killcam_smoke_test.cc, session_view_test.cc (existing calls), tools/scene_viewer/scene_viewer.cpp, correction_smoother_test.cc (existing `decay()` uses).

Modules: session, physics (doc), tools. About 50-70 coder turns. The file count is over a dozen only through mechanical argument edits. The logic fits the limit, so the plan is not split further.

### Derived data

None changes. Check each:
- Kernel identity: `src/unbound/physics/kernel_identity_test.cc` constants untouched. `bazel test //src/unbound/physics:kernel_identity_test` must pass, and `git diff main -- src/unbound/physics/kernel_identity_test.cc unbound/common/game_version.hpp` must be empty. The only physics edit is a comment.
- Wire and snapshot format: no file under src/unbound/sync or src/unbound/net changes, and the snapshot version stays.
- Replays: `replay.clientWorld` still receives the unsmoothed `render_world` (call stays before `setWorld`). The replay golden tests pass unchanged.
- Tests pinning the 2 m value: correction_smoother_test.cc uses `CorrectionSmoother::k_snap_mm` symbolically (:34). Those tests keep their meaning. Only `decay()` calls move to `advanceTick()`.
- Relation margins: `k_action_origin_tolerance_mm` (2 m) no longer equals the snap distance. No test asserts their equality (grep `k_snap_mm` finds only the smoother and its test).

## Acceptance criteria

- `CorrectionSmoother::k_snap_mm == 12000.0` and `k_decay_per_tick == 0.85`. The doc says about 43 ms half-life, not 60 ms.
- A single correction of 4000, 5000 or 6000 mm leaves a non-zero offset. One `advanceTick()` returns `position_mm` = llround(0.85 × the offset) and `prev_position_mm` = the offset. The offset is zero after at most 53 calls for 5000 mm.
- A single correction of 20000 mm (or a summed one passing 12000 mm) leaves offset zero.
- After `advanceTick()` returned `position_mm = p`, a correction `before - after = d` (summed length under 12 m) makes the next `advanceTick()` return `prev_position_mm` within 1 mm of `p + d` on every axis (exactly equal for values off the half-mm boundary).
- `localAgentPositionMm` is nullopt for an agent whose `spawn_hold_remaining_ns > 0`.
- `setWorld` with `RenderSmoothing{}` publishes every position, prev_position, anchor and flag position equal to `world`'s.
- `setWorld` with `ego = {o, q}` publishes the local `position` = world + o, `prev_position` = world + q, and leaves every other agent's body unchanged. It moves a round attached to the ego, the ego-held flag and a rope anchor hooked onto the ego, as specified, and never the ego's own grapple anchor.
- `setWorld` with a `rounds` entry `{o, q}` moves exactly that round's `position` by o and `prev_position` by q while it is `k_free`, and leaves it unmoved when it is `k_stuck`, `k_hover` or attached to an agent other than the ego.
- The ego offset alone never moves an own round: only its `rounds` entry does. Its `spawn.origin` is unchanged.
- `OwnRoundOffsets` behaves as its `\detail` states for every listed input class; every entry reaches exactly zero (no offset of a few mm stays forever).
- In client_session.cpp the publish block calls `advanceTick()` and `own_round_offsets.advanceTick(...)` before `replay.clientWorld`. It passes the unsmoothed `render_world` to `replay.clientWorld`, `observeAgentPositions` and `collectSoundScene`. Every `smoother.reset()` at a Welcome is paired with `own_round_offsets.reset()`.
- local_session.cpp: the same wiring on the networked path; the non-networked path passes `{}`.
- No `decay()` remains. No caller passes a `Vec3i` to `setWorld`.
- `k_action_origin_tolerance_mm` is still 2000 mm and its doc no longer mentions the smoother.
- Kernel identity, wire and snapshot unchanged (see Derived data). `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

`CorrectionSmoother` (correction_smoother_test.cc, rewrite the existing tests onto `advanceTick`):
- A fresh smoother: `offsetMm()` zero, `advanceTick()` returns zeros.
- Corrections sum.
- Snap: summed length k_snap_mm + 1 gives zero; k_snap_mm − 1 is kept; a 4-6 m single correction is kept; 20 m gives zero.
- `advanceTick` returns {after-decay, before-decay}.
- The continuity identity `prev == previous position + d` (pick values whose decayed offsets are not at an exact .5 mm; the contract only promises within 1 mm).
- Repeated `advanceTick` reaches exactly zero and stays there.
- An offset of 1 mm becomes zero after one call.
- `reset()` gives zero.
- Assert the snap and decay through the symbolic constants, never the literals 12000 or 0.85 (tests enforce behaviour, not tuning).

`localAgentPositionMm`: the existing four tests, plus: a spawn-held agent gives nullopt; a spawn-held first match hides a later non-held agent with the same id.

`OwnRoundOffsets`:
- first sight takes `ego` (both fields), zero included;
- second call: prev = previous position, position = decayed;
- a round tracked at zero stays zero when a later `ego` is non-zero;
- a round of another owner gets no entry;
- a round that left the world loses its entry, and if it reappears it takes the then-current `ego`;
- `reset()` empties `offsets()`;
- an offset reaches exactly zero and its entry stays (zero) while the round lives; start one at 3 mm on one axis to catch decaying the rounded value (llround(3 × 0.85) is 3 again);
- continuity: each call's `prev_position_mm` equals the previous call's `position_mm`.

`SessionViewBuilder::setWorld` (session_view_test.cc; the existing offset test at :321-358 becomes the ego-offset test with distinct `position_mm` and `prev_position_mm`):
- `{}` is the identity on position, prev_position, rounds, flags and anchors;
- ego offset on both fields, others untouched;
- an ego offset with no local body changes nothing;
- each carried class moves: attached round, carried flag, a remote's rope `k_attached`/`k_agent` onto the ego. Each non-carried twin stays: a `k_stuck` round, a `k_dropped` flag, a `k_attached` rope with `target == k_world`, the ego's own `k_flying` hook, a remote's own flying hook;
- a `rounds` entry moves only its round while `k_free`; a `k_stuck` or `k_hover` round with an entry stays; an entry for an unknown id is ignored;
- an attached-to-ego round with a `rounds` entry takes the ego offset.

Smoke (local_session_test.cc, through `runPhysicsThread` as the app calls it, with the fixture of `LocalPlaySpawnsOnTheLoadoutsDefaultSlotNotMelee` at :384): local play with `simulated_ping_ms = 60` and `respawn_delay_s = 0.0` (so the body is not spawn-held), ego spawned through a respawn request on the flat map and standing still with no input for 1 s. The last published view's local body has `position == prev_position` exactly: no offset and no saw-tooth when nothing is corrected.

Do not test: the exact half-life or the 12 m literal, internals of the sessions' loops, renderer trails.

If an existing session test pins the exact published ego position after the server moves a living, unheld ego by less than 12 m, it now sees a slide: make it read the position after the slide has settled (60 ticks) or from the simulated state; never weaken the snap.

## Playtest steps

Two instances on one machine with a real round trip: `sudo tc qdisc add dev lo root netem delay 75ms` (150 ms RTT; remove with `sudo tc qdisc del dev lo root`). Run A `./play --host` on `drop` and B `./play --connect 127.0.0.1`, both light suit. The HUD ping on B reads about 150 ms.

- P-NET-64 Knocks slide, not pop. A fires discs at the floor next to B while B stands, then while B jets.
  - Correct: B's view and body are pushed away in a fast, smooth slide over about a fifth of a second, ending where A's screen shows B.
  - Wrong: the view jumps in one frame (a pop). Or B's body shakes or judders at a fine rate during the slide (the sub-tick saw-tooth).
  - Over-corrected: the slide feels like rubber, lagging visibly (more than a quarter second) behind the knock.
  - Also: respawn and rejoin (Esc, reconnect) still place B instantly with no slide across the map.
- P-NET-65 Own shot during a slide. Right after a knock from A, B fires the disc launcher straight ahead.
  - Correct: the disc and its trail leave B's drawn gun and run to the crosshair point, merging onto a straight line within about a fifth of a second.
  - Wrong: the disc appears up to a few metres beside the gun, or its trail starts away from the barrel. The disc never lands somewhere other than where the crosshair was.

## Sequencing

1. physics/action_gate.hpp doc line (own commit; 360 rdeps).
2. render_smoothing.hpp and its BUILD target.
3. correction_smoother.hpp/.cpp:
   - constants and doc;
   - `advanceTick` replaces `decay`;
   - spawn-held rule in `localAgentPositionMm`;
   - `OwnRoundOffsets`;
   - BUILD deps;
   - so the tree keeps compiling, the two sessions' `smoother.decay()` become `RenderOffset const ego_offset = smoother.advanceTick();`, and they pass `ego_offset.position_mm` to the old `setWorld` until step 4.
4. `setWorld(…, RenderSmoothing const&, …)`: header, cpp applying ego (both fields), carried things and rounds; `:session_view` dep on `:render_smoothing`; every call site and the two doc lines in one commit.
5. client_session.cpp and local_session.cpp wiring (`ego_offset`, `OwnRoundOffsets`, resets).

Steps 1-3 can be done in any order. 4 needs 2. 5 needs 3 and 4. The plan conflicts with any other plan touching client_session.cpp, local_session.cpp or session_view.* (of the plans drafted alongside: PLAN-own-reconcile, PLAN-own-shot-feedback, PLAN-net-adaptive-resend-a): run those one after another, not in parallel. PLAN-own-reconcile also edits action_gate.hpp's Doxygen (other lines); whichever lands second rebases that one comment. Part b starts after this part is merged.

At landing the orchestrator (not the coder) adds `render_smoothing.hpp` (`RenderOffset`, `RenderSmoothing`) and `OwnRoundOffsets` to the session paragraph of docs/MAP.md (:257) and records the ego smoothing in docs/status/network.md.

## Open questions

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real (none here: every input class is defined).
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] No geometric premise needs a probe; derived data is listed.
- [x] Playtest IDs P-NET-64/65 are free in docs/PLAYTEST.md (highest used: P-NET-50; sibling plans hold 51-54 (adaptive resend a-c), 56-59 (own reconcile) and 61-63 (own-shot feedback)); no issue IDs; no scene shots; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle (render_smoothing.hpp is a leaf over vec3).
- [x] Blast radius filled in; the `:sim` doc edit and the `setWorld` signature change are steps of their own; the logic fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (render-only; no sim code changes).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
