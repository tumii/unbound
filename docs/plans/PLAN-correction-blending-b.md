# PLAN-correction-blending-b: remote nudges and remote look blend instead of stepping

Status: ready
Pair: normal
Backlog source: docs/reports/2026-12-10-netcode-16v16-audit.md (section D "Remote presentation and prediction at ping": #5 short term, N52 smoother; touches issue 26-10-29-16) plus the netcode feels-local work (items #5 part (1), NEW-b for remotes, 26-10-29-16 of the verified analysis). Developer rule: "late external forces are fine and may be blended toward the truth. Anything fixable losslessly is auto-go." Developer decision (delegated, final): a drawn remote may be up to 1 m from the predicted remote that own shots are judged against, halving every ~30 ms; larger reveals still pop (sign-off item, out of scope).
Concept sources: guidance/unbound - netcode.csv rows "movement,no instantanious movement (warping) possible due to approach" and "hit-dection,based on uncertainties; preliminary by client but ground-truth is the server's state". No guidance/deviation-*.md touches them.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

This is part b of two. It needs `PLAN-correction-blending-a.md` merged first: `RenderOffset`, `RenderSmoothing`, `CorrectionSmoother::advanceTick`, `setWorld(…, RenderSmoothing const&, …)` and its carried-things rule for the ego come from there.

## Goal

At ping, a remote whose snapshot corrects its extrapolated position by up to 1 m now slides there in about 30 ms instead of jumping on every snapshot. Its head, gun and laser turn smoothly instead of in 50 ms steps. Both are render-only. Prediction, own hit prediction, recordings, sounds and the server keep the predicted world. The drawn target never strays more than 1 m from the body own shots are judged against, and that gap halves every 31 ms.

## Scope

- In:
  - #5 part (1): per-remote small-correction smoothing (`RemoteCorrections`):
    - snap at 1 m (summed), decay 0.8 per tick;
    - reset on death, respawn and spawn hold (an absent or spawn-held remote has no entry);
    - `prev_position` gets the offset before the decay and `position` the one after it, as for the ego (NEW-b);
    - rounds attached to the remote (`k_attached`), the flag it carries and ropes hooked onto it (any agent's `k_attached` grapple with `target == k_agent` naming it, the local agent's included) move with it. Its own flying grapple hook does not (as for the ego in part a: a flying hook's path does not follow a correction of its owner's body, so it would jump by every correction).
  - 26-10-29-16: remote look smoothing (`RemoteLookSmoother`):
    - exponential, time constant 20 ms, along the shortest yaw arc;
    - snaps when a yaw or pitch gap exceeds 120°, on first sight and while spawn-held;
    - written into the published remotes' `look.view_yaw`/`view_pitch` only;
    - those remotes' published `look.aim_target` is cleared, so `weaponAimOf` (gun, laser) follows the smoothed angles.
  - `RenderSmoothing` gains `agents` and `looks`, and `setWorld` applies them.
  - Wired in `runClientThread` and local play's simulated-ping path, after `replay.clientWorld`.
  - Issue 26-10-29-16 is closed: its done-condition "the remote look is smoothed between snapshots" is met. The coder deletes docs/issues/low-26-10-29-16-remote-look-smoothing.md and its code link (src/unbound/client/game_client.cpp:69).
- Out (non-goals and follow-ups):
  - Remote glides above 1 m (late-revealed dashes, bounces): they still pop. That is a sign-off item (they put the drawn target metres off the judged one), not this plan.
  - Interpolated-past remotes with server rewind: a separate model question.
  - Angular extrapolation of remote look (zero lag, can overshoot): not done. The 20 ms lag is accepted.
  - Remote rounds (reconstructor), explosions, sounds: unchanged.
  - Host and local non-networked play: no smoothing (their remotes are authoritative at 100 Hz).
  - No change to `GameClient` prediction, wire, snapshot or kernel.

## Current state

- `GameClient::buildInput` (src/unbound/client/game_client.cpp:59-78) steps every remote with controls carried from its own state: view, laser bit, `look.held`, no `aim_target`, no actions. The look is the newest snapshot's (issue link at :69). `step()` copies the input's `aim_target` into `look.aim_target` (src/unbound/physics/physics_world.cpp:701), so a predicted remote has none. Per-viewer snapshots clear a remote's `aim_target` anyway (`publicAgentView`, src/unbound/sync/serialization.cpp:1337-1343). Local play's loopback snapshot (local_session.cpp:631-633) is not per-viewer, but the replay's predict steps clear it.
- `applySnapshot` sets the world to the snapshot and replays the input log. Every remote moves at once to its re-extrapolated spot. The only smoothing is the ego's `CorrectionSmoother` (part a).
- `weaponAimOf` poses the gun and laser toward `look.aim_target` when it is set, else along `view_yaw`/`view_pitch` (unbound/kinematics/weapon_pose.hpp:223-228, :368-372).
- Angle quanta: yaw `uint16` (65536 per turn), pitch `int16` clamped to ±16384. Converters are `yawToQuantum`/`yawFromQuantum`/`pitchToQuantum`/`pitchFromQuantum` (unbound/common/angle.hpp:31-55, target `//unbound/common:angle`).
- Shell: every agent is drawn at `lerpPoint(prev_position, position, agent_frac)`. A set `aim_target` is moved with the blend (src/unbound/shell/frame_scene.cpp:62-83, others at :108).
- Session wiring after part a:
  - client_session.cpp: `apply_authoritative` (:552-580) measures the ego around `client->applySnapshot` (:564-571);
  - client_session.cpp: Welcome reset (:740); the publish block decays (:1284), records (:1285) and calls `setWorld` (:1287);
  - local_session.cpp: `rebuild_client` reset (:289), networked reconcile (:569-578), publish (:700-702).
  - (Line numbers are current main's. Part a shifts them slightly; anchor on the `smoother` uses.)
- Existing regression: client_session_test.cc:223-288 checks that a joiner publishes the host's constant yaw and pitch exactly. It must keep passing.
- STATUS docs/status/network.md:6 says "a remote's look steps at the snapshot rate (issue 26-10-29-16)"; PLAYTEST.md:1410 and :1428 cite the issue. The orchestrator owns those files and updates them at landing (not the coder).

## Design

Module: session (plus deleting one comment line in client). No new dependency edge (session -> common and session -> kinematics are allowed, scripts/dependency_rules.txt:14 and :657). `:correction_smoother` gains `//unbound/common:angle` (the quantum converters) and `//unbound/kinematics:tuning` (`k_physics_tick_ns`, unbound/kinematics/tuning.hpp:25).

Data/algorithm split:
- `render_smoothing.hpp` (leaf, from part a) gains `LookQuanta` and two `RenderSmoothing` fields.
- `correction_smoother.hpp` gains `agentPositionsMm`, `RemoteCorrections`, `RemoteLookSmoother`.
- `session_view.cpp` applies them to its own copies. It reuses part a's carried-things rule, generalised from "the local agent" to "any agent with an offset".

Threads: session thread only.

Numbers (engineering choices, developer-approved):
- `RemoteCorrections::k_decay_per_tick = 0.8`: half-life ln 0.5 / ln 0.8 = 3.1 ticks = 31 ms. 95 % gone after 13.4 ticks. A 1 m offset is under 0.1 m after 11 ticks (110 ms) and zero after 31.
- `RemoteCorrections::k_snap_mm = 1000.0`: the largest drawn-versus-predicted gap accepted for own shots. Corrections of a moving remote after a jet or view change are about 0.1-0.7 m at 100-200 ms RTT (audit #5), so they ease. Dashes and bounces exceed it and pop.
- Own-shot bound: the drawn remote is never more than 1 m from the predicted remote that own rounds, own predicted hits (`PredictedTick::local_hit`) and the server judge against. The gap shrinks by 0.8 per tick. Look smoothing does not touch hits.
- `RemoteLookSmoother::k_time_constant_ns = 20'000'000` (20 ms). Per tick (10 ms) the gap shrinks by e^(−0.5) = 0.6065, so α = 1 − e^(−k_physics_tick_ns / k_time_constant_ns) = 0.3935. A 90° snapshot step is 7.4° short after 5 ticks (50 ms).
- `RemoteLookSmoother::k_snap_rad = 2π/3` (120°): a larger gap in yaw (wrapped to (−π, π]) or in pitch is shown at once.
- From any gap at or under 120° the published quanta equal a constant target exactly after at most 22 calls: ln(2.0944 / (π/65536)) / 0.5 = 21.4.

Session wiring (client_session.cpp; local_session.cpp on its networked path, with `k_ego_agent_id` and `rendered_world()`):
1. Reconcile, next to the ego measurement: `auto const before_all = agentPositionsMm(client->state());` before `applySnapshot`. After it: `remote_corrections.onReconcile(before_all, agentPositionsMm(client->state()), local_id);`.
2. Publish, next to part a's `smoother.advanceTick()`:
   - `remote_corrections.advanceTick();`
   - `remote_looks.advanceTick(client->state(), local_id);`
   - `setWorld(render_world, local_id, RenderSmoothing{.ego = ego_offset, .rounds = own_round_offsets.offsets(), .agents = remote_corrections.offsets(), .looks = remote_looks.looks()}, ...)`.
   - `replay.clientWorld`, `observeAgentPositions` and `collectSoundScene` keep the unsmoothed `render_world`.
3. Resets: wherever part a resets `smoother` and `own_round_offsets` at a Welcome (client_session) or in `rebuild_client` (local_session), also `remote_corrections.reset()` and `remote_looks.reset()`.

### Public API sketch

`src/unbound/session/render_smoothing.hpp` (additions):

```cpp
/// \brief A view direction in AgentLook's quanta (yaw: 65536 per turn; pitch: clamped to
///   ±16384, + up), as setWorld writes it into a published agent's `live.look`.
struct LookQuanta {
    std::uint16_t yaw = 0;
    std::int16_t pitch = 0;
};

struct RenderSmoothing {
    RenderOffset ego;
    std::map<std::uint64_t, RenderOffset> rounds;
    /// Other agents' bodies and what they carry, by AgentSpawn::agent_id (RemoteCorrections).
    std::map<std::uint64_t, RenderOffset> agents;
    /// Other agents' drawn view, by AgentSpawn::agent_id (RemoteLookSmoother).
    std::map<std::uint64_t, LookQuanta> looks;
};
```

`src/unbound/session/correction_smoother.hpp` (additions):

```cpp
/// \brief The render position (toRenderVec3i) of every agent of `world` by `spawn.agent_id`,
///   leaving out spawn-held agents (`live.vitals.spawn_hold_remaining_ns > 0`): the positions a
///   reconcile's corrections are measured between.
/// \detail For a repeated id the first agent counts (spawn-held or not, as localAgentPositionMm).
///   An empty world gives an empty map.
[[nodiscard]] std::map<std::uint64_t, Vec3i> agentPositionsMm(WorldState const& world);

/// \brief Render-only easing of small snapshot corrections of every agent but the local one: each
///   remote's drawn body is held where it was and slides to its re-extrapolated position with a
///   31 ms half-life. Corrections summing past k_snap_mm are shown at once.
class RemoteCorrections {
   public:
    /// \brief Per-tick factor each offset shrinks by: a half-life of about 31 ms (3.1 ticks).
    static constexpr double k_decay_per_tick = 0.8;
    /// \brief A summed offset longer than this (mm, 1 m) is dropped instead of eased: the largest
    ///   gap accepted between a drawn remote and the predicted one own shots are judged against.
    static constexpr double k_snap_mm = 1000.0;

    /// \brief Folds one reconcile in: `before` and `after` are agentPositionsMm of the predicted
    ///   world just before and just after GameClient::applySnapshot.
    /// \detail Per agent id other than `local_id`:
    ///   - in both maps: its offset becomes (its current offset, zero if none)
    ///     + (`before` − `after`); when that sum is longer than k_snap_mm the entry is dropped;
    ///   - in only one map, or in neither (died, respawned, spawn-held, left): the entry is
    ///     dropped;
    ///   - `local_id`: never gets an entry.
    void onReconcile(std::map<std::uint64_t, Vec3i> const& before,
                     std::map<std::uint64_t, Vec3i> const& after, std::uint64_t local_id);
    /// \brief Once per published tick: for each entry, `prev_position_mm` is its offset (mm,
    ///   std::llround per axis) before and `position_mm` after multiplying it by
    ///   k_decay_per_tick (zero when the decayed length is under 1 mm).
    /// \detail Each entry keeps its offset unrounded (a double per axis, as CorrectionSmoother)
    ///   and only the published fields are rounded, so every offset reaches exactly zero. An
    ///   entry whose offset was already zero before this call is dropped, so an entry always
    ///   publishes its last non-zero `prev_position_mm` once with `position_mm` zero before it
    ///   goes. For every correction under k_snap_mm the returned `prev_position_mm` equals the
    ///   previous call's `position_mm` plus that agent's `before` − `after` within 1 mm per axis
    ///   (exactly, unless an axis of the decayed offset lies on a half mm).
    void advanceTick();
    /// \brief Drops every entry.
    void reset();
    /// \brief The offsets the last advanceTick produced, by agent id; agents without an entry
    ///   are drawn where predicted.
    [[nodiscard]] std::map<std::uint64_t, RenderOffset> const& offsets() const;
};

/// \brief Render-only smoothing of every other agent's view angles, which the prediction carries
///   from the newest snapshot (so they step at the snapshot rate): each published tick the drawn
///   look moves toward the predicted one by the shortest arc with a 20 ms time constant.
class RemoteLookSmoother {
   public:
    /// \brief Time constant of the exponential approach (20 ms).
    static constexpr std::int64_t k_time_constant_ns = 20'000'000;
    /// \brief A yaw gap (wrapped to (−π, π]) or pitch gap larger than this (120°) is shown at once.
    static constexpr double k_snap_rad = 2.0 * std::numbers::pi / 3.0;

    /// \brief Once per published tick: moves each agent's drawn look toward its `live.look`
    ///   (view_yaw, view_pitch) in `world`, for every agent of `world.agents` but `local_id`.
    /// \detail Drawn angles are kept in double radians; per agent:
    ///   - first sight, spawn-held (`spawn_hold_remaining_ns > 0`), or |wrapped yaw gap| >
    ///     k_snap_rad or |pitch gap| > k_snap_rad: the drawn look becomes the target exactly;
    ///   - otherwise yaw += wrapped gap × α and pitch += gap × α, α = 1 − exp(−k_physics_tick_ns /
    ///     k_time_constant_ns);
    ///   - an agent with no body in `world` (absent) loses its entry, so a respawn starts fresh.
    ///   A constant target is reproduced exactly at once on first sight and stays exact; from a
    ///   gap at or under k_snap_rad the published quanta equal the target after at most 22 calls.
    ///   For a repeated id the first agent counts.
    void advanceTick(WorldState const& world, std::uint64_t local_id);
    /// \brief Drops every entry.
    void reset();
    /// \brief The drawn looks after the last advanceTick, by agent id, quantised with
    ///   yawToQuantum and pitchToQuantum.
    [[nodiscard]] std::map<std::uint64_t, LookQuanta> const& looks() const;
};
```

`SessionViewBuilder::setWorld` `\detail` (additions to part a's text):

```cpp
///   - Every other published agent whose agent_id has an entry in `smoothing.agents`: its
///     `live.body.position` by the entry's `position_mm`, `live.body.prev_position` by its
///     `prev_position_mm`, and what it carries by the same rule and fields as the local agent
///     (rounds `k_attached` to it, the flag it carries, `k_attached`/`k_agent` rope anchors of
///     any published agent, the local one included, hooked onto it). Its own grapple anchor is
///     never moved, in any phase. A round attached to such an agent takes that agent's offset
///     (part a's rule already makes a non-`k_free` round ignore its `rounds` entry). An entry
///     for `local_agent_id` is ignored (the local agent takes `smoothing.ego`).
///   - Every other published agent whose agent_id has an entry in `smoothing.looks`:
///     `live.look.view_yaw`/`view_pitch` become the entry's `yaw`/`pitch` and `live.look.aim_target`
///     is cleared, so weaponAimOf poses its gun and laser along the drawn angles. An entry for
///     `local_agent_id` is ignored. Nothing else of the look changes (`laser_on`, `laser_mark`,
///     `held`, `guided`).
///   Entries naming no published agent are ignored.
```

`src/unbound/client/game_client.cpp:69`: delete the `// ISSUE 26-10-29-16 …` line only.

### Blast radius

Measured with `bazel query 'rdeps(//..., <target>)' | wc -l` on current main:

| Header | Target | rdeps |
|---|---|---|
| session/session_view.hpp (doc only; behaviour in .cpp) | //src/unbound/session:session_view | 50 |
| session/render_smoothing.hpp (from part a) | //src/unbound/session:render_smoothing | about 53 (`rdeps` of `:session_view + :correction_smoother` is 52 on current main, plus the target itself) |
| session/correction_smoother.hpp | //src/unbound/session:correction_smoother | 13 |
| session/client_session.cpp | //src/unbound/session:client_session | 9 |
| session/local_session.cpp | //src/unbound/session:local_session | 8 |
| client/game_client.cpp (one comment line, .cpp only) | //src/unbound/client:game_client | not a header; rebuilds its dependents' link only |

No header the whole tree includes is touched. Size: 11 files.
- render_smoothing.hpp, correction_smoother.hpp/.cpp/_test.cc;
- session_view.hpp/.cpp/_test.cc;
- client_session.cpp, local_session.cpp;
- session/BUILD.bazel;
- game_client.cpp;
- plus the deleted issue file.

One module of logic (session), about 40-60 coder turns.

### Derived data

None changes. Check each:
- Kernel identity: no file under src/unbound/physics changes. `bazel test //src/unbound/physics:kernel_identity_test` passes with its constants untouched (`git diff main -- src/unbound/physics/kernel_identity_test.cc unbound/common/game_version.hpp` empty).
- Wire and snapshot: no change under src/unbound/sync or src/unbound/net. Replays: `replay.clientWorld` keeps the unsmoothed world. The replay golden tests pass unchanged.
- client_session_test.cc:223-288 (constant remote look published exactly) keeps passing: first sight snaps, and a constant target stays exact.

## Acceptance criteria

- `RemoteCorrections::k_decay_per_tick == 0.8`, `k_snap_mm == 1000.0`. `RemoteLookSmoother::k_time_constant_ns == 20'000'000`, `k_snap_rad == 2π/3`.
- `onReconcile` with a 600 mm difference for agent 7 (in both maps, not local) gives agent 7 an offset. The following `advanceTick` publishes `prev_position_mm` = 600 mm and `position_mm` = 480 mm on that axis. A 1001 mm summed difference leaves no entry. The local id never gets one. An agent missing from either map loses its entry.
- `agentPositionsMm` leaves out spawn-held agents.
- After `advanceTick` returned `position_mm = p` for agent 7, a reconcile adding `d` (sum under 1 m) makes the next `prev_position_mm` within 1 mm of `p + d` per axis (exactly equal off the half-mm boundary).
- Every `RemoteCorrections` entry reaches exactly zero and is then dropped (none stays at a few mm).
- `RemoteLookSmoother`:
  - first sight reproduces the target quanta exactly;
  - a 90° yaw step moves the drawn yaw toward it (strictly between old and new) on the next call;
  - a yaw step across ±π (e.g. from 170° to −170°) moves by the 20° arc, not the 340° one;
  - a 121° step snaps on the next call; a spawn-held agent snaps;
  - after at most 22 calls on a constant target with a gap ≤ 120° the quanta equal the target;
  - an absent agent loses its entry, and its next sight snaps.
- `setWorld`:
  - with an `agents` entry `{o, q}` for remote R: R's `position` is moved by o and `prev_position` by q;
  - R's attached rounds, carried flag and ropes hooked onto R (from the local agent and from another remote) move by the part a rule; R's own grapple anchor does not;
  - the local agent and other remotes are unchanged;
  - an `agents` entry for the local id changes nothing.
- `setWorld` with a `looks` entry for R writes the angles and clears R's `aim_target`, and leaves `laser_on`, `laser_mark`, `held` and `guided` unchanged. A `looks` entry for the local id changes nothing.
- In both sessions the reconcile feeds `onReconcile` with positions taken immediately before and after `applySnapshot`. The publish block advances both smoothers before `setWorld` and leaves `replay.clientWorld`, `observeAgentPositions` and `collectSoundScene` on the unsmoothed world. The Welcome/rebuild resets include both. Local play's non-networked path passes no `agents`/`looks`.
- docs/issues/low-26-10-29-16-remote-look-smoothing.md is deleted, and `grep -rn '26-10-29-16' src unbound tools` finds nothing.
- Kernel identity, wire and snapshot unchanged. `tools/run_tests.sh` and the three merge-gate scripts pass.

## Test contract

`agentPositionsMm` cases:
- empty world gives an empty map;
- every bodied agent appears;
- a spawn-held agent is absent;
- for a repeated id the first agent counts.

`RemoteCorrections` cases:
- fresh: `offsets()` is empty;
- a correction in both maps creates an entry;
- corrections sum across reconciles;
- summed length k_snap_mm + 1 drops the entry; k_snap_mm − 1 keeps it;
- an id missing from `before` or from `after` drops its entry;
- the local id is ignored;
- `advanceTick` returns {after-decay, before-decay};
- the continuity identity `prev == previous position + d` holds;
- repeated calls reach zero; a zero entry is dropped one call after it publishes zero;
- `reset()` empties it.

Use the symbolic constants, never the literals.

`RemoteLookSmoother` cases:
- first sight is exact;
- a constant target stays exact;
- one call after a step moves strictly toward the target and does not reach it;
- the shortest arc across the wrap;
- a pitch step behaves the same;
- snap just over `k_snap_rad` in yaw and in pitch;
- no snap just under;
- a spawn-held agent snaps;
- the local id gets no entry;
- an absent agent's entry is dropped;
- exactness within 22 calls from a 120° gap;
- `reset()` empties it.

Do not assert intermediate angles beyond "strictly between": the time constant is tuning.

`SessionViewBuilder::setWorld` cases:
- an `agents` entry moves the body on both fields and each carried class (attached round, carried flag, a rope hooked onto it from the local agent and from another remote);
- the non-carried twins stay, among them R's own `k_flying` hook and an own `k_free` round near R;
- an attached round ignores its `rounds` entry;
- entries for the local id and unknown ids are ignored;
- a `looks` entry writes the angles and clears `aim_target` while keeping `laser_on`, `laser_mark`, `held` and `guided`;
- `{}` stays the identity.

Smoke (client_session_test.cc, the existing host-plus-`runClientThread` fixture at :223-288): add a case where the host's yaw switches once by 90° after the joiner has spawned and seen the host. Keep pumping for at least 600 ms after the switch (22 publishes plus a snapshot period plus scheduling slack; the fixture's `k_regression_net_wait_ms` of 300 ms is too tight). The joiner's last published look for the host then equals the new yaw and pitch exactly. The existing constant-look case is unchanged and must pass.

Do not test: the exact half-life or time constant values, session loop internals, renderer output.

## Playtest steps

Two instances on one machine with a real round trip: `sudo tc qdisc add dev lo root netem delay 75ms` (150 ms RTT; remove with `sudo tc qdisc del dev lo root`). Run A `./play --host` on `drop` and B `./play --connect 127.0.0.1`.

- P-NET-66 Remote nudges. On B, watch A jet, strafe and change direction at 10-30 m distance for a minute, in third and first person.
  - Correct: A's body moves continuously; direction changes bend over a few frames.
  - Wrong: A jumps by a hand's width or more several times a second (the old snapshot pops). Or A shakes at a fine rate while sliding.
  - Over-corrected: A visibly trails behind where its shots come from, or its rounds seem to start beside it.
  - Expected and accepted: an A dash still pops by its full distance (late-revealed glides above 1 m are a sign-off item).
  - Also: B's disc aimed at A's drawn body hits as often as before, and B's hit marker agrees with the crosshair.
- P-NET-67 Remote look. On B, watch A flick its view left and right fast (about 90° in a tenth of a second), then do a 180° turn, then pitch up and down.
  - Correct: A's head, gun and laser turn in one smooth sweep, at most a frame or two behind. A 180° turn made within one snapshot (50 ms) shows as a snap; a slower one sweeps.
  - Wrong: the turn shows as 3-5 visible steps (50 ms snapshot steps). Or the gun and laser stay on a stepping direction while the head sweeps. Or the head swings the long way round across behind.
  - Over-corrected: the head trails A's actual aim by a visible delay (more than about 50 ms).
  - Judge whether the 120° snap and the 20 ms time constant are right.

## Sequencing

1. render_smoothing.hpp additions (`LookQuanta`, two fields).
2. correction_smoother.hpp/.cpp: `agentPositionsMm`, `RemoteCorrections`, `RemoteLookSmoother`; BUILD deps on `//unbound/common:angle` and `//unbound/kinematics:tuning`.
3. session_view.cpp: generalise part a's carried-things helper to any agent id, apply `agents` and `looks`; update the `setWorld` doc.
4. client_session.cpp and local_session.cpp wiring and resets.
5. Close issue 26-10-29-16: delete the issue file and the game_client.cpp:69 line.

Steps 1-2 come before 3-4. Step 5 is independent. Runs after part a is merged. It conflicts with any plan touching client_session.cpp, local_session.cpp or session_view.* (PLAN-own-reconcile, PLAN-own-shot-feedback, PLAN-net-adaptive-resend-a): run those one after another. PLAN-own-reconcile also edits game_client.cpp (the :69 line deletion is a trivial conflict).

At landing the orchestrator (not the coder) updates docs/status/network.md:6, the issue citations at PLAYTEST.md:1410 and :1428, and the session paragraph of docs/MAP.md (:257: `RemoteCorrections`, `RemoteLookSmoother`, `agentPositionsMm`).

## Open questions

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real (none: every input class is defined).
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] No geometric premise needs a probe; derived data is listed.
- [x] Playtest IDs P-NET-66/67 are free (highest used P-NET-50; part a takes 64/65; sibling plans hold 51-54, 56-59 and 61-63); issue 26-10-29-16 exists; no scene shots; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; no tree-wide header is touched; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (render-only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
